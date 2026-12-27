// RPGcraft - monde de blocs (voxels)
//
// Le terrain est stocke dans un tableau 3D de blocs, decoupe en chunks de
// 8 x 8 colonnes. Chaque chunk a une "display list" : une liste de commandes
// pretes a etre envoyees au GPU de la DS par DMA. On n'y met que les faces
// visibles (celles qui touchent de l'air), et les faces laterales identiques
// empilees sont fusionnees en un seul grand rectangle.
//
// Le GPU de la DS accepte au plus 2048 polygones et 6144 sommets par image,
// soit 1536 quads. A l'affichage, on ne dessine que les chunks dans le champ
// de la camera, du plus proche au plus lointain, sans depasser ce budget.

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <nds.h>
#include <NEMain.h>

#include "textures.h"
#include "world.h"

static uint8_t blocks[WORLD_W][WORLD_H][WORLD_D];

// Chaque chunk a une display list par texture : on active une texture,
// puis on dessine toutes les faces qui l'utilisent.
typedef struct {
    uint32_t *list[TEX_COUNT]; // display lists (NULL si aucune face)
    int quads;        // nombre total de quads du chunk
    int max_y;        // hauteur du plus haut bloc + 1 (pour la visibilite)
    bool dirty;       // a reconstruire
} Chunk;

static Chunk chunks[CHUNKS_X][CHUNKS_Z];

static int drawn_quads, drawn_chunks;

const char *World_BlockName(BlockType type)
{
    static const char *names[BLOCK_COUNT] = {
        [BLOCK_AIR]    = "air",
        [BLOCK_GRASS]  = "herbe",
        [BLOCK_DIRT]   = "terre",
        [BLOCK_STONE]  = "pierre",
        [BLOCK_SAND]   = "sable",
        [BLOCK_WATER]  = "eau",
        [BLOCK_SNOW]   = "neige",
        [BLOCK_WOOD]   = "bois",
        [BLOCK_LEAVES] = "feuilles",
        [BLOCK_PLANKS] = "planches",
        [BLOCK_BUSH]   = "baies",
        [BLOCK_BUSH_EMPTY] = "buisson",
    };
    if (type >= BLOCK_COUNT)
        return "?";
    return names[type];
}

// ---------------------------------------------------------------------------
// Generation
// ---------------------------------------------------------------------------

static uint32_t rng_state;

static uint32_t rng_next(void)
{
    // xorshift32
    uint32_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state = x;
    return x;
}

// Bruit de valeur : une grille de valeurs aleatoires (0..255) espacees de
// "cell" blocs, interpolee entre les points.
#define MAX_GRID 17 // 64 / 4 + 1

typedef struct {
    int cell;
    int size; // points par cote
    uint8_t v[MAX_GRID][MAX_GRID];
} NoiseGrid;

static void noise_init(NoiseGrid *g, int cell)
{
    g->cell = cell;
    g->size = WORLD_W / cell + 1;
    for (int i = 0; i < g->size; i++)
        for (int j = 0; j < g->size; j++)
            g->v[i][j] = rng_next() & 0xFF;
}

static int noise_sample(const NoiseGrid *g, int x, int z)
{
    int cell = g->cell;
    int gx = x / cell, gz = z / cell;
    int fx = ((x % cell) * 256) / cell; // 0..255
    int fz = ((z % cell) * 256) / cell;

    // Lissage "smoothstep" : 3t^2 - 2t^3
    fx = (fx * fx * (768 - 2 * fx)) >> 16;
    fz = (fz * fz * (768 - 2 * fz)) >> 16;

    int a = g->v[gx][gz], b = g->v[gx + 1][gz];
    int c = g->v[gx][gz + 1], d = g->v[gx + 1][gz + 1];
    int top = a + (((b - a) * fx) >> 8);
    int bot = c + (((d - c) * fx) >> 8);
    return top + (((bot - top) * fz) >> 8);
}

static void place_tree(int x, int z)
{
    int h = World_GetHeight(x, z);
    int trunk = 2 + (rng_next() & 1);
    if (h + trunk + 1 > WORLD_H)
        return;

    for (int i = 0; i < trunk; i++)
        blocks[x][h + i][z] = BLOCK_WOOD;

    // Feuillage : 3 x 3 au sommet du tronc, plus une croix au-dessus
    int top = h + trunk;
    for (int dx = -1; dx <= 1; dx++)
    {
        for (int dz = -1; dz <= 1; dz++)
        {
            int lx = x + dx, lz = z + dz;
            if (lx < 0 || lx >= WORLD_W || lz < 0 || lz >= WORLD_D)
                continue;
            if (blocks[lx][top - 1][lz] == BLOCK_AIR)
                blocks[lx][top - 1][lz] = BLOCK_LEAVES;
            if (top < WORLD_H && (dx == 0 || dz == 0)
                && blocks[lx][top][lz] == BLOCK_AIR)
                blocks[lx][top][lz] = BLOCK_LEAVES;
        }
    }
}

// ---------------------------------------------------------------------------
// Buissons a baies
// ---------------------------------------------------------------------------

// Parcourir les 4096 colonnes a chaque recherche de nourriture couterait
// cher : on garde la liste des buissons, mise a jour par World_SetBlock().
typedef struct {
    uint8_t x, y, z;
} Bush;

static Bush bushes[MAX_BUSHES];
static int bush_count;

// Temps moyen pour qu'un buisson donne des baies, en images : environ un
// jour et demi du jeu.
#define BUSH_GROW_FRAMES 35000

static bool is_bush(BlockType t)
{
    return t == BLOCK_BUSH || t == BLOCK_BUSH_EMPTY;
}

static void bush_add(int x, int y, int z)
{
    if (bush_count < MAX_BUSHES)
        bushes[bush_count++] = (Bush){ x, y, z };
}

static void bush_remove(int x, int y, int z)
{
    for (int i = 0; i < bush_count; i++)
    {
        if (bushes[i].x == x && bushes[i].y == y && bushes[i].z == z)
        {
            bushes[i] = bushes[--bush_count];
            return;
        }
    }
}

// Refait la liste a partir des blocs (nouveau monde ou partie chargee)
static void bush_rescan(void)
{
    bush_count = 0;
    for (int x = 0; x < WORLD_W; x++)
        for (int y = 0; y < WORLD_H; y++)
            for (int z = 0; z < WORLD_D; z++)
                if (is_bush(blocks[x][y][z]))
                    bush_add(x, y, z);
}

int World_BushCount(void)
{
    return bush_count;
}

void World_GetBush(int index, int *x, int *y, int *z)
{
    *x = bushes[index].x;
    *y = bushes[index].y;
    *z = bushes[index].z;
}

bool World_CanPlant(int x, int y, int z)
{
    if (bush_count >= MAX_BUSHES || y < 1 || y >= WORLD_H)
        return false;
    BlockType ground = World_GetBlock(x, y - 1, z);
    return World_GetBlock(x, y, z) == BLOCK_AIR
           && (ground == BLOCK_GRASS || ground == BLOCK_DIRT);
}

void World_GrowBushes(void)
{
    // Chaque buisson a une chance sur BUSH_GROW_FRAMES de murir par image :
    // un seul tirage suffit pour tous.
    int i = rand() % BUSH_GROW_FRAMES;
    if (i >= bush_count)
        return;
    const Bush *b = &bushes[i];
    if (blocks[b->x][b->y][b->z] == BLOCK_BUSH_EMPTY)
        World_SetBlock(b->x, b->y, b->z, BLOCK_BUSH);
}

// Quelques buissons pres du centre (la ou arrivent les villageois), et
// d'autres un peu partout.
static void place_bushes(void)
{
    int placed = 0;
    for (int tries = 0; tries < 600 && placed < 32; tries++)
    {
        int r = (placed < 8) ? 10 : WORLD_W / 2 - 1;
        int x = WORLD_W / 2 - r + rng_next() % (2 * r + 1);
        int z = WORLD_D / 2 - r + rng_next() % (2 * r + 1);
        int h = World_GetHeight(x, z);
        if (h > 0 && h < WORLD_H && blocks[x][h - 1][z] == BLOCK_GRASS
            && blocks[x][h][z] == BLOCK_AIR)
        {
            blocks[x][h][z] = BLOCK_BUSH;
            placed++;
        }
    }
}

static void mark_all_dirty(void)
{
    for (int cx = 0; cx < CHUNKS_X; cx++)
        for (int cz = 0; cz < CHUNKS_Z; cz++)
            chunks[cx][cz].dirty = true;
}

void World_Generate(uint32_t seed)
{
    rng_state = seed ? seed : 0x12345678;

    // Trois "octaves" : grandes collines, relief moyen, details
    static NoiseGrid big, mid, small;
    noise_init(&big, 16);
    noise_init(&mid, 8);
    noise_init(&small, 4);

    for (int x = 0; x < WORLD_W; x++)
    {
        for (int z = 0; z < WORLD_D; z++)
        {
            int n = (noise_sample(&big, x, z) * 4 + noise_sample(&mid, x, z) * 2
                     + noise_sample(&small, x, z)) / 7; // 0..255

            // La moyenne de plusieurs valeurs aleatoires reste proche de 128 :
            // on etire autour du milieu pour avoir plus de relief.
            n = 128 + (n - 128) * 2;
            if (n < 0)
                n = 0;
            if (n > 255)
                n = 255;

            // Hauteur entre 1 et WORLD_H - 3 (de la place pour les arbres)
            int h = 1 + (n * (WORLD_H - 3)) / 256;

            for (int y = 0; y < WORLD_H; y++)
            {
                BlockType t = BLOCK_AIR;
                if (y < h)
                {
                    if (y == h - 1)
                    {
                        if (h <= SEA_LEVEL)
                            t = BLOCK_SAND;
                        else if (h >= WORLD_H - 3)
                            t = BLOCK_SNOW;
                        else
                            t = BLOCK_GRASS;
                    }
                    else if (y >= h - 3)
                    {
                        t = (h <= SEA_LEVEL) ? BLOCK_SAND : BLOCK_DIRT;
                    }
                    else
                    {
                        t = BLOCK_STONE;
                    }
                }
                else if (y < SEA_LEVEL - 1)
                {
                    t = BLOCK_WATER;
                }
                blocks[x][y][z] = t;
            }
        }
    }

    // Des arbres sur l'herbe
    for (int i = 0; i < 70; i++)
    {
        int x = 1 + rng_next() % (WORLD_W - 2);
        int z = 1 + rng_next() % (WORLD_D - 2);
        int h = World_GetHeight(x, z);
        if (h > 0 && blocks[x][h - 1][z] == BLOCK_GRASS
            && blocks[x][h][z] == BLOCK_AIR)
            place_tree(x, z);
    }

    place_bushes();
    bush_rescan();

    mark_all_dirty();
    World_Update();
}

BlockType World_GetBlock(int x, int y, int z)
{
    if (x < 0 || x >= WORLD_W || y < 0 || y >= WORLD_H || z < 0 || z >= WORLD_D)
        return BLOCK_AIR;
    return blocks[x][y][z];
}

static void mark_dirty(int x, int z)
{
    if (x < 0 || x >= WORLD_W || z < 0 || z >= WORLD_D)
        return;
    chunks[x / CHUNK_SIZE][z / CHUNK_SIZE].dirty = true;
}

void World_SetBlock(int x, int y, int z, BlockType type)
{
    if (x < 0 || x >= WORLD_W || y < 0 || y >= WORLD_H || z < 0 || z >= WORLD_D)
        return;

    // Un trou sous le niveau de la mer se remplit d'eau si de l'eau le touche
    if (type == BLOCK_AIR && y < SEA_LEVEL - 1)
    {
        static const int n[5][3] = {
            {1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {0, 1, 0}
        };
        for (int i = 0; i < 5; i++)
        {
            if (World_GetBlock(x + n[i][0], y + n[i][1], z + n[i][2])
                == BLOCK_WATER)
            {
                type = BLOCK_WATER;
                break;
            }
        }
    }

    BlockType old = blocks[x][y][z];
    blocks[x][y][z] = type;
    if (is_bush(old) && !is_bush(type))
        bush_remove(x, y, z);
    else if (!is_bush(old) && is_bush(type))
        bush_add(x, y, z);

    // Le chunk du bloc, et ses voisins si le bloc est sur un bord
    mark_dirty(x, z);
    mark_dirty(x - 1, z);
    mark_dirty(x + 1, z);
    mark_dirty(x, z - 1);
    mark_dirty(x, z + 1);
}

// Les blocs sont lus et ecrits par petits morceaux qui passent par un tampon
// separe : un gros fread()/fwrite() peut etre transfere directement par DMA
// depuis/vers le tableau, ce qui pose des problemes de cache sur certaines
// cartes (et dans certains emulateurs).
#define IO_CHUNK 1000

bool World_Save(FILE *f)
{
    static uint8_t buf[IO_CHUNK];
    const uint8_t *src = &blocks[0][0][0];
    size_t left = sizeof(blocks);
    while (left > 0)
    {
        size_t n = left < IO_CHUNK ? left : IO_CHUNK;
        memcpy(buf, src, n);
        if (fwrite(buf, 1, n, f) != n)
            return false;
        src += n;
        left -= n;
    }
    return true;
}

bool World_Load(FILE *f)
{
    static uint8_t buf[IO_CHUNK];
    uint8_t *dst = &blocks[0][0][0];
    size_t left = sizeof(blocks);
    while (left > 0)
    {
        size_t n = left < IO_CHUNK ? left : IO_CHUNK;
        if (fread(buf, 1, n, f) != n)
            return false;
        memcpy(dst, buf, n);
        dst += n;
        left -= n;
    }
    for (int x = 0; x < WORLD_W; x++)
        for (int y = 0; y < WORLD_H; y++)
            for (int z = 0; z < WORLD_D; z++)
                if (blocks[x][y][z] >= BLOCK_COUNT)
                    blocks[x][y][z] = BLOCK_AIR;
    bush_rescan();
    mark_all_dirty();
    World_Update();
    return true;
}

int World_GetHeight(int x, int z)
{
    if (x < 0 || x >= WORLD_W || z < 0 || z >= WORLD_D)
        return 0;
    for (int y = WORLD_H - 1; y >= 0; y--)
    {
        BlockType t = blocks[x][y][z];
        if (t != BLOCK_AIR && t != BLOCK_LEAVES)
            return y + 1;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Lancer de rayon (pour viser un bloc au stylet)
// ---------------------------------------------------------------------------

bool World_Raycast(const Ray *ray, int *bx, int *by, int *bz, float *t_out,
                   int normal[3])
{
    // Algorithme "DDA" d'Amanatides & Woo : on avance de case en case le long
    // du rayon en franchissant a chaque fois la frontiere la plus proche.
    int pos[3], step[3];
    float t_max[3], t_delta[3];

    for (int i = 0; i < 3; i++)
    {
        float o = ray->o[i], d = ray->d[i];
        pos[i] = (int)floorf(o);
        if (d > 0.0f)
        {
            step[i] = 1;
            t_delta[i] = 1.0f / d;
            t_max[i] = (pos[i] + 1 - o) / d;
        }
        else if (d < 0.0f)
        {
            step[i] = -1;
            t_delta[i] = -1.0f / d;
            t_max[i] = (o - pos[i]) / -d;
        }
        else
        {
            step[i] = 0;
            t_delta[i] = 1e30f;
            t_max[i] = 1e30f;
        }
    }

    float t = 0.0f;
    int last_axis = -1; // axe de la derniere frontiere franchie
    for (int iter = 0; iter < 512; iter++)
    {
        BlockType b = World_GetBlock(pos[0], pos[1], pos[2]);
        if (b != BLOCK_AIR)
        {
            *bx = pos[0];
            *by = pos[1];
            *bz = pos[2];
            *t_out = t;
            if (normal != NULL)
            {
                normal[0] = normal[1] = normal[2] = 0;
                // On est entre dans le bloc par la face opposee au pas
                if (last_axis >= 0)
                    normal[last_axis] = -step[last_axis];
            }
            return true;
        }

        // Sous le monde : abandon
        if (pos[1] < 0 && step[1] <= 0)
            return false;

        int axis = 0;
        if (t_max[1] < t_max[axis])
            axis = 1;
        if (t_max[2] < t_max[axis])
            axis = 2;

        t = t_max[axis];
        last_axis = axis;
        pos[axis] += step[axis];
        t_max[axis] += t_delta[axis];
    }

    return false;
}

// ---------------------------------------------------------------------------
// Maillage des chunks (display lists)
// ---------------------------------------------------------------------------

// Couleurs de base (RGB 0..31) de chaque type de bloc.
static const uint8_t block_rgb[BLOCK_COUNT][3] = {
    [BLOCK_AIR]    = {  0,  0,  0 },
    [BLOCK_GRASS]  = {  9, 22,  6 },
    [BLOCK_DIRT]   = { 18, 12,  6 },
    [BLOCK_STONE]  = { 16, 16, 17 },
    [BLOCK_SAND]   = { 28, 26, 16 },
    [BLOCK_WATER]  = {  5, 12, 28 },
    [BLOCK_SNOW]   = { 29, 30, 31 },
    [BLOCK_WOOD]   = { 15,  9,  4 },
    [BLOCK_LEAVES] = {  5, 17,  5 },
    [BLOCK_PLANKS] = { 25, 17,  9 },
    [BLOCK_BUSH]   = { 27,  5,  8 },
    [BLOCK_BUSH_EMPTY] = {  8, 19,  6 },
};

uint16_t World_BlockColor(BlockType type)
{
    if (type >= BLOCK_COUNT)
        return 0;
    return RGB15(block_rgb[type][0], block_rgb[type][1], block_rgb[type][2]);
}

// Faux eclairage : chaque orientation de face a sa propre luminosite (sur 16).
enum { FACE_TOP, FACE_PX, FACE_NX, FACE_PZ, FACE_NZ, FACE_COUNT };
static const int face_light[FACE_COUNT] = { 16, 13, 11, 12, 9 };

// Sommets des faces (en blocs), dans le sens anti-horaire vu de l'exterieur.
// Pour les faces laterales, y = 1 designe le haut de la pile fusionnee.
static const int8_t face_verts[FACE_COUNT][4][3] = {
    [FACE_TOP] = { {0, 1, 0}, {0, 1, 1}, {1, 1, 1}, {1, 1, 0} },
    [FACE_PX]  = { {1, 0, 0}, {1, 1, 0}, {1, 1, 1}, {1, 0, 1} },
    [FACE_NX]  = { {0, 0, 0}, {0, 0, 1}, {0, 1, 1}, {0, 1, 0} },
    [FACE_PZ]  = { {0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1} },
    [FACE_NZ]  = { {0, 0, 0}, {0, 1, 0}, {1, 1, 0}, {1, 0, 0} },
};
static const int8_t face_dir[FACE_COUNT][3] = {
    [FACE_TOP] = { 0, 1, 0 },
    [FACE_PX]  = { 1, 0, 0 },
    [FACE_NX]  = { -1, 0, 0 },
    [FACE_PZ]  = { 0, 0, 1 },
    [FACE_NZ]  = { 0, 0, -1 },
};

#define MAX_CHUNK_QUADS 1200

// Une face en attente, avant d'etre rangee dans la liste de sa texture
typedef struct {
    uint8_t tex;
    uint16_t color;
    int16_t v[4][3];  // sommets (v16, relatifs au coin du chunk)
    int16_t uv[4][2]; // coordonnees de texture (pixels)
} PendingQuad;

static PendingQuad pending[MAX_CHUNK_QUADS];

// Mots par quad : 3 mots de commandes + couleur + 4 x (texcoord + 2 sommet)
#define WORDS_PER_QUAD 16

// Liste de travail ; la liste definitive est copiee a la bonne taille.
static uint32_t scratch[1 + 2 + MAX_CHUNK_QUADS * WORDS_PER_QUAD + 1];

static bool face_visible(BlockType self, BlockType other)
{
    if (other == BLOCK_AIR)
        return true;
    // Les feuilles laissent voir ce qui est derriere elles.
    if (other == BLOCK_LEAVES && self != BLOCK_LEAVES)
        return true;
    return false;
}

static int clamp31(int v)
{
    return v < 0 ? 0 : (v > 31 ? 31 : v);
}

#define TEXCOORD(q, i) TEXTURE_PACK(inttot16((q)->uv[i][0]), inttot16((q)->uv[i][1]))

static uint32_t *emit_quad(uint32_t *p, const PendingQuad *q)
{
    *p++ = FIFO_COMMAND_PACK(FIFO_COLOR, FIFO_TEX_COORD, FIFO_VERTEX16,
                             FIFO_TEX_COORD);
    *p++ = q->color;
    *p++ = TEXCOORD(q, 0);
    *p++ = VERTEX_PACK(q->v[0][0], q->v[0][1]);
    *p++ = (uint16_t)q->v[0][2];
    *p++ = TEXCOORD(q, 1);

    *p++ = FIFO_COMMAND_PACK(FIFO_VERTEX16, FIFO_TEX_COORD, FIFO_VERTEX16,
                             FIFO_TEX_COORD);
    *p++ = VERTEX_PACK(q->v[1][0], q->v[1][1]);
    *p++ = (uint16_t)q->v[1][2];
    *p++ = TEXCOORD(q, 2);
    *p++ = VERTEX_PACK(q->v[2][0], q->v[2][1]);
    *p++ = (uint16_t)q->v[2][2];
    *p++ = TEXCOORD(q, 3);

    *p++ = FIFO_COMMAND_PACK(FIFO_VERTEX16, FIFO_NOP, FIFO_NOP, FIFO_NOP);
    *p++ = VERTEX_PACK(q->v[3][0], q->v[3][1]);
    *p++ = (uint16_t)q->v[3][2];
    return p;
}

// Couleur des sommets : un gris qui assombrit la texture selon
// l'orientation de la face (faux eclairage).
static uint16_t face_shade(int f, int shade_offset)
{
    int l = clamp31((31 * face_light[f]) / 16 - shade_offset);
    return RGB15(l, l, l);
}

static void build_chunk(int cx, int cz)
{
    Chunk *c = &chunks[cx][cz];
    int quads = 0;
    int max_y = 0;

    int x0 = cx * CHUNK_SIZE, z0 = cz * CHUNK_SIZE;

    for (int lx = 0; lx < CHUNK_SIZE; lx++)
    {
        for (int lz = 0; lz < CHUNK_SIZE; lz++)
        {
            int x = x0 + lx, z = z0 + lz;

            for (int y = 0; y < WORLD_H; y++)
            {
                if (blocks[x][y][z] != BLOCK_AIR && y + 1 > max_y)
                    max_y = y + 1;
            }

            // Faces du dessus : une par bloc, avec un leger damier pour
            // distinguer les blocs entre eux.
            for (int y = 0; y < WORLD_H; y++)
            {
                BlockType t = blocks[x][y][z];
                if (t == BLOCK_AIR)
                    continue;
                if (!face_visible(t, World_GetBlock(x, y + 1, z)))
                    continue;
                if (quads >= MAX_CHUNK_QUADS)
                    goto done;

                PendingQuad *q = &pending[quads++];
                q->tex = Textures_ForFace(t, true);
                q->color = face_shade(FACE_TOP, (x + z) & 1);
                for (int i = 0; i < 4; i++)
                {
                    int vx = face_verts[FACE_TOP][i][0];
                    int vz = face_verts[FACE_TOP][i][2];
                    q->v[i][0] = (lx + vx) * BLOCK_SIZE;
                    q->v[i][1] = (y + 1) * BLOCK_SIZE;
                    q->v[i][2] = (lz + vz) * BLOCK_SIZE;
                    // L'eau est un peu plus basse que les autres blocs
                    if (t == BLOCK_WATER)
                        q->v[i][1] -= BLOCK_SIZE / 8;
                    q->uv[i][0] = vx * TEX_SIZE;
                    q->uv[i][1] = vz * TEX_SIZE;
                }
            }

            // Faces laterales : les blocs identiques empiles sont fusionnes
            // (la texture se repete sur la hauteur).
            for (int f = FACE_PX; f < FACE_COUNT; f++)
            {
                int y = 0;
                while (y < WORLD_H)
                {
                    BlockType t = blocks[x][y][z];
                    if (t == BLOCK_AIR
                        || !face_visible(t, World_GetBlock(x + face_dir[f][0], y,
                                                           z + face_dir[f][2])))
                    {
                        y++;
                        continue;
                    }

                    int y_start = y;
                    while (y < WORLD_H && blocks[x][y][z] == t
                           && face_visible(t, World_GetBlock(x + face_dir[f][0], y,
                                                             z + face_dir[f][2])))
                        y++;

                    if (quads >= MAX_CHUNK_QUADS)
                        goto done;

                    PendingQuad *q = &pending[quads++];
                    q->tex = Textures_ForFace(t, false);
                    q->color = face_shade(f, 0);
                    for (int i = 0; i < 4; i++)
                    {
                        int vx = face_verts[f][i][0];
                        int vy = face_verts[f][i][1];
                        int vz = face_verts[f][i][2];
                        q->v[i][0] = (lx + vx) * BLOCK_SIZE;
                        q->v[i][1] = (vy ? y : y_start) * BLOCK_SIZE;
                        q->v[i][2] = (lz + vz) * BLOCK_SIZE;
                        // Horizontal : x ou z selon la face ; vertical : 0 en
                        // haut de la pile
                        int horiz = (f == FACE_PX || f == FACE_NX) ? vz : vx;
                        q->uv[i][0] = horiz * TEX_SIZE;
                        q->uv[i][1] = vy ? 0 : (y - y_start) * TEX_SIZE;
                    }
                }
            }
        }
    }

done:
    for (int t = 0; t < TEX_COUNT; t++)
    {
        free(c->list[t]);
        c->list[t] = NULL;
    }
    c->quads = quads;
    c->max_y = max_y;
    c->dirty = false;

    // Une display list par texture
    for (int t = 0; t < TEX_COUNT; t++)
    {
        uint32_t *p = &scratch[1];
        int n = 0;

        *p++ = FIFO_COMMAND_PACK(FIFO_BEGIN, FIFO_NOP, FIFO_NOP, FIFO_NOP);
        *p++ = GL_QUADS;
        for (int i = 0; i < quads; i++)
        {
            if (pending[i].tex != t)
                continue;
            p = emit_quad(p, &pending[i]);
            n++;
        }
        *p++ = FIFO_COMMAND_PACK(FIFO_END, FIFO_NOP, FIFO_NOP, FIFO_NOP);
        scratch[0] = p - &scratch[1];

        if (n == 0)
            continue;

        size_t bytes = (scratch[0] + 1) * sizeof(uint32_t);
        c->list[t] = malloc(bytes);
        if (c->list[t] != NULL)
            memcpy(c->list[t], scratch, bytes);
    }
}

void World_Update(void)
{
    for (int cx = 0; cx < CHUNKS_X; cx++)
        for (int cz = 0; cz < CHUNKS_Z; cz++)
            if (chunks[cx][cz].dirty)
                build_chunk(cx, cz);
}

// ---------------------------------------------------------------------------
// Affichage
// ---------------------------------------------------------------------------

// Le chunk (boite min..max, en blocs) est-il dans le champ de la camera ?
// On teste les 8 coins contre les 5 plans du champ de vision : si tous les
// coins sont du mauvais cote d'un meme plan, le chunk est invisible.
static bool box_visible(const ViewInfo *v, const float mn[3], const float mx[3])
{
    int out_left = 0, out_right = 0, out_bottom = 0, out_top = 0, out_near = 0;

    for (int i = 0; i < 8; i++)
    {
        float c[3] = {
            (i & 1) ? mx[0] : mn[0],
            (i & 2) ? mx[1] : mn[1],
            (i & 4) ? mx[2] : mn[2],
        };
        float d[3] = { c[0] - v->eye[0], c[1] - v->eye[1], c[2] - v->eye[2] };
        float z = d[0] * v->fwd[0] + d[1] * v->fwd[1] + d[2] * v->fwd[2];
        float x = d[0] * v->right[0] + d[1] * v->right[1] + d[2] * v->right[2];
        float y = d[0] * v->up[0] + d[1] * v->up[1] + d[2] * v->up[2];

        if (z < 0.2f)
            out_near++;
        if (x < -z * v->tan_x)
            out_left++;
        if (x > z * v->tan_x)
            out_right++;
        if (y < -z * v->tan_y)
            out_bottom++;
        if (y > z * v->tan_y)
            out_top++;
    }

    return !(out_near == 8 || out_left == 8 || out_right == 8
             || out_bottom == 8 || out_top == 8);
}

// Budget de quads pour le terrain (1536 au maximum pour tout l'ecran, on
// garde une marge pour les villageois et l'interface).
#define QUAD_BUDGET 1380

void World_Draw(const ViewInfo *view)
{
    // Liste des chunks visibles, triee du plus proche au plus lointain
    static int order[CHUNKS_X * CHUNKS_Z];
    static float dist[CHUNKS_X * CHUNKS_Z];
    int count = 0;

    for (int cx = 0; cx < CHUNKS_X; cx++)
    {
        for (int cz = 0; cz < CHUNKS_Z; cz++)
        {
            Chunk *c = &chunks[cx][cz];
            if (c->quads == 0)
                continue;

            float mn[3] = { cx * CHUNK_SIZE, 0, cz * CHUNK_SIZE };
            float mx[3] = { mn[0] + CHUNK_SIZE, c->max_y, mn[2] + CHUNK_SIZE };
            if (!box_visible(view, mn, mx))
                continue;

            float dx = mn[0] + CHUNK_SIZE / 2 - view->focus[0];
            float dz = mn[2] + CHUNK_SIZE / 2 - view->focus[2];
            float d = dx * dx + dz * dz;

            // Tri par insertion (64 chunks au maximum)
            int i = count++;
            while (i > 0 && dist[i - 1] > d)
            {
                order[i] = order[i - 1];
                dist[i] = dist[i - 1];
                i--;
            }
            order[i] = cx * CHUNKS_Z + cz;
            dist[i] = d;
        }
    }

    // Pas de lumiere materielle : la couleur de chaque face est deja calculee.
    // Le mode "toon" y ajoute la lumiere du jour ou de la nuit (daynight.c).
    NE_PolyFormat(31, 0, 0, NE_CULL_BACK,
                  NE_FOG_ENABLE | NE_TOON_HIGHLIGHT_SHADING);

    // Choix des chunks dans le budget, du plus proche au plus lointain
    static int selected[CHUNKS_X * CHUNKS_Z];
    int n_sel = 0;
    drawn_quads = 0;
    for (int i = 0; i < count; i++)
    {
        int cx = order[i] / CHUNKS_Z, cz = order[i] % CHUNKS_Z;
        Chunk *c = &chunks[cx][cz];
        if (drawn_quads + c->quads > QUAD_BUDGET)
            continue; // trop loin pour le budget : on essaie les suivants
        selected[n_sel++] = order[i];
        drawn_quads += c->quads;
    }
    drawn_chunks = n_sel;

    // Une passe par texture
    for (int t = 0; t < TEX_COUNT; t++)
    {
        bool used = false;
        for (int i = 0; i < n_sel; i++)
        {
            Chunk *c = &chunks[selected[i] / CHUNKS_Z][selected[i] % CHUNKS_Z];
            if (c->list[t] == NULL)
                continue;
            if (!used)
            {
                Textures_Use(t);
                used = true;
            }

            int cx = selected[i] / CHUNKS_Z, cz = selected[i] % CHUNKS_Z;
            glPushMatrix();
            glTranslatef32(BLOCKS_TO_F32(cx * CHUNK_SIZE), 0,
                           BLOCKS_TO_F32(cz * CHUNK_SIZE));
            NE_DisplayListDrawDefault(c->list[t]);
            glPopMatrix(1);
        }
    }
    Textures_Use(TEX_COUNT); // pas de texture pour la suite
}

int World_GetDrawnQuads(void)
{
    return drawn_quads;
}

int World_GetDrawnChunks(void)
{
    return drawn_chunks;
}

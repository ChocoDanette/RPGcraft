// RPGcraft - monde de blocs (voxels)
//
// Le terrain est stocke dans un tableau 3D de blocs. Pour l'afficher, on
// construit une "display list" : une liste de commandes pretes a etre envoyees
// au GPU de la DS par DMA. On ne garde que les faces visibles (celles qui
// touchent de l'air), ce qui reste bien en dessous de la limite materielle
// de 2048 polygones par image.

#include <math.h>

#include <nds.h>
#include <NEMain.h>

#include "world.h"

static uint8_t blocks[WORLD_W][WORLD_H][WORLD_D];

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

// Bruit de valeur : une grille grossiere de valeurs aleatoires (0..255),
// interpolee entre les points.
#define NOISE_CELLS 5 // (16 / 4) + 1 points pour une cellule de 4 blocs

static int noise_interp(uint8_t grid[NOISE_CELLS][NOISE_CELLS], int cell,
                        int x, int z)
{
    int gx = x / cell, gz = z / cell;
    int fx = ((x % cell) * 256) / cell; // 0..255
    int fz = ((z % cell) * 256) / cell;

    // Lissage "smoothstep" : 3t^2 - 2t^3
    fx = (fx * fx * (768 - 2 * fx)) >> 16;
    fz = (fz * fz * (768 - 2 * fz)) >> 16;

    int a = grid[gx][gz], b = grid[gx + 1][gz];
    int c = grid[gx][gz + 1], d = grid[gx + 1][gz + 1];
    int top = a + (((b - a) * fx) >> 8);
    int bot = c + (((d - c) * fx) >> 8);
    return top + (((bot - top) * fz) >> 8);
}

static void place_tree(int x, int z)
{
    int h = World_GetHeight(x, z);
    if (h + 3 > WORLD_H)
        return;

    for (int i = 0; i < 2; i++)
        blocks[x][h + i][z] = BLOCK_WOOD;

    for (int dx = -1; dx <= 1; dx++)
    {
        for (int dz = -1; dz <= 1; dz++)
        {
            int lx = x + dx, lz = z + dz;
            if (lx < 0 || lx >= WORLD_W || lz < 0 || lz >= WORLD_D)
                continue;
            if (blocks[lx][h + 2][lz] == BLOCK_AIR)
                blocks[lx][h + 2][lz] = BLOCK_LEAVES;
        }
    }
}

void World_Generate(uint32_t seed)
{
    rng_state = seed ? seed : 0x12345678;

    uint8_t coarse[NOISE_CELLS][NOISE_CELLS];
    for (int i = 0; i < NOISE_CELLS; i++)
        for (int j = 0; j < NOISE_CELLS; j++)
            coarse[i][j] = rng_next() & 0xFF;

    // Deuxieme octave plus fine (cellules de 2 blocs) pour du relief.
    uint8_t fine[9][9];
    for (int i = 0; i < 9; i++)
        for (int j = 0; j < 9; j++)
            fine[i][j] = rng_next() & 0xFF;

    for (int x = 0; x < WORLD_W; x++)
    {
        for (int z = 0; z < WORLD_D; z++)
        {
            int n = noise_interp(coarse, 4, x, z) * 3;

            // Interpolation sur la grille fine (cellule 2)
            int gx = x / 2, gz = z / 2;
            int f = (fine[gx][gz] + fine[gx + 1][gz] + fine[gx][gz + 1]
                     + fine[gx + 1][gz + 1]) / 4;
            n = (n + f) / 4; // 0..255

            // La moyenne de plusieurs valeurs aleatoires reste proche de 128 :
            // on etire autour du milieu pour avoir plus de relief.
            n = 128 + (n - 128) * 2;
            if (n < 0)
                n = 0;
            if (n > 255)
                n = 255;

            // Hauteur entre 1 et WORLD_H - 2 (on garde de la place pour
            // les arbres)
            int h = 1 + (n * (WORLD_H - 2)) / 256;

            for (int y = 0; y < WORLD_H; y++)
            {
                BlockType t = BLOCK_AIR;
                if (y < h)
                {
                    if (y == h - 1)
                    {
                        if (h <= 2)
                            t = BLOCK_SAND;
                        else if (h >= WORLD_H - 2)
                            t = BLOCK_SNOW;
                        else
                            t = BLOCK_GRASS;
                    }
                    else if (y >= h - 3)
                    {
                        t = BLOCK_DIRT;
                    }
                    else
                    {
                        t = BLOCK_STONE;
                    }
                }
                else if (y < 2)
                {
                    t = BLOCK_WATER; // niveau de la mer
                }
                blocks[x][y][z] = t;
            }
        }
    }

    // Quelques arbres sur l'herbe
    for (int i = 0; i < 6; i++)
    {
        int x = 1 + rng_next() % (WORLD_W - 2);
        int z = 1 + rng_next() % (WORLD_D - 2);
        int h = World_GetHeight(x, z);
        if (h > 0 && blocks[x][h - 1][z] == BLOCK_GRASS)
            place_tree(x, z);
    }

    World_BuildMesh();
}

BlockType World_GetBlock(int x, int y, int z)
{
    if (x < 0 || x >= WORLD_W || y < 0 || y >= WORLD_H || z < 0 || z >= WORLD_D)
        return BLOCK_AIR;
    return blocks[x][y][z];
}

void World_SetBlock(int x, int y, int z, BlockType type)
{
    if (x < 0 || x >= WORLD_W || y < 0 || y >= WORLD_H || z < 0 || z >= WORLD_D)
        return;
    blocks[x][y][z] = type;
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

bool World_Raycast(const Ray *ray, int *bx, int *by, int *bz, float *t_out)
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
    for (int iter = 0; iter < 256; iter++)
    {
        BlockType b = World_GetBlock(pos[0], pos[1], pos[2]);
        if (b != BLOCK_AIR)
        {
            *bx = pos[0];
            *by = pos[1];
            *bz = pos[2];
            *t_out = t;
            return true;
        }

        // Sous le monde, ou trop loin : abandon
        if (pos[1] < 0 && step[1] <= 0)
            return false;

        int axis = 0;
        if (t_max[1] < t_max[axis])
            axis = 1;
        if (t_max[2] < t_max[axis])
            axis = 2;

        t = t_max[axis];
        pos[axis] += step[axis];
        t_max[axis] += t_delta[axis];
    }

    return false;
}

// ---------------------------------------------------------------------------
// Maillage (display list)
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
};

// Faux eclairage : chaque orientation de face a sa propre luminosite (sur 16).
enum { FACE_TOP, FACE_PX, FACE_NX, FACE_PZ, FACE_NZ, FACE_COUNT };
static const int face_light[FACE_COUNT] = { 16, 13, 11, 12, 9 };

// Sommets des faces (en blocs), dans le sens anti-horaire vu de l'exterieur.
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

// Le GPU accepte au plus 2048 polygones par image. On garde de la marge pour
// les villageois, l'interface, etc.
#define MAX_QUADS 1600
// Mots par quad : 1 (commandes) + 1 (couleur) + 3*2 (sommets) + 1 + 2
#define WORDS_PER_QUAD 11

// [0] = nombre de mots, puis BEGIN, quads, END
static uint32_t display_list[1 + 2 + MAX_QUADS * WORDS_PER_QUAD + 1];
static int quad_count;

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

void World_BuildMesh(void)
{
    uint32_t *p = &display_list[1];

    *p++ = FIFO_COMMAND_PACK(FIFO_BEGIN, FIFO_NOP, FIFO_NOP, FIFO_NOP);
    *p++ = GL_QUADS;

    quad_count = 0;

    for (int x = 0; x < WORLD_W; x++)
    {
        for (int y = 0; y < WORLD_H; y++)
        {
            for (int z = 0; z < WORLD_D; z++)
            {
                BlockType t = blocks[x][y][z];
                if (t == BLOCK_AIR)
                    continue;

                for (int f = 0; f < FACE_COUNT; f++)
                {
                    BlockType n = World_GetBlock(x + face_dir[f][0],
                                                 y + face_dir[f][1],
                                                 z + face_dir[f][2]);
                    if (!face_visible(t, n))
                        continue;

                    if (quad_count >= MAX_QUADS)
                        goto done;

                    // Couleur : base * lumiere de la face, avec un leger
                    // damier pour distinguer les blocs entre eux.
                    int light = face_light[f];
                    int checker = ((x + y + z) & 1) ? 1 : 0;
                    int r = clamp31((block_rgb[t][0] * light) / 16 - checker);
                    int g = clamp31((block_rgb[t][1] * light) / 16 - checker);
                    int b = clamp31((block_rgb[t][2] * light) / 16 - checker);

                    int16_t vx[4], vy[4], vz[4];
                    for (int v = 0; v < 4; v++)
                    {
                        vx[v] = (x + face_verts[f][v][0] - WORLD_W / 2) * BLOCK_SIZE;
                        vy[v] = (y + face_verts[f][v][1]) * BLOCK_SIZE;
                        vz[v] = (z + face_verts[f][v][2] - WORLD_D / 2) * BLOCK_SIZE;
                    }

                    // L'eau est un peu plus basse que les autres blocs
                    if (t == BLOCK_WATER && f == FACE_TOP)
                    {
                        for (int v = 0; v < 4; v++)
                            vy[v] -= BLOCK_SIZE / 8;
                    }

                    *p++ = FIFO_COMMAND_PACK(FIFO_COLOR, FIFO_VERTEX16,
                                             FIFO_VERTEX16, FIFO_VERTEX16);
                    *p++ = RGB15(r, g, b);
                    for (int v = 0; v < 3; v++)
                    {
                        *p++ = VERTEX_PACK(vx[v], vy[v]);
                        *p++ = (uint16_t)vz[v];
                    }
                    *p++ = FIFO_COMMAND_PACK(FIFO_VERTEX16, FIFO_NOP,
                                             FIFO_NOP, FIFO_NOP);
                    *p++ = VERTEX_PACK(vx[3], vy[3]);
                    *p++ = (uint16_t)vz[3];

                    quad_count++;
                }
            }
        }
    }

done:
    *p++ = FIFO_COMMAND_PACK(FIFO_END, FIFO_NOP, FIFO_NOP, FIFO_NOP);

    display_list[0] = (p - &display_list[1]);
}

void World_Draw(void)
{
    // Pas de lumiere materielle : la couleur de chaque face est deja calculee.
    NE_PolyFormat(31, 0, 0, NE_CULL_BACK, 0);
    NE_DisplayListDrawDefault(display_list);
}

int World_GetQuadCount(void)
{
    return quad_count;
}

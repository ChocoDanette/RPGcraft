// RPGcraft - chantiers en zone

#include <stdlib.h>

#include <nds.h>
#include <NEMain.h>

#include "villager.h"
#include "zone.h"
#include "world.h"

typedef struct {
    bool used;
    ZoneType type;
    int x0, z0, x1, z1; // rectangle (inclus), x0 <= x1, z0 <= z1
    int y;              // niveau (voir zone.h)
    BlockType material;
    int remaining;      // blocs restants (mis a jour par Zones_Update)
} Zone;

static Zone zones[MAX_ZONES];

static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }

bool Zones_Add(ZoneType type, int x0, int z0, int x1, int z1, int y,
               BlockType material)
{
    for (int i = 0; i < MAX_ZONES; i++)
    {
        Zone *zn = &zones[i];
        if (zn->used)
            continue;

        zn->x0 = imax(0, imin(x0, x1));
        zn->x1 = imin(WORLD_W - 1, imax(x0, x1));
        zn->z0 = imax(0, imin(z0, z1));
        zn->z1 = imin(WORLD_D - 1, imax(z0, z1));
        // Taille limitee pour garder la recherche de travail rapide
        if (zn->x1 - zn->x0 >= ZONE_MAX_SIDE)
            zn->x1 = zn->x0 + ZONE_MAX_SIDE - 1;
        if (zn->z1 - zn->z0 >= ZONE_MAX_SIDE)
            zn->z1 = zn->z0 + ZONE_MAX_SIDE - 1;
        zn->y = imax(0, imin(WORLD_H - 1, y));
        zn->type = type;
        zn->material = material;
        zn->used = true;
        zn->remaining = 1;
        return true;
    }
    return false;
}

void Zones_Clear(void)
{
    for (int i = 0; i < MAX_ZONES; i++)
        zones[i].used = false;
}

bool Zones_Save(FILE *f)
{
    return fwrite(zones, sizeof(zones), 1, f) == 1;
}

bool Zones_Load(FILE *f)
{
    if (fread(zones, sizeof(zones), 1, f) != 1)
    {
        Zones_Clear();
        return false;
    }
    for (int i = 0; i < MAX_ZONES; i++)
    {
        Zone *zn = &zones[i];
        if (zn->x0 < 0 || zn->x1 >= WORLD_W || zn->z0 < 0 || zn->z1 >= WORLD_D
            || zn->y < 0 || zn->y >= WORLD_H || zn->material >= BLOCK_COUNT)
            zn->used = false;
    }
    return true;
}

int Zones_Count(void)
{
    int n = 0;
    for (int i = 0; i < MAX_ZONES; i++)
        if (zones[i].used)
            n++;
    return n;
}

// Ce bloc est-il encore a miner dans cette zone ?
static bool mine_target(const Zone *zn, int x, int y, int z)
{
    if (y < zn->y)
        return false;
    BlockType t = World_GetBlock(x, y, z);
    return t != BLOCK_AIR && t != BLOCK_WATER;
}

// Cette case est-elle encore a remplir dans cette zone ?
static bool build_target(const Zone *zn, int x, int y, int z)
{
    if (y != zn->y)
        return false;
    if (zn->material == BLOCK_BUSH_EMPTY)
        return World_CanPlant(x, y, z); // les autres cases sont ignorees
    BlockType t = World_GetBlock(x, y, z);
    return t == BLOCK_AIR || t == BLOCK_WATER;
}

int Zones_Update(void)
{
    int total = 0;
    for (int i = 0; i < MAX_ZONES; i++)
    {
        Zone *zn = &zones[i];
        if (!zn->used)
            continue;

        int n = 0;
        for (int x = zn->x0; x <= zn->x1; x++)
        {
            for (int z = zn->z0; z <= zn->z1; z++)
            {
                if (zn->type == ZONE_MINE)
                {
                    for (int y = zn->y; y < WORLD_H; y++)
                        if (mine_target(zn, x, y, z))
                            n++;
                }
                else if (build_target(zn, x, zn->y, z))
                {
                    n++;
                }
            }
        }
        zn->remaining = n;
        if (n == 0)
            zn->used = false; // termine
        total += n;
    }
    return total;
}

int Zones_FindWork(int vx, int vz, bool (*claimed)(int x, int y, int z),
                   ZoneWork *out, int max)
{
    int count = 0;
    int dist[8];
    if (max > 8)
        max = 8;

    for (int i = 0; i < MAX_ZONES; i++)
    {
        Zone *zn = &zones[i];
        if (!zn->used)
            continue;

        // Construction : il faut avoir le materiau en stock
        if (zn->type == ZONE_BUILD
            && Villagers_GetStock(Villagers_StockFor(zn->material)) <= 0)
            continue;

        for (int x = zn->x0; x <= zn->x1; x++)
        {
            for (int z = zn->z0; z <= zn->z1; z++)
            {
                int y = -1;
                if (zn->type == ZONE_MINE)
                {
                    // On creuse de haut en bas : seul le bloc le plus haut
                    // de la colonne est disponible.
                    for (int yy = WORLD_H - 1; yy >= zn->y; yy--)
                    {
                        if (mine_target(zn, x, yy, z))
                        {
                            y = yy;
                            break;
                        }
                    }
                }
                else if (build_target(zn, x, zn->y, z))
                {
                    y = zn->y;
                }
                if (y < 0 || claimed(x, y, z))
                    continue;

                // Insertion dans la liste triee des plus proches
                int d = abs(x - vx) + abs(z - vz);
                if (count == max && d >= dist[count - 1])
                    continue;
                int k = (count < max) ? count++ : max - 1;
                while (k > 0 && dist[k - 1] > d)
                {
                    dist[k] = dist[k - 1];
                    out[k] = out[k - 1];
                    k--;
                }
                dist[k] = d;
                out[k].build = (zn->type == ZONE_BUILD);
                out[k].x = x;
                out[k].y = y;
                out[k].z = z;
                out[k].material = zn->material;
            }
        }
    }
    return count;
}

// ---------------------------------------------------------------------------
// Dessin
// ---------------------------------------------------------------------------

// Boite translucide de (x0, y0, z0) a (x1, y1, z1), en blocs (sans le
// dessous). Coordonnees du monde : on passe par une translation, car les
// sommets v16 sont limites a +/- 8 unites (16 blocs).
static void draw_volume(float x0, float y0, float z0, float x1, float y1,
                        float z1, uint16_t color)
{
    glPushMatrix();
    glTranslatef32(BLOCKS_TO_F32(x0), BLOCKS_TO_F32(y0), BLOCKS_TO_F32(z0));

    int w = (int)((x1 - x0) * BLOCK_SIZE / 2); // demi-tailles : une zone de
    int h = (int)((y1 - y0) * BLOCK_SIZE / 2); // 16 blocs depasserait la
    int d = (int)((z1 - z0) * BLOCK_SIZE / 2); // limite, on double l'echelle
    glScalef32(inttof32(2), inttof32(2), inttof32(2));

    NE_PolyBegin(GL_QUAD);
    NE_PolyColor(color);
    // Dessus
    NE_PolyVertexI(0, h, 0); NE_PolyVertexI(0, h, d);
    NE_PolyVertexI(w, h, d); NE_PolyVertexI(w, h, 0);
    // +X
    NE_PolyVertexI(w, 0, 0); NE_PolyVertexI(w, h, 0);
    NE_PolyVertexI(w, h, d); NE_PolyVertexI(w, 0, d);
    // -X
    NE_PolyVertexI(0, 0, 0); NE_PolyVertexI(0, 0, d);
    NE_PolyVertexI(0, h, d); NE_PolyVertexI(0, h, 0);
    // +Z
    NE_PolyVertexI(0, 0, d); NE_PolyVertexI(w, 0, d);
    NE_PolyVertexI(w, h, d); NE_PolyVertexI(0, h, d);
    // -Z
    NE_PolyVertexI(0, 0, 0); NE_PolyVertexI(0, h, 0);
    NE_PolyVertexI(w, h, 0); NE_PolyVertexI(w, 0, 0);
    NE_PolyEnd();

    glPopMatrix(1);
}

static void draw_zone_shape(ZoneType type, int x0, int z0, int x1, int z1,
                            int y, uint16_t color)
{
    const float m = 0.03f; // marge pour eviter le scintillement
    if (type == ZONE_MINE)
    {
        // Le volume a creuser, jusqu'au sommet du terrain dans le rectangle
        int top = y + 1;
        for (int x = x0; x <= x1; x++)
            for (int z = z0; z <= z1; z++)
                if (World_GetHeight(x, z) > top)
                    top = World_GetHeight(x, z);
        draw_volume(x0 - m, y - m, z0 - m, x1 + 1 + m, top + m, z1 + 1 + m,
                    color);
    }
    else
    {
        draw_volume(x0 - m, y - m, z0 - m, x1 + 1 + m, y + 1 + m, z1 + 1 + m,
                    color);
    }
}

void Zones_Draw(void)
{
    // Polygones translucides, avec un id different des marqueurs des
    // villageois pour que les deux se melangent bien.
    NE_PolyFormat(10, 3, 0, NE_CULL_BACK, 0);
    for (int i = 0; i < MAX_ZONES; i++)
    {
        Zone *zn = &zones[i];
        if (!zn->used)
            continue;
        uint16_t color = (zn->type == ZONE_MINE) ? RGB15(31, 31, 31)
                                                 : World_BlockColor(zn->material);
        draw_zone_shape(zn->type, zn->x0, zn->z0, zn->x1, zn->z1, zn->y, color);
    }
}

void Zones_DrawPreview(ZoneType type, int x0, int z0, int x1, int z1, int y)
{
    int ax = imin(x0, x1), bx = imax(x0, x1);
    int az = imin(z0, z1), bz = imax(z0, z1);
    if (bx - ax >= ZONE_MAX_SIDE)
        bx = ax + ZONE_MAX_SIDE - 1;
    if (bz - az >= ZONE_MAX_SIDE)
        bz = az + ZONE_MAX_SIDE - 1;
    NE_PolyFormat(12, 4, 0, NE_CULL_BACK, 0);
    draw_zone_shape(type, ax, az, bx, bz, y, RGB15(31, 31, 0));
}

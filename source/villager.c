// RPGcraft - villageois
//
// Pour l'instant chaque villageois se promene au hasard d'un bloc a l'autre.
// Plus tard : ordres du joueur (couper, miner...) et recherche de chemin.

#include <stdlib.h>

#include <nds.h>
#include <NEMain.h>

#include "villager.h"
#include "world.h"

typedef struct {
    int bx, bz;          // bloc actuel
    int to_bx, to_bz;    // bloc vise
    int progress;        // 0..MOVE_FRAMES pendant un deplacement
    int wait;            // images avant le prochain deplacement
    uint16_t shirt;      // couleur de la tunique
} Villager;

#define MOVE_FRAMES 30

static Villager villagers[MAX_VILLAGERS];
static int villager_count;

static const uint16_t shirt_colors[MAX_VILLAGERS] = {
    RGB15(24, 6, 6), RGB15(6, 10, 26), RGB15(26, 20, 4), RGB15(16, 6, 22),
};

static bool walkable(int bx, int bz)
{
    if (bx < 0 || bx >= WORLD_W || bz < 0 || bz >= WORLD_D)
        return false;
    int h = World_GetHeight(bx, bz);
    BlockType ground = World_GetBlock(bx, h - 1, bz);
    if (ground == BLOCK_WATER || ground == BLOCK_WOOD)
        return false;
    // Il faut deux blocs libres pour la tete
    return World_GetBlock(bx, h, bz) == BLOCK_AIR
           && World_GetBlock(bx, h + 1, bz) == BLOCK_AIR;
}

void Villagers_Spawn(void)
{
    villager_count = 0;
    for (int tries = 0; tries < 200 && villager_count < MAX_VILLAGERS; tries++)
    {
        int bx = 4 + rand() % (WORLD_W - 8);
        int bz = 4 + rand() % (WORLD_D - 8);
        if (!walkable(bx, bz))
            continue;
        Villager *v = &villagers[villager_count];
        v->bx = v->to_bx = bx;
        v->bz = v->to_bz = bz;
        v->progress = 0;
        v->wait = rand() % 60;
        v->shirt = shirt_colors[villager_count];
        villager_count++;
    }
}

void Villagers_Update(void)
{
    static const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };

    for (int i = 0; i < villager_count; i++)
    {
        Villager *v = &villagers[i];

        if (v->bx != v->to_bx || v->bz != v->to_bz)
        {
            if (++v->progress >= MOVE_FRAMES)
            {
                v->bx = v->to_bx;
                v->bz = v->to_bz;
                v->progress = 0;
                v->wait = 20 + rand() % 60;
            }
            continue;
        }

        if (v->wait > 0)
        {
            v->wait--;
            continue;
        }

        int d = rand() % 4;
        int nx = v->bx + dirs[d][0];
        int nz = v->bz + dirs[d][1];
        int dh = World_GetHeight(nx, nz) - World_GetHeight(v->bx, v->bz);
        if (walkable(nx, nz) && dh <= 1 && dh >= -1)
        {
            v->to_bx = nx;
            v->to_bz = nz;
        }
        else
        {
            v->wait = 10;
        }
    }
}

// Dessine une boite (sans le dessous). Coordonnees en v16.
static void draw_box(int x0, int y0, int z0, int x1, int y1, int z1,
                     uint16_t color)
{
    int r = color & 31, g = (color >> 5) & 31, b = (color >> 10) & 31;
#define SHADE(l) RGB15((r * (l)) / 16, (g * (l)) / 16, (b * (l)) / 16)

    NE_PolyBegin(GL_QUAD);

    // Dessus
    NE_PolyColor(color);
    NE_PolyVertexI(x0, y1, z0); NE_PolyVertexI(x0, y1, z1);
    NE_PolyVertexI(x1, y1, z1); NE_PolyVertexI(x1, y1, z0);
    // +X
    NE_PolyColor(SHADE(13));
    NE_PolyVertexI(x1, y0, z0); NE_PolyVertexI(x1, y1, z0);
    NE_PolyVertexI(x1, y1, z1); NE_PolyVertexI(x1, y0, z1);
    // -X
    NE_PolyColor(SHADE(11));
    NE_PolyVertexI(x0, y0, z0); NE_PolyVertexI(x0, y0, z1);
    NE_PolyVertexI(x0, y1, z1); NE_PolyVertexI(x0, y1, z0);
    // +Z
    NE_PolyColor(SHADE(12));
    NE_PolyVertexI(x0, y0, z1); NE_PolyVertexI(x1, y0, z1);
    NE_PolyVertexI(x1, y1, z1); NE_PolyVertexI(x0, y1, z1);
    // -Z
    NE_PolyColor(SHADE(9));
    NE_PolyVertexI(x0, y0, z0); NE_PolyVertexI(x0, y1, z0);
    NE_PolyVertexI(x1, y1, z0); NE_PolyVertexI(x1, y0, z0);

    NE_PolyEnd();
#undef SHADE
}

void Villagers_Draw(void)
{
    NE_PolyFormat(31, 0, 0, NE_CULL_BACK, 0);

    for (int i = 0; i < villager_count; i++)
    {
        Villager *v = &villagers[i];

        // Position interpolee (en v16, centre du bloc)
        int x = (v->bx - WORLD_W / 2) * BLOCK_SIZE + BLOCK_SIZE / 2;
        int z = (v->bz - WORLD_D / 2) * BLOCK_SIZE + BLOCK_SIZE / 2;
        int y = World_GetHeight(v->bx, v->bz) * BLOCK_SIZE;
        if (v->progress > 0)
        {
            int tx = (v->to_bx - WORLD_W / 2) * BLOCK_SIZE + BLOCK_SIZE / 2;
            int tz = (v->to_bz - WORLD_D / 2) * BLOCK_SIZE + BLOCK_SIZE / 2;
            int ty = World_GetHeight(v->to_bx, v->to_bz) * BLOCK_SIZE;
            x += ((tx - x) * v->progress) / MOVE_FRAMES;
            z += ((tz - z) * v->progress) / MOVE_FRAMES;
            y += ((ty - y) * v->progress) / MOVE_FRAMES;
        }

        int w = BLOCK_SIZE * 3 / 10;   // demi-largeur du corps
        int hw = BLOCK_SIZE / 4;       // demi-largeur de la tete
        int body_h = BLOCK_SIZE * 11 / 10;
        int head_h = BLOCK_SIZE / 2;

        draw_box(x - w, y, z - w, x + w, y + body_h, z + w, v->shirt);
        draw_box(x - hw, y + body_h, z - hw, x + hw, y + body_h + head_h,
                 z + hw, RGB15(28, 21, 16));
    }
}

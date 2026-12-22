// RPGcraft - recherche de chemin (A*)
//
// Le monde est petit (16 x 16 colonnes), donc une version simple suffit :
// la liste ouverte est parcourue en entier pour trouver le meilleur noeud.

#include <stdint.h>
#include <stdlib.h>

#include "path.h"
#include "world.h"

#define NODES (WORLD_W * WORLD_D)

bool Path_Walkable(int bx, int bz)
{
    if (bx < 0 || bx >= WORLD_W || bz < 0 || bz >= WORLD_D)
        return false;
    int h = World_GetHeight(bx, bz);
    if (h <= 0)
        return false;
    BlockType ground = World_GetBlock(bx, h - 1, bz);
    if (ground == BLOCK_WATER || ground == BLOCK_WOOD)
        return false;
    // Il faut deux blocs libres : un pour le corps, un pour la tete.
    return World_GetBlock(bx, h, bz) == BLOCK_AIR
           && World_GetBlock(bx, h + 1, bz) == BLOCK_AIR;
}

bool Path_CanStep(int ax, int az, int bx, int bz)
{
    if (!Path_Walkable(bx, bz))
        return false;
    int dh = World_GetHeight(bx, bz) - World_GetHeight(ax, az);
    return dh >= -1 && dh <= 1;
}

static int heuristic(int x, int z, int tx, int tz)
{
    return abs(x - tx) + abs(z - tz);
}

bool Path_Find(int sx, int sz, int tx, int tz, Path *out)
{
    static int16_t g[NODES];      // cout depuis le depart
    static int16_t parent[NODES];
    static uint8_t state[NODES];  // 0 = jamais vu, 1 = ouvert, 2 = ferme

    static const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };

    out->len = 0;

    for (int i = 0; i < NODES; i++)
        state[i] = 0;

    int start = sx * WORLD_D + sz;
    g[start] = 0;
    parent[start] = -1;
    state[start] = 1;

    // Meilleur noeud atteint (le plus proche de la cible), au cas ou la
    // cible serait inaccessible.
    int best = start;
    int best_h = heuristic(sx, sz, tx, tz);

    while (1)
    {
        // Noeud ouvert avec le plus petit f = g + h
        int cur = -1, cur_f = 0x7FFF;
        for (int i = 0; i < NODES; i++)
        {
            if (state[i] != 1)
                continue;
            int f = g[i] + heuristic(i / WORLD_D, i % WORLD_D, tx, tz);
            if (f < cur_f)
            {
                cur_f = f;
                cur = i;
            }
        }
        if (cur < 0)
            break; // plus rien a explorer

        int cx = cur / WORLD_D, cz = cur % WORLD_D;
        state[cur] = 2;

        int h = heuristic(cx, cz, tx, tz);
        if (h < best_h || (h == best_h && g[cur] < g[best]))
        {
            best = cur;
            best_h = h;
        }
        if (h == 0)
            break; // arrive

        for (int d = 0; d < 4; d++)
        {
            int nx = cx + dirs[d][0], nz = cz + dirs[d][1];
            if (!Path_CanStep(cx, cz, nx, nz))
                continue;
            int n = nx * WORLD_D + nz;
            if (state[n] == 2)
                continue;
            int ng = g[cur] + 1;
            if (state[n] == 0 || ng < g[n])
            {
                g[n] = ng;
                parent[n] = cur;
                state[n] = 1;
            }
        }
    }

    if (best == start)
        return false;

    // Remonter le chemin depuis la fin
    int len = g[best];
    if (len > PATH_MAX_STEPS)
        return false;
    out->len = len;
    for (int n = best, i = len - 1; i >= 0; i--)
    {
        out->x[i] = n / WORLD_D;
        out->z[i] = n % WORLD_D;
        n = parent[n];
    }
    return true;
}

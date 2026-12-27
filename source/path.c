// RPGcraft - recherche de chemin
//
// Tous les pas coutent pareil (un bloc), donc un parcours en largeur
// (BFS) donne directement les chemins les plus courts. Il explore les cases
// par distance croissante depuis le villageois, ce qui permet aussi de
// chercher "la case de travail la plus proche" en une seule passe.
// Sur une carte de 64 x 64 = 4096 cases, c'est tres rapide.

#include <stdint.h>
#include <stdlib.h>

#include "path.h"
#include "world.h"

#define NODES (WORLD_W * WORLD_D)

static int node(int x, int z)
{
    return x * WORLD_D + z;
}

bool Path_Walkable(int bx, int bz)
{
    if (bx < 0 || bx >= WORLD_W || bz < 0 || bz >= WORLD_D)
        return false;
    int h = World_GetHeight(bx, bz);
    if (h <= 0)
        return false;
    BlockType ground = World_GetBlock(bx, h - 1, bz);
    if (ground == BLOCK_WATER || ground == BLOCK_WOOD || ground == BLOCK_BUSH
        || ground == BLOCK_BUSH_EMPTY)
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

bool Path_CanReach(int x, int z, int bx, int by, int bz)
{
    // Colonne voisine (pas en diagonale)
    if (abs(x - bx) + abs(z - bz) != 1)
        return false;
    if (by < 0)
        return true;
    // Le villageois a les pieds a la hauteur h : il atteint du bloc sous
    // ses pieds (h - 3) jusqu'au-dessus de sa tete (h + 2).
    int h = World_GetHeight(x, z);
    return by >= h - 3 && by <= h + 2;
}

typedef bool (*GoalFn)(int x, int z, const int *args);

// Parcours en largeur depuis (sx, sz). S'arrete sur la premiere case qui
// satisfait "goal". Sinon, si "closest" est vrai, renvoie la case la plus
// proche (distance de Manhattan) de (args[0], args[2]).
static bool bfs(int sx, int sz, GoalFn goal, const int *args, bool closest,
                Path *out)
{
    static int16_t parent[NODES];
    static int16_t dist[NODES];
    static int16_t queue[NODES];

    static const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };

    out->len = 0;

    for (int i = 0; i < NODES; i++)
        dist[i] = -1;

    int start = node(sx, sz);
    dist[start] = 0;
    parent[start] = -1;

    int head = 0, tail = 0;
    queue[tail++] = start;

    int found = -1;
    int best = start;
    int best_h = abs(sx - args[0]) + abs(sz - args[2]);

    while (head < tail)
    {
        int cur = queue[head++];
        int cx = cur / WORLD_D, cz = cur % WORLD_D;

        if (goal(cx, cz, args))
        {
            found = cur;
            break;
        }

        int h = abs(cx - args[0]) + abs(cz - args[2]);
        if (h < best_h)
        {
            best_h = h;
            best = cur;
        }

        if (dist[cur] >= PATH_MAX_STEPS)
            continue;

        for (int d = 0; d < 4; d++)
        {
            int nx = cx + dirs[d][0], nz = cz + dirs[d][1];
            if (nx < 0 || nx >= WORLD_W || nz < 0 || nz >= WORLD_D)
                continue;
            int n = node(nx, nz);
            if (dist[n] >= 0)
                continue;
            if (!Path_CanStep(cx, cz, nx, nz))
                continue;
            dist[n] = dist[cur] + 1;
            parent[n] = cur;
            queue[tail++] = n;
        }
    }

    if (found < 0)
    {
        if (!closest || best == start)
            return false;
        found = best;
    }

    // Remonter le chemin depuis la fin
    int len = dist[found];
    out->len = len;
    for (int n = found, i = len - 1; i >= 0; i--)
    {
        out->x[i] = n / WORLD_D;
        out->z[i] = n % WORLD_D;
        n = parent[n];
    }
    return true;
}

static bool goal_reach_column(int x, int z, const int *args)
{
    return x == args[0] && z == args[2];
}

static bool goal_work_spot(int x, int z, const int *args)
{
    return Path_CanReach(x, z, args[0], args[1], args[2]);
}

bool Path_FindTo(int sx, int sz, int tx, int tz, Path *out)
{
    int args[3] = { tx, 0, tz };
    if (!bfs(sx, sz, goal_reach_column, args, true, out))
        return false;
    return out->len > 0;
}

bool Path_FindWorkSpot(int sx, int sz, int bx, int by, int bz, Path *out)
{
    int args[3] = { bx, by, bz };
    return bfs(sx, sz, goal_work_spot, args, false, out);
}

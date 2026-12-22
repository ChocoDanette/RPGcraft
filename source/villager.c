// RPGcraft - villageois
//
// Un villageois sans ordre se promene au hasard. Quand le joueur lui donne
// une destination, il calcule un chemin (A*) et le suit case par case.

#include <stdlib.h>

#include <nds.h>
#include <NEMain.h>

#include "path.h"
#include "villager.h"
#include "world.h"

typedef enum {
    STATE_IDLE,    // se promene au hasard
    STATE_WALKING, // suit un chemin donne par le joueur
} VillagerState;

typedef struct {
    int bx, bz;          // colonne actuelle
    int to_bx, to_bz;    // colonne visee pour le pas en cours
    int progress;        // 0..MOVE_FRAMES pendant un pas
    int wait;            // images avant la prochaine promenade
    VillagerState state;
    Path path;           // chemin a suivre (STATE_WALKING)
    int path_pos;        // prochaine etape du chemin
    uint16_t shirt;      // couleur de la tunique
} Villager;

#define MOVE_FRAMES 20   // images par pas (un bloc)

static Villager villagers[MAX_VILLAGERS];
static int villager_count;
static int selected = -1;

static const uint16_t shirt_colors[MAX_VILLAGERS] = {
    RGB15(24, 6, 6), RGB15(6, 10, 26), RGB15(26, 20, 4), RGB15(16, 6, 22),
};

// Dimensions (en blocs)
#define BODY_HALF_W  0.3f
#define BODY_H       1.1f
#define HEAD_HALF_W  0.25f
#define HEAD_H       0.5f

void Villagers_Spawn(void)
{
    villager_count = 0;
    selected = -1;
    for (int tries = 0; tries < 200 && villager_count < MAX_VILLAGERS; tries++)
    {
        int bx = 4 + rand() % (WORLD_W - 8);
        int bz = 4 + rand() % (WORLD_D - 8);
        if (!Path_Walkable(bx, bz))
            continue;

        // Pas deux villageois sur la meme case
        bool taken = false;
        for (int i = 0; i < villager_count; i++)
            if (villagers[i].bx == bx && villagers[i].bz == bz)
                taken = true;
        if (taken)
            continue;

        Villager *v = &villagers[villager_count];
        v->bx = v->to_bx = bx;
        v->bz = v->to_bz = bz;
        v->progress = 0;
        v->wait = rand() % 60;
        v->state = STATE_IDLE;
        v->path.len = 0;
        v->path_pos = 0;
        v->shirt = shirt_colors[villager_count];
        villager_count++;
    }
}

static bool is_stepping(const Villager *v)
{
    return v->bx != v->to_bx || v->bz != v->to_bz;
}

void Villagers_Update(void)
{
    static const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };

    for (int i = 0; i < villager_count; i++)
    {
        Villager *v = &villagers[i];

        // Pas en cours : on avance jusqu'a la case suivante
        if (is_stepping(v))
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

        if (v->state == STATE_WALKING)
        {
            if (v->path_pos >= v->path.len)
            {
                v->state = STATE_IDLE; // arrive
                v->wait = 120;
                continue;
            }

            int nx = v->path.x[v->path_pos];
            int nz = v->path.z[v->path_pos];
            if (!Path_CanStep(v->bx, v->bz, nx, nz))
            {
                // Le terrain a change : on recalcule le chemin
                Path *p = &v->path;
                int tx = p->x[p->len - 1], tz = p->z[p->len - 1];
                if (!Path_Find(v->bx, v->bz, tx, tz, p))
                    v->state = STATE_IDLE;
                v->path_pos = 0;
                continue;
            }
            v->to_bx = nx;
            v->to_bz = nz;
            v->path_pos++;
            continue;
        }

        // STATE_IDLE : le villageois selectionne attend les ordres, les
        // autres se promenent.
        if (i == selected)
            continue;

        if (v->wait > 0)
        {
            v->wait--;
            continue;
        }

        int d = rand() % 4;
        int nx = v->bx + dirs[d][0];
        int nz = v->bz + dirs[d][1];
        if (Path_CanStep(v->bx, v->bz, nx, nz))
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

// Position actuelle (pieds, au centre) en blocs, interpolee pendant un pas.
static void villager_position(const Villager *v, float pos[3])
{
    float x = v->bx + 0.5f;
    float z = v->bz + 0.5f;
    float y = World_GetHeight(v->bx, v->bz);
    if (is_stepping(v))
    {
        float k = (float)v->progress / MOVE_FRAMES;
        x += (v->to_bx - v->bx) * k;
        z += (v->to_bz - v->bz) * k;
        y += (World_GetHeight(v->to_bx, v->to_bz) - y) * k;
    }
    pos[0] = x;
    pos[1] = y;
    pos[2] = z;
}

// Intersection rayon / boite alignee sur les axes ("slab test").
static bool ray_box(const Ray *r, const float mn[3], const float mx[3], float *t)
{
    float tmin = 0.0f, tmax = 1e30f;
    for (int i = 0; i < 3; i++)
    {
        if (r->d[i] == 0.0f)
        {
            if (r->o[i] < mn[i] || r->o[i] > mx[i])
                return false;
            continue;
        }
        float inv = 1.0f / r->d[i];
        float t1 = (mn[i] - r->o[i]) * inv;
        float t2 = (mx[i] - r->o[i]) * inv;
        if (t1 > t2)
        {
            float tmp = t1;
            t1 = t2;
            t2 = tmp;
        }
        if (t1 > tmin)
            tmin = t1;
        if (t2 < tmax)
            tmax = t2;
        if (tmin > tmax)
            return false;
    }
    *t = tmin;
    return true;
}

int Villagers_Pick(const Ray *ray, float *t_out)
{
    int best = -1;
    float best_t = 1e30f;

    for (int i = 0; i < villager_count; i++)
    {
        float p[3];
        villager_position(&villagers[i], p);

        // Boite un peu plus grosse que le villageois : plus facile a toucher
        const float m = 0.15f;
        float mn[3] = { p[0] - BODY_HALF_W - m, p[1], p[2] - BODY_HALF_W - m };
        float mx[3] = { p[0] + BODY_HALF_W + m, p[1] + BODY_H + HEAD_H + m,
                        p[2] + BODY_HALF_W + m };
        float t;
        if (ray_box(ray, mn, mx, &t) && t < best_t)
        {
            best_t = t;
            best = i;
        }
    }

    *t_out = best_t;
    return best;
}

void Villagers_Select(int index)
{
    selected = (index >= 0 && index < villager_count) ? index : -1;
}

int Villagers_GetSelected(void)
{
    return selected;
}

bool Villagers_MoveTo(int index, int bx, int bz)
{
    if (index < 0 || index >= villager_count)
        return false;
    Villager *v = &villagers[index];

    // Si un pas est en cours, le chemin part de la case ou il arrive.
    int sx = v->to_bx, sz = v->to_bz;
    if (!Path_Find(sx, sz, bx, bz, &v->path))
        return false;
    v->path_pos = 0;
    v->state = STATE_WALKING;
    return true;
}

const char *Villagers_GetStatus(int index)
{
    if (index < 0 || index >= villager_count)
        return "";
    return villagers[index].state == STATE_WALKING ? "en route" : "attend";
}

// ---------------------------------------------------------------------------
// Dessin
// ---------------------------------------------------------------------------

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

// Blocs (float) -> v16 centre sur l'origine
static int to_v16_x(float x) { return (int)((x - WORLD_W / 2) * BLOCK_SIZE); }
static int to_v16_y(float y) { return (int)(y * BLOCK_SIZE); }
static int to_v16_z(float z) { return (int)((z - WORLD_D / 2) * BLOCK_SIZE); }

// Carre plat pose sur une colonne (destination, selection)
static void draw_ground_marker(float cx, float y, float cz, float half,
                               uint16_t color)
{
    int x0 = to_v16_x(cx - half), x1 = to_v16_x(cx + half);
    int z0 = to_v16_z(cz - half), z1 = to_v16_z(cz + half);
    int vy = to_v16_y(y) + BLOCK_SIZE / 16; // juste au-dessus du sol

    NE_PolyBegin(GL_QUAD);
    NE_PolyColor(color);
    NE_PolyVertexI(x0, vy, z0); NE_PolyVertexI(x0, vy, z1);
    NE_PolyVertexI(x1, vy, z1); NE_PolyVertexI(x1, vy, z0);
    NE_PolyEnd();
}

void Villagers_Draw(void)
{
    // Marqueurs semi-transparents (destination et selection)
    NE_PolyFormat(16, 1, 0, NE_CULL_BACK, 0);
    for (int i = 0; i < villager_count; i++)
    {
        Villager *v = &villagers[i];
        if (v->state == STATE_WALKING && v->path.len > 0)
        {
            int tx = v->path.x[v->path.len - 1];
            int tz = v->path.z[v->path.len - 1];
            draw_ground_marker(tx + 0.5f, World_GetHeight(tx, tz), tz + 0.5f,
                               0.4f, v->shirt);
        }
        if (i == selected)
        {
            float p[3];
            villager_position(v, p);
            draw_ground_marker(p[0], p[1], p[2], 0.5f, RGB15(31, 31, 0));
        }
    }

    NE_PolyFormat(31, 0, 0, NE_CULL_BACK, 0);
    for (int i = 0; i < villager_count; i++)
    {
        Villager *v = &villagers[i];
        float p[3];
        villager_position(v, p);

        int x0 = to_v16_x(p[0] - BODY_HALF_W), x1 = to_v16_x(p[0] + BODY_HALF_W);
        int z0 = to_v16_z(p[2] - BODY_HALF_W), z1 = to_v16_z(p[2] + BODY_HALF_W);
        int y0 = to_v16_y(p[1]), y1 = to_v16_y(p[1] + BODY_H);
        draw_box(x0, y0, z0, x1, y1, z1, v->shirt);

        int hx0 = to_v16_x(p[0] - HEAD_HALF_W), hx1 = to_v16_x(p[0] + HEAD_HALF_W);
        int hz0 = to_v16_z(p[2] - HEAD_HALF_W), hz1 = to_v16_z(p[2] + HEAD_HALF_W);
        int hy1 = to_v16_y(p[1] + BODY_H + HEAD_H);
        uint16_t skin = (i == selected) ? RGB15(31, 28, 10) : RGB15(28, 21, 16);
        draw_box(hx0, y1, hz0, hx1, hy1, hz1, skin);
    }
}

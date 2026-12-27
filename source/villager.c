// RPGcraft - villageois
//
// Un villageois sans ordre se promene au hasard. Le joueur peut lui donner
// un ordre :
//   - aller quelque part : il calcule un chemin et le suit case par case ;
//   - miner un bloc : il va a cote, travaille un moment, et le bloc disparait
//     (il rejoint les ressources) ;
//   - couper un arbre : il va a cote du tronc et abat tout l'arbre ;
//   - construire : il va a cote et pose un bloc pris dans le stock ;
//   - cueillir : il va a cote d'un buisson et ramasse ses baies.
// Son ventre se vide avec le temps. Quand il a faim, il mange une baie du
// stock, ou va en cueillir s'il n'y en a plus. Affame, il est deux fois plus
// lent (mais il ne meurt pas).
// La nuit, il finit ce qu'il fait puis dort sur place, sauf s'il est choisi.

#include <stdlib.h>

#include <nds.h>
#include <NEMain.h>

#include "daynight.h"
#include "path.h"
#include "zone.h"
#include "villager.h"
#include "world.h"

typedef enum {
    STATE_IDLE,    // attend (ou se promene s'il n'est pas selectionne)
    STATE_WALKING, // suit un chemin
    STATE_WORKING, // mine ou coupe
} VillagerState;

typedef enum {
    JOB_NONE,
    JOB_MINE,
    JOB_CHOP,
    JOB_BUILD,
    JOB_GATHER, // cueillir des baies
    JOB_EAT,    // manger une baie du stock, sur place
} JobType;

typedef struct {
    int bx, bz;          // colonne actuelle
    int to_bx, to_bz;    // colonne visee pour le pas en cours
    int progress;        // 0..MOVE_FRAMES pendant un pas
    int wait;            // images avant la prochaine promenade
    VillagerState state;
    Path path;           // chemin a suivre (STATE_WALKING)
    int path_pos;        // prochaine etape du chemin
    JobType job;         // travail a faire a l'arrivee
    int job_x, job_y, job_z;
    BlockType job_material; // JOB_BUILD : bloc a poser
    int work_time, work_total;
    uint16_t shirt;      // couleur de la tunique
    int food;            // ventre : FOOD_MAX = rassasie, 0 = affame
    int food_timer;      // images avant de perdre un point
    int gather_wait;     // images avant de rechercher des baies
} Villager;

#define MOVE_FRAMES 16   // images par pas (un bloc)

#define FOOD_MAX     100
#define FOOD_HUNGRY  40  // en dessous, il cherche a manger
#define FOOD_BERRY   40  // une baie remplit le ventre d'autant
#define FOOD_FRAMES  350 // images par point : un ventre plein dure un jour et demi
#define BUSH_BERRIES 2   // baies par buisson
#define BERRY_RESERVE 12 // sans autre travail, ils cueillent jusqu'a ce stock

static Villager villagers[MAX_VILLAGERS];
static int villager_count;
static int selected = -1;
static int search_turn; // villageois qui cherche du travail cette image

static bool try_zone_work(int index);
static bool try_gather(int index);

static int stock[BLOCK_COUNT];

static const uint16_t shirt_colors[MAX_VILLAGERS] = {
    RGB15(24, 6, 6), RGB15(6, 10, 26), RGB15(26, 20, 4),
    RGB15(16, 6, 22), RGB15(4, 20, 20), RGB15(28, 14, 2),
};

// Dimensions (en blocs)
#define BODY_HALF_W  0.3f
#define BODY_H       1.1f
#define HEAD_HALF_W  0.25f
#define HEAD_H       0.5f

void Villagers_Spawn(int cx, int cz)
{
    villager_count = 0;
    selected = -1;
    for (int i = 0; i < BLOCK_COUNT; i++)
        stock[i] = 0;

    for (int tries = 0; tries < 2000 && villager_count < MAX_VILLAGERS; tries++)
    {
        // On cherche de plus en plus loin du centre si besoin
        int r = 3 + tries / 50;
        int bx = cx - r + rand() % (2 * r + 1);
        int bz = cz - r + rand() % (2 * r + 1);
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
        v->job = JOB_NONE;
        v->shirt = shirt_colors[villager_count];
        v->food = FOOD_MAX - rand() % 30; // pas tous faim en meme temps
        v->food_timer = 0;
        v->gather_wait = 0;
        villager_count++;
    }
}

static bool is_stepping(const Villager *v)
{
    return v->bx != v->to_bx || v->bz != v->to_bz;
}

static bool is_asleep(const Villager *v)
{
    return DayNight_IsNight() && v->state == STATE_IDLE && !is_stepping(v)
           && v - villagers != selected;
}

// ---------------------------------------------------------------------------
// Travail
// ---------------------------------------------------------------------------

// Ressource obtenue en minant un bloc
static BlockType drop_of(BlockType t)
{
    if (t == BLOCK_GRASS)
        return BLOCK_DIRT;
    if (t == BLOCK_PLANKS)
        return BLOCK_WOOD;
    if (t == BLOCK_BUSH_EMPTY)
        return BLOCK_BUSH; // les buissons donnent (et coutent) des baies
    return t;
}

BlockType Villagers_StockFor(BlockType material)
{
    return drop_of(material);
}

static bool cell_free_for_block(int x, int y, int z)
{
    BlockType t = World_GetBlock(x, y, z);
    if (t != BLOCK_AIR && t != BLOCK_WATER)
        return false;
    if (x < 0 || x >= WORLD_W || y < 0 || y >= WORLD_H || z < 0 || z >= WORLD_D)
        return false;
    return !Villagers_Occupies(x, y, z);
}

// Peut-on poser ce materiau ici ?
static bool cell_free_for(BlockType material, int x, int y, int z)
{
    if (material == BLOCK_BUSH_EMPTY && !World_CanPlant(x, y, z))
        return false;
    return cell_free_for_block(x, y, z);
}

static int mine_duration(BlockType t)
{
    switch (t)
    {
        case BLOCK_STONE:
            return 90;
        case BLOCK_SAND:
        case BLOCK_SNOW:
            return 30;
        default:
            return 45;
    }
}

// Abat l'arbre dont le tronc est dans la colonne (x, z).
static void fell_tree(int x, int z)
{
    int y_min = WORLD_H, y_max = -1;
    for (int y = 0; y < WORLD_H; y++)
    {
        if (World_GetBlock(x, y, z) == BLOCK_WOOD)
        {
            World_SetBlock(x, y, z, BLOCK_AIR);
            stock[BLOCK_WOOD]++;
            if (y < y_min)
                y_min = y;
            if (y > y_max)
                y_max = y;
        }
    }
    if (y_max < 0)
        return;

    // Le feuillage autour et au-dessus du tronc disparait aussi
    for (int dx = -1; dx <= 1; dx++)
        for (int dz = -1; dz <= 1; dz++)
            for (int y = y_min; y <= y_max + 2; y++)
                if (World_GetBlock(x + dx, y, z + dz) == BLOCK_LEAVES)
                    World_SetBlock(x + dx, y, z + dz, BLOCK_AIR);
}

static void finish_job(Villager *v)
{
    if (v->job == JOB_MINE)
    {
        BlockType t = World_GetBlock(v->job_x, v->job_y, v->job_z);
        if (t != BLOCK_AIR && t != BLOCK_WATER)
        {
            World_SetBlock(v->job_x, v->job_y, v->job_z, BLOCK_AIR);
            stock[drop_of(t)] += (t == BLOCK_BUSH) ? BUSH_BERRIES : 1;
        }
    }
    else if (v->job == JOB_CHOP)
    {
        fell_tree(v->job_x, v->job_z);
    }
    else if (v->job == JOB_BUILD)
    {
        BlockType res = Villagers_StockFor(v->job_material);
        if (stock[res] > 0
            && cell_free_for(v->job_material, v->job_x, v->job_y, v->job_z))
        {
            World_SetBlock(v->job_x, v->job_y, v->job_z, v->job_material);
            stock[res]--;
        }
    }
    else if (v->job == JOB_GATHER)
    {
        if (World_GetBlock(v->job_x, v->job_y, v->job_z) == BLOCK_BUSH)
        {
            World_SetBlock(v->job_x, v->job_y, v->job_z, BLOCK_BUSH_EMPTY);
            stock[BLOCK_BUSH] += BUSH_BERRIES;
        }
    }
    else if (v->job == JOB_EAT)
    {
        if (stock[BLOCK_BUSH] > 0)
        {
            stock[BLOCK_BUSH]--;
            v->food += FOOD_BERRY;
            if (v->food > FOOD_MAX)
                v->food = FOOD_MAX;
        }
    }
    v->job = JOB_NONE;
}

// Le travail peut-il commencer (ou continuer) depuis la case actuelle ?
static bool job_still_valid(const Villager *v)
{
    if (v->job == JOB_MINE)
    {
        BlockType t = World_GetBlock(v->job_x, v->job_y, v->job_z);
        if (t == BLOCK_AIR || t == BLOCK_WATER)
            return false;
        return Path_CanReach(v->bx, v->bz, v->job_x, v->job_y, v->job_z);
    }
    if (v->job == JOB_CHOP)
    {
        if (World_GetHeight(v->job_x, v->job_z) <= 0)
            return false;
        BlockType t = World_GetBlock(v->job_x,
                                     World_GetHeight(v->job_x, v->job_z) - 1,
                                     v->job_z);
        if (t != BLOCK_WOOD)
            return false;
        return Path_CanReach(v->bx, v->bz, v->job_x, -1, v->job_z);
    }
    if (v->job == JOB_BUILD)
    {
        if (stock[Villagers_StockFor(v->job_material)] <= 0)
            return false;
        if (!cell_free_for(v->job_material, v->job_x, v->job_y, v->job_z))
            return false;
        return Path_CanReach(v->bx, v->bz, v->job_x, v->job_y, v->job_z);
    }
    if (v->job == JOB_GATHER)
    {
        if (World_GetBlock(v->job_x, v->job_y, v->job_z) != BLOCK_BUSH)
            return false;
        return Path_CanReach(v->bx, v->bz, v->job_x, v->job_y, v->job_z);
    }
    if (v->job == JOB_EAT)
        return stock[BLOCK_BUSH] > 0;
    return false;
}

static void start_job_or_idle(Villager *v)
{
    if (v->job != JOB_NONE && job_still_valid(v))
    {
        v->state = STATE_WORKING;
        v->work_time = 0;
        if (v->job == JOB_MINE)
            v->work_total = mine_duration(World_GetBlock(v->job_x, v->job_y,
                                                         v->job_z));
        else if (v->job == JOB_BUILD)
            v->work_total = 30;
        else if (v->job == JOB_GATHER)
            v->work_total = 60;
        else if (v->job == JOB_EAT)
            v->work_total = 60;
        else
            v->work_total = 120;
        return;
    }
    v->job = JOB_NONE;
    v->state = STATE_IDLE;
    v->wait = 120;
}

// ---------------------------------------------------------------------------
// Mise a jour
// ---------------------------------------------------------------------------

// Le ventre se vide avec le temps
static void update_food(Villager *v)
{
    if (++v->food_timer >= FOOD_FRAMES)
    {
        v->food_timer = 0;
        if (v->food > 0)
            v->food--;
    }
    if (v->gather_wait > 0)
        v->gather_wait--;
}

// S'il a faim et qu'il reste des baies, il en mange une sur place.
static bool try_eat(Villager *v)
{
    if (v->food >= FOOD_HUNGRY || stock[BLOCK_BUSH] <= 0)
        return false;
    v->job = JOB_EAT;
    start_job_or_idle(v);
    return v->state == STATE_WORKING;
}

// Baies en stock, plus celles que les villageois sont en train de cueillir
static int expected_berries(void)
{
    int n = stock[BLOCK_BUSH];
    for (int i = 0; i < villager_count; i++)
        if (villagers[i].job == JOB_GATHER)
            n += BUSH_BERRIES;
    return n;
}

void Villagers_Update(void)
{
    static uint32_t tick;
    tick++;

    static const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };

    // Un seul villageois cherche du travail par image (la recherche de
    // chemin coute cher)
    if (villager_count > 0)
        search_turn = (search_turn + 1) % villager_count;

    for (int i = 0; i < villager_count; i++)
    {
        Villager *v = &villagers[i];

        update_food(v);

        // Affame, il marche et travaille une image sur deux
        if (v->food == 0 && v->job != JOB_EAT && (tick & 1)
            && (is_stepping(v) || v->state == STATE_WORKING))
            continue;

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

        // Le sol a pu changer sous ses pieds (bloc mine...) : s'il n'est
        // plus sur une case valide, il ne bouge pas, mais il reste dessine
        // a la hauteur du terrain.

        if (v->state == STATE_WORKING)
        {
            if (!job_still_valid(v))
            {
                v->job = JOB_NONE;
                v->state = STATE_IDLE;
                continue;
            }
            if (++v->work_time >= v->work_total)
            {
                finish_job(v);
                v->state = STATE_IDLE;
                v->wait = 60;
            }
            continue;
        }

        if (v->state == STATE_WALKING)
        {
            if (v->path_pos >= v->path.len)
            {
                start_job_or_idle(v); // arrive
                continue;
            }

            int nx = v->path.x[v->path_pos];
            int nz = v->path.z[v->path_pos];
            if (!Path_CanStep(v->bx, v->bz, nx, nz))
            {
                // Le terrain a change : on recalcule le chemin
                bool ok;
                if (v->job == JOB_MINE || v->job == JOB_BUILD
                    || v->job == JOB_GATHER)
                    ok = Path_FindWorkSpot(v->bx, v->bz, v->job_x, v->job_y,
                                           v->job_z, &v->path);
                else if (v->job == JOB_CHOP)
                    ok = Path_FindWorkSpot(v->bx, v->bz, v->job_x, -1,
                                           v->job_z, &v->path);
                else
                    ok = Path_FindTo(v->bx, v->bz, v->path.x[v->path.len - 1],
                                     v->path.z[v->path.len - 1], &v->path);
                v->path_pos = 0;
                if (!ok)
                {
                    v->job = JOB_NONE;
                    v->state = STATE_IDLE;
                }
                continue;
            }
            v->to_bx = nx;
            v->to_bz = nz;
            v->path_pos++;
            continue;
        }

        // STATE_IDLE : le villageois selectionne attend les ordres, les
        // autres vont travailler sur les chantiers, ou se promenent.
        // La nuit, ils dorment.
        // Tous ceux qui ne dorment pas mangent quand ils ont faim ; s'il n'y
        // a plus de baies, chercher a manger passe avant les chantiers.
        if (is_asleep(v) || try_eat(v) || i == selected)
            continue;

        if (i == search_turn)
        {
            if (v->food < FOOD_HUNGRY && try_gather(i))
                continue;
            if (try_zone_work(i))
                continue;
            if (expected_berries() < BERRY_RESERVE && try_gather(i))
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

// ---------------------------------------------------------------------------
// Selection et ordres
// ---------------------------------------------------------------------------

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
        const float m = 0.2f;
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

// Point de depart d'un nouveau chemin : la case ou le villageois arrive
static void path_start(const Villager *v, int *sx, int *sz)
{
    *sx = v->to_bx;
    *sz = v->to_bz;
}

static void begin_walk(Villager *v)
{
    v->path_pos = 0;
    v->state = STATE_WALKING;
}

bool Villagers_MoveTo(int index, int bx, int bz)
{
    if (index < 0 || index >= villager_count)
        return false;
    Villager *v = &villagers[index];

    int sx, sz;
    path_start(v, &sx, &sz);
    if (!Path_FindTo(sx, sz, bx, bz, &v->path))
        return false;
    v->job = JOB_NONE;
    begin_walk(v);
    return true;
}

static bool order_mine(int index, int bx, int by, int bz, bool chop_trees)
{
    if (index < 0 || index >= villager_count)
        return false;
    BlockType t = World_GetBlock(bx, by, bz);
    if (t == BLOCK_AIR || t == BLOCK_WATER)
        return false;
    if (t == BLOCK_WOOD || (chop_trees && t == BLOCK_LEAVES))
        return Villagers_Chop(index, bx, by, bz);

    Villager *v = &villagers[index];
    int sx, sz;
    path_start(v, &sx, &sz);
    if (!Path_FindWorkSpot(sx, sz, bx, by, bz, &v->path))
        return false;
    v->job = JOB_MINE;
    v->job_x = bx;
    v->job_y = by;
    v->job_z = bz;
    begin_walk(v);
    return true;
}

bool Villagers_Mine(int index, int bx, int by, int bz)
{
    return order_mine(index, bx, by, bz, true);
}

// Un autre villageois travaille-t-il deja sur ce bloc ?
static bool block_claimed(int x, int y, int z)
{
    for (int i = 0; i < villager_count; i++)
    {
        const Villager *v = &villagers[i];
        if (v->job == JOB_NONE || v->job == JOB_EAT || v->job_x != x
            || v->job_z != z)
            continue;
        if (v->job == JOB_CHOP || v->job_y == y)
            return true;
    }
    return false;
}

// Le villageois libre cherche le travail le plus proche sur les chantiers.
static bool try_zone_work(int index)
{
    Villager *v = &villagers[index];
    if (Zones_Count() == 0)
        return false;

    ZoneWork work[3];
    int n = Zones_FindWork(v->bx, v->bz, block_claimed, work, 3);
    for (int k = 0; k < n; k++)
    {
        bool ok;
        if (work[k].build)
            ok = Villagers_Build(index, work[k].x, work[k].y, work[k].z,
                                 work[k].material);
        else // les feuilles d'une zone sont minees une par une
            ok = order_mine(index, work[k].x, work[k].y, work[k].z, false);
        if (ok)
            return true;
    }
    return false;
}

bool Villagers_Gather(int index, int bx, int by, int bz)
{
    if (index < 0 || index >= villager_count)
        return false;
    if (World_GetBlock(bx, by, bz) != BLOCK_BUSH)
        return false;

    Villager *v = &villagers[index];
    int sx, sz;
    path_start(v, &sx, &sz);
    if (!Path_FindWorkSpot(sx, sz, bx, by, bz, &v->path))
        return false;
    v->job = JOB_GATHER;
    v->job_x = bx;
    v->job_y = by;
    v->job_z = bz;
    begin_walk(v);
    return true;
}

// Le villageois va cueillir le buisson mur le plus proche.
static bool try_gather(int index)
{
    Villager *v = &villagers[index];
    if (v->gather_wait > 0)
        return false;

    // Un seul buisson essaye par recherche : un echec coute un parcours
    // complet de la carte. En cas d'echec, on essaie le suivant plus tard.
    static int skip[MAX_VILLAGERS];
    int best_d[3], best_i[3], n = 0;
    for (int i = 0; i < World_BushCount(); i++)
    {
        int x, y, z;
        World_GetBush(i, &x, &y, &z);
        if (World_GetBlock(x, y, z) != BLOCK_BUSH || block_claimed(x, y, z))
            continue;
        int d = abs(x - v->bx) + abs(z - v->bz);

        // Garder les 3 plus proches, tries
        int k = n < 3 ? n++ : 3;
        while (k > 0 && best_d[k - 1] > d)
        {
            if (k < 3)
            {
                best_d[k] = best_d[k - 1];
                best_i[k] = best_i[k - 1];
            }
            k--;
        }
        if (k < 3)
        {
            best_d[k] = d;
            best_i[k] = i;
        }
    }

    if (n > 0)
    {
        int x, y, z;
        World_GetBush(best_i[skip[index] % n], &x, &y, &z);
        if (Villagers_Gather(index, x, y, z))
        {
            skip[index] = 0;
            return true;
        }
        skip[index]++;
    }
    v->gather_wait = 90;
    return false;
}

bool Villagers_Chop(int index, int bx, int by, int bz)
{
    if (index < 0 || index >= villager_count)
        return false;
    (void)by;

    // Trouver le tronc : la colonne touchee, ou une colonne voisine si on a
    // touche le feuillage.
    int tx = -1, tz = -1;
    for (int r = 0; r <= 1 && tx < 0; r++)
    {
        for (int dx = -r; dx <= r && tx < 0; dx++)
        {
            for (int dz = -r; dz <= r && tx < 0; dz++)
            {
                int x = bx + dx, z = bz + dz;
                int h = World_GetHeight(x, z);
                if (h > 0 && World_GetBlock(x, h - 1, z) == BLOCK_WOOD)
                {
                    tx = x;
                    tz = z;
                }
            }
        }
    }
    if (tx < 0)
        return false;

    Villager *v = &villagers[index];
    int sx, sz;
    path_start(v, &sx, &sz);
    if (!Path_FindWorkSpot(sx, sz, tx, -1, tz, &v->path))
        return false;
    v->job = JOB_CHOP;
    v->job_x = tx;
    v->job_y = -1;
    v->job_z = tz;
    begin_walk(v);
    return true;
}

bool Villagers_Occupies(int bx, int by, int bz)
{
    for (int i = 0; i < villager_count; i++)
    {
        const Villager *v = &villagers[i];
        // Pendant un pas, il occupe la case de depart et celle d'arrivee
        for (int k = 0; k < 2; k++)
        {
            int x = k ? v->to_bx : v->bx;
            int z = k ? v->to_bz : v->bz;
            if (x != bx || z != bz)
                continue;
            int h = World_GetHeight(x, z);
            if (by == h || by == h + 1)
                return true;
        }
    }
    return false;
}

bool Villagers_Build(int index, int bx, int by, int bz, BlockType material)
{
    if (index < 0 || index >= villager_count)
        return false;
    if (stock[Villagers_StockFor(material)] <= 0)
        return false;
    if (!cell_free_for(material, bx, by, bz))
        return false;

    Villager *v = &villagers[index];
    int sx, sz;
    path_start(v, &sx, &sz);
    if (!Path_FindWorkSpot(sx, sz, bx, by, bz, &v->path))
        return false;
    v->job = JOB_BUILD;
    v->job_x = bx;
    v->job_y = by;
    v->job_z = bz;
    v->job_material = material;
    begin_walk(v);
    return true;
}

const char *Villagers_GetStatus(int index, int *progress)
{
    *progress = -1;
    if (index < 0 || index >= villager_count)
        return "";
    Villager *v = &villagers[index];

    switch (v->state)
    {
        case STATE_WALKING:
            if (v->job == JOB_MINE)
                return "va miner";
            if (v->job == JOB_CHOP)
                return "va couper";
            if (v->job == JOB_BUILD)
                return "va construire";
            if (v->job == JOB_GATHER)
                return "va cueillir";
            return "en route";
        case STATE_WORKING:
            *progress = (v->work_time * 100) / v->work_total;
            if (v->job == JOB_CHOP)
                return "coupe";
            if (v->job == JOB_BUILD)
                return "construit";
            if (v->job == JOB_GATHER)
                return "cueille";
            if (v->job == JOB_EAT)
                return "mange";
            return "mine";
        default:
            return is_asleep(v) ? "dort" : "attend";
    }
}

int Villagers_GetFood(int index)
{
    if (index < 0 || index >= villager_count)
        return 0;
    return villagers[index].food;
}

int Villagers_CountHungry(void)
{
    int n = 0;
    for (int i = 0; i < villager_count; i++)
        if (villagers[i].food < FOOD_HUNGRY)
            n++;
    return n;
}

int Villagers_GetStock(BlockType type)
{
    if (type >= BLOCK_COUNT)
        return 0;
    return stock[type];
}

// ---------------------------------------------------------------------------
// Dessin
// ---------------------------------------------------------------------------

// Dessine une boite (sans le dessous). Coordonnees en v16, relatives a la
// position courante (translation).
static void draw_box(int x0, int y0, int z0, int x1, int y1, int z1,
                     uint16_t color)
{
    color = DayNight_Tint(color);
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

// Blocs (float) -> v16 local
#define V16(b) ((int)((b) * BLOCK_SIZE))

static void push_translate_blocks(float x, float y, float z)
{
    glPushMatrix();
    glTranslatef32(BLOCKS_TO_F32(x), BLOCKS_TO_F32(y), BLOCKS_TO_F32(z));
}

// Carre plat pose au sol, centre sur (cx, y, cz)
static void draw_ground_marker(float cx, float y, float cz, float half,
                               uint16_t color)
{
    push_translate_blocks(cx, y, cz);
    int h = V16(half), vy = BLOCK_SIZE / 16; // juste au-dessus du sol
    NE_PolyBegin(GL_QUAD);
    NE_PolyColor(color);
    NE_PolyVertexI(-h, vy, -h); NE_PolyVertexI(-h, vy, h);
    NE_PolyVertexI(h, vy, h);   NE_PolyVertexI(h, vy, -h);
    NE_PolyEnd();
    glPopMatrix(1);
}

// Cadre autour d'un bloc a travailler (cube un peu plus gros, translucide)
static void draw_block_marker(int bx, int by, int bz, uint16_t color)
{
    push_translate_blocks(bx + 0.5f, by, bz + 0.5f);
    int h = V16(0.55f);
    draw_box(-h, -BLOCK_SIZE / 20, -h, h, V16(1.05f), h, color);
    glPopMatrix(1);
}

void Villagers_Draw(void)
{
    static uint32_t food_blink;
    food_blink++;

    // Marqueurs semi-transparents (destination, travail, selection)
    NE_PolyFormat(14, 1, 0, NE_CULL_BACK, NE_FOG_ENABLE);
    for (int i = 0; i < villager_count; i++)
    {
        Villager *v = &villagers[i];
        if (v->job == JOB_MINE || v->job == JOB_GATHER)
        {
            draw_block_marker(v->job_x, v->job_y, v->job_z, RGB15(31, 31, 31));
        }
        else if (v->job == JOB_BUILD)
        {
            draw_block_marker(v->job_x, v->job_y, v->job_z,
                              World_BlockColor(v->job_material));
        }
        else if (v->job == JOB_CHOP)
        {
            int h = World_GetHeight(v->job_x, v->job_z);
            draw_ground_marker(v->job_x + 0.5f, h, v->job_z + 0.5f, 0.6f,
                               RGB15(31, 31, 31));
        }
        else if (v->state == STATE_WALKING && v->path.len > 0)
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

    NE_PolyFormat(31, 0, 0, NE_CULL_BACK, NE_FOG_ENABLE);
    for (int i = 0; i < villager_count; i++)
    {
        Villager *v = &villagers[i];
        float p[3];
        villager_position(v, p);

        // Il sautille pendant le travail
        if (v->state == STATE_WORKING && ((v->work_time / 6) & 1))
            p[1] += 0.12f;

        push_translate_blocks(p[0], p[1], p[2]);

        uint16_t skin = (i == selected) ? RGB15(31, 28, 10) : RGB15(28, 21, 16);

        if (is_asleep(v))
        {
            // Couche en boule, pour tenir sur sa case
            int w = V16(0.25f), h = V16(0.35f);
            draw_box(V16(-0.5f), 0, -w, V16(0.12f), h, w, v->shirt);
            draw_box(V16(0.12f), 0, -w, V16(0.5f), V16(0.4f), w, skin);
            glPopMatrix(1);
            continue;
        }

        int w = V16(BODY_HALF_W), bh = V16(BODY_H);
        draw_box(-w, 0, -w, w, bh, w, v->shirt);

        int hw = V16(HEAD_HALF_W), hh = V16(BODY_H + HEAD_H);
        draw_box(-hw, bh, -hw, hw, hh, hw, skin);

        // Une baie au-dessus de la tete : il a faim. Elle clignote s'il est
        // affame.
        if (v->food < FOOD_HUNGRY && (v->food > 0 || (food_blink & 16)))
        {
            int s = V16(0.14f), y = hh + V16(0.2f);
            draw_box(-s, y, -s, s, y + 2 * s, s, World_BlockColor(BLOCK_BUSH));
        }

        glPopMatrix(1);
    }
}

// ---------------------------------------------------------------------------
// Sauvegarde
// ---------------------------------------------------------------------------

typedef struct {
    uint8_t bx, bz;
    uint16_t shirt;
    uint16_t food;
} SavedVillager;

bool Villagers_Save(FILE *f)
{
    int32_t count = villager_count;
    if (fwrite(&count, sizeof(count), 1, f) != 1)
        return false;
    for (int i = 0; i < villager_count; i++)
    {
        // Pendant un pas, on garde la case d'arrivee
        SavedVillager sv = {
            villagers[i].to_bx, villagers[i].to_bz, villagers[i].shirt,
            villagers[i].food
        };
        if (fwrite(&sv, sizeof(sv), 1, f) != 1)
            return false;
    }
    int32_t s[BLOCK_COUNT];
    for (int i = 0; i < BLOCK_COUNT; i++)
        s[i] = stock[i];
    return fwrite(s, sizeof(s), 1, f) == 1;
}

bool Villagers_Load(FILE *f)
{
    int32_t count;
    if (fread(&count, sizeof(count), 1, f) != 1)
        return false;
    if (count < 0 || count > MAX_VILLAGERS)
        return false;

    selected = -1;
    villager_count = 0;
    for (int i = 0; i < count; i++)
    {
        SavedVillager sv;
        if (fread(&sv, sizeof(sv), 1, f) != 1)
            return false;
        Villager *v = &villagers[villager_count++];
        v->bx = v->to_bx = sv.bx % WORLD_W;
        v->bz = v->to_bz = sv.bz % WORLD_D;
        v->progress = 0;
        v->wait = 30;
        v->state = STATE_IDLE;
        v->path.len = 0;
        v->path_pos = 0;
        v->job = JOB_NONE;
        v->shirt = sv.shirt;
        v->food = sv.food > FOOD_MAX ? FOOD_MAX : sv.food;
        v->food_timer = 0;
        v->gather_wait = 0;
    }

    int32_t s[BLOCK_COUNT];
    if (fread(s, sizeof(s), 1, f) != 1)
        return false;
    for (int i = 0; i < BLOCK_COUNT; i++)
        stock[i] = s[i] < 0 ? 0 : s[i];
    return true;
}

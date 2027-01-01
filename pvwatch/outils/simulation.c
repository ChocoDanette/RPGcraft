// Joue des parties sans affichage sur un PC, pour regler l'equilibre de PVwatch.
// Arguments : nombre de parties, niveau (0-2, ou -1 = PNJ seulement), erreur de
// visee du joueur simule en degres.
//   cd pvwatch && gcc -O2 -w -Ioutils/hote -Isource outils/simulation.c source/game.c source/arena.c -lm -o /tmp/sim && /tmp/sim 200 1 4
#include <stdio.h>
#include "arena.h"
#include "game.h"

// Joueur simule, sans finesse : va au point, tourne lentement vers le robot
// visible le plus proche, tire avec une erreur de visee, lance ses grenades.
static void bot(Input *in, double error)
{
    static double yaw, wobble;
    Actor *me = &g.act[0];
    int best = -1;
    int32_t dist = F(25);
    memset(in, 0, sizeof(*in));
    if (me->dead) { yaw = 0; return; }
    for (int k = TEAM_SIZE; k < NUM_ACTORS; k++)
    {
        Actor *t = &g.act[k];
        V3 d = { t->p.x - me->p.x, t->p.y - me->p.y, t->p.z - me->p.z }, eye = me->p;
        int32_t l = sqrtf32(mulf32(d.x, d.x) + mulf32(d.y, d.y) + mulf32(d.z, d.z));
        if (t->dead || l >= dist || l < 64) continue;
        eye.y += F(1.3f);
        V3 u = { divf32(d.x, l), divf32(d.y, l), divf32(d.z, l) };
        if (Arena_Ray(eye, u, l) >= l - 64) { best = k; dist = l; }
    }
    V3 way = Arena_ToPoint(me->p);
    bool near = Arena_OnPoint(me->p);
    double want = atan2(way.x, -way.z);
    if (best >= 0) want = atan2(g.act[best].p.x - me->p.x, -(g.act[best].p.z - me->p.z));
    double diff = remainder(want - yaw, 2 * M_PI), step = 0.035; // 120 degres/s
    yaw += diff > step ? step : diff < -step ? -step : diff;
    if (g.frame % 20 == 0) wobble = (rand() % 2001 - 1000) / 1000.0 * error * M_PI / 180;
    in->yaw = (int)((yaw + wobble) * 16384 / M_PI) & 32767;
    in->pitch = -(int)(atan2(0.35, dist / 4096.0) * 16384 / M_PI);
    in->fire = best >= 0 && fabs(diff) < 0.15;
    in->grenade = in->fire && dist < F(12);
    if (!near) // avance dans la direction du chemin, relative au regard
    {
        double a = remainder(atan2(way.x, -way.z) - yaw, 2 * M_PI);
        in->fwd = cos(a) > 0.38 ? 1 : cos(a) < -0.38 ? -1 : 0;
        in->side = sin(a) > 0.38 ? 1 : sin(a) < -0.38 ? -1 : 0;
    }
    else
        in->side = g.frame / 50 & 1 ? 1 : -1;
}

int main(int argc, char **argv)
{
    int games = argc > 1 ? atoi(argv[1]) : 100, wins[2] = { 0, 0 }, stuck = 0;
    int level = argc > 2 ? atoi(argv[2]) : -1, kills = 0, lost = 0;
    double error = argc > 3 ? atof(argv[3]) : 4;
    long frames = 0, deaths = 0, contested = 0, changes = 0;
    Input in = { 0 };
    Arena_Init();
    printf("%d blocs\n", num_blocks);
    for (int n = 0; n < games; n++)
    {
        int owner = -1, still[NUM_ACTORS] = { 0 }, dead[NUM_ACTORS] = { 0 };
        V3 old[NUM_ACTORS];
        srand(n + 1);
        Game_Start(level < 0 ? 1 : level, level >= 0);
        while (g.winner < 0 && g.frame < 15 * 3600)
        {
            if (level >= 0)
                bot(&in, error);
            Game_Update(&in);
            contested += g.contested;
            if (g.owner != owner) { owner = g.owner; changes++; }
            for (int i = 0; i < NUM_ACTORS; i++)
            {
                Actor *a = &g.act[i];
                deaths += a->dead && !dead[i];
                dead[i] = a->dead;
                if (g.frame % 600 == 0) // bloque loin du point pendant 10 s ?
                {
                    stuck += !a->dead && !Arena_OnPoint(a->p) && abs(a->p.x - old[i].x) + abs(a->p.z - old[i].z) < F(0.3f) && g.frame > 600;
                    old[i] = a->p;
                }
            }
        }
        frames += g.frame;
        kills += g.kills;
        lost += g.deaths;
        if (g.winner >= 0)
            wins[g.winner]++;
    }
    printf("victoires %d / %d, non finies %d\nduree moyenne %ld s, morts %ld, dispute %ld %%, prises %ld, blocages %d\n",
           wins[0], wins[1], games - wins[0] - wins[1], frames / games / 60, deaths / games,
           contested * 100 / frames, changes / games, stuck);
    if (level >= 0)
        printf("joueur : %d eliminations, %d morts par partie\n", kills / games, lost / games);
}

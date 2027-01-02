// PVwatch - regles de la capture de point, personnages, tirs
#include "arena.h"
#include "game.h"
#include "models.h"

Game g;

#define BODY_R F(0.4f)
#define BODY_H F(1.9f)
#define GRAVITY F(0.012f)

static const Role roles[NUM_ACTORS] = {
    R_DPS, R_TANK, R_DPS, R_HEAL, R_TANK, R_HEAL,
    R_DPS, R_TANK, R_DPS, R_HEAL, R_TANK, R_HEAL,
};
static const int role_hp[3] = { 350, 200, 175 };
static const int role_dmg[3] = { 16, 14, 7 };
static const int role_rate[3] = { 30, 17, 30 }; // images entre deux tirs

static int rnd(int n) { return rand() % n; }

static void burst(V3 p, int n, int color)
{
    static int next;
    while (n--)
    {
        Bit *b = &g.bits[next++ % MAX_BITS];
        *b = (Bit){ p, { rnd(600) - 300, rnd(600), rnd(600) - 300 }, 20 + rnd(16), color };
    }
}

static void spawn(int i)
{
    Actor *a = &g.act[i];
    int s = TEAM_OF(i) ? -1 : 1, k = i % TEAM_SIZE;
    memset(a, 0, sizeof(*a));
    a->role = roles[i];
    a->hp = a->maxhp = role_hp[a->role];
    a->p = (V3){ s * F(-7.5f + 3 * k), 0, s * F(k & 1 ? 21.5f : 19.5f) };
    if (k == 0) // le joueur est juste devant une porte
        a->p = (V3){ s * F(4), 0, s * F(21) };
    a->yaw = TEAM_OF(i) ? 16384 : 0;
    a->target = a->patient = -1;
    a->shield = SHIELD_MAX;
    a->think = rnd(60);
    a->cool = rnd(30);
}

void Game_Start(int level, bool human)
{
    memset(&g, 0, sizeof(g));
    g.level = level;
    g.human = human;
    g.locked = UNLOCK_TIME;
    g.owner = g.winner = -1;
    g.pack[0].p = (V3){ F(-16), 0, F(0) };
    g.pack[1].p = (V3){ F(16), 0, F(0) };
    for (int i = 0; i < NUM_ACTORS; i++)
        spawn(i);
}

static bool blocked(int i, V3 p)
{
    int base = Arena_Base(p);
    return (base >= 0 && base != TEAM_OF(i)) || Arena_Hit(p, BODY_R, BODY_H);
}

// Deplace un personnage, avec glissement le long des murs et gravite.
static void move(int i, int32_t dx, int32_t dz)
{
    Actor *a = &g.act[i];
    V3 q = a->p;
    q.x += dx;
    if (dx && blocked(i, q)) { q.x = a->p.x; }
    q.z += dz;
    if (dz && blocked(i, q)) { q.z = a->p.z; }
    a->vy -= GRAVITY;
    q.y += a->vy;
    if (Arena_Hit(q, BODY_R, BODY_H))
    {
        q.y = a->p.y;
        // Se pose exactement sur le sol ou la caisse
        while (a->vy < 0 && !Arena_Hit((V3){ q.x, q.y - 32, q.z }, BODY_R, BODY_H))
            q.y -= 32;
        a->vy = 0;
    }
    a->p = q;
}

static int32_t aim_at(V3 from, V3 to, V3 *dir)
{
    int32_t x = to.x - from.x, y = to.y - from.y, z = to.z - from.z;
    int32_t l = sqrtf32(mulf32(x, x) + mulf32(y, y) + mulf32(z, z));
    if (l < 64)
        l = 64;
    *dir = (V3){ divf32(x, l), divf32(y, l), divf32(z, l) };
    return l;
}

static V3 chest(const Actor *a) { V3 p = a->p; p.y += F(1.3f); return p; }

static bool sees(const Actor *a, const Actor *b, int32_t *dist)
{
    V3 d, o = chest(a);
    *dist = aim_at(o, chest(b), &d);
    return Arena_Ray(o, d, *dist) >= *dist - 64;
}

static void fire(int owner, V3 p, V3 d, int32_t speed, int dmg, int color)
{
    for (int i = 0; i < MAX_SHOTS; i++)
        if (g.shot[i].life == 0)
        {
            g.shot[i] = (Shot){ p, d, speed, 80, dmg, owner, color };
            return;
        }
}

static void hurt(int i, int dmg, int from)
{
    Actor *a = &g.act[i];
    if (a->dead || g.winner >= 0)
        return;
    // Les robots frappent plus ou moins fort selon la difficulte
    static const int scale[3] = { 6, 9, 11 };
    if (g.human && TEAM_OF(from))
        dmg = (dmg * scale[g.level] + 4) / 8;
    a->hp -= dmg;
    a->flash = 4;
    if (i == 0)
        g.hurt = 12;
    if (from == 0)
        g.hit = 8;
    if (a->hp > 0)
        return;
    a->hp = 0;
    // L'equipe qui tient le point revient moins vite : la partie reste ouverte
    a->dead = g.owner == TEAM_OF(i) ? RESPAWN_HOLDER : RESPAWN_TIME;
    burst(chest(a), 14, TEAM_OF(i) ? C_ORANGE : C_CYAN);
    if (from == 0)
        g.kills++;
    if (i == 0)
        g.deaths++;
}

// ---------------------------------------------------------------------- PNJ
static void perceive(int i)
{
    Actor *a = &g.act[i];
    int foe = TEAM_OF(i) ? 0 : TEAM_SIZE, friend = TEAM_OF(i) ? TEAM_SIZE : 0;
    int32_t best = F(26), l;
    a->target = -1;
    for (int k = foe; k < foe + TEAM_SIZE; k++)
    {
        const Actor *b = &g.act[k];
        // Distance approchee d'abord : le rayon coute plus cher
        if (b->dead || abs(b->p.x - a->p.x) > best || abs(b->p.z - a->p.z) > best)
            continue;
        if (sees(a, b, &l) && l < best) { best = l; a->target = k; }
    }
    a->patient = -1;
    if (a->role != R_HEAL)
        return;
    int worst = 256;
    for (int k = friend; k < friend + TEAM_SIZE; k++)
    {
        const Actor *b = &g.act[k];
        int part = b->hp * 256 / b->maxhp;
        if (k != i && !b->dead && part < worst && sees(a, b, &l) && l < F(14)) { worst = part; a->patient = k; }
    }
}

// Les tanks tiennent le centre ; les autres se placent autour, plutot de leur
// cote de l'arene.
static void choose_place(int i)
{
    Actor *a = &g.act[i];
    int32_t r = a->role == R_TANK ? F(2.5f) : F(5);
    int32_t back = a->role == R_TANK ? F(0.5f) : a->role == R_DPS ? F(1.5f) : F(3);
    do
    {
        a->gx = rnd(2 * r) - r;
        a->gz = rnd(2 * r) - r + (TEAM_OF(i) ? -back : back);
    } while (Arena_Hit((V3){ a->gx, 0, a->gz }, BODY_R, BODY_H));
}

static void turn(Actor *a, V3 d)
{
    int32_t s = sinLerp(a->yaw), c = cosLerp(a->yaw);
    int32_t cross = mulf32(c, d.x) + mulf32(s, d.z), dot = mulf32(s, d.x) - mulf32(c, d.z);
    a->yaw = (a->yaw + (dot < 0 ? (cross < 0 ? -700 : 700) : cross / 6)) & 32767;
}

// Ecarte les personnages qui se chevauchent
static V3 separation(int i)
{
    const Actor *a = &g.act[i];
    V3 v = { 0, 0, 0 };
    for (int k = 0; k < NUM_ACTORS; k++)
    {
        int32_t x = a->p.x - g.act[k].p.x, z = a->p.z - g.act[k].p.z;
        if (k == i || g.act[k].dead || abs(x) > F(1.1f) || abs(z) > F(1.1f))
            continue;
        v.x += x == 0 ? (i < k ? 60 : -60) : x > 0 ? 90 : -90;
        v.z += z == 0 ? 0 : z > 0 ? 90 : -90;
    }
    return v;
}

static void npc(int i)
{
    Actor *a = &g.act[i];
    // Perception et decisions etalees : un PNJ toutes les 12 images environ
    if ((g.frame + i) % NUM_ACTORS == 0)
        perceive(i);
    if (--a->think <= 0)
    {
        a->think = 90 + rnd(90);
        choose_place(i);
    }
    if (a->target >= 0 && g.act[a->target].dead)
        a->target = -1;

    // Deplacement : le chemin jusqu'au point, puis une place autour
    V3 d;
    int32_t speed = a->role == R_TANK ? F(0.065f) : F(0.075f);
    if (abs(a->p.x) > F(8.5f) || abs(a->p.z) > F(8.5f))
    {
        d = Arena_ToPoint(a->p);
        if (a->target >= 0)
            speed = speed * 3 / 4;
    }
    else
    {
        int32_t x = a->gx - a->p.x, z = a->gz - a->p.z, l = sqrtf32(mulf32(x, x) + mulf32(z, z));
        d = l < F(0.3f) ? (V3){ 0, 0, 0 } : (V3){ divf32(x, l), 0, divf32(z, l) };
        speed = speed * 2 / 3;
    }
    // Coince (coin de mur, caisse) : part un moment dans une direction au hasard
    V3 m = d;
    if (a->steer > 0)
    {
        a->steer--;
        m = dir_of(a->steer_yaw, 0);
    }
    V3 away = separation(i), old = a->p;
    move(i, mulf32(m.x, speed) + away.x, mulf32(m.z, speed) + away.z);
    if (abs(a->p.x - old.x) + abs(a->p.z - old.z) > speed / 3 || !(d.x | d.z))
        a->blocked = 0;
    else if (++a->blocked > 15)
    {
        a->blocked = 0;
        a->steer = 15 + rnd(25);
        a->steer_yaw = rnd(32768);
    }
    if (d.x | d.z)
        a->anim += 800;

    // Soin : 20 points par seconde
    if (a->patient >= 0)
    {
        Actor *b = &g.act[a->patient];
        if (b->dead || b->hp >= b->maxhp)
            a->patient = -1;
        else if (g.frame % 3 == 0)
            b->hp++;
    }

    if (a->cool)
        a->cool--;
    if (a->target < 0)
    {
        if (d.x | d.z)
            turn(a, d);
        return;
    }
    V3 o = chest(a), t;
    int32_t l = aim_at(o, chest(&g.act[a->target]), &t);
    turn(a, t);
    if (a->cool || a->patient >= 0 || l > F(26))
        return;
    // Imprecision, plus grande pour les robots en facile
    static const int spread[3] = { 400, 270, 230 };
    int e = TEAM_OF(i) && g.human ? spread[g.level] : 280;
    t.x += rnd(2 * e) - e;
    t.y += rnd(2 * e) - e;
    t.z += rnd(2 * e) - e;
    o.x += t.x / 2;
    o.z += t.z / 2;
    fire(i, o, t, F(0.45f), role_dmg[a->role], TEAM_OF(i) ? C_RED : a->role == R_HEAL ? C_GREEN : C_CYAN);
    a->cool = role_rate[a->role] + rnd(8);
}

// ------------------------------------------------------------------- joueur
static void player(const Input *in)
{
    Actor *a = &g.act[0];
    int32_t s = sinLerp(in->yaw), c = cosLerp(in->yaw), speed = F(0.09f);
    a->yaw = in->yaw;
    V3 m = { s * in->fwd + c * in->side, 0, -c * in->fwd + s * in->side };
    if (in->fwd && in->side)
        m = (V3){ mulf32(m.x, F(0.707f)), 0, mulf32(m.z, F(0.707f)) };

    if (g.dash_cool)
        g.dash_cool--;
    if (g.grenade_cool)
        g.grenade_cool--;
    if (in->dash && g.dash_cool == 0)
    {
        g.dash = 12;
        g.dash_cool = DASH_COOL;
        g.dash_dir = (m.x | m.z) ? m : (V3){ s, 0, -c }; // sans direction : tout droit
    }
    if (g.dash)
    {
        g.dash--;
        m = g.dash_dir;
        speed = F(0.5f);
        a->vy = 0;
    }
    if (in->jump && a->vy == 0 && Arena_Hit((V3){ a->p.x, a->p.y - 64, a->p.z }, BODY_R, BODY_H))
        a->vy = F(0.2f);
    move(0, mulf32(m.x, speed), mulf32(m.z, speed));
    if (m.x | m.z)
        a->anim += 900;

    V3 d = dir_of(in->yaw, in->pitch), eye = a->p;
    eye.y += F(1.65f);
    if (a->cool)
        a->cool--;
    if (in->fire && a->cool == 0)
    {
        // Le tir part de l'arme mais va la ou pointe le viseur
        V3 o = eye, to, t;
        int32_t l = Arena_Ray(eye, d, F(40));
        if (l < F(3))
            l = F(3);
        to = (V3){ eye.x + mulf32(d.x, l), eye.y + mulf32(d.y, l), eye.z + mulf32(d.z, l) };
        o.x += mulf32(c, F(0.15f));
        o.z += mulf32(s, F(0.15f));
        o.y -= F(0.1f);
        aim_at(o, to, &t);
        fire(0, o, t, F(0.8f), 10, C_ORANGE);
        a->cool = 8;
    }
    if (in->grenade && g.grenade_cool == 0)
    {
        g.grenade_cool = GRENADE_COOL;
        g.grenade.p = eye;
        g.grenade.v = (V3){ mulf32(d.x, F(0.32f)), mulf32(d.y, F(0.32f)) + F(0.08f), mulf32(d.z, F(0.32f)) };
        g.grenade.life = 120;
    }
}

static void explode(V3 p)
{
    burst(p, 30, C_GOLD);
    g.grenade.life = 0;
    for (int k = TEAM_SIZE; k < NUM_ACTORS; k++)
    {
        V3 d;
        int32_t l = aim_at(p, chest(&g.act[k]), &d);
        if (!g.act[k].dead && l < F(4))
            hurt(k, l < F(2) ? 70 : 40, 0);
    }
}

static void update_grenade(void)
{
    if (g.grenade.life == 0)
        return;
    V3 *p = &g.grenade.p, *v = &g.grenade.v;
    v->y -= F(0.009f);
    *p = (V3){ p->x + v->x, p->y + v->y, p->z + v->z };
    bool boom = --g.grenade.life == 0 || Arena_Hit(*p, 0, 1);
    for (int k = TEAM_SIZE; k < NUM_ACTORS && !boom; k++)
    {
        const Actor *t = &g.act[k];
        boom = !t->dead && abs(p->x - t->p.x) < F(0.7f) && abs(p->z - t->p.z) < F(0.7f)
               && p->y > t->p.y && p->y < t->p.y + F(2.2f);
    }
    if (boom)
        explode(*p);
}

// -------------------------------------------------------------------- tirs
// Le bouclier d'un tank arrete les tirs qui viennent de face
static bool hits_shield(const Shot *s, const Actor *t)
{
    if (t->role != R_TANK || t->shield <= 0 || t->dead)
        return false;
    int32_t x = s->p.x - t->p.x, z = s->p.z - t->p.z, y = s->p.y - t->p.y;
    if (y < 0 || y > F(2.6f) || abs(x) > F(2.5f) || abs(z) > F(2.5f))
        return false;
    int32_t sn = sinLerp(t->yaw), c = cosLerp(t->yaw);
    int32_t front = mulf32(x, sn) - mulf32(z, c), side = mulf32(x, c) + mulf32(z, sn);
    return front > F(0.8f) && front < F(1.7f) && abs(side) < F(1.6f)
           && mulf32(s->d.x, sn) - mulf32(s->d.z, c) < 0;
}

static void update_shot(Shot *s)
{
    int team = TEAM_OF(s->owner), foe = team ? 0 : TEAM_SIZE;
    s->life--;
    // Deux demi-pas : un tir rapide ne doit pas traverser quelqu'un
    for (int step = 0; step < 2 && s->life; step++)
    {
        s->p.x += mulf32(s->d.x, s->speed / 2);
        s->p.y += mulf32(s->d.y, s->speed / 2);
        s->p.z += mulf32(s->d.z, s->speed / 2);
        for (int k = foe; k < foe + TEAM_SIZE; k++)
        {
            Actor *t = &g.act[k];
            if (t->dead)
                continue;
            if (hits_shield(s, t))
            {
                t->shield -= s->dmg;
                if (t->shield <= 0)
                {
                    t->shield = 0;
                    t->shield_wait = 5 * 60;
                    burst(s->p, 12, C_CYAN);
                }
                s->life = 0;
                break;
            }
            int32_t dy = s->p.y - t->p.y;
            if (abs(s->p.x - t->p.x) < F(0.5f) && abs(s->p.z - t->p.z) < F(0.5f) && dy > 0 && dy < F(2.1f))
            {
                // Tir a la tete du joueur : degats doubles
                hurt(k, s->owner == 0 && dy > F(1.55f) ? 2 * s->dmg : s->dmg, s->owner);
                burst(s->p, 2, s->color);
                s->life = 0;
                break;
            }
        }
    }
    int base = Arena_Base(s->p);
    if (s->life && ((base >= 0 && base != team) || Arena_Hit(s->p, 0, 1)))
    {
        burst(s->p, 2, s->color);
        s->life = 0;
    }
}

// ------------------------------------------------------------------- regles
static void update_point(void)
{
    if (g.locked)
    {
        g.locked--;
        return;
    }
    int n[2] = { 0, 0 };
    for (int i = 0; i < NUM_ACTORS; i++)
        if (!g.act[i].dead && Arena_OnPoint(g.act[i].p))
            n[TEAM_OF(i)]++;

    g.contested = n[0] && n[1];
    if (!g.contested)
    {
        int t = n[1] > 0, count = n[t] > 3 ? 3 : n[t];
        if (count == 0 || t == g.owner) // la capture adverse retombe
            g.cap -= g.cap > 0;
        else if (g.cap > 0 && g.cap_team != t)
            g.cap = g.cap > 6 ? g.cap - 6 : 0;
        else
        {
            g.cap_team = t;
            g.cap += 1 + count;
            if (g.cap >= CAPTURE_MAX)
            {
                g.owner = t;
                g.cap = 0;
            }
        }
    }
    g.overtime = false;
    if (g.owner < 0)
        return;
    int *score = &g.score[g.owner];
    if (*score < SCORE_MAX - 1)
        (*score)++;
    else if (n[!g.owner] || (g.cap && g.cap_team != g.owner))
        g.overtime = true; // prolongation tant que l'adversaire s'accroche
    else
    {
        *score = SCORE_MAX;
        g.winner = g.owner;
    }
}

static void update_body(int i)
{
    Actor *a = &g.act[i];
    if (a->flash)
        a->flash--;
    if (Arena_Base(a->p) == TEAM_OF(i) && a->hp < a->maxhp) // soin dans sa base
        a->hp = a->hp + 2 > a->maxhp ? a->maxhp : a->hp + 2;
    if (a->shield_wait)
    {
        if (--a->shield_wait == 0)
            a->shield = SHIELD_MAX;
    }
    else if (a->shield < SHIELD_MAX && (g.frame & 3) == 0)
        a->shield++;
    for (int k = 0; k < NUM_PACKS; k++)
    {
        Pack *p = &g.pack[k];
        if (!p->wait && a->hp < a->maxhp && abs(a->p.x - p->p.x) < ONE && abs(a->p.z - p->p.z) < ONE && a->p.y < ONE)
        {
            a->hp = a->hp + 100 > a->maxhp ? a->maxhp : a->hp + 100;
            p->wait = 15 * 60;
        }
    }
}

void Game_Update(const Input *in)
{
    g.frame++;
    if (g.hit)
        g.hit--;
    if (g.hurt)
        g.hurt--;
    if (g.winner < 0)
    {
        for (int n = 0; n < NUM_ACTORS; n++)
        {
            // Ordre inverse une image sur deux : aucune equipe n'agit en premier
            int i = g.frame & 1 ? n : NUM_ACTORS - 1 - n;
            Actor *a = &g.act[i];
            if (a->dead)
            {
                if (--a->dead == 0)
                    spawn(i);
                continue;
            }
            if (i == 0 && g.human)
                player(in);
            else
                npc(i);
            update_body(i);
        }
        for (int k = 0; k < NUM_PACKS; k++)
            if (g.pack[k].wait)
                g.pack[k].wait--;
        for (int i = 0; i < MAX_SHOTS; i++)
            if (g.shot[i].life)
                update_shot(&g.shot[i]);
        update_grenade();
        update_point();
    }
    for (int i = 0; i < MAX_BITS; i++)
    {
        Bit *b = &g.bits[i];
        if (b->life == 0)
            continue;
        b->life--;
        b->p = (V3){ b->p.x + b->v.x, b->p.y + b->v.y, b->p.z + b->v.z };
        b->v.y -= 24;
    }
}

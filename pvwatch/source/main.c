// PVwatch : prototype de FPS a heros contre robots pour Nintendo DS.
// Ecran du haut : 3D. Ecran du bas : visee au stylet, mesures.
#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define F(x) ((int32_t)((x) * 4096.0f))
#define ONE 4096

// Numero du build GitHub (donne par le workflow)
#ifdef BUILD_ID
#define BUILD_NAME "build " BUILD_ID
#else
#define BUILD_NAME "build local"
#endif
typedef struct { int32_t x, y, z; } V3;

// ------------------------------------------------------------ display lists
typedef struct { uint32_t *w; int n, pack, slot; } DL;
static void dl_begin(DL *d, uint32_t *buf) { d->w = buf; d->n = 1; d->slot = 4; }
static void dl_cmd(DL *d, uint32_t cmd)
{
    if (d->slot == 4) { d->pack = d->n++; d->w[d->pack] = 0; d->slot = 0; }
    d->w[d->pack] |= cmd << (8 * d->slot++);
}
static void dl_p(DL *d, uint32_t v) { d->w[d->n++] = v; }
static void dl_vtx(DL *d, int x, int y, int z)
{
    dl_cmd(d, 0x23);
    dl_p(d, (x & 0xFFFF) | (y << 16));
    dl_p(d, z & 0xFFFF);
}
static void dl_end(DL *d) { d->w[0] = d->n - 1; DC_FlushRange(d->w, d->n * 4); }

static void dl_normal_from(DL *d, V3 a, V3 b, V3 c)
{
    float ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z;
    float vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
    float x = uy * vz - uz * vy, y = uz * vx - ux * vz, z = ux * vy - uy * vx;
    float l = __builtin_sqrtf(x * x + y * y + z * z);
    int nx = x / l * 511, ny = y / l * 511, nz = z / l * 511;
    dl_cmd(d, 0x21);
    dl_p(d, (nx & 0x3FF) | ((ny & 0x3FF) << 10) | ((nz & 0x3FF) << 20));
}
static void dl_quad(DL *d, V3 a, V3 b, V3 c, V3 e)
{
    dl_normal_from(d, a, b, c);
    V3 v[4] = { a, b, c, e };
    for (int i = 0; i < 4; i++) dl_vtx(d, v[i].x, v[i].y, v[i].z);
}

// Formes elementaires des personnages (cube unite, mis a l'echelle)
enum { S_BOX, S_TAPER, S_ROUND, S_COUNT };
static uint32_t shape[S_COUNT][420];

static void make_box(uint32_t *buf, int top)
{
    DL d; dl_begin(&d, buf);
    dl_cmd(&d, 0x40); dl_p(&d, 1);
    int b = 2048, t = top;
    V3 p[8] = { {-b,-b, b},{b,-b, b},{b,-b,-b},{-b,-b,-b},
                {-t, b, t},{t, b, t},{t, b,-t},{-t, b,-t} };
    static const u8 q[6][4] = {{0,1,5,4},{1,2,6,5},{2,3,7,6},{3,0,4,7},{4,5,6,7},{3,2,1,0}};
    for (int i = 0; i < 6; i++) dl_quad(&d, p[q[i][0]], p[q[i][1]], p[q[i][2]], p[q[i][3]]);
    dl_cmd(&d, 0x41);
    dl_end(&d);
}
static void make_round(uint32_t *buf)
{
    DL d; dl_begin(&d, buf);
    dl_cmd(&d, 0x40); dl_p(&d, 1);
    static const float ry[4] = { -0.5f, -0.2f, 0.25f, 0.5f }, rr[4] = { 0.3f, 0.5f, 0.45f, 0.2f };
    V3 r[4][8];
    for (int k = 0; k < 4; k++)
        for (int i = 0; i < 8; i++) {
            int a = i * 4096 + 2048;
            r[k][i].x = (int)(rr[k] * sinLerp(a)); r[k][i].z = (int)(rr[k] * cosLerp(a)); r[k][i].y = F(ry[k]);
        }
    for (int k = 0; k < 3; k++)
        for (int i = 0; i < 8; i++) {
            int j = (i + 1) & 7;
            dl_quad(&d, r[k][i], r[k][j], r[k + 1][j], r[k + 1][i]);
        }
    V3 *t = r[3];
    dl_quad(&d, t[0], t[1], t[2], t[3]); dl_quad(&d, t[0], t[3], t[4], t[7]); dl_quad(&d, t[4], t[5], t[6], t[7]);
    dl_cmd(&d, 0x41);
    dl_end(&d);
}

// ------------------------------------------------------------------ textures
static int tex_floor, tex_wall, tex_crate, tex_swatch;
static u16 tb[64 * 64];
static u16 mkrgb(int r, int g, int b)
{
    r = r < 0 ? 0 : r > 31 ? 31 : r; g = g < 0 ? 0 : g > 31 ? 31 : g; b = b < 0 ? 0 : b > 31 ? 31 : b;
    return RGB15(r, g, b) | BIT(15);
}
static int upload(int size, int s)
{
    int id; glGenTextures(1, &id); glBindTexture(0, id);
    glTexImage2D(0, 0, GL_RGBA, s, s, 0, TEXGEN_TEXCOORD | GL_TEXTURE_WRAP_S | GL_TEXTURE_WRAP_T, tb);
    return id;
}
enum { C_WHITE, C_ORANGE, C_NAVY, C_STEEL, C_DARK, C_RED, C_GOLD, C_TEAL, C_GREEN, C_SKIN, C_PURPLE, C_CYAN };
static const u8 pal[12][3] = { {30,30,31},{31,17,4},{7,10,19},{20,22,25},{8,9,12},{29,6,6},{30,24,8},{6,22,23},{12,26,10},{29,21,16},{18,9,25},{12,29,31} };
static void make_textures(void)
{
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        int e = (x % 32 == 0 || y % 32 == 0) ? -7 : (x % 32 == 1 || y % 32 == 1) ? 3 : 0;
        int n = rand() % 3 - 1, ch = ((x / 32 + y / 32) & 1) * 2;
        tb[y * 64 + x] = mkrgb(25 + e + n - ch, 24 + e + n - ch, 22 + e + n - ch);
    }
    tex_floor = upload(TEXTURE_SIZE_64, 64);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        int r = 28, g = 27, b = 25, n = rand() % 2;
        if (y >= 48) { r = 9; g = 15; b = 23; }
        if (y == 47 || y == 48) { r = g = b = 13; }
        if (x == 0 || (y == 0)) { r -= 9; g -= 9; b -= 8; }
        if (x > 14 && x < 50 && y > 10 && y < 34) {      // fenetre
            r = 9; g = 19 + (34 - y) / 6; b = 25 + (34 - y) / 5;
            if (((x + y) % 23) < 5) { r += 6; g += 5; b += 3; }
            if (x == 15 || x == 49 || y == 11 || y == 33 || x == 32) { r = 30; g = 18; b = 6; }
        }
        tb[y * 64 + x] = mkrgb(r - n, g - n, b - n);
    }
    tex_wall = upload(TEXTURE_SIZE_64, 64);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        int r = 29, g = 18, b = 7, n = rand() % 2, m = x % 32, k = y % 32;
        if (m < 3 || m > 28 || k < 3 || k > 28) { r = 17; g = 19; b = 22; }
        else if (((m + k) % 12) < 5 && k > 20) { r = 7; g = 7; b = 9; }
        if (m == 0 || k == 0) { r = g = b = 9; }
        tb[y * 64 + x] = mkrgb(r - n, g - n, b - n);
    }
    tex_crate = upload(TEXTURE_SIZE_64, 64);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        int c = (y / 16) * 4 + x / 16; if (c > 11) c = 0;
        tb[y * 64 + x] = mkrgb(pal[c][0], pal[c][1], pal[c][2]);
    }
    tex_swatch = upload(TEXTURE_SIZE_64, 64);
}
static inline void swatch(int c) { GFX_TEX_COORD = TEXTURE_PACK(inttot16((c % 4) * 16 + 8), inttot16((c / 4) * 16 + 8)); }

// --------------------------------------------------------------------- arene
typedef struct { V3 lo, hi; int tex; uint32_t *list; V3 mid; int32_t rad; } Block;
#define MAXB 48
static Block blk[MAXB]; static int nblk;
static void add(float x0, float y0, float z0, float x1, float y1, float z1, int tex)
{
    Block *b = &blk[nblk++];
    b->lo = (V3){ F(x0), F(y0), F(z0) }; b->hi = (V3){ F(x1), F(y1), F(z1) }; b->tex = tex;
}
static uint32_t scratch[20000];
static int arena_quads;
#define WS 8 // les sommets sont divises par 8 (portee +-64 m)
static void face(DL *d, V3 o, V3 u, V3 v, int nu, int nv, int shade, bool vert)
{
    for (int i = 0; i < nu; i++) for (int j = 0; j < nv; j++) {
        static const u8 cu[4] = {0,1,1,0}, cv[4] = {0,0,1,1};
        for (int k = 0; k < 4; k++) {
            int a = i + cu[k], c = j + cv[k];
            V3 p = { o.x + u.x * a / nu + v.x * c / nv, o.y + u.y * a / nu + v.y * c / nv, o.z + u.z * a / nu + v.z * c / nv };
            int s = shade; if (vert && c == 0) s = s * 5 / 8;   // fausse occlusion au sol
            dl_cmd(d, 0x20); dl_p(d, RGB15(s, s, s > 29 ? 31 : s + 2));
            int tu = (u.x ? p.x : p.z) * 16 / ONE, tv = vert ? 64 * 4 - p.y * 16 / ONE : p.z * 16 / ONE;
            dl_cmd(d, 0x22); dl_p(d, TEXTURE_PACK(inttot16(tu), inttot16(tv)));
            dl_vtx(d, p.x / WS, p.y / WS, p.z / WS);
        }
        arena_quads++;
    }
}
static int seg(int32_t l) { int n = (l + F(3.9f)) / F(4); return n < 1 ? 1 : n; }
static void build_arena(void)
{
    add(-24, -1, -24, 24, 0, 24, 0);
    add(-25, 0, -25, 25, 7, -24, 1); add(-25, 0, 24, 25, 7, 25, 1);
    add(-25, 0, -24, -24, 7, 24, 1); add(24, 0, -24, 25, 7, 24, 1);
    // batiments, passerelles, estrades
    add(-18, 0, -18, -10, 4, -10, 1); add(10, 0, -18, 18, 4, -10, 1);
    add(-18, 0, 8, -10, 4, 16, 1);    add(10, 0, 8, 18, 4, 16, 1);
    add(-10, 3.5f, -15, 10, 4, -13, 2); add(-10, 3.5f, 11, 10, 4, 13, 2);
    add(-3, 0, -3, 3, 1, 3, 0); add(-1, 1, -1, 1, 5, 1, 2);
    static const s8 cr[16][2] = {{-8,-6},{7,-7},{-7,6},{8,5},{-20,0},{19,0},{0,-19},{0,18},{-14,-2},{13,2},{-5,-10},{5,9},{-21,-20},{20,20},{-6,0},{6,-1}};
    for (int i = 0; i < 16; i++) { int h = 1 + (i % 3 == 0); add(cr[i][0], 0, cr[i][1], cr[i][0] + 1.5f + (i & 1), h, cr[i][1] + 1.5f, 2); }
    for (int i = 0; i < nblk; i++) {
        Block *b = &blk[i]; DL d; dl_begin(&d, scratch);
        dl_cmd(&d, 0x40); dl_p(&d, 1);
        V3 l = b->lo, h = b->hi; int32_t dx = h.x - l.x, dy = h.y - l.y, dz = h.z - l.z;
        int nx = seg(dx), ny = seg(dy), nz = seg(dz);
        face(&d, (V3){l.x,h.y,h.z}, (V3){dx,0,0}, (V3){0,0,-dz}, nx, nz, 31, false);
        if (i) {
            face(&d, (V3){l.x,l.y,h.z}, (V3){dx,0,0}, (V3){0,dy,0}, nx, ny, 27, true);
            face(&d, (V3){h.x,l.y,l.z}, (V3){-dx,0,0}, (V3){0,dy,0}, nx, ny, 20, true);
            face(&d, (V3){h.x,l.y,h.z}, (V3){0,0,-dz}, (V3){0,dy,0}, nz, ny, 24, true);
            face(&d, (V3){l.x,l.y,l.z}, (V3){0,0,dz}, (V3){0,dy,0}, nz, ny, 17, true);
            if (l.y > 0) face(&d, (V3){l.x,l.y,l.z}, (V3){dx,0,0}, (V3){0,0,dz}, nx, nz, 12, false);
        }
        dl_cmd(&d, 0x41);
        b->list = malloc(d.n * 4); memcpy(b->list, scratch, d.n * 4);
        b->list[0] = d.n - 1; DC_FlushRange(b->list, d.n * 4);
        b->mid = (V3){ (l.x + h.x) / 2, (l.y + h.y) / 2, (l.z + h.z) / 2 };
        b->rad = sqrtf32(mulf32(dx / 2, dx / 2) + mulf32(dy / 2, dy / 2) + mulf32(dz / 2, dz / 2));
    }
}
static bool hit_world(V3 p, int32_t r, int32_t h)
{
    for (int i = 0; i < nblk; i++) {
        Block *b = &blk[i];
        if (p.x + r > b->lo.x && p.x - r < b->hi.x && p.z + r > b->lo.z && p.z - r < b->hi.z && p.y < b->hi.y && p.y + h > b->lo.y) return true;
    }
    return false;
}
static int nrays;
// distance (0..max) au premier obstacle ; dir unitaire
static int32_t ray_world(V3 o, V3 dir, int32_t max)
{
    nrays++;
    int32_t inv[3], *od = &o.x, *dd = &dir.x;
    for (int k = 0; k < 3; k++) { int32_t v = dd[k]; if (v > -16 && v < 16) v = v < 0 ? -16 : 16; inv[k] = divf32(ONE, v); }
    int32_t best = max;
    for (int i = 0; i < nblk; i++) {
        int32_t t0 = 0, t1 = best, *lo = &blk[i].lo.x, *hi = &blk[i].hi.x; int k;
        for (k = 0; k < 3; k++) {
            int32_t a = mulf32(lo[k] - od[k], inv[k]), b = mulf32(hi[k] - od[k], inv[k]);
            if (a > b) { int32_t t = a; a = b; b = t; }
            if (a > t0) t0 = a;
            if (b < t1) t1 = b;
            if (t0 > t1) break;
        }
        if (k == 3) best = t0;
    }
    return best;
}

// --------------------------------------------------------------- personnages
enum { K_TANK, K_DPS, K_HEAL, K_BOT, K_BIGBOT };
typedef struct { u8 shape, color, bone; s8 x, y, z; u8 sx, sy, sz; } Part; // en 1/32 m
enum { B_BODY, B_ARML, B_ARMR, B_LEGL, B_LEGR, B_HEAD };
static const Part p_hero[3][20] = {
  { // tank
    {S_TAPER,C_STEEL,B_BODY,0,46,0,34,30,22},{S_BOX,C_GOLD,B_BODY,0,50,-11,18,14,6},{S_BOX,C_DARK,B_BODY,0,29,0,22,8,16},
    {S_ROUND,C_STEEL,B_HEAD,0,66,-1,13,15,14},{S_BOX,C_CYAN,B_HEAD,0,66,-7,9,3,4},
    {S_ROUND,C_GOLD,B_ARML,-23,58,0,17,15,18},{S_BOX,C_DARK,B_ARML,-23,46,0,9,14,10},{S_TAPER,C_STEEL,B_ARML,-23,36,-4,12,14,14},
    {S_ROUND,C_GOLD,B_ARMR,23,58,0,17,15,18},{S_BOX,C_DARK,B_ARMR,23,46,0,9,14,10},{S_TAPER,C_STEEL,B_ARMR,23,36,-4,12,14,14},{S_BOX,C_DARK,B_ARMR,23,34,-18,8,8,24},
    {S_BOX,C_DARK,B_LEGL,-9,22,0,10,14,12},{S_TAPER,C_STEEL,B_LEGL,-9,9,0,14,18,18},{S_BOX,C_DARK,B_LEGR,9,22,0,10,14,12},{S_TAPER,C_STEEL,B_LEGR,9,9,0,14,18,18} },
  { // attaque
    {S_TAPER,C_ORANGE,B_BODY,0,44,0,20,20,13},{S_BOX,C_WHITE,B_BODY,0,46,-6,12,10,4},{S_BOX,C_NAVY,B_BODY,0,31,0,15,8,11},{S_BOX,C_DARK,B_BODY,0,45,9,12,14,6},
    {S_ROUND,C_SKIN,B_HEAD,0,61,0,12,14,13},{S_ROUND,C_PURPLE,B_HEAD,0,64,2,14,12,14},{S_BOX,C_CYAN,B_HEAD,0,61,-6,11,3,3},
    {S_ROUND,C_WHITE,B_ARML,-14,51,0,9,9,10},{S_BOX,C_SKIN,B_ARML,-14,42,-1,6,12,6},{S_BOX,C_DARK,B_ARML,-14,34,-4,7,7,10},
    {S_ROUND,C_WHITE,B_ARMR,14,51,0,9,9,10},{S_BOX,C_SKIN,B_ARMR,14,42,-1,6,12,6},{S_BOX,C_WHITE,B_ARMR,14,35,-10,6,8,22},
    {S_BOX,C_NAVY,B_LEGL,-5,21,0,8,16,9},{S_TAPER,C_WHITE,B_LEGL,-5,7,-1,9,14,12},{S_BOX,C_NAVY,B_LEGR,5,21,0,8,16,9},{S_TAPER,C_WHITE,B_LEGR,5,7,-1,9,14,12} },
  { // soin
    {S_TAPER,C_WHITE,B_BODY,0,44,0,18,20,13},{S_BOX,C_GREEN,B_BODY,0,47,-6,5,12,4},{S_TAPER,C_TEAL,B_BODY,0,28,0,22,14,18},{S_BOX,C_GREEN,B_BODY,-9,50,10,3,26,8},{S_BOX,C_GREEN,B_BODY,9,50,10,3,26,8},
    {S_ROUND,C_SKIN,B_HEAD,0,61,0,12,14,13},{S_ROUND,C_GOLD,B_HEAD,0,65,2,14,11,14},
    {S_BOX,C_WHITE,B_ARML,-13,45,-1,7,18,7},{S_BOX,C_TEAL,B_ARML,-13,34,-3,6,7,8},
    {S_BOX,C_WHITE,B_ARMR,13,45,-1,7,18,7},{S_BOX,C_STEEL,B_ARMR,13,36,-12,4,4,40},{S_ROUND,C_GREEN,B_ARMR,13,36,-32,8,8,8},
    {S_BOX,C_WHITE,B_LEGL,-5,13,0,7,24,8},{S_BOX,C_TEAL,B_LEGL,-5,3,-1,8,6,12},{S_BOX,C_WHITE,B_LEGR,5,13,0,7,24,8},{S_BOX,C_TEAL,B_LEGR,5,3,-1,8,6,12} } };
static const Part p_bot[14] = {
    {S_TAPER,C_WHITE,B_BODY,0,44,0,20,18,15},{S_BOX,C_DARK,B_BODY,0,31,0,9,10,8},{S_BOX,C_RED,B_BODY,0,45,-7,8,5,4},
    {S_BOX,C_STEEL,B_HEAD,0,59,0,10,9,12},{S_BOX,C_RED,B_HEAD,0,60,-6,8,3,2},
    {S_BOX,C_STEEL,B_ARML,-14,49,0,8,8,9},{S_BOX,C_DARK,B_ARML,-14,38,-2,5,16,6},
    {S_BOX,C_STEEL,B_ARMR,14,49,0,8,8,9},{S_BOX,C_DARK,B_ARMR,14,38,-8,7,8,24},
    {S_BOX,C_DARK,B_LEGL,-6,20,0,6,14,7},{S_TAPER,C_WHITE,B_LEGL,-6,7,-1,8,14,11},{S_BOX,C_DARK,B_LEGR,6,20,0,6,14,7},{S_TAPER,C_WHITE,B_LEGR,6,7,-1,8,14,11} };

typedef struct { V3 p; int32_t vy; int yaw, kind, hp, maxhp, cool, target, steer, anim, flash, dead; bool sees; } Actor;
#define MAXBOT 24
#define NHERO 4 // 0 = joueur
static Actor act[NHERO + MAXBOT]; static int nbots = 8;
#define NACT (NHERO + nbots)
typedef struct { V3 p, d; int life; u8 foe, color; } Shot;
#define MAXS 64
static Shot shot[MAXS];
typedef struct { V3 p, v; int life; u8 color; } Bit;
#define MAXP 64
static Bit bits[MAXP]; static int bitn;
static int kills, frame_no;

static V3 dir_of(int yaw, int pitch)
{
    int32_t c = cosLerp(pitch);
    return (V3){ mulf32(sinLerp(yaw), c), sinLerp(pitch), -mulf32(cosLerp(yaw), c) };
}
static void burst(V3 p, int n, int color)
{
    while (n--) { Bit *b = &bits[bitn++ % MAXP]; b->p = p; b->life = 20 + rand() % 16; b->color = color;
        b->v = (V3){ rand() % 600 - 300, rand() % 600, rand() % 600 - 300 }; }
}
static void fire(V3 p, V3 d, bool foe, int color)
{
    for (int i = 0; i < MAXS; i++) if (!shot[i].life) { shot[i] = (Shot){ p, d, 90, foe, color }; return; }
}
static void spawn(Actor *a, int i)
{
    bool foe = i >= NHERO;
    memset(a, 0, sizeof *a);
    a->kind = foe ? (i % 6 == 5 ? K_BIGBOT : K_BOT) : (int[]){ K_DPS, K_TANK, K_DPS, K_HEAL }[i];
    a->maxhp = a->hp = a->kind == K_BIGBOT ? 300 : foe ? 60 : 200;
    do { a->p = (V3){ F(rand() % 44 - 22), 0, foe ? F(-22 + rand() % 14) : F(14 + rand() % 8) }; } while (hit_world(a->p, F(0.5f), F(2)));
    if (i == 0) a->p = (V3){ F(3.5f), 0, F(21) };
    a->target = -1; a->cool = rand() % 60; a->yaw = foe ? 16384 : 0;
}
static bool move(Actor *a, int32_t dx, int32_t dz)
{
    bool ok = true; V3 q = a->p;
    q.x += dx; if (hit_world(q, F(0.4f), F(1.9f))) { q.x = a->p.x; ok = false; }
    q.z += dz; if (hit_world(q, F(0.4f), F(1.9f))) { q.z = a->p.z; ok = false; }
    a->vy -= F(0.012f); q.y += a->vy;
    if (hit_world(q, F(0.4f), F(1.9f))) { q.y = a->p.y; if (a->vy < 0 && q.y < F(0.1f)) q.y = 0; a->vy = 0; }
    a->p = q; return ok;
}
static bool to_target(Actor *a, Actor *b, V3 *d, int32_t *dist)
{
    int32_t x = b->p.x - a->p.x, y = b->p.y - a->p.y, z = b->p.z - a->p.z;
    int32_t l = sqrtf32(mulf32(x, x) + mulf32(y, y) + mulf32(z, z)); if (l < 64) l = 64;
    int32_t il = divf32(ONE, l); *d = (V3){ mulf32(x, il), mulf32(y, il), mulf32(z, il) }; *dist = l; return true;
}
static void ai(int i)
{
    Actor *a = &act[i]; bool foe = i >= NHERO;
    if (a->dead) { if (--a->dead == 0) spawn(a, i); return; }
    if (a->flash) a->flash--;
    // perception : etalee sur 8 images
    if (((frame_no + i) & 7) == 0 || a->target < 0) {
        int s = foe ? 0 : NHERO, e = foe ? NHERO : NACT; int32_t bd = 0x7FFFFFFF; a->target = -1;
        for (int k = s; k < e; k++) if (!act[k].dead) {
            int32_t dx = abs(act[k].p.x - a->p.x) + abs(act[k].p.z - a->p.z); if (dx < bd) { bd = dx; a->target = k; } }
        if (a->target >= 0) { V3 d; int32_t l; to_target(a, &act[a->target], &d, &l);
            V3 eye = a->p; eye.y += F(1.6f); a->sees = ray_world(eye, d, l) >= l - 64; }
    }
    if (a->target < 0) return;
    V3 d; int32_t l; to_target(a, &act[a->target], &d, &l);
    // rotation vers la cible : produit vectoriel
    int32_t s = sinLerp(a->yaw), c = cosLerp(a->yaw);
    int32_t cross = mulf32(c, d.x) + mulf32(s, d.z), dot = mulf32(s, d.x) - mulf32(c, d.z);
    a->yaw = (a->yaw + (dot < 0 ? (cross < 0 ? -700 : 700) : cross / 6)) & 32767;
    int32_t sp = a->kind == K_BIGBOT ? F(0.035f) : F(0.055f), dx = 0, dz = 0;
    if (l > F(7) || !a->sees) { dx = mulf32(d.x, sp); dz = mulf32(d.z, sp); }
    else { int sd = ((frame_no / 90 + i) & 1) ? 1 : -1; dx = -sd * mulf32(d.z, sp / 2); dz = sd * mulf32(d.x, sp / 2); }
    if (a->steer) { a->steer--; int32_t t = dx; int g = (i & 1) ? 1 : -1; dx = -g * dz; dz = g * t; }
    if (!move(a, dx, dz) && !a->steer) a->steer = 40;
    if (dx | dz) a->anim += 700;
    if (a->cool) a->cool--;
    else if (a->sees && l < F(24)) {
        V3 o = a->p; o.y += F(1.3f); o.x += d.x / 2; o.z += d.z / 2;
        fire(o, d, foe, foe ? C_RED : a->kind == K_HEAL ? C_GREEN : C_CYAN);
        a->cool = foe ? 70 + rand() % 40 : 14;
    }
}
static void hurt(int i, int dmg)
{
    Actor *a = &act[i]; a->hp -= dmg; a->flash = 4;
    if (a->hp <= 0) { V3 p = a->p; p.y += F(1); burst(p, 14, i >= NHERO ? C_ORANGE : C_CYAN); a->dead = 60; if (i >= NHERO) kills++; }
}
static void sim_shots(void)
{
    for (int i = 0; i < MAXS; i++) { Shot *s = &shot[i]; if (!s->life) continue;
        s->life--; int32_t sp = s->foe ? F(0.25f) : F(0.6f);
        s->p.x += mulf32(s->d.x, sp); s->p.y += mulf32(s->d.y, sp); s->p.z += mulf32(s->d.z, sp);
        int a = s->foe ? 0 : NHERO, e = s->foe ? NHERO : NACT;
        for (int k = a; k < e; k++) { Actor *t = &act[k]; if (t->dead) continue;
            int32_t dy = s->p.y - t->p.y;
            if (abs(s->p.x - t->p.x) < F(0.55f) && abs(s->p.z - t->p.z) < F(0.55f) && dy > 0 && dy < F(2.2f)) { hurt(k, s->foe ? 8 : 12); burst(s->p, 2, s->color); s->life = 0; break; } }
        if (s->life && hit_world(s->p, 0, 1)) { burst(s->p, 2, s->color); s->life = 0; }
    }
    for (int i = 0; i < MAXP; i++) if (bits[i].life) { Bit *b = &bits[i]; b->life--; b->p.x += b->v.x; b->p.y += b->v.y; b->p.z += b->v.z; b->v.y -= 24; }
}

// --------------------------------------------------------------------- dessin
static V3 cam; static int cyaw = 0, cpitch = 0, bob;
static V3 cfwd;
static int parts_drawn, actors_drawn;
static bool visible(V3 m, int32_t rad)
{
    int32_t x = m.x - cam.x, y = m.y - cam.y, z = m.z - cam.z;
    int32_t f = mulf32(x, cfwd.x) + mulf32(y, cfwd.y) + mulf32(z, cfwd.z);
    if (f < -rad) return false;
    int32_t s = mulf32(x, cosLerp(cyaw)) + mulf32(z, sinLerp(cyaw)); // vers la droite
    return abs(s) < f + rad * 3 / 2;
}
static void draw_part(const Part *p, int k)
{
    glPushMatrix();
    glTranslatef32(p->x * 128, p->y * 128, p->z * 128);
    glScalef32(p->sx * 128 + k, p->sy * 128 + k, p->sz * 128 + k);
    swatch(p->color); glCallList(shape[p->shape]);
    glPopMatrix(1); parts_drawn++;
}
static void draw_actor(int i)
{
    Actor *a = &act[i]; if (a->dead) return;
    V3 m = a->p; m.y += ONE; if (!visible(m, ONE)) return;
    actors_drawn++;
    const Part *ps = a->kind < K_BOT ? p_hero[a->kind] : p_bot;
    int id = 1 + (i % 60);
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_FORMAT_LIGHT0 | POLY_FORMAT_LIGHT1 | POLY_TOON_HIGHLIGHT | POLY_ID(id));
    glPushMatrix();
    glTranslatef32(a->p.x, a->p.y, a->p.z); glRotateYi(-a->yaw);
    if (a->kind == K_BIGBOT) glScalef32(F(1.45f), F(1.45f), F(1.45f));
    int sw = sinLerp(a->anim) ; int legs = sw * 2600 / ONE, last = -1;
    for (const Part *p = ps; p->sx; p++) {
        if (p->bone != last) {
            if (last > 0) glPopMatrix(1);
            last = p->bone;
            if (last > 0) { glPushMatrix();
                int py = last == B_HEAD ? 54 : last <= B_ARMR ? 54 : 29, r = last == B_LEGL ? legs : last == B_LEGR ? -legs : last == B_ARML ? -legs / 2 : 0;
                glTranslatef32(0, py * 128, 0); if (r) glRotateXi(r); glTranslatef32(0, -py * 128, 0); }
        }
        draw_part(p, a->flash ? 100 : 0);
    }
    if (last > 0) glPopMatrix(1);
    glPopMatrix(1);
}
static void quad_plain(int32_t x0, int32_t y0, int32_t x1, int32_t y1, u16 c)
{
    glColor(c); glBegin(GL_QUADS);
    glVertex3v16(x0, y0, 0); glVertex3v16(x1, y0, 0); glVertex3v16(x1, y1, 0); glVertex3v16(x0, y1, 0); glEnd();
}
static void draw_all(void)
{
    cam = act[0].p; cam.y += F(1.65f) + bob; cfwd = dir_of(cyaw, cpitch); parts_drawn = actors_drawn = 0;
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); gluPerspective(60, 256.0 / 192.0, 0.1, 60);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    // arme du joueur, en espace camera
    glLight(0, RGB15(24, 24, 24), floattov10(-0.4f), floattov10(-0.75f), floattov10(-0.5f));
    glLight(1, RGB15(6, 6, 6), floattov10(0.7f), floattov10(0.2f), floattov10(-0.6f));
    glMaterialf(GL_DIFFUSE, RGB15(31, 31, 31)); glMaterialf(GL_AMBIENT, RGB15(9, 9, 9)); glMaterialf(GL_SPECULAR, 0); glMaterialf(GL_EMISSION, 0);
    glBindTexture(0, tex_swatch);
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_FORMAT_LIGHT0 | POLY_FORMAT_LIGHT1 | POLY_TOON_HIGHLIGHT | POLY_ID(62));
    static const Part gun[] = { {S_BOX,C_WHITE,0,0,0,0,6,8,26},{S_BOX,C_ORANGE,0,0,5,-2,4,3,18},{S_BOX,C_DARK,0,0,1,-17,4,4,12},{S_ROUND,C_CYAN,0,0,1,-23,5,5,5},{S_BOX,C_NAVY,0,0,-8,6,5,10,6},{S_TAPER,C_WHITE,0,2,-6,16,9,9,18} };
    glPushMatrix(); glTranslatef32(F(0.42f), F(-0.36f) + bob / 2, F(-0.85f) + (act[0].cool > 4 ? F(0.05f) : 0)); glRotateYi(500);
    glScalef32(F(0.75f), F(0.75f), F(0.75f));
    for (int i = 0; i < 6; i++) draw_part(&gun[i], 0);
    glPopMatrix(1);

    glRotateXi(-cpitch); glRotateYi(cyaw);
    // ciel : cylindre en degrade
    glBindTexture(0, 0);
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
    glPushMatrix(); glScalef32(F(7), F(7), F(7));
    glBegin(GL_QUADS);
    for (int i = 0; i < 8; i++) { int a = i * 4096, b = a + 4096; int ax = sinLerp(a), az = cosLerp(a), bx = sinLerp(b), bz = cosLerp(b);
        glColor(RGB15(25, 29, 31)); glVertex3v16(ax*5, -2000, az*5); glVertex3v16(bx*5, -2000, bz*5);
        glColor(RGB15(7, 16, 29)); glVertex3v16(bx*5, 14000, bz*5); glVertex3v16(ax*5, 14000, az*5); }
    glEnd(); glPopMatrix(1);

    glTranslatef32(-cam.x, -cam.y, -cam.z);
    glLight(0, RGB15(24, 24, 24), floattov10(-0.4f), floattov10(-0.75f), floattov10(-0.5f));
    glLight(1, RGB15(6, 6, 6), floattov10(0.7f), floattov10(0.2f), floattov10(0.6f));
    // decor
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_MODULATION | POLY_ID(0));
    glPushMatrix(); glScalef32(WS * ONE, WS * ONE, WS * ONE);
    int t[3] = { tex_floor, tex_wall, tex_crate };
    for (int k = 0; k < 3; k++) { glBindTexture(0, t[k]);
        for (int i = 0; i < nblk; i++) if (blk[i].tex == k && visible(blk[i].mid, blk[i].rad)) glCallList(blk[i].list); }
    glPopMatrix(1);
    glBindTexture(0, tex_swatch);
    for (int i = 1; i < NACT; i++) draw_actor(i);
    // tirs et particules
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_MODULATION | POLY_ID(0)); glColor(RGB15(31, 31, 31));
    glMaterialf(GL_AMBIENT, RGB15(31, 31, 31));
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_MODULATION | POLY_FORMAT_LIGHT0 | POLY_ID(0));
    for (int i = 0; i < MAXS; i++) if (shot[i].life && shot[i].life < 87 && visible(shot[i].p, 256)) { Shot *s = &shot[i]; swatch(s->color);
        for (int k = 0; k < 3; k++) { int32_t g = k * F(0.12f); glPushMatrix();
            glTranslatef32(s->p.x - mulf32(s->d.x, g), s->p.y - mulf32(s->d.y, g), s->p.z - mulf32(s->d.z, g));
            int z = F(0.11f) - k * F(0.025f); glScalef32(z, z, z); glCallList(shape[S_BOX]); glPopMatrix(1); } }
    for (int i = 0; i < MAXP; i++) if (bits[i].life && visible(bits[i].p, 128)) { glPushMatrix();
        glTranslatef32(bits[i].p.x, bits[i].p.y, bits[i].p.z); int z = bits[i].life * 20; glScalef32(z, z, z); swatch(bits[i].color); glCallList(shape[S_BOX]); glPopMatrix(1); }
    // bouclier du tank (translucide) et barres de vie
    glBindTexture(0, 0);
    if (!act[1].dead) { Actor *a = &act[1]; glPolyFmt(POLY_ALPHA(11) | POLY_CULL_NONE | POLY_ID(61));
        glPushMatrix(); glTranslatef32(a->p.x, a->p.y + F(1.3f), a->p.z); glRotateYi(-a->yaw); glTranslatef32(0, 0, F(-1.3f));
        quad_plain(F(-1.6f), F(-1.2f), F(1.6f), F(1.2f), RGB15(10, 24, 31)); glPopMatrix(1); }
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
    for (int i = 1; i < NACT; i++) { Actor *a = &act[i]; V3 m = a->p; m.y += F(a->kind == K_BIGBOT ? 3.2f : 2.35f); if (a->dead || !visible(m, F(0.5f))) continue;
        glPushMatrix(); glTranslatef32(m.x, m.y, m.z); glRotateYi(-cyaw);
        int32_t w = F(1) * a->hp / a->maxhp - F(0.5f);
        quad_plain(F(-0.5f), 0, w, F(0.09f), i >= NHERO ? RGB15(31, 6, 5) : RGB15(6, 25, 31));
        if (w < F(0.5f)) quad_plain(w, 0, F(0.5f), F(0.09f), RGB15(5, 5, 7));
        glPopMatrix(1); }
    // viseur
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
    glTranslatef32(0, 0, F(-0.99f)); int px = ONE / 128, py = ONE / 96;
    quad_plain(-px, 4*py, px, 9*py, 0x7FFF); quad_plain(-px, -9*py, px, -4*py, 0x7FFF); quad_plain(4*px, -py, 9*px, py, 0x7FFF); quad_plain(-9*px, -py, -4*px, py, 0x7FFF);
}

// ------------------------------------------------------------------- mesures
typedef struct { u32 sim, draw, tot, max, polys, vtx, maxp, maxv, n, late, rays, acts; } Stat;
static Stat st; static volatile u32 vbl; static void on_vbl(void) { vbl++; }
static Stat bench[6]; static int bstep = -1, bframe; static const int bcount[6] = { 4, 8, 12, 16, 20, 24 };
static void set_bots(int n) { nbots = n; for (int i = 0; i < NHERO + n; i++) spawn(&act[i], i); memset(shot, 0, sizeof shot); }
static void show(Stat *s)
{
    if (!s->n) return;
    printf("\x1b[2J PVwatch - " BUILD_NAME "\n\n Robots  %2d   visibles %2lu\n Calcul  %2lu.%lu ms\n Dessin  %2lu.%lu ms\n Total   %2lu.%lu ms  (max %lu.%lu)\n Limite  16.7 ms = 60 images/s\n Polygones %4lu / 1536\n Sommets   %4lu / 6144\n Images en retard %lu / %lu\n Elimines %d   Vie %d\n\n",
        nbots, s->acts / s->n, s->sim / s->n / 1000, s->sim / s->n / 100 % 10, s->draw / s->n / 1000, s->draw / s->n / 100 % 10,
        s->tot / s->n / 1000, s->tot / s->n / 100 % 10, s->max / 1000, s->max / 100 % 10, s->polys / s->n, s->vtx / s->n, s->late, s->n, kills, act[0].hp);
    printf(" Croix: bouger\n Stylet ou ABXY: viser\n L: tirer   R: sauter\n START: + de robots\n SELECT: test automatique (30 s)\n");
}
static void show_bench(void)
{
    printf("\x1b[2J RESULTATS (duree par image)\n\n Rob. moy.  max  poly  retard\n\n");
    for (int i = 0; i < 6; i++) { Stat *s = &bench[i]; printf("  %2d  %2lu.%lu %2lu.%lu  %4lu %3lu/%lu\n", bcount[i], s->tot / s->n / 1000, s->tot / s->n / 100 % 10, s->max / 1000, s->max / 100 % 10, s->maxp, s->late, s->n); }
    printf("\n  dont calcul / dessin (ms)\n");
    for (int i = 0; i < 6; i++) { Stat *s = &bench[i]; printf("  %2d  %2lu.%lu / %2lu.%lu  vis. %lu\n", bcount[i], s->sim / s->n / 1000, s->sim / s->n / 100 % 10, s->draw / s->n / 1000, s->draw / s->n / 100 % 10, s->acts / s->n); }
    printf("\n Limite 16.7 ms = 60 images/s\n Limite 1536 polygones a 4 cotes\n START: reprendre");
}

int main(void)
{
    videoSetMode(MODE_0_3D); vramSetBankA(VRAM_A_TEXTURE); vramSetBankB(VRAM_B_TEXTURE);
    consoleDemoInit(); lcdMainOnTop(); irqSet(IRQ_VBLANK, on_vbl); irqEnable(IRQ_VBLANK);
    glInit(); glEnable(GL_TEXTURE_2D | GL_ANTIALIAS | GL_BLEND | GL_OUTLINE | GL_TOON_HIGHLIGHT);
    glClearColor(18, 25, 31, 31); glClearPolyID(63); glClearDepth(0x7FFF); glViewport(0, 0, 255, 191);
    for (int i = 0; i < 8; i++) glSetOutlineColor(i, RGB15(3, 3, 6));
    glDisable(GL_TOON_HIGHLIGHT);
    glSetToonTableRange(0, 11, RGB15(15, 15, 19)); glSetToonTableRange(12, 21, RGB15(23, 23, 25)); glSetToonTableRange(22, 31, RGB15(31, 31, 31));
    glEnable(GL_TOON_HIGHLIGHT); glDisable(GL_TOON_HIGHLIGHT); // bit a 0 = mode toon
    make_box(shape[S_BOX], 2048); make_box(shape[S_TAPER], 1450); make_round(shape[S_ROUND]);
    make_textures(); build_arena(); srand(7); set_bots(8);
    touchPosition t0 = { 0 }; bool was = false; bool results = false; u32 last = vbl;
    while (1) {
        cpuStartTiming(0); nrays = 0;
        scanKeys(); int k = keysHeld(), dn = keysDown(); touchPosition tp; touchRead(&tp);
        Actor *me = &act[0]; bool autop = bstep >= 0;
#ifdef AUTOBENCH
        if (frame_no == AUTOBENCH) dn |= KEY_SELECT;
#endif
        if ((dn & KEY_SELECT) && !autop) { results = false; bstep = 0; bframe = 0; srand(7); set_bots(bcount[0]); memset(bench, 0, sizeof bench); autop = true; printf("\x1b[2J Test en cours (30 s)..."); }
        else if (dn & KEY_START) { if (results) results = false; else set_bots(nbots >= 24 ? 4 : nbots + 4); }
        if (autop) { cyaw = (mulf32(sinLerp((bframe * 109) & 32767), 4500) - 900) & 32767; cpitch = -500; }
        else {
            if (k & KEY_TOUCH) { if (was) { cyaw = (cyaw + (tp.px - t0.px) * 60) & 32767; cpitch -= (tp.py - t0.py) * 45; } t0 = tp; }
            if (k & KEY_Y) cyaw = (cyaw - 200) & 32767;
            if (k & KEY_A) cyaw = (cyaw + 200) & 32767;
            if (k & KEY_X) cpitch += 130;
            if (k & KEY_B) cpitch -= 130;
            cpitch = cpitch > 7000 ? 7000 : cpitch < -7000 ? -7000 : cpitch;
        }
        was = k & KEY_TOUCH;
        if (me->dead) { if (--me->dead == 0) spawn(me, 0); }
        else {
            int32_t fw = (!!(k & KEY_UP) - !!(k & KEY_DOWN)) * F(0.1f), sd = (!!(k & KEY_RIGHT) - !!(k & KEY_LEFT)) * F(0.1f);
            if (autop) me->hp = 200;
            int32_t s = sinLerp(cyaw), c = cosLerp(cyaw);
            if ((k & KEY_R) && me->vy == 0) me->vy = F(0.2f);
            move(me, mulf32(s, fw) + mulf32(c, sd), -mulf32(c, fw) + mulf32(s, sd));
            if (fw | sd) me->anim += 900;
            bob = sinLerp(me->anim & 32767) / 24;
            if (me->cool) me->cool--;
            if (((k & KEY_L) || autop) && !me->cool) { V3 d = dir_of(cyaw, cpitch), o = me->p; o.y += F(1.5f); o.x += mulf32(c, F(0.2f)); o.z += mulf32(s, F(0.2f)); fire(o, d, false, C_ORANGE); me->cool = 7; }
        }
#ifdef POSE
        nbots = 5; cyaw = 0; cpitch = 0; act[0].p = (V3){ 0, 0, F(10) };
        static const float px[9] = { 0, -2.1f, -0.7f, 0.6f, 1.9f, -4, -1.2f, 3.6f, 5 }, pz[9] = { 0, 6, 6.4f, 6.2f, 6, 1.5f, 0.5f, 1, -1 };
        for (int i = 1; i < 9; i++) { act[i].p = (V3){ F(px[i]), 0, F(pz[i]) }; act[i].yaw = 16384 + (i * 1700) % 5000 - 2500; act[i].dead = 0; act[i].anim = i * 5000; act[i].kind = i == 8 ? K_BIGBOT : act[i].kind; }
#else
        for (int i = 1; i < NACT; i++) ai(i);
#endif
        sim_shots(); frame_no++;
        u32 a = timerTicks2usec(cpuGetTiming());
        draw_all();
        while (GFX_STATUS & BIT(27)) ;
        int po = GFX_POLYGON_RAM_USAGE, ve = GFX_VERTEX_RAM_USAGE;
        glFlush(0);
        u32 e = timerTicks2usec(cpuEndTiming());
        Stat *s = &st;
        s->sim += a; s->draw += e - a; s->tot += e; if (e > s->max) s->max = e; s->polys += po; s->vtx += ve; if (po > (int)s->maxp) s->maxp = po; if (ve > (int)s->maxv) s->maxv = ve; s->n++; s->rays += nrays; s->acts += actors_drawn;
        if (autop) {
            if (++bframe >= 300) { bench[bstep] = st; memset(&st, 0, sizeof st); bframe = 0;
                if (++bstep == 6) { bstep = -1; results = true; set_bots(8); show_bench(); } else set_bots(bcount[bstep]); last = vbl; }
        } else if (st.n >= 60) { if (!results) show(&st); memset(&st, 0, sizeof st); last = vbl; }
        swiWaitForVBlank();
        if (vbl - last > 1 && st.n > 1) st.late++;
        last = vbl;
    }
}

// PVwatch - arene : blocs solides, collisions, rayons, chemin vers le point
//
// Arene symetrique (demi-tour autour du centre) : base alliee au sud (z > 0),
// base ennemie au nord, point a capturer au centre.
#include "arena.h"
#include "displaylist.h"

Block blocks[MAX_BLOCKS];
int num_blocks;

static void add(float x0, float y0, float z0, float x1, float y1, float z1, int tex)
{
    if (num_blocks == MAX_BLOCKS)
        return;
    Block *b = &blocks[num_blocks++];
    b->lo = (V3){ F(x0), F(y0), F(z0) };
    b->hi = (V3){ F(x1), F(y1), F(z1) };
    b->tex = tex;
}

// Ajoute le bloc et son symetrique
static void add2(float x0, float y0, float z0, float x1, float y1, float z1, int tex)
{
    add(x0, y0, z0, x1, y1, z1, tex);
    add(-x1, y0, -z1, -x0, y1, -z0, tex);
}

static uint32_t scratch[20000];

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
    }
}
static int seg(int32_t l) { int n = (l + F(3.9f)) / F(4); return n < 1 ? 1 : n; }

static void build_lists(void)
{
    for (int i = 0; i < num_blocks; i++) {
        Block *b = &blocks[i]; DL d; dl_begin(&d, scratch);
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
bool Arena_Hit(V3 p, int32_t r, int32_t h)
{
    for (int i = 0; i < num_blocks; i++) {
        Block *b = &blocks[i];
        if (p.x + r > b->lo.x && p.x - r < b->hi.x && p.z + r > b->lo.z && p.z - r < b->hi.z && p.y < b->hi.y && p.y + h > b->lo.y) return true;
    }
    return false;
}

int32_t Arena_Ray(V3 o, V3 dir, int32_t max)
{
    int32_t inv[3], *od = &o.x, *dd = &dir.x;
    for (int k = 0; k < 3; k++) { int32_t v = dd[k]; if (v > -16 && v < 16) v = v < 0 ? -16 : 16; inv[k] = divf32(ONE, v); }
    int32_t best = max;
    for (int i = 0; i < num_blocks; i++) {
        int32_t t0 = 0, t1 = best, *lo = &blocks[i].lo.x, *hi = &blocks[i].hi.x; int k;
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


// --------------------------------------------------- chemin vers le point
// Grille de 1 m. field[] donne la case suivante sur le plus court chemin ;
// calcule une fois pour toutes, les PNJ n'ont plus qu'a le lire.
#define GRID 48
static int16_t field[GRID * GRID];

static int cell(V3 p)
{
    int x = (p.x + ARENA_HALF) >> 12, z = (p.z + ARENA_HALF) >> 12;
    x = x < 0 ? 0 : x >= GRID ? GRID - 1 : x;
    z = z < 0 ? 0 : z >= GRID ? GRID - 1 : z;
    return z * GRID + x;
}
static V3 cell_mid(int c)
{
    return (V3){ (c % GRID) * ONE + ONE / 2 - ARENA_HALF, 0, (c / GRID) * ONE + ONE / 2 - ARENA_HALF };
}

static void build_field(void)
{
    static uint8_t blocked[GRID * GRID];
    static int16_t queue[GRID * GRID], dist[GRID * GRID];
    int head = 0, tail = 0;

    for (int c = 0; c < GRID * GRID; c++)
    {
        V3 m = cell_mid(c);
        blocked[c] = Arena_Hit(m, F(0.45f), F(1.9f));
        dist[c] = -1;
        field[c] = -1;
        if (!blocked[c] && abs(m.x) < F(2) && abs(m.z) < F(2))
        {
            dist[c] = 0;
            queue[tail++] = c;
        }
    }
    static const int8_t dx[4] = { 1, -1, 0, 0 }, dz[4] = { 0, 0, 1, -1 };
    while (head < tail)
    {
        int c = queue[head++], x = c % GRID, z = c / GRID;
        for (int k = 0; k < 4; k++)
        {
            int nx = x + dx[k], nz = z + dz[k], n = nz * GRID + nx;
            if (nx < 0 || nz < 0 || nx >= GRID || nz >= GRID || blocked[n] || dist[n] >= 0)
                continue;
            dist[n] = dist[c] + 1;
            queue[tail++] = n;
        }
    }
    // Case voisine la plus proche du but, diagonales comprises si les deux
    // cases adjacentes sont libres
    for (int c = 0; c < GRID * GRID; c++)
    {
        int x = c % GRID, z = c / GRID, best = dist[c] < 0 ? 32767 : dist[c];
        for (int k = 0; k < 9; k++)
        {
            int ax = k % 3 - 1, az = k / 3 - 1, nx = x + ax, nz = z + az, n = nz * GRID + nx;
            if (nx < 0 || nz < 0 || nx >= GRID || nz >= GRID || dist[n] < 0 || dist[n] >= best)
                continue;
            if (ax && az && dist[c] >= 0 && (blocked[z * GRID + nx] || blocked[nz * GRID + x]))
                continue;
            best = dist[n];
            field[c] = n;
        }
    }
}

V3 Arena_ToPoint(V3 p)
{
    int n = field[cell(p)];
    V3 m = n < 0 ? (V3){ 0, 0, 0 } : cell_mid(n);
    int32_t x = m.x - p.x, z = m.z - p.z, l = sqrtf32(mulf32(x, x) + mulf32(z, z));
    if (l < 64)
        return (V3){ 0, 0, 0 };
    return (V3){ divf32(x, l), 0, divf32(z, l) };
}

bool Arena_OnPoint(V3 p)
{
    return mulf32(p.x, p.x) + mulf32(p.z, p.z) < mulf32(POINT_RADIUS, POINT_RADIUS) && p.y < F(3);
}

int Arena_Base(V3 p)
{
    if (abs(p.x) > SPAWN_X || abs(p.z) < SPAWN_Z)
        return -1;
    return p.z > 0 ? 0 : 1;
}

void Arena_Init(void)
{
    add(-24, -1, -24, 24, 0, 24, 0);
    add(-25, 0, -25, 25, 6, -24, 1);
    add(-25, 0, 24, 25, 6, 25, 1);
    add(-25, 0, -24, -24, 6, 24, 1);
    add(24, 0, -24, 25, 6, 24, 1);
    // Bases : deux portes de 4 m
    add2(-10.5f, 0, 16.5f, -6, 4, 17, 1);
    add2(-2, 0, 16.5f, 2, 4, 17, 1);
    add2(6, 0, 16.5f, 10.5f, 4, 17, 1);
    add2(-10.5f, 0, 17, -10, 4, 24, 1);
    add2(10, 0, 17, 10.5f, 4, 24, 1);
    // Batiments et passerelle qui domine le point (on y monte par les caisses)
    add2(-21, 0, 4, -13, 3.5f, 12, 1);
    add2(-13, 3, 7, -5, 3.5f, 9, 2);
    add2(-6, 0, 7.5f, -5, 3, 8.5f, 2);
    add2(-13, 0, 12.5f, -11.5f, 1, 14, 2);
    add2(-13, 0, 10.5f, -11.5f, 2, 12, 2);
    add2(12, 0, 6, 18, 2, 9, 2);
    // Mur qui coupe la vue entre la base et le point
    add2(-3, 0, 11.5f, 3, 3, 12.5f, 1);
    // Abris autour du point
    add2(-6.5f, 0, -1.5f, -5.5f, 1.2f, 1.5f, 2);
    add2(-1.5f, 0, 5.5f, 1.5f, 1.2f, 6.5f, 2);
    add2(8, 0, 1, 9.5f, 2, 2.5f, 2);
    build_lists();
    build_field();
}

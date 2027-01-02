// PVwatch - construction de display lists (commandes 3D envoyees par DMA)
#ifndef DISPLAYLIST_H
#define DISPLAYLIST_H

#include "common.h"

typedef struct { uint32_t *w; int n, pack, slot; } DL;
static inline void dl_begin(DL *d, uint32_t *buf) { d->w = buf; d->n = 1; d->slot = 4; }
static inline void dl_cmd(DL *d, uint32_t cmd)
{
    if (d->slot == 4) { d->pack = d->n++; d->w[d->pack] = 0; d->slot = 0; }
    d->w[d->pack] |= cmd << (8 * d->slot++);
}
static inline void dl_p(DL *d, uint32_t v) { d->w[d->n++] = v; }
static inline void dl_vtx(DL *d, int x, int y, int z)
{
    dl_cmd(d, 0x23);
    dl_p(d, (x & 0xFFFF) | (y << 16));
    dl_p(d, z & 0xFFFF);
}
static inline void dl_end(DL *d) { d->w[0] = d->n - 1; DC_FlushRange(d->w, d->n * 4); }

static inline void dl_normal_from(DL *d, V3 a, V3 b, V3 c)
{
    float ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z;
    float vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
    float x = uy * vz - uz * vy, y = uz * vx - ux * vz, z = ux * vy - uy * vx;
    float l = __builtin_sqrtf(x * x + y * y + z * z);
    int nx = x / l * 511, ny = y / l * 511, nz = z / l * 511;
    dl_cmd(d, 0x21);
    dl_p(d, (nx & 0x3FF) | ((ny & 0x3FF) << 10) | ((nz & 0x3FF) << 20));
}
static inline void dl_quad(DL *d, V3 a, V3 b, V3 c, V3 e)
{
    dl_normal_from(d, a, b, c);
    V3 v[4] = { a, b, c, e };
    for (int i = 0; i < 4; i++) dl_vtx(d, v[i].x, v[i].y, v[i].z);
}

#endif

// PVwatch - arene : blocs solides, collisions, rayons, chemin vers le point
#ifndef ARENA_H
#define ARENA_H

#include "common.h"

typedef struct { V3 lo, hi; int tex; uint32_t *list; V3 mid; int32_t rad; } Block;
#define MAX_BLOCKS 48
#define WS 8 // les sommets sont divises par 8 (portee +-64 m)

extern Block blocks[MAX_BLOCKS];
extern int num_blocks;

#define ARENA_HALF F(24)
#define POINT_RADIUS F(4.5f)
#define SPAWN_Z F(16.5f)  // entree des bases (|z| plus grand = dans une base)
#define SPAWN_X F(10)

void Arena_Init(void);
// Un corps de rayon r et de hauteur h (pieds en p) touche-t-il un bloc ?
bool Arena_Hit(V3 p, int32_t r, int32_t h);
// Distance (0..max) du premier obstacle ; dir est unitaire
int32_t Arena_Ray(V3 o, V3 dir, int32_t max);
// Direction a suivre (x, z unitaires) pour aller au point
V3 Arena_ToPoint(V3 p);
bool Arena_OnPoint(V3 p);
// Equipe (0 = allies, 1 = ennemis) dont p est dans la base, ou -1
int Arena_Base(V3 p);

#endif

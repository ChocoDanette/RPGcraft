// PVwatch - formes, couleurs et modeles des personnages
#ifndef MODELS_H
#define MODELS_H

#include "common.h"

enum { S_BOX, S_TAPER, S_ROUND, S_COUNT };
extern uint32_t shape[S_COUNT][420];

enum { C_WHITE, C_ORANGE, C_NAVY, C_STEEL, C_DARK, C_RED, C_GOLD, C_TEAL, C_GREEN, C_SKIN, C_PURPLE, C_CYAN };
extern int tex_floor, tex_wall, tex_crate, tex_swatch;

// Choisit une couleur unie dans la texture tex_swatch
static inline void swatch(int c) { GFX_TEX_COORD = TEXTURE_PACK(inttot16((c % 4) * 16 + 8), inttot16((c / 4) * 16 + 8)); }

typedef struct { u8 shape, color, bone; s8 x, y, z; u8 sx, sy, sz; } Part; // en 1/32 m
enum { B_BODY, B_ARML, B_ARMR, B_LEGL, B_LEGR, B_HEAD };

extern const Part p_hero[3][20]; // indices : Role
extern const Part p_bot[14];

void Models_Init(void);

#endif

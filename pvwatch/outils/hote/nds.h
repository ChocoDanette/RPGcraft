// Remplace nds.h pour compiler les regles du jeu sur un PC (voir simulation.c)
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
typedef uint8_t u8; typedef int8_t s8; typedef uint16_t u16; typedef uint32_t u32;
#define RGB15(r, g, b) ((r) | (g) << 5 | (b) << 10)
#define inttot16(n) ((n) << 4)
#define TEXTURE_PACK(u, v) (((u) & 0xFFFF) | ((v) << 16))
#define DC_FlushRange(p, n) ((void)0)
static uint32_t GFX_TEX_COORD;
static inline int32_t mulf32(int32_t a, int32_t b) { return ((int64_t)a * b) >> 12; }
static inline int32_t divf32(int32_t a, int32_t b) { return ((int64_t)a << 12) / b; }
static inline int32_t sqrtf32(int32_t a) { return sqrt((double)a * 4096); }
static inline int16_t sinLerp(int a) { return lrint(sin(a * M_PI / 16384) * 4096); }
static inline int16_t cosLerp(int a) { return lrint(cos(a * M_PI / 16384) * 4096); }

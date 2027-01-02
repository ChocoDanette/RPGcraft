// PVwatch - types et outils communs
#ifndef COMMON_H
#define COMMON_H

#include <nds.h>
#include <stdlib.h>
#include <string.h>

#define F(x) ((int32_t)((x) * 4096.0f)) // metres -> virgule fixe 20.12
#define ONE 4096

typedef struct { int32_t x, y, z; } V3;

// Numero du build GitHub (donne par le workflow)
#ifdef BUILD_ID
#define BUILD_NAME "build " BUILD_ID
#else
#define BUILD_NAME "build local"
#endif

// Direction unitaire. Angles sur 32768 ; yaw 0 = vers -Z, pitch > 0 = vers le haut.
static inline V3 dir_of(int yaw, int pitch)
{
    int32_t c = cosLerp(pitch);
    return (V3){ mulf32(sinLerp(yaw), c), sinLerp(pitch), -mulf32(cosLerp(yaw), c) };
}

#endif

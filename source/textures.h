// RPGcraft - textures des blocs (generees au demarrage)
#ifndef TEXTURES_H__
#define TEXTURES_H__

#include "world.h"

// Une texture par aspect de bloc (le dessus de l'herbe n'est pas comme
// son cote, etc.)
typedef enum {
    TEX_GRASS_TOP,
    TEX_GRASS_SIDE,
    TEX_DIRT,
    TEX_STONE,
    TEX_SAND,
    TEX_WATER,
    TEX_SNOW,
    TEX_WOOD_SIDE,
    TEX_WOOD_TOP,
    TEX_LEAVES,
    TEX_PLANKS,
    TEX_BUSH,
    TEX_BUSH_EMPTY,
    TEX_COUNT
} TexId;

#define TEX_SIZE 16 // pixels par cote

// Cree les textures en memoire video. A appeler apres NE_Init3D().
void Textures_Init(void);

// Texture d'une face de bloc (top = face du dessus).
TexId Textures_ForFace(BlockType block, bool top);

// Active la texture pour les polygones suivants (TEX_COUNT = aucune).
void Textures_Use(TexId id);

#endif // TEXTURES_H__

// RPGcraft - monde de blocs (voxels)
#ifndef WORLD_H__
#define WORLD_H__

#include <stdbool.h>
#include <stdint.h>

// Taille du monde en blocs. X/Z = plan horizontal, Y = hauteur.
#define WORLD_W 16
#define WORLD_D 16
#define WORLD_H 8

// Taille d'un bloc en unites v16 (4.12 virgule fixe) : 0.5 unite.
// Les sommets v16 sont limites a [-8, 8[, donc 16 blocs * 0.5 = 8 unites
// tiennent en centrant le monde sur l'origine.
#define BLOCK_SIZE (1 << 11)

typedef enum {
    BLOCK_AIR = 0,
    BLOCK_GRASS,
    BLOCK_DIRT,
    BLOCK_STONE,
    BLOCK_SAND,
    BLOCK_WATER,
    BLOCK_SNOW,
    BLOCK_WOOD,
    BLOCK_LEAVES,
    BLOCK_COUNT
} BlockType;

// Rayon en coordonnees de blocs (x et z de 0 a WORLD_W / WORLD_D, y de 0 a
// WORLD_H). Le bloc (x, y, z) occupe le cube [x, x+1] x [y, y+1] x [z, z+1].
typedef struct {
    float o[3]; // origine
    float d[3]; // direction (pas forcement normalisee)
} Ray;

// Genere un nouveau terrain a partir d'une graine.
void World_Generate(uint32_t seed);

// Bloc aux coordonnees donnees (BLOCK_AIR hors du monde).
BlockType World_GetBlock(int x, int y, int z);
void World_SetBlock(int x, int y, int z, BlockType type);

// Hauteur de la colonne (indice du premier bloc d'air au-dessus du sol).
int World_GetHeight(int x, int z);

// Cherche le premier bloc solide touche par le rayon. Renvoie false si le
// rayon ne touche rien. *t est la distance le long du rayon (en multiples
// de d).
bool World_Raycast(const Ray *ray, int *bx, int *by, int *bz, float *t);

// Reconstruit la display list (a appeler apres une modification du monde).
void World_BuildMesh(void);

// Dessine le terrain (a appeler dans la fonction de dessin 3D).
void World_Draw(void);

// Nombre de faces (quads) dans le maillage actuel.
int World_GetQuadCount(void);

#endif // WORLD_H__

// RPGcraft - monde de blocs (voxels)
#ifndef WORLD_H__
#define WORLD_H__

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

// Taille du monde en blocs. X/Z = plan horizontal, Y = hauteur.
#define WORLD_W 64
#define WORLD_D 64
#define WORLD_H 12

#define SEA_LEVEL 3 // les cases d'air sous ce niveau sont remplies d'eau

// Le monde est decoupe en "chunks" de CHUNK_SIZE x CHUNK_SIZE colonnes.
// Chaque chunk a son propre maillage : on ne dessine que les chunks visibles
// et on ne reconstruit que ceux qui ont change.
#define CHUNK_SIZE 8
#define CHUNKS_X (WORLD_W / CHUNK_SIZE)
#define CHUNKS_Z (WORLD_D / CHUNK_SIZE)

// Taille d'un bloc en unites v16 (4.12 virgule fixe) : 0.5 unite.
// Les sommets v16 sont limites a [-8, 8[ : les sommets d'un chunk sont donc
// relatifs a son coin (8 blocs * 0.5 = 4 unites), et le chunk est place dans
// le monde avec une translation.
#define BLOCK_SIZE (1 << 11)

// Conversion blocs (float) -> f32 (20.12) : 1 bloc = 0.5 unite = 2048
#define BLOCKS_TO_F32(b) ((int32_t)((b) * 2048.0f))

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
    BLOCK_PLANKS, // planches : le bois pose par les villageois
    BLOCK_BUSH,       // buisson avec des baies mures
    BLOCK_BUSH_EMPTY, // buisson sans baies (cueilli ou tout juste plante)
    BLOCK_COUNT
} BlockType;

// Rayon en coordonnees de blocs. Le bloc (x, y, z) occupe le cube
// [x, x+1] x [y, y+1] x [z, z+1].
typedef struct {
    float o[3]; // origine
    float d[3]; // direction (pas forcement normalisee)
} Ray;

// Ce que voit la camera (en blocs), pour ne dessiner que les chunks utiles.
typedef struct {
    float eye[3];
    float fwd[3], right[3], up[3]; // repere de la camera (normalise)
    float tan_x, tan_y;            // demi-ouverture du champ de vision
    float focus[3];                // point regarde
} ViewInfo;

// Genere un nouveau terrain a partir d'une graine.
void World_Generate(uint32_t seed);

// Bloc aux coordonnees donnees (BLOCK_AIR hors du monde).
BlockType World_GetBlock(int x, int y, int z);

// Modifie un bloc. Le maillage du chunk concerne sera reconstruit au
// prochain World_Update().
void World_SetBlock(int x, int y, int z, BlockType type);

// Hauteur de la colonne (indice du premier bloc d'air au-dessus du sol,
// sans compter les feuilles).
int World_GetHeight(int x, int z);

// Cherche le premier bloc touche par le rayon (l'eau compte). Renvoie false
// si le rayon ne touche rien. *t est la distance le long du rayon (en
// multiples de d). normal (peut etre NULL) recoit la direction de la face
// touchee : (0, 1, 0) pour le dessus, (1, 0, 0) pour le cote +X, etc.
bool World_Raycast(const Ray *ray, int *bx, int *by, int *bz, float *t,
                   int normal[3]);

// Buissons a baies. Le monde en garde la liste (MAX_BUSHES au maximum).
#define MAX_BUSHES 256
int World_BushCount(void);
void World_GetBush(int index, int *x, int *y, int *z);

// Peut-on planter un buisson ici (sur l'herbe ou la terre) ?
bool World_CanPlant(int x, int y, int z);

// Fait murir les baies (a appeler une fois par image).
void World_GrowBushes(void);

// Reconstruit les maillages des chunks modifies.
void World_Update(void);

// Dessine les chunks visibles (a appeler dans la fonction de dessin 3D).
void World_Draw(const ViewInfo *view);

// Statistiques du dernier dessin
int World_GetDrawnQuads(void);
int World_GetDrawnChunks(void);

// Sauvegarde / chargement des blocs (renvoient false en cas d'erreur)
bool World_Save(FILE *f);
bool World_Load(FILE *f);

// Nom et couleur (RGB15) d'un type de bloc, pour l'affichage
const char *World_BlockName(BlockType type);
uint16_t World_BlockColor(BlockType type);

#endif // WORLD_H__

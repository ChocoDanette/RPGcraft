// RPGcraft - chantiers en zone
//
// Le joueur trace un rectangle au stylet. Tous les villageois libres
// viennent y travailler, bloc par bloc :
//   - zone a miner : tous les blocs du rectangle, du niveau touche jusqu'en
//     haut (on creuse de haut en bas) ;
//   - zone a construire : une couche de blocs posee sur tout le rectangle.
#ifndef ZONE_H__
#define ZONE_H__

#include <stdbool.h>
#include <stdio.h>

#include "world.h"

#define MAX_ZONES     8
#define ZONE_MAX_SIDE 16 // cote maximum d'une zone (en colonnes)

typedef enum {
    ZONE_MINE,
    ZONE_BUILD,
} ZoneType;

// Un travail a faire dans une zone
typedef struct {
    bool build;          // true = poser un bloc, false = miner / couper
    int x, y, z;         // bloc vise
    BlockType material;  // bloc a poser (construction)
} ZoneWork;

// Ajoute une zone (les coins peuvent etre donnes dans n'importe quel ordre).
// Pour une zone a miner, y est le niveau le plus bas a creuser. Pour une zone
// a construire, y est le niveau de la couche a poser.
// Renvoie false s'il y a deja trop de zones.
bool Zones_Add(ZoneType type, int x0, int z0, int x1, int z1, int y,
               BlockType material);

// Supprime toutes les zones.
void Zones_Clear(void);

// Cherche un travail disponible pour un villageois en (vx, vz). "claimed"
// dit si un bloc est deja pris par un autre villageois. Les candidats sont
// renvoyes du plus proche au plus lointain (au plus "max" travaux).
int Zones_FindWork(int vx, int vz, bool (*claimed)(int x, int y, int z),
                   ZoneWork *out, int max);

// Retire les zones terminees. Renvoie le nombre de blocs restants.
int Zones_Update(void);

// Sauvegarde / chargement des chantiers
bool Zones_Save(FILE *f);
bool Zones_Load(FILE *f);

// Nombre de zones en cours
int Zones_Count(void);

// Dessine les zones (et l'apercu de la zone en cours de trace si "preview"
// n'est pas NULL).
void Zones_Draw(void);
void Zones_DrawPreview(ZoneType type, int x0, int z0, int x1, int z1, int y);

#endif // ZONE_H__

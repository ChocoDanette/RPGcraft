// RPGcraft - recherche de chemin sur la grille de colonnes
#ifndef PATH_H__
#define PATH_H__

#include <stdbool.h>
#include <stdint.h>

#define PATH_MAX_STEPS 255

typedef struct {
    int len;                       // nombre d'etapes (0 = deja arrive)
    uint8_t x[PATH_MAX_STEPS];     // colonnes a traverser, dans l'ordre,
    uint8_t z[PATH_MAX_STEPS];     // sans la case de depart
} Path;

// Un villageois peut-il se tenir sur cette colonne ?
bool Path_Walkable(int bx, int bz);

// Peut-on passer de la colonne (ax, az) a la colonne voisine (bx, bz) ?
// (marche d'un bloc maximum, en montee comme en descente)
bool Path_CanStep(int ax, int az, int bx, int bz);

// Chemin de (sx, sz) vers (tx, tz). Si la destination est inaccessible, le
// chemin mene a la colonne accessible la plus proche.
// Renvoie false si on ne peut pas bouger du tout.
bool Path_FindTo(int sx, int sz, int tx, int tz, Path *out);

// Chemin vers une colonne d'ou le villageois peut atteindre le bloc
// (bx, by, bz) pour travailler dessus (colonne voisine, hauteur proche).
// Si by < 0, la hauteur n'est pas verifiee (pour couper un arbre).
// Renvoie false s'il n'existe aucun chemin.
bool Path_FindWorkSpot(int sx, int sz, int bx, int by, int bz, Path *out);

// Le villageois place en (x, z) peut-il travailler sur le bloc ?
bool Path_CanReach(int x, int z, int bx, int by, int bz);

#endif // PATH_H__

// RPGcraft - recherche de chemin (A*) sur la grille de colonnes
#ifndef PATH_H__
#define PATH_H__

#include <stdbool.h>

#define PATH_MAX_STEPS 64

typedef struct {
    int len;                       // nombre d'etapes (0 = deja arrive)
    int x[PATH_MAX_STEPS];         // colonnes a traverser, dans l'ordre,
    int z[PATH_MAX_STEPS];         // sans la case de depart
} Path;

// Un villageois peut-il se tenir sur cette colonne ?
bool Path_Walkable(int bx, int bz);

// Peut-on passer de la colonne (ax, az) a la colonne voisine (bx, bz) ?
// (marche d'un bloc maximum, en montee comme en descente)
bool Path_CanStep(int ax, int az, int bx, int bz);

// Calcule un chemin de (sx, sz) vers (tx, tz). Si la destination est
// inaccessible, le chemin mene a la colonne accessible la plus proche.
// Renvoie false si on ne peut pas bouger du tout.
bool Path_Find(int sx, int sz, int tx, int tz, Path *out);

#endif // PATH_H__

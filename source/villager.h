// RPGcraft - villageois
#ifndef VILLAGER_H__
#define VILLAGER_H__

#include <stdbool.h>

#include "world.h"

#define MAX_VILLAGERS 4

// Place les villageois sur le terrain actuel.
void Villagers_Spawn(void);

// Fait avancer la logique (deplacements, promenade aleatoire).
void Villagers_Update(void);

// Dessine les villageois (dans la fonction de dessin 3D).
void Villagers_Draw(void);

// Renvoie l'indice du villageois touche par le rayon (le plus proche), ou -1.
// *t recoit la distance le long du rayon.
int Villagers_Pick(const Ray *ray, float *t);

// Selection (un seul villageois a la fois, -1 = aucun).
void Villagers_Select(int index);
int Villagers_GetSelected(void);

// Ordonne au villageois d'aller sur la colonne (bx, bz).
// Renvoie false si aucun chemin n'existe.
bool Villagers_MoveTo(int index, int bx, int bz);

// Texte decrivant ce que fait le villageois (pour l'ecran d'infos).
const char *Villagers_GetStatus(int index);

#endif // VILLAGER_H__

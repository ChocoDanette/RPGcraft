// RPGcraft - villageois
#ifndef VILLAGER_H__
#define VILLAGER_H__

#include <stdbool.h>

#include "world.h"

#define MAX_VILLAGERS 6

// Place les villageois sur le terrain actuel, pres de (cx, cz).
void Villagers_Spawn(int cx, int cz);

// Fait avancer la logique (deplacements, travail, promenade aleatoire).
void Villagers_Update(void);

// Dessine les villageois (dans la fonction de dessin 3D).
void Villagers_Draw(void);

// Renvoie l'indice du villageois touche par le rayon (le plus proche), ou -1.
// *t recoit la distance le long du rayon.
int Villagers_Pick(const Ray *ray, float *t);

// Selection (un seul villageois a la fois, -1 = aucun).
void Villagers_Select(int index);
int Villagers_GetSelected(void);

// Ordres. Renvoient false si c'est impossible (pas de chemin, rien a faire).
bool Villagers_MoveTo(int index, int bx, int bz);
bool Villagers_Mine(int index, int bx, int by, int bz);
bool Villagers_Chop(int index, int bx, int by, int bz);

// Texte decrivant ce que fait le villageois (pour l'ecran d'infos).
// "progress" recoit l'avancement du travail en pourcents (ou -1).
const char *Villagers_GetStatus(int index, int *progress);

// Ressources recoltees (par type de bloc)
int Villagers_GetStock(BlockType type);

#endif // VILLAGER_H__

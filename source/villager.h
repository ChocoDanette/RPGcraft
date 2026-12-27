// RPGcraft - villageois
#ifndef VILLAGER_H__
#define VILLAGER_H__

#include <stdbool.h>
#include <stdio.h>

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
bool Villagers_Gather(int index, int bx, int by, int bz);
// Poser un bloc de "material" en (bx, by, bz). Le bloc est pris dans le
// stock (le bois du stock donne des planches).
bool Villagers_Build(int index, int bx, int by, int bz, BlockType material);

// Un villageois se trouve-t-il dans ce bloc (corps ou tete) ?
bool Villagers_Occupies(int bx, int by, int bz);

// Ressource du stock utilisee pour poser ce type de bloc
BlockType Villagers_StockFor(BlockType material);

// Texte decrivant ce que fait le villageois (pour l'ecran d'infos).
// "progress" recoit l'avancement du travail en pourcents (ou -1).
const char *Villagers_GetStatus(int index, int *progress);

// Ventre du villageois, de 100 (rassasie) a 0 (affame : il est deux fois
// plus lent).
int Villagers_GetFood(int index);

// Nombre de villageois qui ont faim
int Villagers_CountHungry(void);

// Ressources recoltees (par type de bloc). Les baies sont comptees dans
// BLOCK_BUSH.
int Villagers_GetStock(BlockType type);

// Sauvegarde / chargement des villageois et du stock. Les travaux en cours
// ne sont pas sauvegardes : les villageois reprennent les chantiers.
bool Villagers_Save(FILE *f);
bool Villagers_Load(FILE *f);

#endif // VILLAGER_H__

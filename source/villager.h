// RPGcraft - villageois
#ifndef VILLAGER_H__
#define VILLAGER_H__

#define MAX_VILLAGERS 4

// Place les villageois sur le terrain actuel.
void Villagers_Spawn(void);

// Fait avancer la logique (pour l'instant : promenade aleatoire).
void Villagers_Update(void);

// Dessine les villageois (dans la fonction de dessin 3D).
void Villagers_Draw(void);

#endif // VILLAGER_H__

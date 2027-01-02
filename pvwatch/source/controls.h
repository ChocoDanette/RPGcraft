// PVwatch - commandes facon clavier-souris
#ifndef CONTROLS_H
#define CONTROLS_H

#include "game.h"

#define SENSITIVITY_MAX 9
extern int sensitivity; // 1 a SENSITIVITY_MAX

void Controls_Reset(void);      // regard droit devant (debut, reapparition)
void Controls_Read(Input *in);  // apres scanKeys()
// Gauche / droite changent la sensibilite. Renvoie true si elle a change.
bool Controls_Sensitivity(int keys_down);

#endif

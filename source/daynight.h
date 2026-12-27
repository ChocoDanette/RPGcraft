// RPGcraft - cycle jour / nuit
#ifndef DAYNIGHT_H__
#define DAYNIGHT_H__

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

// Commence le premier jour, a 8 h.
void DayNight_Reset(void);

// Fait avancer l'heure (a appeler une fois par image). Renvoie true quand on
// passe du jour a la nuit ou de la nuit au jour.
bool DayNight_Update(void);

// La nuit (21 h - 6 h), les villageois sans ordre dorment.
bool DayNight_IsNight(void);

void DayNight_GetTime(int *day, int *hour, int *minute);

// Envoie la lumiere du moment a la console. Elle colore les polygones
// dessines avec NE_TOON_HIGHLIGHT_SHADING (le terrain).
void DayNight_ApplyLight(void);

// Couleur eclairee par la lumiere du moment (pour les autres polygones).
uint16_t DayNight_Tint(uint16_t color);

// Couleur du ciel et du brouillard.
uint16_t DayNight_SkyColor(void);

// Sauvegarde / chargement de l'heure. Si le chargement echoue (ancienne
// sauvegarde), on repart du premier jour a 8 h.
bool DayNight_Save(FILE *f);
bool DayNight_Load(FILE *f);

#endif // DAYNIGHT_H__

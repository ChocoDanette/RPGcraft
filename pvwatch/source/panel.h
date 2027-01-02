// PVwatch - ecran du bas : minicarte, pouvoirs, textes
#ifndef PANEL_H
#define PANEL_H

#include "common.h"

typedef enum { SCREEN_TITLE, SCREEN_PLAY, SCREEN_END } Screen;
typedef enum { TOUCH_NONE, TOUCH_DASH, TOUCH_GRENADE } TouchButton;

void Panel_Init(void);
void Panel_Show(Screen screen, int level); // a appeler quand l'ecran change
void Panel_Update(Screen screen);          // a chaque image
void Panel_Pause(bool on);
void Panel_Perf(int usec, int polys);      // mesures (SELECT), -1 pour effacer
TouchButton Panel_Button(int x, int y);
int Panel_Level(int x, int y);             // difficulte touchee sur le titre, ou -1

#endif

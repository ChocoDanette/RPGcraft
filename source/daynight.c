// RPGcraft - cycle jour / nuit
//
// L'eclairage du terrain est calcule d'avance dans les maillages : chaque
// sommet a un niveau de gris. Pour changer la lumiere sans reconstruire les
// maillages, on utilise la "toon table" de la DS : 32 couleurs qui remplacent
// les 32 niveaux de gris possibles. Il suffit de la recalculer quand l'heure
// change.

#include <nds.h>

#include "daynight.h"

#define DAY_MINUTES   (24 * 60)
#define START_MINUTE  (8 * 60)
#define WAKE_MINUTE   (6 * 60)
#define SLEEP_MINUTE  (21 * 60)

// Duree d'une minute du jeu, en images (60 par seconde). La nuit passe deux
// fois plus vite : 5 minutes reelles de jour, 1 minute 30 de nuit.
#define FRAMES_DAY    20
#define FRAMES_NIGHT  10

// Lumiere et ciel (0..31) a certaines heures ; entre deux, on interpole.
typedef struct {
    int minute;
    int light[3];
    int sky[3];
} KeyLight;

static const KeyLight keys[] = {
    { 0,           { 12, 14, 23 }, { 2, 3, 8 } },    // nuit
    { 5 * 60,      { 12, 14, 23 }, { 2, 3, 8 } },
    { 6 * 60 + 30, { 29, 23, 20 }, { 28, 17, 14 } }, // aube
    { 8 * 60,      { 31, 31, 31 }, { 15, 22, 31 } }, // jour
    { 18 * 60,     { 31, 31, 31 }, { 15, 22, 31 } },
    { 20 * 60,     { 30, 21, 16 }, { 27, 13, 9 } },  // crepuscule
    { 21 * 60 + 30, { 12, 14, 23 }, { 2, 3, 8 } },   // nuit
    { DAY_MINUTES, { 12, 14, 23 }, { 2, 3, 8 } },
};

static int32_t day = 1;
static int32_t minute = START_MINUTE;
static int frames;

static int light[3];
static int sky[3];

static void compute_light(void)
{
    int k = 0;
    while (minute >= keys[k + 1].minute)
        k++;
    const KeyLight *a = &keys[k], *b = &keys[k + 1];
    int t = minute - a->minute, span = b->minute - a->minute;
    for (int i = 0; i < 3; i++)
    {
        light[i] = a->light[i] + (b->light[i] - a->light[i]) * t / span;
        sky[i] = a->sky[i] + (b->sky[i] - a->sky[i]) * t / span;
    }
}

void DayNight_Reset(void)
{
    day = 1;
    minute = START_MINUTE;
    frames = 0;
    compute_light();
}

bool DayNight_IsNight(void)
{
    return minute >= SLEEP_MINUTE || minute < WAKE_MINUTE;
}

bool DayNight_Update(void)
{
    bool was_night = DayNight_IsNight();
    if (++frames < (was_night ? FRAMES_NIGHT : FRAMES_DAY))
        return false;
    frames = 0;

    if (++minute >= DAY_MINUTES)
    {
        minute = 0;
        day++;
    }
    compute_light();
    return DayNight_IsNight() != was_night;
}

void DayNight_GetTime(int *d, int *h, int *m)
{
    *d = day;
    *h = minute / 60;
    *m = minute % 60;
}

void DayNight_ApplyLight(void)
{
    for (int i = 0; i < 32; i++)
        GFX_TOON_TABLE[i] = DayNight_Tint(RGB15(i, i, i));
}

uint16_t DayNight_Tint(uint16_t color)
{
    int r = color & 31, g = (color >> 5) & 31, b = (color >> 10) & 31;
    return RGB15(r * light[0] / 31, g * light[1] / 31, b * light[2] / 31);
}

uint16_t DayNight_SkyColor(void)
{
    return RGB15(sky[0], sky[1], sky[2]);
}

bool DayNight_Save(FILE *f)
{
    int32_t t[2] = { day, minute };
    return fwrite(t, sizeof(t), 1, f) == 1;
}

bool DayNight_Load(FILE *f)
{
    int32_t t[2];
    DayNight_Reset();
    if (fread(t, sizeof(t), 1, f) != 1
        || t[0] < 1 || t[1] < 0 || t[1] >= DAY_MINUTES)
        return false;
    day = t[0];
    minute = t[1];
    compute_light();
    return true;
}

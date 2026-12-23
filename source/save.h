// RPGcraft - sauvegarde sur la carte SD
#ifndef SAVE_H__
#define SAVE_H__

#include <stdbool.h>
#include <stdint.h>

// Initialise l'acces a la carte SD. Renvoie false si elle est indisponible
// (par exemple dans un emulateur sans carte SD).
bool Save_Init(void);
bool Save_Available(void);

// Ecrit / lit la partie. Renvoient false en cas d'erreur.
bool Save_Write(uint32_t seed);
bool Save_Read(uint32_t *seed);

#endif // SAVE_H__

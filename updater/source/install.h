// RPGcraft (mise a jour) - verification et remplacement du jeu sur la carte SD

#ifndef INSTALL_H
#define INSTALL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define INSTALL_TMP "fat:/rpgcraft-maj.tmp"

// Si la console s'est eteinte au milieu d'un remplacement, remet l'ancien jeu.
void Install_Recover(void);

// Verifie INSTALL_TMP puis le met a la place du jeu. "crc" est le CRC32 des
// donnees recues. En cas d'echec, l'ancien jeu est conserve et "err" contient
// une explication.
bool Install_Apply(uint32_t crc, char *err, size_t err_size);

#endif

// RPGcraft (mise a jour) - verification et remplacement des .nds dans /Games

#ifndef INSTALL_H
#define INSTALL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GAMES_DIR   "fat:/Games"
#define INSTALL_TMP GAMES_DIR "/rpgcraft-maj.tmp"

// Cree le dossier /Games s'il manque.
void Install_Init(void);

// Si la console s'est eteinte au milieu d'un remplacement, remet l'ancienne
// version de "name" (sans extension).
void Install_Recover(const char *name);

// CRC32 d'un fichier. Renvoie false s'il est illisible.
bool Install_FileCrc(const char *path, uint32_t *crc);

// Verifie INSTALL_TMP puis en fait /Games/<name>.nds. "crc" est le CRC32 des
// donnees recues. En cas d'echec, l'ancienne version est conservee et "err"
// contient une explication.
bool Install_Apply(const char *name, uint32_t crc, char *err, size_t err_size);

// Supprime la copie de <name>.nds laissee a la racine de la carte par les
// premieres versions, si celle de /Games existe bien.
void Install_RemoveRootCopy(const char *name);

// Supprime la partie sauvegardee, dans /Games et a la racine (premieres
// versions du jeu).
void Install_RemoveSave(const char *name);

#endif

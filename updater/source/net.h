// RPGcraft (mise a jour) - Wi-Fi et telechargement HTTPS

#ifndef NET_H
#define NET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool Net_Init(void);
void Net_Stop(void);

// Se connecte a un point d'acces. Sans effet si on est deja connecte.
bool Net_Connect(void);

// Telecharge "file" (un fichier de la release) dans "path" et donne le CRC32 des
// donnees recues. En cas d'echec, ecrit une explication dans "err".
bool Net_Download(const char *file, const char *path, uint32_t *crc,
                  char *err, size_t err_size);

#endif

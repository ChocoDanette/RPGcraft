// RPGcraft (mise a jour) - verification et remplacement du jeu sur la carte SD

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <nds.h>
#include <zlib.h>

#include "install.h"

#define GAME_PATH "fat:/rpgcraft.nds"
#define GAME_OLD  "fat:/rpgcraft-maj.old"

static bool exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

void Install_Recover(void)
{
    if (!exists(GAME_PATH) && exists(GAME_OLD))
        rename(GAME_OLD, GAME_PATH);
}

// Relit le fichier sur la carte : il doit etre identique a ce qui a ete recu
// (CRC32) et etre un .nds complet (somme de controle de l'en-tete, taille).
static bool check_rom(uint32_t crc)
{
    static uint8_t buf[4096];
    static tNDSHeader h;

    FILE *f = fopen(INSTALL_TMP, "rb");
    if (f == NULL)
        return false;

    uint32_t read_crc = crc32(0, NULL, 0);
    size_t size = 0, n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
    {
        if (size == 0)
            memcpy(&h, buf, sizeof(h));
        read_crc = crc32(read_crc, buf, n);
        size += n;
    }
    fclose(f);

    return read_crc == crc
           && size > sizeof(h) && size >= h.romSize
           && swiCRC16(0xFFFF, &h, offsetof(tNDSHeader, headerCRC16)) == h.headerCRC16;
}

bool Install_Apply(uint32_t crc, char *err, size_t err_size)
{
    if (!check_rom(crc))
    {
        snprintf(err, err_size, "le fichier recu est abime.");
        return false;
    }

    remove(GAME_OLD);
    bool had_game = exists(GAME_PATH);
    if (had_game && rename(GAME_PATH, GAME_OLD) != 0)
    {
        snprintf(err, err_size, "impossible de remplacer\nrpgcraft.nds.");
        return false;
    }
    if (rename(INSTALL_TMP, GAME_PATH) != 0)
    {
        if (had_game)
            rename(GAME_OLD, GAME_PATH);
        snprintf(err, err_size, "impossible d'installer\nle nouveau jeu.");
        return false;
    }
    remove(GAME_OLD);
    return true;
}

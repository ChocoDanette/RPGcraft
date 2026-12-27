// RPGcraft (mise a jour) - verification et remplacement des .nds dans /Games

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <nds.h>
#include <zlib.h>

#include "install.h"

#define PATH_SIZE 64

static bool exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

static void game_paths(const char *name, char nds[PATH_SIZE], char old[PATH_SIZE])
{
    snprintf(nds, PATH_SIZE, GAMES_DIR "/%s.nds", name);
    snprintf(old, PATH_SIZE, GAMES_DIR "/%s.old", name);
}

void Install_Init(void)
{
    if (!exists(GAMES_DIR))
        mkdir(GAMES_DIR, 0777);
}

void Install_Recover(const char *name)
{
    char nds[PATH_SIZE], old[PATH_SIZE];
    game_paths(name, nds, old);
    if (!exists(nds) && exists(old))
        rename(old, nds);
}

// Lit tout le fichier. "header" (peut etre NULL) recoit l'en-tete du .nds.
static bool read_file(const char *path, uint32_t *crc, size_t *size,
                      tNDSHeader *header)
{
    static uint8_t buf[4096];

    FILE *f = fopen(path, "rb");
    if (f == NULL)
        return false;

    *crc = crc32(0, NULL, 0);
    *size = 0;
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
    {
        if (*size == 0 && header != NULL)
            memcpy(header, buf, sizeof(*header));
        *crc = crc32(*crc, buf, n);
        *size += n;
    }
    bool ok = !ferror(f);
    fclose(f);
    return ok;
}

bool Install_FileCrc(const char *path, uint32_t *crc)
{
    size_t size;
    return read_file(path, crc, &size, NULL);
}

// Relit le fichier sur la carte : il doit etre identique a ce qui a ete recu
// (CRC32) et etre un .nds complet (somme de controle de l'en-tete, taille).
static bool check_rom(uint32_t crc)
{
    static tNDSHeader h;
    uint32_t read_crc;
    size_t size;

    return read_file(INSTALL_TMP, &read_crc, &size, &h)
           && read_crc == crc
           && size > sizeof(h) && size >= h.romSize
           && swiCRC16(0xFFFF, &h, offsetof(tNDSHeader, headerCRC16)) == h.headerCRC16;
}

bool Install_Apply(const char *name, uint32_t crc, char *err, size_t err_size)
{
    char nds[PATH_SIZE], old[PATH_SIZE];
    game_paths(name, nds, old);

    if (!check_rom(crc))
    {
        snprintf(err, err_size, "le fichier recu est abime.");
        return false;
    }

    remove(old);
    bool had_file = exists(nds);
    if (had_file && rename(nds, old) != 0)
    {
        snprintf(err, err_size, "impossible de remplacer\n%s.nds.", name);
        return false;
    }
    if (rename(INSTALL_TMP, nds) != 0)
    {
        if (had_file)
            rename(old, nds);
        snprintf(err, err_size, "impossible d'installer\n%s.nds.", name);
        return false;
    }
    remove(old);
    return true;
}

void Install_RemoveRootCopy(const char *name)
{
    char nds[PATH_SIZE], old[PATH_SIZE], root[PATH_SIZE];
    game_paths(name, nds, old);
    snprintf(root, sizeof(root), "fat:/%s.nds", name);
    if (exists(nds))
        remove(root);
}

void Install_RemoveSave(const char *name)
{
    char path[PATH_SIZE];
    snprintf(path, sizeof(path), GAMES_DIR "/%s.sav", name);
    remove(path);
    snprintf(path, sizeof(path), "fat:/%s.sav", name);
    remove(path);
}

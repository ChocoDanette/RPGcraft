// RPGcraft - sauvegarde sur la carte SD
//
// Le fichier "rpgcraft.sav" est ecrit dans le dossier /Games de la carte SD, a
// cote du jeu. Il contient :
//   - un en-tete (signature, version, graine du monde) ;
//   - tous les blocs du monde ;
//   - les villageois et le stock de ressources ;
//   - les chantiers en cours ;
//   - l'heure (absente des sauvegardes plus anciennes).

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <fat.h>
#include <nds.h>

#include "daynight.h"
#include "save.h"
#include "villager.h"
#include "world.h"
#include "zone.h"

#define SAVE_DIR     "fat:/Games"
#define SAVE_PATH    SAVE_DIR "/rpgcraft.sav"
#define SAVE_TMP     SAVE_DIR "/rpgcraft.tmp"
// Les premieres versions sauvegardaient a la racine de la carte
#define SAVE_ROOT    "fat:/rpgcraft.sav"
#define SAVE_BACKUP  SAVE_DIR "/rpgcraft.bak"
#define SAVE_MAGIC   "RPGC"
#define SAVE_VERSION 1

typedef struct {
    char magic[4];
    uint32_t version;
    uint32_t seed;
    uint16_t world_w, world_h, world_d, block_count;
} SaveHeader;

static bool sd_ok;

bool Save_Init(void)
{
    sd_ok = fatInitDefault();
    if (sd_ok)
        mkdir(SAVE_DIR, 0777); // sans effet s'il existe
    return sd_ok;
}

bool Save_Available(void)
{
    return sd_ok;
}

bool Save_Write(uint32_t seed)
{
    if (!sd_ok)
        return false;

    // On ecrit d'abord dans un fichier temporaire : si la console s'eteint
    // pendant l'ecriture, l'ancienne sauvegarde reste intacte.
    FILE *f = fopen(SAVE_TMP, "wb");
    if (f == NULL)
        return false;

    SaveHeader h;
    memcpy(h.magic, SAVE_MAGIC, 4);
    h.version = SAVE_VERSION;
    h.seed = seed;
    h.world_w = WORLD_W;
    h.world_h = WORLD_H;
    h.world_d = WORLD_D;
    h.block_count = BLOCK_COUNT;

    bool ok = fwrite(&h, sizeof(h), 1, f) == 1
              && World_Save(f)
              && Villagers_Save(f)
              && Zones_Save(f)
              && DayNight_Save(f);
    ok = (fclose(f) == 0) && ok;
    if (!ok)
    {
        remove(SAVE_TMP);
        return false;
    }

    remove(SAVE_PATH);
    return rename(SAVE_TMP, SAVE_PATH) == 0;
}

static bool read_save(const char *path, uint32_t *seed)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL)
        return false;

    SaveHeader h;
    bool ok = fread(&h, sizeof(h), 1, f) == 1
              && memcmp(h.magic, SAVE_MAGIC, 4) == 0
              && h.version == SAVE_VERSION
              && h.world_w == WORLD_W && h.world_h == WORLD_H
              && h.world_d == WORLD_D && h.block_count == BLOCK_COUNT;
    if (ok)
    {
        ok = World_Load(f) && Villagers_Load(f);
        if (ok)
        {
            // Facultatifs
            Zones_Load(f);
            DayNight_Load(f);
        }
        *seed = h.seed;
    }
    fclose(f);
    return ok;
}

bool Save_Read(uint32_t *seed)
{
    if (!sd_ok)
        return false;

    // Une partie a la racine vient d'une ancienne version : c'est la plus
    // recente. On la reecrit dans /Games et on garde l'original en secours.
    if (read_save(SAVE_ROOT, seed))
    {
        if (Save_Write(*seed))
        {
            remove(SAVE_BACKUP);
            rename(SAVE_ROOT, SAVE_BACKUP);
        }
        return true;
    }
    return read_save(SAVE_PATH, seed);
}

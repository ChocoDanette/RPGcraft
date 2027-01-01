// RPGcraft et PVwatch - appli de mise a jour par Wi-Fi
//
// Demande quel jeu installer, se connecte a Internet, telecharge son dernier
// .nds publie sur GitHub et remplace celui du dossier /Games de la carte SD.
// Deroulement :
//   1. connexion au Wi-Fi (reseau memorise, puis reglages DS, puis liste) ;
//   2. telechargement en HTTPS dans un fichier temporaire ;
//   3. verification du fichier, relu depuis la carte ;
//   4. remplacement. L'ancien jeu n'est touche qu'a cette etape. La partie
//      (<jeu>.sav) est supprimee, sauf si le jeu etait deja a jour ;
//   5. si une version plus recente de l'appli existe, elle s'installe aussi.

#include <stdio.h>
#include <string.h>

#include <fat.h>
#include <nds.h>

#include "install.h"
#include "net.h"

#define APP "rpgcraft-maj"

// Jeux proposes : <file>.nds doit etre dans la release "console"
typedef struct {
    const char *title;
    const char *file; // sans extension
} Game;
static const Game games[] = {
    { "RPGcraft", "rpgcraft" },
    { "PVwatch", "pvwatch" },
};
#define NUM_GAMES (int)(sizeof(games) / sizeof(games[0]))

static PrintConsole top, bottom;

static void quit(void)
{
    printf("\nSTART : eteindre\n");
    while (1)
    {
        cothread_yield_irq(IRQ_VBLANK);
        scanKeys();
        if (keysDown() & KEY_START)
            systemShutDown();
    }
}

// Telecharge <name>.nds et l'installe dans /Games. *changed (peut etre NULL)
// indique si le contenu est different de la version precedente.
static bool fetch(const char *name, bool *changed)
{
    char file[32], msg[160];
    uint32_t crc;

    snprintf(file, sizeof(file), "%s.nds", name);
    if (!Net_Download(file, INSTALL_TMP, &crc, msg, sizeof(msg)))
    {
        remove(INSTALL_TMP);
        printf("\n\nEchec du telechargement :\n%s\n", msg);
        return false;
    }

    if (changed != NULL)
    {
        char path[64];
        uint32_t old_crc;
        snprintf(path, sizeof(path), GAMES_DIR "/%s", file);
        *changed = !Install_FileCrc(path, &old_crc) || old_crc != crc;
    }

    printf("\nInstallation de %s\n", file);
    if (!Install_Apply(name, crc, msg, sizeof(msg)))
    {
        remove(INSTALL_TMP);
        printf("\nEchec : %s\n", msg);
        return false;
    }
    Install_RemoveRootCopy(name);
    return true;
}

// Met a jour l'appli elle-meme si celle de la carte n'est pas la derniere. La
// release contient son CRC32, pour ne pas la telecharger a chaque fois.
static void update_app(void)
{
    char msg[160];
    uint32_t crc, latest = 0, installed;

    printf("\nVerification de l'appli...\n");
    bool ok = Net_Download(APP ".crc", INSTALL_TMP, &crc, msg, sizeof(msg));
    if (ok)
    {
        FILE *f = fopen(INSTALL_TMP, "r");
        ok = f != NULL && fscanf(f, "%8lx", &latest) == 1;
        if (f != NULL)
            fclose(f);
    }
    remove(INSTALL_TMP);

    if (ok && Install_FileCrc(GAMES_DIR "/" APP ".nds", &installed)
        && installed == latest)
        Install_RemoveRootCopy(APP);
    else if (ok)
        ok = fetch(APP, NULL);

    // Ce n'est pas grave : le jeu, lui, est deja a jour
    if (!ok)
        printf("L'appli n'a pas ete mise a jour.\n");
}

// Menu de depart
static const Game *choose_game(void)
{
    int cursor = 0;

    consoleSelect(&bottom);
    while (1)
    {
        consoleClear();
        printf("Quel jeu installer ?\n\n");
        for (int i = 0; i < NUM_GAMES; i++)
            printf("%c %s\n", i == cursor ? '>' : ' ', games[i].title);
        printf("\nHAUT / BAS : choisir\nA : installer\nSTART : eteindre\n");

        int keys;
        do
        {
            cothread_yield_irq(IRQ_VBLANK);
            scanKeys();
            keys = keysDown() & (KEY_UP | KEY_DOWN | KEY_A | KEY_START);
        } while (keys == 0);

        if (keys & KEY_START)
            systemShutDown();
        if (keys & KEY_A)
            return &games[cursor];
        if ((keys & KEY_DOWN) && cursor < NUM_GAMES - 1)
            cursor++;
        if ((keys & KEY_UP) && cursor > 0)
            cursor--;
    }
}

static bool update(const Game *game)
{
    consoleSelect(&bottom);
    consoleClear();
    if (!Net_Connect())
        return false;

    printf("\nConnexion a GitHub...\n(peut prendre une minute)\n\n");

    bool changed;
    if (!fetch(game->file, &changed))
        return false;
    if (changed)
        Install_RemoveSave(game->file);
    else
        printf("Deja a jour : partie conservee.\n");
    return true;
}

int main(int argc, char *argv[])
{
    defaultExceptionHandler();

    videoSetMode(MODE_0_2D);
    videoSetModeSub(MODE_0_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);
    consoleInit(&top, 3, BgType_Text4bpp, BgSize_T_256x256, 31, 0, true, true);
    consoleInit(&bottom, 3, BgType_Text4bpp, BgSize_T_256x256, 31, 0, false, true);

    consoleSelect(&top);
    printf("\n  Mise a jour des jeux\n"
           "  --------------------\n\n"
           "  Installe le dernier build\n"
           "  de GitHub dans le dossier\n"
           "  /Games de la carte SD.\n\n"
           "  Une nouvelle version efface\n"
           "  la partie de ce jeu (.sav).\n\n"
           "Journal Wi-Fi :\n");
    // Le coeur ARM7 gere la puce Wi-Fi : sa version "debug" ecrit ici le
    // detail des echanges avec le point d'acces.
    consoleArm7Setup(&top, 1024);

    consoleSelect(&bottom);
    if (!fatInitDefault())
    {
        printf("Carte SD illisible.\n");
        quit();
    }
    Install_Init();
    for (int i = 0; i < NUM_GAMES; i++)
        Install_Recover(games[i].file);
    Install_Recover(APP);

    if (!Net_Init())
    {
        printf("Le Wi-Fi ne demarre pas.\n");
        quit();
    }

    const Game *game = choose_game();
    while (!update(game))
    {
        printf("\nLe jeu installe n'a pas change.\n"
               "A : reessayer\nSTART : eteindre\n");
        while (1)
        {
            cothread_yield_irq(IRQ_VBLANK);
            scanKeys();
            if (keysDown() & KEY_START)
                systemShutDown();
            if (keysDown() & KEY_A)
                break;
        }
    }

    update_app();

    printf("\nMise a jour terminee !\n\n"
           "Relance la R4 et choisis\n%s.nds dans /Games.\n", game->file);
    Net_Stop();
    quit();
    return 0;
}

// RPGcraft - appli de mise a jour par Wi-Fi
//
// Se connecte a Internet, telecharge le dernier rpgcraft.nds publie sur GitHub
// et remplace celui de la carte SD. Deroulement :
//   1. connexion au Wi-Fi (reseau memorise, puis reglages DS, puis liste) ;
//   2. telechargement en HTTPS dans un fichier temporaire ;
//   3. verification du fichier, relu depuis la carte ;
//   4. remplacement. L'ancien jeu n'est touche qu'a cette derniere etape, et
//      la sauvegarde rpgcraft.sav ne l'est jamais.

#include <stdio.h>
#include <string.h>

#include <fat.h>
#include <nds.h>

#include "install.h"
#include "net.h"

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

static bool update(void)
{
    char msg[160];
    uint32_t crc;

    consoleSelect(&bottom);
    consoleClear();
    if (!Net_Connect())
        return false;

    printf("\nConnexion a GitHub...\n(peut prendre une minute)\n\n");
    if (!Net_Download(INSTALL_TMP, &crc, msg, sizeof(msg)))
    {
        remove(INSTALL_TMP);
        printf("\n\nEchec du telechargement :\n%s\n", msg);
        return false;
    }

    printf("\n\nVerification et installation...\n");
    if (!Install_Apply(crc, msg, sizeof(msg)))
    {
        remove(INSTALL_TMP);
        printf("\nEchec : %s\n", msg);
        return false;
    }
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
    printf("\n  RPGcraft - Mise a jour\n"
           "  ----------------------\n\n"
           "  Installe le dernier build\n"
           "  de GitHub a la racine de la\n"
           "  carte : rpgcraft.nds\n\n"
           "  Ta sauvegarde n'est pas\n"
           "  modifiee.\n\n"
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
    Install_Recover();

    if (!Net_Init())
    {
        printf("Le Wi-Fi ne demarre pas.\n");
        quit();
    }

    while (!update())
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

    printf("\nMise a jour terminee !\n\n"
           "Relance la R4 et choisis\nrpgcraft.nds.\n");
    Net_Stop();
    quit();
    return 0;
}

// RPGcraft - point d'entree
//
// Ecran du bas (tactile) : monde 3D (Nitro Engine).
// Ecran du haut          : texte (commandes et infos).

#include <stdio.h>
#include <stdlib.h>

#include <nds.h>
#include <NEMain.h>

#include "camera.h"
#include "villager.h"
#include "world.h"

typedef struct {
    OrbitCamera camera;
} Game;

static const char *block_names[BLOCK_COUNT] = {
    [BLOCK_AIR]    = "air",
    [BLOCK_GRASS]  = "herbe",
    [BLOCK_DIRT]   = "terre",
    [BLOCK_STONE]  = "pierre",
    [BLOCK_SAND]   = "sable",
    [BLOCK_WATER]  = "eau",
    [BLOCK_SNOW]   = "neige",
    [BLOCK_WOOD]   = "bois",
    [BLOCK_LEAVES] = "feuilles",
};

// Derniere ligne de message affichee sur l'ecran du haut
static char message[64] = "";

static void draw_3d_scene(void *arg)
{
    Game *game = arg;

    Camera_Use(&game->camera);
    World_Draw();
    Villagers_Draw();
}

static void new_world(uint32_t seed)
{
    srand(seed);
    World_Generate(seed);
    Villagers_Spawn();
}

static void print_help(void)
{
    printf("\x1b[2J");
    printf("========= RPGcraft =========\n\n");
    printf("Stylet sur un villageois :\n");
    printf("  le selectionner\n");
    printf("Stylet sur le terrain :\n");
    printf("  l'envoyer a cet endroit\n\n");
    printf("Croix    : deplacer la vue\n");
    printf("L / R    : tourner\n");
    printf("X / B    : incliner\n");
    printf("A / Y    : zoom + / -\n");
    printf("SELECT   : recentrer camera\n");
    printf("START    : nouveau monde\n");
}

static void handle_touch(Game *game, int px, int py)
{
    Ray ray;
    Camera_GetRay(&game->camera, px, py, &ray);

    float t_villager;
    int v = Villagers_Pick(&ray, &t_villager);

    int bx, by, bz;
    float t_block;
    bool hit_block = World_Raycast(&ray, &bx, &by, &bz, &t_block);

    // Le villageois est devant le bloc touche (ou il n'y a pas de bloc)
    if (v >= 0 && (!hit_block || t_villager <= t_block))
    {
        if (Villagers_GetSelected() == v)
        {
            Villagers_Select(-1);
            snprintf(message, sizeof(message), "Villageois %d libre", v + 1);
        }
        else
        {
            Villagers_Select(v);
            snprintf(message, sizeof(message), "Villageois %d selectionne", v + 1);
        }
        return;
    }

    if (!hit_block)
    {
        snprintf(message, sizeof(message), "Rien ici");
        return;
    }

    int sel = Villagers_GetSelected();
    if (sel < 0)
    {
        snprintf(message, sizeof(message), "Bloc : %s (%d,%d,%d)",
                 block_names[World_GetBlock(bx, by, bz)], bx, by, bz);
        return;
    }

    if (Villagers_MoveTo(sel, bx, bz))
        snprintf(message, sizeof(message), "Villageois %d : en route", sel + 1);
    else
        snprintf(message, sizeof(message), "Pas de chemin !");
}

int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;

    static Game game;

    irqEnable(IRQ_HBLANK);
    irqSet(IRQ_VBLANK, NE_VBLFunc);
    irqSet(IRQ_HBLANK, NE_HBLFunc);

    NE_Init3D();
    // La 3D va sur l'ecran tactile pour pouvoir viser au stylet
    NE_MainScreenSetOnBottom();
    // La console texte de libnds utilise la VRAM C : on ne garde que A et B
    // pour les textures 3D.
    NE_TextureSystemReset(0, 0, NE_VRAM_AB);
    consoleDemoInit(); // console sur l'autre ecran (celui du haut)

    NE_ClearColorSet(RGB15(15, 22, 31), 31, 63); // ciel
    NE_ClippingPlanesSet(0.1, 40.0);
    NE_AntialiasEnable(true);

    Camera_Init(&game.camera);

    uint32_t seed = 2026;
    new_world(seed);

    print_help();

    int frame = 0;

    while (1)
    {
        NE_WaitForVBL(0);
        frame++;

        scanKeys();
        uint32_t held = keysHeld();
        uint32_t down = keysDown();

        if (down & KEY_START)
        {
            seed = seed * 1103515245u + 12345u + frame;
            new_world(seed);
            snprintf(message, sizeof(message), "Nouveau monde");
        }
        if (down & KEY_SELECT)
            Camera_Reset(&game.camera);

        if (down & KEY_TOUCH)
        {
            touchPosition touch;
            touchRead(&touch);
            handle_touch(&game, touch.px, touch.py);
        }

        Camera_Update(&game.camera, held);
        Villagers_Update();

        NE_ProcessArg(draw_3d_scene, &game);

        int sel = Villagers_GetSelected();
        printf("\x1b[15;0H%-32.32s", message);
        if (sel >= 0)
            printf("Choisi : villageois %d (%s)    \n", sel + 1,
                   Villagers_GetStatus(sel));
        else
            printf("Choisi : aucun                   \n");
        printf("\x1b[19;0HGraine : %-10lu\n", (unsigned long)seed);
        printf("Faces  : %-5d / 2048\n", World_GetQuadCount());
    }

    return 0;
}

// RPGcraft - point d'entree
//
// Ecran du haut : monde 3D (Nitro Engine).
// Ecran du bas  : texte (commandes et infos de debug).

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
    printf("====== RPGcraft ======\n\n");
    printf("Croix    : deplacer la vue\n");
    printf("L / R    : tourner\n");
    printf("X / B    : incliner\n");
    printf("A / Y    : zoom + / -\n");
    printf("SELECT   : recentrer camera\n");
    printf("START    : nouveau monde\n");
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
    // La console texte de libnds utilise la VRAM C : on ne garde que A et B
    // pour les textures 3D.
    NE_TextureSystemReset(0, 0, NE_VRAM_AB);
    consoleDemoInit(); // console sur l'ecran du bas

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
        }
        if (down & KEY_SELECT)
            Camera_Reset(&game.camera);

        Camera_Update(&game.camera, held);
        Villagers_Update();

        NE_ProcessArg(draw_3d_scene, &game);

        // Infos de debug (le compte de polygones vient de l'image precedente)
        printf("\x1b[10;0HGraine   : %-10lu\n", (unsigned long)seed);
        printf("Faces    : %-5d\n", World_GetQuadCount());
        printf("Polygones: %-5d / 2048\n", NE_GetPolygonCount());
        printf("Sommets  : %-5d / 6144\n", NE_GetVertexCount());
    }

    return 0;
}

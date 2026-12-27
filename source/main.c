// RPGcraft - point d'entree
//
// Ecran du bas (tactile) : monde 3D (Nitro Engine) + boutons de mode.
// Ecran du haut          : texte (commandes, selection, ressources).

#include <stdio.h>
#include <stdlib.h>

#include <nds.h>
#include <NEMain.h>

#include "camera.h"
#include "daynight.h"
#include "save.h"
#include "textures.h"
#include "villager.h"
#include "world.h"
#include "zone.h"

// Mode des ordres donnes au stylet
typedef enum {
    MODE_GO,   // aller (toucher un arbre = le couper)
    MODE_MINE, // miner le bloc touche
    MODE_BUILD, // poser un bloc contre la face touchee
    MODE_COUNT
} OrderMode;

// Materiaux qu'on peut poser (toucher a nouveau le bouton pour changer)
static const BlockType build_materials[] = {
    BLOCK_PLANKS, BLOCK_STONE, BLOCK_DIRT, BLOCK_SAND, BLOCK_BUSH_EMPTY,
};
#define NUM_MATERIALS (int)(sizeof(build_materials) / sizeof(build_materials[0]))

// Boutons de mode, en bas a gauche de l'ecran tactile
#define BUTTON_W 36
#define BUTTON_H 24
#define BUTTON_Y (192 - BUTTON_H - 4)
static int button_x(int mode)
{
    return 4 + mode * (BUTTON_W + 4);
}

typedef struct {
    OrbitCamera camera;
    OrderMode mode;
    int material; // indice dans build_materials
} Game;

// Numero du build GitHub (donne par le workflow), affiche sur l'ecran du haut
#ifdef BUILD_ID
#define BUILD_NAME "build " BUILD_ID
#else
#define BUILD_NAME "build local"
#endif

// Plans de coupure de la camera (en unites)
#define CLIP_NEAR 0.5f
#define CLIP_FAR  40.0f

// Profondeur (Z-buffer, 15 bits) d'un point a la distance d de la camera,
// pour la projection perspective de Nitro Engine.
static int fog_depth(float d)
{
    float n = CLIP_NEAR, f = CLIP_FAR;
    float z = (f + n) / (f - n) - (2 * f * n) / ((f - n) * d);
    int depth = (int)((z + 1.0f) / 2.0f * 0x7FFF);
    return depth < 0 ? 0 : (depth > 0x7FFF ? 0x7FFF : depth);
}

// Ciel, et brouillard de la meme couleur : le bord de la zone affichee se fond dans le ciel
// au lieu d'apparaitre d'un coup. Il commence un peu derriere le point
// regarde, donc il suit le zoom.
static void update_sky(int32_t cam_distance)
{
    static int32_t last_distance = -1;
    static uint16_t last_color;
    uint16_t color = DayNight_SkyColor();
    if (cam_distance == last_distance && color == last_color)
        return;
    last_distance = cam_distance;
    last_color = color;

    NE_ClearColorSet(color, 31, 63);

    float d0 = cam_distance / 4096.0f + 2.5f; // debut du brouillard
    if (d0 < 7.0f)
        d0 = 7.0f; // pas de brouillard tout pres, meme en zoomant
    float d1 = d0 + 6.0f;                     // brouillard total
    int start = fog_depth(d0);
    int end = fog_depth(d1);

    // Chaque entree de la table couvre 0x400 >> 5 = 32 unites de
    // profondeur ; la densite monte de 2 * mass par entree jusqu'a 127.
    int entries = (end - start) / 32;
    if (entries < 1)
        entries = 1;
    int mass = (127 + 2 * entries - 1) / (2 * entries);
    if (mass < 1)
        mass = 1;
    NE_FogEnable(5, color, 31, mass, start);
}

// Blocs restants sur les chantiers
static int zone_blocks;

// Derniere ligne de message affichee sur l'ecran du haut
static char message[64] = "";

// ---------------------------------------------------------------------------
// Dessin
// ---------------------------------------------------------------------------

static void draw_buttons(const Game *game)
{
    NE_2DViewInit();
    // En vue 2D, plus z est petit, plus le quad est devant.

    for (int m = 0; m < MODE_COUNT; m++)
    {
        int x = button_x(m), y = BUTTON_Y;
        bool active = (game->mode == m);

        // Cadre (blanc si actif)
        NE_PolyFormat(31, 2, 0, NE_CULL_NONE, 0);
        NE_2DDrawQuad(x, y, x + BUTTON_W, y + BUTTON_H, 4,
                      active ? RGB15(31, 31, 31) : RGB15(4, 4, 6));

        // Fond
        static const uint16_t bg_on[MODE_COUNT] = {
            RGB15(4, 10, 24), RGB15(12, 12, 13), RGB15(6, 18, 6),
        };
        static const uint16_t bg_off[MODE_COUNT] = {
            RGB15(3, 6, 14), RGB15(7, 7, 8), RGB15(3, 10, 3),
        };
        uint16_t bg = active ? bg_on[m] : bg_off[m];
        NE_2DDrawQuad(x + 2, y + 2, x + BUTTON_W - 2, y + BUTTON_H - 2, 3, bg);

        // Pictogramme
        uint16_t fg = active ? RGB15(31, 31, 31) : RGB15(20, 20, 20);
        int cx = x + BUTTON_W / 2, cy = y + BUTTON_H / 2;
        if (m == MODE_GO)
        {
            // Fleche vers la droite
            NE_2DDrawQuad(cx - 10, cy - 2, cx + 2, cy + 2, 2, fg);
            for (int i = 0; i < 5; i++)
                NE_2DDrawQuad(cx + 2 + i * 2, cy - 6 + i, cx + 4 + i * 2,
                              cy + 6 - i, 2, fg);
        }
        else if (m == MODE_BUILD)
        {
            // Petit bloc de la couleur du materiau choisi
            uint16_t c = World_BlockColor(build_materials[game->material]);
            int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
            uint16_t dark = RGB15(r * 2 / 3, g * 2 / 3, b * 2 / 3);
            if (!active)
            {
                c = RGB15(r / 2, g / 2, b / 2);
                dark = RGB15(r / 3, g / 3, b / 3);
            }
            NE_2DDrawQuad(cx - 8, cy - 8, cx + 8, cy - 3, 2, c);    // dessus
            NE_2DDrawQuad(cx - 8, cy - 3, cx + 8, cy + 8, 2, dark); // face
        }
        else
        {
            // Pioche : manche + tete
            uint16_t wood = active ? RGB15(24, 15, 6) : RGB15(14, 9, 4);
            NE_2DDrawQuad(cx - 1, cy - 5, cx + 2, cy + 9, 2, wood);
            NE_2DDrawQuad(cx - 10, cy - 7, cx + 11, cy - 4, 1, fg);
            NE_2DDrawQuad(cx - 12, cy - 5, cx - 9, cy - 1, 1, fg);
            NE_2DDrawQuad(cx + 10, cy - 5, cx + 13, cy - 1, 1, fg);
        }
    }
}

static void draw_drag_preview(const Game *game);

static void draw_3d_scene(void *arg)
{
    Game *game = arg;

    ViewInfo view;
    Camera_GetView(&game->camera, &view);

    Camera_Use(&game->camera);
    World_Draw(&view);
    Villagers_Draw();
    Zones_Draw();
    draw_drag_preview(game);

    draw_buttons(game);
}

static void new_world(Game *game, uint32_t seed)
{
    srand(seed);
    World_Generate(seed);
    Zones_Clear();
    DayNight_Reset();
    Camera_Reset(&game->camera);
    Villagers_Spawn(WORLD_W / 2, WORLD_D / 2);
}

static void print_help(void)
{
    printf("\x1b[2J");
    printf("========= RPGcraft =========\n");
    printf("Stylet: villageois / ordre\n");
    printf("  fleche: aller/couper/cueillir\n");
    printf("  pioche: miner le bloc\n");
    printf("  bloc: construire (retoucher\n");
    printf("    le bouton = autre materiau)\n");
    printf("  glisser (pioche/bloc): zone\n");
    printf("Croix:vue L/R:tourner A/Y:zoom\n");
    printf("X/B:incliner  L+R:sauvegarder\n");
    printf("START:nouveau monde\n");
    printf("SELECT:camera (tenir:annuler)");
}

// ---------------------------------------------------------------------------
// Stylet
// ---------------------------------------------------------------------------

static bool handle_buttons(Game *game, int px, int py)
{
    for (int m = 0; m < MODE_COUNT; m++)
    {
        int x = button_x(m);
        if (px >= x && px < x + BUTTON_W && py >= BUTTON_Y
            && py < BUTTON_Y + BUTTON_H)
        {
            // Toucher a nouveau "construire" change de materiau
            if (m == MODE_BUILD && game->mode == MODE_BUILD)
                game->material = (game->material + 1) % NUM_MATERIALS;
            game->mode = m;

            if (m == MODE_GO)
                snprintf(message, sizeof(message), "Mode : aller / couper");
            else if (m == MODE_MINE)
                snprintf(message, sizeof(message), "Mode : miner");
            else
                snprintf(message, sizeof(message), "Mode : poser %s",
                         World_BlockName(build_materials[game->material]));
            return true;
        }
    }
    return false;
}

// Ce que le stylet touche dans le monde
typedef struct {
    int villager;      // villageois touche (-1 si aucun, ou cache par un bloc)
    bool hit;          // un bloc est touche
    int bx, by, bz;    // ce bloc
    int px, py, pz;    // ou poser un bloc (contre la face touchee)
    bool can_place;    // la position de pose est valide
} TouchHit;

static void touch_hit(const Game *game, int sx, int sy, TouchHit *h)
{
    Ray ray;
    Camera_GetRay(&game->camera, sx, sy, &ray);

    float t_villager;
    int v = Villagers_Pick(&ray, &t_villager);

    float t_block;
    int normal[3];
    h->hit = World_Raycast(&ray, &h->bx, &h->by, &h->bz, &t_block, normal);

    // Le villageois compte s'il est devant le bloc touche
    h->villager = (v >= 0 && (!h->hit || t_villager <= t_block)) ? v : -1;

    h->can_place = false;
    if (h->hit)
    {
        // On construit contre la face touchee. Dans l'eau, le bloc remplace
        // l'eau (pour faire des ponts).
        h->px = h->bx;
        h->py = h->by;
        h->pz = h->bz;
        if (World_GetBlock(h->bx, h->by, h->bz) == BLOCK_WATER)
        {
            h->can_place = true;
        }
        else if (normal[0] != 0 || normal[1] != 0 || normal[2] != 0)
        {
            h->px += normal[0];
            h->py += normal[1];
            h->pz += normal[2];
            h->can_place = true;
        }
    }
}

// Toucher simple : choisir un villageois, ou donner un ordre au villageois
// choisi.
static void handle_tap(Game *game, const TouchHit *h)
{
    if (h->villager >= 0)
    {
        int v = h->villager;
        if (Villagers_GetSelected() == v)
        {
            Villagers_Select(-1);
            snprintf(message, sizeof(message), "Villageois %d libre", v + 1);
        }
        else
        {
            Villagers_Select(v);
            snprintf(message, sizeof(message), "Villageois %d choisi", v + 1);
        }
        return;
    }

    if (!h->hit)
    {
        snprintf(message, sizeof(message), "Rien ici");
        return;
    }

    BlockType block = World_GetBlock(h->bx, h->by, h->bz);
    int sel = Villagers_GetSelected();
    if (sel < 0)
    {
        if (game->mode == MODE_GO)
            snprintf(message, sizeof(message), "Bloc : %s (%d,%d,%d)",
                     World_BlockName(block), h->bx, h->by, h->bz);
        else
            snprintf(message, sizeof(message), "Glisse pour une zone");
        return;
    }

    bool ok;
    const char *what;
    if (game->mode == MODE_BUILD)
    {
        BlockType material = build_materials[game->material];
        BlockType res = Villagers_StockFor(material);
        if (Villagers_GetStock(res) <= 0)
        {
            snprintf(message, sizeof(message), "Pas de %s en stock !",
                     World_BlockName(res));
            return;
        }
        ok = h->can_place
             && Villagers_Build(sel, h->px, h->py, h->pz, material);
        if (!ok)
        {
            snprintf(message, sizeof(message), "Impossible de construire ici !");
            return;
        }
        what = "va construire";
    }
    else if (block == BLOCK_WOOD || block == BLOCK_LEAVES)
    {
        ok = Villagers_Chop(sel, h->bx, h->by, h->bz);
        what = "va couper l'arbre";
    }
    else if (block == BLOCK_BUSH && game->mode == MODE_GO)
    {
        ok = Villagers_Gather(sel, h->bx, h->by, h->bz);
        what = "va cueillir";
    }
    else if (game->mode == MODE_MINE)
    {
        ok = Villagers_Mine(sel, h->bx, h->by, h->bz);
        what = "va miner";
    }
    else
    {
        ok = Villagers_MoveTo(sel, h->bx, h->bz);
        what = "en route";
    }

    if (ok)
        snprintf(message, sizeof(message), "Villageois %d %s", sel + 1, what);
    else
        snprintf(message, sizeof(message), "Impossible d'y aller !");
}

// Zone tracee en glissant le stylet de "a" a "b"
static void handle_zone(Game *game, const TouchHit *a, const TouchHit *b)
{
    bool ok;
    if (game->mode == MODE_MINE)
    {
        int y = a->by < b->by ? a->by : b->by;
        ok = Zones_Add(ZONE_MINE, a->bx, a->bz, b->bx, b->bz, y, BLOCK_AIR);
        if (ok)
            snprintf(message, sizeof(message), "Chantier : miner");
    }
    else
    {
        BlockType material = build_materials[game->material];
        ok = Zones_Add(ZONE_BUILD, a->px, a->pz, b->px, b->pz, a->py, material);
        if (ok)
            snprintf(message, sizeof(message), "Chantier : %s",
                     World_BlockName(material));
    }
    if (!ok)
        snprintf(message, sizeof(message), "Trop de chantiers !");
}

// Etat du stylet entre l'appui et le relachement
typedef struct {
    bool active;     // un appui est en cours dans le monde 3D
    TouchHit start;  // ce qui a ete touche a l'appui
    TouchHit end;    // ce qui est touche maintenant
    bool zone;       // le stylet a glisse sur un autre bloc : c'est une zone
} Drag;

static Drag drag;

static bool drag_is_zone(const Game *game)
{
    if (game->mode == MODE_GO || drag.start.villager >= 0 || !drag.start.hit)
        return false;
    if (!drag.end.hit)
        return false;
    if (game->mode == MODE_BUILD)
        return drag.start.can_place && drag.end.can_place
               && (drag.start.px != drag.end.px || drag.start.pz != drag.end.pz);
    return drag.start.bx != drag.end.bx || drag.start.bz != drag.end.bz;
}

static void handle_touch(Game *game, uint32_t down, uint32_t held, uint32_t up)
{
    if (down & KEY_TOUCH)
    {
        touchPosition touch;
        touchRead(&touch);
        if (handle_buttons(game, touch.px, touch.py))
            return;

        touch_hit(game, touch.px, touch.py, &drag.start);
        drag.end = drag.start;
        drag.zone = false;

        if (game->mode == MODE_GO || drag.start.villager >= 0)
        {
            // Pas de zone possible : on agit tout de suite
            handle_tap(game, &drag.start);
            return;
        }
        drag.active = true;
        return;
    }

    if (!drag.active)
        return;

    if (held & KEY_TOUCH)
    {
        touchPosition touch;
        touchRead(&touch);
        TouchHit h;
        touch_hit(game, touch.px, touch.py, &h);
        if (h.hit)
            drag.end = h;
        if (drag_is_zone(game))
            drag.zone = true;
        return;
    }

    if (up & KEY_TOUCH)
    {
        drag.active = false;
        if (drag.zone && drag_is_zone(game))
            handle_zone(game, &drag.start, &drag.end);
        else
            handle_tap(game, &drag.start);
    }
}

static void draw_drag_preview(const Game *game)
{
    if (!drag.active || !drag_is_zone(game))
        return;
    if (game->mode == MODE_MINE)
    {
        int y = drag.start.by < drag.end.by ? drag.start.by : drag.end.by;
        Zones_DrawPreview(ZONE_MINE, drag.start.bx, drag.start.bz,
                          drag.end.bx, drag.end.bz, y);
    }
    else
    {
        Zones_DrawPreview(ZONE_BUILD, drag.start.px, drag.start.pz,
                          drag.end.px, drag.end.pz, drag.start.py);
    }
}

// ---------------------------------------------------------------------------
// Boucle principale
// ---------------------------------------------------------------------------

static void print_status(const Game *game, uint32_t seed)
{
    int sel = Villagers_GetSelected();

    printf("\x1b[11;0H%-32.32s", message);
    if (sel >= 0)
    {
        int progress;
        const char *status = Villagers_GetStatus(sel, &progress);
        char line[40];
        if (progress >= 0)
            snprintf(line, sizeof(line), "N.%d %s %d%%, ventre %d%%", sel + 1,
                     status, progress, Villagers_GetFood(sel));
        else
            snprintf(line, sizeof(line), "N.%d %s, ventre %d%%", sel + 1,
                     status, Villagers_GetFood(sel));
        printf("%-32.32s", line);
    }
    else
    {
        int hungry = Villagers_CountHungry();
        char line[40];
        if (hungry > 0)
            snprintf(line, sizeof(line), "Choisi: aucun (%d ont faim)", hungry);
        else
            snprintf(line, sizeof(line), "Choisi: aucun");
        printf("%-32.32s", line);
    }

    printf("\x1b[13;0H--------- Ressources ---------");
    printf("\x1b[14;0HBois   %-4d  Terre  %-4d       ", Villagers_GetStock(BLOCK_WOOD),
           Villagers_GetStock(BLOCK_DIRT));
    printf("\x1b[15;0HPierre %-4d  Sable  %-4d       ",
           Villagers_GetStock(BLOCK_STONE), Villagers_GetStock(BLOCK_SAND));
    printf("\x1b[16;0HNeige  %-4d  Baies  %-4d       ",
           Villagers_GetStock(BLOCK_SNOW), Villagers_GetStock(BLOCK_BUSH));
    {
        int day, hour, minute;
        DayNight_GetTime(&day, &hour, &minute);
        printf("\x1b[17;0HJour %d, %02d:%02d %-10s", day, hour, minute,
               DayNight_IsNight() ? "(nuit)" : "");
    }
    {
        BlockType mat = build_materials[game->material];
        char line[40];
        snprintf(line, sizeof(line), "A poser : %s (%d)", World_BlockName(mat),
                 Villagers_GetStock(Villagers_StockFor(mat)));
        printf("\x1b[18;0H%-32.32s", line);
        snprintf(line, sizeof(line), "Chantiers : %d (%d blocs)", Zones_Count(),
                 zone_blocks);
        printf("\x1b[19;0H%-32.32s", line);
    }

    printf("\x1b[20;0HGraine %-10lu  " BUILD_NAME, (unsigned long)seed);
    printf("\x1b[21;0HMonde %dx%d, chunks %-2d/%d  ", WORLD_W, WORLD_D,
           World_GetDrawnChunks(), CHUNKS_X * CHUNKS_Z);
    printf("\x1b[22;0HFaces dessinees : %-5d     ", World_GetDrawnQuads());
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
    Textures_Init();

    NE_ClippingPlanesSet(CLIP_NEAR, CLIP_FAR);

    NE_AntialiasEnable(true);

    Camera_Init(&game.camera);
    game.mode = MODE_GO;
    game.material = 0;

    uint32_t seed = 2026;

    // Reprendre la partie sauvegardee sur la carte SD, s'il y en a une
    bool loaded = false;
    if (Save_Init() && Save_Read(&seed))
    {
        loaded = true;
        Zones_Update();
    }
    if (!loaded)
        new_world(&game, seed);

    print_help();

    if (!Save_Available())
        snprintf(message, sizeof(message), "Pas de carte SD : pas de sauvegarde");
    else if (loaded)
        snprintf(message, sizeof(message), "Partie chargee");
    else
        snprintf(message, sizeof(message), "Nouvelle partie");

    // Sauvegarde automatique toutes les 2 minutes (60 images par seconde)
    const int autosave_frames = 2 * 60 * 60;
    int frames_since_save = 0;

    int frame = 0;
    zone_blocks = 0;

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
            new_world(&game, seed);
            snprintf(message, sizeof(message), "Nouveau monde");
        }
        if (down & KEY_SELECT)
            Camera_Reset(&game.camera);

        // L + R ensemble : sauvegarder tout de suite
        bool save_now = (down & (KEY_L | KEY_R)) && (held & KEY_L) && (held & KEY_R);
        if (Save_Available() && ++frames_since_save >= autosave_frames)
            save_now = true;
        if (save_now)
        {
            frames_since_save = 0;
            if (!Save_Available())
                snprintf(message, sizeof(message), "Pas de carte SD !");
            else if (Save_Write(seed))
                snprintf(message, sizeof(message), "Partie sauvegardee");
            else
                snprintf(message, sizeof(message), "Erreur de sauvegarde !");
        }

        // SELECT maintenu une seconde : annuler tous les chantiers
        static int select_frames;
        if (held & KEY_SELECT)
        {
            if (++select_frames == 60 && Zones_Count() > 0)
            {
                Zones_Clear();
                snprintf(message, sizeof(message), "Chantiers annules");
            }
        }
        else
        {
            select_frames = 0;
        }

        handle_touch(&game, down, held, keysUp());

        Camera_Update(&game.camera, held);
        if (DayNight_Update())
            snprintf(message, sizeof(message),
                     DayNight_IsNight() ? "La nuit tombe" : "Le jour se leve");
        update_sky(game.camera.distance);
        DayNight_ApplyLight();
        Villagers_Update();
        World_GrowBushes();
        zone_blocks = Zones_Update();
        World_Update(); // reconstruit les chunks modifies

        NE_ProcessArg(draw_3d_scene, &game);

        print_status(&game, seed);
    }

    return 0;
}

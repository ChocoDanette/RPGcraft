// PVwatch - ecran du bas : minicarte, pouvoirs, textes
//
// Fond bitmap 8 bits (carte et boutons) + texte + un sprite par personnage.
#include <stdio.h>

#include "arena.h"
#include "controls.h"
#include "game.h"
#include "panel.h"

// Carte : 3 pixels par metre
#define MAP_X 108
#define MAP_Y 2
#define MAP_SIZE 144
#define BTN_Y 152
#define BTN_H 38

// Couleurs du fond (la police utilise les indices multiples de 16, moins 1)
enum { P_BACK = 1, P_FLOOR, P_WALL, P_HIGH, P_BASE0, P_BASE1, P_POINT, P_DASH, P_GREN, P_FRAME };

static int bg;
static u16 *dot_gfx[3]; // allie, ennemi, joueur
static uint8_t canvas[256 * 192] __attribute__((aligned(32)));
static Screen shown;

static const char *level_name[3] = { "Facile", "Normal", "Difficile" };

static void fill(int x0, int y0, int x1, int y1, int c)
{
    for (int y = y0; y < y1; y++)
        memset(&canvas[y * 256 + x0], c, x1 - x0);
}
static int map_x(int32_t x) { return MAP_X + MAP_SIZE / 2 + x * 3 / ONE; }
static int map_y(int32_t z) { return MAP_Y + MAP_SIZE / 2 + z * 3 / ONE; }

static void upload(void)
{
    DC_FlushRange(canvas, sizeof(canvas));
    dmaCopy(canvas, bgGetGfxPtr(bg), sizeof(canvas));
}

static void draw_game_panel(void)
{
    fill(0, 0, 256, 192, P_BACK);
    fill(MAP_X, MAP_Y, MAP_X + MAP_SIZE, MAP_Y + MAP_SIZE, P_FLOOR);
    fill(map_x(-SPAWN_X), map_y(SPAWN_Z), map_x(SPAWN_X), MAP_Y + MAP_SIZE, P_BASE0);
    fill(map_x(-SPAWN_X), MAP_Y, map_x(SPAWN_X), map_y(-SPAWN_Z), P_BASE1);
    int r = POINT_RADIUS * 3 / ONE;
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++)
            if (x * x + y * y <= r * r)
                canvas[(map_y(0) + y) * 256 + map_x(0) + x] = P_POINT;
    for (int i = 5; i < num_blocks; i++) // apres le sol et les murs du tour
    {
        const Block *b = &blocks[i];
        int x0 = map_x(b->lo.x), x1 = map_x(b->hi.x), y0 = map_y(b->lo.z), y1 = map_y(b->hi.z);
        fill(x0, y0, x1 > x0 ? x1 : x0 + 1, y1 > y0 ? y1 : y0 + 1, b->lo.y > 0 ? P_HIGH : P_WALL);
    }
    for (int k = 0; k < 2; k++)
    {
        int x = 4 + k * 128;
        fill(x, BTN_Y, x + 120, BTN_Y + BTN_H, P_FRAME);
        fill(x + 2, BTN_Y + 2, x + 118, BTN_Y + BTN_H - 2, k ? P_GREN : P_DASH);
    }
    upload();
}

static void draw_title_panel(void)
{
    fill(0, 0, 256, 192, P_BACK);
    for (int i = 0; i < 3; i++)
        fill(56, 54 + i * 24, 200, 74 + i * 24, P_WALL);
    upload();
}

void Panel_Init(void)
{
    static PrintConsole console;
    videoSetModeSub(MODE_5_2D);
    vramSetBankC(VRAM_C_SUB_BG);
    vramSetBankD(VRAM_D_SUB_SPRITE);
    consoleInit(&console, 0, BgType_Text4bpp, BgSize_T_256x256, 4, 0, false, true);
    bg = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 4, 0);
    bgSetPriority(console.bgId, 0);
    bgSetPriority(bg, 3);

    u16 *p = BG_PALETTE_SUB;
    p[P_BACK] = RGB15(2, 3, 6);
    p[P_FLOOR] = RGB15(9, 10, 12);
    p[P_WALL] = RGB15(18, 19, 21);
    p[P_HIGH] = RGB15(20, 13, 6);
    p[P_BASE0] = RGB15(3, 10, 16);
    p[P_BASE1] = RGB15(15, 4, 4);
    p[P_FRAME] = RGB15(16, 18, 22);

    oamInit(&oamSub, SpriteMapping_1D_32, false);
    SPRITE_PALETTE_SUB[1] = RGB15(8, 25, 31);
    SPRITE_PALETTE_SUB[2] = RGB15(31, 9, 7);
    SPRITE_PALETTE_SUB[3] = RGB15(31, 31, 31);
    SPRITE_PALETTE_SUB[4] = RGB15(0, 0, 0);
    for (int k = 0; k < 3; k++)
    {
        // Disque de 6 pixels (8 pour le joueur) borde de noir
        static const char *img[2] = {
            "........" "..4444.." ".4####4." ".4####4." ".4####4." ".4####4." "..4444.." "........",
            "..4444.." ".4####4." "4######4" "4######4" "4######4" "4######4" ".4####4." "..4444..",
        };
        const char *s = img[k == 2];
        u16 px[16];
        for (int i = 0; i < 16; i++)
        {
            px[i] = 0;
            for (int j = 0; j < 4; j++)
            {
                char c = s[i * 4 + j];
                px[i] |= (c == '#' ? k + 1 : c == '4' ? 4 : 0) << (4 * j);
            }
        }
        dot_gfx[k] = oamAllocateGfx(&oamSub, SpriteSize_8x8, SpriteColorFormat_16Color);
        dmaCopy(px, dot_gfx[k], sizeof(px));
        DC_FlushRange(px, sizeof(px));
        for (int i = 0; i < 16; i++)
            dot_gfx[k][i] = px[i];
    }
}

void Panel_Show(Screen screen, int level)
{
    shown = screen;
    printf("\x1b[2J");
    if (screen == SCREEN_PLAY)
    {
        draw_game_panel();
        printf("\x1b[20;5HELAN\x1b[20;19HGRENADE");
        return;
    }
    oamClear(&oamSub, 0, 0);
    oamUpdate(&oamSub);
    if (screen == SCREEN_TITLE)
    {
        draw_title_panel();
        printf("\x1b[1;12HPVwatch\x1b[2;8H" BUILD_NAME "\x1b[4;5HCapture de point 6c6");
        for (int i = 0; i < 3; i++)
            printf("\x1b[%d;%dH%c %s", 7 + i * 3, 10, i == level ? '>' : ' ', level_name[i]);
        printf("\x1b[16;5HSensibilite  < %d >", sensitivity);
        printf("\x1b[18;1HCroix/stick : bouger (x2 elan)"
               "\x1b[19;1HStylet      : glisser = viser"
               "\x1b[20;1H              tapoter = sauter"
               "\x1b[21;1HL           : tirer"
               "\x1b[23;1HTouche une difficulte ou A");
        return;
    }
    fill(0, 0, 256, 192, P_BACK);
    upload();
    printf("\x1b[4;%dH%s", g.winner == 0 ? 11 : 12, g.winner == 0 ? "VICTOIRE !" : "DEFAITE");
    printf("\x1b[8;6HTon equipe   %3d %%\x1b[10;6HRobots       %3d %%"
           "\x1b[13;6HEliminations %3d\x1b[15;6HMorts        %3d",
           g.score[0] * 100 / SCORE_MAX, g.score[1] * 100 / SCORE_MAX, g.kills, g.deaths);
    printf("\x1b[20;4HA ou START : continuer");
}

static void print_status(void)
{
    const Actor *me = &g.act[0];
    printf("\x1b[1;0HVie   %3d", me->hp);
    printf("\x1b[3;0HEquipe %3d%%\x1b[4;0HRobots %3d%%", g.score[0] * 100 / SCORE_MAX, g.score[1] * 100 / SCORE_MAX);
    printf("\x1b[6;0HElim. %3d\x1b[7;0HMorts %3d", g.kills, g.deaths);

    // Deux lignes de 13 caracteres
    char a[24] = "", b[24] = "";
    if (me->dead)
    {
        strcpy(a, "Reapparition");
        sprintf(b, "dans %d s", me->dead / 60 + 1);
    }
    else if (g.locked)
    {
        strcpy(a, "Ouverture du");
        sprintf(b, "point : %d s", g.locked / 60 + 1);
    }
    else if (g.overtime) { strcpy(a, "PROLONGATION"); }
    else if (g.contested) { strcpy(a, "Point"); strcpy(b, "dispute !"); }
    else if (g.cap && g.cap_team == 0) { strcpy(a, "Ton equipe"); strcpy(b, "capture"); }
    else if (g.cap) { strcpy(a, "Les robots"); strcpy(b, "capturent !"); }
    else if (g.owner == 0) { strcpy(a, "Defends"); strcpy(b, "le point"); }
    else { strcpy(a, "Capture"); strcpy(b, "le point !"); }
    printf("\x1b[10;0H%-13s\x1b[11;0H%-13s", a, b);

    if (g.dash_cool)
        printf("\x1b[22;5H%d s  ", g.dash_cool / 60 + 1);
    else
        printf("\x1b[22;5Hpret");
    if (g.grenade_cool)
        printf("\x1b[22;19H%d s  ", g.grenade_cool / 60 + 1);
    else
        printf("\x1b[22;19Hprete");
}

void Panel_Update(Screen screen)
{
    if (screen != SCREEN_PLAY)
        return;
    u16 *p = BG_PALETTE_SUB;
    p[P_DASH] = g.dash_cool ? RGB15(5, 6, 8) : RGB15(5, 15, 24);
    p[P_GREN] = g.grenade_cool ? RGB15(5, 6, 8) : RGB15(22, 11, 3);
    p[P_POINT] = g.locked ? RGB15(13, 13, 15) : g.contested && (g.frame & 16) ? RGB15(28, 24, 5)
                 : g.owner < 0 ? RGB15(24, 24, 25) : g.owner ? RGB15(24, 6, 5) : RGB15(5, 18, 26);
    for (int i = 0; i < NUM_ACTORS; i++)
    {
        const Actor *a = &g.act[i];
        oamSet(&oamSub, i, map_x(a->p.x) - 4, map_y(a->p.z) - 4, 0, 0, SpriteSize_8x8,
               SpriteColorFormat_16Color, dot_gfx[i == 0 ? 2 : TEAM_OF(i)], -1, false, a->dead, false, false, false);
    }
    oamUpdate(&oamSub);
    if (g.frame % 12 == 0)
        print_status();
}

void Panel_Pause(bool on)
{
    if (on)
        printf("\x1b[15;0HPAUSE\x1b[16;0HSensib. < %d >\x1b[17;0HSTART:reprend\x1b[18;0HSELECT:quitte", sensitivity);
    else
        for (int i = 15; i < 19; i++)
            printf("\x1b[%d;0H%13s", i, "");
}

void Panel_Perf(int usec, int polys)
{
    if (usec < 0)
        printf("\x1b[13;0H%13s\x1b[14;0H%13s", "", "");
    else
        printf("\x1b[13;0H%2d.%d ms\x1b[14;0H%4d poly", usec / 1000, usec / 100 % 10, polys);
}

TouchButton Panel_Button(int x, int y)
{
    if (y < BTN_Y)
        return TOUCH_NONE;
    return x < 128 ? TOUCH_DASH : TOUCH_GRENADE;
}

int Panel_Level(int x, int y)
{
    int i = (y - 54) / 24;
    return x >= 56 && x < 200 && y >= 54 && i < 3 ? i : -1;
}

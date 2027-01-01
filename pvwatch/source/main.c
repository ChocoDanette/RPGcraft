// PVwatch - FPS a heros contre robots pour Nintendo DS
//
// Ecran du haut : la partie en 3D (render.c).
// Ecran du bas  : visee au stylet, minicarte, pouvoirs (panel.c).
// Regles et PNJ : game.c. Decor et chemins : arena.c.
#include <stdio.h>

#include "arena.h"
#include "game.h"
#include "panel.h"
#include "render.h"

static volatile u32 vblanks;
static void on_vblank(void) { vblanks++; }

static int yaw, pitch;

// Visee au stylet ou avec ABXY ; double appui bref = sauter
static void read_input(Input *in)
{
    static touchPosition last;
    static bool aiming;
    static int press_frame, press_move, tap_frame = -100, frame;
    int held = keysHeld(), down = keysDown();
    touchPosition t;

    frame++;
    touchRead(&t);
    memset(in, 0, sizeof(*in));
    if (down & KEY_TOUCH)
    {
        TouchButton b = Panel_Button(t.px, t.py);
        in->dash = b == TOUCH_DASH;
        in->grenade = b == TOUCH_GRENADE;
        aiming = b == TOUCH_NONE;
        if (aiming && frame - tap_frame < 18)
            in->jump = true;
        press_frame = frame;
        press_move = 0;
        last = t;
    }
    else if ((held & KEY_TOUCH) && aiming)
    {
        int dx = t.px - last.px, dy = t.py - last.py;
        yaw += dx * 60;
        pitch -= dy * 45;
        press_move += abs(dx) + abs(dy);
        last = t;
    }
    if ((keysUp() & KEY_TOUCH) && aiming)
        tap_frame = frame - press_frame < 12 && press_move < 8 ? frame : -100;

    yaw += (!!(held & KEY_A) - !!(held & KEY_Y)) * 220;
    pitch += (!!(held & KEY_X) - !!(held & KEY_B)) * 150;
    yaw &= 32767;
    pitch = pitch > 7000 ? 7000 : pitch < -7000 ? -7000 : pitch;

    in->yaw = yaw;
    in->pitch = pitch;
    in->fwd = !!(held & KEY_UP) - !!(held & KEY_DOWN);
    in->side = !!(held & KEY_RIGHT) - !!(held & KEY_LEFT);
    in->fire = held & (KEY_L | KEY_R);
}

int main(void)
{
    videoSetMode(MODE_0_3D);
    vramSetBankA(VRAM_A_TEXTURE);
    vramSetBankB(VRAM_B_TEXTURE);
    lcdMainOnTop();
    irqSet(IRQ_VBLANK, on_vblank);
    irqEnable(IRQ_VBLANK);
    Render_Init();
    Arena_Init();
    Panel_Init();

    Screen screen = SCREEN_TITLE;
    int level = 1, end_wait = 0, slowest = 0, polys = 0;
    bool perf = false;
    u32 seed = 0;
    Game_Start(level, false);
    Panel_Show(screen, level);

    while (1)
    {
        cpuStartTiming(0);
        scanKeys();
        int down = keysDown();
        bool start = false;
        seed++;

        if (screen == SCREEN_TITLE)
        {
            int old = level;
            if ((down & KEY_DOWN) && level < 2)
                level++;
            if ((down & KEY_UP) && level > 0)
                level--;
            if (down & KEY_TOUCH)
            {
                touchPosition t;
                touchRead(&t);
                int l = Panel_Level(t.px, t.py);
                if (l >= 0)
                {
                    level = l;
                    start = true;
                }
            }
            if (level != old)
                Panel_Show(screen, level);
            if (down & (KEY_A | KEY_START))
                start = true;
            if (g.winner >= 0) // la demonstration recommence
                Game_Start(level, false);
        }
        else if (screen == SCREEN_END && end_wait == 0 && (down & (KEY_A | KEY_START)))
        {
            screen = SCREEN_TITLE;
            Game_Start(level, false);
            Panel_Show(screen, level);
        }
        else if (screen == SCREEN_PLAY && (down & KEY_START))
        {
            // Pause
            printf("\x1b[16;0HPAUSE  START : reprendre\x1b[17;0HSELECT : quitter");
            do
            {
                swiWaitForVBlank();
                scanKeys();
                down = keysDown();
            } while (!(down & (KEY_START | KEY_SELECT)));
            printf("\x1b[16;0H%24s\x1b[17;0H%16s", "", "");
            if (down & KEY_SELECT)
            {
                screen = SCREEN_TITLE;
                Game_Start(level, false);
                Panel_Show(screen, level);
            }
            down = 0;
            cpuEndTiming();
            cpuStartTiming(0);
        }
        if (start)
        {
            srand(seed);
            Game_Start(level, true);
            screen = SCREEN_PLAY;
            yaw = pitch = 0;
            Panel_Show(screen, level);
        }

        Input in = { 0 };
        if (screen == SCREEN_PLAY)
            read_input(&in);
        bool was_dead = g.act[0].dead;
        Game_Update(&in);
        if (was_dead && !g.act[0].dead) // reapparition : face a la porte
            yaw = pitch = 0;

        if (screen == SCREEN_PLAY && g.winner >= 0)
        {
            screen = SCREEN_END;
            end_wait = 60;
            Panel_Show(screen, level);
        }
        if (end_wait)
            end_wait--;

        View v;
        if (screen == SCREEN_PLAY && !g.act[0].dead)
        {
            v = (View){ g.act[0].p, yaw, pitch, true };
            v.pos.y += F(1.65f);
        }
        else if (screen == SCREEN_PLAY) // mort : vue de haut sur la ou on est tombe
        {
            v = (View){ g.act[0].p, yaw, -5000, false };
            v.pos.y += F(5);
        }
        else // la camera tourne autour du point
        {
            v.yaw = (seed * 20) & 32767;
            v.pitch = -3800;
            v.first_person = false;
            V3 d = dir_of(v.yaw, 0);
            v.pos = (V3){ -d.x * 14, F(11), -d.z * 14 };
        }
        Render_Frame(&v);
        while (GFX_STATUS & BIT(27))
            ;
        int n = GFX_POLYGON_RAM_USAGE;
        glFlush(0);
        Panel_Update(screen);

        int usec = timerTicks2usec(cpuEndTiming());
        slowest = usec > slowest ? usec : slowest;
        polys = n > polys ? n : polys;
        if (screen == SCREEN_PLAY && (down & KEY_SELECT))
        {
            perf = !perf;
            if (!perf)
                Panel_Perf(-1, 0);
        }
        if (seed % 60 == 0)
        {
            if (perf && screen == SCREEN_PLAY)
                Panel_Perf(slowest, polys);
            slowest = polys = 0;
        }
        swiWaitForVBlank();
    }
}

// PVwatch - FPS a heros contre robots pour Nintendo DS
//
// Ecran du haut : la partie en 3D (render.c).
// Ecran du bas  : minicarte, pouvoirs (panel.c) et visee (controls.c).
// Regles et PNJ : game.c. Decor et chemins : arena.c.
#include <stdio.h>

#include "arena.h"
#include "controls.h"
#include "game.h"
#include "panel.h"
#include "render.h"

static volatile u32 vblanks;
static void on_vblank(void) { vblanks++; }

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
            if (Controls_Sensitivity(down) || level != old)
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
            do
            {
                Panel_Pause(true);
                swiWaitForVBlank();
                scanKeys();
                down = keysDown();
                Controls_Sensitivity(down);
            } while (!(down & (KEY_START | KEY_SELECT)));
            Panel_Pause(false);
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
            Controls_Reset();
            Panel_Show(screen, level);
        }

        Input in = { 0 };
        if (screen == SCREEN_PLAY)
            Controls_Read(&in);
        bool was_dead = g.act[0].dead;
        Game_Update(&in);
        if (was_dead && !g.act[0].dead) // reapparition : face a la porte
            Controls_Reset();

        if (screen == SCREEN_PLAY && g.winner >= 0)
        {
            screen = SCREEN_END;
            end_wait = 60;
            Panel_Show(screen, level);
        }
        if (end_wait)
            end_wait--;

        // Le personnage garde le dernier regard (utile pendant la reapparition)
        int yaw = g.act[0].yaw, pitch = in.pitch;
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

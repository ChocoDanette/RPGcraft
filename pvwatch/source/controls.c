// PVwatch - commandes facon clavier-souris
//
// Le stylet est la souris : tout l'ecran du bas sert de tapis, on glisse pour
// viser et on peut le lever pour se replacer. Un appui bref sans bouger est un
// "clic" : saut, ou pouvoir s'il tombe sur son bouton. L tire.
// Deux appuis rapides sur une meme direction : elan.
#include "controls.h"
#include "panel.h"

#define TAP_FRAMES 10
#define TAP_MOVE (4 * 256)   // 4 pixels
#define DOUBLE_FRAMES 14

int sensitivity = 4;

static int yaw, pitch; // en 1/256 d'unite d'angle

void Controls_Reset(void)
{
    yaw = pitch = 0;
}

bool Controls_Sensitivity(int keys)
{
    int old = sensitivity;
    if ((keys & KEY_RIGHT) && sensitivity < SENSITIVITY_MAX)
        sensitivity++;
    if ((keys & KEY_LEFT) && sensitivity > 1)
        sensitivity--;
    return sensitivity != old;
}

// Position du stylet en 1/256 de pixel. La dalle est environ 15 fois plus fine
// que les pixels de l'ecran : indispensable pour viser precisement.
static int fine(int raw, int raw1, int raw2, int px1, int px2)
{
    if (raw2 == raw1 || px2 == px1) // pas de calibrage
        return raw * 16;
    return (raw - raw1) * (px2 - px1) * 256 / (raw2 - raw1);
}

// Suit la mesure : lisse le tremblement, mais sans retard sur un geste franc
static int follow(int pos, int target)
{
    int d = target - pos;
    if (abs(d) < 40)
        return pos;
    if (abs(d) < 2 * 256)
        return pos + d / 2;
    return target;
}

// Deux appuis rapides sur la meme direction
static bool double_press(int down)
{
    static int last_key, last_time, time;
    bool twice = false;
    time++;
    down &= KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT;
    if (down)
    {
        twice = down == last_key && time - last_time < DOUBLE_FRAMES;
        last_key = twice ? 0 : down;
        last_time = time;
    }
    return twice;
}

void Controls_Read(Input *in)
{
    static int x, y, travel, time;
    static TouchButton button;
    int held = keysHeld(), down = keysDown();

    memset(in, 0, sizeof(*in));
    time++;
    if (held & KEY_TOUCH)
    {
        const PERSONAL_DATA *c = PersonalData;
        touchPosition t;
        touchRead(&t);
        int tx = fine(t.rawx, c->calX1, c->calX2, c->calX1px, c->calX2px);
        int ty = fine(t.rawy, c->calY1, c->calY2, c->calY1px, c->calY2px);
        if (down & KEY_TOUCH)
        {
            x = tx;
            y = ty;
            travel = time = 0;
            button = Panel_Button(t.px, t.py);
        }
        int nx = follow(x, tx), ny = follow(y, ty);
        int speed = 20 + 10 * sensitivity; // unites d'angle par pixel
        yaw += (nx - x) * speed;
        pitch -= (ny - y) * speed;
        travel += abs(nx - x) + abs(ny - y);
        x = nx;
        y = ny;
    }
    else if ((keysUp() & KEY_TOUCH) && time <= TAP_FRAMES && travel < TAP_MOVE)
    {
        in->dash = button == TOUCH_DASH;
        in->grenade = button == TOUCH_GRENADE;
        in->jump = button == TOUCH_NONE;
    }

    // Visee aux boutons, pour jouer sans stylet
    yaw += (!!(held & KEY_A) - !!(held & KEY_Y)) * 220 * 256;
    pitch += (!!(held & KEY_X) - !!(held & KEY_B)) * 150 * 256;
    yaw &= 32768 * 256 - 1;
    pitch = pitch > 7000 * 256 ? 7000 * 256 : pitch < -7000 * 256 ? -7000 * 256 : pitch;

    in->yaw = yaw >> 8;
    in->pitch = pitch >> 8;
    in->fwd = !!(held & KEY_UP) - !!(held & KEY_DOWN);
    in->side = !!(held & KEY_RIGHT) - !!(held & KEY_LEFT);
    in->fire = held & (KEY_L | KEY_R);
    in->dash |= double_press(down);
}

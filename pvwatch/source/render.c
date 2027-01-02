// PVwatch - dessin 3D (ecran du haut)
#include "arena.h"
#include "game.h"
#include "models.h"
#include "render.h"

static View view;
static V3 cfwd;

// Couleurs des equipes : [0] allies, [1] ennemis, [2] neutre
static const u16 team_color[3] = { RGB15(6, 24, 31), RGB15(31, 7, 5), RGB15(26, 26, 27) };
#define OWNER_COLOR(o) team_color[(o) < 0 ? 2 : (o)]

static bool visible(V3 m, int32_t rad)
{
    int32_t x = m.x - view.pos.x, y = m.y - view.pos.y, z = m.z - view.pos.z;
    int32_t f = mulf32(x, cfwd.x) + mulf32(y, cfwd.y) + mulf32(z, cfwd.z);
    if (f < -rad)
        return false;
    int32_t s = mulf32(x, cosLerp(view.yaw)) + mulf32(z, sinLerp(view.yaw)); // vers la droite
    return abs(s) < abs(f) + rad * 3 / 2 + F(1);
}

// "grow" grossit la piece (personnage touche)
static void draw_part(const Part *p, int color, int grow)
{
    glPushMatrix();
    glTranslatef32(p->x * 128, p->y * 128, p->z * 128);
    glScalef32(p->sx * 128 + grow, p->sy * 128 + grow, p->sz * 128 + grow);
    swatch(color);
    glCallList(shape[p->shape]);
    glPopMatrix(1);
}

static void draw_actor(int i)
{
    const Actor *a = &g.act[i];
    V3 m = a->p;
    m.y += ONE;
    if (a->dead || !visible(m, ONE))
        return;

    bool robot = TEAM_OF(i);
    // Le numero de polygone choisit la couleur du contour : bleu pour les
    // allies (8-15), rouge pour les ennemis (16-23).
    int id = (robot ? 16 : 8) + i % TEAM_SIZE;
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_FORMAT_LIGHT0 | POLY_FORMAT_LIGHT1 | POLY_TOON_HIGHLIGHT | POLY_ID(id));
    glPushMatrix();
    glTranslatef32(a->p.x, a->p.y, a->p.z);
    glRotateYi(-a->yaw);
    if (robot && a->role == R_TANK)
        glScalef32(F(1.3f), F(1.2f), F(1.3f));

    int legs = sinLerp(a->anim & 32767) * 2600 / ONE, last = B_BODY;
    for (const Part *p = robot ? p_bot : p_hero[a->role]; p->sx; p++)
    {
        if (p->bone != last)
        {
            if (last != B_BODY)
                glPopMatrix(1);
            last = p->bone;
            if (last != B_BODY)
            {
                // Articulation : epaules et cou a 54/32 m, hanches a 29/32 m
                int y = (last == B_LEGL || last == B_LEGR ? 29 : 54) * 128;
                int r = last == B_LEGL ? legs : last == B_LEGR ? -legs : last == B_ARML ? -legs / 2 : 0;
                glPushMatrix();
                glTranslatef32(0, y, 0);
                glRotateXi(r);
                glTranslatef32(0, -y, 0);
            }
        }
        int color = p->color;
        if (robot && a->role == R_HEAL && color == C_RED)
            color = C_GREEN; // robot soigneur
        draw_part(p, color, a->flash ? 100 : 0);
    }
    if (last != B_BODY)
        glPopMatrix(1);
    glPopMatrix(1);
}

static void quad_plain(int32_t x0, int32_t y0, int32_t x1, int32_t y1, u16 c)
{
    glColor(c); glBegin(GL_QUADS);
    glVertex3v16(x0, y0, 0); glVertex3v16(x1, y0, 0); glVertex3v16(x1, y1, 0); glVertex3v16(x0, y1, 0); glEnd();
}

static void draw_gun(void)
{
    static const Part gun[] = { {S_BOX,C_WHITE,0,0,0,0,6,8,26},{S_BOX,C_ORANGE,0,0,5,-2,4,3,18},{S_BOX,C_DARK,0,0,1,-17,4,4,12},{S_ROUND,C_CYAN,0,0,1,-23,5,5,5},{S_BOX,C_NAVY,0,0,-8,6,5,10,6},{S_TAPER,C_WHITE,0,2,-6,16,9,9,18} };
    int bob = g.act[0].anim ? sinLerp(g.act[0].anim & 32767) / 48 : 0;
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_FORMAT_LIGHT0 | POLY_FORMAT_LIGHT1 | POLY_TOON_HIGHLIGHT | POLY_ID(1));
    glPushMatrix();
    glTranslatef32(F(0.42f), F(-0.36f) + bob, F(-0.85f) + (g.act[0].cool > 5 ? F(0.05f) : 0));
    glRotateYi(500);
    glScalef32(F(0.75f), F(0.75f), F(0.75f));
    for (int i = 0; i < 6; i++)
        draw_part(&gun[i], gun[i].color, 0);
    glPopMatrix(1);
}

static void draw_sky(void)
{
    // ciel : cylindre en degrade
    glBindTexture(0, 0);
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
    glPushMatrix(); glScalef32(F(7), F(7), F(7));
    glBegin(GL_QUADS);
    for (int i = 0; i < 8; i++) { int a = i * 4096, b = a + 4096; int ax = sinLerp(a), az = cosLerp(a), bx = sinLerp(b), bz = cosLerp(b);
        glColor(RGB15(25, 29, 31)); glVertex3v16(ax*5, -2000, az*5); glVertex3v16(bx*5, -2000, bz*5);
        glColor(RGB15(7, 16, 29)); glVertex3v16(bx*5, 14000, bz*5); glVertex3v16(ax*5, 14000, az*5); }
    glEnd(); glPopMatrix(1);

}

static void draw_arena(void)
{
    const int tex[3] = { tex_floor, tex_wall, tex_crate };
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_MODULATION | POLY_ID(0));
    glPushMatrix();
    glScalef32(WS * ONE, WS * ONE, WS * ONE);
    for (int k = 0; k < 3; k++)
    {
        glBindTexture(0, tex[k]);
        for (int i = 0; i < num_blocks; i++)
            if (blocks[i].tex == k && visible(blocks[i].mid, blocks[i].rad))
                glCallList(blocks[i].list);
    }
    glPopMatrix(1);
}

// Anneau au sol, couleur de l'equipe qui tient le point ; la partie deja
// capturee prend la couleur de l'equipe qui capture. Losange au-dessus.
static void draw_point(void)
{
    u16 base = g.locked ? RGB15(13, 13, 15) : OWNER_COLOR(g.owner);
    glBindTexture(0, 0);
    if (visible((V3){ 0, 0, 0 }, F(5)))
    {
        glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
        glPushMatrix();
        glTranslatef32(0, F(0.04f), 0);
        glBegin(GL_QUADS);
        for (int i = 0; i < 16; i++)
        {
            int a = i * 2048, b = a + 2048, r0 = F(4.15f), r1 = F(4.5f);
            glColor(g.cap * 16 / CAPTURE_MAX > i ? OWNER_COLOR(g.cap_team) : base);
            glVertex3v16(mulf32(sinLerp(a), r0), 0, mulf32(cosLerp(a), r0));
            glVertex3v16(mulf32(sinLerp(a), r1), 0, mulf32(cosLerp(a), r1));
            glVertex3v16(mulf32(sinLerp(b), r1), 0, mulf32(cosLerp(b), r1));
            glVertex3v16(mulf32(sinLerp(b), r0), 0, mulf32(cosLerp(b), r0));
        }
        glEnd();
        glPopMatrix(1);
    }
    V3 top = { 0, F(5.2f), 0 };
    if (visible(top, ONE))
    {
        glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
        glPushMatrix();
        glTranslatef32(top.x, top.y + sinLerp((g.frame * 300) & 32767) / 6, top.z);
        glRotateYi((g.frame * 200) & 32767);
        for (int k = 0; k < 2; k++)
        {
            glColor(k ? base : (base >> 1) & 0x3DEF);
            glBegin(GL_QUADS);
            glVertex3v16(0, F(-0.7f), 0);
            glVertex3v16(k ? 0 : F(0.45f), 0, k ? F(0.45f) : 0);
            glVertex3v16(0, F(0.7f), 0);
            glVertex3v16(k ? 0 : F(-0.45f), 0, k ? F(-0.45f) : 0);
            glEnd();
        }
        glPopMatrix(1);
    }
}

// Portes des bases : l'autre equipe ne passe pas
static void draw_doors(void)
{
    glPolyFmt(POLY_ALPHA(9) | POLY_CULL_NONE | POLY_ID(40));
    for (int k = 0; k < 4; k++)
    {
        int s = k & 1 ? 1 : -1, t = k >> 1;
        V3 m = { s * F(4), F(2), (t ? -1 : 1) * F(16.7f) };
        if (!visible(m, F(3)))
            continue;
        glPushMatrix();
        glTranslatef32(m.x, m.y, m.z);
        quad_plain(F(-2), F(-2), F(2), F(2), team_color[t]);
        glPopMatrix(1);
    }
}

static void cube(V3 p, int size, int color)
{
    glPushMatrix();
    glTranslatef32(p.x, p.y, p.z);
    glScalef32(size, size, size);
    swatch(color);
    glCallList(shape[S_BOX]);
    glPopMatrix(1);
}

static void draw_effects(void)
{
    glBindTexture(0, tex_swatch);
    glMaterialf(GL_AMBIENT, RGB15(31, 31, 31));
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_MODULATION | POLY_FORMAT_LIGHT0 | POLY_ID(0));
    for (int i = 0; i < MAX_SHOTS; i++)
    {
        const Shot *s = &g.shot[i];
        // Les tirs du joueur n'apparaissent qu'un peu plus loin que l'arme
        if (s->life == 0 || (s->owner == 0 && s->life > 78) || !visible(s->p, 256))
            continue;
        cube(s->p, F(0.12f), s->color);
        V3 tail = { s->p.x - s->d.x / 6, s->p.y - s->d.y / 6, s->p.z - s->d.z / 6 };
        cube(tail, F(0.08f), s->color);
    }
    for (int i = 0; i < MAX_BITS; i++)
        if (g.bits[i].life && visible(g.bits[i].p, 128))
            cube(g.bits[i].p, g.bits[i].life * 20, g.bits[i].color);
    if (g.grenade.life)
        cube(g.grenade.p, F(0.25f), g.frame & 4 ? C_GOLD : C_RED);
    for (int i = 0; i < NUM_PACKS; i++)
    {
        V3 p = g.pack[i].p;
        p.y += F(0.5f);
        if (g.pack[i].wait || !visible(p, ONE))
            continue;
        glPushMatrix();
        glTranslatef32(p.x, p.y, p.z);
        glRotateYi((g.frame * 250) & 32767);
        static const Part cross[3] = { { S_BOX, C_WHITE, 0, 0, 0, 0, 20, 20, 7 }, { S_BOX, C_GREEN, 0, 0, 0, 0, 14, 5, 9 }, { S_BOX, C_GREEN, 0, 0, 0, 0, 5, 14, 9 } };
        for (int k = 0; k < 3; k++)
            draw_part(&cross[k], cross[k].color, 0);
        glPopMatrix(1);
    }
}

static void draw_overlays(void)
{
    glBindTexture(0, 0);
    for (int i = 0; i < NUM_ACTORS; i++)
    {
        const Actor *a = &g.act[i];
        int team = TEAM_OF(i);
        if (a->dead || (i == 0 && view.first_person))
            continue;
        // Rayon de soin
        if (a->patient >= 0)
        {
            const Actor *b = &g.act[a->patient];
            V3 d = { (b->p.x - a->p.x) / 4, (b->p.y - a->p.y) / 4, (b->p.z - a->p.z) / 4 };
            glPolyFmt(POLY_ALPHA(18) | POLY_CULL_NONE | POLY_ID(41));
            glPushMatrix();
            glTranslatef32(a->p.x, a->p.y + F(1.15f), a->p.z);
            glScalef32(4 * ONE, 4 * ONE, 4 * ONE);
            glColor(team ? RGB15(31, 20, 6) : RGB15(12, 31, 12));
            glBegin(GL_QUADS);
            glVertex3v16(0, -70, 0);
            glVertex3v16(d.x, d.y - 70, d.z);
            glVertex3v16(d.x, d.y + 70, d.z);
            glVertex3v16(0, 70, 0);
            glEnd();
            glPopMatrix(1);
        }
        V3 m = a->p;
        m.y += a->role == R_TANK ? F(2.75f) : F(2.3f);
        if (!visible(m, ONE))
            continue;
        if (a->role == R_TANK && a->shield > 0)
        {
            glPolyFmt(POLY_ALPHA(4 + a->shield * 8 / SHIELD_MAX) | POLY_CULL_NONE | POLY_ID(42 + i));
            glPushMatrix();
            glTranslatef32(a->p.x, a->p.y + F(1.3f), a->p.z);
            glRotateYi(-a->yaw);
            glTranslatef32(0, 0, F(-1.3f));
            quad_plain(F(-1.5f), F(-1.2f), F(1.5f), F(1.2f), team_color[team]);
            glPopMatrix(1);
        }
        glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
        glPushMatrix();
        glTranslatef32(m.x, m.y, m.z);
        glRotateYi(-view.yaw);
        int32_t w = F(1) * a->hp / a->maxhp - F(0.5f);
        quad_plain(F(-0.5f), 0, w, F(0.1f), team_color[team]);
        if (w < F(0.5f))
            quad_plain(w, 0, F(0.5f), F(0.1f), RGB15(5, 5, 7));
        glPopMatrix(1);
    }
}

// ------------------------------------------------ affichage tete haute
// Coordonnees en pixels, centre de l'ecran = (0, 0), y vers le haut
static void rect(int x0, int y0, int x1, int y1, u16 c)
{
    quad_plain(x0 * 32, y0 * ONE / 96, x1 * 32, y1 * ONE / 96, c);
}

static void draw_hud(void)
{
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glBindTexture(0, 0);
    glTranslatef32(0, 0, F(-0.99f));
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));

    // Score : allies a gauche, ennemis a droite, point au milieu
    for (int t = 0; t < 2; t++)
    {
        int w = g.score[t] * 60 / SCORE_MAX;
        if (w)
            rect(t ? 14 : -14 - w, 82, t ? 14 + w : -14, 88, team_color[t]);
        if (w < 60)
            rect(t ? 14 + w : -74, 82, t ? 74 : -14 - w, 88, RGB15(4, 4, 7));
    }
    u16 base = g.locked ? RGB15(10, 10, 12) : OWNER_COLOR(g.owner);
    int h = g.cap * 18 / CAPTURE_MAX;
    if (h)
        rect(-9, 76, 9, 76 + h, OWNER_COLOR(g.cap_team));
    rect(-9, 76 + h, 9, 94, g.contested && (g.frame & 16) ? RGB15(31, 27, 6) : base);

    if (!view.first_person)
        return;

    // Viseur : rouge quand un tir touche
    u16 c = g.hit ? RGB15(31, 8, 4) : RGB15(31, 31, 31);
    rect(-1, 4, 1, 9, c);
    rect(-1, -9, 1, -4, c);
    rect(4, -1, 9, 1, c);
    rect(-9, -1, -4, 1, c);

    // Vie du joueur
    const Actor *a = &g.act[0];
    int w = a->hp * 70 / a->maxhp;
    rect(-120, -88, -120 + w, -80, a->hp * 3 < a->maxhp ? RGB15(31, 8, 5) : RGB15(29, 31, 31));
    if (w < 70)
        rect(-120 + w, -88, -50, -80, RGB15(5, 5, 8));
    if (g.hurt) // degats recus
    {
        glPolyFmt(POLY_ALPHA(1 + g.hurt / 2) | POLY_CULL_NONE | POLY_ID(60));
        glTranslatef32(0, 0, F(-0.005f));
        rect(-128, -96, 128, 96, RGB15(31, 0, 0));
    }
}

static void lights(int z1)
{
    glLight(0, RGB15(24, 24, 24), floattov10(-0.4f), floattov10(-0.75f), floattov10(-0.5f));
    glLight(1, RGB15(6, 6, 6), floattov10(0.7f), floattov10(0.2f), z1);
}

void Render_Frame(const View *v)
{
    view = *v;
    cfwd = dir_of(view.yaw, view.pitch);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(60, 256.0 / 192.0, 0.1, 60);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    lights(floattov10(-0.6f));
    glMaterialf(GL_DIFFUSE, RGB15(31, 31, 31));
    glMaterialf(GL_AMBIENT, RGB15(9, 9, 9));
    glMaterialf(GL_SPECULAR, 0);
    glMaterialf(GL_EMISSION, 0);
    glBindTexture(0, tex_swatch);
    if (view.first_person)
        draw_gun();

    glRotateXi(-view.pitch);
    glRotateYi(view.yaw);
    draw_sky();
    glTranslatef32(-view.pos.x, -view.pos.y, -view.pos.z);
    lights(floattov10(0.6f));

    // Personnages et informations d'abord : si la limite de polygones etait
    // atteinte, c'est un bout du decor qui manquerait.
    glBindTexture(0, tex_swatch);
    for (int i = view.first_person ? 1 : 0; i < NUM_ACTORS; i++)
        draw_actor(i);
    draw_point();
    draw_arena();
    draw_effects();
    draw_doors();
    draw_overlays();
    draw_hud();
}

void Render_Init(void)
{
    glInit();
    glEnable(GL_TEXTURE_2D | GL_ANTIALIAS | GL_BLEND | GL_OUTLINE);
    glClearColor(18, 25, 31, 31);
    glClearPolyID(63);
    glClearDepth(0x7FFF);
    glViewport(0, 0, 255, 191);
    for (int i = 0; i < 8; i++)
        glSetOutlineColor(i, RGB15(3, 3, 6));
    glSetOutlineColor(1, RGB15(2, 9, 20));
    glSetOutlineColor(2, RGB15(24, 2, 2));
    glSetToonTableRange(0, 11, RGB15(15, 15, 19));
    glSetToonTableRange(12, 21, RGB15(23, 23, 25));
    glSetToonTableRange(22, 31, RGB15(31, 31, 31));
    Models_Init();
}

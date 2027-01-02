// PVwatch - formes, textures et modeles, fabriques au demarrage
#include "displaylist.h"
#include "models.h"

// Formes elementaires des personnages (cube unite, mis a l'echelle)
uint32_t shape[S_COUNT][420];

static void make_box(uint32_t *buf, int top)
{
    DL d; dl_begin(&d, buf);
    dl_cmd(&d, 0x40); dl_p(&d, 1);
    int b = 2048, t = top;
    V3 p[8] = { {-b,-b, b},{b,-b, b},{b,-b,-b},{-b,-b,-b},
                {-t, b, t},{t, b, t},{t, b,-t},{-t, b,-t} };
    static const u8 q[6][4] = {{0,1,5,4},{1,2,6,5},{2,3,7,6},{3,0,4,7},{4,5,6,7},{3,2,1,0}};
    for (int i = 0; i < 6; i++) dl_quad(&d, p[q[i][0]], p[q[i][1]], p[q[i][2]], p[q[i][3]]);
    dl_cmd(&d, 0x41);
    dl_end(&d);
}
static void make_round(uint32_t *buf)
{
    DL d; dl_begin(&d, buf);
    dl_cmd(&d, 0x40); dl_p(&d, 1);
    static const float ry[4] = { -0.5f, -0.2f, 0.25f, 0.5f }, rr[4] = { 0.3f, 0.5f, 0.45f, 0.2f };
    V3 r[4][8];
    for (int k = 0; k < 4; k++)
        for (int i = 0; i < 8; i++) {
            int a = i * 4096 + 2048;
            r[k][i].x = (int)(rr[k] * sinLerp(a)); r[k][i].z = (int)(rr[k] * cosLerp(a)); r[k][i].y = F(ry[k]);
        }
    for (int k = 0; k < 3; k++)
        for (int i = 0; i < 8; i++) {
            int j = (i + 1) & 7;
            dl_quad(&d, r[k][i], r[k][j], r[k + 1][j], r[k + 1][i]);
        }
    V3 *t = r[3];
    dl_quad(&d, t[0], t[1], t[2], t[3]); dl_quad(&d, t[0], t[3], t[4], t[7]); dl_quad(&d, t[4], t[5], t[6], t[7]);
    dl_cmd(&d, 0x41);
    dl_end(&d);
}

// ------------------------------------------------------------------ textures
int tex_floor, tex_wall, tex_crate, tex_swatch;
static u16 tb[64 * 64];
static u16 mkrgb(int r, int g, int b)
{
    r = r < 0 ? 0 : r > 31 ? 31 : r; g = g < 0 ? 0 : g > 31 ? 31 : g; b = b < 0 ? 0 : b > 31 ? 31 : b;
    return RGB15(r, g, b) | BIT(15);
}
static int upload(int size, int s)
{
    int id; glGenTextures(1, &id); glBindTexture(0, id);
    glTexImage2D(0, 0, GL_RGBA, s, s, 0, TEXGEN_TEXCOORD | GL_TEXTURE_WRAP_S | GL_TEXTURE_WRAP_T, tb);
    return id;
}
static const u8 pal[12][3] = { {30,30,31},{31,17,4},{7,10,19},{20,22,25},{8,9,12},{29,6,6},{30,24,8},{6,22,23},{12,26,10},{29,21,16},{18,9,25},{12,29,31} };
static void make_textures(void)
{
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        int e = (x % 32 == 0 || y % 32 == 0) ? -7 : (x % 32 == 1 || y % 32 == 1) ? 3 : 0;
        int n = rand() % 3 - 1, ch = ((x / 32 + y / 32) & 1) * 2;
        tb[y * 64 + x] = mkrgb(25 + e + n - ch, 24 + e + n - ch, 22 + e + n - ch);
    }
    tex_floor = upload(TEXTURE_SIZE_64, 64);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        int r = 28, g = 27, b = 25, n = rand() % 2;
        if (y >= 48) { r = 9; g = 15; b = 23; }
        if (y == 47 || y == 48) { r = g = b = 13; }
        if (x == 0 || (y == 0)) { r -= 9; g -= 9; b -= 8; }
        if (x > 14 && x < 50 && y > 10 && y < 34) {      // fenetre
            r = 9; g = 19 + (34 - y) / 6; b = 25 + (34 - y) / 5;
            if (((x + y) % 23) < 5) { r += 6; g += 5; b += 3; }
            if (x == 15 || x == 49 || y == 11 || y == 33 || x == 32) { r = 30; g = 18; b = 6; }
        }
        tb[y * 64 + x] = mkrgb(r - n, g - n, b - n);
    }
    tex_wall = upload(TEXTURE_SIZE_64, 64);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        int r = 29, g = 18, b = 7, n = rand() % 2, m = x % 32, k = y % 32;
        if (m < 3 || m > 28 || k < 3 || k > 28) { r = 17; g = 19; b = 22; }
        else if (((m + k) % 12) < 5 && k > 20) { r = 7; g = 7; b = 9; }
        if (m == 0 || k == 0) { r = g = b = 9; }
        tb[y * 64 + x] = mkrgb(r - n, g - n, b - n);
    }
    tex_crate = upload(TEXTURE_SIZE_64, 64);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        int c = (y / 16) * 4 + x / 16; if (c > 11) c = 0;
        tb[y * 64 + x] = mkrgb(pal[c][0], pal[c][1], pal[c][2]);
    }
    tex_swatch = upload(TEXTURE_SIZE_64, 64);
}

const Part p_hero[3][20] = {
  { // tank
    {S_TAPER,C_STEEL,B_BODY,0,46,0,34,30,22},{S_BOX,C_GOLD,B_BODY,0,50,-11,18,14,6},{S_BOX,C_DARK,B_BODY,0,29,0,22,8,16},
    {S_ROUND,C_STEEL,B_HEAD,0,66,-1,13,15,14},{S_BOX,C_CYAN,B_HEAD,0,66,-7,9,3,4},
    {S_ROUND,C_GOLD,B_ARML,-23,58,0,17,15,18},{S_BOX,C_DARK,B_ARML,-23,46,0,9,14,10},{S_TAPER,C_STEEL,B_ARML,-23,36,-4,12,14,14},
    {S_ROUND,C_GOLD,B_ARMR,23,58,0,17,15,18},{S_BOX,C_DARK,B_ARMR,23,46,0,9,14,10},{S_TAPER,C_STEEL,B_ARMR,23,36,-4,12,14,14},{S_BOX,C_DARK,B_ARMR,23,34,-18,8,8,24},
    {S_BOX,C_DARK,B_LEGL,-9,22,0,10,14,12},{S_TAPER,C_STEEL,B_LEGL,-9,9,0,14,18,18},{S_BOX,C_DARK,B_LEGR,9,22,0,10,14,12},{S_TAPER,C_STEEL,B_LEGR,9,9,0,14,18,18} },
  { // attaque
    {S_TAPER,C_ORANGE,B_BODY,0,44,0,20,20,13},{S_BOX,C_WHITE,B_BODY,0,46,-6,12,10,4},{S_BOX,C_NAVY,B_BODY,0,31,0,15,8,11},{S_BOX,C_DARK,B_BODY,0,45,9,12,14,6},
    {S_ROUND,C_SKIN,B_HEAD,0,61,0,12,14,13},{S_ROUND,C_PURPLE,B_HEAD,0,64,2,14,12,14},{S_BOX,C_CYAN,B_HEAD,0,61,-6,11,3,3},
    {S_ROUND,C_WHITE,B_ARML,-14,51,0,9,9,10},{S_BOX,C_SKIN,B_ARML,-14,42,-1,6,12,6},{S_BOX,C_DARK,B_ARML,-14,34,-4,7,7,10},
    {S_ROUND,C_WHITE,B_ARMR,14,51,0,9,9,10},{S_BOX,C_SKIN,B_ARMR,14,42,-1,6,12,6},{S_BOX,C_WHITE,B_ARMR,14,35,-10,6,8,22},
    {S_BOX,C_NAVY,B_LEGL,-5,21,0,8,16,9},{S_TAPER,C_WHITE,B_LEGL,-5,7,-1,9,14,12},{S_BOX,C_NAVY,B_LEGR,5,21,0,8,16,9},{S_TAPER,C_WHITE,B_LEGR,5,7,-1,9,14,12} },
  { // soin
    {S_TAPER,C_WHITE,B_BODY,0,44,0,18,20,13},{S_BOX,C_GREEN,B_BODY,0,47,-6,5,12,4},{S_TAPER,C_TEAL,B_BODY,0,28,0,22,14,18},{S_BOX,C_GREEN,B_BODY,-9,50,10,3,26,8},{S_BOX,C_GREEN,B_BODY,9,50,10,3,26,8},
    {S_ROUND,C_SKIN,B_HEAD,0,61,0,12,14,13},{S_ROUND,C_GOLD,B_HEAD,0,65,2,14,11,14},
    {S_BOX,C_WHITE,B_ARML,-13,45,-1,7,18,7},{S_BOX,C_TEAL,B_ARML,-13,34,-3,6,7,8},
    {S_BOX,C_WHITE,B_ARMR,13,45,-1,7,18,7},{S_BOX,C_STEEL,B_ARMR,13,36,-12,4,4,40},{S_ROUND,C_GREEN,B_ARMR,13,36,-32,8,8,8},
    {S_BOX,C_WHITE,B_LEGL,-5,13,0,7,24,8},{S_BOX,C_TEAL,B_LEGL,-5,3,-1,8,6,12},{S_BOX,C_WHITE,B_LEGR,5,13,0,7,24,8},{S_BOX,C_TEAL,B_LEGR,5,3,-1,8,6,12} } };
const Part p_bot[14] = {
    {S_TAPER,C_WHITE,B_BODY,0,44,0,20,18,15},{S_BOX,C_DARK,B_BODY,0,31,0,9,10,8},{S_BOX,C_RED,B_BODY,0,45,-7,8,5,4},
    {S_BOX,C_STEEL,B_HEAD,0,59,0,10,9,12},{S_BOX,C_RED,B_HEAD,0,60,-6,8,3,2},
    {S_BOX,C_STEEL,B_ARML,-14,49,0,8,8,9},{S_BOX,C_DARK,B_ARML,-14,38,-2,5,16,6},
    {S_BOX,C_STEEL,B_ARMR,14,49,0,8,8,9},{S_BOX,C_DARK,B_ARMR,14,38,-8,7,8,24},
    {S_BOX,C_DARK,B_LEGL,-6,20,0,6,14,7},{S_TAPER,C_WHITE,B_LEGL,-6,7,-1,8,14,11},{S_BOX,C_DARK,B_LEGR,6,20,0,6,14,7},{S_TAPER,C_WHITE,B_LEGR,6,7,-1,8,14,11} };


void Models_Init(void)
{
    make_box(shape[S_BOX], 2048);
    make_box(shape[S_TAPER], 1450);
    make_round(shape[S_ROUND]);
    make_textures();
}

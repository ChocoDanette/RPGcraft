// RPGcraft - textures des blocs
//
// Plutot que de dessiner des images, on fabrique les textures au demarrage
// avec un peu de bruit aleatoire et quelques motifs (veines de la pierre,
// lignes des planches, cernes du bois...). Chaque texture fait 16 x 16
// pixels en couleurs directes (format A1RGB5 : 15 bits de couleur + 1 bit
// d'opacite). L'eclairage des faces vient de la couleur des sommets, qui
// est multipliee par la texture.

#include <stdlib.h>

#include <nds.h>
#include <NEMain.h>

#include "textures.h"

static NE_Material *materials[TEX_COUNT];
static uint16_t pixels[TEX_SIZE * TEX_SIZE];

// Petit generateur pseudo-aleatoire deterministe
static uint32_t tex_rng = 1234567;
static int rnd(int n)
{
    tex_rng = tex_rng * 1103515245u + 12345u;
    return (tex_rng >> 16) % n;
}

static int clamp31(int v)
{
    return v < 0 ? 0 : (v > 31 ? 31 : v);
}

// Pose un pixel (r, g, b de 0 a 31), avec une variation de luminosite
static void put(int x, int y, int r, int g, int b, int var)
{
    int d = var ? rnd(2 * var + 1) - var : 0;
    pixels[y * TEX_SIZE + x] = RGB15(clamp31(r + d), clamp31(g + d), clamp31(b + d))
                               | BIT(15); // opaque
}

// Remplit avec une couleur et du bruit
static void fill_noise(int r, int g, int b, int var)
{
    for (int y = 0; y < TEX_SIZE; y++)
        for (int x = 0; x < TEX_SIZE; x++)
            put(x, y, r, g, b, var);
}

static void make_texture(TexId id)
{
    switch (id)
    {
        case TEX_GRASS_TOP:
            fill_noise(9, 21, 6, 3);
            for (int i = 0; i < 20; i++) // brins plus clairs
                put(rnd(16), rnd(16), 13, 25, 8, 1);
            break;

        case TEX_DIRT:
            fill_noise(18, 12, 6, 2);
            for (int i = 0; i < 14; i++) // cailloux
                put(rnd(16), rnd(16), 13, 9, 5, 1);
            break;

        case TEX_GRASS_SIDE:
            fill_noise(18, 12, 6, 2);
            for (int x = 0; x < TEX_SIZE; x++)
            {
                // Bande d'herbe irreguliere en haut
                int h = 3 + rnd(3);
                for (int y = 0; y < h; y++)
                    put(x, y, 9, 21, 6, 2);
            }
            break;

        case TEX_STONE:
            fill_noise(16, 16, 17, 2);
            for (int i = 0; i < 6; i++)
            {
                // Petites fissures
                int x = rnd(16), y = rnd(16), len = 2 + rnd(4);
                for (int k = 0; k < len; k++)
                    put((x + k) % 16, (y + (k / 2)) % 16, 11, 11, 12, 1);
            }
            break;

        case TEX_SAND:
            fill_noise(28, 26, 16, 2);
            break;

        case TEX_WATER:
            fill_noise(5, 12, 27, 1);
            for (int y = 2; y < TEX_SIZE; y += 5) // vaguelettes
            {
                int x0 = rnd(16);
                for (int k = 0; k < 5; k++)
                    put((x0 + k) % 16, y, 10, 18, 30, 0);
            }
            break;

        case TEX_SNOW:
            fill_noise(29, 30, 31, 1);
            break;

        case TEX_WOOD_SIDE:
            // Ecorce : bandes verticales
            for (int x = 0; x < TEX_SIZE; x++)
            {
                int dark = (x % 4 == 0) || rnd(5) == 0;
                for (int y = 0; y < TEX_SIZE; y++)
                    put(x, y, dark ? 10 : 15, dark ? 6 : 9, dark ? 3 : 4, 1);
            }
            break;

        case TEX_WOOD_TOP:
            // Cernes concentriques
            for (int y = 0; y < TEX_SIZE; y++)
            {
                for (int x = 0; x < TEX_SIZE; x++)
                {
                    int dx = 2 * x - 15, dy = 2 * y - 15;
                    int ring = (dx * dx + dy * dy) / 40;
                    if (x == 0 || y == 0 || x == 15 || y == 15)
                        put(x, y, 10, 6, 3, 1); // ecorce au bord
                    else if (ring % 2)
                        put(x, y, 20, 14, 7, 1);
                    else
                        put(x, y, 24, 17, 9, 1);
                }
            }
            break;

        case TEX_LEAVES:
            fill_noise(5, 17, 5, 3);
            for (int i = 0; i < 30; i++) // taches sombres
                put(rnd(16), rnd(16), 2, 10, 2, 1);
            break;

        case TEX_PLANKS:
            // Planches horizontales de 4 pixels avec des joints
            for (int y = 0; y < TEX_SIZE; y++)
            {
                for (int x = 0; x < TEX_SIZE; x++)
                {
                    int joint = (y % 4 == 3) || (x == ((y / 4) * 5 + 3) % 16);
                    if (joint)
                        put(x, y, 15, 10, 5, 0);
                    else
                        put(x, y, 25, 17, 9, 1);
                }
            }
            break;

        case TEX_BUSH:
        case TEX_BUSH_EMPTY:
            // Feuillage plus clair que celui des arbres
            fill_noise(8, 19, 6, 3);
            for (int i = 0; i < 24; i++)
                put(rnd(16), rnd(16), 3, 11, 3, 1);
            if (id == TEX_BUSH)
            {
                // Baies de 2 x 2 pixels, avec un reflet
                static const uint8_t berries[7][2] = {
                    {2, 2}, {8, 1}, {12, 5}, {5, 6}, {1, 11}, {9, 10}, {13, 13},
                };
                for (int i = 0; i < 7; i++)
                {
                    int x = berries[i][0], y = berries[i][1];
                    put(x, y, 31, 14, 16, 0);
                    put(x + 1, y, 29, 3, 7, 0);
                    put(x, y + 1, 29, 3, 7, 0);
                    put(x + 1, y + 1, 21, 1, 5, 0);
                }
            }
            break;

        default:
            fill_noise(31, 0, 31, 0);
            break;
    }
}

void Textures_Init(void)
{
    for (int i = 0; i < TEX_COUNT; i++)
    {
        make_texture(i);
        DC_FlushRange(pixels, sizeof(pixels));

        materials[i] = NE_MaterialCreate();
        NE_MaterialTexLoad(materials[i], NE_A1RGB5, TEX_SIZE, TEX_SIZE,
                           NE_TEXGEN_TEXCOORD | NE_TEXTURE_WRAP_S
                           | NE_TEXTURE_WRAP_T, pixels);
    }
}

TexId Textures_ForFace(BlockType block, bool top)
{
    switch (block)
    {
        case BLOCK_GRASS:  return top ? TEX_GRASS_TOP : TEX_GRASS_SIDE;
        case BLOCK_DIRT:   return TEX_DIRT;
        case BLOCK_STONE:  return TEX_STONE;
        case BLOCK_SAND:   return TEX_SAND;
        case BLOCK_WATER:  return TEX_WATER;
        case BLOCK_SNOW:   return TEX_SNOW;
        case BLOCK_WOOD:   return top ? TEX_WOOD_TOP : TEX_WOOD_SIDE;
        case BLOCK_LEAVES: return TEX_LEAVES;
        case BLOCK_PLANKS: return TEX_PLANKS;
        case BLOCK_BUSH:   return TEX_BUSH;
        case BLOCK_BUSH_EMPTY: return TEX_BUSH_EMPTY;
        default:           return TEX_DIRT;
    }
}

void Textures_Use(TexId id)
{
    if (id >= TEX_COUNT)
    {
        GFX_TEX_FORMAT = 0; // pas de texture
        return;
    }
    NE_MaterialUse(materials[id]);
}

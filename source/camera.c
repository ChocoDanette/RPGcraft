// RPGcraft - camera orbitale
//
// La camera tourne autour d'un point "cible" pose sur le terrain :
//   - Croix directionnelle : deplacer la cible (relatif a l'orientation)
//   - L / R               : tourner autour de la cible
//   - X / B               : incliner (plus ou moins vue de dessus)
//   - A / Y               : zoomer / dezoomer

#include <nds.h>

#include "camera.h"
#include "world.h"

#define PAN_SPEED     floattof32(0.06)
#define ROT_SPEED     degreesToAngle(2)
#define PITCH_SPEED   degreesToAngle(1)
#define ZOOM_SPEED    floattof32(0.08)

#define PITCH_MIN     degreesToAngle(25)
#define PITCH_MAX     degreesToAngle(85)
#define DIST_MIN      floattof32(3.0)
#define DIST_MAX      floattof32(12.0)

// Limites du monde en unites f32 (1 bloc = 0.5 unite)
#define WORLD_HALF_X  (inttof32(WORLD_W / 2) / 2)
#define WORLD_HALF_Z  (inttof32(WORLD_D / 2) / 2)

static int32_t clamp32(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

void Camera_Reset(OrbitCamera *cam)
{
    cam->target_x = 0;
    cam->target_z = 0;
    cam->target_y = inttof32(2) / 2;
    cam->distance = floattof32(6.0);
    cam->yaw = degreesToAngle(30);
    cam->pitch = degreesToAngle(50);
}

void Camera_Init(OrbitCamera *cam)
{
    cam->ne_cam = NE_CameraCreate();
    Camera_Reset(cam);
}

// Hauteur du terrain (f32) sous le point (x, z) donne en f32.
static int32_t terrain_height_at(int32_t x, int32_t z)
{
    // f32 -> indice de bloc : x / 0.5 + W/2
    int bx = (x >> 11) + WORLD_W / 2;
    int bz = (z >> 11) + WORLD_D / 2;
    if (bx > WORLD_W - 1)
        bx = WORLD_W - 1;
    if (bz > WORLD_D - 1)
        bz = WORLD_D - 1;
    return World_GetHeight(bx, bz) * (inttof32(1) / 2);
}

void Camera_Update(OrbitCamera *cam, uint32_t keys)
{
    if (keys & KEY_L)
        cam->yaw -= ROT_SPEED;
    if (keys & KEY_R)
        cam->yaw += ROT_SPEED;

    if (keys & KEY_X)
        cam->pitch += PITCH_SPEED;
    if (keys & KEY_B)
        cam->pitch -= PITCH_SPEED;
    cam->pitch = clamp32(cam->pitch, PITCH_MIN, PITCH_MAX);

    if (keys & KEY_A)
        cam->distance -= ZOOM_SPEED;
    if (keys & KEY_Y)
        cam->distance += ZOOM_SPEED;
    cam->distance = clamp32(cam->distance, DIST_MIN, DIST_MAX);

    // Deplacement de la cible dans le plan horizontal, relatif a la camera.
    int32_t s = sinLerp((s16)cam->yaw);
    int32_t c = cosLerp((s16)cam->yaw);
    int32_t fwd = 0, right = 0;
    if (keys & KEY_UP)
        fwd += PAN_SPEED;
    if (keys & KEY_DOWN)
        fwd -= PAN_SPEED;
    if (keys & KEY_RIGHT)
        right += PAN_SPEED;
    if (keys & KEY_LEFT)
        right -= PAN_SPEED;

    // avant = (-sin, -cos), droite = (cos, -sin)
    cam->target_x += mulf32(-s, fwd) + mulf32(c, right);
    cam->target_z += mulf32(-c, fwd) + mulf32(-s, right);
    cam->target_x = clamp32(cam->target_x, -WORLD_HALF_X, WORLD_HALF_X);
    cam->target_z = clamp32(cam->target_z, -WORLD_HALF_Z, WORLD_HALF_Z);

    // La cible suit doucement la hauteur du terrain.
    int32_t ground = terrain_height_at(cam->target_x, cam->target_z);
    cam->target_y += (ground - cam->target_y) / 8;
}

void Camera_Use(OrbitCamera *cam)
{
    int32_t sy = sinLerp((s16)cam->yaw);
    int32_t cy = cosLerp((s16)cam->yaw);
    int32_t sp = sinLerp((s16)cam->pitch);
    int32_t cp = cosLerp((s16)cam->pitch);

    int32_t horiz = mulf32(cam->distance, cp);
    int32_t eye_x = cam->target_x + mulf32(horiz, sy);
    int32_t eye_y = cam->target_y + mulf32(cam->distance, sp);
    int32_t eye_z = cam->target_z + mulf32(horiz, cy);

    NE_CameraSetI(cam->ne_cam,
                  eye_x, eye_y, eye_z,
                  cam->target_x, cam->target_y, cam->target_z,
                  0, inttof32(1), 0);
    NE_CameraUse(cam->ne_cam);
}

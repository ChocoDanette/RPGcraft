// RPGcraft - camera orbitale
//
// La camera tourne autour d'un point "cible" pose sur le terrain :
//   - Croix directionnelle : deplacer la cible (relatif a l'orientation)
//   - L / R               : tourner autour de la cible
//   - X / B               : incliner (plus ou moins vue de dessus)
//   - A / Y               : zoomer / dezoomer
//
// Unites : f32 (20.12). 1 unite = 4096 = 2 blocs. Le monde va de 0 a
// WORLD_W / 2 unites en X (et pareil en Z).

#include <nds.h>

#include "camera.h"
#include "world.h"

#define PAN_SPEED     floattof32(0.08)
#define ROT_SPEED     degreesToAngle(2)
#define PITCH_SPEED   degreesToAngle(1)
#define ZOOM_SPEED    floattof32(0.08)

#define PITCH_MIN     degreesToAngle(30)
#define PITCH_MAX     degreesToAngle(85)
#define DIST_MIN      floattof32(3.0)
#define DIST_MAX      floattof32(9.0)

// Limites du monde en f32
#define WORLD_MAX_X   BLOCKS_TO_F32(WORLD_W)
#define WORLD_MAX_Z   BLOCKS_TO_F32(WORLD_D)

// Nitro Engine utilise par defaut un champ de vision vertical de 70 degres :
// tan(35 deg) = 0.7002. L'ecran fait 256 x 192 pixels.
#define TAN_HALF_FOV 0.7002f
#define ASPECT       (256.0f / 192.0f)

static int32_t clamp32(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

void Camera_Reset(OrbitCamera *cam)
{
    cam->target_x = WORLD_MAX_X / 2;
    cam->target_z = WORLD_MAX_Z / 2;
    cam->target_y = BLOCKS_TO_F32(SEA_LEVEL);
    cam->distance = floattof32(6.0);
    cam->yaw = degreesToAngle(30);
    cam->pitch = degreesToAngle(55);
}

void Camera_Init(OrbitCamera *cam)
{
    cam->ne_cam = NE_CameraCreate();
    Camera_Reset(cam);
}

// Hauteur du terrain (f32) sous le point (x, z) donne en f32.
static int32_t terrain_height_at(int32_t x, int32_t z)
{
    int bx = x >> 11; // f32 -> blocs (1 bloc = 2048)
    int bz = z >> 11;
    if (bx > WORLD_W - 1)
        bx = WORLD_W - 1;
    if (bz > WORLD_D - 1)
        bz = WORLD_D - 1;
    return World_GetHeight(bx, bz) * 2048;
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
    // Plus on est loin, plus on va vite.
    int32_t speed = mulf32(PAN_SPEED, cam->distance) / 4;
    int32_t s = sinLerp((s16)cam->yaw);
    int32_t c = cosLerp((s16)cam->yaw);
    int32_t fwd = 0, right = 0;
    if (keys & KEY_UP)
        fwd += speed;
    if (keys & KEY_DOWN)
        fwd -= speed;
    if (keys & KEY_RIGHT)
        right += speed;
    if (keys & KEY_LEFT)
        right -= speed;

    // avant = (-sin, -cos), droite = (cos, -sin)
    cam->target_x += mulf32(-s, fwd) + mulf32(c, right);
    cam->target_z += mulf32(-c, fwd) + mulf32(-s, right);
    cam->target_x = clamp32(cam->target_x, 0, WORLD_MAX_X);
    cam->target_z = clamp32(cam->target_z, 0, WORLD_MAX_Z);

    // La cible suit doucement la hauteur du terrain.
    int32_t ground = terrain_height_at(cam->target_x, cam->target_z);
    cam->target_y += (ground - cam->target_y) / 8;
}

static void eye_position(const OrbitCamera *cam, int32_t eye[3])
{
    int32_t sy = sinLerp((s16)cam->yaw);
    int32_t cy = cosLerp((s16)cam->yaw);
    int32_t sp = sinLerp((s16)cam->pitch);
    int32_t cp = cosLerp((s16)cam->pitch);

    int32_t horiz = mulf32(cam->distance, cp);
    eye[0] = cam->target_x + mulf32(horiz, sy);
    eye[1] = cam->target_y + mulf32(cam->distance, sp);
    eye[2] = cam->target_z + mulf32(horiz, cy);
}

// Repere de la camera (avant, droite, haut) et position de l'oeil en blocs
static void camera_basis(const OrbitCamera *cam, float eye[3], float fwd[3],
                         float right[3], float up[3])
{
    float sy = sinLerp((s16)cam->yaw) / 4096.0f;
    float cy = cosLerp((s16)cam->yaw) / 4096.0f;
    float sp = sinLerp((s16)cam->pitch) / 4096.0f;
    float cp = cosLerp((s16)cam->pitch) / 4096.0f;

    fwd[0] = -cp * sy;  fwd[1] = -sp;   fwd[2] = -cp * cy;
    right[0] = cy;      right[1] = 0;   right[2] = -sy;
    up[0] = -sp * sy;   up[1] = cp;     up[2] = -sp * cy;

    int32_t e[3];
    eye_position(cam, e);
    for (int i = 0; i < 3; i++)
        eye[i] = e[i] / 2048.0f; // f32 -> blocs
}

void Camera_GetRay(const OrbitCamera *cam, int px, int py, Ray *ray)
{
    float fwd[3], right[3], up[3];
    camera_basis(cam, ray->o, fwd, right, up);

    float nx = ((px + 0.5f) / 128.0f - 1.0f) * TAN_HALF_FOV * ASPECT;
    float ny = (1.0f - (py + 0.5f) / 96.0f) * TAN_HALF_FOV;

    for (int i = 0; i < 3; i++)
        ray->d[i] = fwd[i] + nx * right[i] + ny * up[i];
}

void Camera_GetView(const OrbitCamera *cam, ViewInfo *view)
{
    camera_basis(cam, view->eye, view->fwd, view->right, view->up);
    // Un peu de marge pour ne pas faire disparaitre un chunk trop tot
    view->tan_x = TAN_HALF_FOV * ASPECT * 1.05f;
    view->tan_y = TAN_HALF_FOV * 1.05f;
    view->focus[0] = cam->target_x / 2048.0f;
    view->focus[1] = cam->target_y / 2048.0f;
    view->focus[2] = cam->target_z / 2048.0f;
}

void Camera_Use(OrbitCamera *cam)
{
    int32_t eye[3];
    eye_position(cam, eye);

    NE_CameraSetI(cam->ne_cam,
                  eye[0], eye[1], eye[2],
                  cam->target_x, cam->target_y, cam->target_z,
                  0, inttof32(1), 0);
    NE_CameraUse(cam->ne_cam);
}

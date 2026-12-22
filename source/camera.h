// RPGcraft - camera orbitale (vue de dessus inclinee)
#ifndef CAMERA_H__
#define CAMERA_H__

#include <stdint.h>
#include <NEMain.h>

#include "world.h"

typedef struct {
    NE_Camera *ne_cam;
    int32_t target_x, target_y, target_z; // point regarde (f32, 20.12)
    int32_t distance;                     // distance au point regarde (f32)
    int yaw;                              // rotation autour de Y (angle libnds)
    int pitch;                            // inclinaison (angle libnds)
} OrbitCamera;

void Camera_Init(OrbitCamera *cam);
void Camera_Reset(OrbitCamera *cam);

// Lit les touches maintenues et deplace la camera.
void Camera_Update(OrbitCamera *cam, uint32_t keys_held);

// Rayon qui passe par le pixel (px, py) de l'ecran 3D (256 x 192).
void Camera_GetRay(const OrbitCamera *cam, int px, int py, Ray *ray);

// Ce que voit la camera (pour n'afficher que les chunks visibles).
void Camera_GetView(const OrbitCamera *cam, ViewInfo *view);

// Active la camera pour le dessin 3D.
void Camera_Use(OrbitCamera *cam);

#endif // CAMERA_H__

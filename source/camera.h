// RPGcraft - camera orbitale (vue de dessus inclinee)
#ifndef CAMERA_H__
#define CAMERA_H__

#include <stdint.h>
#include <NEMain.h>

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

// Active la camera pour le dessin 3D.
void Camera_Use(OrbitCamera *cam);

#endif // CAMERA_H__

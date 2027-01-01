// PVwatch - dessin 3D (ecran du haut)
#ifndef RENDER_H
#define RENDER_H

#include "common.h"

typedef struct { V3 pos; int yaw, pitch; bool first_person; } View;

void Render_Init(void);
void Render_Frame(const View *view);

#endif

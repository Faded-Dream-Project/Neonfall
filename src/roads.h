// ---------------------------------------------------------------------------
// roads.h — street surface, elevated highways, ramps, overpasses.
// ---------------------------------------------------------------------------
#ifndef NF_ROADS_H
#define NF_ROADS_H

#include "camera.h"
#include "world.h"

void roads_draw(const World *w, const CameraState *cam, int screenW, int screenH, f32 time);

#endif // NF_ROADS_H

// ---------------------------------------------------------------------------
// roads.h — street surface, elevated highways, ramps, overpasses.
// ---------------------------------------------------------------------------
#ifndef NF_ROADS_H
#define NF_ROADS_H

#include "camera.h"
#include "world.h"

struct Env;
void roads_draw(const World *w, const CameraState *cam, int screenW, int screenH,
                f32 time, const struct Env *env);

#endif // NF_ROADS_H

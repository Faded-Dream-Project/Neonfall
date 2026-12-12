// ---------------------------------------------------------------------------
// ground.h — the ground cross-section: soil, strata, pipes, tunnels.
//
// Drawn in two passes: ground_draw_back() renders the soil/rock under the
// street BEFORE the buildings (their foundations sink into it), and the
// street itself (sidewalk/curb/asphalt) is drawn by roads.c AFTER the
// buildings so the road always reads as being in front.
// ---------------------------------------------------------------------------
#ifndef NF_GROUND_H
#define NF_GROUND_H

#include "camera.h"
#include "world.h"

struct Env;

// Soil, rock strata, pipe runs, service tunnels with sewer lights —
// everything below the asphalt down to the bottom of the world.
void ground_draw_back(const World *w, const CameraState *cam,
                      int screenW, int screenH, f32 time, const struct Env *env);

#endif // NF_GROUND_H

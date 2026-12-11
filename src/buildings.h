// ---------------------------------------------------------------------------
// buildings.h — the main-layer towers: facades, windows, roofs, neon, logos.
// ---------------------------------------------------------------------------
#ifndef NF_BUILDINGS_H
#define NF_BUILDINGS_H

#include "camera.h"
#include "world.h"

// Draw all main-layer buildings intersecting the camera view.
// `light` is the window/neon emission multiplier (1 = full night lighting).
void buildings_draw(const World *w, const CameraState *cam, int screenW, int screenH,
                    f32 time, f32 light);

#endif // NF_BUILDINGS_H

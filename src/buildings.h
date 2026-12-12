// ---------------------------------------------------------------------------
// buildings.h — the main-layer towers: facades, windows, roofs, neon, logos.
// ---------------------------------------------------------------------------
#ifndef NF_BUILDINGS_H
#define NF_BUILDINGS_H

#include "camera.h"
#include "world.h"
#include "environment.h"

// Draw all main-layer buildings intersecting the camera view.
// Emission (windows/neon) comes from the environment (time of day, blackout).
void buildings_draw(const World *w, const CameraState *cam, int screenW, int screenH,
                    f32 time, const Env *env);

// FOUNDRY only: pipe bridges across the gaps between adjacent refineries.
void buildings_draw_pipes(const World *w, const CameraState *cam,
                          int screenW, int screenH, f32 time);

#endif // NF_BUILDINGS_H

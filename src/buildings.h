// ---------------------------------------------------------------------------
// buildings.h — the main-layer towers: facades, windows, roofs, neon, logos.
// ---------------------------------------------------------------------------
#ifndef NF_BUILDINGS_H
#define NF_BUILDINGS_H

#include "camera.h"
#include "world.h"
#include "environment.h"

// One facade tier (stacked segment). out[] from buildings_tiers() is
// top->bottom: index 0 is the TOPMOST (narrowest) tier, index n-1 the base
// tier, which owns the full footprint width and stands on the ground line.
typedef struct Tier {
    f32 x, y, w, h;
} Tier;

// Shared tier geometry (drawing, the ad layer and the world selftest all go
// through this one function so they can never disagree). maxTiers >= 3.
int buildings_tiers(const Building *b, Tier *out, int maxTiers);

// Facade width at world y: the width of the tier containing y (the building
// narrows toward the top, so upper-facade ads must fit the narrower tier).
f32 buildings_facade_width_at(const Building *b, f32 y);

// Draw all main-layer buildings intersecting the camera view.
// Emission (windows/neon) comes from the environment (time of day, blackout).
void buildings_draw(const World *w, const CameraState *cam, int screenW, int screenH,
                    f32 time, const Env *env);

// FOUNDRY only: pipe bridges across the gaps between adjacent refineries.
void buildings_draw_pipes(const World *w, const CameraState *cam,
                          int screenW, int screenH, f32 time);

#endif // NF_BUILDINGS_H

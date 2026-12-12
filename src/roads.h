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

// --- highway support pillars ------------------------------------------------
// Pillars exist ONLY under the elevated decks: thick concrete columns that
// start at the deck underside and end exactly on the ground line. Draw and
// --selftest-layout share this geometry, so the rule cannot drift.
typedef struct PillarGeom {
    f32 x, y, w, h;        // world-space rect (y = top, y + h = ground line)
    f32 capW, capH;        // capital under the deck
    f32 baseW, baseH;      // plinth at the ground
} PillarGeom;

f32  roads_pillar_x(i32 idx);                 // world x of pillar #idx
// v5: pillars whose deck is far above the visible area fade out (draw and
// --selftest-layout share this rule so no pillar crosses the bare sky)
f32  roads_pillar_deck_alpha(f32 deckY, f32 visTop);
void roads_pillar_geom(i32 idx, f32 deckY, f32 deckThick, PillarGeom *out);
i32  roads_pillar_first(f32 x0);              // first index with x >= x0

// street lamps: short posts along the sidewalk (draw + test share these)
f32  roads_lamp_x(i32 idx);                   // world x of lamp #idx
#define NF_LAMP_HEIGHT  60.0f                  // world px above the street
#endif // NF_ROADS_H

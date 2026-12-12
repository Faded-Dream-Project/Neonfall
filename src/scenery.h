// ---------------------------------------------------------------------------
// scenery.h — data-driven sceneries: five dramatically different worlds over
// the same seed-deterministic city layout.
//
// A scenery changes the sky parameters (see sky.h), the building style and
// palette, the ground treatment, ambient FX, vehicle palette and the ad
// panel style — all at DRAW time, so switching is instant and the world
// layout stays deterministic from the seed. Time of day, weather and season
// keep working in every scenery.
//
// The active scenery is a module singleton (like the stats counters): set
// from main / the HUD buttons / the 1-5 keys, read by every renderer via
// scenery_active().
// ---------------------------------------------------------------------------
#ifndef NF_SCENERY_H
#define NF_SCENERY_H

#include "util.h"
#include "sky.h"

#define NF_SCENERY_COUNT 5

// building style flavors (draw-time details in buildings.c)
enum {
    SC_BUILDING_CLASSIC = 0,   // NEON MEGACITY: current v3 look
    SC_BUILDING_GLASS,          // ORBITAL: clean white/teal, band windows
    SC_BUILDING_RUSTY,          // FOUNDRY: pipes, flares, rust palette
    SC_BUILDING_ICE,            // CRYO: spires, snow caps, glass domes
    SC_BUILDING_WATERLINE,      // HARBOR: waterline stains, blue-grey
};

typedef struct SceneryDef {
    const char *name;          // HUD label
    const char *id;            // screenshot file-name id
    u8 buildingStyle;          // SC_BUILDING_*
    bool water;                // street level is water (harbor)
    bool ice;                  // street level is frozen (cryo)
    bool embers;               // ambient ember particles (foundry)
    f32 baseSnow;              // ambient snowfall even in clear weather

    // palette lerps applied at draw time (t, amount)
    Color facadeTint;  f32 facadeLerp;
    Color windowTint;            // .a != 0 overrides the district tint
    Color groundTint;  f32 groundLerp;
    Color roadTint;    f32 roadLerp;
    Color carTint;     f32 carLerp;
    Color adTint;      f32 adLerp;

    SkyParams sky;              // the whole sky config
} SceneryDef;

// Build the tables and activate scenery 0 (needs the seed for the skies).
void scenery_init(u64 seed);

// Switch the active scenery (also retargets the sky cache).
void scenery_set(int idx);

int scenery_current(void);
const SceneryDef *scenery_active(void);

// convenience palette helpers used by the renderers
Color scenery_remap_facade(Color base);
Color scenery_remap_ground(Color base);
Color scenery_remap_road(Color base);
Color scenery_remap_car(Color base);
Color scenery_remap_ad(Color base);

#endif // NF_SCENERY_H

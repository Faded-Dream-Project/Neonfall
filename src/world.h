// ---------------------------------------------------------------------------
// world.h — the generated city: districts, buildings, parallax layers.
// ---------------------------------------------------------------------------
#ifndef NF_WORLD_H_
#define NF_WORLD_H_

#include "corps.h"
#include "util.h"

// ---------------------------------------------------------------------------
// Districts: horizontal strips of the world. Each owns a corporation, a
// palette and architecture style parameters.
typedef struct District {
    u8 corpIndex;               // owning corporation
    char name[NF_STRING_MAX];
    f32 x0, x1;                 // world-x range
    // palette
    Color neonA, neonB;         // district neon accents (corp-tinted)
    Color facade[3];            // building facade tones (dark)
    Color windowTint;           // lit window color
    f32 windowDensity;          // 0.2 .. 0.6 lit fraction at night
    f32 towerChance;            // skyline height character multiplier
    u8 style;                   // architecture style flavor (0..3)
    f32 plazaChance;            // chance of a plaza gap between buildings
    u32 billboardSeed;          // seeds billboard placement variety (M5)
} District;

// ---------------------------------------------------------------------------
// Buildings: main street layer, sorted by x. Deterministic per-building
// details hang off `seed`.
typedef struct Building {
    f32 x, y, w, h;             // y = top
    u8 district;                // owning district index
    u32 seed;                   // stable detail seed (windows, roofs, tiers)
    bool isMega;                // megatower (3 tiers, big logo)
    bool hasNeon;               // neon edge strips
    u8 neonColorIdx;            // 0 = neonA, 1 = neonB
    bool logoSide;              // corp logo on the facade
    u8 tiers;                   // extra setback tiers (0..2)
    u8 roofKind;                // rooftop detail variant
    u8 shape;                   // BSHAPE_* — the scenery's skyline flavor
    i16 billboardIdx;           // billboard slot (filled by M5, -1 = none)
} Building;

// ---------------------------------------------------------------------------
// Parallax silhouette layers (skyline / distant / mid). Each layer is a list
// of simple towers in the layer's own coordinate space (it scrolls at its
// parallax rate). Items are sorted by x for binary-search culling.
typedef struct SilItem {
    f32 x, y, w, h;             // y = top of the shape
    u8 kind;                    // 0 block, 1 tower, 2 mega, 3 spire
    u8 corpTint;                // subtle corp tint index, 255 = none
    u32 seed;                   // stable detail seed (windows, beacons)
} SilItem;

typedef struct SilLayer {
    SilItem *items;
    int count;
    f32 parallax;               // scroll rate
    f32 baseY;                  // layer-space y of the ground line
} SilLayer;

// ---------------------------------------------------------------------------
// Road network. Generated FIRST; buildings are placed only in the free space
// left by it (see world.c). The street strip spans the whole world; elevated
// decks ride in front of the buildings (roads are drawn after them), but
// street-level ramp landing pads are ground the buildings must keep clear.
typedef struct Ramp {
    f32 bx;                     // anchor x (district boundary)
    f32 yTop, yBot;             // deck heights it connects
    bool toStreet;              // true if it lands at street level
} Ramp;

typedef struct RoadNet {
    // full-width street strip: (0, NF_Y_STREET, NF_WORLD_W, NF_STREET_THICK)
    Ramp ramps[NF_DISTRICT_COUNT];      // one per district boundary
    int rampCount;
    Rectangle pads[NF_DISTRICT_COUNT];  // street-level landing x-ranges
    int padCount;
} RoadNet;

// ---------------------------------------------------------------------------
// The whole world. All arrays are allocated once at generation and freed in
// world_free(); nothing is allocated per frame.
typedef struct World {
    u64 seed;
    District districts[NF_DISTRICT_COUNT];
    int districtCount;

    RoadNet roads;              // generated before the buildings

    Building *buildings;        // main street layer, sorted by x
    int buildingCount;

    SilLayer skyline, distant, mid;

    // building-free gaps (plazas): recorded so ground-standing ad kiosks
    // know where the street has no facades to carry signs
    Rectangle plazas[8];
    int plazaCount;
} World;

void world_generate(World *w, u64 seed);          // scenery 0 (NEON MEGACITY)
void world_generate_ex(World *w, u64 seed, int sceneryIdx);  // per-scenery layout
void world_free(World *w);

// district index containing world-x (last district owns the tail)
int world_district_at(const World *w, f32 x);

#endif // NF_WORLD_H_

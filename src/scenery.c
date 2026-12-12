// ---------------------------------------------------------------------------
// scenery.c — the five sceneries. Tables are runtime-initialized (nested
// Color initializers trip -Wmissing-braces). The sky params of each scenery
// are described in sky.h; palette remaps are applied by the individual
// renderers through the scenery_remap_* helpers.
// ---------------------------------------------------------------------------
#include "scenery.h"
#include "environment.h"   // (void) — keeps env types visible for readers

#include <string.h>

static SceneryDef SCENERIES[NF_SCENERY_COUNT];
static int s_current = 0;

// sky helper: each scenery fills its SkyParams from a small blueprint
static void fill_sky(SkyParams *p, int sceneryId, u64 seed, bool hasPlanet,
                     Color planetCol, Color planetDeep, Color ringCol,
                     f32 planetU, f32 planetV, f32 planetR,
                     Color nebA, Color nebB, bool ringArcs, Color arcCol,
                     Color aurora, int mega, Color megaCol,
                     int searchlights, Color searchCol, int stars,
                     Color laneCol,
                     // v4 Phase C showpiece layers
                     int auroraRibbons, bool auroraFullSky,
                     int clouds, Color cloudCol,
                     bool shafts, int shootingStars, int ships, Color shipCol,
                     f32 glowScale) {
    memset(p, 0, sizeof(*p));
    p->sceneryId = sceneryId;
    p->seed = seed;
    p->hasPlanet = hasPlanet;
    p->planetU = planetU; p->planetV = planetV; p->planetR = planetR;
    p->planetCol = planetCol; p->planetDeep = planetDeep; p->ringCol = ringCol;
    p->nebulaA = nebA; p->nebulaB = nebB;
    p->ringArcs = ringArcs; p->arcCol = arcCol;
    p->auroraCol = aurora;
    p->megaStyle = mega; p->megaCol = megaCol;
    p->searchlights = searchlights; p->searchCol = searchCol;
    p->starCount = stars;
    p->skyLaneCol = laneCol;
    p->auroraRibbons = auroraRibbons;
    p->auroraFullSky = auroraFullSky;
    p->cloudCount = clouds;
    p->cloudCol = cloudCol;
    p->lightShafts = shafts;
    p->shootingStars = shootingStars;
    p->ships = ships;
    p->shipCol = shipCol;
    p->glowScale = glowScale;
}

void scenery_init(u64 seed) {
    SceneryDef *d;

    // --- 1. NEON MEGACITY: the v3 baseline ---------------------------------
    d = &SCENERIES[0];
    memset(d, 0, sizeof(*d));
    d->name = "NEON MEGACITY";
    d->id = "megacity";
    d->buildingStyle = SC_BUILDING_CLASSIC;
    d->facadeTint = (Color){ 20, 14, 40, 255 };  d->facadeLerp = 0.0f;
    d->windowTint = (Color){ 0, 0, 0, 0 };        // keep district tints
    d->groundTint = (Color){ 44, 36, 32, 255 };   d->groundLerp = 0.0f;
    d->roadTint = (Color){ 21, 20, 28, 255 };     d->roadLerp = 0.0f;
    d->carTint = (Color){ 30, 30, 45, 255 };      d->carLerp = 0.0f;
    d->adTint = (Color){ 8, 9, 16, 255 };         d->adLerp = 0.0f;
    fill_sky(&d->sky, 0, seed, false,
             (Color){ 235, 238, 250, 255 }, (Color){ 148, 156, 178, 255 },
             (Color){ 150, 170, 210, 255 },
             0.72f, 0.15f, 46.0f,
             (Color){ 96, 30, 92, 255 }, (Color){ 24, 66, 120, 255 },
             true, (Color){ 120, 140, 190, 255 },
             (Color){ 70, 240, 200, 255 },
             1, (Color){ 24, 28, 44, 255 },          // space elevator
             3, (Color){ 140, 220, 255, 255 }, 240,
             (Color){ 150, 220, 255, 255 },
             3, false,                               // aurora: subtle ribbons
             4, (Color){ 60, 44, 92, 255 },          // clouds (magenta-lit)
             false, 2, 2, (Color){ 30, 34, 52, 255 }, 1.0f);

    // --- 2. ORBITAL SKY CITY: giant ringed planet, clean white/teal --------
    d = &SCENERIES[1];
    memset(d, 0, sizeof(*d));
    d->name = "ORBITAL SKY CITY";
    d->id = "orbital";
    d->buildingStyle = SC_BUILDING_GLASS;
    d->facadeTint = (Color){ 205, 220, 228, 255 }; d->facadeLerp = 0.62f;
    d->windowTint = (Color){ 140, 240, 235, 255 };
    d->groundTint = (Color){ 120, 132, 145, 255 }; d->groundLerp = 0.45f;
    d->roadTint = (Color){ 90, 104, 116, 255 };    d->roadLerp = 0.40f;
    d->carTint = (Color){ 180, 235, 235, 255 };    d->carLerp = 0.45f;
    d->adTint = (Color){ 160, 240, 240, 255 };     d->adLerp = 0.30f;
    fill_sky(&d->sky, 1, seed, true,
             (Color){ 214, 178, 140, 255 }, (Color){ 120, 82, 66, 255 },
             (Color){ 210, 226, 232, 255 },
             0.60f, 0.28f, 150.0f,                 // HUGE: a third of the sky
             (Color){ 40, 70, 120, 255 }, (Color){ 150, 200, 220, 255 },
             true, (Color){ 200, 220, 240, 255 },
             (Color){ 160, 230, 255, 255 },
             3, (Color){ 60, 70, 90, 255 },          // skybridges
             2, (Color){ 190, 235, 255, 255 }, 300,
             (Color){ 220, 250, 255, 255 },
             2, false,                               // faint teal ribbons
             5, (Color){ 170, 190, 208, 255 },       // clean white clouds
             true, 3, 5, (Color){ 70, 90, 110, 255 }, 1.4f);  // shafts + ships

    // --- 3. TOXIC FOUNDRY: smokestacks, flare stacks, orange-red sky -------
    d = &SCENERIES[2];
    memset(d, 0, sizeof(*d));
    d->name = "TOXIC FOUNDRY";
    d->id = "foundry";
    d->buildingStyle = SC_BUILDING_RUSTY;
    d->embers = true;
    d->baseSnow = 0.28f;   // the ember particle pool (drawn as rising embers)
    d->facadeTint = (Color){ 92, 54, 30, 255 };    d->facadeLerp = 0.55f;
    d->windowTint = (Color){ 255, 170, 60, 255 };
    d->groundTint = (Color){ 70, 42, 26, 255 };   d->groundLerp = 0.55f;
    d->roadTint = (Color){ 60, 36, 20, 255 };     d->roadLerp = 0.50f;
    d->carTint = (Color){ 170, 100, 40, 255 };    d->carLerp = 0.40f;
    d->adTint = (Color){ 255, 120, 40, 255 };    d->adLerp = 0.35f;
    fill_sky(&d->sky, 2, seed, true,
             (Color){ 250, 150, 60, 255 }, (Color){ 120, 40, 20, 255 },
             (Color){ 200, 90, 40, 255 },
             0.30f, 0.34f, 130.0f,                // huge dim low sun
             (Color){ 120, 50, 18, 255 }, (Color){ 40, 20, 10, 255 },
             false, (Color){ 0, 0, 0, 0 },
             (Color){ 255, 120, 40, 255 },
             2, (Color){ 40, 22, 14, 255 },          // arcology domes
             0, (Color){ 0, 0, 0, 0 }, 60,
             (Color){ 255, 190, 90, 255 },
             0, false,                               // no aurora in the smog
             7, (Color){ 96, 52, 28, 255 },          // heavy smog banks
             true, 1, 2, (Color){ 58, 34, 20, 255 }, 1.5f);  // sun shafts

    // --- 4. CRYO ARCOLOGY: glass domes, ice spires, vivid aurora -----------
    d = &SCENERIES[3];
    memset(d, 0, sizeof(*d));
    d->name = "CRYO ARCOLOGY";
    d->id = "cryo";
    d->buildingStyle = SC_BUILDING_ICE;
    d->ice = true;
    d->baseSnow = 0.30f;                          // always lightly snowing
    d->facadeTint = (Color){ 190, 215, 235, 255 }; d->facadeLerp = 0.58f;
    d->windowTint = (Color){ 150, 220, 255, 255 };
    d->groundTint = (Color){ 150, 175, 205, 255 }; d->groundLerp = 0.55f;
    d->roadTint = (Color){ 170, 195, 220, 255 };  d->roadLerp = 0.50f;
    d->carTint = (Color){ 210, 235, 255, 255 };   d->carLerp = 0.40f;
    d->adTint = (Color){ 150, 230, 255, 255 };    d->adLerp = 0.35f;
    fill_sky(&d->sky, 3, seed, false,
             (Color){ 230, 240, 255, 255 }, (Color){ 130, 160, 200, 255 },
             (Color){ 180, 210, 235, 255 },
             0.78f, 0.13f, 56.0f,
             (Color){ 14, 38, 92, 255 }, (Color){ 60, 130, 180, 255 },
             true, (Color){ 150, 200, 240, 255 },
             (Color){ 90, 255, 210, 255 },
             2, (Color){ 90, 105, 130, 255 },       // arcology domes
             2, (Color){ 200, 240, 255, 255 }, 260,
             (Color){ 210, 240, 255, 255 },
             8, true,                               // THE aurora sky
             2, (Color){ 120, 150, 185, 255 },      // thin icy wisps
             false, 3, 0, (Color){ 0, 0, 0, 0 }, 1.2f);

    // --- 5. SUNKEN HARBOR: flooded coast, water at street level -------------
    d = &SCENERIES[4];
    memset(d, 0, sizeof(*d));
    d->name = "SUNKEN HARBOR";
    d->id = "harbor";
    d->buildingStyle = SC_BUILDING_WATERLINE;
    d->water = true;
    d->facadeTint = (Color){ 46, 60, 84, 255 };    d->facadeLerp = 0.50f;
    d->windowTint = (Color){ 120, 230, 210, 255 };
    d->groundTint = (Color){ 18, 34, 48, 255 };   d->groundLerp = 0.60f;
    d->roadTint = (Color){ 16, 40, 58, 255 };     d->roadLerp = 0.55f;
    d->carTint = (Color){ 90, 160, 180, 255 };    d->carLerp = 0.35f;
    d->adTint = (Color){ 80, 230, 210, 255 };     d->adLerp = 0.30f;
    fill_sky(&d->sky, 4, seed, false,
             (Color){ 225, 222, 235, 255 }, (Color){ 110, 100, 130, 255 },
             (Color){ 140, 140, 170, 255 },
             0.26f, 0.17f, 40.0f,
             (Color){ 70, 30, 90, 255 }, (Color){ 22, 22, 44, 255 },
             false, (Color){ 0, 0, 0, 0 },
             (Color){ 90, 200, 220, 255 },
             1, (Color){ 30, 36, 52, 255 },          // space elevator
             4, (Color){ 240, 245, 255, 255 },      // lighthouse beams
             90,
             (Color){ 120, 230, 210, 255 },
             2, false,                               // faint storm ribbons
             8, (Color){ 70, 66, 88, 255 },          // heavy storm clouds
             false, 3, 3, (Color){ 44, 48, 62, 255 }, 0.9f);  // sea ships

    s_current = 0;
    sky_set_params(&SCENERIES[0].sky);
}

void scenery_set(int idx) {
    if (idx < 0 || idx >= NF_SCENERY_COUNT) return;
    if (idx == s_current && SCENERIES[0].name != NULL) return;
    s_current = idx;
    sky_set_params(&SCENERIES[idx].sky);
}

int scenery_current(void) { return s_current; }

const SceneryDef *scenery_active(void) {
    return &SCENERIES[s_current];
}

// ---------------------------------------------------------------------------
// palette remaps
static Color lerpTint(Color base, Color tint, f32 amount) {
    if (amount <= 0.001f) return base;
    return nf_lerp_color(base, tint, amount);
}

Color scenery_remap_facade(Color base) {
    const SceneryDef *d = &SCENERIES[s_current];
    return lerpTint(base, d->facadeTint, d->facadeLerp);
}

Color scenery_remap_ground(Color base) {
    const SceneryDef *d = &SCENERIES[s_current];
    return lerpTint(base, d->groundTint, d->groundLerp);
}

Color scenery_remap_road(Color base) {
    const SceneryDef *d = &SCENERIES[s_current];
    return lerpTint(base, d->roadTint, d->roadLerp);
}

Color scenery_remap_car(Color base) {
    const SceneryDef *d = &SCENERIES[s_current];
    return lerpTint(base, d->carTint, d->carLerp);
}

Color scenery_remap_ad(Color base) {
    const SceneryDef *d = &SCENERIES[s_current];
    return lerpTint(base, d->adTint, d->adLerp);
}

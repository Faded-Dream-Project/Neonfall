// ---------------------------------------------------------------------------
// sky.h — the layered science-fiction sky.
//
// The sky is split into a STATIC part (stars, value-noise nebula clouds,
// orbital ring arcs) baked once into a RenderTexture cache and re-blitted
// every frame with a day/night tint, and a LIVE part (gradient from the
// environment tables, the celestial body, satellites, comet streaks, aurora
// ribbons, rotating searchlights, horizon megastructures and the glowing
// sky-lane traffic) drawn per frame with only a few hundred primitives.
// The cache is only rebuilt when the sky parameters change (scenery/seed).
// ---------------------------------------------------------------------------
#ifndef NF_SKY_H
#define NF_SKY_H

#include "util.h"
#include "camera.h"

struct Env;

typedef struct SkyParams {
    int sceneryId;          // cache key: which scenery owns this sky
    u64 seed;                // cache key: deterministic content
    bool hasPlanet;          // ringed planet instead of the moon
    f32 planetU, planetV;    // anchor (0..1 of the sky area)
    f32 planetR;             // radius at a 1080p reference
    Color planetCol, planetDeep, ringCol;
    Color nebulaA, nebulaB;  // nebula band colors
    bool ringArcs;           // orbital ring arcs across the sky
    Color arcCol;
    Color auroraCol;
    int megaStyle;           // 0 none, 1 space elevator, 2 arcology domes,
                             // 3 skybridges
    Color megaCol;
    int searchlights;        // rotating beams behind the city
    Color searchCol;
    int starCount;
    Color skyLaneCol;        // glowing sky-lane traffic

    // --- v4 Phase C: showpiece sky layers ---
    int auroraRibbons;       // 0..8 (CRYO: 8, whole-sky coverage)
    bool auroraFullSky;      // ribbons reach down to the skyline
    int cloudCount;          // drifting lit-edge cloud banks (0..8)
    Color cloudCol;          // cloud body; the edge is lit by the sky
    bool lightShafts;        // god rays from the celestial body
    int shootingStars;       // streaks per ~30s window
    int ships;               // distant silhouettes drifting (0..6)
    Color shipCol;
    f32 glowScale;           // celestial glow halo multiplier
} SkyParams;

// The default (NEON MEGACITY) look, seeded.
void sky_params_default(SkyParams *out, u64 seed);

// (Re)build the static cache if the parameters changed. Cheap when called
// with unchanged params.
void sky_set_params(const SkyParams *p);

// Draw the full sky for this frame (gradient + cache + live elements).
void sky_draw(const struct Env *env, const CameraState *cam,
              int screenW, int screenH, f32 time);

// Screen rect of the celestial body (planet/moon disc + a little margin),
// for the ad keep-out rule (ads never sit over the planet). Returns false
// if the sky has no parameters yet.
bool sky_celestial_rect(const CameraState *cam, int screenW, int screenH,
                        Rectangle *out);

// Free the cache. Call at shutdown.
void sky_shutdown(void);

#endif // NF_SKY_H

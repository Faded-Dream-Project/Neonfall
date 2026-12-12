// ---------------------------------------------------------------------------
// billboards.h — big readable ads: LED walls, rooftop mega-signs, vertical
// banners, street-level neon shop signs, floating holo-ads, ad blimps.
// ---------------------------------------------------------------------------
#ifndef NF_BILLBOARDS_H
#define NF_BILLBOARDS_H

#include "camera.h"
#include "world.h"

typedef enum {
    BB_LED = 0,      // big scrolling LED text wall
    BB_PRICE,        // "commercial": price countdown + logo
    BB_STARS,        // "commercial": bouncing icon + star rating
    BB_MORPH,        // "commercial": logo morph cycle
    BB_GLITCH,       // glitching logo slices
    BB_BROKEN,       // sign with dropped/flickering letters
    BB_BANNER,       // vertical neon banner on a facade edge
    BB_STREET,       // street-level neon shop sign
    BB_ROOFTOP,      // mega sign standing on the roofline
    BB_HOLO,         // floating hologram ad
    BB_NEWS,         // huge in-world screen showing the ticker headline
    BB_LAMP,         // small neon flag hanging from a street lamp
    BB_KIND_COUNT,
} BillboardKind;

typedef struct Billboard {
    i16 buildingIdx;
    f32 x, y, w, h;                // world rect on the facade / above roof
    u8 kind;
    u8 corp;
    u32 seed;
    char text[NF_STRING_MAX];      // ad line (empty for logo kinds)
} Billboard;

// one ad blimp drifting through the sky (updated each frame, wraps)
typedef struct Blimp {
    f32 x, y;                      // world position
    f32 speed;                     // world px/s
    u8 corp;
    u32 seed;
    char text[NF_STRING_MAX];
} Blimp;

typedef struct Billboards {
    Billboard *items;
    int count;
    int cap;
    int newsA, newsB;              // indices of the 2 in-world news screens
    // shared ticker state (HUD reads this too)
    char headline[160];
    f32 headlineT;                 // seconds since last rotation
    Rng rng;                        // headline stream
    Blimp blimps[3];
    int blimpCount;
} Billboards;

Billboards *billboards_create(World *w, u64 seed);
void billboards_destroy(Billboards *b);
void billboards_update(Billboards *b, const CameraState *cam,
                       int screenW, int screenH, f32 dt);
struct Env;
void billboards_draw(const Billboards *b, const World *w, const CameraState *cam,
                     int screenW, int screenH, f32 time, const struct Env *env);
// sky-level ads (blimps) — drawn between the far layers and the buildings
void blimps_draw(const Billboards *b, const CameraState *cam,
                 int screenW, int screenH, f32 time, const struct Env *env);

#endif // NF_BILLBOARDS_H

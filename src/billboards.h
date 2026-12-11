// ---------------------------------------------------------------------------
// billboards.h — animated billboards on building facades + the news ticker.
// ---------------------------------------------------------------------------
#ifndef NF_BILLBOARDS_H
#define NF_BILLBOARDS_H

#include "camera.h"
#include "world.h"

typedef enum {
    BB_SCROLL = 0,   // scrolling ad text
    BB_LOGO,         // pulsing corp logo
    BB_BARS,         // cycling color bars
    BB_GLITCH,       // glitching logo slices
    BB_BROKEN,       // sign with dropped/flickering letters
    BB_HOLO,         // floating holo-diamond ad
    BB_NEWS,         // huge in-world screen showing the ticker headline
    BB_KIND_COUNT,
} BillboardKind;

typedef struct Billboard {
    i16 buildingIdx;
    f32 x, y, w, h;                // world rect on the facade
    u8 kind;
    u8 corp;
    u32 seed;
    char text[NF_STRING_MAX];      // ad line (empty for logo kinds)
} Billboard;

typedef struct Billboards {
    Billboard *items;
    int count;
    int newsA, newsB;              // indices of the 2 in-world news screens

    // shared ticker state (HUD reads this too)
    char headline[160];
    f32 headlineT;                 // seconds since last rotation
    Rng rng;                        // headline stream
} Billboards;

Billboards *billboards_create(World *w, u64 seed);
void billboards_destroy(Billboards *b);

void billboards_update(Billboards *b, const CameraState *cam,
                       int screenW, int screenH, f32 dt);
struct Env;
void billboards_draw(const Billboards *b, const World *w, const CameraState *cam,
                     int screenW, int screenH, f32 time, const struct Env *env);

#endif // NF_BILLBOARDS_H

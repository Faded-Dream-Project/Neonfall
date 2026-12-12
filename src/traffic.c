// ---------------------------------------------------------------------------
// traffic.c — vehicles on the street, two highway levels and the hover lane.
//
// Simple lane following: cars are pooled slots; each frame only slots near
// the camera are active. A slot is (re)spawned when its lane has space ahead
// of the camera edge; cars follow the car in front (match speed when close,
// hard clamp when bumper-to-bumper). No allocations per frame.
// ---------------------------------------------------------------------------
#include "traffic.h"
#include "scenery.h"
#include "environment.h"
#include "stats.h"

#include "raylib.h"
#include <stdlib.h>

typedef struct Car {
    bool active;
    u8 level;        // 0 street, 1 highway-mid, 2 highway-top, 3 hover
    u8 lane;         // index within level
    f32 x;           // world x (front-center)
    f32 speed;       // world px/s
    f32 targetSpeed;
    u8 type;         // 0 sedan, 1 sports, 2 truck, 3 bus, (hover: 4 pod)
    Color body;
    f32 bob;         // hover-car bob phase
} Car;

struct Traffic {
    Car cars[NF_CARS_MAX];
};

// level geometry: baseline y, lanes per direction, lane offset, speed band
typedef struct LevelDef {
    f32 y;           // top of the first lane
    f32 laneH;       // lane height
    int lanes;       // total lanes (both directions)
    f32 speedMin, speedMax;
} LevelDef;

static const LevelDef LEVELS[4] = {
    { NF_ASPHALT_Y + 4.0f,   25.0f, 4,  120.0f, 260.0f },  // street
    { NF_Y_HIGHWAY_MID + 8.0f, 14.0f, 4, 240.0f, 520.0f }, // highway mid
    { NF_Y_HIGHWAY_TOP + 7.0f, 13.0f, 4, 300.0f, 640.0f }, // highway top
    { NF_Y_SKYLANE_HOVER + 40.0f, 34.0f, 3, 180.0f, 420.0f }, // hover
};

static const struct { f32 len, hgt, hOff; } CARTYPE[5] = {
    { 26, 11, 3 },  // sedan
    { 24, 9, 2 },   // sports
    { 46, 15, 5 },  // truck
    { 62, 15, 5 },  // bus
    { 30, 13, 6 },  // hover pod
};

static f32 car_len(const Car *c) { return CARTYPE[c->type].len; }

static void spawn_car(Traffic *t, int slot, u32 hash, f32 x, f32 camY) {
    Car *c = &t->cars[slot];
    c->active = true;
    // level 3 = hover for a fixed share of slots; otherwise spread by hash
    c->level = (u8)((hash % 100) < 15 ? 3 : (hash >> 8) % 3);
    (void)camY;
    c->lane = (u8)((hash >> 4) % (u32)LEVELS[c->level].lanes);
    c->x = x;
    c->targetSpeed = LEVELS[c->level].speedMin +
        (f32)((hash >> 12) & 255) / 255.0f * (LEVELS[c->level].speedMax - LEVELS[c->level].speedMin);
    c->speed = c->targetSpeed;
    c->type = (u8)((hash >> 20) % (c->level == 3 ? 4u : 4u)); // 0..3, hover draws pods
    if (c->level == 3) c->type = 4;
    u32 ch = (hash >> 3) & 7;
    static const Color BODIES[8] = {
        { 200, 205, 215, 255 }, { 40, 44, 58, 255 }, { 90, 30, 40, 255 },
        { 30, 60, 90, 255 }, { 60, 70, 80, 255 }, { 150, 150, 160, 255 },
        { 90, 100, 120, 255 }, { 120, 90, 40, 255 },
    };
    c->body = BODIES[ch];
    c->bob = (f32)((hash >> 7) & 63) * 0.1f;
}

Traffic *traffic_create(void) { return calloc(1, sizeof(Traffic)); }
void traffic_destroy(Traffic *t) { free(t); }

// direction of a lane: lower half travels +x, upper half -x
static int lane_dir(const LevelDef *l, int lane) {
    return lane < l->lanes / 2 ? 1 : -1;
}

static f32 lane_y(const LevelDef *l, int lane) { return l->y + lane * l->laneH; }

void traffic_update(Traffic *t, const World *w, const CameraState *cam,
                    int screenW, int screenH, f32 dt) {
    (void)w;
    f32 margin = NF_CAR_SPAWN_MARGIN;
    WorldRect vis = cam_visible_rect(cam, NF_PARALLAX_MAIN, screenW, screenH);
    f32 xMin = vis.x - margin, xMax = vis.x + vis.w + margin;

    for (int i = 0; i < NF_CARS_MAX; i++) {
        Car *c = &t->cars[i];
        if (!c->active) continue;
        const LevelDef *l = &LEVELS[c->level];
        // despawn when far outside the interest window
        if (c->x < xMin - 200.0f || c->x > xMax + 200.0f) { c->active = false; continue; }

        // follow the car in front in the same lane+level
        f32 gap = 1e9f;
        f32 aheadSpeed = c->targetSpeed;
        for (int j = 0; j < NF_CARS_MAX; j++) {
            const Car *o = &t->cars[j];
            if (j == i || !o->active || o->level != c->level || o->lane != c->lane) continue;
            int dir = lane_dir(l, c->lane);
            f32 d = (o->x - c->x) * dir;
            if (d > 0.0f && d < gap) { gap = d; aheadSpeed = o->speed; }
        }
        f32 len = car_len(c);
        if (gap < len + NF_CAR_MIN_GAP * 3.0f && gap < 1e8f) {
            c->speed = nf_minf(c->speed, aheadSpeed);
        }
        if (gap < len + NF_CAR_MIN_GAP) {
            c->speed = nf_minf(c->speed, aheadSpeed * 0.5f);
        } else {
            c->speed = nf_approach(c->speed, c->targetSpeed, 1.2f, dt);
        }
        c->x += lane_dir(l, c->lane) * c->speed * dt;
        if (c->x < -400.0f) c->x += NF_WORLD_W + 800.0f;
        if (c->x > NF_WORLD_W + 400.0f) c->x -= NF_WORLD_W + 800.0f;
    }

    // keep density: respawn inactive slots at the window edges
    for (int i = 0; i < NF_CARS_MAX; i++) {
        Car *c = &t->cars[i];
        if (c->active) continue;
        u32 hash = nf_hash_u32((u32)i * 2654435761u + (u32)(c->x * 0.01f));
        f32 x = (hash & 1) ? xMin + (f32)(hash & 127) * 8.0f
                           : xMax - (f32)(hash & 127) * 8.0f;
        spawn_car(t, i, hash, x, cam->y);
    }
}

void traffic_draw(const Traffic *t, const World *w, const CameraState *cam,
                  int screenW, int screenH, f32 time, const Env *env) {
    (void)w;
    // vehicles carry their own power; headlights just matter more at night
    f32 night = 0.15f + 0.85f * env->windows;
    typedef struct { Vector2 origin; f32 zoom; } View;
    View view = { { screenW * 0.5f - cam->x * cam->zoom,
                    screenH * 0.5f - cam->y * cam->zoom }, cam->zoom };
    f32 z = view.zoom;

    for (int i = 0; i < NF_CARS_MAX; i++) {
        const Car *c = &t->cars[i];
        if (!c->active) continue;
        const LevelDef *l = &LEVELS[c->level];
        f32 y = lane_y(l, c->lane) + (c->level == 3 ? sinf(time * 2.0f + c->bob) * 3.0f : 0.0f);
        f32 sx = view.origin.x + (c->x - car_len(c) * 0.5f) * z;
        f32 sy = view.origin.y + (y - CARTYPE[c->type].hOff) * z;
        f32 sw = car_len(c) * z;
        f32 sh = CARTYPE[c->type].hgt * z;
        if (sx > screenW || sx + sw < 0.0f || sy > screenH || sy + sh < 0.0f) continue;
        nf_stats_add(NF_ST_CARS, 1);
        int dir = lane_dir(l, c->lane);

        Color bodyCol = scenery_remap_car(c->body);
        // LOD: zoomed out the cars are a body and one light bar (2 draws
        // instead of ~8; 300+ vehicles are visible at the lowest zoom)
        if (z < 0.55f) {
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, bodyCol);
            Color lc = nf_fade(dir > 0 ? (Color){ 255, 200, 120, 255 }
                                       : (Color){ 255, 40, 40, 255 },
                               (u8)(235 * night));
            f32 lx = dir > 0 ? sx + sw - 3.0f * z : sx;
            DrawRectangle((int)lx, (int)(sy + sh * 0.3f),
                          (int)(3 * z + 1), (int)(sh * 0.5f) + 1, lc);
            continue;
        }

        // contact shadow on the road surface (street + decks)
        if (c->level != 3) {
            f32 shY = sy + sh + (c->level == 0 ? 2.0f : 1.0f) * z;
            DrawRectangle((int)(sx + sw * 0.04f), (int)shY,
                          (int)(sw * 0.92f), (int)(2.0f * z + 1.0f),
                          (Color){ 0, 0, 0, 80 });
        }
        // body + cabin
        DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, bodyCol);
        DrawRectangle((int)(sx + sw * 0.28f), (int)(sy - 2.0f * z),
                      (int)(sw * 0.4f), (int)(sh * 0.45f) + 1,
                      (Color){ 20, 26, 38, 255 });

        if (c->level == 3) {
            // hover glow under the pod
            DrawRectangle((int)(sx + sw * 0.2f), (int)(sy + sh + 1),
                          (int)(sw * 0.6f), (int)(2.5f * z + 0.5f),
                          nf_fade((Color){ 120, 220, 255, 255 }, (u8)(160 * night)));
            continue;
        }

        // headlights (front of travel direction), taillights (rear)
        Color head = nf_fade((Color){ 255, 244, 200, 255 }, (u8)(235 * night));
        Color tail = nf_fade((Color){ 255, 40, 40, 255 }, (u8)(235 * night));
        f32 hly = sy + sh * 0.3f;
        f32 frontX = dir > 0 ? sx + sw - 2.0f * z : sx;
        f32 rearX = dir > 0 ? sx : sx + sw - 2.0f * z;
        DrawRectangle((int)frontX, (int)hly, (int)(2 * z + 1), (int)(2 * z + 1), head);
        DrawRectangle((int)frontX, (int)(sy + sh * 0.7f), (int)(2 * z + 1), (int)(2 * z + 1), head);
        // headlight cone
        DrawTriangle((Vector2){ frontX, hly },
                     (Vector2){ frontX + dir * 26 * z, hly - 4 * z },
                     (Vector2){ frontX + dir * 26 * z, hly + 6 * z },
                     nf_fade((Color){ 255, 244, 200, 255 }, (u8)(26 * night)));
        u8 tailA = (u8)((c->speed < c->targetSpeed * 0.8f ? 235.0f : 120.0f) * night);
        DrawRectangle((int)rearX, (int)hly, (int)(2 * z + 1), (int)(2 * z + 1),
                      nf_fade(tail, tailA));
        DrawRectangle((int)rearX, (int)(sy + sh * 0.7f), (int)(2 * z + 1), (int)(2 * z + 1),
                      nf_fade(tail, tailA));
    }
}

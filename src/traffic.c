// ---------------------------------------------------------------------------
// traffic.c — vehicles on the street, two highway levels and the hover lane.
//
// Simple lane following: cars are pooled slots; each frame only slots near
// the camera are active. A slot is (re)spawned when its lane has space ahead
// of the camera edge; cars follow the car in front (match speed when close,
// hard clamp when bumper-to-bumper). No allocations per frame.
// ---------------------------------------------------------------------------
#include "traffic.h"
#include "settings.h"
#include "scenery.h"
#include "environment.h"
#include "stats.h"

#include "raylib.h"
#include <stdlib.h>
#include <string.h>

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

static const LevelDef LEVELS[5] = {
    { NF_ASPHALT_Y + 4.0f,   25.0f, 4,  120.0f, 260.0f },  // street
    { NF_Y_HIGHWAY_MID + 8.0f, 14.0f, 4, 240.0f, 520.0f }, // highway mid
    { NF_Y_HIGHWAY_TOP + 7.0f, 13.0f, 4, 300.0f, 640.0f }, // highway top
    { NF_Y_SKYLANE_HOVER + 40.0f, 34.0f, 3, 180.0f, 420.0f }, // hover
    { NF_SOIL_Y + 40.0f,     30.0f, 2,  60.0f, 140.0f }, // harbor water lane
};

static const struct { f32 len, hgt, hOff; } CARTYPE[9] = {
    { 26, 11, 3 },  // sedan
    { 24, 9, 2 },   // sports
    { 46, 15, 5 },  // truck
    { 62, 15, 5 },  // bus
    { 30, 13, 6 },  // hover pod
    { 52, 18, 8 },  // cargo drone (orbital / harbor)
    { 128, 24, 4 }, // ferry (harbor water)
    { 56, 22, 6 },  // ore crawler (foundry)
    { 42, 15, 5 },  // snowcat (cryo)
};

static f32 car_len(const Car *c) { return CARTYPE[c->type].len; }

static void spawn_car(Traffic *t, int slot, u32 hash, f32 x, f32 camY) {
    Car *c = &t->cars[slot];
    c->active = true;
    // v4: every scenery has its own vehicle population
    int sc = scenery_current();
    int pct = (int)(hash % 100);
    switch (sc) {
    case 1:   // ORBITAL: hover pods + big cargo drones between the spires
        c->level = (u8)(pct < 62 ? 3 : (pct < 88 ? 2 : 1));
        c->type = (u8)(pct < 70 ? 4 : 5);
        break;
    case 2:   // FOUNDRY: low heavy traffic, no sky lanes
        c->level = (u8)(pct < 58 ? 0 : 1);
        c->type = (u8)(pct < 60 ? 7 : 2);
        break;
    case 3:   // CRYO: sparse street traffic, tracked snowcats
        c->level = 0;
        c->type = (u8)(pct < 52 ? 8 : 0);
        break;
    case 4:   // HARBOR: ferries on the water, cargo drones over it
        c->level = (u8)(pct < 55 ? 4 : 3);
        c->type = (u8)(c->level == 4 ? 6 : 5);
        break;
    default:  // NEON MEGACITY: the classic mix
        c->level = (u8)(pct < 15 ? 3 : (hash >> 8) % 3);
        c->type = (u8)((hash >> 20) % 4u);
        if (c->level == 3) c->type = 4;
        break;
    }
    (void)camY;
    c->lane = (u8)((hash >> 4) % (u32)LEVELS[c->level].lanes);
    c->x = x;
    c->targetSpeed = LEVELS[c->level].speedMin +
        (f32)((hash >> 12) & 255) / 255.0f * (LEVELS[c->level].speedMax - LEVELS[c->level].speedMin);
    c->speed = c->targetSpeed;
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
void traffic_reset(Traffic *t) {
    // scenery switch: the whole pool respawns with the new vehicle mix
    memset(t->cars, 0, sizeof(t->cars));
}

// direction of a lane: lower half travels +x, upper half -x
static int lane_dir(const LevelDef *l, int lane) {
    return lane < l->lanes / 2 ? 1 : -1;
}

static f32 lane_y(const LevelDef *l, int lane) { return l->y + lane * l->laneH; }

// visible-vehicle type histogram (per-scenery structure profiling,
// --selftest-diff). Returns the total counted.
int traffic_visible_types(const Traffic *t, const CameraState *cam,
                          int screenW, int screenH, int out[9]) {
    memset(out, 0, sizeof(int) * 9);
    typedef struct { Vector2 origin; f32 zoom; } Vw;
    Vw view = { { screenW * 0.5f - cam->x * cam->zoom,
                 screenH * 0.5f - cam->y * cam->zoom }, cam->zoom };
    int n = 0;
    for (int i = 0; i < NF_CARS_MAX; i++) {
        const Car *c = &t->cars[i];
        if (!c->active) continue;
        f32 sx = view.origin.x + c->x * view.zoom;
        if (sx < -80.0f || sx > (f32)screenW + 80.0f) continue;
        f32 sy = view.origin.y + lane_y(&LEVELS[c->level], c->lane) * view.zoom;
        if (sy < -60.0f || sy > (f32)screenH + 60.0f) continue;
        if (c->type < 9) { out[c->type]++; n++; }
    }
    return n;
}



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
    f32 want = nf_st_cars();   // v10: car density 0..100 %
    for (int i = 0; i < NF_CARS_MAX; i++) {
        Car *c = &t->cars[i];
        if (c->active) continue;
        u32 hash = nf_hash_u32((u32)i * 2654435761u + (u32)(c->x * 0.01f));
        if ((f32)(hash & 255) / 255.0f > want) continue;   // density gate
        f32 x = (hash & 1) ? xMin + (f32)(hash & 127) * 8.0f
                           : xMax - (f32)(hash & 127) * 8.0f;
        spawn_car(t, i, hash, x, cam->y);
    }
}

// ---------------------------------------------------------------------------
// v9: VEHICLE LIGHTS — every lit vehicle shows TWO headlights and TWO
// taillights (the near light plus a far-side light offset a couple of world
// px up/behind: a small perspective cheat so both read at every zoom), and
// EACH headlight casts its own beam cone (the far beam dimmer) plus a light
// pool on the road; taillights glow red (brighter when braking) with a
// faint red wash behind. Applies to road cars, hover pods, cargo drones,
// ore crawlers and snowcats; the ferry is a boat (cabin windows + mast
// beacon instead). Beam strength follows the time of day (night = strong).
typedef struct { Vector2 origin; f32 zoom; } TView;

static void draw_vehicle_lights(const TView *view, const Car *c, int dir,
                                f32 sx, f32 sy, f32 sw, f32 sh, f32 night,
                                bool fly, u32 idx) {
    f32 z = view->zoom;
    f32 hly = sy + sh * 0.3f;
    f32 hly2 = sy + sh * 0.7f;
    f32 frontX = dir > 0 ? sx + sw - 2.0f * z : sx;
    f32 rearX = dir > 0 ? sx : sx + sw - 2.0f * z;
    f32 farDX = -dir * 2.5f * z;      // far-side light: behind + above
    f32 farDY = -2.0f * z;
    Color head = nf_fade((Color){ 255, 244, 200, 255 }, (u8)(235 * night));
    Color headFar = nf_fade((Color){ 255, 244, 200, 255 }, (u8)(140 * night));
    Color headGlow = nf_fade((Color){ 255, 230, 160, 255 }, (u8)(70 * night));
    Color tail = nf_fade((Color){ 255, 40, 40, 255 }, (u8)(235 * night));
    u8 tailA = (u8)((c->speed < c->targetSpeed * 0.8f ? 235.0f : 120.0f)
                    * night);
    f32 beamLen = 26.0f * z;

    // -- headlights: 2 near cores + 2 far cores, each with a soft glow --
    nf_globj_object(nf_dbg_id('c', idx));
    for (int k = 0; k < 2; k++) {
        f32 ly = k ? hly2 : hly;
        DrawRectangle((int)(frontX + farDX - z), (int)(ly + farDY),
                      (int)(2 * z + 1), (int)(2 * z + 1), headFar);
        DrawRectangle((int)(frontX - z * 0.5f), (int)(ly - z * 0.5f),
                      (int)(3 * z + 1), (int)(3 * z + 1), headGlow);
        DrawRectangle((int)frontX, (int)ly, (int)(2 * z + 1),
                      (int)(2 * z + 1), head);
    }
    // -- each headlight casts its own beam cone (near brighter, far dimmer)
    DrawTriangle((Vector2){ frontX + farDX, hly + farDY },
                 (Vector2){ frontX + dir * beamLen + farDX,
                            hly + farDY - 4 * z },
                 (Vector2){ frontX + dir * beamLen + farDX,
                            hly + farDY + 6 * z },
                 nf_fade((Color){ 255, 244, 200, 255 },
                         (u8)(18 * night)));
    DrawTriangle((Vector2){ frontX, hly },
                 (Vector2){ frontX + dir * beamLen, hly - 4 * z },
                 (Vector2){ frontX + dir * beamLen, hly + 6 * z },
                 nf_fade((Color){ 255, 244, 200, 255 }, (u8)(30 * night)));

    // -- taillights: 2 near + 2 far, with a faint red wash on the road --
    nf_globj_object(nf_dbg_id('t', idx));
    for (int k = 0; k < 2; k++) {
        f32 ly = k ? hly2 : hly;
        DrawRectangle((int)(rearX + farDX - z), (int)(ly + farDY),
                      (int)(2 * z + 1), (int)(2 * z + 1),
                      nf_fade(tail, (u8)(tailA / 2)));
        DrawRectangle((int)rearX, (int)ly, (int)(2 * z + 1),
                      (int)(2 * z + 1), nf_fade(tail, tailA));
    }

    // -- ground pool + brake wash (flying pods: beams only, no pool) --
    nf_globj_object(nf_dbg_id('p', idx));
    if (!fly) {
        DrawRectangle((int)(frontX + dir * 5.0f * z), (int)(sy + sh + 1),
                      (int)(16.0f * z) + 1, (int)(2.5f * z) + 1,
                      nf_fade((Color){ 255, 230, 170, 255 },
                              (u8)(46 * night)));
        DrawRectangle((int)(rearX - dir * 9.0f * z), (int)(sy + sh + 1),
                      (int)(12.0f * z) + 1, (int)(2.0f * z) + 1,
                      nf_fade((Color){ 255, 60, 40, 255 },
                              (u8)((c->speed < c->targetSpeed * 0.8f
                                        ? 60.0f : 24.0f) * night)));
    }
    nf_globj_object(0);
}

bool traffic_car_lit(const Traffic *t, int idx) {
    if (idx < 0 || idx >= NF_CARS_MAX) return false;
    const Car *c = &t->cars[idx];
    return c->active && c->level != 4;   // the ferry is a boat: no lights
}

f32 traffic_car_x(const Traffic *t, int idx) {
    if (idx < 0 || idx >= NF_CARS_MAX || !t->cars[idx].active) return 0.0f;
    return t->cars[idx].x;
}

int traffic_active_count(const Traffic *t) {
    int n = 0;
    for (int i = 0; i < NF_CARS_MAX; i++)
        if (t->cars[i].active) n++;
    return n;
}

bool traffic_car_flying(const Traffic *t, int idx) {
    if (idx < 0 || idx >= NF_CARS_MAX) return false;
    return t->cars[idx].level == 3;      // hover pods: beams, no road pool
}

void traffic_draw(const Traffic *t, const World *w, const CameraState *cam,
                  int screenW, int screenH, f32 time, const Env *env) {
    nf_globj_object(0);   // v9: never inherit another section's tag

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
        nf_globj_object(nf_dbg_id('C', (u32)i));   // v9 draw-level tag
        f32 y = lane_y(l, c->lane) + (c->level == 3 ? sinf(time * 2.0f + c->bob) * 3.0f : 0.0f);
        f32 sx = view.origin.x + (c->x - car_len(c) * 0.5f) * z;
        f32 sy = view.origin.y + (y - CARTYPE[c->type].hOff) * z;
        f32 sw = car_len(c) * z;
        f32 sh = CARTYPE[c->type].hgt * z;
        if (nf_dbg_active())
            nf_dbg_rec(nf_dbg_id('C', (u32)i), sx, sy, sw);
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
        if (c->level != 3 && nf_st_shadows()) {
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
            // hover glow under the pod, then full lights (beams, no pool)
            DrawRectangle((int)(sx + sw * 0.2f), (int)(sy + sh + 1),
                          (int)(sw * 0.6f), (int)(2.5f * z + 0.5f),
                          nf_fade((Color){ 120, 220, 255, 255 }, (u8)(160 * night)));
            draw_vehicle_lights((const TView *)&view, c, dir, sx, sy, sw,
                                sh, night, true, (u32)i);
            continue;
        }
        if (c->level == 4) {
            // water traffic: ferry hull, cabin, wake
            Color hull = scenery_remap_car((Color){ 60, 74, 88, 255 });
            DrawTriangle((Vector2){ sx, sy + sh },
                         (Vector2){ sx + sw, sy + sh },
                         (Vector2){ sx + sw * 0.78f, sy }, hull);
            DrawTriangle((Vector2){ sx, sy + sh },
                         (Vector2){ sx + sw * 0.78f, sy },
                         (Vector2){ sx + sw * 0.22f, sy }, hull);
            DrawRectangle((int)(sx + sw * 0.30f), (int)(sy - 8.0f * z),
                          (int)(sw * 0.40f), (int)(8.0f * z) + 1,
                          scenery_remap_car((Color){ 90, 110, 126, 255 }));
            if (z >= 0.5f) {
                Color win = nf_fade((Color){ 255, 224, 160, 255 },
                                    (u8)(210 * night));
                for (int k = 0; k < 5; k++)
                    DrawRectangle((int)(sx + sw * (0.14f + k * 0.16f)),
                                  (int)(sy + sh * 0.35f),
                                  (int)(4.0f * z) + 1, (int)(3.0f * z) + 1, win);
            }
            // mast beacon: a boat carries no headlights, never nothing
            bool mastOn = fmodf(time * 1.1f + c->bob, 1.4f) < 0.7f;
            DrawRectangle((int)(sx + sw * 0.49f), (int)(sy - 10.0f * z),
                          (int)(2.0f * z) + 1, (int)(4.0f * z) + 1,
                          (Color){ 30, 34, 46, 255 });
            DrawCircle((int)(sx + sw * 0.5f), (int)(sy - 10.0f * z),
                       nf_maxf(1.5f, 2.5f * z),
                       mastOn ? nf_fade((Color){ 255, 235, 190, 255 },
                                        (u8)(220 * night))
                              : nf_fade((Color){ 255, 200, 120, 255 },
                                        (u8)(70 * night)));
            // wake
            DrawLine((int)(sx - 26.0f * z), (int)(sy + sh + 2),
                     (int)sx, (int)(sy + sh + 2),
                     nf_fade((Color){ 210, 235, 245, 255 }, 120));
            DrawLine((int)(sx + sw), (int)(sy + sh + 2),
                     (int)(sx + sw + 26.0f * z), (int)(sy + sh + 2),
                     nf_fade((Color){ 210, 235, 245, 255 }, 120));
            continue;
        }
        if (c->type == 5) {
            // cargo drone: wide body, 4 rotor pods, running lights
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, bodyCol);
            DrawRectangle((int)(sx + sw * 0.1f), (int)(sy - 6.0f * z),
                          (int)(sw * 0.8f), (int)(6.0f * z) + 1,
                          (Color){ 22, 28, 40, 255 });
            for (int k = 0; k < 4; k++) {
                f32 px = sx + sw * (0.06f + k * 0.30f);
                DrawRectangle((int)px, (int)(sy + sh + 1),
                              (int)(7.0f * z) + 1, (int)(2.0f * z) + 1,
                              (Color){ 30, 34, 46, 255 });
                DrawCircle((int)(px + 3 * z), (int)(sy + sh + 2), 2.0f * z + 1,
                           nf_fade((Color){ 140, 220, 255, 255 },
                                   (u8)(120 * night)));
            }
            DrawRectangle((int)(sx + sw * 0.45f), (int)(sy + sh + 3),
                         (int)(sw * 0.12f) + 1, (int)(5.0f * z) + 1,
                         nf_fade((Color){ 255, 120, 60, 255 },
                                 (u8)(200 * night)));
            draw_vehicle_lights((const TView *)&view, c, dir, sx, sy, sw,
                                sh, night, true, (u32)i);
            continue;
        }
        if (c->type == 7) {
            // ore crawler: boxy hull, exhaust stack, heavy wheels
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, bodyCol);
            DrawRectangle((int)(sx + sw * 0.12f), (int)(sy - 4.0f * z),
                          (int)(sw * 0.5f), (int)(5.0f * z) + 1,
                          (Color){ 24, 26, 32, 255 });
            DrawRectangle((int)(sx + sw * 0.78f), (int)(sy - 12.0f * z),
                          (int)(5.0f * z) + 1, (int)(12.0f * z) + 1,
                          (Color){ 40, 36, 30, 255 });
            for (int k = 0; k < 3; k++)
                DrawCircle((int)(sx + sw * (0.16f + k * 0.3f)),
                           (int)(sy + sh + 1), nf_maxf(2.0f, 4.5f * z),
                           (Color){ 22, 24, 30, 255 });
            // hazard beacon
            bool on = fmodf(time * 2.0f + (c->bob * 9.0f), 1.0f) < 0.5f;
            DrawRectangle((int)(sx + sw * 0.60f), (int)(sy - 6.0f * z), 3, 3,
                          on ? (Color){ 255, 170, 60, 235 }
                             : (Color){ 120, 80, 30, 120 });
            draw_vehicle_lights((const TView *)&view, c, dir, sx, sy, sw,
                                sh, night, false, (u32)i);
            continue;
        }
        if (c->type == 8) {
            // snowcat: track strip + warm cabin
            DrawRectangle((int)sx, (int)(sy + sh * 0.5f), (int)sw + 1,
                          (int)(sh * 0.5f) + 1, (Color){ 40, 44, 54, 255 });
            DrawRectangle((int)(sx + sw * 0.1f), (int)sy,
                          (int)(sw * 0.8f), (int)(sh * 0.55f) + 1, bodyCol);
            DrawRectangle((int)(sx + sw * 0.16f), (int)(sy + 2.0f * z),
                          (int)(sw * 0.3f), (int)(3.0f * z) + 1,
                          nf_fade((Color){ 255, 220, 150, 255 },
                                  (u8)(220 * night)));
            draw_vehicle_lights((const TView *)&view, c, dir, sx, sy, sw,
                                sh, night, false, (u32)i);
            continue;
        }

        // v9: shared light pass — 2 headlights + 2 taillights, 2 beams,
        // road pool + brake wash
        draw_vehicle_lights((const TView *)&view, c, dir, sx, sy, sw, sh,
                            night, false, (u32)i);
    }
}

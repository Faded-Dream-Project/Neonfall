// ---------------------------------------------------------------------------
// people.c — tiny pixel pedestrians.
//
// A pool of NF_PEOPLE_MAX walkers is kept around the camera only: slots
// outside NF_PEOPLE_MARGIN despawn, free slots respawn near the view edge.
// People walk on the street sidewalk, on plaza gaps (no buildings) and on a
// thin strip on top of the lower highway; some stand idle under street lamps
// or in front of neon-lit walls. Groups of 2-4 spawn together. Everything
// about a person (height, colors, speed) derives from a position hash, so
// the crowd is stable and deterministic per area.
// ---------------------------------------------------------------------------
#include "people.h"
#include "settings.h"

#include "raylib.h"
#include "stats.h"
#include <stdlib.h>

typedef struct Person {
    bool active;
    f32 x;              // world x
    f32 y;              // ground line (world y)
    f32 h;              // height in px (9..17)
    int dir;            // +1 / -1
    f32 speed;          // world px/s
    bool idle;          // standing (small sway) instead of walking
    f32 phase;          // walk-cycle / sway phase
    Color coat, skin, hair;
    u32 seed;
    f32 umbrella;       // 0..1 how far the umbrella is raised (rain)
} Person;

struct People {
    Person pool[NF_PEOPLE_MAX];
    int activeCount;
    Rng rng;            // spawn stream (crowd layout, not world layout)
    f32 winter;         // 0..1, from the environment (breath puffs)
};

People *people_create(void) {
    People *p = calloc(1, sizeof(People));
    if (p) rng_seed(&p->rng, 0xC1A55EEDBEEF01ULL);
    return p;
}

void people_destroy(People *p) { free(p); }

// is x inside any building footprint? (plaza gaps are where it is not)
static bool under_building(const World *w, f32 x) {
    int lo = 0, hi = w->buildingCount;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (w->buildings[mid].x + 900.0f < x) lo = mid + 1;
        else hi = mid;
    }
    for (int i = lo; i < w->buildingCount; i++) {
        const Building *b = &w->buildings[i];
        if (b->x > x) break;
        if (x >= b->x && x <= b->x + b->w) return true;
    }
    return false;
}

static void spawn_person(Person *p, f32 x, f32 y, bool idle, u32 hash, f32 rain) {
    p->active = true;
    p->x = x;
    p->y = y;
    p->h = NF_PERSON_MIN_H + (hash % 100) / 100.0f * (NF_PERSON_MAX_H - NF_PERSON_MIN_H);
    p->dir = (hash & 0x40) ? 1 : -1;
    p->idle = idle;
    p->speed = idle ? 0.0f : 26.0f + ((hash >> 8) % 100) / 100.0f * 34.0f;
    p->phase = (f32)((hash >> 3) & 63) * 0.1f;
    p->seed = hash;
    static const Color COATS[8] = {
        { 170, 60, 60, 255 }, { 60, 70, 130, 255 }, { 200, 200, 210, 255 },
        { 40, 120, 90, 255 }, { 150, 120, 60, 255 }, { 90, 90, 100, 255 },
        { 120, 60, 140, 255 }, { 60, 100, 120, 255 },
    };
    p->coat = COATS[(hash >> 5) & 7];
    p->skin = (hash & 0x80) ? (Color){ 224, 182, 150, 255 } : (Color){ 160, 118, 90, 255 };
    p->hair = (hash & 0x100) ? (Color){ 30, 24, 20, 255 }
             : (Color){ 90, 60, 35, 255 };
    p->umbrella = rain > 0.3f ? 1.0f : 0.0f;
}

void people_update(People *p, const World *w, const CameraState *cam,
                   int screenW, int screenH, f32 dt, f32 rain, f32 winter) {
    p->winter = winter;
    WorldRect vis = cam_visible_rect(cam, NF_PARALLAX_MAIN, screenW, screenH);
    f32 xMin = vis.x - NF_PEOPLE_MARGIN, xMax = vis.x + vis.w + NF_PEOPLE_MARGIN;
    int target = (int)(120.0f * nf_st_peds());   // v10: ped density 0..100 %

    p->activeCount = 0;
    for (int i = 0; i < NF_PEOPLE_MAX; i++) {
        Person *q = &p->pool[i];
        if (!q->active) continue;
        if (q->x < xMin || q->x > xMax) { q->active = false; continue; }
        if (!q->idle) q->x += q->dir * q->speed * dt;
        // umbrellas raise/lower smoothly with the rain parameter
        f32 want = rain > 0.3f ? 1.0f : 0.0f;
        q->umbrella = nf_approach(q->umbrella, want, 3.0f, dt);
        p->activeCount++;
    }

    // spawn missing crowd near the view edges (and occasionally inside)
    int freeSlots = NF_PEOPLE_MAX - p->activeCount;
    while (p->activeCount < target && freeSlots-- > 0) {
        Person *q = NULL;
        for (int i = 0; i < NF_PEOPLE_MAX; i++) {
            if (!p->pool[i].active) { q = &p->pool[i]; break; }
        }
        if (!q) break;

        u32 hash = (u32)rng_next(&p->rng);
        f32 x = (hash & 1) ? vis.x - 40.0f - rng_f32(&p->rng) * 300.0f
                           : vis.x + vis.w + 40.0f + rng_f32(&p->rng) * 300.0f;
        if (x < 60.0f || x > NF_WORLD_W - 60.0f) continue;

        u32 kind = (hash >> 12) % 100;
        if (kind < 8 && !under_building(w, x)) {
            // plaza: hang around in the open, may wander
            spawn_person(q, x, NF_Y_STREET, rng_chance(&p->rng, 0.5f), hash, rain);
        } else if (kind < 16) {
            // idle under a street lamp (lamps every 300px at +90)
            f32 lamp = floorf((x + 90.0f) / 300.0f) * 300.0f + 90.0f;
            spawn_person(q, lamp + (f32)(((hash >> 9) & 15) - 8), NF_Y_STREET, true, hash, rain);
        } else if (kind < 22) {
            // walker on the lower-highway maintenance strip
            spawn_person(q, x, NF_Y_HIGHWAY_MID - 12.0f, false, hash, rain);
        } else {
            spawn_person(q, x, NF_Y_STREET, false, hash, rain);
        }
        p->activeCount++;

        // groups: spawn 1..3 companions together (only for street walkers)
        if (kind >= 22 && rng_chance(&p->rng, 0.22f)) {
            int n = (int)rng_u32(&p->rng, 1, 3);
            for (int j = 0; j < n; j++) {
                Person *g = NULL;
                for (int i2 = 0; i2 < NF_PEOPLE_MAX; i2++) {
                    if (!p->pool[i2].active) { g = &p->pool[i2]; break; }
                }
                if (!g) break;
                u32 h2 = (u32)rng_next(&p->rng);
                spawn_person(g, x + (f32)(j + 1) * 7.0f, NF_Y_STREET,
                             false, h2, rain);
                g->dir = q->dir;
                g->speed = q->speed * 0.96f;
                p->activeCount++;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Drawing: pixel-art people (head/torso/legs), 2-frame walk cycle.
void people_draw(const People *p, const World *w, const CameraState *cam,
                 int screenW, int screenH, f32 time, f32 light) {
    nf_globj_object(0);   // v9: never inherit another section's tag

    (void)w;
    typedef struct { Vector2 origin; f32 zoom; } View;
    View v = { { screenW * 0.5f - cam->x * cam->zoom,
                 screenH * 0.5f - cam->y * cam->zoom }, cam->zoom };
    f32 z = v.zoom;
    if (z < 0.5f) return;   // too far to matter

    WorldRect vis = cam_visible_rect(cam, NF_PARALLAX_MAIN, screenW, screenH);

    for (int i = 0; i < NF_PEOPLE_MAX; i++) {
        const Person *q = &p->pool[i];
        if (!q->active) continue;
        if (q->x < vis.x - 20.0f || q->x > vis.x + vis.w + 20.0f) continue;
        nf_stats_add(NF_ST_PEOPLE, 1);

        nf_globj_object(nf_dbg_id('F', (u32)i));   // v9 draw-level tag
        f32 sx = v.origin.x + q->x * z;
        f32 sy = v.origin.y + q->y * z;             // ground line
        f32 h = q->h * z;
        if (nf_dbg_active())
            nf_dbg_rec(nf_dbg_id('F', (u32)i), sx, sy, h);
        if (sx < -20.0f || sx > screenW + 20.0f || sy < -20.0f || sy > screenH + 20.0f) continue;

        // idle people sway slightly; walkers alternate legs (2-frame cycle)
        int frame = q->idle ? 0 : ((int)(time * 6.0f + q->phase * 10.0f) & 1);
        f32 sway = q->idle ? sinf(time * 1.4f + q->phase) * 0.6f : 0.0f;
        Color coat = nf_fade(q->coat, (u8)(255 * light));
        Color skin = q->skin;

        // ground shadow: a soft dark ellipse under the feet
        if (nf_st_shadows())
            DrawEllipse(sx, sy + 1.0f * z, 3.4f * z, 1.2f * z,
                        (Color){ 0, 0, 0, 70 });

        // torso
        DrawRectangle((int)(sx - 1.2f * z), (int)(sy - h * 0.78f),
                      (int)(2.4f * z + 1), (int)(h * 0.42f) + 1, coat);
        // head + hair
        DrawRectangle((int)(sx - 1.0f * z), (int)(sy - h + sway * z),
                      (int)(2.0f * z + 1), (int)(h * 0.22f) + 1, skin);
        DrawRectangle((int)(sx - 1.0f * z), (int)(sy - h + sway * z),
                      (int)(2.0f * z + 1), (int)(h * 0.08f) + 1, q->hair);
        // legs (2-frame walk)
        f32 legH = h * 0.36f;
        if (q->idle) {
            DrawRectangle((int)(sx - 1.2f * z), (int)(sy - legH),
                          (int)(1.0f * z + 1), (int)legH + 1, coat);
            DrawRectangle((int)(sx + 0.2f * z), (int)(sy - legH),
                          (int)(1.0f * z + 1), (int)legH + 1, coat);
        } else if (frame) {
            DrawRectangle((int)(sx - 1.4f * z), (int)(sy - legH),
                          (int)(1.2f * z + 1), (int)legH + 1, coat);
            DrawRectangle((int)(sx + 0.2f * z), (int)(sy - legH * 0.7f),
                          (int)(1.2f * z + 1), (int)(legH * 0.7f) + 1, coat);
        } else {
            DrawRectangle((int)(sx - 1.4f * z), (int)(sy - legH * 0.7f),
                          (int)(1.2f * z + 1), (int)(legH * 0.7f) + 1, coat);
            DrawRectangle((int)(sx + 0.2f * z), (int)(sy - legH),
                          (int)(1.2f * z + 1), (int)legH + 1, coat);
        }

        // umbrella: arc canopy above the head, raised smoothly
        if (q->umbrella > 0.02f) {
            f32 uy = sy - h - q->umbrella * 10.0f * z;
            Color uc = nf_fade(q->coat, (u8)(200 * q->umbrella * light));
            DrawCircleLines((int)sx, (int)uy, (f32)(5.5f * z), uc);
            DrawCircleLines((int)sx, (int)uy, (f32)(5.5f * z) + 1.0f, uc);
            DrawLine((int)sx, (int)uy, (int)sx, (int)(sy - h * 0.8f), uc);
        }

        // winter breath puff: a tiny fading cloud in front of the face
        if (p->winter > 0.5f) {
            f32 breathT = fmodf(time * 0.45f + q->phase * 3.7f, 2.6f);
            if (breathT < 0.55f) {
                f32 fr = breathT / 0.55f;
                DrawCircle((int)(sx + q->dir * (2.5f + fr * 4.0f) * z),
                           (int)(sy - h * 0.86f - fr * 3.0f * z),
                           (1.0f + fr * 2.4f) * z,
                           nf_fade((Color){ 200, 210, 225, 255 }, (u8)(110 * (1.0f - fr) * light)));
            }
        }
    }
}

int people_active_count(const People *p) {
    return p->activeCount;   // v10: sim gate (tracked by every update)
}

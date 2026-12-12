// ---------------------------------------------------------------------------
// buildings.c — drawing the main-layer towers.
//
// Cost per frame depends only on the visible buildings (binary search on the
// x-sorted array), never on world size. Windows are drawn as run-length
// merged horizontal strips (one rect per run of consecutive lit windows),
// computed from a position hash so they are stable and deterministic; a few
// per-building "flicker" windows blink with time.
// ---------------------------------------------------------------------------
#include "buildings.h"
#include "environment.h"
#include "scenery_gen.h"
#include "scenery.h"
#include "stats.h"
#include "raylib.h"
#include <stdio.h>
#include <stdlib.h>
// hash helpers — window state comes from position, not RNG call order
static u32 bhash(u32 a, u32 b) { return nf_hash_u32(a * 2654435761u + b * 2246822519u); }
static f32 bhash01(u32 a, u32 b) { return (bhash(a, b) & 0xffffffu) / 16777216.0f; }
// ---------------------------------------------------------------------------
// Screen-space view transform for world coordinates (main layer).
typedef struct View {
    Vector2 origin;   // screen pos of world (0,0)
    f32 zoom;
} View;
static inline f32 vx(const View *v, f32 x) { return v->origin.x + x * v->zoom; }
static inline f32 vy(const View *v, f32 y) { return v->origin.y + y * v->zoom; }
// ---------------------------------------------------------------------------
// One facade tier (stacked segment). Megatowers get 3 tiers, normal
// buildings 1-3, each narrower than the one below.
typedef struct Tier {
    f32 x, y, w, h;
} Tier;
static int build_tiers(const Building *b, Tier *out, int maxTiers) {
    int n = 0;
    f32 x = b->x, y = b->y, w = b->w, h = b->h;
    int tiers = b->isMega ? 3 : (b->tiers + 1);
    for (int i = 0; i < tiers && i < maxTiers; i++) {
        f32 th = (i == tiers - 1) ? h : h * (0.5f + bhash01(b->seed, i * 7 + 3) * 1.24f);
        out[n].x = x;
        out[n].y = y;
        out[n].w = w;
        out[n].h = th;
        n++;
        y += th;
        h -= th;
        f32 inset = w * (0.06f + bhash01(b->seed, i * 13 + 5) * 0.14f);
        x += inset;
        w -= inset * 2.0f;
        if (h < 90.0f) break;
    }
    return n;
}
// ---------------------------------------------------------------------------
// Windows: merged runs per floor row.
static void draw_windows(const Building *b, const Tier *t, const District *d,
                         f32 time, const Env *env, f32 dl, f32 zoom, const View *v) {
    if (zoom < 0.55f) {
        // far away: a faint emission strip only (megas too — the full
        // window grid costs thousands of rects at the lowest zoom)
        DrawRectangle((int)vx(v, t->x), (int)vy(v, t->y + t->h * 0.3f),
                      (int)(t->w * zoom), (int)(t->h * 0.4f * zoom),
                      nf_fade(d->windowTint, (u8)(24.0f * env->windows * dl)));
        return;
    }
    // per-building cell size gives the facades rhythm variety
    f32 cell = 12.0f + 5.0f * bhash01(b->seed, 555u);
    int cols = (int)(t->w / cell);
    int rows = (int)(t->h / cell);
    if (cols < 1 || rows < 1) return;
    f32 padX = (t->w - cols * cell) * 0.5f;
    f32 padY = (t->h - rows * cell) * 0.5f;
    const SceneryDef *scw = scenery_active();
    // v5: every building picks its own window palette (warm white / cyan /
    // magenta / green / amber) instead of one district-wide orange
    static const Color WINPAL[5] = {
        { 255, 219, 170, 255 },   // warm white
        { 150, 236, 255, 255 },   // cyan
        { 255, 140, 245, 255 },   // magenta
        { 145, 255, 195, 255 },   // green
        { 255, 190, 100, 255 },   // amber
    };
    Color base = WINPAL[bhash(b->seed, 991u) % 5];
    Color tint = scw->windowTint.a != 0
                    ? scw->windowTint
                    : nf_lerp_color(base, d->windowTint, 0.30f);
    u8 alpha = (u8)(225.0f * env->windows * dl);
    u32 seedX = (u32)(t->x * 0.13f);
    for (int r = 0; r < rows; r++) {
        bool run = false;
        int runStart = 0;
        for (int c = 0; c <= cols; c++) {
            bool lit = false;
            // v5 dark floors: about one row in six is switched off entirely
            bool darkFloor = (bhash(b->seed, (u32)r + 4242u) & 7u) == 5u;
            if (c < cols && !darkFloor) {
                u32 h = bhash(b->seed + seedX + (u32)r * 131u, (u32)c * 17u);
                lit = ((h & 0xffffu) / 65536.0f) < d->windowDensity;
                // flicker windows: about one per 8 rows, phase from the hash
                if ((h & 63u) == 17u) {
                    f32 ph = time * 3.1f + bhash01(b->seed, (u32)r) * 137.0f;
                    lit = lit && (fmodf(ph, 1.6f) < 0.18f);
                }
            }
            // "band window" floors: some rows are full-height glass strips
            bool bandRow = ((bhash(b->seed, (u32)r) >> 9) & 7u) == 3u;
            if (lit && !run) { run = true; runStart = c; }
            if (!lit && run) {
                run = false;
                f32 wx = t->x + padX + runStart * cell + cell * 0.18f;
                f32 ww = (c - runStart) * cell - cell * 0.36f;
                f32 wy = t->y + padY + r * cell + cell * 0.22f;
                f32 wh = bandRow ? cell * 0.82f : cell * 0.56f;
                DrawRectangle((int)vx(v, wx), (int)vy(v, wy),
                              (int)(ww * zoom), (int)(wh * zoom),
                              nf_fade(tint, alpha));
            }
        }
    }
}
// ---------------------------------------------------------------------------
// Rooftop details.
static void draw_roof(const Building *b, const Tier *top, const District *d,
                      f32 time, const Env *env, f32 dl, f32 zoom, const View *v) {
    Color neon = b->neonColorIdx ? d->neonA : d->neonB;
    f32 rx = top->x;
    f32 ry = top->y;
    // roof edge line
    DrawLine((int)vx(v, rx), (int)vy(v, ry), (int)vx(v, rx + top->w), (int)vy(v, ry),
             nf_fade(neon, (u8)(110.0f * env->neon * dl)));
    switch (b->roofKind) {
    case 0: {  // antenna with blinking beacon
        f32 ax = rx + top->w * 0.5f;
        DrawLineEx((Vector2){ vx(v, ax), vy(v, ry) },
                   (Vector2){ vx(v, ax), vy(v, ry - 56.0f) }, 1.5f,
                   (Color){ 120, 130, 150, 255 });
        bool on = fmodf(time * 1.3f + (b->seed % 97) * 1.11f, 1.4f) < 0.55f;
        if (on) DrawCircle((int)vx(v, ax), (int)vy(v, ry - 58.0f), 2.2f * zoom,
                           nf_fade((Color){ 255, 70, 70, 255 }, (u8)(230.0f * env->neon * dl)));
        break;
    }
    case 1: {  // water tank with legs
        f32 tx = rx + top->w * 0.25f;
        DrawRectangle((int)vx(v, tx), (int)vy(v, ry - 26.0f),
                      (int)(26 * zoom + 0.5f), (int)(18 * zoom + 0.5f),
                      (Color){ 40, 46, 57, 255 });
        DrawLine((int)vx(v, tx + 2), (int)vy(v, ry), (int)vx(v, tx + 2), (int)vy(v, ry - 26.0f),
                 (Color){ 30, 34, 46, 255 });
        DrawLine((int)vx(v, tx + 24), (int)vy(v, ry), (int)vx(v, tx + 24), (int)vy(v, ry - 26.0f),
                 (Color){ 30, 34, 46, 255 });
        break;
    }
    case 2: {  // satellite dish
        f32 dx = rx + top->w * 0.7f;
        f32 dy = ry - 14.0f;
        DrawCircleLines((int)vx(v, dx), (int)vy(v, dy), 10.0f * zoom,
                        (Color){ 70, 80, 100, 255 });
        DrawLineEx((Vector2){ vx(v, dx), vy(v, dy - 10.0f) },
                   (Vector2){ vx(v, dx), vy(v, dy + 10.0f) }, 2.0f,
                   (Color){ 90, 101, 120, 255 });
        break;
    }
    case 3: {  // AC units
        for (int i = 0; i < 3; i++) {
            f32 bx = rx + top->w * (0.2f + 0.25f * i);
            DrawRectangle((int)vx(v, bx), (int)vy(v, ry - 16.0f),
                          (int)(16 * zoom + 0.5f), (int)(10 * zoom + 0.5f),
                          (Color){ 44, 50, 64, 255 });
        }
        break;
    }
    case 4: {  // spire (megatowers)
        f32 sx = rx + top->w * 0.5f;
        DrawLineEx((Vector2){ vx(v, sx), vy(v, ry) },
                   (Vector2){ vx(v, sx), vy(v, ry - 110.0f) }, 2.5f,
                   (Color){ 130, 140, 160, 255 });
        bool on = fmodf(time * 0.9f + (b->seed % 4) * 0.37f, 2.2f) < 0.9f;
        if (on) DrawCircle((int)vx(v, sx), (int)vy(v, ry - 112.0f), 3.0f * zoom,
                           nf_fade((Color){ 255, 60, 60, 255 }, (u8)(240.0f * env->neon * dl)));
        break;
    }
    default: {  // pipes / vent
        DrawLine((int)vx(v, rx + 6), (int)vy(v, ry), (int)vx(v, rx + 6), (int)vy(v, ry - 18),
                 (Color){ 50, 56, 70, 255 });
        DrawLine((int)vx(v, rx + top->w - 6), (int)vy(v, ry),
                 (int)vx(v, rx + top->w - 6), (int)vy(v, ry - 12),
                 (Color){ 50, 56, 70, 255 });
        break;
    }
    }
}
// ---------------------------------------------------------------------------
// Neon edge strips.
static void draw_neon(const Building *b, const Tier *tiers, int nTiers,
                      const District *d, const Env *env, f32 dl, f32 zoom, const View *v) {
    Color neon = b->neonColorIdx ? d->neonA : d->neonB;
    u8 a = (u8)(215.0f * env->neon * dl);
    const Tier *t = &tiers[0];
    // vertical outlines on the base tier
    DrawRectangle((int)vx(v, t->x), (int)vy(v, t->y), (int)(3 * zoom + 0.5f),
                  (int)(t->h * zoom), nf_fade(neon, a));
    DrawRectangle((int)vx(v, t->x + t->w - 3.0f), (int)vy(v, t->y),
                  (int)(3 * zoom + 0.5f), (int)(t->h * zoom),
                  nf_fade(neon, (u8)(a * 0.7f)));
    // v5: bright roofline neon on EVERY tier — the cyberpunk silhouette
    for (int ti = 0; ti < nTiers; ti++) {
        const Tier *tt = &tiers[ti];
        DrawRectangle((int)vx(v, tt->x), (int)vy(v, tt->y),
                      (int)(tt->w * zoom), (int)nf_maxf(1.0f, 3.4f * zoom),
                      nf_fade(neon, (u8)(a * 1.25f)));
    }
    // horizontal cap under the first setback
    if (nTiers > 1) {
        DrawRectangle((int)vx(v, t->x), (int)vy(v, t->y + t->h - 3.0f),
                      (int)(t->w * zoom), (int)(3 * zoom + 0.5f),
                      nf_fade(neon, (u8)(a * 1.25f)));
    }
}
// ---------------------------------------------------------------------------
// v4 SHAPE BODIES: each scenery's skyline character. Called INSTEAD of the
// tiered facade for silhouette shapes (stalks, stacks, domes, spires); the
// boxy shapes (refinery, water tower, container block) still use the tier
// facade and add their flavor on top (see draw_shape_tops).
//
// Budget: every shape stays under ~24 primitives.
static void draw_shape_body(const Building *b, const District *d, const Tier *t,
                            f32 time, const Env *env, f32 dl, const View *v) {
    f32 zoom = v->zoom;
    f32 x0 = vx(v, t->x), wT = t->w * zoom, hT = t->h * zoom;
    f32 yBase = vy(v, t->y + t->h), yTop = vy(v, t->y);
    f32 cx = x0 + wT * 0.5f;
    (void)d;

    switch (b->shape) {
    case BSHAPE_STALK_DISC:
    case BSHAPE_STALK_RING: {
        // thin stalk + disc / ring crown
        f32 stalkW = nf_maxf(3.0f, wT * 0.55f);
        Color stalk = scenery_remap_facade((Color){ 168, 182, 196, 255 });
        DrawRectangle((int)(cx - stalkW * 0.5f), (int)yTop,
                      (int)stalkW + 1, (int)(yBase - yTop), stalk);
        // stalk light strip
        f32 lt = (0.55f + 0.45f * env->windows) * dl;
        DrawRectangle((int)(cx - stalkW * 0.5f), (int)yTop,
                      (int)nf_maxf(1.0f, stalkW * 0.18f),
                      (int)(yBase - yTop),
                      nf_fade((Color){ 200, 245, 255, 255 }, (u8)(120 * lt)));
        // skybridge stubs every ~500px
        for (f32 ly = t->y + 260.0f; ly < t->y + t->h - 160.0f; ly += 520.0f) {
            DrawRectangle((int)(cx - 90.0f * zoom), (int)vy(v, ly),
                          (int)(180.0f * zoom), (int)nf_maxf(2.0f, 5.0f * zoom),
                          nf_fade(stalk, 190));
        }
        f32 r = wT * 0.5f + 34.0f * zoom;   // crown wider than the stalk
        if (b->shape == BSHAPE_STALK_DISC) {
            Color glass = scenery_remap_facade((Color){ 205, 225, 232, 255 });
            DrawEllipse((int)cx, (int)(yTop + r * 0.35f), (int)r,
                        (int)(r * 0.42f), glass);
            // window dots along the disc
            if (zoom >= 0.5f && env->windows > 0.15f) {
                Color wc = nf_fade((Color){ 160, 245, 235, 255 },
                                   (u8)(215 * env->windows * dl));
                int dots = (int)(r / (7.0f * zoom));
                if (dots > 26) dots = 26;
                for (int k = 0; k < dots; k++) {
                    f32 a = (k + 0.5f) / (f32)dots * PI;
                    DrawRectangle((int)(cx - cosf(a) * r * 0.9f),
                                  (int)(yTop + r * 0.35f - sinf(a) * r * 0.34f),
                                  (int)nf_maxf(1, (int)(2.4f * zoom)),
                                  (int)nf_maxf(1, (int)(3.4f * zoom)), wc);
                }
            }
        } else {
            // open ring crown
            Color ring = scenery_remap_facade((Color){ 190, 236, 244, 255 });
            DrawCircleLines((int)cx, (int)(yTop + r * 0.6f), (int)r, ring);
            DrawCircleLines((int)cx, (int)(yTop + r * 0.6f),
                            (int)(r * 0.8f), nf_fade(ring, 130));
            // slowly rotating hub light
            f32 a = time * 0.4f + (b->seed % 97);
            DrawRectangle((int)(cx + cosf(a) * r * 0.9f) - 1,
                          (int)(yTop + r * 0.6f + sinf(a) * r * 0.9f) - 1,
                          (int)nf_maxf(2, (int)(3.0f * zoom)),
                          (int)nf_maxf(2, (int)(3.0f * zoom)),
                          nf_fade((Color){ 120, 230, 255, 255 },
                                  (u8)(235 * env->neon * dl)));
        }
        break;
    }
    case BSHAPE_STACK: {
        // tapering smokestack with hazard bands, beacon and smoke
        f32 wTop = nf_maxf(2.5f, wT * 0.62f);
        Color body = scenery_remap_facade((Color){ 88, 62, 44, 255 });
        DrawTriangle((Vector2){ x0, yBase }, (Vector2){ x0 + wT, yBase },
                     (Vector2){ cx + wTop * 0.5f, yTop }, body);
        DrawTriangle((Vector2){ x0, yBase }, (Vector2){ cx + wTop * 0.5f, yTop },
                     (Vector2){ cx - wTop * 0.5f, yTop }, body);
        // hazard bands
        for (int k = 0; k < 3; k++) {
            f32 by = t->y + t->h * (0.25f + k * 0.22f);
            f32 bw = nf_lerpf(wT, wTop, 0.25f + k * 0.22f);
            DrawRectangle((int)(cx - bw * 0.5f), (int)vy(v, by),
                          (int)bw, (int)nf_maxf(1.0f, 6.0f * zoom),
                          nf_fade((Color){ 210, 140, 50, 255 }, 160));
        }
        // red aviation beacon
        bool on = fmodf(time * 0.9f + (b->seed % 31) * 0.37f, 1.8f) < 0.8f;
        if (on)
            DrawCircle((int)cx, (int)(yTop - 3), nf_maxf(2.0f, 3.2f * zoom),
                       nf_fade((Color){ 255, 60, 40, 255 },
                               (u8)(235 * env->neon * dl)));
        // drifting smoke (stateless rise from the seed + time)
        if (zoom >= 0.4f)
            for (int k = 0; k < 3; k++) {
                f32 ph = fmodf(time * 0.10f + (b->seed % 13) * 0.33f + k * 0.37f, 1.0f);
                f32 sr = (7.0f + ph * 26.0f) * zoom;
                DrawCircle((int)(cx + sinf(time * 0.7f + k * 2.1f) * 9.0f * zoom),
                           (int)(yTop - ph * 120.0f * zoom), sr,
                           nf_fade((Color){ 70, 60, 54, 255 },
                                   (u8)(90 * (1.0f - ph))));
            }
        break;
    }
    case BSHAPE_COOLING: {
        // cooling tower: waist silhouette + steam plume
        f32 wWaist = wT * 0.62f, wMouth = wT * 0.86f;
        f32 yWaist = yBase - hT * 0.42f;
        Color body = scenery_remap_facade((Color){ 96, 84, 72, 255 });
        DrawTriangle((Vector2){ x0, yBase },
                     (Vector2){ x0 + (wT - wWaist) * 0.5f, yWaist },
                     (Vector2){ cx - wWaist * 0.5f, yWaist }, body);
        DrawTriangle((Vector2){ x0, yBase }, (Vector2){ cx - wWaist * 0.5f, yWaist },
                     (Vector2){ cx - wWaist * 0.5f, yWaist }, body);
        DrawTriangle((Vector2){ x0 + wT, yBase },
                     (Vector2){ x0 + wT - (wT - wWaist) * 0.5f, yWaist },
                     (Vector2){ cx + wWaist * 0.5f, yWaist }, body);
        // upper cone (mouth wider than waist)
        DrawTriangle((Vector2){ cx - wWaist * 0.5f, yWaist },
                     (Vector2){ cx - wMouth * 0.5f, yTop },
                     (Vector2){ cx + wMouth * 0.5f, yTop }, body);
        DrawTriangle((Vector2){ cx - wWaist * 0.5f, yWaist },
                     (Vector2){ cx + wMouth * 0.5f, yTop },
                     (Vector2){ cx + wWaist * 0.5f, yWaist }, body);
        // vertical ribs
        if (zoom >= 0.5f)
            for (int k = -2; k <= 2; k++)
                DrawLine((int)(cx + k * wT * 0.16f), (int)yBase,
                         (int)(cx + k * wWaist * 0.24f), (int)yTop,
                         nf_fade(BLACK, 70));
        // steam plume
        for (int k = 0; k < 3; k++) {
            f32 ph = fmodf(time * 0.12f + (b->seed % 17) * 0.41f + k * 0.31f, 1.0f);
            DrawCircle((int)(cx + sinf(time * 0.5f + k * 1.7f) * 12.0f * zoom),
                       (int)(yTop - ph * 150.0f * zoom),
                       (9.0f + ph * 30.0f) * zoom,
                       nf_fade((Color){ 200, 195, 188, 255 },
                               (u8)(80 * (1.0f - ph))));
        }
        break;
    }
    case BSHAPE_DOME: {
        // v5 GLASS DOME: bright rim, meridian ribs + latitude rings, a
        // translucent teal gradient (pale top -> deep base), specular
        // highlight arcs and a lit interior with tiny buildings + trees.
        f32 r = wT * 0.5f;
        f32 cy2 = yBase - r;
        // glass body: two-tone — the upper hemisphere catches the sky
        Color glassTop = (Color){ 172, 226, 236, 255 };
        Color glassBot = (Color){ 54, 132, 158, 255 };
        glassTop = scenery_remap_facade(glassTop);
        glassBot = scenery_remap_facade(glassBot);
        DrawCircle((int)cx, (int)cy2, (int)r, glassBot);
        DrawCircle((int)cx, (int)cy2, (int)(r * 0.82f), glassTop);
        DrawCircle((int)cx, (int)cy2, (int)(r * 0.60f), glassBot);
        // interior: tiny lit buildings, trees and light dots (hash-stable)
        f32 lt = env->windows * dl;
        if (zoom >= 0.35f) {
            for (int k = 0; k < 12; k++) {
                u32 hsh = nf_hash_u32(b->seed + (u32)k * 2654435761u);
                f32 bx = cx + (((hsh & 63) - 32) / 32.0f) * r * 0.74f;
                f32 bh = (14.0f + (hsh >> 8 & 63) * 0.5f) * zoom;
                f32 bw = (7.0f + (hsh >> 14 & 15) * 0.55f) * zoom;
                // buildings cluster toward the center (perspective)
                f32 toward = 1.0f - fabsf(bx - cx) / (r * 0.9f);
                bh *= 0.55f + 0.45f * toward;
                DrawRectangle((int)bx, (int)(yBase - bh), (int)bw + 1,
                              (int)bh + 1,
                              nf_fade((Color){ 255, 236, 190, 255 },
                                      (u8)(165 * lt)));
                // some rooftops carry trees (dark green blobs on stalks)
                if (((hsh >> 4) & 7) < 4 && zoom >= 0.55f) {
                    DrawCircle((int)(bx + bw * 0.5f), (int)(yBase - bh - 3 * zoom),
                               nf_maxf(1.5f, 3.4f * zoom),
                               nf_fade((Color){ 60, 190, 120, 255 },
                                       (u8)(200 * (0.3f + 0.7f * lt))));
                }
            }
            // scattered warm light dots between the buildings
            for (int k = 0; k < 7; k++) {
                u32 hsh = nf_hash_u32(b->seed + 777u + (u32)k * 917u);
                DrawPixel((int)(cx + (((hsh & 63) - 32) / 32.0f) * r * 0.8f),
                          (int)(yBase - 8.0f - ((hsh >> 6) & 63) * 0.30f * zoom),
                          nf_fade((Color){ 255, 224, 160, 255 },
                                  (u8)(210 * lt)));
            }
        }
        // frame: meridian ribs + latitude rings (the visible structure)
        Color rib = (Color){ 214, 238, 246, 255 };
        rib = scenery_remap_facade(rib);
        for (int k = -2; k <= 2; k++) {
            f32 rx = cx + k * r * 0.42f;
            DrawLineEx((Vector2){ rx, yBase - r * 0.06f },
                       (Vector2){ cx + k * r * 0.26f, yBase - r * 1.86f },
                       nf_maxf(1.0f, 2.6f * zoom),
                       nf_fade(rib, (u8)(190 * (0.35f + 0.65f * lt))));
        }
        for (int k = 1; k <= 3; k++) {
            f32 ringR = r * (1.0f - k * 0.22f);
            DrawCircleLines((int)cx, (int)cy2, (int)(ringR * 0.99f),
                             nf_fade(rib, (u8)(90 * (0.35f + 0.65f * lt))));
        }
        // bright rim line — the dome edge that reads at a glance
        DrawCircleLines((int)cx, (int)cy2, (int)(r * 1.005f),
                        nf_fade((Color){ 232, 250, 255, 255 },
                                (u8)(235 * (0.30f + 0.70f * lt))));
        // specular highlight: two arcs on the upper-left glass
        DrawCircleLines((int)(cx - r * 0.26f), (int)(cy2 - r * 0.30f),
                        (int)(r * 0.55f),
                        nf_fade((Color){ 240, 252, 255, 255 },
                                (u8)(150 * (0.30f + 0.70f * lt))));
        DrawCircleLines((int)(cx - r * 0.20f), (int)(cy2 - r * 0.22f),
                        (int)(r * 0.40f),
                        nf_fade((Color){ 240, 252, 255, 255 },
                                (u8)(90 * (0.30f + 0.70f * lt))));
        // base ring podium
        DrawRectangle((int)(cx - r * 1.06f), (int)yBase - (int)nf_maxf(2.0f, 7.0f * zoom),
                      (int)(r * 2.12f) + 1, (int)nf_maxf(2.0f, 7.0f * zoom),
                      scenery_remap_facade((Color){ 126, 134, 148, 255 }));
        break;
    }
    case BSHAPE_ICE_SPIRE: {
        // hex ice spire with a bright edge
        Color ice = scenery_remap_facade((Color){ 198, 222, 240, 255 });
        Vector2 p0 = { cx - wT * 0.5f, yBase };
        Vector2 p1 = { cx - wT * 0.34f, yTop + hT * 0.10f };
        Vector2 p2 = { cx + wT * 0.34f, yTop + hT * 0.10f };
        Vector2 p3 = { cx + wT * 0.5f, yBase };
        Vector2 tip = { cx, yTop };
        DrawTriangle(p0, p1, tip, ice);
        DrawTriangle(p1, p2, tip, nf_lerp_color(ice, BLACK, 0.18f));
        DrawTriangle(p2, p3, tip, nf_lerp_color(ice, BLACK, 0.34f));
        DrawTriangle(p0, p3, p2, ice);
        // bright left edge + window dots
        DrawLineEx((Vector2){ p0.x, p0.y }, tip, nf_maxf(1.0f, 2.2f * zoom),
                   nf_fade((Color){ 235, 248, 255, 255 },
                           (u8)(190 * (0.4f + 0.6f * env->windows))));
        if (zoom >= 0.5f && env->windows > 0.15f) {
            Color wc = nf_fade((Color){ 190, 235, 255, 255 },
                               (u8)(210 * env->windows * dl));
            for (int k = 0; k < 6; k++) {
                u32 hsh = nf_hash_u32(b->seed + (u32)k * 917u);
                f32 fy = t->y + t->h * (0.2f + ((hsh & 31) / 31.0f) * 0.7f);
                f32 fw = wT * (0.5f - fy * 0.0f);
                DrawRectangle((int)(cx - fw * 0.2f + ((hsh >> 5 & 15) - 8) * zoom),
                              (int)vy(v, fy), (int)nf_maxf(1.0f, 3.0f * zoom),
                              (int)nf_maxf(1.0f, 4.0f * zoom), wc);
            }
        }
        break;
    }
    default:
        break;
    }
}

// flavor on top of the boxy shapes (drawn after the tier facade)
static void draw_shape_tops(const Building *b, const Tier *top, f32 time,
                            const Env *env, f32 dl, const View *v) {
    f32 zoom = v->zoom;
    (void)env;
    switch (b->shape) {
    case BSHAPE_REFINERY: {
        // roof pipe rack + tanks + a flare stack
        f32 rx = top->x, rw = top->w, ry = top->y;
        for (int k = 0; k < 3; k++)
            DrawRectangle((int)vx(v, rx + 6), (int)vy(v, ry - 10.0f - k * 7.0f),
                          (int)(rw * zoom * 0.94f),
                          (int)nf_maxf(1.0f, 4.5f * zoom),
                          scenery_remap_facade((Color){ 96, 72, 50, 255 }));
        u32 hsh = nf_hash_u32(b->seed + 77u);
        if ((hsh & 3) != 0) {
            f32 tw = 26.0f + (hsh & 15);
            DrawRectangle((int)vx(v, rx + rw * 0.15f), (int)vy(v, ry - 34.0f),
                          (int)(tw * zoom), (int)(26.0f * zoom),
                          scenery_remap_facade((Color){ 110, 88, 62, 255 }));
            DrawRectangle((int)vx(v, rx + rw * 0.15f + tw * 0.35f),
                          (int)vy(v, ry - 46.0f), (int)(tw * 0.3f * zoom),
                          (int)(12.0f * zoom),
                          scenery_remap_facade((Color){ 130, 104, 74, 255 }));
        }
        if (dl > 0.4f && zoom >= 0.45f) {
            // flare: a flickering flame
            f32 fx = vx(v, rx + rw * 0.8f);
            f32 fy = vy(v, ry - 26.0f);
            f32 fl = 0.6f + 0.4f * sinf(time * 9.0f + (b->seed % 31));
            DrawCircle((int)fx, (int)(fy - 4.0f * zoom), 3.5f * zoom * fl,
                       (Color){ 255, 150, 40, 170 });
            DrawCircle((int)fx, (int)(fy - 7.0f * zoom), 5.5f * zoom * fl,
                       (Color){ 255, 90, 20, 70 });
        }
        break;
    }
    case BSHAPE_CRANE_BLDG: {
        // container stripes: colored box rows
        static const Color BOX[5] = {
            { 168, 72, 48, 255 }, { 72, 108, 138, 255 }, { 156, 138, 60, 255 },
            { 96, 128, 96, 255 }, { 140, 88, 120, 255 },
        };
        if (zoom < 0.45f) break;
        for (int row = 0; row < 3; row++) {
            f32 cy2 = top->y + 8.0f + row * 16.0f;
            for (f32 cxx = top->x + 8.0f; cxx < top->x + top->w - 24.0f; cxx += 26.0f) {
                u32 hsh = nf_hash_u32(b->seed + (u32)(cxx * 0.13f) + row * 31u);
                if (((hsh >> 3) & 3) == 0) continue;
                DrawRectangle((int)vx(v, cxx), (int)vy(v, cy2),
                              (int)(22.0f * zoom), (int)(13.0f * zoom),
                              nf_fade(BOX[hsh % 5], 235));
            }
        }
        break;
    }
    case BSHAPE_WATER_TOWER: {
        // pier legs sinking into the water (harbor)
        Color pier = scenery_remap_facade((Color){ 70, 66, 62, 255 });
        for (int k = 0; k < 3; k++) {
            f32 px = top->x + top->w * (0.2f + k * 0.3f);
            DrawRectangle((int)vx(v, px), (int)vy(v, NF_Y_BUILD_BASE),
                          (int)nf_maxf(2.0f, 8.0f * zoom),
                          (int)(52.0f * zoom), pier);
        }
        break;
    }
    default:
        break;
    }
}
// ---------------------------------------------------------------------------
// Corp logo on the facade (megatowers: big center mark; others: small corner).
static void draw_logo(const Building *b, const World *w, const Env *env, f32 dl,
                      f32 zoom, const View *v) {
    if (!b->logoSide) return;
    const District *d = &w->districts[b->district];
    f32 cx = b->x + b->w * (b->isMega ? 0.5f : 0.16f);
    f32 cy = b->y + (b->isMega ? b->h * 0.16f : b->h * 0.14f);
    f32 size = (b->isMega ? 74.0f : 17.0f) * zoom;
    corps_draw_logo(d->corpIndex, vx(v, cx), vy(v, cy), size,
                    nf_fade(corps_get(d->corpIndex)->primary, (u8)(235.0f * env->neon * dl)), env->neon);
}
// ---------------------------------------------------------------------------
// FOUNDRY pipe bridges: horizontal pipe runs connecting neighboring
// refinery/cooling buildings across their (narrow) gaps. Deterministic per
// pair seed; skipped for stacks and domes.
void buildings_draw_pipes(const World *w, const CameraState *cam,
                           int screenW, int screenH, f32 time) {
    if (scenery_current() != 2) return;
    WorldRect vis = cam_visible_rect(cam, NF_PARALLAX_MAIN, screenW, screenH);
    f32 x0 = vis.x - 120.0f, x1 = vis.x + vis.w + 120.0f;
    View view = { { screenW * 0.5f - cam->x * cam->zoom,
                    screenH * 0.5f - cam->y * cam->zoom }, cam->zoom };
    const View *v = &view;
    f32 zoom = cam->zoom;

    int lo = 0, hi = w->buildingCount;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (w->buildings[mid].x + 900.0f < x0) lo = mid + 1;
        else hi = mid;
    }
    for (int i = lo; i + 1 < w->buildingCount; i++) {
        const Building *a = &w->buildings[i];
        const Building *b = &w->buildings[i + 1];
        if (a->x > x1) break;
        if (a->shape == BSHAPE_STACK || b->shape == BSHAPE_STACK) continue;
        if (a->shape == BSHAPE_DOME || b->shape == BSHAPE_DOME) continue;
        f32 gap = b->x - (a->x + a->w);
        if (gap < 8.0f || gap > 220.0f) continue;
        f32 hMin = nf_maxf(a->y, b->y);
        if (hMin > NF_Y_BUILD_BASE - 120.0f) continue;   // too low to matter
        u32 hsh = nf_hash_u32(a->seed ^ b->seed);
        if ((hsh & 3) == 0) continue;                    // not every gap
        Color pipe = (Color){ 84, 64, 46, 255 };
        for (int k = 0; k < 3; k++) {
            f32 py = hMin + 90.0f + k * 46.0f + (hsh >> (4 + k * 3) & 7) * 9.0f;
            if (py > NF_Y_BUILD_BASE - 60.0f) break;
            DrawRectangle((int)vx(v, a->x + a->w - 6.0f), (int)vy(v, py),
                          (int)((gap + 12.0f) * zoom),
                          (int)nf_maxf(2.0f, 7.0f * zoom), pipe);
            DrawRectangle((int)vx(v, a->x + a->w + gap * 0.5f), (int)vy(v, py - 3.0f),
                          (int)nf_maxf(2.0f, 9.0f * zoom),
                          (int)nf_maxf(2.0f, 13.0f * zoom), pipe);
        }
        // a valve wheel blinking on some bridges
        if ((hsh & 7) == 1) {
            f32 vy2 = hMin + 130.0f;
            bool on = fmodf(time * 1.1f + (hsh & 15) * 0.4f, 1.8f) < 0.8f;
            DrawCircle((int)vx(v, a->x + a->w + gap * 0.5f), (int)vy(v, vy2),
                       nf_maxf(2.0f, 4.0f * zoom),
                       on ? (Color){ 255, 140, 60, 235 }
                          : (Color){ 110, 60, 30, 120 });
        }
    }
}

// ---------------------------------------------------------------------------
// Main entry.
void buildings_draw(const World *w, const CameraState *cam, int screenW, int screenH,
                    f32 time, const Env *env) {
    WorldRect vis = cam_visible_rect(cam, NF_PARALLAX_MAIN, screenW, screenH);
    f32 x0 = vis.x - 60.0f;
    f32 x1 = vis.x + vis.w + 60.0f;
    // binary search: first building that could reach into view
    // (900 covers the widest generated building)
    int lo = 0, hi = w->buildingCount;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (w->buildings[mid].x + 900.0f < x0) lo = mid + 1;
        else hi = mid;
    }
    View view = { { screenW * 0.5f - cam->x * cam->zoom,
                    screenH * 0.5f - cam->y * cam->zoom }, cam->zoom };
    const View *v = &view;
    f32 zoom = cam->zoom;
    const SceneryDef *sc = scenery_active();
    for (int i = lo; i < w->buildingCount; i++) {
        const Building *b = &w->buildings[i];
        if (b->x > x1) break;
        const District *d = &w->districts[b->district];
        nf_stats_add(NF_ST_BUILDINGS, 1);
        Tier tiers[3];
        int nTiers = build_tiers(b, tiers, 3);
        if (nTiers == 0) continue;
        f32 dl = env->districtLight[b->district];

        // v4 shape bodies: silhouette shapes replace the tiered facade
        if (b->shape == BSHAPE_STALK_DISC || b->shape == BSHAPE_STALK_RING ||
            b->shape == BSHAPE_STACK || b->shape == BSHAPE_COOLING ||
            b->shape == BSHAPE_DOME || b->shape == BSHAPE_ICE_SPIRE) {
            draw_shape_body(b, d, &tiers[0], time, env, dl, v);
            // foundation: the shape visibly stands on the ground
            {
                f32 fy = NF_Y_BUILD_BASE;
                f32 fh = 155.0f;
                DrawRectangle((int)vx(v, b->x + 3.0f), (int)vy(v, fy),
                              (int)((b->w - 6.0f) * zoom), (int)(fh * zoom + 1.0f),
                              (Color){ 30, 27, 33, 255 });
                DrawRectangle((int)vx(v, b->x - 4.0f), (int)vy(v, fy + fh - 16.0f),
                              (int)((b->w + 8.0f) * zoom), (int)(16.0f * zoom + 1.0f),
                              (Color){ 38, 34, 41, 255 });
                // v5: concrete pour joints + rebar speckle
                for (int jb = 1; jb < 4; jb++)
                    DrawRectangle((int)vx(v, b->x + 3.0f),
                                  (int)vy(v, fy + fh * jb / 4.0f),
                                  (int)((b->w - 6.0f) * zoom), 1,
                                  (Color){ 52, 48, 56, 255 });
            }
            draw_logo(b, w, env, dl, zoom, v);
            continue;
        }

        // Aerial perspective: each building takes a little of the horizon
        // color, a different amount per building so the row reads as
        // staggered depths instead of one flat slab wall. Fog raises it.
        f32 bHaze = 0.05f + bhash01(b->seed, 999u) * 0.12f + env->fog * 0.30f;
        Color fac0 = nf_lerp_color(d->facade[0], env->sky[2], bHaze);
        Color fac2 = nf_lerp_color(d->facade[2], env->sky[2], bHaze * 1.2f);
        fac0 = scenery_remap_facade(fac0);
        fac2 = scenery_remap_facade(fac2);
        // facade: each tier a vertical gradient of the district tones
        for (int t = 0; t < nTiers; t++) {
            DrawRectangleGradientV((int)vx(v, tiers[t].x), (int)vy(v, tiers[t].y),
                                   (int)(tiers[t].w * zoom), (int)(tiers[t].h * zoom),
                                   fac0, fac2);
            // darker side edge for depth
            DrawRectangle((int)vx(v, tiers[t].x + tiers[t].w - 4.0f),
                          (int)vy(v, tiers[t].y), (int)(4 * zoom + 0.5f),
                          (int)(tiers[t].h * zoom), nf_fade(BLACK, 90));
        }
        // facade relief: vertical fins ...
        if (zoom >= 0.5f && b->w >= 120.0f) {
            Color finCol = nf_lerp_color(d->facade[1],
                                         (Color){ 210, 220, 235, 255 }, 0.10f);
            int fins = 1 + (int)(bhash01(b->seed, 313u) * 3.0f);
            for (int f = 0; f < fins; f++) {
                f32 fx = b->x + b->w * (0.18f + 0.64f * bhash01(b->seed, 414u + (u32)f * 7u));
                DrawRectangle((int)vx(v, fx), (int)vy(v, tiers[0].y),
                              (int)(4.0f * zoom + 0.5f),
                              (int)(tiers[0].h * zoom),
                              nf_fade(finCol, 120));
            }
            // ... and floor ledges every ~90px (a subtle horizontal rhythm)
            Color ledgeCol = nf_fade(BLACK, 70);
            for (int t = 0; t < nTiers; t++) {
                for (f32 ly = tiers[t].y + 90.0f;
                     ly < tiers[t].y + tiers[t].h - 24.0f; ly += 90.0f) {
                    DrawRectangle((int)vx(v, tiers[t].x + 2.0f), (int)vy(v, ly),
                                  (int)((tiers[t].w - 4.0f) * zoom),
                                  (int)(2.0f * zoom + 0.5f), ledgeCol);
                }
            }
        }
        // storefront glow: a lit shopfront band just above the street
        {
            f32 sfY = NF_Y_BUILD_BASE - 205.0f;
            f32 sdl = env->districtLight[b->district];
            Color sTint = sc->windowTint.a != 0 ? sc->windowTint : d->windowTint;
            DrawRectangle((int)vx(v, b->x + 5.0f), (int)vy(v, sfY),
                          (int)((b->w - 10.0f) * zoom), (int)(62.0f * zoom + 0.5f),
                          nf_fade(sTint, (u8)(34.0f * env->windows * sdl)));
        }
        // scenery-specific facade flavor
        if (zoom >= 0.5f) {
            if (sc->buildingStyle == SC_BUILDING_RUSTY) {
                // foundry: vertical service pipes on the facade
                Color pipe = (Color){ 70, 46, 30, 255 };
                for (int pf = 0; pf < 2; pf++) {
                    f32 px = b->x + b->w * (pf ? 0.78f : 0.22f);
                    DrawRectangle((int)vx(v, px), (int)vy(v, tiers[0].y + 8.0f),
                                  (int)(5.0f * zoom + 0.5f),
                                  (int)(tiers[0].h * zoom * 0.9f), pipe);
                    DrawRectangle((int)vx(v, px - 2.0f), (int)vy(v, tiers[0].y + 30.0f),
                                  (int)(9.0f * zoom + 0.5f), (int)(6.0f * zoom + 0.5f),
                                  pipe);
                }
            } else if (sc->buildingStyle == SC_BUILDING_GLASS) {
                // orbital: horizontal glass band seams (clean, light)
                for (int gb = 0; gb < 3; gb++) {
                    f32 gy = tiers[0].y + tiers[0].h * (0.22f + 0.26f * gb);
                    DrawRectangle((int)vx(v, tiers[0].x + 2.0f), (int)vy(v, gy),
                                  (int)((tiers[0].w - 4.0f) * zoom),
                                  (int)(2.5f * zoom + 0.5f),
                                  (Color){ 235, 244, 250, 110 });
                }
            } else if (sc->buildingStyle == SC_BUILDING_ICE) {
                // cryo: icicle fringe under the first setback
                if (nTiers > 1) {
                    for (f32 ixp = tiers[0].x; ixp < tiers[0].x + tiers[0].w - 4.0f;
                         ixp += 26.0f) {
                        f32 ih = 6.0f + 8.0f * bhash01(b->seed, (u32)ixp);
                        DrawTriangle((Vector2){ vx(v, ixp), vy(v, tiers[0].y + tiers[0].h) },
                                     (Vector2){ vx(v, ixp + 10.0f), vy(v, tiers[0].y + tiers[0].h) },
                                     (Vector2){ vx(v, ixp + 5.0f),
                                                vy(v, tiers[0].y + tiers[0].h + ih * zoom) },
                                     (Color){ 225, 240, 252, 150 });
                    }
                }
            } else if (sc->buildingStyle == SC_BUILDING_WATERLINE) {
                // harbor: dark waterline stain at the building base
                DrawRectangle((int)vx(v, b->x + 1.0f),
                              (int)vy(v, NF_Y_BUILD_BASE - 70.0f),
                              (int)((b->w - 2.0f) * zoom),
                              (int)(70.0f * zoom + 1.0f),
                              (Color){ 10, 22, 34, 120 });
            }
        }
        // foundation: plinth from the base line into the soil. The street
        // structure draws over the upper part, so only the section below the
        // asphalt is visible — the building visibly stands on the ground.
        {
            f32 fy = NF_Y_BUILD_BASE;
            f32 fh = 155.0f;   // base .. soil
            DrawRectangle((int)vx(v, b->x + 3.0f), (int)vy(v, fy),
                          (int)((b->w - 6.0f) * zoom), (int)(fh * zoom + 1.0f),
                          (Color){ 30, 27, 33, 255 });
            DrawRectangle((int)vx(v, b->x + 3.0f), (int)vy(v, fy),
                          (int)(3.0f * zoom + 0.5f), (int)(fh * zoom + 1.0f),
                          (Color){ 47, 43, 52, 255 });
            // footing slab at the bottom of the foundation
            DrawRectangle((int)vx(v, b->x - 4.0f), (int)vy(v, fy + fh - 16.0f),
                          (int)((b->w + 8.0f) * zoom), (int)(16.0f * zoom + 1.0f),
                          (Color){ 38, 34, 41, 255 });
        }
        for (int t = 0; t < nTiers; t++) {
            draw_windows(b, &tiers[t], d, time, env, dl, zoom, v);
        }
        // winter snow cap on the top tier
        if (env->winter > 0.5f && tiers[nTiers - 1].w > 20.0f) {
            Tier *top = &tiers[nTiers - 1];
            DrawRectangle((int)vx(v, top->x), (int)vy(v, top->y),
                          (int)(top->w * zoom), (int)(3.5f * zoom + 0.5f),
                          (Color){ 235, 242, 252, 205 });
        }
        if (b->hasNeon) draw_neon(b, tiers, nTiers, d, env, dl, zoom, v);
        if (sc->buildingStyle == SC_BUILDING_ICE) {
            // ice-spire caps on every tower + permanent snow line
            Tier *top = &tiers[nTiers - 1];
            DrawRectangle((int)vx(v, top->x), (int)vy(v, top->y),
                          (int)(top->w * zoom), (int)(4.5f * zoom + 0.5f),
                          (Color){ 240, 247, 255, 225 });
            f32 sxp = top->x + top->w * 0.5f;
            DrawLineEx((Vector2){ vx(v, sxp), vy(v, top->y) },
                       (Vector2){ vx(v, sxp), vy(v, top->y - 70.0f) }, 2.5f * zoom,
                       (Color){ 190, 215, 240, 255 });
        }
        draw_roof(b, &tiers[nTiers - 1], d, time, env, dl, zoom, v);
        if (sc->buildingStyle == SC_BUILDING_RUSTY &&
            (b->seed & 7) == 0 && env->districtLight[b->district] > 0.5f) {
            // flare stack: a flickering flame on some foundry roofs
            Tier *top = &tiers[nTiers - 1];
            f32 fx = vx(v, top->x + top->w * 0.5f);
            f32 fy = vy(v, top->y - 26.0f);
            f32 fl = 0.6f + 0.4f * sinf(time * 9.0f + (b->seed % 31));
            DrawRectangle((int)fx, (int)fy, 2, 2, (Color){ 255, 240, 160, 240 });
            DrawCircle((int)fx, (int)(fy - 3.0f), 3.5f * zoom * fl,
                       (Color){ 255, 150, 40, 170 });
            DrawCircle((int)fx, (int)(fy - 6.0f), 5.5f * zoom * fl,
                       (Color){ 255, 90, 20, 70 });
        }
        draw_shape_tops(b, &tiers[nTiers - 1], time, env, dl, v);
        draw_logo(b, w, env, dl, zoom, v);
    }
}

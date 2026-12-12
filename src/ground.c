// ---------------------------------------------------------------------------
// ground.c — the underground: rock strata, pipes, tunnels, sewer lights.
//
// Everything is stateless and derived from position hashes, so it is
// deterministic per seed and free of per-frame allocation. Only the visible
// x-range is drawn. The strata run from NF_SOIL_Y down to the bottom of the
// world; buildings draw their foundations on top of this layer.
// ---------------------------------------------------------------------------
#include "ground.h"
#include "environment.h"
#include "scenery.h"

#include "raylib.h"

typedef struct { Vector2 origin; f32 zoom; } View;
static inline f32 vx(const View *v, f32 x) { return v->origin.x + x * v->zoom; }
static inline f32 vy(const View *v, f32 y) { return v->origin.y + y * v->zoom; }

// one rock stratum band: base tone + hash-speckled rubble dots
static void draw_stratum(const View *v, f32 y, f32 h, Color col, f32 x0, f32 x1) {
    DrawRectangle((int)vx(v, x0), (int)vy(v, y),
                  (int)((x1 - x0) * v->zoom), (int)(h * v->zoom + 1.0f), col);
    // rubble: a few 2-3px dots per 60px cell, deterministic (skipped at the
    // lowest zooms — sub-pixel dots are invisible and cost hundreds of rects)
    if (v->zoom < 0.5f) return;
    i32 c0 = (i32)floorf(x0 / 60.0f), c1 = (i32)ceilf(x1 / 60.0f);
    for (i32 c = c0; c <= c1; c++) {
        u32 hsh = nf_hash_u32((u32)c * 2654435761u);
        for (int k = 0; k < 3; k++) {
            u32 hh = nf_hash_u32(hsh + (u32)k * 917u);
            f32 px = c * 60.0f + (hh & 63) * 0.95f;
            if (px < x0 || px > x1) continue;
            f32 py = y + 4.0f + ((hh >> 6) & 63) * (h - 12.0f) / 64.0f;
            int s = 2 + (int)((hh >> 12) & 1);
            DrawRectangle((int)vx(v, px), (int)vy(v, py),
                          (int)(s * v->zoom + 0.5f) + 1,
                          (int)(s * v->zoom + 0.5f) + 1,
                          nf_fade(col, 255));
        }
    }
}

// horizontal service pipe with joint rings every ~180px
static void draw_pipe(const View *v, f32 y, f32 x0, f32 x1, Color col) {
    f32 z = v->zoom;
    DrawRectangle((int)vx(v, x0), (int)vy(v, y),
                  (int)((x1 - x0) * z), (int)(8 * z + 1.0f), col);
    // top highlight for a cylinder feel
    DrawRectangle((int)vx(v, x0), (int)vy(v, y),
                  (int)((x1 - x0) * z), (int)(2 * z + 0.5f),
                  nf_fade((Color){ 200, 210, 225, 255 }, 40));
    i32 j0 = (i32)floorf(x0 / 180.0f), j1 = (i32)ceilf(x1 / 180.0f);
    for (i32 j = j0; j <= j1; j++) {
        f32 jx = j * 180.0f + 60.0f;
        if (jx < x0 || jx > x1) continue;
        DrawRectangle((int)vx(v, jx), (int)vy(v, y - 1.5f),
                      (int)(5 * z + 0.5f), (int)(11 * z + 0.5f),
                      nf_fade(col, 255));
    }
}

// service tunnel: dark arch opening with an amber sewer light
static void draw_tunnel(const View *v, f32 x, f32 time, f32 light) {
    f32 z = v->zoom;
    // opening + arch
    DrawRectangle((int)vx(v, x), (int)vy(v, NF_SOIL_Y + 22.0f),
                  (int)(46 * z + 1.0f), (int)(30 * z + 1.0f),
                  (Color){ 8, 7, 10, 255 });
    DrawRectangle((int)vx(v, x + 4.0f), (int)vy(v, NF_SOIL_Y + 16.0f),
                  (int)(38 * z + 1.0f), (int)(8 * z + 1.0f),
                  (Color){ 8, 7, 10, 255 });
    // concrete rim
    DrawRectangle((int)vx(v, x - 3.0f), (int)vy(v, NF_SOIL_Y + 14.0f),
                  (int)(52 * z + 1.0f), (int)(3 * z + 1.0f),
                  (Color){ 62, 60, 70, 255 });
    // amber sewer light inside, gently pulsing
    f32 pulse = 0.8f + 0.2f * sinf(time * 1.7f + x * 0.013f);
    f32 lx = vx(v, x + 23.0f), ly = vy(v, NF_SOIL_Y + 28.0f);
    DrawRectangle((int)(lx - 8.0f * z), (int)(ly - 8.0f * z),
                  (int)(16 * z + 1.0f), (int)(16 * z + 1.0f),
                  nf_fade((Color){ 255, 176, 64, 255 }, (u8)(30 * light * pulse)));
    DrawRectangle((int)(lx - 3.0f * z), (int)(ly - 3.0f * z),
                  (int)(6 * z + 1.0f), (int)(6 * z + 1.0f),
                  nf_fade((Color){ 255, 186, 94, 255 }, (u8)(235 * light * pulse)));
    // grate at the bottom of the opening
    for (int g = 0; g < 4; g++)
        DrawRectangle((int)vx(v, x + 8.0f + g * 10.0f), (int)vy(v, NF_SOIL_Y + 50.0f),
                      (int)(3 * z + 0.5f), (int)(3 * z + 0.5f),
                      (Color){ 30, 28, 34, 255 });
}

void ground_draw_back(const World *w, const CameraState *cam,
                      int screenW, int screenH, f32 time, const Env *env) {
    WorldRect vis = cam_visible_rect(cam, NF_PARALLAX_MAIN, screenW, screenH);
    f32 x0 = vis.x - 80.0f, x1 = vis.x + vis.w + 80.0f;
    View v = { { screenW * 0.5f - cam->x * cam->zoom,
                 screenH * 0.5f - cam->y * cam->zoom }, cam->zoom };
    f32 z = v.zoom;
    (void)w;

    f32 soilBottom = NF_WORLD_H;
    f32 soilH = soilBottom - NF_SOIL_Y;

    // strata: four bands, darker toward the bottom; SUNKEN HARBOR replaces
    // them with deep water (the flooded city's sunken ground)
    const SceneryDef *sc = scenery_active();
    Color STRATA[4];
    if (sc->water) {
        STRATA[0] = (Color){ 16, 44, 64, 255 };
        STRATA[1] = (Color){ 11, 32, 50, 255 };
        STRATA[2] = (Color){ 7, 22, 38, 255 };
        STRATA[3] = (Color){ 4, 13, 26, 255 };
    } else {
        STRATA[0] = (Color){ 44, 36, 32, 255 };
        STRATA[1] = (Color){ 34, 28, 26, 255 };
        STRATA[2] = (Color){ 26, 22, 22, 255 };
        STRATA[3] = (Color){ 19, 16, 17, 255 };
    }
    for (int i = 0; i < 4; i++)
        STRATA[i] = scenery_remap_ground(STRATA[i]);
    f32 bandH = soilH / 4.0f;
    for (int i = 0; i < 4; i++)
        draw_stratum(&v, NF_SOIL_Y + i * bandH, bandH, STRATA[i], x0, x1);
    if (sc->water) {
        // faint light caustics in the deep water + submerged silhouettes
        for (int cb = 0; cb < 6; cb++) {
            f32 cy2 = NF_SOIL_Y + 30.0f + cb * 40.0f;
            DrawRectangle((int)vx(&v, x0), (int)vy(&v, cy2),
                          (int)((x1 - x0) * z), 1,
                          (Color){ 60, 130, 150, 26 });
        }
    }

    // faint horizontal seams between strata
    for (int i = 1; i < 4; i++)
        DrawRectangle((int)vx(&v, x0), (int)vy(&v, NF_SOIL_Y + i * bandH),
                      (int)((x1 - x0) * z), 1,
                      nf_fade((Color){ 60, 52, 48, 255 }, 90));

    // service tunnels with sewer lights
    i32 t0 = (i32)floorf(x0 / 1100.0f), t1 = (i32)ceilf(x1 / 1100.0f);
    for (i32 t = t0; t <= t1; t++) {
        u32 hsh = nf_hash_u32((u32)t * 2246822519u);
        f32 tx = t * 1100.0f + (hsh & 255);
        if (tx < x0 - 60.0f || tx > x1 + 60.0f) continue;
        int di = world_district_at(w, (f32)tx);
        draw_tunnel(&v, tx, time, env->districtLight[di]);
    }

    // pipe runs at three depths (culled like everything else)
    draw_pipe(&v, NF_SOIL_Y + 58.0f, x0, x1, (Color){ 58, 62, 76, 255 });
    draw_pipe(&v, NF_SOIL_Y + 70.0f, x0, x1, (Color){ 40, 43, 54, 255 });
    draw_pipe(&v, NF_SOIL_Y + 240.0f, x0, x1, (Color){ 66, 52, 44, 255 });
    draw_pipe(&v, NF_SOIL_Y + 348.0f, x0, x1, (Color){ 48, 50, 58, 255 });

    // vertical risers every ~2600px connecting the two shallow pipe runs
    i32 r0 = (i32)floorf(x0 / 2600.0f), r1 = (i32)ceilf(x1 / 2600.0f);
    for (i32 rr = r0; rr <= r1; rr++) {
        f32 rx = rr * 2600.0f + 700.0f;
        if (rx < x0 || rx > x1) continue;
        DrawRectangle((int)vx(&v, rx), (int)vy(&v, NF_SOIL_Y + 58.0f),
                      (int)(9 * z + 1.0f), (int)(160 * z + 1.0f),
                      (Color){ 46, 50, 62, 255 });
    }
}

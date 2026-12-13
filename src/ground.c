// ---------------------------------------------------------------------------
// ground.c — the underground: rock strata, pipes, tunnels, sewer lights.
//
// Everything is stateless and derived from position hashes, so it is
// deterministic per seed and free of per-frame allocation. Only the visible
// x-range is drawn. The strata run from NF_SOIL_Y down to the bottom of the
// world; buildings draw their foundations on top of this layer.
// ---------------------------------------------------------------------------
#include "ground.h"
#include "settings.h"
#include "environment.h"
#include "scenery.h"
#include "stats.h"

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

    f32 soilBottom = NF_WORLD_H;
    f32 soilH = soilBottom - NF_SOIL_Y;
    int scid = scenery_current();

    // strata: the per-scenery ground cross-section. SUNKEN HARBOR is deep
    // water, CRYO a frozen lake, TOXIC FOUNDRY dark slag with acid pools,
    // ORBITAL SKY CITY rides on clouds below the white promenade deck.
    Color STRATA[4];
    if (scid == 4) {           // harbor: water column
        STRATA[0] = (Color){ 16, 44, 64, 255 };
        STRATA[1] = (Color){ 11, 32, 50, 255 };
        STRATA[2] = (Color){ 7, 22, 38, 255 };
        STRATA[3] = (Color){ 4, 13, 26, 255 };
    } else if (scid == 3) {    // cryo: frozen lake / ice
        STRATA[0] = (Color){ 148, 186, 216, 255 };
        STRATA[1] = (Color){ 118, 158, 196, 255 };
        STRATA[2] = (Color){ 92, 132, 174, 255 };
        STRATA[3] = (Color){ 70, 106, 150, 255 };
    } else if (scid == 2) {    // foundry: slag + ore
        STRATA[0] = (Color){ 52, 34, 22, 255 };
        STRATA[1] = (Color){ 40, 26, 16, 255 };
        STRATA[2] = (Color){ 30, 19, 12, 255 };
        STRATA[3] = (Color){ 22, 14, 9, 255 };
    } else if (scid == 1) {    // orbital: promenade deck over clouds
        STRATA[0] = (Color){ 208, 216, 224, 255 };
        STRATA[1] = (Color){ 186, 198, 210, 255 };
        STRATA[2] = (Color){ 160, 175, 192, 255 };
        STRATA[3] = (Color){ 140, 156, 176, 255 };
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

    if (scid == 4) {
        // water: surface shimmer + neon reflections of the waterfront
        f32 surfY = NF_SOIL_Y;
        for (int ln = 0; ln < 7; ln++) {
            f32 ly = surfY + 6.0f + ln * 26.0f;
            DrawRectangle((int)vx(&v, x0), (int)vy(&v, ly),
                          (int)((x1 - x0) * z), 1,
                          (Color){ 70, 150, 170, 24 - ln * 3 });
        }
        if (z >= 0.4f) {
            for (f32 rx = floorf(x0 / 260.0f) * 260.0f; rx < x1; rx += 260.0f) {
                int di = world_district_at(w, rx + 130.0f);
                Color neon = corps_get(w->districts[di].corpIndex)->primary;
                for (int k = 0; k < 5; k++) {
                    f32 ph = fmodf(time * 0.5f + rx * 0.013f + k * 0.37f, 1.0f);
                    f32 wob = sinf(time * 2.1f + rx * 0.02f + k) * 5.0f;
                    DrawRectangle((int)vx(&v, rx + 30.0f + k * 44.0f + wob),
                                  (int)vy(&v, surfY + 12.0f + ph * 90.0f),
                                  (int)(30.0f * z), (int)(3.0f * z + 1.0f),
                                  nf_fade(neon, (u8)(90 * (1.0f - ph))));
                }
            }
        }
    } else if (scid == 3) {
        // frozen lake: cracks + window reflections on the ice
        if (z >= 0.4f) {
            i32 c0 = (i32)floorf(x0 / 300.0f), c1 = (i32)ceilf(x1 / 300.0f);
            for (i32 c = c0; c <= c1; c++) {
                u32 hsh = nf_hash_u32((u32)c * 2246822519u);
                if ((hsh & 7) < 4) continue;
                f32 cxp = c * 300.0f + (hsh & 127);
                DrawLine((int)vx(&v, cxp), (int)vy(&v, NF_SOIL_Y + 14.0f),
                         (int)vx(&v, cxp + 60.0f + (hsh & 63)),
                         (int)vy(&v, NF_SOIL_Y + 40.0f + (hsh >> 8 & 63)),
                         (Color){ 225, 240, 252, 120 });
                DrawLine((int)vx(&v, cxp), (int)vy(&v, NF_SOIL_Y + 14.0f),
                         (int)vx(&v, cxp - 40.0f - (hsh >> 5 & 63)),
                         (int)vy(&v, NF_SOIL_Y + 30.0f + (hsh >> 12 & 63)),
                         (Color){ 210, 232, 248, 90 });
            }
            for (f32 rx = floorf(x0 / 220.0f) * 220.0f; rx < x1; rx += 220.0f) {
                int di = world_district_at(w, rx + 110.0f);
                Color win = w->districts[di].windowTint;
                DrawRectangle((int)vx(&v, rx + 40.0f), (int)vy(&v, NF_SOIL_Y + 26.0f),
                              (int)(60.0f * z), (int)(16.0f * z),
                              nf_fade(win, 36));
            }
        }
    } else if (scid == 2) {
        // foundry: acid pools glowing between the slag + rising bubbles
        if (z >= 0.35f) {
            i32 p0 = (i32)floorf(x0 / 460.0f), p1 = (i32)ceilf(x1 / 460.0f);
            for (i32 pi = p0; pi <= p1; pi++) {
                u32 hsh = nf_hash_u32((u32)pi * 40503u + 71u);
                if ((hsh & 3) != 1) continue;
                f32 px = pi * 460.0f + (hsh & 127);
                f32 pw = 130.0f + (hsh >> 8 & 63);
                Color acid = (Color){ 120, 250, 90, 255 };
                DrawEllipse((int)vx(&v, px), (int)vy(&v, NF_SOIL_Y + 34.0f),
                            (int)(pw * z), (int)(26.0f * z),
                            nf_fade(acid, 130));
                DrawEllipse((int)vx(&v, px), (int)vy(&v, NF_SOIL_Y + 34.0f),
                            (int)(pw * 0.6f * z), (int)(16.0f * z),
                            nf_fade(acid, 90));
                for (int k = 0; k < 3; k++) {
                    f32 ph = fmodf(time * 0.35f + (hsh >> 5 & 15) * 0.2f + k * 0.33f, 1.0f);
                    DrawCircle((int)vx(&v, px + (k - 1) * pw * 0.3f),
                               (int)vy(&v, NF_SOIL_Y + 32.0f - ph * 26.0f),
                               nf_maxf(1.0f, 3.0f * z * (1.0f - ph * 0.5f)),
                               nf_fade(acid, (u8)(150 * (1.0f - ph))));
                }
            }
        }
    } else if (scid == 1) {
        // orbital: the promenade deck edge + slow clouds far below
        DrawRectangle((int)vx(&v, x0), (int)vy(&v, NF_SOIL_Y - 8.0f),
                      (int)((x1 - x0) * z), (int)nf_maxf(2.0f, 10.0f * z),
                      (Color){ 236, 242, 248, 255 });
        for (int ln = 0; ln < 4; ln++) {
            f32 cy2 = NF_SOIL_Y + 60.0f + ln * 90.0f;
            for (f32 cx2 = floorf(x0 / 420.0f) * 420.0f - fmodf(time * (7.0f + ln * 3.0f), 420.0f);
                 cx2 < x1 + 420.0f; cx2 += 420.0f) {
                u32 hsh = nf_hash_u32((u32)((i32)(cx2 / 420.0f) + ln * 7) * 2654435761u);
                DrawEllipse((int)vx(&v, cx2 + (hsh & 127)), (int)vy(&v, cy2),
                            (int)((120.0f + (hsh >> 8 & 63)) * z),
                            (int)((22.0f + (hsh >> 12 & 15)) * z),
                            (Color){ 222, 228, 238, 120 - ln * 22 });
            }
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

// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// v9: GROUNDED STREET PROPS (junction boxes, bollard pairs, cable spools +
// traffic signs). Same hash cells as the old foreground layer, but drawn in
// the MAIN layer (parallax 1.0) with the base EXACTLY on the sidewalk
// surface line. All screen positions are origin + world * zoom — zoom is
// applied EXACTLY ONCE (the old code multiplied an already-screen x by zoom
// a second time: props slid/vanished with zoom). Every prop gets a base
// shadow and a footing plate so it reads as planted.
void ground_draw_street_props(const World *w, const CameraState *cam,
                              int screenW, int screenH, f32 time) {
    nf_globj_object(0);   // v9: never inherit another section's tag

    (void)w;
    WorldRect vis = cam_visible_rect(cam, NF_PARALLAX_MAIN, screenW, screenH);
    f32 zoom = cam->zoom;
    Vector2 origin = { screenW * 0.5f - cam->x * zoom,
                       screenH * 0.5f - cam->y * zoom };
    f32 base = NF_Y_STREET;               // the sidewalk surface line
    f32 cell = 460.0f;
    i32 i0 = (i32)floorf((vis.x - 140.0f) / cell) - 1;
    i32 i1 = (i32)ceilf((vis.x + vis.w + 140.0f) / cell) + 1;
    Color metal = { 7, 8, 14, 255 };
    Color metal2 = { 16, 18, 26, 255 };

    for (i32 i = i0; i <= i1; i++) {
        u32 h = nf_hash_u32((u32)i * 2654435761u);
        f32 x = i * cell + (h & 63) * 5.0f;
        u32 variant = (h >> 4) & 3;
        if (variant == 3) continue;          // empty cell (steam lives in
                                             // the out-of-focus layer)
        nf_globj_object(nf_dbg_id('G', (u32)i));   // v9 draw-level tag
        f32 sx = origin.x + x * zoom;        // screen x, zoom ONCE
        f32 by = origin.y + base * zoom;     // screen base (sidewalk line)

        // base shadow + footing plate: the same for every grounded prop
        if (nf_st_shadows())
            DrawEllipse(sx, by, 20.0f * zoom, 2.6f * zoom,
                        (Color){ 0, 0, 0, 70 });
        DrawRectangle((int)(sx - 16.0f * zoom), (int)(by - 2.0f * zoom),
                      (int)(32.0f * zoom) + 1, (int)(2.0f * zoom) + 1, metal2);

        switch (variant) {
        case 0: {  // junction box with hazard stripe + status LED
            f32 w = 34.0f, hh = 46.0f;
            DrawRectangle((int)(sx - w * 0.5f * zoom), (int)(by - 6.0f * zoom - hh * zoom),
                          (int)(w * zoom) + 1, (int)(hh * zoom) + 1, metal);
            DrawRectangle((int)(sx - w * 0.5f * zoom), (int)(by - 6.0f * zoom - hh * zoom),
                          (int)(w * zoom) + 1, (int)(3.0f * zoom) + 1, metal2);
            bool on = fmodf(time * 0.8f + (h & 15) * 0.3f, 1.6f) < 0.5f;
            DrawRectangle((int)(sx + 8.0f * zoom), (int)(by - 36.0f * zoom),
                          3, 3, on ? (Color){ 90, 255, 140, 230 }
                                   : (Color){ 40, 90, 60, 120 });
            break;
        }
        case 1: {  // bollard pair with worn reflector tops
            for (int k = 0; k < 2; k++) {
                f32 px = sx + (k ? 26.0f : -30.0f) * zoom;
                DrawRectangle((int)px, (int)(by - 34.0f * zoom),
                              (int)(6.0f * zoom) + 1, (int)(34.0f * zoom) + 1, metal);
                DrawRectangle((int)px, (int)(by - 34.0f * zoom),
                              (int)(6.0f * zoom) + 1, (int)(4.0f * zoom) + 1,
                              (Color){ 120, 60, 40, 255 });
                // small footing plate per bollard
                DrawRectangle((int)(px - 2.0f * zoom), (int)(by - 2.0f * zoom),
                              (int)(10.0f * zoom) + 1, (int)(2.0f * zoom) + 1, metal2);
            }
            break;
        }
        case 2: {  // cable spool + a small traffic sign on a short post
            // sign: post + blue head (the owner's screenshot sign)
            DrawRectangle((int)(sx + 30.0f * zoom), (int)(by - 96.0f * zoom),
                          (int)(3.0f * zoom) + 1, (int)(96.0f * zoom) + 1, metal);
            DrawRectangle((int)(sx + 24.0f * zoom), (int)(by - 120.0f * zoom),
                          (int)(16.0f * zoom) + 1, (int)(24.0f * zoom) + 1,
                          (Color){ 20, 40, 60, 255 });
            DrawRectangleLines((int)(sx + 24.0f * zoom), (int)(by - 120.0f * zoom),
                               (int)(16.0f * zoom) + 1, (int)(24.0f * zoom) + 1,
                               (Color){ 90, 200, 255, 140 });
            // spool beside the post
            DrawRectangle((int)(sx - 14.0f * zoom), (int)(by - 40.0f * zoom),
                          (int)(28.0f * zoom) + 1, (int)(40.0f * zoom) + 1, metal2);
            DrawLine((int)(sx - 10.0f * zoom), (int)(by - 40.0f * zoom),
                     (int)(sx - 10.0f * zoom), (int)by, metal);
            DrawLine((int)(sx + 10.0f * zoom), (int)(by - 40.0f * zoom),
                     (int)(sx + 10.0f * zoom), (int)by, metal);
            break;
        }
        default:
            break;
        }
    }
    nf_globj_object(0);
}

// Per-scenery street-level props (drawn after the roads, in front).
void ground_draw_props(const World *w, const CameraState *cam,
                       int screenW, int screenH, f32 time, const Env *env) {
    nf_globj_object(0);   // v9: never inherit another section's tag

    (void)w;   // props are position-hashed; the lighthouse is a fixed landmark
    if (scenery_current() != 4) return;   // SUNKEN HARBOR: cranes + lighthouse
    WorldRect vis = cam_visible_rect(cam, NF_PARALLAX_MAIN, screenW, screenH);
    f32 x0 = vis.x - 240.0f, x1 = vis.x + vis.w + 240.0f;
    View v = { { screenW * 0.5f - cam->x * cam->zoom,
                 screenH * 0.5f - cam->y * cam->zoom }, cam->zoom };
    f32 z = v.zoom;
    f32 base = NF_Y_STREET;               // the waterline

    // harbor cranes every ~1400px: mast, jib, hanging container, winch light
    i32 c0 = (i32)floorf(x0 / 1400.0f), c1 = (i32)ceilf(x1 / 1400.0f);
    for (i32 c = c0; c <= c1; c++) {
        u32 hsh = nf_hash_u32((u32)c * 2654435761u + 911u);
        if ((hsh & 3) == 0) continue;    // not every slot has a crane
        f32 cx = c * 1400.0f + (hsh & 255);
        f32 mastH = 190.0f + (hsh >> 8 & 63);
        if (nf_dbg_active())
            nf_dbg_rec(nf_dbg_id('O', (u32)c * 4u), vx(&v, cx), vy(&v, base),
                       mastH * v.zoom);
        nf_globj_object(nf_dbg_id('O', (u32)c * 4u));   // v9 draw-level tag
        Color steel = (Color){ 74, 82, 96, 255 };
        int sx = (int)vx(&v, cx);
        int sy = (int)vy(&v, base);
        // mast + A-frame legs
        DrawRectangle(sx - (int)(5 * z), sy - (int)(mastH * z),
                      (int)(10 * z) + 1, (int)(mastH * z) + 1, steel);
        DrawLine(sx - (int)(5 * z), sy, sx - (int)(26 * z), sy, steel);
        DrawLine(sx + (int)(5 * z), sy, sx + (int)(26 * z), sy, steel);
        // jib toward the water (downward-lit tip)
        f32 jibLen = 150.0f + (hsh >> 14 & 63);
        bool right = (hsh & 4) != 0;
        DrawLine(sx, sy - (int)(mastH * z),
                 sx + (int)((right ? jibLen : -jibLen) * z),
                 sy - (int)((mastH - 26.0f) * z), steel);
        DrawLine(sx, sy - (int)((mastH - 34.0f) * z),
                 sx + (int)((right ? jibLen : -jibLen) * z),
                 sy - (int)((mastH - 26.0f) * z), steel);
        // hanging container, slowly swinging
        f32 sw = sinf(time * 0.6f + (hsh & 15)) * 10.0f;
        f32 boxX = cx + (right ? jibLen * 0.7f : -jibLen * 0.7f) + sw;
        Color box = (Color){ 168, 72, 48, 255 };
        DrawRectangle((int)vx(&v, boxX - 16.0f), (int)vy(&v, base - mastH + 18.0f),
                      (int)(32.0f * z), (int)(20.0f * z), box);
        DrawLine((int)vx(&v, boxX), (int)vy(&v, base - mastH + 26.0f),
                 (int)vx(&v, boxX), (int)vy(&v, base - mastH + 38.0f), steel);
        // winch beacon
        bool on = fmodf(time * 1.2f + (hsh & 31) * 0.3f, 1.6f) < 0.7f;
        if (on && env->neon > 0.2f)
            DrawCircle((int)vx(&v, cx), (int)vy(&v, base - mastH - 4.0f),
                      nf_maxf(2.0f, 3.0f * z),
                      nf_fade((Color){ 255, 200, 90, 255 },
                              (u8)(230 * env->neon)));
        nf_globj_object(0);   // container stacks follow
    }

    // container stacks between the cranes
    i32 b0 = (i32)floorf(x0 / 700.0f), b1 = (i32)ceilf(x1 / 700.0f);
    static const Color BOX[5] = {
        { 168, 72, 48, 255 }, { 72, 108, 138, 255 }, { 156, 138, 60, 255 },
        { 96, 128, 96, 255 }, { 140, 88, 120, 255 },
    };
    for (i32 bi = b0; bi <= b1; bi++) {
        u32 hsh = nf_hash_u32((u32)bi * 40503u + 13u);
        if ((hsh & 3) != 2) continue;
        f32 bx = bi * 700.0f + (hsh & 127);
        int rows = 1 + (hsh >> 8 & 3);
        for (int row = 0; row < rows; row++)
            for (int col = 0; col < 3; col++) {
                u32 h2 = nf_hash_u32(hsh + (u32)(row * 3 + col) * 917u);
                if (((h2 >> 3) & 3) == 0) continue;
                DrawRectangle((int)vx(&v, bx + col * 27.0f),
                              (int)vy(&v, base - 14.0f - row * 15.0f),
                              (int)(24.0f * z), (int)(13.0f * z),
                              nf_fade(BOX[h2 % 5], 235));
            }
    }

    // the lighthouse: one per world, fixed position; a sweeping beam
    f32 lhX = 900.0f;
    if (lhX > x0 - 600.0f && lhX < x1 + 600.0f) {
        f32 lhH = 340.0f;
        int lx = (int)vx(&v, lhX);
        int ly = (int)vy(&v, base);
        Color tower = (Color){ 230, 228, 222, 255 };
        DrawTriangle((Vector2){ lx - 22.0f * z, (f32)ly },
                     (Vector2){ lx + 22.0f * z, (f32)ly },
                     (Vector2){ lx + 11.0f * z, (f32)(ly - lhH * z) }, tower);
        DrawTriangle((Vector2){ lx - 22.0f * z, (f32)ly },
                     (Vector2){ lx + 11.0f * z, (f32)(ly - lhH * z) },
                     (Vector2){ lx - 11.0f * z, (f32)(ly - lhH * z) }, tower);
        // red/white bands
        for (int k = 0; k < 3; k++)
            DrawRectangle(lx - (int)((20.0f - k * 3.0f) * z),
                         (int)vy(&v, base - 40.0f - k * 100.0f),
                         (int)((40.0f - k * 6.0f) * z), (int)(26.0f * z),
                         (Color){ 210, 60, 50, 235 });
        // lamp room
        DrawRectangle(lx - (int)(13 * z), (int)(ly - (lhH + 26.0f) * z),
                      (int)(26 * z), (int)(22 * z),
                      (Color){ 30, 34, 44, 255 });
        // the sweeping beam: a long triangle rotating slowly
        f32 ang = time * 0.45f;
        f32 beamA = 0.30f * env->windows;
        for (int dir = 0; dir < 2; dir++) {
            f32 a2 = ang + dir * PI;
            Vector2 tip = { lx + cosf(a2) * 1400.0f * z,
                            (f32)(ly - (lhH + 15.0f) * z) + sinf(a2) * 1400.0f * z * 0.35f };
            DrawTriangle((Vector2){ (f32)lx, (f32)(ly - (lhH + 15.0f) * z) },
                         tip,
                         (Vector2){ (f32)lx, (f32)(ly - (lhH + 21.0f) * z) },
                         nf_fade((Color){ 255, 244, 200, 255 },
                                 (u8)(46 * beamA)));
            (void)tip;
        }
        // lamp flash when the beam sweeps past the viewer direction
        bool flash = fmodf(ang, 2.0f * PI) < 0.35f;
        DrawCircle(lx, (int)(ly - (lhH + 15.0f) * z), nf_maxf(2.0f, 4.0f * z),
                   flash ? (Color){ 255, 250, 220, 245 }
                        : (Color){ 160, 150, 120, 120 });
    }
}

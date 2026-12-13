// ---------------------------------------------------------------------------
// roads.c — street surface, two elevated highway levels, ramps, overpasses.
//
// Highway geometry is computed from a position hash (no stored state):
// pillars every ~240px, lane dashes, guard rails. Ramps connect the levels
// at district boundaries. Everything is culled by the visible x-range.
// ---------------------------------------------------------------------------
#include "roads.h"
#include "environment.h"
#include "stats.h"
#include "scenery.h"

#include "raylib.h"

typedef struct View {
    Vector2 origin;
    f32 zoom;
} View;

static inline f32 vx(const View *v, f32 x) { return v->origin.x + x * v->zoom; }
static inline f32 vy(const View *v, f32 y) { return v->origin.y + y * v->zoom; }

// --- shared pillar geometry (also used by --selftest-layout) ----------------
f32 roads_pillar_x(i32 idx) {
    return idx * 240.0f + (nf_hash_u32((u32)idx * 2246822519u) & 31) * 0.5f;
}

void roads_pillar_geom(i32 idx, f32 deckY, f32 deckThick, PillarGeom *out) {
    out->x = roads_pillar_x(idx) - 11.0f;   // 22 px slim concrete column
    out->y = deckY + deckThick;             // starts at the deck underside
    out->h = NF_Y_BUILD_BASE - out->y;      // ends exactly on the ground line
    out->w = 22.0f;
    out->capW = 42.0f;                      // capital under the deck
    out->capH = 10.0f;
    out->baseW = 44.0f;                     // plinth at the ground
    out->baseH = 24.0f;
}

// v5 shared fade rule: a pillar whose DECK lies far above the visible
// area reads as a dark column crossing the whole frame for no reason —
// it fades out. Shared by the draw path and --selftest-layout.
f32 roads_pillar_deck_alpha(f32 deckY, f32 visTop) {
    // v8: the deck's underside edge sits ~46 world px below its surface —
    // once that edge is fully above the viewport, the pillar supports
    // nothing the viewer can see: hide it completely. The old 260 px
    // margin kept a 32%-alpha cage of full-height lines at the overview
    // framing (deck at screen y -150 = not visible, pillars still drawn).
    if (deckY > visTop + 80.0f) return 1.0f;    // deck on screen
    if (deckY < visTop - 46.0f) return 0.0f;    // deck fully off-screen: no pillar
    return nf_clampf((deckY - (visTop - 46.0f)) / 126.0f, 0.0f, 1.0f);
}

i32 roads_pillar_first(f32 x0) {
    return (i32)floorf(x0 / 240.0f) - 1;
}

f32 roads_lamp_x(i32 idx) {
    return idx * 300.0f + 90.0f;
}

// one elevated deck: surface, rails, lane markings, pillars, cross bracing
static void draw_highway(const View *v, WorldRect vis, f32 y, f32 thick,
                         f32 time, Color deck, Color rail,
                         const World *w, const Env *env) {
    f32 x0 = vis.x - 60.0f, x1 = vis.x + vis.w + 60.0f;
    f32 z = v->zoom;
    Color concrete = { 34, 36, 50, 255 };

    // pillars down to the ground, every 240px (shared geometry).
    // v7 PILLAR DECLUTTER (owner review): at overview framings the 240px
    // grid becomes a full-height cage of thin lines across the whole frame.
    // Below zoom 0.58 the pillars decimate to a wider screen spacing, the
    // survivors draw THICKER (they read as heavy bents) and fade — and the
    // existing deck-visibility rule keeps only pillars under a deck that is
    // actually on screen.
    f32 decimK = nf_clampf((0.58f - z) / 0.30f, 0.0f, 1.0f);   // 0 near, 1 far
    f32 minGap = 240.0f + 150.0f * decimK;                     // screen px
    f32 lastKeptX = -1000000.0f;
    f32 fat = 1.0f + 0.9f * decimK;                            // survivor width
    i32 p0 = roads_pillar_first(x0);
    i32 p1 = (i32)ceilf(x1 / 240.0f) + 1;
    for (i32 p = p0; p <= p1; p++) {
        PillarGeom pg;
        roads_pillar_geom(p, y, thick, &pg);
        if (pg.x + pg.w < x0 || pg.x > x1) continue;
        if (decimK > 0.0f) {
            f32 spx = vx(v, pg.x);
            if (spx - lastKeptX < minGap) continue;
            lastKeptX = spx;
        }
        // v5: no pillar through the sky — fade out when its deck is off-screen
        f32 pa = roads_pillar_deck_alpha(y, vis.y) * (1.0f - 0.55f * decimK);
        if (pa < 0.03f) continue;
        u8 A = (u8)(255.0f * pa);
        if (nf_dbg_active())
            nf_dbg_rec(nf_dbg_id('P', (u32)p * 2u + (u32)(y > 4000.0f)),
                       vx(v, pg.x), vy(v, pg.y), pg.w * fat);
        nf_globj_object(nf_dbg_id('P', (u32)p * 2u + (u32)(y > 4000.0f)));
        // column (thicker at overview: fewer, heavier bents)
        DrawRectangle((int)vx(v, pg.x - pg.w * (fat - 1.0f) * 0.5f),
                      (int)vy(v, pg.y),
                      (int)(pg.w * fat * z + 0.5f), (int)(pg.h * z + 0.5f),
                      nf_fade(concrete, A));
        // pour joints every ~150px: the column reads as segments
        for (f32 jy = pg.y + 150.0f; jy < pg.y + pg.h - 40.0f; jy += 150.0f)
            DrawRectangle((int)vx(v, pg.x), (int)vy(v, jy),
                          (int)(pg.w * z + 0.5f), 1,
                          nf_fade((Color){ 52, 54, 72, 255 }, A));
        // capital under the deck
        DrawRectangle((int)vx(v, pg.x + (pg.w - pg.capW) * 0.5f),
                      (int)vy(v, pg.y), (int)(pg.capW * z + 0.5f),
                      (int)(pg.capH * z + 0.5f),
                      nf_fade((Color){ 42, 45, 60, 255 }, A));
        // hazard warning strip just under the capital (blinks slowly)
        bool warn = fmodf(time * 0.8f + (p & 3) * 0.25f, 2.0f) < 1.0f;
        DrawRectangle((int)vx(v, pg.x + 1.0f), (int)vy(v, pg.y + pg.capH + 4.0f),
                      (int)((pg.w - 2.0f) * z + 0.5f),
                      (int)nf_maxf(2.0f, 7.0f * z),
                      nf_fade(warn ? (Color){ 240, 170, 40, 255 }
                                   : (Color){ 90, 66, 22, 255 }, A));
        // plinth at the ground
        DrawRectangle((int)vx(v, pg.x + (pg.w - pg.baseW) * 0.5f),
                      (int)vy(v, pg.y + pg.h - pg.baseH),
                      (int)(pg.baseW * z + 0.5f), (int)(pg.baseH * z + 0.5f),
                      nf_fade((Color){ 38, 40, 54, 255 }, A));
        // face highlight for volume
        DrawRectangle((int)vx(v, pg.x + 2.0f), (int)vy(v, pg.y),
                      (int)(3.0f * z + 0.5f), (int)(pg.h * z + 0.5f),
                      nf_fade((Color){ 46, 49, 66, 255 }, A));
        // double cross bracing between the first two segments
        for (int br = 0; br < 2; br++) {
            f32 by0 = pg.y + 70.0f + br * 140.0f;
            f32 by1 = by0 + 130.0f;
            if (by1 > pg.y + pg.h - 30.0f) break;
            DrawLine((int)vx(v, pg.x - 7.0f), (int)vy(v, by0),
                     (int)vx(v, pg.x + pg.w + 5.0f), (int)vy(v, by1),
                     nf_fade((Color){ 44, 46, 64, 255 }, A));
            DrawLine((int)vx(v, pg.x - 7.0f), (int)vy(v, by1),
                     (int)vx(v, pg.x + pg.w + 5.0f), (int)vy(v, by0),
                     nf_fade((Color){ 44, 46, 64, 255 }, A));
        }
        // junction box with a blinking service LED at mid height
        if (z >= 0.5f) {
            f32 midY = pg.y + pg.h * 0.5f;
            DrawRectangle((int)vx(v, pg.x + pg.w * 0.5f - 5.0f), (int)vy(v, midY),
                          (int)nf_maxf(3.0f, 11.0f * z),
                          (int)nf_maxf(3.0f, 14.0f * z),
                          nf_fade((Color){ 30, 32, 44, 255 }, A));
            bool led = fmodf(time * 1.7f + (p & 1) * 0.5f, 1.4f) < 0.5f;
            if (led)
                DrawRectangle((int)vx(v, pg.x + pg.w * 0.5f - 1.0f),
                              (int)vy(v, midY + 3.0f),
                              (int)nf_maxf(2.0f, 3.0f * z),
                              (int)nf_maxf(2.0f, 3.0f * z),
                              nf_fade((Color){ 90, 255, 140, 255 }, A));
        }
        nf_globj_object(0);   // v9: deck bands follow, not the pillar
    }

    // deck
    DrawRectangle((int)vx(v, x0), (int)vy(v, y),
                  (int)((x1 - x0) * z), (int)(thick * z + 0.5f), deck);
    // guard rails (top and bottom edges)
    DrawRectangle((int)vx(v, x0), (int)vy(v, y - 6.0f), (int)((x1 - x0) * z),
                  (int)(6 * z + 0.5f), rail);
    DrawRectangle((int)vx(v, x0), (int)vy(v, y + thick), (int)((x1 - x0) * z),
                  (int)(6 * z + 0.5f), rail);

    // lane dashes
    i32 d0 = (i32)floorf(x0 / 64.0f) - 1;
    i32 d1 = (i32)ceilf(x1 / 64.0f) + 1;
    for (i32 d = d0; d <= d1; d++) {
        f32 dx = d * 64.0f;
        if (((nf_hash_u32((u32)d * 2654435761u) & 3) == 0)) continue; // wear gaps
        DrawRectangle((int)vx(v, dx), (int)vy(v, y + thick * 0.48f),
                      (int)(26 * z + 0.5f), (int)(2 * z + 0.5f),
                      (Color){ 220, 225, 235, 120 });
    }

    // sodium lamps every 480px with a soft glow
    i32 l0 = (i32)floorf(x0 / 480.0f) - 1;
    i32 l1 = (i32)ceilf(x1 / 480.0f) + 1;
    for (i32 l = l0; l <= l1; l++) {
        f32 lx = l * 480.0f + 160.0f;
        f32 dl = env->districtLight[world_district_at(w, lx)];
        DrawLine((int)vx(v, lx), (int)vy(v, y - 6.0f),
                 (int)vx(v, lx), (int)vy(v, y - 34.0f), (Color){ 60, 62, 80, 255 });
        DrawCircle((int)vx(v, lx), (int)vy(v, y - 36.0f), 2.5f * z,
                   nf_fade((Color){ 255, 224, 150, 255 }, (u8)(235 * dl)));
        DrawCircle((int)vx(v, lx), (int)vy(v, y - 36.0f), 9.0f * z,
                   nf_fade((Color){ 255, 224, 150, 255 }, (u8)(30 * dl)));
    }
    (void)time;
}

// diagonal ramp between two levels near a district boundary
static void draw_ramp(const View *v, f32 bx, f32 yTop, f32 yBot, Color deck) {
    // simple slanted deck (cars stay on the levels; ramps are visual overpasses)
    Vector2 pts[4] = {
        { vx(v, bx - 40.0f), vy(v, yBot) },
        { vx(v, bx + 560.0f), vy(v, yTop) },
        { vx(v, bx + 560.0f), vy(v, yTop + 18.0f) },
        { vx(v, bx - 40.0f), vy(v, yBot + 18.0f) },
    };
    DrawTriangle((Vector2){ pts[1].x, pts[1].y }, (Vector2){ pts[0].x, pts[0].y },
                 (Vector2){ pts[3].x, pts[3].y }, deck);
    DrawTriangle((Vector2){ pts[1].x, pts[1].y }, (Vector2){ pts[3].x, pts[3].y },
                 (Vector2){ pts[2].x, pts[2].y }, deck);
    DrawLineEx((Vector2){ pts[0].x, pts[0].y }, (Vector2){ pts[1].x, pts[1].y },
               1.5f, (Color){ 70, 74, 95, 220 });
}

void roads_draw(const World *w, const CameraState *cam, int screenW, int screenH,
                f32 time, const Env *env) {
    nf_globj_object(0);   // v9: never inherit another section's tag

    WorldRect vis = cam_visible_rect(cam, NF_PARALLAX_MAIN, screenW, screenH);
    View view = { { screenW * 0.5f - cam->x * cam->zoom,
                    screenH * 0.5f - cam->y * cam->zoom }, cam->zoom };
    const View *v = &view;
    f32 x0 = vis.x - 60.0f, x1 = vis.x + vis.w + 60.0f;
    f32 z = v->zoom;

    // --- street level: sidewalk / curb / asphalt cross-section -------------
    // Roads are drawn AFTER the buildings, so the street reads as being in
    // front of every facade (and their foundations stay visible only below,
    // in the soil). Scenery palettes remap the surfaces; the SUNKEN HARBOR
    // floods the asphalt band with animated water, CRYO freezes it over.
    const SceneryDef *sc = scenery_active();
    // sidewalk plates (people walk on top of these; NF_Y_STREET is the
    // surface line their feet rest on)
    DrawRectangle((int)vx(v, x0), (int)vy(v, NF_Y_STREET),
                  (int)((x1 - x0) * z), (int)(NF_SIDEWALK_H * z + 1.0f),
                  scenery_remap_road((Color){ 58, 62, 74, 255 }));
    // visible top edge of the sidewalk
    DrawRectangle((int)vx(v, x0), (int)vy(v, NF_Y_STREET),
                  (int)((x1 - x0) * z), (int)(2.0f * z + 1.0f),
                  scenery_remap_road((Color){ 96, 102, 118, 255 }));
    // plate joints every 140px
    i32 swj0 = (i32)floorf(x0 / 140.0f) - 1, swj1 = (i32)ceilf(x1 / 140.0f) + 1;
    for (i32 j = swj0; j <= swj1; j++) {
        DrawRectangle((int)vx(v, j * 140.0f), (int)vy(v, NF_Y_STREET + 3.0f),
                      (int)(1.5f * z + 0.5f), (int)((NF_SIDEWALK_H - 5.0f) * z + 1.0f),
                      (Color){ 44, 48, 58, 255 });
    }
    // curb
    DrawRectangle((int)vx(v, x0), (int)vy(v, NF_Y_STREET + NF_SIDEWALK_H),
                  (int)((x1 - x0) * z), (int)(NF_CURB_H * z + 1.0f),
                  scenery_remap_road((Color){ 74, 79, 93, 255 }));
    DrawRectangle((int)vx(v, x0), (int)vy(v, NF_Y_STREET + NF_SIDEWALK_H),
                  (int)((x1 - x0) * z), (int)(1.5f * z + 0.5f),
                  scenery_remap_road((Color){ 104, 110, 126, 255 }));
    // asphalt / water / ice
    if (sc->water) {
        // SUNKEN HARBOR: the street band is open water — teal base, moving
        // surface bands and neon reflections from the lamps above
        Color wDeep = (Color){ 12, 34, 52, 255 };
        Color wTop = (Color){ 26, 78, 104, 255 };
        DrawRectangleGradientV((int)vx(v, x0), (int)vy(v, NF_ASPHALT_Y),
                               (int)((x1 - x0) * z), (int)(NF_ASPHALT_H * z + 1.0f),
                               wTop, wDeep);
        for (int wb = 0; wb < 4; wb++) {
            f32 wy = NF_ASPHALT_Y + 8.0f + wb * 26.0f +
                     sinf(time * 1.3f + wb * 1.7f) * 2.5f;
            DrawRectangle((int)vx(v, x0), (int)vy(v, wy),
                          (int)((x1 - x0) * z), (int)(1.6f * z + 1.0f),
                          (Color){ 90, 170, 190, 60 });
        }
        // neon reflections under the street lamps
        i32 lr0 = (i32)floorf(x0 / 300.0f) - 1, lr1 = (i32)ceilf(x1 / 300.0f) + 1;
        for (i32 l = lr0; l <= lr1; l++) {
            f32 lx2 = roads_lamp_x(l);
            if (lx2 < x0 || lx2 > x1) continue;
            f32 dl2 = env->districtLight[world_district_at(w, lx2)];
            for (int rr = 0; rr < 5; rr++)
                DrawRectangle((int)vx(v, lx2 - 3.0f + rr * 1.5f),
                              (int)vy(v, NF_ASPHALT_Y + 4.0f + rr * 10.0f),
                              (int)(7.0f * z), (int)(9.0f * z + 1.0f),
                              nf_fade((Color){ 120, 230, 210, 255 },
                                      (u8)(60 * dl2 * (1.0f - rr * 0.16f))));
        }
        // two ferries crossing the flooded street
        for (int fb = 0; fb < 2; fb++) {
            f32 fw = 150.0f, fh = 26.0f;
            f32 fdir = fb ? 1.0f : -1.0f;
            f32 fxw = fmodf(time * 26.0f * fdir + fb * 3000.0f + 900.0f,
                            NF_WORLD_W);
            if (fxw < 0) fxw += NF_WORLD_W;
            if (fxw < x0 - fw || fxw > x1 + fw) continue;
            f32 fyw = NF_ASPHALT_Y + 24.0f;
            Color hull2 = (Color){ 34, 44, 58, 255 };
            DrawRectangle((int)vx(v, fxw), (int)vy(v, fyw),
                          (int)(fw * z) + 1, (int)(fh * z) + 1, hull2);
            DrawRectangle((int)vx(v, fxw + fw * 0.3f), (int)vy(v, fyw - 10.0f),
                          (int)(fw * 0.35f * z) + 1, (int)(10.0f * z) + 1,
                          (Color){ 52, 66, 84, 255 });
            DrawRectangle((int)vx(v, fxw + 6.0f), (int)vy(v, fyw - 4.0f),
                          (int)(7.0f * z) + 1, (int)(4.0f * z) + 1,
                          (Color){ 255, 236, 170, 235 });
            DrawRectangle((int)vx(v, fxw + fw - 12.0f), (int)vy(v, fyw - 4.0f),
                          (int)(7.0f * z) + 1, (int)(4.0f * z) + 1,
                          (Color){ 255, 236, 170, 235 });
            // wake
            DrawLine((int)vx(v, fxw - 8.0f), (int)vy(v, fyw + fh),
                     (int)vx(v, fxw - fdir * 60.0f), (int)vy(v, fyw + fh + 3.0f),
                     (Color){ 160, 220, 230, 90 });
        }
    } else if (sc->ice) {
        // CRYO: the street is a frozen lake — pale ice with cracks
        Color iceTop = (Color){ 205, 224, 240, 255 };
        Color iceBot = (Color){ 150, 175, 200, 255 };
        DrawRectangleGradientV((int)vx(v, x0), (int)vy(v, NF_ASPHALT_Y),
                               (int)((x1 - x0) * z), (int)(NF_ASPHALT_H * z + 1.0f),
                               iceTop, iceBot);
        i32 c0 = (i32)floorf(x0 / 240.0f) - 1, c1 = (i32)ceilf(x1 / 240.0f) + 1;
        for (i32 c = c0; c <= c1; c++) {
            u32 h2 = nf_hash_u32((u32)c * 2654435761u);
            f32 cx = c * 240.0f + (h2 & 127);
            DrawLine((int)vx(v, cx), (int)vy(v, NF_ASPHALT_Y + 10.0f + (h2 >> 7) % 40),
                     (int)vx(v, cx + 60.0f + (h2 >> 5) % 50),
                     (int)vy(v, NF_ASPHALT_Y + 20.0f + (h2 >> 9) % 60),
                     (Color){ 110, 140, 170, 140 });
        }
    } else {
    DrawRectangle((int)vx(v, x0), (int)vy(v, NF_ASPHALT_Y),
                  (int)((x1 - x0) * z), (int)(NF_ASPHALT_H * z + 1.0f),
                  scenery_remap_road((Color){ 21, 20, 28, 255 }));
    DrawRectangle((int)vx(v, x0), (int)vy(v, NF_ASPHALT_Y),
                  (int)((x1 - x0) * z), (int)(1.0f * z + 0.5f),
                  scenery_remap_road((Color){ 36, 35, 46, 255 }));
    }

    // center dashes
    i32 d0 = (i32)floorf(x0 / 90.0f) - 1;
    i32 d1 = (i32)ceilf(x1 / 90.0f) + 1;
    if (!sc->water && !sc->ice) {
    for (i32 d = d0; d <= d1; d++) {
        if ((d & 1) == 0) continue;
        DrawRectangle((int)vx(v, d * 90.0f),
                      (int)vy(v, NF_ASPHALT_Y + NF_ASPHALT_H * 0.48f),
                      (int)(34 * z + 0.5f), (int)(2 * z + 0.5f),
                      (Color){ 240, 210, 80, 110 });
    }
    }
    // crosswalk stripes every 1500px
    i32 zw0 = (i32)floorf(x0 / 1500.0f) - 1, zw1 = (i32)ceilf(x1 / 1500.0f) + 1;
    for (i32 q = zw0; q <= zw1; q++) {
        f32 cx = q * 1500.0f + 300.0f;
        if (cx < x0 - 60.0f || cx > x1 + 60.0f) continue;
        for (int s = 0; s < 5; s++)
            DrawRectangle((int)vx(v, cx + s * 14.0f), (int)vy(v, NF_ASPHALT_Y + 6.0f),
                          (int)(7 * z + 0.5f), (int)(NF_ASPHALT_H * 0.78f * z + 0.5f),
                          (Color){ 200, 205, 215, 60 });
    }
    // street lamps on the sidewalk (dimmed by the district blackout)
    i32 l0 = (i32)floorf(x0 / 300.0f) - 1;
    i32 l1 = (i32)ceilf(x1 / 300.0f) + 1;
    for (i32 l = l0; l <= l1; l++) {
        f32 lx = l * 300.0f + 90.0f;
        f32 dl = env->districtLight[world_district_at(w, lx)];
        if (nf_dbg_active())
            nf_dbg_rec(nf_dbg_id('L', (u32)l), vx(v, lx),
                       vy(v, NF_Y_STREET - 4.0f), 54.0f * v->zoom);
        nf_globj_object(nf_dbg_id('L', (u32)l));   // v9 draw-level tag
        DrawLine((int)vx(v, lx), (int)vy(v, NF_Y_STREET - 4.0f),
                 (int)vx(v, lx), (int)vy(v, NF_Y_STREET - 58.0f), (Color){ 55, 60, 78, 255 });
        DrawCircle((int)vx(v, lx), (int)vy(v, NF_Y_STREET - 60.0f), 2.6f * z,
                   nf_fade((Color){ 255, 236, 190, 255 }, (u8)(240 * dl)));
        nf_globj_object(0);   // v9: the lamp loop ends here
        DrawCircle((int)vx(v, lx), (int)vy(v, NF_Y_STREET - 60.0f), 11.0f * z,
                   nf_fade((Color){ 255, 236, 190, 255 }, (u8)(26 * dl)));
    }

    // --- elevated highways --------------------------------------------------
    draw_highway(v, vis, NF_Y_HIGHWAY_MID, 46.0f, time,
                 scenery_remap_road((Color){ 26, 27, 40, 255 }),
                 scenery_remap_road((Color){ 66, 70, 92, 255 }), w, env);
    draw_highway(v, vis, NF_Y_HIGHWAY_TOP, 42.0f, time,
                 scenery_remap_road((Color){ 22, 23, 35, 255 }),
                 scenery_remap_road((Color){ 58, 62, 84, 255 }), w, env);

    // ramps at district boundaries (top->mid, mid->street) — one per boundary
    for (int di = 1; di < w->districtCount; di++) {
        f32 bx = w->districts[di].x0;
        if (bx < x0 - 800.0f || bx > x1 + 800.0f) continue;
        if (di % 2 == 0) {
            draw_ramp(v, bx, NF_Y_HIGHWAY_TOP, NF_Y_HIGHWAY_MID, (Color){ 28, 29, 42, 255 });
        } else {
            draw_ramp(v, bx, NF_Y_HIGHWAY_MID, NF_Y_STREET - 40.0f, (Color){ 28, 29, 42, 255 });
        }
    }
}

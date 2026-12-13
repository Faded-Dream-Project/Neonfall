// ---------------------------------------------------------------------------
// render.c — layered world renderer with per-layer culling, plus the CRT
// post pass. Draw order: sky -> skyline -> distant -> mid city -> roads ->
// buildings -> billboards -> traffic -> people -> foreground. Weather
// overlays are drawn after the (possibly filtered) world, before the HUD.
// ---------------------------------------------------------------------------
#include "render.h"

#include "app.h"
#include "scenery.h"
#include "scenery_gen.h"
#include "sky.h"
#include "ground.h"
#include "stats.h"
#include "billboards.h"
#include "buildings.h"
#include "environment.h"
#include "people.h"
#include "roads.h"
#include "traffic.h"
#include "raylib.h"

// ---------------------------------------------------------------------------
// v8 GROUND DETAIL TILES: the v7 haze bank under each parallax layer was
// one flat gradient rect — the owner read it as a featureless purple field
// (orbital_6). Each layer now has a cached 1024x230 tile holding the far
// ground plane, mist streaks, low building silhouettes and sparse ground
// lights, tinted per scenery. Built once per scenery into a RenderTexture
// and tiled along the layer's ground line (parallax-anchored: the pattern
// scrolls with the layer, not with the screen).
typedef struct GroundTile {
    RenderTexture2D rt;
    int scenery;            // -1 = not built yet
} GroundTile;
static GroundTile G_TILES[3];   // skyline / distant / mid

static void ground_tile_build(int li, Color base, Color mist, Color stub,
                              Color lightCol) {
    GroundTile *gt = &G_TILES[li];
    if (gt->rt.texture.id != 0) UnloadRenderTexture(gt->rt);
    gt->rt = LoadRenderTexture(1024, 230);
    BeginTextureMode(gt->rt);
    ClearBackground(BLANK);
    // far ground plane (top edge = the layer's ground line): fades down —
    // the per-frame gradient under it continues into the street haze
    for (int y = 0; y < 120; y++) {
        u8 a = (u8)nf_clampf(232.0f - y * 0.85f, 40.0f, 232.0f);
        DrawRectangle(0, 110 + y, 1024, 1, (Color){ base.r, base.g, base.b, a });
    }
    // low buildings / structures standing on the plane, deterministic layout
    u32 h = 0x9E3779B9u ^ (u32)(li * 2654435761u);
    f32 x = 8.0f;
    while (x < 1000.0f) {
        h = h * 747796405u + 2891336453u;
        f32 w = 18.0f + (f32)((h >> 13) & 31) + (f32)((h >> 17) & 15);
        f32 bh = 14.0f + (f32)((h >> 21) & 31);
        DrawRectangle((int)x, (int)(110.0f - bh), (int)w, (int)bh,
                      (Color){ stub.r, stub.g, stub.b, 235 });
        h = h * 747796405u + 2891336453u;
        if ((h >> 5) & 3) {   // a couple of window dots on some stubs
            DrawRectangle((int)(x + w * 0.3f), (int)(110.0f - bh + 5.0f), 2, 2,
                          (Color){ lightCol.r, lightCol.g, lightCol.b, 170 });
        }
        x += w + 10.0f + (f32)((h >> 9) & 31);
    }
    // mist streaks across the band
    for (int k = 0; k < 9; k++) {
        h = h * 747796405u + 2891336453u;
        f32 sy = 48.0f + (f32)((h >> 11) & 63) * 1.2f;
        f32 sh = 4.0f + (f32)((h >> 15) & 7) * 1.7f;
        f32 sx = (f32)((h >> 19) & 255);
        f32 sw2 = 240.0f + (f32)((h >> 23) & 255) * 3.0f;
        u8 a = (u8)(30 + ((h >> 3) & 31));
        DrawRectangle((int)sx, (int)sy, (int)sw2, (int)sh,
                      (Color){ mist.r, mist.g, mist.b, a });
        if (sx + sw2 > 1024.0f)   // wrap the streak so tiling stays seamless
            DrawRectangle(0, (int)sy, (int)(sx + sw2 - 1024.0f), (int)sh,
                          (Color){ mist.r, mist.g, mist.b, a });
    }
    // sparse ground lights on the plane
    for (int k = 0; k < 12; k++) {
        h = h * 747796405u + 2891336453u;
        f32 lx = (f32)((h >> 7) & 1023);
        f32 ly = 118.0f + (f32)((h >> 13) & 15);
        u8 a = (u8)(140 + ((h >> 17) & 63));
        DrawRectangle((int)lx, (int)ly, 3, 2,
                      (Color){ lightCol.r, lightCol.g, lightCol.b, a });
        DrawRectangle((int)lx - 1, (int)ly, 5, 1,
                      (Color){ lightCol.r, lightCol.g, lightCol.b,
                               (u8)(a / 3) });
    }
    EndTextureMode();
    gt->scenery = scenery_current();
}

static void ground_tile_draw(int li, f32 gy, f32 zoom, Vector2 origin,
                             f32 fadeA, int screenW) {
    GroundTile *gt = &G_TILES[li];
    if (gt->scenery != scenery_current() || gt->rt.texture.id == 0) return;
    f32 tw = 1024.0f * zoom;
    f32 th = 230.0f * zoom;
    f32 tox = fmodf(origin.x, tw);
    if (tox > 0.0f) tox -= tw;
    Rectangle src = { 0, 0, 1024, 230 };
    for (f32 tx = tox; tx < (f32)screenW; tx += tw) {
        if (tx + tw < 0.0f) continue;
        Rectangle dst = { tx, gy - 110.0f * zoom, tw, th };
        DrawTexturePro(gt->rt.texture, src, dst, (Vector2){ 0, 0 }, 0.0f,
                       (Color){ 255, 255, 255, (u8)fadeA });
    }
}

// per-scenery ground palette: plane / mist / stubs / ground lights
static void ground_palette(int scenery, int li, Color layerCol,
                           Color *base, Color *mist, Color *stub,
                           Color *lightCol) {
    // light color per scenery: megacity warm sodium, orbital cool white,
    // foundry ember, cryo pale cyan, harbor teal
    switch (scenery) {
    case 0: *lightCol = (Color){ 255, 196, 120, 255 }; break;
    case 1: *lightCol = (Color){ 190, 225, 255, 255 }; break;
    case 2: *lightCol = (Color){ 255, 150, 80, 255 }; break;
    case 3: *lightCol = (Color){ 170, 235, 240, 255 }; break;
    default: *lightCol = (Color){ 140, 235, 200, 255 }; break;
    }
    *base = nf_lerp_color(layerCol, BLACK, 0.25f);
    *mist = nf_lerp_color(layerCol, WHITE, 0.30f);
    *stub = nf_lerp_color(layerCol, BLACK, 0.42f);
    (void)li;
}

// ---------------------------------------------------------------------------
// A parallax silhouette layer (binary-search culled).
static void draw_sil_layer(const SilLayer *l, const CameraState *cam, const Env *env,
                           int screenW, int screenH, bool detailed, f32 time) {
    WorldRect vis = cam_visible_rect(cam, l->parallax, screenW, screenH);

    int lo = 0, hi = l->count;
    f32 x0 = vis.x - 100.0f;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (l->items[mid].x + l->items[mid].w < x0) lo = mid + 1;
        else hi = mid;
    }

    Vector2 origin = { screenW * 0.5f - cam->x * l->parallax * cam->zoom,
                       screenH * 0.5f - cam->y * l->parallax * cam->zoom };
    f32 zoom = cam->zoom;
    // Aerial perspective: the further away a layer is, the more it takes the
    // horizon color (stronger at the layer's BASE, like real haze, via a
    // vertical gradient). Weather fog multiplies the effect per layer.
    f32 aerial, fogK;
    if (l->parallax < 0.2f)      { aerial = 0.50f; fogK = 1.00f; }
    else if (l->parallax < 0.4f) { aerial = 0.34f; fogK = 0.80f; }
    else                         { aerial = 0.18f; fogK = 0.60f; }
    f32 haze = aerial * (0.55f + 0.45f * env->fog) + env->fog * fogK * 0.30f;
    f32 day = (1.0f - nf_clampf(env->windows, 0.0f, 1.0f)) * 0.30f;

    // v7: layer-level base tone (without the per-item corp tint) for the
    // haze bank that grounds the layer
    Color layerCol;
    if (l->parallax < 0.2f)       layerCol = (Color){ 12, 9, 26, 255 };
    else if (l->parallax < 0.4f)  layerCol = (Color){ 19, 14, 40, 255 };
    else                          layerCol = (Color){ 27, 20, 52, 255 };
    if (scenery_current() == 1 && l->parallax < 0.4f)
        layerCol = nf_lerp_color(layerCol, (Color){ 158, 196, 224, 255 }, 0.42f);
    layerCol = nf_lerp_color(layerCol, env->sky[2], day);

    for (int i = lo; i < l->count; i++) {
        const SilItem *it = &l->items[i];
        if (it->x > vis.x + vis.w + 100.0f) break;
        nf_stats_add(NF_ST_SIL, 1);
        if (nf_dbg_active())
            nf_dbg_rec(nf_dbg_id('I',
                                 (u32)(l->parallax * 100.0f) * 100000u +
                                 (u32)i),
                       origin.x + it->x * zoom, origin.y + it->y * zoom,
                       it->w * zoom);

        Color col;
        if (l->parallax < 0.2f)       col = (Color){ 12, 9, 26, 255 };
        else if (l->parallax < 0.4f)  col = (Color){ 19, 14, 40, 255 };
        else                          col = (Color){ 27, 20, 52, 255 };
        if (it->corpTint != 255)
            col = nf_lerp_color(col, corps_get(it->corpTint)->secondary, 0.06f);
        col = nf_lerp_color(col, env->sky[2], day);
        // v5: ORBITAL far layers go light and blue — deep aerial perspective
        if (scenery_current() == 1 && l->parallax < 0.4f) {
            col = nf_lerp_color(col, (Color){ 158, 196, 224, 255 }, 0.42f);
            haze = nf_clampf(haze + 0.22f, 0.0f, 0.92f);
        }

        int sx = (int)(origin.x + it->x * zoom);
        int sy = (int)(origin.y + it->y * zoom);
        int sw = (int)(it->w * zoom) + 1;
        int sh = (int)(it->h * zoom) + 1;
        Color colBot = nf_lerp_color(col, env->sky[2], nf_clampf(haze, 0.0f, 0.85f));
        u8 kk = it->kind & 0x7f;   // mega variants keep their base kind
        switch (kk) {
        case SILK_STACK: {
            // smokestack: taper to the top, wider base skirt
            f32 cx = (f32)sx + sw * 0.5f;
            f32 wTop = sw * 0.6f;
            DrawTriangle((Vector2){ (f32)sx, (f32)(sy + sh) },
                         (Vector2){ (f32)(sx + sw), (f32)(sy + sh) },
                         (Vector2){ cx + wTop * 0.5f, (f32)sy }, col);
            DrawTriangle((Vector2){ (f32)sx, (f32)(sy + sh) },
                         (Vector2){ cx + wTop * 0.5f, (f32)sy },
                         (Vector2){ cx - wTop * 0.5f, (f32)sy }, colBot);
            break;
        }
        case SILK_COOLING: {
            // cooling tower: waist silhouette
            f32 cx = (f32)sx + sw * 0.5f;
            f32 wW = sw * 0.66f, wM = sw * 0.92f;
            f32 yW = (f32)(sy + sh * 0.45f);
            DrawTriangle((Vector2){ (f32)sx, (f32)(sy + sh) },
                         (Vector2){ cx - wW * 0.5f, yW },
                         (Vector2){ cx - wM * 0.5f, (f32)sy }, col);
            DrawTriangle((Vector2){ (f32)sx, (f32)(sy + sh) },
                         (Vector2){ cx + wM * 0.5f, (f32)sy },
                         (Vector2){ cx + wW * 0.5f, yW }, col);
            DrawTriangle((Vector2){ (f32)(sx + sw), (f32)(sy + sh) },
                         (Vector2){ cx + wW * 0.5f, yW },
                         (Vector2){ cx + wM * 0.5f, (f32)sy }, colBot);
            break;
        }
        case SILK_DOME: {
            // dome on a podium
            f32 cx = (f32)sx + sw * 0.5f;
            DrawEllipse((int)cx, (int)(sy + sh * 0.72f), (int)(sw * 0.5f),
                        (int)(sh * 0.72f), col);
            DrawRectangle(sx, (int)(sy + sh * 0.72f), sw,
                          (int)(sh * 0.30f) + 1, colBot);
            break;
        }
        case SILK_DISC: {
            // v6: slender orbital tower — ONE disc crown on a thin stalk
            // (the v5 second pod + skybridge + platform rendered as rows of
            // horizontal planks at silhouette distance). A slim ring arc on
            // some towers and a tiny pod keep the variety.
            f32 cx = (f32)sx + sw * 0.5f;
            // v6: the disc is 2x the stalk (not 10x) — the old proportions
            // read as mushrooms/tables at silhouette distance
            int stalkW = (int)nf_maxf(2.0f, sw * 0.30f) + 1;
            DrawRectangle((int)(cx - stalkW * 0.5f), sy, stalkW, sh, col);
            // tapering collars under the crown
            DrawRectangle((int)(cx - sw * 0.34f), (int)(sy + sh * 0.10f),
                          (int)(sw * 0.68f) + 1, (int)(sh * 0.05f) + 1, colBot);
            // disc crown at the top
            DrawRectangle((int)(cx - sw * 0.5f), (int)(sy + sh * 0.02f),
                          sw, (int)(sh * 0.08f) + 1, col);
            // ring arc on some towers
            if ((it->seed & 3) == 0) {
                DrawCircleLines((int)cx, (int)(sy + sh * 0.07f),
                                (int)(sw * 0.36f), colBot);
            }
            // one small pod far down the stalk — v7: tethered to the stalk
            // with a support strut (floating platforms need visible
            // supports, owner rule)
            if (((it->seed >> 5) & 3) == 1) {
                f32 podY = sy + sh * 0.58f;
                DrawRectangle((int)(cx - sw * 0.16f), (int)podY,
                              (int)(sw * 0.32f) + 1,
                              (int)nf_maxf(1.0f, sh * 0.03f) + 1, colBot);
                DrawLine((int)cx, (int)(podY + sh * 0.03f), (int)cx,
                         (int)(podY + sh * 0.10f), colBot);
                DrawRectangle((int)(cx - sw * 0.05f),
                              (int)(podY + sh * 0.10f),
                              (int)(sw * 0.10f) + 1,
                              (int)nf_maxf(1.0f, sh * 0.02f) + 1, col);
            }
            break;
        }
        case SILK_SPIRE: {
            // thin spire with a cap stripe
            f32 cx = (f32)sx + sw * 0.5f;
            DrawTriangle((Vector2){ (f32)sx, (f32)(sy + sh) },
                         (Vector2){ (f32)(sx + sw), (f32)(sy + sh) },
                         (Vector2){ cx, (f32)sy }, col);
            DrawRectangle((int)(cx - sw * 0.22f), (int)(sy + sh * 0.30f),
                          (int)(sw * 0.44f) + 1, (int)(sh * 0.05f) + 1, colBot);
            break;
        }
        case SILK_CRANE: {
            // harbor crane: mast + jib
            f32 cx = (f32)sx + sw * 0.3f;
            DrawRectangle((int)(cx - sw * 0.05f), sy, (int)(sw * 0.1f) + 1, sh, col);
            DrawRectangle((int)(cx - sw * 0.16f), (int)(sy + sh - sh * 0.06f),
                          (int)(sw * 0.32f) + 1, (int)(sh * 0.06f) + 1, colBot);
            DrawLine((int)cx, sy, (int)(cx + sw * 0.8f), (int)(sy + sh * 0.06f),
                     nf_fade(col, 200));
            DrawLine((int)cx, (int)(sy + sh * 0.10f),
                     (int)(cx + sw * 0.8f), (int)(sy + sh * 0.06f),
                     nf_fade(colBot, 170));
            break;
        }
        case SILK_TOWER:
        default:
            DrawRectangleGradientV(sx, sy, sw, sh, col, colBot);
            // tower cap stripe
            DrawRectangle(sx, (int)(sy + sh * 0.22f), sw, (int)(sh * 0.05f) + 1,
                          colBot);
            break;
        }

        // mega silhouettes get red aviation beacons
        if (it->kind >= 2) {
            bool on = fmodf(time * 0.7f + (it->seed % 71) * 0.13f, 1.8f) < 0.25f;
            if (on && env->neon > 0.2f)
                DrawCircle(sx + sw / 2, sy - 3, 2.0f,
                           nf_fade((Color){ 255, 60, 60, 255 },
                                   (u8)(220 * env->neon)));
        }
        if (!detailed) continue;

        // distant / mid layers: sparse window dots, visible after dusk
        if (zoom > 0.45f && env->windows > 0.15f) {
            Color winCol = nf_fade((l->parallax < 0.4f) ? (Color){ 120, 140, 190, 255 }
                                                        : (Color){ 150, 170, 210, 255 },
                                   (u8)(nf_clampf(env->windows, 0.0f, 1.0f) * 130.0f));
            winCol = nf_lerp_color(winCol, env->sky[2], nf_clampf(haze, 0.0f, 0.85f));
            int rows = (int)(it->h / 40.0f);
            int cols = (int)(it->w / 26.0f);
            for (int r = 0; r < rows; r++) {
                for (int c2 = 0; c2 < cols; c2++) {
                    u32 h = nf_hash_u32((u32)(it->x + r * 31 + c2 * 17));
                    if ((h & 7) < 2) {
                        int px = sx + (int)((c2 + 0.6f) * 26.0f * zoom);
                        int py = sy + (int)((r + 0.6f) * 40.0f * zoom);
                        DrawPixel(px, py, winCol);
                    }
                }
            }
        }
    }

    // v7: GROUND THE SKYLINE — a haze bank dissolves from the layer's
    // ground line downward (city smog / cloud deck / ice mist / sea fret).
    // The old layers ended on the line with black space below: the towers
    // floated like mushrooms over a void (owner review of orbital_6 &
    // friends). The bank fades to transparent, nearer layers paint over it,
    // and buildings + the street close the bottom of the frame.
    f32 gy = origin.y + l->baseY * zoom;
    if (gy < (f32)screenH && gy > -4.0f) {
        f32 bankH = (f32)screenH * (0.30f + 0.34f * (1.0f - l->parallax));
        Color c0 = nf_lerp_color(layerCol, env->sky[2],
                                 nf_clampf(haze + 0.22f, 0.0f, 0.85f));
        // v8: the flat slab becomes a base gradient at reduced strength —
        // the ground detail tile above it carries the depth
        u8 topA = (u8)nf_clampf(130.0f * (0.60f + 0.40f * env->fog), 0.0f, 200.0f);
        DrawRectangleGradientV(0, (int)gy, screenW, (int)bankH + 1,
                               nf_fade(c0, topA), nf_fade(c0, 0));
        // tiled ground detail: plane + mist streaks + low silhouettes +
        // ground lights, anchored to the layer's world x (parallax)
        int li = l->parallax < 0.2f ? 0 : (l->parallax < 0.4f ? 1 : 2);
        Color base, mist, stub, lightCol;
        ground_palette(scenery_current(), li, layerCol, &base, &mist, &stub,
                       &lightCol);
        if (G_TILES[li].scenery != scenery_current() ||
            G_TILES[li].rt.texture.id == 0)
            ground_tile_build(li, base, mist, stub, lightCol);
        f32 nightFade = nf_clampf(env->windows * 0.6f + 0.4f, 0.0f, 1.0f);
        ground_tile_draw(li, gy, zoom, origin, 235.0f * nightFade, screenW);
        nf_stats_add(NF_ST_SIL, 1);
    }
}

// ---------------------------------------------------------------------------
// Foreground layer (parallax 1.35): SHORT street furniture only — junction
// boxes, bollards, cable spools, traffic signs and steam vents. Nothing tall:
// every element stays within ~150 world px of the street line, so the close
// layer can never cross the sky or tower over the facades (the v3 "long dark
// bars" bug was utility poles up to 900 px here; --selftest-layout now
// enforces the height cap on this layer).
// tallest prop per cell (world px above the street) — the layout test
// asserts this stays under NF_FG_MAX_HEIGHT
f32 render_foreground_prop_height(i32 i) {
    u32 h = nf_hash_u32((u32)i * 2654435761u);
    f32 height = 0.0f;
    switch ((h >> 4) & 3) {
    case 0: height = 46.0f; break;    // junction box
    case 1: height = 34.0f; break;    // bollards
    case 2: height = 120.0f; break;   // traffic sign on a short post
    default: break;
    }
    if (((h >> 3) & 3) == 0) height = nf_maxf(height, 150.0f);  // steam
    return height;
}

f32 render_foreground_max_height(void) { return NF_FG_MAX_HEIGHT; }

static void draw_foreground(const CameraState *cam, int screenW, int screenH, f32 time) {
    f32 p = NF_PARALLAX_FOREGROUND;
    WorldRect vis = cam_visible_rect(cam, p, screenW, screenH);
    f32 zoom = cam->zoom;
    Vector2 origin = { screenW * 0.5f - cam->x * p * zoom,
                       screenH * 0.5f - cam->y * p * zoom };
    f32 baseY = NF_Y_STREET * p + 4.0f;   // sidewalk surface in layer space
    f32 cell = 460.0f;

    i32 i0 = (i32)floorf((vis.x - 140.0f) / cell) - 1;
    i32 i1 = (i32)ceilf((vis.x + vis.w + 140.0f) / cell) + 1;
    Color metal = { 7, 8, 14, 255 };
    Color metal2 = { 16, 18, 26, 255 };

    for (i32 i = i0; i <= i1; i++) {
        u32 h = nf_hash_u32((u32)i * 2654435761u);
        f32 x = i * cell + (h & 63) * 5.0f;
        f32 sx = origin.x + x * zoom;
        f32 syBase = origin.y + baseY * zoom;
        if (nf_dbg_active())
            nf_dbg_rec(nf_dbg_id('O', (u32)i + 1000000u), sx, syBase,
                       zoom);   // size field unused: props are hash-shaped

        switch ((h >> 4) & 3) {
        case 0: {  // junction box with hazard stripe + status LED
            f32 w = 34.0f, hh = 46.0f;
            DrawRectangle((int)((sx - w * 0.5f) * zoom), (int)(syBase - hh * zoom),
                          (int)(w * zoom) + 1, (int)(hh * zoom) + 1, metal);
            DrawRectangle((int)((sx - w * 0.5f) * zoom), (int)(syBase - hh * zoom),
                          (int)(w * zoom) + 1, (int)(3.0f * zoom) + 1, metal2);
            bool on = fmodf(time * 0.8f + (h & 15) * 0.3f, 1.6f) < 0.5f;
            DrawRectangle((int)((sx + 8.0f) * zoom), (int)(syBase - 30.0f * zoom),
                          3, 3, on ? (Color){ 90, 255, 140, 230 }
                                   : (Color){ 40, 90, 60, 120 });
            break;
        }
        case 1: {  // bollard pair with worn reflectors
            for (int k = 0; k < 2; k++) {
                f32 bx = sx + (k ? 26.0f : -30.0f);
                DrawRectangle((int)(bx * zoom), (int)(syBase - 34.0f * zoom),
                              (int)(6.0f * zoom) + 1, (int)(34.0f * zoom) + 1, metal);
                DrawRectangle((int)(bx * zoom), (int)(syBase - 34.0f * zoom),
                              (int)(6.0f * zoom) + 1, (int)(4.0f * zoom) + 1,
                              (Color){ 120, 60, 40, 255 });
            }
            break;
        }
        case 2: {  // cable spool + a small traffic sign on a short post
            DrawRectangle((int)((sx - 14.0f) * zoom), (int)(syBase - 40.0f * zoom),
                          (int)(28.0f * zoom) + 1, (int)(40.0f * zoom) + 1, metal2);
            DrawLine((int)((sx - 10.0f) * zoom), (int)(syBase - 40.0f * zoom),
                    (int)((sx - 10.0f) * zoom), (int)syBase, metal);
            DrawLine((int)((sx + 10.0f) * zoom), (int)(syBase - 40.0f * zoom),
                    (int)((sx + 10.0f) * zoom), (int)syBase, metal);
            DrawRectangle((int)((sx + 30.0f) * zoom), (int)(syBase - 96.0f * zoom),
                          (int)(3.0f * zoom) + 1, (int)(96.0f * zoom) + 1, metal);
            DrawRectangle((int)((sx + 24.0f) * zoom), (int)(syBase - 120.0f * zoom),
                          (int)(16.0f * zoom) + 1, (int)(24.0f * zoom) + 1,
                          (Color){ 20, 40, 60, 255 });
            DrawRectangleLines((int)((sx + 24.0f) * zoom), (int)(syBase - 120.0f * zoom),
                               (int)(16.0f * zoom) + 1, (int)(24.0f * zoom) + 1,
                               (Color){ 90, 200, 255, 140 });
            break;
        }
        default:
            break;
        }

        // steam vents near the ground (kept from the old layer, shorter rise)
        if (((h >> 3) & 3) == 0) {
            f32 vx = x + 220.0f + ((h >> 16) & 63);
            for (int s = 0; s < 3; s++) {
                f32 phase = time * 0.35f + ((h >> 19) & 15) * 0.21f + s * 0.33f;
                f32 fr = fmodf(phase, 1.0f);
                f32 vy = baseY - 20.0f - fr * 130.0f;
                u8 a = (u8)(36 * (1.0f - fr));
                DrawCircle((int)(origin.x + (vx + sinf(phase * 5.0f + s) * 9.0f) * zoom),
                           (int)(origin.y + vy * zoom),
                           (6.0f + fr * 13.0f) * zoom,
                           nf_fade((Color){ 170, 180, 200, 255 }, a));
            }
        }
    }
}

// ---------------------------------------------------------------------------
// The world itself (all layers) — drawn either straight to the backbuffer
// or into the CRT render target.
static void render_scene(App *app) {
    // Draw order guarantees: sky first, ground behind the buildings (their
    // foundations sink into it), then BUILDINGS, then ROADS — the street and
    // the elevated decks always render in front of the facades — then the
    // billboards hang over the roads, cars, people, foreground last.
    sky_draw(&app->env, &app->cam, app->screenW, app->screenH, app->time);
    draw_sil_layer(&app->world.skyline, &app->cam, &app->env, app->screenW, app->screenH, false, app->time);
    draw_sil_layer(&app->world.distant, &app->cam, &app->env, app->screenW, app->screenH, true, app->time);
    draw_sil_layer(&app->world.mid, &app->cam, &app->env, app->screenW, app->screenH, true, app->time);
    // HUD panel rects: ads under them fade out instead of being half-hidden
    Rectangle hudPanels[8];
    int hudPanelCount = hud_panel_rects(app, hudPanels, 8);

    blimps_draw(app->bills, &app->cam, app->screenW, app->screenH, app->time, &app->env);
    ground_draw_back(&app->world, &app->cam, app->screenW, app->screenH, app->time, &app->env);
    buildings_draw(&app->world, &app->cam, app->screenW, app->screenH, app->time, &app->env);
    buildings_draw_pipes(&app->world, &app->cam, app->screenW, app->screenH, app->time);
    roads_draw(&app->world, &app->cam, app->screenW, app->screenH, app->time, &app->env);
    ground_draw_props(&app->world, &app->cam, app->screenW, app->screenH,
                      app->time, &app->env);
    billboards_draw(app->bills, &app->world, &app->cam, app->screenW, app->screenH,
                    app->time, &app->env, hudPanels, hudPanelCount);
    traffic_draw(app->traffic, &app->world, &app->cam, app->screenW, app->screenH, app->time, &app->env);
    people_draw(app->people, &app->world, &app->cam, app->screenW, app->screenH, app->time, 1.0f);
    draw_foreground(&app->cam, app->screenW, app->screenH, app->time);
}

void render_world(App *app) {
    Env *e = &app->env;
    if (e->crtOn) {
        // (re)create the render target on window resize
        if (e->rt.texture.id == 0 || e->rtW != app->screenW || e->rtH != app->screenH) {
            if (e->rt.texture.id != 0) UnloadRenderTexture(e->rt);
            e->rt = LoadRenderTexture(app->screenW, app->screenH);
            e->rtW = app->screenW;
            e->rtH = app->screenH;
        }
        BeginTextureMode(e->rt);
        ClearBackground(BLACK);
        render_scene(app);
        EndTextureMode();

        BeginShaderMode(e->crtShader);
        f32 t = app->time;
        SetShaderValue(e->crtShader, e->crtTimeLoc, &t, SHADER_UNIFORM_FLOAT);
        DrawTextureRec(e->rt.texture,
                       (Rectangle){ 0, 0, (f32)e->rtW, -(f32)e->rtH },
                       (Vector2){ 0, 0 }, WHITE);
        EndShaderMode();
    } else {
        render_scene(app);
    }

    // weather overlays sit on top of everything world-ish (before the HUD)
    env_draw_overlays(e, app->screenW, app->screenH, app->time);
}

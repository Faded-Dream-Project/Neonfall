// ---------------------------------------------------------------------------
// sky.c — see sky.h. Everything here is deterministic from the seed.
//
// Budget (primitives per frame, measured in the FPS overlay as SKY):
//   1 gradient (2 rects) + 1 cache blit + celestial (<= 12) + satellites
//   (<= 10) + comet (<= 6) + aurora (<= 48) + searchlights (<= 4) +
//   megastructures (<= 28) + sky lanes (<= 60)  ->  well under 200.
// ---------------------------------------------------------------------------
#include "sky.h"
#include "environment.h"
#include "stats.h"

#include "raylib.h"
#include "rlgl.h"
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------------------
// state
static SkyParams s_params;
static bool s_ready = false;
static RenderTexture2D s_rt;
static int s_rtW = 960, s_rtH = 540;

// ---------------------------------------------------------------------------
// value noise + fbm (for the nebula clouds)
static f32 vnoise(f32 x, f32 y, u32 seed) {
    i32 xi = (i32)floorf(x), yi = (i32)floorf(y);
    f32 xf = x - (f32)xi, yf = y - (f32)yi;
    u32 sa = seed * 1274126177u;
    u32 h00 = nf_hash_u32((u32)xi * 374761393u + (u32)yi * 668265263u + sa);
    u32 h10 = nf_hash_u32((u32)(xi + 1) * 374761393u + (u32)yi * 668265263u + sa);
    u32 h01 = nf_hash_u32((u32)xi * 374761393u + (u32)(yi + 1) * 668265263u + sa);
    u32 h11 = nf_hash_u32((u32)(xi + 1) * 374761393u + (u32)(yi + 1) * 668265263u + sa);
    f32 n00 = (h00 & 0xffffu) / 65536.0f, n10 = (h10 & 0xffffu) / 65536.0f;
    f32 n01 = (h01 & 0xffffu) / 65536.0f, n11 = (h11 & 0xffffu) / 65536.0f;
    f32 sx = xf * xf * (3.0f - 2.0f * xf), sy = yf * yf * (3.0f - 2.0f * yf);
    return nf_lerpf(nf_lerpf(n00, n10, sx), nf_lerpf(n01, n11, sx), sy);
}

static f32 fbm(f32 x, f32 y, u32 seed) {
    return vnoise(x, y, seed) * 0.55f +
           vnoise(x * 2.13f, y * 2.13f, seed + 7u) * 0.30f +
           vnoise(x * 4.31f, y * 4.31f, seed + 13u) * 0.15f;
}

// ---------------------------------------------------------------------------
// cache build: stars + nebula + ring arcs, all at "infinite distance"
static void build_cache(void) {
    if (s_rt.id == 0) s_rt = LoadRenderTexture(s_rtW, s_rtH);
    BeginTextureMode(s_rt);
    ClearBackground(BLANK);

    // nebula: value-noise clouds painted into an image, then blitted (soft
    // blur from the upscale is exactly the look we want)
    {
        const int NW = 480, NH = 270;
        Image img = GenImageColor(NW, NH, BLANK);
        Color *px = (Color *)img.data;
        u32 seed = (u32)(s_params.seed >> 32);
        for (int y = 0; y < NH; y++) {
            for (int x = 0; x < NW; x++) {
                f32 n = fbm(x * 0.020f, y * 0.030f, seed);
                // two horizontal cloud bands, denser toward the top third
                f32 band = 1.0f;
                if (y < NH * 0.16f) band = 0.15f;
                else if (y > NH * 0.68f) band = nf_clampf(1.2f - (y - NH * 0.68f) / (NH * 0.3f), 0.0f, 1.0f);
                f32 a = nf_clampf((n - 0.44f) * 2.6f, 0.0f, 1.0f) * 118.0f * band;
                Color c = nf_lerp_color(s_params.nebulaA, s_params.nebulaB,
                                        vnoise(x * 0.012f, y * 0.012f, seed + 31u));
                px[y * NW + x] = (Color){ c.r, c.g, c.b, (u8)a };
            }
        }
        Texture2D neb = LoadTextureFromImage(img);
        UnloadImage(img);
        DrawTexturePro(neb, (Rectangle){ 0, 0, (f32)NW, (f32)NH },
                      (Rectangle){ 0, 0, (f32)s_rtW, (f32)s_rtH },
                      (Vector2){ 0, 0 }, 0.0f, WHITE);
        UnloadTexture(neb);
    }

    // stars: hash positions, some with a cross flare; the lowest band stays
    // clear (that is where the city glow lives)
    {
        u32 seed = (u32)(s_params.seed & 0xffffffffu);
        for (int i = 0; i < s_params.starCount; i++) {
            u32 h = nf_hash_u32((u32)i * 2654435761u + seed);
            int x = (int)(h % (u32)s_rtW);
            int y = (int)((h >> 12) % (u32)(s_rtH * 3 / 4));
            u8 b = 120 + (u8)((h >> 24) & 127);
            Color c = (h & 15) < 2 ? (Color){ 190, 210, 255, b }
                                   : (Color){ 235, 240, 252, b };
            DrawPixel(x, y, c);
            if (((h >> 8) & 15) == 0) {   // a few flares
                DrawPixel(x - 1, y, nf_fade(c, 90));
                DrawPixel(x + 1, y, nf_fade(c, 90));
                DrawPixel(x, y - 1, nf_fade(c, 90));
                DrawPixel(x, y + 1, nf_fade(c, 90));
            }
        }
    }

    // orbital ring arcs: concentric ellipse arcs across the upper sky
    if (s_params.ringArcs) {
        Color arc = s_params.ringCol;
        for (int k = 0; k < 3; k++) {
            f32 rx = 1500.0f + k * 90.0f, ry = 330.0f + k * 70.0f;
            Vector2 pts[42];
            for (int i = 0; i <= 40; i++) {
                f32 a = PI * (0.08f + 0.84f * i / 40.0f);
                pts[i].x = s_rtW * 0.5f + cosf(a) * rx;
                pts[i].y = 640.0f + sinf(a) * ry;
            }
            DrawLineStrip(pts, 41, nf_fade(arc, (u8)(170 - k * 40)));
        }
    }

    EndTextureMode();
}

void sky_set_params(const SkyParams *p) {
    bool changed = !s_ready ||
                   p->sceneryId != s_params.sceneryId ||
                   p->seed != s_params.seed ||
                   p->hasPlanet != s_params.hasPlanet ||
                   p->ringArcs != s_params.ringArcs ||
                   p->starCount != s_params.starCount ||
                   memcmp(&p->nebulaA, &s_params.nebulaA, sizeof(Color)) != 0 ||
                   memcmp(&p->ringCol, &s_params.ringCol, sizeof(Color)) != 0;
    s_params = *p;
    if (changed) build_cache();
    s_ready = true;
}

// The default (NEON MEGACITY) sky parameters; Phase C's scenery system
// passes its own variants through sky_set_params.
void sky_params_default(SkyParams *out, u64 seed) {
    memset(out, 0, sizeof(*out));
    out->sceneryId = 0;
    out->seed = seed;
    out->hasPlanet = false;               // detailed moon
    out->planetU = 0.72f;
    out->planetV = 0.15f;
    out->planetR = 46.0f;
    out->planetCol = (Color){ 235, 238, 250, 255 };
    out->planetDeep = (Color){ 148, 156, 178, 255 };
    out->ringCol = (Color){ 150, 170, 210, 255 };
    out->nebulaA = (Color){ 96, 30, 92, 255 };    // magenta band
    out->nebulaB = (Color){ 24, 66, 120, 255 };   // cyan-blue band
    out->ringArcs = true;
    out->arcCol = (Color){ 120, 140, 190, 255 };
    out->auroraCol = (Color){ 70, 240, 200, 255 };
    out->megaStyle = 1;                  // space elevator
    out->megaCol = (Color){ 24, 28, 44, 255 };
    out->searchlights = 3;
    out->searchCol = (Color){ 140, 220, 255, 255 };
    out->starCount = 240;
    out->skyLaneCol = (Color){ 150, 220, 255, 255 };
    out->auroraRibbons = 3;
    out->auroraFullSky = false;
    out->cloudCount = 4;
    out->cloudCol = (Color){ 60, 44, 92, 255 };
    out->lightShafts = false;
    out->shootingStars = 2;
    out->ships = 2;
    out->shipCol = (Color){ 30, 34, 52, 255 };
    out->glowScale = 1.0f;
}

void sky_shutdown(void) {
    if (s_rt.id != 0) UnloadRenderTexture(s_rt);
    s_rt.id = 0;
    s_ready = false;
}

// Ad keep-out zone: the celestial body's screen rect (disc + margin). Must
// mirror draw_celestial's position math.
bool sky_celestial_rect(const CameraState *cam, int screenW, int screenH,
                        Rectangle *out) {
    if (!s_ready) return false;
    f32 span = (f32)screenW * 1.6f;
    // v8: same world-anchored drift rate as draw_celestial (the zoom-scaled
    // rate made the body's position depend on zoom — caught by
    // --selftest-zoom)
    f32 sx = (f32)screenW * s_params.planetU - fmodf(cam->x * 0.004f, span);
    if (sx < -200.0f) sx += span;
    if (sx > (f32)screenW + 200.0f) sx -= span;
    f32 sy = (f32)screenH * s_params.planetV;
    f32 r = s_params.planetR * nf_clampf((f32)screenH / 1080.0f, 0.7f, 1.4f);
    r *= 1.15f;   // a little margin so panels never kiss the disc
    *out = (Rectangle){ sx - r, sy - r, r * 2.0f, r * 2.0f };
    return true;
}

// ---------------------------------------------------------------------------
// live parts
static void draw_celestial(const SkyParams *p, const CameraState *cam,
                           int screenW, int screenH, f32 night, f32 time,
                           const struct Env *env) {
    // slow parallax drift; wraps so the body always comes back
    f32 span = (f32)screenW * 1.6f;
    // v8: the drift rate is WORLD-anchored (was * z — the body shifted with
    // zoom, caught by --selftest-zoom)
    f32 sx = (f32)screenW * p->planetU - fmodf(cam->x * 0.004f, span);
    if (sx < -200.0f) sx += span;
    {   // v8 zoom registry + v9 draw-level tag: the celestial body
        Rectangle cr;
        if (nf_dbg_active() &&
            sky_celestial_rect(cam, screenW, screenH, &cr))
            nf_dbg_rec(nf_dbg_id('S', 0), cr.x, cr.y, cr.width);
        nf_globj_object(nf_dbg_id('S', 0));
    }
    if (sx > (f32)screenW + 200.0f) sx -= span;
    f32 sy = (f32)screenH * p->planetV;

    if (p->hasPlanet) {
        f32 r = p->planetR * nf_clampf((f32)screenH / 1080.0f, 0.7f, 1.4f);
        // v4 glow halo: layered soft discs behind the body
        if (env->glowOn && p->glowScale > 0.0f) {
            for (int g = 3; g >= 1; g--) {
                f32 gr = r * (1.15f + 0.35f * g) * p->glowScale;
                DrawCircle((int)sx, (int)sy, (int)gr,
                           nf_fade(p->planetCol,
                                   (u8)((26 * night) / (g * g))));
            }
        }
        // rings behind the planet (upper arc)
        Vector2 back[26], front[26];
        for (int i = 0; i <= 24; i++) {
            f32 a = PI * (i / 24.0f);
            f32 x = cosf(a) * r * 2.15f;
            f32 y = sinf(a) * r * 0.42f - r * 0.18f;
            back[i].x = sx + x; back[i].y = sy + y;
            front[i].x = sx - x; front[i].y = sy - y;
        }
        Color ring = nf_fade(p->ringCol, (u8)(215 * night));
        DrawLineStrip(back, 25, ring);
        // body with latitude bands (scissored to the disc)
        int bx = (int)(sx - r), by = (int)(sy - r), bd = (int)(r * 2.0f) + 1;
        if (bx < (f32)screenW && bx + bd > 0 && by < (f32)screenH && by + bd > 0) {
            BeginScissorMode(bx, by, bd, bd);
            DrawCircle((int)sx, (int)sy, (int)r, p->planetCol);
            DrawCircle((int)sx, (int)sy, (int)(r * 0.97f),
                       nf_lerp_color(p->planetCol, p->planetDeep, 0.35f));
            for (int b = 0; b < 3; b++) {
                f32 byy = sy - r * 0.55f + r * 0.45f * (b + 0.5f);
                DrawRectangle(bx, (int)byy, bd, (int)(r * 0.16f) + 1,
                              nf_fade(p->planetDeep, 90));
            }
            // night-side terminator
            DrawCircle((int)(sx + r * 0.38f), (int)sy, (int)(r * 0.99f),
                       nf_fade(p->planetDeep, 150));
            EndScissorMode();
            nf_stats_add(NF_ST_SKY, 8);
            DrawLineStrip(front, 25, ring);
            nf_stats_add(NF_ST_SKY, 2);
        }
    } else {
        // detailed moon: disc, maria craters, crescent shadow, rim glow
        f32 r = p->planetR * nf_clampf((f32)screenH / 1080.0f, 0.7f, 1.4f);
        Color body = nf_fade(p->planetCol, (u8)(242 * night));
        if (env->glowOn && p->glowScale > 0.0f) {
            for (int g = 3; g >= 1; g--)
                DrawCircle((int)sx, (int)sy,
                           (int)(r * (1.7f + 0.5f * g) * p->glowScale),
                           nf_fade(p->planetCol,
                                   (u8)((18 * night) / (g * g))));
        }
        DrawCircle((int)sx, (int)sy, (int)r, body);
        Color deep = nf_fade(p->planetDeep, (u8)(215 * night));
        u32 seed = (u32)(p->seed & 0xffffu);
        for (int c = 0; c < 8; c++) {
            u32 h = nf_hash_u32(seed + (u32)c * 2246822519u);
            f32 cr = r * (0.07f + ((h >> 16) & 15) * 0.011f);
            f32 cx = sx + (f32)((h & 63) - 32) * 0.022f * r;
            f32 cy = sy + (f32)(((h >> 8) & 63) - 32) * 0.022f * r;
            if ((cx - sx) * (cx - sx) + (cy - sy) * (cy - sy) < (r - cr) * (r - cr))
                DrawCircle((int)cx, (int)cy, (int)cr, deep);
        }
        // crescent: sky-colored disc offset toward the light side
        DrawCircle((int)(sx - r * 0.5f), (int)(sy - r * 0.12f), (int)(r * 0.96f),
                   nf_fade(env->sky[0], (u8)(235 * night)));
        nf_stats_add(NF_ST_SKY, 12);
    }
    (void)time;
    nf_globj_object(0);   // v9: following sky elements tag themselves

}

static void draw_satellites(int screenW, int screenH, f32 night, f32 time) {
    if (night < 0.25f) return;
    for (int i = 0; i < 6; i++) {
        u32 h = nf_hash_u32((u32)i * 2654435761u + 911u);
        f32 y = (f32)((h >> 8) % (u32)(screenH * 2 / 5)) + 12.0f;
        f32 speed = 4.0f + (h & 15);
        f32 x = fmodf((f32)(h % 2000) + time * speed, (f32)screenW + 80.0f) - 40.0f;
        bool blink = fmodf(time * (0.6f + ((h >> 4) & 7) * 0.11f) + (h & 31), 2.4f) < 0.9f;
        if (!blink) continue;
        DrawPixel((int)x, (int)y, (Color){ 220, 230, 255, (u8)(200 * night) });
        if ((h & 7) == 0) {   // one has a solar panel glint
            DrawPixel((int)x - 1, (int)y, (Color){ 150, 160, 190, (u8)(140 * night) });
            DrawPixel((int)x + 1, (int)y, (Color){ 150, 160, 190, (u8)(140 * night) });
        }
    }
    nf_stats_add(NF_ST_SKY, 8);
}

static void draw_shooting_stars(const SkyParams *p, int screenW, int screenH,
                                f32 night, f32 time) {
    if (night < 0.3f) return;
    // each streak has its own hash-timed window; several can share the sky
    for (int k = 0; k < p->shootingStars; k++) {
        u32 h = nf_hash_u32((u32)k * 2654435761u + 911u);
        f32 period = 19.0f + (h & 15);
        f32 phase = fmodf(time + (h >> 8 & 63) * 0.7f, period);
        if (phase > 2.4f) continue;
        f32 t = phase / 2.4f;
        f32 x = (f32)(h % 1000) / 1000.0f * (f32)screenW
                - t * ((f32)screenW * 0.42f);
        f32 y = (f32)(h >> 4 & 255) / 255.0f * (f32)screenH * 0.38f
                + t * (f32)screenH * 0.16f;
        for (int i = 0; i < 6; i++) {
            f32 fr = (f32)i / 6.0f;
            Color c = nf_fade((Color){ 215, 230, 255, 255 },
                              (u8)((210 - i * 32) * night * (0.3f + 0.7f * t)));
            DrawLine((int)(x + fr * 34.0f), (int)(y - fr * 12.0f),
                     (int)(x + (fr + 0.2f) * 34.0f),
                     (int)(y - (fr + 0.2f) * 12.0f), c);
        }
        nf_stats_add(NF_ST_SKY, 6);
    }
}

// god rays from the celestial body toward the city
static void draw_light_shafts(const SkyParams *p, const CameraState *cam,
                              int screenW, int screenH, f32 night, f32 time) {
    if (!p->lightShafts || night < 0.25f) return;
    f32 span = (f32)screenW * 1.6f;
    f32 sx = (f32)screenW * p->planetU - fmodf(cam->x * 0.004f * cam->zoom, span);
    if (sx < -200.0f) sx += span;
    if (sx > (f32)screenW + 200.0f) sx -= span;
    f32 sy = (f32)screenH * p->planetV;
    f32 r = p->planetR * nf_clampf((f32)screenH / 1080.0f, 0.7f, 1.4f);
    f32 breathe = 0.75f + 0.25f * sinf(time * 0.3f);
    for (int k = 0; k < 5; k++) {
        f32 a = -1.15f + k * 0.5f + 0.12f * sinf(time * 0.2f + k * 1.7f);
        f32 len = (f32)screenH * (0.9f + 0.3f * breathe);
        // a thin triangle fanning down from the body
        Vector2 tip0 = { sx + cosf(a) * len * 0.8f,
                         sy + sinf(a) * len };
        Vector2 tip1 = { sx + cosf(a + 0.06f) * len * 0.8f,
                         sy + sinf(a + 0.06f) * len };
        DrawTriangle((Vector2){ sx, sy + r * 0.2f }, tip1, tip0,
                     nf_fade(p->planetCol, (u8)(11 * night * breathe)));
    }
    nf_stats_add(NF_ST_SKY, 5);
}

// drifting cloud banks with lit edges (the edge takes the sky's light)
static void draw_clouds(const SkyParams *p, int screenW, int screenH,
                        f32 night, f32 time) {
    if (p->cloudCount <= 0 || night < 0.1f) return;
    for (int k = 0; k < p->cloudCount; k++) {
        u32 h = nf_hash_u32((u32)k * 40503u + (u32)(s_params.seed & 0xffff));
        f32 span = (f32)screenW + 900.0f;
        f32 speed = 8.0f + (h & 15);
        f32 x = fmodf((h % 2000) + time * speed, span) - 450.0f;
        f32 y = (f32)screenH * (0.05f + ((h >> 8) % 30) / 100.0f);
        f32 w = 240.0f + (h >> 12 & 255);
        f32 hgt = 34.0f + (f32)((h >> 6 & 31) * (h >> 18 & 7)) * 0.5f;
        // v10 crop audit: the stacked ellipses read as flat pale blobs from
        // the street framing — soften the bank (lower alpha, more height
        // variance) so the clouds read as haze instead of discs
        Color body = nf_fade(p->cloudCol, (u8)(58 * night));
        Color edge = nf_lerp_color(p->cloudCol, p->planetCol, 0.45f);
        // stacked ellipses = a bank; the top edge catches the light
        for (int e = 0; e < 4; e++) {
            f32 ex = x + (e - 1.5f) * w * 0.22f;
            f32 ey = y + (e == 1 || e == 2 ? -hgt * 0.25f : 0.0f);
            DrawEllipse((int)ex, (int)ey, (int)(w * 0.24f), (int)(hgt * 0.5f),
                        body);
        }
        DrawEllipse((int)(x - w * 0.12f), (int)(y - hgt * 0.30f),
                    (int)(w * 0.16f), (int)(hgt * 0.26f),
                    nf_fade(edge, (u8)(78 * night)));
        DrawEllipse((int)(x + w * 0.14f), (int)(y - hgt * 0.26f),
                    (int)(w * 0.13f), (int)(hgt * 0.22f),
                    nf_fade(edge, (u8)(68 * night)));
        nf_stats_add(NF_ST_SKY, 6);
    }
}

// distant ships drifting on the far horizon
static void draw_ships(const SkyParams *p, int screenW, int screenH,
                       f32 night, f32 time) {
    if (p->ships <= 0 || night < 0.2f) return;
    for (int k = 0; k < p->ships; k++) {
        u32 h = nf_hash_u32((u32)k * 2246822519u + (u32)(s_params.seed >> 18));
        f32 span = (f32)screenW + 700.0f;
        f32 speed = 3.0f + (h & 7);
        f32 dir = (h & 8) ? 1.0f : -1.0f;
        f32 x = dir > 0.0f
            ? fmodf((h % 3000) + time * speed, span) - 350.0f
            : (f32)screenW + 350.0f - fmodf((h % 3000) + time * speed, span);
        f32 y = (f32)screenH * (0.16f + ((h >> 6) & 15) / 100.0f);
        f32 len = 44.0f + (h >> 10 & 31);
        Color col = nf_fade(p->shipCol, (u8)(150 * night));
        // hull + superstructure + a few lit windows
        DrawRectangle((int)x - (int)(len * 0.5f), (int)y, (int)len, 4, col);
        DrawRectangle((int)x - (int)(len * 0.10f), (int)y - 5, (int)(len * 0.2f),
                      5, col);
        DrawRectangle((int)x + (int)(len * 0.30f), (int)y - 3,
                      (int)(len * 0.12f), 3, col);
        if (((h >> 3) & 7) < 5) {
            Color win = nf_fade((Color){ 255, 220, 150, 255 },
                               (u8)(170 * night));
            for (int wi = 0; wi < 4; wi++)
                DrawPixel((int)(x - len * 0.34f + wi * len * 0.2f),
                          (int)y + 2, win);
        }
        // engine glow at the stern
        DrawCircle((int)(x - dir * (len * 0.5f + 2)), (int)y + 2, 2,
                   nf_fade((Color){ 120, 190, 255, 255 },
                           (u8)(160 * night)));
        nf_stats_add(NF_ST_SKY, 6);
    }
}

// v6: each ribbon is THREE smooth per-vertex-color triangle strips (wide
// faint band, mid band, thin bright lower edge) whose edges follow drifting
// sine curves. The old 18-segment rectangles made hard steps — the "green
// brick wall". The strips fade to transparent at their top edge, so the
// curtain glows at its base and dissolves upward like a real aurora.
// rlgl is used directly because raylib's DrawTriangleStrip takes one color
// for the whole strip; these need a vertical gradient per column.
static void draw_aurora(const SkyParams *p, int screenW, int screenH,
                        f32 night, f32 time) {
    if (night < 0.35f || p->auroraRibbons <= 0) return;
    // v7: 48 columns (was 22) — at 1080p the coarse column pitch made the
    // height steps read as vertical corrugation on the curtains
    const int SEG = 48;
    f32 px[2 * (SEG + 1)], py[2 * (SEG + 1)];
    static Color topCol[2 * 49], botCol[2 * 49];   // per-column strip colors
    for (int ribbon = 0; ribbon < p->auroraRibbons; ribbon++) {
        f32 frac = (f32)ribbon / (f32)p->auroraRibbons;
        f32 baseY = (f32)screenH *
                    (p->auroraFullSky ? 0.04f + frac * 0.52f
                                      : 0.10f + frac * 0.22f);
        f32 phase = time * (0.22f + frac * 0.08f);
        f32 alpha = (p->auroraFullSky ? 96.0f : 60.0f) * night *
                    (0.5f + 0.5f * sinf(time * 0.4f + ribbon * 2.1f));
        if (alpha < 6.0f) continue;
        static const f32 BAND_W[3] = { 1.00f, 0.60f, 0.24f };
        static const f32 BAND_A[3] = { 0.40f, 0.72f, 1.30f };
        for (int band = 0; band < 3; band++) {
            for (int s = 0; s <= SEG; s++) {
                f32 t = (f32)s / (f32)SEG;
                f32 x = t * (f32)screenW;
                f32 sway = sinf(phase + t * 9.0f + ribbon * 1.3f) *
                               (p->auroraFullSky ? 22.0f : 14.0f) +
                           sinf(phase * 1.7f + t * 23.0f + ribbon * 2.0f) * 6.0f;
                f32 hAmp = (band == 2) ? 8.0f : 26.0f;
                // v7: the thin bright base band keeps a nearly constant
                // thickness — its per-column width steps were the visible
                // "bar code" striping
                f32 h = (58.0f + hAmp * sinf(phase * 1.3f + t * 7.0f +
                                             ribbon * 0.7f)) *
                        (p->auroraFullSky ? 1.35f : 1.0f) * BAND_W[band] *
                        nf_clampf(night, 0.0f, 1.0f);
                u8 a = (u8)nf_clampf(alpha * BAND_A[band], 0.0f, 235.0f);
                Color edge = p->auroraCol;
                // v7: colour drift along the ribbon is CONTINUOUS (the old
                // every-7th-column bucket drew regular bright stripes)
                f32 drift = 0.5f + 0.5f * sinf(t * 11.0f + ribbon * 2.4f);
                edge = nf_lerp_color(edge, WHITE, 0.32f * drift * drift);
                px[2 * s] = x;
                py[2 * s] = baseY + sway - h;              // top: transparent
                px[2 * s + 1] = x;
                py[2 * s + 1] = baseY + sway + h * 0.30f;  // base: bright
                topCol[2 * s] = nf_fade(edge, 0);
                topCol[2 * s + 1] = nf_fade(edge, 0);
                botCol[2 * s] = nf_fade(edge, a);
                botCol[2 * s + 1] = nf_fade(edge, a);
            }
            rlSetTexture(rlGetTextureIdDefault());
            rlBegin(RL_TRIANGLES);
            for (int s = 0; s < SEG; s++) {
                int i0 = 2 * s, i1 = 2 * s + 1, i2 = 2 * s + 2, i3 = 2 * s + 3;
                rlColor4ub(topCol[i0].r, topCol[i0].g, topCol[i0].b, topCol[i0].a);
                rlVertex2f(px[i0], py[i0]);
                rlColor4ub(botCol[i1].r, botCol[i1].g, botCol[i1].b, botCol[i1].a);
                rlVertex2f(px[i1], py[i1]);
                rlColor4ub(topCol[i2].r, topCol[i2].g, topCol[i2].b, topCol[i2].a);
                rlVertex2f(px[i2], py[i2]);
                rlColor4ub(topCol[i2].r, topCol[i2].g, topCol[i2].b, topCol[i2].a);
                rlVertex2f(px[i2], py[i2]);
                rlColor4ub(botCol[i1].r, botCol[i1].g, botCol[i1].b, botCol[i1].a);
                rlVertex2f(px[i1], py[i1]);
                rlColor4ub(topCol[i3].r, topCol[i3].g, topCol[i3].b, topCol[i3].a);
                rlVertex2f(px[i3], py[i3]);
            }
            rlEnd();
            nf_stats_add(NF_ST_PRIMS, SEG * 2);
            nf_stats_add(NF_ST_API, 1);
        }
    }
    nf_stats_add(NF_ST_SKY, p->auroraRibbons * 3);
}

// rotating searchlight beams from behind the skyline
static void draw_searchlights(const SkyParams *p, const CameraState *cam,
                              int screenW, int screenH, f32 night, f32 time,
                              f32 cityLight) {
    if (night < 0.30f) return;
    night *= cityLight;   // they are city lights: out during a blackout
    f32 z = cam->zoom;
    Vector2 origin = { (f32)screenW * 0.5f - cam->x * 0.08f * z,
                       (f32)screenH * 0.5f - cam->y * 0.08f * z };
    f32 baseY = 520.0f * z;   // just above the far skyline in layer space
    for (int i = 0; i < p->searchlights; i++) {
        u32 h = nf_hash_u32((u32)i * 40503u + (u32)(s_params.seed & 0xffffu));
        f32 bx = origin.x + ((h % 24000) + 800.0f) * 0.08f * z;
        if (bx < -80.0f || bx > (f32)screenW + 80.0f) continue;
        f32 ang = sinf(time * 0.23f + i * 2.2f) * 0.5f;
        f32 len = (f32)screenH * 1.15f;
        f32 dx = sinf(ang) * len, dy = -cosf(ang) * len;
        Color c = nf_fade(p->searchCol, (u8)(26 * night));
        DrawTriangle((Vector2){ bx - 10.0f * z, origin.y + baseY },
                     (Vector2){ bx + 10.0f * z, origin.y + baseY },
                     (Vector2){ bx + dx, origin.y + baseY + dy }, c);
        DrawTriangle((Vector2){ bx - 10.0f * z, origin.y + baseY },
                     (Vector2){ bx + dx, origin.y + baseY + dy },
                     (Vector2){ bx - 10.0f * z - 1.0f, origin.y + baseY }, c);
    }
    nf_stats_add(NF_ST_SKY, 4);
}

// horizon megastructures at a deep parallax (behind the skyline layer)
static void draw_megastructures(const SkyParams *p, const CameraState *cam,
                                int screenW, int screenH, f32 time) {
    if (p->megaStyle == 0) return;
    f32 z = cam->zoom;
    Vector2 origin = { (f32)screenW * 0.5f - cam->x * 0.08f * z,
                       (f32)screenH * 0.5f - cam->y * 0.08f * z };
    // layer-space horizon (matches the skyline layer's ground line)
    f32 horizon = NF_WORLD_H * 0.86f * 0.10f;
    Color col = p->megaCol;
    u32 seed = (u32)(s_params.seed >> 40);

    if (p->megaStyle == 1) {
        // space elevator: tether, ground station, climber
        i32 cell = 13000;
        f32 visX = cam->x * 0.08f;
        i32 i0 = (i32)floorf((visX - (f32)screenW) / (f32)cell) - 1;
        i32 i1 = (i32)ceilf((visX + (f32)screenW * 1.5f) / (f32)cell) + 1;
        for (i32 i = i0; i <= i1; i++) {
            u32 h = nf_hash_u32((u32)i * 2654435761u + seed);
            f32 mx = (f32)i * (f32)cell + (h % 4000) * 0.9f;
            f32 sx = origin.x + mx * z;
            if (sx < -100.0f || sx > (f32)screenW + 100.0f) continue;
            f32 base = origin.y + horizon * z;
            DrawLineEx((Vector2){ sx, base }, (Vector2){ sx, -240.0f * z },
                       nf_maxf(1.0f, 2.6f * z), col);
            // ground anchor station
            DrawRectangle((int)(sx - 26.0f * z), (int)(base - 16.0f * z),
                          (int)(52.0f * z) + 1, (int)(18.0f * z) + 1, col);
            // climber light crawling up/down
            f32 ct = fmodf(time * 0.05f + (h & 15) * 0.07f, 1.0f);
            f32 cy = base - 20.0f - ct * 700.0f;
            DrawRectangle((int)(sx - 2.5f * z), (int)(origin.y + cy * z),
                          (int)(5.0f * z) + 1, (int)(7.0f * z) + 1,
                          (Color){ 255, 230, 160, 235 });
            // top station far above
            DrawRectangle((int)(sx - 9.0f * z), (int)(origin.y - 780.0f * z),
                          (int)(18.0f * z) + 1, (int)(8.0f * z) + 1, col);
        }
        nf_stats_add(NF_ST_SKY, 12);
    } else if (p->megaStyle == 2) {
        // arcology domes: huge half-domes on the far horizon
        i32 cell = 5200;
        f32 visX = cam->x * 0.08f;
        i32 i0 = (i32)floorf((visX - (f32)screenW) / (f32)cell) - 1;
        i32 i1 = (i32)ceilf((visX + (f32)screenW) / (f32)cell) + 1;
        for (i32 i = i0; i <= i1; i++) {
            u32 h = nf_hash_u32((u32)i * 2246822519u + seed);
            if ((h & 3) == 0) continue;
            f32 mx = (f32)i * (f32)cell + (h % 900) * 0.8f;
            f32 sx = origin.x + mx * z;
            if (sx < -400.0f || sx > (f32)screenW + 400.0f) continue;
            f32 r = (140.0f + ((h >> 8) & 127)) * z;
            f32 base = origin.y + horizon * z;
            DrawEllipse((int)sx, (int)base, (int)r, (int)(r * 0.62f), col);
            // arch ribs
            for (int k = 1; k < 4; k++)
                DrawLine((int)(sx - r + k * r * 0.25f * 2.0f * 0.25f + r * 0.25f * k * 0.5f),
                         (int)base,
                         (int)(sx - r * 0.8f + k * r * 0.45f), (int)(base - r * 0.55f),
                         nf_fade(col, 160));
        }
        nf_stats_add(NF_ST_SKY, 14);
    } else if (p->megaStyle == 3) {
        // skybridges: long thin spans with tiny lights between far towers
        for (int k = 0; k < 2; k++) {
            f32 spanY = horizon - 40.0f - k * 26.0f;
            for (i32 seg = -1; seg < 40; seg++) {
                u32 h = nf_hash_u32((u32)seg * 40503u + seed + (u32)k * 77u);
                f32 x0 = (f32)seg * 2400.0f + (h % 600);
                f32 x1 = x0 + 1400.0f + (h >> 8) % 900;
                f32 sx0 = origin.x + x0 * z, sx1 = origin.x + x1 * z;
                if (sx1 < -50.0f || sx0 > (f32)screenW + 50.0f) continue;
                DrawLine((int)sx0, (int)(origin.y + spanY * z),
                         (int)sx1, (int)(origin.y + spanY * z), col);
                DrawLine((int)sx0, (int)(origin.y + (spanY - 14.0f) * z),
                         (int)sx1, (int)(origin.y + (spanY - 14.0f) * z),
                         nf_fade(col, 140));
                // pylons at the ends
                DrawLine((int)sx0, (int)(origin.y + spanY * z),
                         (int)sx0, (int)(origin.y + (spanY - 90.0f) * z), col);
                DrawLine((int)sx1, (int)(origin.y + spanY * z),
                         (int)sx1, (int)(origin.y + (spanY - 90.0f) * z), col);
            }
        }
        nf_stats_add(NF_ST_SKY, 16);
    }
}

// glowing sky-lane traffic between the towers (behind the buildings)
static void draw_sky_lanes(const SkyParams *p, const CameraState *cam,
                           int screenW, int screenH, f32 time, f32 night,
                           f32 cityLight) {
    static const f32 LANE_Y[2] = { 4680.0f, 4830.0f };
    Vector2 origin = { (f32)screenW * 0.5f - cam->x * cam->zoom,
                       (f32)screenH * 0.5f - cam->y * cam->zoom };
    f32 z = cam->zoom;
    for (int l = 0; l < 2; l++) {
        f32 sy = origin.y + LANE_Y[l] * z;
        if (sy < -20.0f || sy > (f32)screenH + 20.0f) continue;
        // faint lane dashes
        i32 d0 = (i32)floorf((origin.x > 0 ? -origin.x / z : origin.x / -z) / 160.0f) - 1;
        (void)d0;
        f32 xStart = -fmodf(cam->x * z, 160.0f * z) - 160.0f * z + origin.x - (f32)screenW * 0.5f;
        for (f32 dx = xStart; dx < (f32)screenW + 60.0f; dx += 160.0f * z) {
            if (dx < -20.0f) continue;
            DrawRectangle((int)dx, (int)sy, (int)(14.0f * z) + 1, 1,
                          nf_fade(p->skyLaneCol,
                                  (u8)((40 + 40 * night) * cityLight)));
        }
        // vehicles: tiny glowing dots with light trails
        for (int i = 0; i < 9; i++) {
            u32 h = nf_hash_u32((u32)l * 77777u + (u32)i * 2654435761u +
                                (u32)(s_params.seed >> 24));
            f32 span = (f32)screenW + 260.0f;
            f32 speed = (70.0f + (h & 63)) * ((l == 0) ? 1.0f : -1.0f);
            f32 x = fmodf((f32)(h % 3000) + time * speed, span);
            if (x < 0.0f) x += span;
            x -= 130.0f;
            f32 drift = sinf(time * 0.6f + (h & 31)) * 1.5f;
            f32 y = sy + drift;
            Color c = nf_fade(p->skyLaneCol, (u8)(235 * cityLight));
            DrawRectangle((int)x, (int)y, 2, 2, c);
            DrawLine((int)x - ((speed > 0) ? 10 : -10), (int)y, (int)x, (int)y,
                     nf_fade(c, 120));
        }
        nf_stats_add(NF_ST_SKY, 24);
    }
}

// ---------------------------------------------------------------------------
void sky_draw(const Env *env, const CameraState *cam,
              int screenW, int screenH, f32 time) {
    if (!s_ready) return;
    f32 night = nf_clampf(env->windows, 0.0f, 1.0f);

    // 1. live gradient from the environment tables
    int half = screenH / 2;
    DrawRectangleGradientV(0, 0, screenW, half, env->sky[0], env->sky[1]);
    DrawRectangleGradientV(0, half, screenW, half, env->sky[1], env->sky[2]);
    nf_stats_add(NF_ST_SKY, 2);

    // 2. static cache (stars + nebula + ring arcs), tinted by night
    DrawTexturePro(s_rt.texture,
                   (Rectangle){ 0, 0, (f32)s_rtW, -(f32)s_rtH },
                   (Rectangle){ 0, 0, (f32)screenW, (f32)screenH },
                   (Vector2){ 0, 0 }, 0.0f,
                   nf_fade(WHITE, (u8)(255 * nf_clampf(0.12f + night * 0.88f, 0.0f, 1.0f))));
    nf_stats_add(NF_ST_SKY, 1);

    // 3. weather veil over the sky region
    if (env->fog > 0.03f)
        DrawRectangle(0, 0, screenW, (int)((f32)screenH * 0.62f),
                      nf_fade(env->tint, (u8)(34 * env->fog)));

    // 4. live elements
    draw_celestial(&s_params, cam, screenW, screenH, night, time, env);
    draw_light_shafts(&s_params, cam, screenW, screenH, night, time);
    draw_satellites(screenW, screenH, night, time);
    draw_shooting_stars(&s_params, screenW, screenH, night, time);
    draw_ships(&s_params, screenW, screenH, night, time);
    draw_clouds(&s_params, screenW, screenH, night, time);
    draw_aurora(&s_params, screenW, screenH, night, time);
    draw_megastructures(&s_params, cam, screenW, screenH, time);
    // city-owned sky lights (searchlights, sky-lane traffic) fade out during
    // a blackout; the sky itself keeps glowing like a real night sky
    f32 cityLight = env->blackoutT > 0.0f ? 0.15f : 1.0f;
    draw_searchlights(&s_params, cam, screenW, screenH, night, time, cityLight);
    draw_sky_lanes(&s_params, cam, screenW, screenH, time, night, cityLight);
}

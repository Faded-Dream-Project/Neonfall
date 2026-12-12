// ---------------------------------------------------------------------------
// billboards.c — animated billboards on building facades + news ticker.
//
// Slots are attached to buildings at generation time (wide facades mostly);
// the array stays sorted by x so drawing binary-searches the visible range
// like buildings.c. Scrolling text is clipped with BeginScissorMode on the
// world rect converted to screen space (zoom-aware). The ticker headline
// rotates every ~45 s; the two in-world BB_NEWS screens show it huge.
// All "company rivalry" lives in text colors and headlines only.
// ---------------------------------------------------------------------------
#include "billboards.h"
#include "environment.h"
#include "stats.h"

#include "raylib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *AD_LINES[] = {
    "BUY MORE SLEEP", "FRESH ORGANS", "DREAM RESPONSIBLY", "99 CREDIT NOODLES",
    "UPGRADE YOUR MEMORIES", "RAIN-PROOF SOULS", "SYNTH CAFE OPEN 25H",
    "OBEY THE SKYLINE", "LOANS FOR LOVERS", "CLEAN AIR (FILTERED)",
    "MEGACHURCH OF DATA", "LAST CHANCE GAS", "FUEL YOUR REGRETS",
    "SPONSORED BY NOBODY", "NEVER LOG OFF", "TASTE THE STATIC",
};
#define AD_COUNT ((int)(sizeof(AD_LINES) / sizeof(AD_LINES[0])))

// district of an existing news screen (to keep the two screens apart), -1 none
static int bb_news_district(Billboards *b, World *w, int which) {
    if (which < 0 || b->newsA == -1) return -1;
    i16 idx = which == 0 ? b->newsA : b->newsB;
    if (idx < 0 || idx >= b->count) return -1;
    return w->districts[w->buildings[b->items[idx].buildingIdx].district].corpIndex;
}

Billboards *billboards_create(World *w, u64 seed) {
    Billboards *b = calloc(1, sizeof(Billboards));
    if (!b) return NULL;
    rng_seed(&b->rng, seed ^ 0xB111B00B5A11ULL);
    b->newsA = b->newsB = -1;
    snprintf(b->headline, sizeof(b->headline), "NEONFALL LIVE // ");

    int cap = w->buildingCount;   // upper bound
    b->items = malloc(sizeof(Billboard) * (size_t)(cap > 0 ? cap : 1));
    if (!b->items) { free(b); return NULL; }

    Rng r;
    rng_seed(&r, seed ^ 0xFACEADE5ULL);

    for (int i = 0; i < w->buildingCount; i++) {
        Building *bd = &w->buildings[i];
        bool wide = bd->w >= 300.0f;
        bool any = wide || bd->isMega;
        if (!any) continue;

        // 1-2 billboards on wide facades, ~60% of candidates
        if (!rng_chance(&r, 0.60f)) continue;
        int n = (wide && rng_chance(&r, 0.35f)) ? 2 : 1;
        for (int k = 0; k < n; k++) {
            if (b->count >= cap) break;
            Billboard *bb = &b->items[b->count];
            memset(bb, 0, sizeof(*bb));
            bb->buildingIdx = (i16)i;
            bb->corp = w->districts[bd->district].corpIndex;
            bb->seed = (u32)rng_next(&r);

            f32 bw = nf_minf(bd->w * 0.72f, 260.0f);
            f32 bh = nf_clampf(bd->h * 0.16f, 34.0f, 88.0f);
            bb->w = bw;
            bb->h = bh;
            bb->x = bd->x + (bd->w - bw) * (0.5f + (k == 0 ? -0.10f : 0.16f));
            bb->y = bd->y + bd->h * (0.22f + 0.20f * k) - bh * 0.5f;

            u32 roll = rng_u32(&r, 0, 99);
            if (roll < 26) {
                bb->kind = BB_SCROLL;
                snprintf(bb->text, sizeof(bb->text), "%s // %s",
                         corps_get(bb->corp)->name, AD_LINES[rng_u32(&r, 0, AD_COUNT - 1)]);
            } else if (roll < 46) bb->kind = BB_LOGO;
            else if (roll < 58) bb->kind = BB_BARS;
            else if (roll < 68) {
                bb->kind = BB_GLITCH;
                snprintf(bb->text, sizeof(bb->text), "%s",
                         corps_get(bb->corp)->name);
            } else if (roll < 80) {
                bb->kind = BB_BROKEN;
                snprintf(bb->text, sizeof(bb->text), "%s",
                         corps_get(bb->corp)->name);
            } else {
                bb->kind = BB_HOLO;
            }

            if (bd->billboardIdx < 0) bd->billboardIdx = (i16)b->count;
            b->count++;
        }

        // two huge news screens on megatowers in different corp districts
        if (bd->isMega && b->count < cap &&
            (b->newsA < 0 || b->newsB < 0)) {
            int thisCorp = w->districts[bd->district].corpIndex;
            bool taken = (bb_news_district(b, w, 0) == thisCorp ||
                          bb_news_district(b, w, 1) == thisCorp);
            if (!taken) {
                Billboard *nb = &b->items[b->count];
                memset(nb, 0, sizeof(*nb));
                nb->buildingIdx = (i16)i;
                nb->corp = (u8)thisCorp;
                nb->seed = (u32)rng_next(&r);
                nb->kind = BB_NEWS;
                nb->w = nf_minf(bd->w * 0.8f, 380.0f);
                nb->h = 64.0f;
                nb->x = bd->x + (bd->w - nb->w) * 0.5f;
                nb->y = bd->y + bd->h * 0.34f;
                nb->text[0] = '\0';
                if (b->newsA < 0) b->newsA = (i16)b->count;
                else b->newsB = (i16)b->count;
                b->count++;
            }
        }
    }
    return b;
}

void billboards_destroy(Billboards *b) {
    if (!b) return;
    free(b->items);
    free(b);
}

void billboards_update(Billboards *b, const CameraState *cam,
                       int screenW, int screenH, f32 dt) {
    (void)cam; (void)screenW; (void)screenH;
    b->headlineT += dt;
    if (b->headlineT > 45.0f) {
        b->headlineT = 0.0f;
        char h[150];
        corps_next_headline(&b->rng, h, (int)sizeof(h));
        int len = snprintf(b->headline, sizeof(b->headline) - 5, "%s", h);
        if (len < 0) len = 0;
        snprintf(b->headline + len, 5, " ++ ");
    }
}

// ---------------------------------------------------------------------------
// Drawing.
void billboards_draw(const Billboards *b, const World *w, const CameraState *cam,
                     int screenW, int screenH, f32 time, const Env *env) {
    if (b->count <= 0) return;
    WorldRect vis = cam_visible_rect(cam, NF_PARALLAX_MAIN, screenW, screenH);
    f32 x0 = vis.x - 100.0f, x1 = vis.x + vis.w + 100.0f;

    int lo = 0, hi = b->count;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (b->items[mid].x < x0) lo = mid + 1;
        else hi = mid;
    }

    typedef struct { Vector2 origin; f32 zoom; } View;
    View v = { { screenW * 0.5f - cam->x * cam->zoom,
                 screenH * 0.5f - cam->y * cam->zoom }, cam->zoom };
    f32 z = v.zoom;

    for (int i = lo; i < b->count; i++) {
        const Billboard *bb = &b->items[i];
        if (bb->x > x1) break;
        f32 sx = v.origin.x + bb->x * z;
        f32 sw = bb->w * z;
        f32 sy = v.origin.y + bb->y * z;
        f32 sh = bb->h * z;
        if (sx + sw < -20.0f || sx > screenW + 20.0f ||
            sy + sh < -20.0f || sy > screenH + 20.0f) continue;

        nf_stats_add(NF_ST_BILLBOARDS, 1);
        const Corp *corp = corps_get(bb->corp);
        int di = bb->buildingIdx >= 0 ? w->buildings[bb->buildingIdx].district : 0;
        f32 dl = env->districtLight[di];
        f32 light = (0.30f + 0.70f * env->windows) * dl;   // self-lit screens
        Color frame = nf_fade(corp->primary, (u8)(200 * light));
        Color panel = nf_fade((Color){ 8, 9, 16, 255 }, 245);
        // neon glow: soft halo behind the panel (additive feel, cheap)
        if (env->glowOn) {
            DrawCircle((int)(sx + sw * 0.5f), (int)(sy + sh * 0.5f),
                       (sw + sh) * 0.42f,
                       nf_fade(corp->primary, (u8)(30 * light)));
        }

        switch (bb->kind) {
        case BB_SCROLL:
        case BB_NEWS: {
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, panel);
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, frame);
            const char *text = (bb->kind == BB_NEWS) ? b->headline : bb->text;
            f32 fs = nf_clampf(sh * 0.52f, 8.0f, 30.0f);
            f32 tw = MeasureTextEx(GetFontDefault(), text, fs, fs * 0.08f).x;
            f32 speed = (bb->kind == BB_NEWS) ? 70.0f : 48.0f;
            f32 off = fmodf(time * speed, tw + sw * 1.4f);
            // clip to the panel: scissor rect in screen space (zoom-aware)
            int cx = (int)sx + 1, cy = (int)sy + 1;
            int cw = (int)sw - 1, ch = (int)sh - 1;
            if (cw > 2 && ch > 2) {
                BeginScissorMode(cx, cy, cw, ch);
                Color tc = nf_fade(bb->kind == BB_NEWS
                    ? (Color){ 120, 255, 210, 255 } : corp->logo,
                    (u8)(235 * light));
                DrawTextEx(GetFontDefault(), text,
                           (Vector2){ sx + sw - off, sy + (sh - fs) * 0.5f },
                           fs, fs * 0.08f, tc);
                // scanlines on the screen
                for (f32 ly = sy + 3; ly < sy + sh - 2; ly += 3.0f)
                    DrawRectangle((int)sx + 1, (int)ly, (int)sw - 1, 1,
                                  nf_fade(BLACK, 70));
                EndScissorMode();
            }
            break;
        }
        case BB_LOGO: {
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, panel);
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, frame);
            f32 pulse = 0.75f + 0.25f * sinf(time * 2.4f + (bb->seed & 15));
            corps_draw_logo(bb->corp, sx + sw * 0.5f, sy + sh * 0.5f,
                            sh * 0.42f * pulse,
                            nf_fade(corp->logo, (u8)(235 * light * pulse)), light);
            break;
        }
        case BB_BARS: {
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, panel);
            int bars = 5;
            for (int k = 0; k < bars; k++) {
                f32 ph = fmodf(time * 0.6f + k * 0.23f + (bb->seed % 13) * 0.07f, 1.0f);
                Color c = nf_hsl(ph, 0.8f, 0.55f, 255);
                f32 bwid = sw / bars;
                DrawRectangle((int)(sx + k * bwid + 1), (int)sy + 1,
                              (int)bwid - 1, (int)(sh * (0.35f + 0.6f * ph)) ,
                              nf_fade(c, (u8)(190 * light)));
            }
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, frame);
            break;
        }
        case BB_GLITCH: {
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, panel);
            // logo drawn as horizontal slices with time-hash offsets
            f32 fs = nf_clampf(sh * 0.5f, 8.0f, 26.0f);
            int slices = 4;
            for (int s = 0; s < slices; s++) {
                u32 h = nf_hash_u32(bb->seed + (u32)s * 131 + (u32)(time * 9.0f));
                f32 jx = ((h & 15) - 8) * 0.9f * z;
                int scy = (int)(sy + sh * s / slices);
                int sch = (int)(sh / slices) + 1;
                int cx = (int)sx + 1, cy = scy, cw = (int)sw - 1, cc = sch;
                if (cw < 2 || cc < 1) continue;
                BeginScissorMode(cx, cy, cw, cc);
                DrawTextEx(GetFontDefault(), bb->text,
                           (Vector2){ sx + sw * 0.5f - MeasureTextEx(GetFontDefault(),
                                        bb->text, fs, 1.0f).x * 0.5f + jx,
                                      sy + (sh - fs) * 0.5f },
                           fs, 1.0f, nf_fade(corp->logo, (u8)(235 * light)));
                EndScissorMode();
            }
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, frame);
            break;
        }
        case BB_BROKEN: {
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, panel);
            f32 fs = nf_clampf(sh * 0.5f, 8.0f, 26.0f);
            f32 totalW = MeasureTextEx(GetFontDefault(), bb->text, fs, 1.0f).x;
            f32 px = sx + sw * 0.5f - totalW * 0.5f;
            int slen = (int)strlen(bb->text);
            for (int c = 0; c < slen; c++) {
                char ch[2] = { bb->text[c], 0 };
                f32 cw = MeasureTextEx(GetFontDefault(), ch, fs, 1.0f).x;
                // letters flicker out erratically (hash + slow time)
                u32 h = nf_hash_u32(bb->seed + (u32)c * 31) ^ (u32)(time * 3.7f);
                bool dead = (h & 7) == 0 || ((h & 3) == 1 && ((h >> 8) & 15) < 3);
                if (!dead) {
                    DrawTextEx(GetFontDefault(), ch,
                               (Vector2){ px, sy + (sh - fs) * 0.5f },
                               fs, 1.0f, nf_fade(corp->logo, (u8)(235 * light)));
                }
                px += cw;
            }
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1,
                              nf_fade(frame, 120));
            break;
        }
        case BB_HOLO: {
            // additive diamond floating in front of the facade
            f32 t = time * 1.3f + (bb->seed & 31);
            Vector2 c = { sx + sw * 0.5f, sy + sh * 0.5f + sinf(t) * 4.0f };
            f32 r = sh * 0.7f;
            Color hc = nf_fade(corp->primary, (u8)(70 * light));
            Vector2 pts[4] = {
                { c.x, c.y - r }, { c.x + r * 0.7f, c.y },
                { c.x, c.y + r }, { c.x - r * 0.7f, c.y },
            };
            DrawTriangle(pts[0], pts[1], pts[2], hc);
            DrawTriangle(pts[0], pts[2], pts[3], hc);
            corps_draw_logo(bb->corp, c.x, c.y, r * 0.8f,
                            nf_fade(corp->logo, (u8)(200 * light)), light);
            break;
        }
        default:
            break;
        }
    }
}

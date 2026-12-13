// ---------------------------------------------------------------------------
// billboards.c — the advertising layer: LED walls, rooftop mega-signs,
// vertical word-stack banners, street-level neon shop signs, floating holo-ads,
// lamp logo tiles and ad blimps.
//
// v4 LAYOUT RULES (see --selftest-layout / --selftest-ads, enforced
// geometrically):
//   1. Ads never overlap. Facade ads go through a per-building slot
//      allocator (20px breathing room); street-level ads live in fixed,
//      vertically separated bands (config.h NF_SIGN_*).
//   2. Every ad has an opaque or semi-opaque backing panel with a colored
//      neon border — text never sits directly on a facade.
//   3. Every ad's text fits its own panel: lines are picked by PIXEL width
//      at generation (adcopy pools), and shrink-to-fit at draw time is a
//      safety net only. No dropped letters, no cut-offs.
//   4. Ads more than 20% hidden by a HUD panel, more than 35% off the
//      screen edge, or covering the celestial body, fade out smoothly
//      instead of being shown clipped.
//
// All copy comes from adcopy.c (8 corporate voices + independents) and is
// served per-district round-robin: a line repeats only after every other
// line of the district's pool was used.
// ---------------------------------------------------------------------------
#include "billboards.h"
#include "adcopy.h"
#include "buildings.h"
#include "environment.h"
#include "scenery.h"
#include "sky.h"
#include "font.h"
#include "stats.h"

#include "raylib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Ad copy: all messages and pickers live in adcopy.c.

void bb_split_message(const char *text, char *brand, int n, const char **line) {
    const char *sep = strstr(text, " // ");
    if (sep) {
        int len = (int)(sep - text);
        if (len > n - 1) len = n - 1;
        snprintf(brand, (size_t)n, "%.*s", len, text);
        *line = sep + 4;
    } else {
        brand[0] = '\0';
        *line = text;
    }
}

f32 bb_planet_occluded_fraction(Rectangle ad, Rectangle planet) {
    if (planet.width <= 0.0f || planet.height <= 0.0f) return 0.0f;
    f32 ox = nf_minf(ad.x + ad.width, planet.x + planet.width) -
             nf_maxf(ad.x, planet.x);
    f32 oy = nf_minf(ad.y + ad.height, planet.y + planet.height) -
             nf_maxf(ad.y, planet.y);
    if (ox <= 0.0f || oy <= 0.0f) return 0.0f;
    f32 adArea = ad.width * ad.height;
    if (adArea <= 0.01f) return 0.0f;
    return (ox * oy) / adArea;
}

// ---------------------------------------------------------------------------
// Per-kind font sizing (screen px). Single source of truth: bb_ad_info,
// Natural font size per kind, in WORLD units (v8: the old version took the
// panel's SCREEN size, so the clamps re-triggered at every zoom level and
// the text re-laid-out while zooming — jumps and re-wraps. World-unit
// numbers equal the old screen numbers at zoom 1, so the zoom-1 look is
// unchanged). billboards_draw and the layout selftest all go through it.
static f32 bb_kind_fs(u8 kind, f32 sw, f32 sh) {
    switch (kind) {
    case BB_LED:     return nf_clampf(sh * 0.42f, 19.0f, 52.0f);
    case BB_NEWS:    return nf_clampf(sh * 0.50f, 30.0f, 64.0f);
    case BB_PRICE:   return nf_clampf(sh * 0.20f, 19.0f, 34.0f);
    case BB_STARS:   return nf_clampf(sh * 0.20f, 19.0f, 34.0f);
    case BB_MORPH:   return nf_clampf(sh * 0.22f, 19.0f, 36.0f);
    case BB_GLITCH:  return nf_clampf(sh * 0.30f, 19.0f, 44.0f);
    case BB_FLICKER: return nf_clampf(sh * 0.32f, 19.0f, 46.0f);
    case BB_BANNER:  return nf_clampf(sw * 0.34f, 17.0f, 34.0f);   // per word row
    case BB_STREET:  return nf_clampf(sh * 0.30f, 16.0f, 24.0f);   // 2 rows
    case BB_ROOFTOP: return nf_clampf(sh * 0.24f, 20.0f, 52.0f);   // 2 rows
    case BB_LAMP:    return nf_clampf(nf_minf(sw, sh) * 0.30f, 9.0f, 22.0f); // logo
    case BB_KIOSK:   return nf_clampf(sh * 0.065f, 17.0f, 22.0f);  // totem rows
    case BB_HOLO:    return nf_clampf(sh * 0.17f, 17.0f, 26.0f);
    default:         return 16.0f;
    }
}

// text padding inside the panel (world px), per kind
static f32 bb_kind_pad(u8 kind) {
    switch (kind) {
    case BB_LED: case BB_NEWS: return 4.0f;
    case BB_PRICE: case BB_STARS: case BB_MORPH: return 10.0f;
    case BB_GLITCH: case BB_FLICKER: return 8.0f;
    case BB_ROOFTOP: case BB_HOLO: case BB_KIOSK: return 8.0f;
    default: return 6.0f;   // banner, street, lamp
    }
}

// number of space-separated words in a slogan
static int word_count(const char *s) {
    int n = 0;
    while (*s) {
        while (*s == ' ') s++;
        if (*s) n++;
        while (*s && *s != ' ') s++;
    }
    return n;
}

// ---------------------------------------------------------------------------
// Text layout, shared by draw and the layout selftest.
// Rooftop/street signs show BRAND (row 1) + TAGLINE (row 2); banners stack
// the slogan's WORDS one per row; everything else is one line. All layouts
// shrink-to-fit as the final net, so text is never cut off.
// v8: sw/sh are the panel's WORLD size; the result is cached per billboard
// at gen time (Billboard.lay) and scaled by cam->zoom when drawn — same
// line breaks and relative sizes at every zoom.
void bb_text_layout(const Billboard *bb, f32 sw, f32 sh, BbTextLayout *t) {
    memset(t, 0, sizeof(*t));
    t->fits = true;
    t->fs = bb_kind_fs(bb->kind, sw, sh);

    if (bb->text[0] == '\0') return;   // logo tiles: nothing to fit

    switch (bb->kind) {
    case BB_LED:
    case BB_NEWS:
        t->brandFs = t->fs;   // the brand scrolls inside the message
        return;   // scrolling: only the height has to fit (guaranteed by gen)
    case BB_BANNER: {
        // stacked WORDS: widest word fits the strip width, the word stack
        // fits the strip height
        int words = word_count(bb->text);
        if (words < 1) words = 1;
        char brand[48];
        const char *line;
        bb_split_message(bb->text, brand, sizeof(brand), &line);
        // v6: the bottom 18px is a brand strip (the slogan owner), so the
        // word stack lives in the remaining height
        f32 stackH = sh - 20.0f;
        f32 rowH = t->fs * 1.18f;
        if (rowH * words > stackH) {
            t->fits = false;
            t->fs = stackH / (words * 1.18f);
            rowH = t->fs * 1.18f;
        }
        t->brandFs = nf_clampf(t->fs * 0.85f, 12.0f, 15.0f);
        // widest word must fit the width
        f32 maxW = 0.0f;
        const char *p = line;
        while (*p) {
            while (*p == ' ') p++;
            const char *start = p;
            while (*p && *p != ' ') p++;
            if (p > start) {
                char word[24];
                int n = (int)(p - start);
                if (n > 23) n = 23;
                snprintf(word, sizeof(word), "%.*s", n, start);
                f32 w = nf_text_size(word, t->fs).x;
                if (w > maxW) maxW = w;
            }
        }
        if (maxW > sw - 6.0f && maxW > 0.01f) {
            t->fits = false;
            t->fs *= 0.995f * (sw - 6.0f) / maxW;
        }
        t->stacked = true;
        return;
    }
    case BB_ROOFTOP:
    case BB_STREET:
    case BB_KIOSK: {
        // two rows: BRAND over TAGLINE, both at the same size
        char brand[48];
        const char *line;
        bb_split_message(bb->text, brand, sizeof(brand), &line);
        snprintf(t->l1, sizeof(t->l1), "%s", brand[0] ? brand : line);
        snprintf(t->l2, sizeof(t->l2), "%s", brand[0] ? line : "");
        if (t->l2[0] == '\0') return;   // single row
        t->twoLines = true;
        t->brandFs = t->fs;   // row 1 IS the brand (>= 16px by bb_kind_fs)
        f32 maxW = sw - bb_kind_pad(bb->kind) * 2.0f;
        f32 w1 = nf_text_size(t->l1, t->fs).x;
        f32 w2 = nf_text_size(t->l2, t->fs).x;
        f32 worst = nf_maxf(w1, w2);
        if (worst > maxW) {
            t->fits = false;
            t->fs *= 0.995f * maxW / worst;
        }
        return;
    }
    case BB_PRICE:
    case BB_STARS:
    case BB_MORPH:
    case BB_HOLO: {
        // these kinds draw LOGO + TAGLINE (no brand row): fit the tagline
        char brand[48];
        const char *line;
        bb_split_message(bb->text, brand, sizeof(brand), &line);
        snprintf(t->l1, sizeof(t->l1), "%s", line);
        t->brandFs = nf_clampf(sh * 0.14f, 12.0f, 18.0f);   // v6: >= 12px
        f32 maxW = sw - bb_kind_pad(bb->kind) * 2.0f;
        f32 w = nf_text_size(t->l1, t->fs).x;
        if (w > maxW && w > 0.01f) {
            t->fits = false;
            t->fs *= 0.995f * maxW / w;   // full shrink — never cut off
        }
        return;
    }
    default: {
        // single line (full message), full shrink-to-fit as the net
        f32 maxW = sw - bb_kind_pad(bb->kind) * 2.0f;
        f32 w = nf_text_size(bb->text, t->fs).x;
        if (w > maxW && w > 0.01f) {
            t->fits = false;
            t->fs *= 0.995f * maxW / w;
        }
        return;
    }
    }
}

// ---------------------------------------------------------------------------
// bb_ad_info: transform + measure one billboard (pure geometry, no GL).
bool bb_ad_info(const Billboard *bb, const CameraState *cam,
                int screenW, int screenH, BbAdInfo *out) {
    Vector2 origin = { screenW * 0.5f - cam->x * cam->zoom,
                       screenH * 0.5f - cam->y * cam->zoom };
    f32 z = cam->zoom;
    f32 sx = origin.x + bb->x * z;
    f32 sy = origin.y + bb->y * z;
    f32 sw = bb->w * z;
    f32 sh = bb->h * z;
    if (sx + sw < -80.0f || sx > screenW + 80.0f ||
        sy + sh < -80.0f || sy > screenH + 80.0f) return false;

    memset(out, 0, sizeof(*out));
    out->screen = (Rectangle){ sx, sy, sw, sh };
    out->hasPanel = true;                      // every kind draws a panel
    out->scrolls = (bb->kind == BB_LED || bb->kind == BB_NEWS);
    // v8: the layout is cached in WORLD units — audit it in world units and
    // report SCREEN font sizes (fs * zoom) as before
    const BbTextLayout *t = &bb->lay;
    f32 ww = bb->w, wh = bb->h;
    out->fsNatural = bb_kind_fs(bb->kind, ww, wh) * z;
    out->fs = t->fs * z;
    out->textFits = t->fits;
    // hard guarantee: the text as actually drawn fits the panel (world px)
    if (bb->text[0] == '\0') {
        out->fitsEffective = true;              // logo tiles: no text
    } else if (out->scrolls) {
        out->fitsEffective = t->fs <= wh - 6.0f;
    } else if (t->stacked) {
        // word rows: the stack fits the height and every word fits the width
        out->fitsEffective = true;
        char brand[48];
        const char *line;
        bb_split_message(bb->text, brand, sizeof(brand), &line);
        int words = 0;
        const char *p = line;
        while (*p) {
            while (*p == ' ') p++;
            const char *start = p;
            while (*p && *p != ' ') p++;
            if (p > start) {
                words++;
                char word[24];
                int n = (int)(p - start);
                if (n > 23) n = 23;
                snprintf(word, sizeof(word), "%.*s", n, start);
                if (nf_text_size(word, t->fs).x > ww - 6.0f)
                    out->fitsEffective = false;
            }
        }
        if (t->fs * 1.18f * words > wh - 20.0f + 1.0f) out->fitsEffective = false;
    } else if (t->twoLines) {
        f32 w1 = nf_text_size(t->l1, t->fs).x, w2 = nf_text_size(t->l2, t->fs).x;
        out->fitsEffective = nf_maxf(w1, w2) <= ww - 4.0f;
    } else if (bb->kind == BB_PRICE || bb->kind == BB_STARS ||
               bb->kind == BB_MORPH || bb->kind == BB_HOLO) {
        // these draw the tagline only — t.l1 holds it
        out->fitsEffective = t->l1[0] == '\0' ||
                             nf_text_size(t->l1, t->fs).x <= ww - 4.0f;
    } else {
        out->fitsEffective = nf_text_size(bb->text, t->fs).x <= ww - 4.0f;
    }
    return true;
}

f32 bb_hud_hidden_fraction(Rectangle ad, const Rectangle *panels, int n) {
    f32 adArea = ad.width * ad.height;
    if (adArea <= 0.01f) return 0.0f;
    f32 worst = 0.0f;
    for (int i = 0; i < n; i++) {
        f32 ox = nf_minf(ad.x + ad.width, panels[i].x + panels[i].width) -
                 nf_maxf(ad.x, panels[i].x);
        f32 oy = nf_minf(ad.y + ad.height, panels[i].y + panels[i].height) -
                 nf_maxf(ad.y, panels[i].y);
        if (ox > 0.0f && oy > 0.0f)
            worst = nf_maxf(worst, (ox * oy) / adArea);
    }
    return worst;
}

f32 bb_edge_outside_fraction(Rectangle ad, int screenW, int screenH) {
    f32 wOut = nf_maxf(0.0f, ad.x + ad.width - screenW) +
               nf_maxf(0.0f, -ad.x);
    f32 hOut = nf_maxf(0.0f, ad.y + ad.height - screenH) +
               nf_maxf(0.0f, -ad.y);
    f32 fx = ad.width  > 0.01f ? wOut / ad.width : 0.0f;
    f32 fy = ad.height > 0.01f ? hOut / ad.height : 0.0f;
    return nf_maxf(fx, fy);
}

// ---------------------------------------------------------------------------
// Generation.
static void add_bb(Billboards *b, i16 bi, f32 x, f32 y, f32 w, f32 h,
                   BillboardKind kind, u8 corp, u32 seed, u8 anchor,
                   const char *text) {
    if (b->count >= b->cap) return;
    Billboard *bb = &b->items[b->count++];
    memset(bb, 0, sizeof(*bb));
    bb->buildingIdx = bi;
    bb->x = x; bb->y = y; bb->w = w; bb->h = h;
    bb->kind = (u8)kind;
    bb->corp = corp;
    bb->seed = seed;
    bb->anchor = anchor;
    bb->fade = 1.0f;
    if (text) snprintf(bb->text, sizeof(bb->text), "%s", text);
    // v8: layout ONCE in world units (font size + line split + shrink);
    // the draw path just scales it by zoom
    bb_text_layout(bb, bb->w, bb->h, &bb->lay);
}

// Pick a full message for a panel; returns false (and places nothing) when
// no line of the district pool fits — an unreadable shrunk ad is worse than
// no ad. All placed text is therefore guaranteed to fit at its natural size.
static bool ad_msg(int di, f32 maxW, f32 fsn, bool taglineOnly, f32 x, char *out) {
    const AdMessage *m = taglineOnly ? ad_next_line_for_px(di, maxW, fsn, x)
                                     : ad_next_for_px(di, maxW, fsn, x);
    if (!m) return false;
    ad_compose(m, out, NF_STRING_MAX);
    return true;
}

static int bb_xcmp(const void *a, const void *b) {
    const Billboard *ba = a, *bb = b;
    return (ba->x < bb->x) ? -1 : (ba->x > bb->x) ? 1 : 0;
}

// Per-building facade slot allocator: ads may only occupy the usable facade
// rect, and never within 20px of each other.
typedef struct FacadeSlots {
    Rectangle used[12];
    int count;
    f32 bx, by, bw, bh;   // usable facade rect (world px)
} FacadeSlots;

static void facade_init(FacadeSlots *s, const Building *bd) {
    s->count = 0;
    s->bx = bd->x + 26.0f;
    s->by = bd->y + 46.0f;
    s->bw = bd->w - 52.0f;
    s->bh = NF_SIGN_FACADE_BOTTOM - s->by;
    if (s->bw < 40.0f || s->bh < 40.0f) { s->bw = s->bh = 0.0f; }
}

static bool slots_try(FacadeSlots *s, f32 x, f32 y, f32 w, f32 h) {
    if (s->bw <= 0.0f || s->count >= 12) return false;
    if (x < s->bx || y < s->by ||
        x + w > s->bx + s->bw || y + h > s->by + s->bh) return false;
    for (int i = 0; i < s->count; i++) {
        if (x < s->used[i].x + s->used[i].width + 20.0f &&
            x + w + 20.0f > s->used[i].x &&
            y < s->used[i].y + s->used[i].height + 20.0f &&
            y + h + 20.0f > s->used[i].y) return false;
    }
    s->used[s->count++] = (Rectangle){ x, y, w, h };
    return true;
}

// --- kiosk zones: road landing pads + plazas (no buildings, so no facade
// ads; kiosks are the only ad carriers there) ------------------------------

static int di_of(const World *w, f32 x) { return world_district_at(w, x); }

// Left x for a kiosk near prefX, fully inside a kiosk zone. Lamp/poster
// tiles are skipped inside zones (see the loops below), so the whole zone
// width is free. Returns -1 if the zone is too narrow.
static f32 bb_kiosk_x(const World *w, f32 prefX, f32 kw) {
    for (int p = 0; p < w->roads.padCount; p++) {
        const Rectangle *z = &w->roads.pads[p];
        if (prefX < z->x - 340.0f || prefX > z->x + z->width + 340.0f) continue;
        if (z->width < kw + 12.0f) continue;
        f32 kx = nf_clampf(prefX - kw * 0.5f, z->x + 6.0f,
                           z->x + z->width - kw - 6.0f);
        return kx;
    }
    for (int p = 0; p < w->plazaCount; p++) {
        const Rectangle *z = &w->plazas[p];
        if (prefX < z->x - 340.0f || prefX > z->x + z->width + 340.0f) continue;
        if (z->width < kw + 12.0f) continue;
        f32 kx = nf_clampf(prefX - kw * 0.5f, z->x + 6.0f,
                           z->x + z->width - kw - 6.0f);
        return kx;
    }
    return -1.0f;
}

// ---------------------------------------------------------------------------
// v6 BRAND MIX + DENSITY RULES (owner review):
//   * a district is owned by one corp, but its billboards advertise other
//     corps too — every SECOND ad slot of a building / lamp row / kiosk row
//     is an outsider corp, so any view with several ads shows several brands
//   * 6-10 ads visible at zoom 1.0 at 1080p: facade ads spread over heights
//     (bottom edges street-352..-770) instead of stacking in the lower third,
//     and the street-level bands were thinned (lamp posters every other
//     slot, sidewalk posters 1 cell in 4, awnings 45%, one shop sign per
//     facade with a second only on very wide ones)
//   * ads on the narrowed upper tiers are clamped to the tier they sit on
static u8 pick_ad_corp(Rng *r, int districtCorp, int adOrdinal) {
    if (adOrdinal % 2 == 1) {
        u8 c = (u8)rng_u32(r, 0, (u32)NF_CORP_COUNT - 1);
        if ((int)c == districtCorp) c = (u8)((c + 1) % NF_CORP_COUNT);
        return c;
    }
    return (u8)districtCorp;
}

static bool ad_msg_corp(int corp, f32 maxW, f32 fsn, bool taglineOnly, f32 x,
                        char *out) {
    const AdMessage *m = taglineOnly
                             ? ad_next_line_corp_for_px(corp, maxW, fsn, x)
                             : ad_next_corp_for_px(corp, maxW, fsn, x);
    if (!m) return false;
    ad_compose(m, out, NF_STRING_MAX);
    return true;
}

// Clamp [wx, wx+ww] into the tier containing worldY (the building narrows
// toward the top; the tier is centered on the footprint). Returns false when
// the panel cannot fit.
static bool clamp_to_facade(const Building *bd, f32 worldY, f32 *wx, f32 *ww) {
    // v8: worldY must be the ad's TOP edge — facades narrow upward (setback
    // tiers), so the width at the top is the narrowest point of the span
    // the ad covers; clamping at center height let tall ads overhang the
    // tier above and hang in the air (owner rule: nothing floats)
    f32 tw = buildings_facade_width_at(bd, worldY);
    if (tw < 84.0f) return false;
    if (*ww > tw - 24.0f) *ww = tw - 24.0f;
    if (*ww < 60.0f) return false;
    f32 tx = bd->x + (bd->w - tw) * 0.5f;
    if (*wx < tx + 8.0f) *wx = tx + 8.0f;
    if (*wx + *ww > tx + tw - 8.0f) *wx = tx + tw - 8.0f - *ww;
    return *wx >= tx + 8.0f - 0.01f;
}

Billboards *billboards_create(World *w, u64 seed) {
    Billboards *b = calloc(1, sizeof(Billboards));
    if (!b) return NULL;
    rng_seed(&b->rng, seed ^ 0xB111B00B5A11ULL);
    b->newsA = b->newsB = -1;
    snprintf(b->headline, sizeof(b->headline), "NEONFALL LIVE // ");

    b->cap = w->buildingCount * 5 + 512;
    b->items = malloc(sizeof(Billboard) * (size_t)b->cap);
    if (!b->items) { free(b); return NULL; }

    // ad copy pools: per-district round-robin over the district's corp voice
    // + the citywide independents (see adcopy.c)
    u8 corpOfDistrict[NF_DISTRICT_COUNT];
    for (int i = 0; i < w->districtCount && i < NF_DISTRICT_COUNT; i++)
        corpOfDistrict[i] = w->districts[i].corpIndex;
    adcopy_init(seed, corpOfDistrict, w->districtCount);

    Rng r;
    rng_seed(&r, seed ^ 0xFACEADE5ULL);
    char msg[NF_STRING_MAX];

    for (int i = 0; i < w->buildingCount; i++) {
        Building *bd = &w->buildings[i];
        int di = bd->district;
        int corp = w->districts[di].corpIndex;
        int adsOnBldg = 0;
        FacadeSlots fs;
        facade_init(&fs, bd);

        // --- rooftop sign: BRAND over TAGLINE, standing on the roofline.
        // Own x-range above the roof — cannot conflict with facade ads.
        bool bigRoof = (bd->h >= 900.0f || bd->isMega);
        if (bigRoof && rng_chance(&r, 0.62f)) {
            f32 sw = nf_minf(rng_range(&r, 280.0f, 540.0f), bd->w - 24.0f);
            f32 sh = rng_range(&r, 96.0f, 150.0f);
            // v6: the sign stands on the TOP tier — fit its (narrower) width
            f32 topW = buildings_facade_width_at(bd, bd->y + 10.0f);
            f32 tx = bd->x + (bd->w - topW) * 0.5f;
            if (sw > topW - 20.0f) sw = topW - 20.0f;
            f32 sx = tx + 10.0f + (topW - 20.0f - sw) * rng_f32(&r);
            f32 fsn = bb_kind_fs(BB_ROOFTOP, sw, sh);
            u8 adCorp = pick_ad_corp(&r, corp, adsOnBldg);
            if (sw >= 150.0f &&
                ad_msg_corp(adCorp, sw - 18.0f, fsn, false, bd->x, msg)) {
                add_bb(b, (i16)i, sx, bd->y - sh - 56.0f, sw, sh, BB_ROOFTOP,
                       adCorp, (u32)rng_next(&r), BB_AN_ROOF, msg);
                adsOnBldg++;
            }
        } else if (!bigRoof && bd->h >= 620.0f && rng_chance(&r, 0.40f)) {
            f32 sw = nf_minf(rng_range(&r, 250.0f, 340.0f), bd->w - 24.0f);
            f32 sh = rng_range(&r, 76.0f, 112.0f);
            f32 topW = buildings_facade_width_at(bd, bd->y + 10.0f);
            f32 tx = bd->x + (bd->w - topW) * 0.5f;
            if (sw > topW - 20.0f) sw = topW - 20.0f;
            f32 sx = tx + 10.0f + (topW - 20.0f - sw) * rng_f32(&r);
            f32 fsn = bb_kind_fs(BB_ROOFTOP, sw, sh);
            u8 adCorp = pick_ad_corp(&r, corp, adsOnBldg);
            if (sw >= 130.0f &&
                ad_msg_corp(adCorp, sw - 16.0f, fsn, false, bd->x, msg)) {
                add_bb(b, (i16)i, sx, bd->y - sh - 44.0f, sw, sh, BB_ROOFTOP,
                       adCorp, (u32)rng_next(&r), BB_AN_ROOF, msg);
                adsOnBldg++;
            }
        }

        // --- LED walls / commercials on wide facades (slot-allocated).
        // v6: 55% of wide facades (was 90%); the bottom edge lands anywhere
        // in street-352..street-632 so walls do not stack in one row.
        if (bd->w >= 220.0f && rng_chance(&r, 0.55f) && fs.bh >= 108.0f) {
            f32 ww = nf_minf(bd->w - 76.0f, rng_range(&r, 220.0f, 560.0f));
            f32 wh = rng_range(&r, 100.0f, 150.0f);
            if (wh > fs.bh - 16.0f) wh = fs.bh - 16.0f;   // fit the band
            f32 wx = fs.bx + (fs.bw - ww) * rng_range(&r, 0.30f, 0.70f);
            f32 wBottom = NF_SIGN_FACADE_BOTTOM - rng_range(&r, 4.0f, 284.0f);
            f32 wy = wBottom - wh;
            if (wy < fs.by + 8.0f) wy = fs.by + 8.0f;
            static const BillboardKind WALL_KINDS[6] = {
                BB_LED, BB_LED, BB_PRICE, BB_STARS, BB_MORPH, BB_GLITCH,
            };
            BillboardKind k = WALL_KINDS[rng_u32(&r, 0, 5)];
            f32 fsn = bb_kind_fs(k, ww, wh);
            u8 adCorp = pick_ad_corp(&r, corp, adsOnBldg);
            bool ok = ad_msg_corp(adCorp, k == BB_LED ? 100000.0f : ww - 24.0f,
                                  fsn, k != BB_LED && k != BB_GLITCH, bd->x, msg);
            if (ok && clamp_to_facade(bd, wy, &wx, &ww) &&
                slots_try(&fs, wx, wy, ww, wh)) {
                add_bb(b, (i16)i, wx, wy, ww, wh, k, adCorp,
                       (u32)rng_next(&r), BB_AN_WALL, msg);
                adsOnBldg++;
            }
        }
        // v6 second wall: 34% (was 60%), bottom edge street-618..-1298 (the
        // upper facade zone the cluster/overview framings see)
        if (bd->w >= 380.0f && rng_chance(&r, 0.34f)) {
            f32 ww = nf_minf(bd->w - 76.0f, rng_range(&r, 200.0f, 420.0f));
            f32 wh = rng_range(&r, 90.0f, 180.0f);
            f32 wx = fs.bx + (fs.bw - ww) * rng_range(&r, 0.45f, 0.9f);
            f32 wBottom = NF_SIGN_FACADE_BOTTOM - rng_range(&r, 270.0f, 950.0f);
            f32 wy = wBottom - wh;
            BillboardKind k = rng_chance(&r, 0.5f) ? BB_LED : BB_FLICKER;
            f32 fsn = bb_kind_fs(k, ww, wh);
            u8 adCorp = pick_ad_corp(&r, corp, adsOnBldg);
            bool ok = ad_msg_corp(adCorp, k == BB_LED ? 100000.0f : ww - 20.0f,
                                  fsn, false, bd->x, msg);
            if (ok && wy >= fs.by + 8.0f &&
                clamp_to_facade(bd, wy, &wx, &ww) &&
                slots_try(&fs, wx, wy, ww, wh)) {
                add_bb(b, (i16)i, wx, wy, ww, wh, k, adCorp,
                       (u32)rng_next(&r), BB_AN_WALL, msg);
                adsOnBldg++;
            }
        }

        // --- vertical banner: a complete slogan, one word per row.
        // v6: 42% (was 72%); bottom edge street-390..-688 so the stack is
        // not glued to the street band. NEON MEGACITY towers keep BIG
        // vertical neon signs (up to 480px).
        if (bd->w >= 190.0f && rng_chance(&r, 0.36f)) {
            f32 bw = rng_range(&r, 86.0f, 112.0f);
            f32 bh = rng_range(&r, 190.0f, 340.0f);
            if (scenery_current() == 0 && bd->h >= 1000.0f && rng_chance(&r, 0.7f)) {
                bh = rng_range(&r, 360.0f, 480.0f);
                bw = rng_range(&r, 110.0f, 140.0f);
            }
            f32 fsn = bb_kind_fs(BB_BANNER, bw, bh);
            u8 adCorp = pick_ad_corp(&r, corp, adsOnBldg);
            const AdSlogan *sl =
                adCorp == (u8)corp
                    ? ad_slogan_for_px(di, bw - 10.0f, bh - 22.0f, fsn, bd->x)
                    : ad_slogan_corp_for_px(adCorp, bw - 10.0f, bh - 22.0f, fsn,
                                            bd->x);
            if (sl) {
                snprintf(msg, sizeof(msg), "%s", sl->words);
                bool left = rng_chance(&r, 0.5f);
                f32 bx = left ? fs.bx + 4.0f
                              : fs.bx + fs.bw - bw - 4.0f;
                f32 bBot = NF_SIGN_FACADE_BOTTOM - rng_range(&r, 40.0f, 340.0f);
                f32 by = bBot - bh;
                if (by < fs.by + 8.0f) by = fs.by + 8.0f;
                if (clamp_to_facade(bd, by, &bx, &bw) &&
                    slots_try(&fs, bx, by, bw, bh)) {
                    add_bb(b, (i16)i, bx, by, bw, bh, BB_BANNER, adCorp,
                           (u32)rng_next(&r), BB_AN_WALL, msg);
                    adsOnBldg++;
                }
            }
        }

        // --- floating holo ad in front of the facade (framed panel; draws
        // logo + tagline, so the picker measures the tagline only).
        // v6: 22% (was 62%); bottom edge street-468..-768 (upper-mid band).
        if (rng_chance(&r, 0.22f)) {
            f32 hw = rng_range(&r, 150.0f, 220.0f);
            f32 hh = rng_range(&r, 96.0f, 140.0f);
            f32 fsn = bb_kind_fs(BB_HOLO, hw, hh);
            u8 adCorp = pick_ad_corp(&r, corp, adsOnBldg);
            if (ad_msg_corp(adCorp, hw - 20.0f, fsn, true, bd->x, msg)) {
                f32 hx = fs.bx + (fs.bw - hw) * rng_f32(&r);
                f32 hBot = NF_SIGN_FACADE_BOTTOM - rng_range(&r, 120.0f, 420.0f);
                f32 hy = hBot - hh;
                if (hy < fs.by + 8.0f) hy = fs.by + 8.0f;
                if (clamp_to_facade(bd, hy, &hx, &hw) &&
                    slots_try(&fs, hx, hy, hw, hh)) {
                    add_bb(b, (i16)i, hx, hy, hw, hh, BB_HOLO, adCorp,
                           (u32)rng_next(&r), BB_AN_HOLO, msg);
                    adsOnBldg++;
                }
            }
        }

        // --- the two huge news screens on megatowers (different corps)
        if (bd->isMega && (b->newsA < 0 || b->newsB < 0)) {
            int thisCorp = corp;
            int other = -1;
            if (b->newsA >= 0)
                other = w->districts[w->buildings[b->items[b->newsA].buildingIdx].district].corpIndex;
            if (thisCorp != other) {
                f32 nw = nf_minf(bd->w * 0.8f, 420.0f);
                f32 nx = bd->x + (bd->w - nw) * 0.5f;
                f32 ny = bd->y + bd->h * 0.30f;
                if (clamp_to_facade(bd, ny, &nx, &nw) &&
                    slots_try(&fs, nx, ny, nw, 92.0f)) {
                    add_bb(b, (i16)i, nx, ny, nw, 92.0f, BB_NEWS,
                           (u8)thisCorp, (u32)rng_next(&r), BB_AN_WALL, NULL);
                    if (b->newsA < 0) b->newsA = b->count - 1;
                    else b->newsB = b->count - 1;
                }
            }
        }

        // --- awning strip signs: neon strips at awning height, a second
        // street-level row on the same facades (own vertical band).
        // v6: 45% of facades (was every facade) — street-band decluttering.
        if (bd->w >= 195.0f && bd->w - 52.0f >= 210.0f &&
            rng_chance(&r, 0.25f)) {
            f32 inset = 26.0f, avail = bd->w - 2.0f * inset;
            f32 sh = rng_range(&r, 34.0f, 46.0f);
            // never wider than the facade (nf_clampf's lo used to push
            // narrow facades past their own edge — v5 overlap bug)
            f32 sw = nf_minf(rng_range(&r, 220.0f, nf_minf(avail, 340.0f)), avail);
            f32 ax = bd->x + inset + (avail - sw) * rng_f32(&r);
            f32 ay = rng_range(&r, NF_SIGN_AWNING_TOP, NF_SIGN_AWNING_BOT - sh);
            f32 fsn = bb_kind_fs(BB_STREET, sw, sh);
            // v8: clamp to the facade silhouette at the sign's TOP edge —
            // a storefront sign must not overhang a narrower tier above
            if (ad_msg(di, sw - 12.0f, fsn, false, bd->x, msg) &&
                clamp_to_facade(bd, ay, &ax, &sw))
                add_bb(b, (i16)i, ax, ay, sw, sh, BB_STREET, (u8)corp,
                       (u32)rng_next(&r), BB_AN_WALL, msg);
        }

        // --- street-level neon shop signs: fixed band at storefront height,
        // BRAND over TAGLINE (two rows, taller panels than v3).
        // v6: 80% of facades (was 100%); a second sign only on very wide
        // facades (was: every facade >= 420px, always).
        if (bd->w >= 195.0f && bd->w - 52.0f >= 220.0f &&
            rng_chance(&r, 1.0f)) {
            f32 inset = 26.0f, avail = bd->w - 2.0f * inset;
            f32 sh = rng_range(&r, 52.0f, 68.0f);
            f32 sy = rng_range(&r, NF_SIGN_STREET_TOP,
                               NF_SIGN_STREET_BOT - sh);
            f32 sw1 = nf_minf(rng_range(&r, 220.0f, nf_minf(avail, 360.0f)),
                              avail);
            f32 sx1 = bd->x + inset + (avail - sw1) * rng_f32(&r);
            f32 fsn = bb_kind_fs(BB_STREET, sw1, sh);
            u8 adCorp = pick_ad_corp(&r, corp, adsOnBldg);
            // v8: clamp to the facade silhouette at the sign's TOP edge
            if (ad_msg_corp(adCorp, sw1 - 12.0f, fsn, false, bd->x, msg) &&
                clamp_to_facade(bd, sy, &sx1, &sw1)) {
                add_bb(b, (i16)i, sx1, sy, sw1, sh, BB_STREET, adCorp,
                       (u32)rng_next(&r), BB_AN_WALL, msg);
                adsOnBldg++;
                if (bd->w >= 480.0f && rng_chance(&r, 0.5f)) {
                    f32 sw2 = nf_minf(rng_range(&r, 230.0f, 290.0f), avail);
                    f32 room = bd->x + bd->w - inset - (sx1 + sw1 + 24.0f);
                    if (room >= sw2) {
                        f32 sx2 = sx1 + sw1 + 24.0f + (room - sw2) * rng_f32(&r);
                        f32 fsn2 = bb_kind_fs(BB_STREET, sw2, sh);
                        u8 adCorp2 = pick_ad_corp(&r, corp, adsOnBldg);
                        if (ad_msg_corp(adCorp2, sw2 - 12.0f, fsn2, false,
                                        bd->x, msg) &&
                            clamp_to_facade(bd, sy, &sx2, &sw2)) {
                            add_bb(b, (i16)i, sx2, sy, sw2, sh, BB_STREET,
                                   adCorp2, (u32)rng_next(&r), BB_AN_WALL, msg);
                            adsOnBldg++;
                        }
                    }
                }
            }
        }
    }

    // --- ad kiosks FIRST: freestanding BRAND//TAGLINE totems standing on
    // the sidewalk where there are no facades to carry signs (road landing
    // pads and plazas). Their rects are recorded so the lamp-band posters
    // can slot in around them.
    Rectangle kioskRects[40];
    int kioskCount = 0;
    int kioskOrd = 0;
    for (int p = 0; p < w->roads.padCount; p++) {
        const Rectangle *pad = &w->roads.pads[p];
        // v6: THREE kiosks per landing pad — pads have no facades to carry
        // signs, and the owner's 6-10-ads cap makes every text ad count
        for (int k = 0; k < 3; k++) {
            f32 kw = rng_range(&r, 232.0f, 248.0f);
            f32 kh = rng_range(&r, 280.0f, 340.0f);
            f32 kx = bb_kiosk_x(w,
                                pad->x + pad->width * (k == 0 ? 0.16f
                                                      : k == 1 ? 0.50f : 0.84f),
                                kw);
            if (kx < 0.0f) continue;
            int di = world_district_at(w, kx);
            f32 fsn = bb_kind_fs(BB_KIOSK, kw, kh);
            u8 adCorp = pick_ad_corp(&r, w->districts[di].corpIndex, kioskOrd);
            if (!ad_msg_corp(adCorp, kw - 18.0f, fsn, false, kx, msg)) continue;
            add_bb(b, -1, kx, NF_Y_STREET - kh, kw, kh, BB_KIOSK,
                   adCorp, (u32)rng_next(&r), BB_AN_GROUND, msg);
            kioskOrd++;
            if (kioskCount < 40)
                kioskRects[kioskCount++] = (Rectangle){ kx, 0, kw, 1 };
        }
    }
    for (int p = 0; p < w->plazaCount; p++) {
        const Rectangle *pl = &w->plazas[p];
        f32 kw = rng_range(&r, 232.0f, 264.0f);
        f32 kh = rng_range(&r, 280.0f, 340.0f);
        f32 kx = bb_kiosk_x(w, pl->x + pl->width * 0.5f, kw);
        if (kx < 0.0f) continue;
        int di = world_district_at(w, kx);
        f32 fsn = bb_kind_fs(BB_KIOSK, kw, kh);
        u8 adCorp = pick_ad_corp(&r, w->districts[di].corpIndex, kioskOrd);
        if (!ad_msg_corp(adCorp, kw - 18.0f, fsn, false, kx, msg)) continue;
        add_bb(b, -1, kx, NF_Y_STREET - kh, kw, kh, BB_KIOSK,
               adCorp, (u32)rng_next(&r), BB_AN_GROUND, msg);
        kioskOrd++;
        if (kioskCount < 40)
            kioskRects[kioskCount++] = (Rectangle){ kx, 0, kw, 1 };
    }

    // is [x0, x1] clear of every kiosk rect (with margin)?
    #define KIOSK_MARGIN 26.0f

    // --- lamp logo tiles: corp marks on street-lamp poles (no text — the
    // street-level shop signs carry the words). Inside kiosk zones the
    // tiles and posters slot around the kiosks instead of vanishing.
    for (i32 l = -1; l < (i32)(NF_WORLD_W / 300.0f) + 1; l++) {
        f32 lx = l * 300.0f + 90.0f;
        f32 tileR = lx + 108.0f;
        bool blocked = false;
        for (int q = 0; q < kioskCount; q++)
            if (lx - 8.0f < kioskRects[q].x + kioskRects[q].width + KIOSK_MARGIN &&
                tileR > kioskRects[q].x - KIOSK_MARGIN)
                blocked = true;
        if (blocked) continue;
        u32 hsh = nf_hash_u32((u32)l * 2654435761u + 7u);
        int corp = world_district_at(w, lx);
        // v6: every lamp slot TRIES a stacked-slogan poster; the bare corp
        // logo tile is only the fallback when no slogan fits the slot (the
        // v6 first cut had fixed tile slots — the empty tiles ate visible
        // ad slots without contributing a message). Posters advertise the
        // district corp and outsider corps alternately.
        u8 adCorp = pick_ad_corp(&r, corp, l & 1);
        f32 fw = rng_range(&r, 86.0f, 108.0f);
        // the lamp band is 130px tall — a poster must fit it with a buffer
        // (v5 bug: 150px posters overflowed the band into the facade zone)
        f32 fh = rng_range(&r, 96.0f, 112.0f);
        f32 fsn = nf_clampf(fw * 0.26f, 16.0f, 22.0f);
        const AdSlogan *sl =
            adCorp == (u8)corp
                ? ad_slogan_for_px(di_of(w, lx), fw - 10.0f, fh - 10.0f, fsn, lx)
                : ad_slogan_corp_for_px(adCorp, fw - 10.0f, fh - 10.0f, fsn, lx);
        f32 fy = rng_range(&r, NF_SIGN_LAMP_TOP + 2.0f, NF_SIGN_LAMP_BOT - fh - 6.0f);
        if (sl) {
            add_bb(b, -1, lx + 12.0f, fy, fw, fh, BB_BANNER, adCorp,
                   hsh ^ (u32)rng_next(&r), BB_AN_POLE, sl->words);
        } else {
            add_bb(b, -1, lx + 12.0f, fy, fw, fh, BB_LAMP, adCorp,
                   hsh ^ (u32)rng_next(&r), BB_AN_POLE, NULL);
        }
    }

    // v6: the v5 sidewalk-poster row is gone — the lamp band carries the
    // street posters now (one poster per slot), which keeps the street
    // readable without the wall-to-wall sign clutter the owner flagged.

    // keep the array x-sorted for binary-search culling
    qsort(b->items, (size_t)b->count, sizeof(Billboard), bb_xcmp);

    // --- blimps crossing the sky (text from the pool of their home district)
    b->blimpCount = 3;
    for (int k = 0; k < b->blimpCount; k++) {
        Blimp *bl = &b->blimps[k];
        bl->x = rng_range(&r, 0.0f, NF_WORLD_W);
        bl->y = rng_range(&r, 4800.0f, 4940.0f);   // visible sky band
        bl->speed = rng_range(&r, 18.0f, 44.0f) * (rng_chance(&r, 0.5f) ? 1 : -1);
        bl->corp = (u8)rng_u32(&r, 0, (u32)NF_CORP_COUNT - 1);
        bl->seed = (u32)rng_next(&r);
        ad_compose(ad_next(world_district_at(w, bl->x)),
                   bl->text, sizeof(bl->text));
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
    // blimps drift and wrap around the world
    for (int k = 0; k < b->blimpCount; k++) {
        Blimp *bl = &b->blimps[k];
        bl->x += bl->speed * dt;
        if (bl->speed > 0.0f && bl->x > NF_WORLD_W + 500.0f) bl->x = -500.0f;
        if (bl->speed < 0.0f && bl->x < -500.0f) bl->x = NF_WORLD_W + 500.0f;
    }
}

// ---------------------------------------------------------------------------
// Drawing helpers.
// v6: soft RECTANGULAR glow matching the sign shape (the old round discs
// looked like saucers floating behind the panels). Three nested rects, each
// wider than the panel and fainter — the glow hugs the sign edges.
static void bb_glow(f32 sx, f32 sy, f32 sw, f32 sh, Color c, f32 a, f32 z) {
    if (a < 0.02f) return;
    static const f32 PAD[3] = { 7.0f, 16.0f, 30.0f };
    static const f32 K[3]  = { 0.42f, 0.26f, 0.13f };
    for (int i = 0; i < 3; i++) {
        f32 p = PAD[i] * z;   // v9: world-scaled — the halo must keep its
                              // size relative to the panel at every zoom
        DrawRectangle((int)(sx - p), (int)(sy - p),
                      (int)(sw + 2.0f * p) + 1, (int)(sh + 2.0f * p) + 1,
                      nf_fade(c, (u8)(a * 255.0f * K[i])));
    }
}

// Draw one text line centered in a rect (the caller has already shrunk fs).
static void ad_line_centered(const char *text, f32 sx, f32 sy, f32 sw, f32 sh,
                             f32 fs, Color c, f32 z) {
    // v5: shrink to fit — centered text used to draw at the caller's size
    // and could clip both sides (the "PULSEC" screenshot).
    // v9: the 9 px readability floor is WORLD-scaled (was a constant SCREEN
    // 9 px: at zoom 0.75 the floored text overflowed its panel and the
    // overflow grew/shrank with zoom — caught by --selftest-zoom)
    f32 w = nf_text_size(text, fs).x;
    if (w > sw - 8.0f * z && w > 0.01f)
        fs = nf_maxf(9.0f * z, fs * (sw - 8.0f * z) / w);
    f32 w2 = nf_text_size(text, fs).x;
    nf_text_ex(text, (Vector2){ sx + (sw - w2) * 0.5f, sy + (sh - fs) * 0.5f },
               fs, c, fs * 0.06f);
}

// stars row (for the BB_STARS "commercial")
static void draw_stars(f32 x, f32 y, f32 size, f32 rating, Color c) {
    for (int i = 0; i < 5; i++) {
        f32 px = x + i * size * 1.25f;
        bool full = rating >= i + 1;
        Color col = full ? c : nf_fade(c, 90);
        f32 s = size * 0.5f;
        DrawTriangle((Vector2){ px + s, y - s }, (Vector2){ px - s * 0.6f, y + s * 0.8f },
                     (Vector2){ px + s * 0.6f, y + s * 0.8f }, col);
        DrawTriangle((Vector2){ px + s, y - s }, (Vector2){ px - s, y - s * 0.2f },
                     (Vector2){ px + s * 0.9f, y + s * 0.3f }, col);
    }
}

// ---------------------------------------------------------------------------
// v8 SUPPORTS: every ad shows how it is held up (owner rule: nothing
// floats). Pure geometry, cheap: only drawn from zoom 0.5 up so the
// zoom-0.35 budget view pays nothing.
static void bb_draw_wall_support(f32 sx, f32 sy, f32 sw, f32 sh, f32 z,
                                 Color frame) {
    if (z < 0.5f) return;
    // soft drop shadow on the facade
    DrawRectangle((int)(sx + 7.0f * z), (int)(sy + 7.0f * z),
                  (int)(sw + 1), (int)(sh + 1),
                  (Color){ 0, 0, 0, 55 });
    DrawRectangle((int)(sx + 13.0f * z), (int)(sy + 13.0f * z),
                  (int)(sw + 1), (int)(sh + 1),
                  (Color){ 0, 0, 0, 26 });
    // corner brackets + bolts (dark frame metal)
    Color m = nf_fade((Color){ 16, 17, 26, 255 }, frame.a);
    f32 bw = 7.0f * z;
    for (int c = 0; c < 4; c++) {
        f32 bx = (c & 1) ? sx + sw - bw : sx - bw * 0.4f;
        f32 by = (c < 2) ? sy - bw * 0.4f : sy + sh - bw * 0.6f;
        DrawRectangle((int)bx, (int)by, (int)bw, (int)(3.0f * z + 1), m);
        DrawRectangle((int)((c & 1) ? sx + sw - 3.0f * z : sx),
                      (int)((c < 2) ? sy : sy + sh - 3.0f * z),
                      (int)(3.0f * z + 1), (int)bw, m);
        // bolt dot in the bracket
        DrawRectangle((int)(bx + bw * 0.3f), (int)(by + bw * 0.3f),
                      (int)nf_maxf(1.0f, 1.6f * z),
                      (int)nf_maxf(1.0f, 1.6f * z),
                      nf_fade((Color){ 90, 96, 118, 255 }, frame.a));
    }
}

static void bb_draw_roof_brace(f32 sx, f32 sy, f32 sw, f32 sh, f32 z) {
    if (z < 0.5f) return;
    Color m = nf_fade((Color){ 26, 28, 38, 255 }, 255);
    // cross brace between the two legs
    Vector2 a = { sx + sw * 0.18f + 3.0f * z, sy + sh + 4.0f * z };
    Vector2 b = { sx + sw * 0.78f + 3.0f * z, sy + sh + 52.0f * z };
    DrawLineEx(a, b, nf_maxf(1.5f, 2.0f * z), m);
    Vector2 c = { sx + sw * 0.78f + 3.0f * z, sy + sh + 4.0f * z };
    Vector2 d = { sx + sw * 0.18f + 3.0f * z, sy + sh + 52.0f * z };
    DrawLineEx(c, d, nf_maxf(1.5f, 2.0f * z), m);
    // bolt plates where the legs meet the panel
    DrawRectangle((int)(sx + sw * 0.18f), (int)(sy + sh - 2.0f * z),
                  (int)(10.0f * z + 1), (int)(4.0f * z + 1), m);
    DrawRectangle((int)(sx + sw * 0.78f), (int)(sy + sh - 2.0f * z),
                  (int)(10.0f * z + 1), (int)(4.0f * z + 1), m);
}

static void bb_draw_pole_arm(f32 sx, f32 sy, f32 z) {
    if (z < 0.5f) return;
    // mounting arm from the lamp post (12 world px left of the banner)
    // to the banner, plus a hang ring
    Color m = nf_fade((Color){ 30, 32, 44, 255 }, 255);
    DrawRectangle((int)(sx - 12.0f * z), (int)(sy + 3.0f * z),
                  (int)(13.0f * z + 1), (int)(3.0f * z + 1), m);
    DrawRectangle((int)(sx - 3.0f * z), (int)sy,
                  (int)(3.0f * z + 1), (int)(8.0f * z + 1), m);
}

static void bb_draw_holo_emitter(f32 sx, f32 sy, f32 sw, f32 sh, f32 z,
                                 f32 bob, Color corp1, f32 light) {
    if (z < 0.5f) return;
    // emitter box bolted to the facade behind the panel, a beam and two
    // tethers up to the panel bottom corners (the panel bobs — the beam
    // follows, the emitter stays)
    f32 ex = sx + sw * 0.5f;
    f32 ey = sy + sh - bob + 10.0f * z;   // facade point under the panel
    Color m = nf_fade((Color){ 22, 24, 34, 255 }, 255);
    DrawRectangle((int)(ex - 9.0f * z), (int)ey, (int)(18.0f * z + 1),
                  (int)(10.0f * z + 1), m);
    DrawRectangle((int)(ex - 12.0f * z), (int)(ey + 2.0f * z),
                  (int)(3.0f * z + 1), (int)(6.0f * z + 1), m);   // wall plate
    Color lens = nf_fade(corp1, (u8)(200 * light));
    DrawRectangle((int)(ex - 3.0f * z), (int)(ey + 3.0f * z),
                  (int)(6.0f * z + 1), (int)(4.0f * z + 1), lens);
    DrawLineEx((Vector2){ ex, ey }, (Vector2){ sx, sy + sh }, 1.5f,
               nf_fade(corp1, (u8)(120 * light)));
    DrawLineEx((Vector2){ ex, ey }, (Vector2){ sx + sw, sy + sh }, 1.5f,
               nf_fade(corp1, (u8)(120 * light)));
    // soft beam
    Color beam = nf_fade(corp1, (u8)(38 * light));
    DrawLineEx((Vector2){ ex - 6.0f * z, ey },
               (Vector2){ sx + sw * 0.25f, sy + sh },
               nf_maxf(2.0f, 5.0f * z), beam);
    DrawLineEx((Vector2){ ex + 6.0f * z, ey },
               (Vector2){ sx + sw * 0.75f, sy + sh },
               nf_maxf(2.0f, 5.0f * z), beam);
}

// ---------------------------------------------------------------------------
void billboards_draw(Billboards *b, const World *w, const CameraState *cam,
                     int screenW, int screenH, f32 time, const Env *env,
                     const Rectangle *hudPanels, int hudPanelCount) {
    if (b->count <= 0) return;
    WorldRect vis = cam_visible_rect(cam, NF_PARALLAX_MAIN, screenW, screenH);
    f32 x0 = vis.x - 640.0f, x1 = vis.x + vis.w + 640.0f;

    int lo = 0, hi = b->count;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (b->items[mid].x < x0) lo = mid + 1;
        else hi = mid;
    }

    f32 dt = b->lastDrawTime > 0.0f ? time - b->lastDrawTime : 0.0f;
    if (dt < 0.0f || dt > 0.1f) dt = 0.016f;
    b->lastDrawTime = time;

    // the celestial body (planet / moon) must never be covered by an ad:
    // ads poking into the sky region fade out when they conflict with it
    Rectangle planet;
    bool hasPlanet = sky_celestial_rect(cam, screenW, screenH, &planet);

    for (int i = lo; i < b->count; i++) {
        Billboard *bb = &b->items[i];
        if (bb->x > x1) break;

        BbAdInfo info;
        if (!bb_ad_info(bb, cam, screenW, screenH, &info)) continue;

        // fade rule: hide ads clipped by HUD panels, the screen edge, or the
        // celestial body
        f32 hidden = bb_hud_hidden_fraction(info.screen, hudPanels, hudPanelCount);
        f32 outside = bb_edge_outside_fraction(info.screen, screenW, screenH);
        f32 occlude = hasPlanet
                        ? bb_planet_occluded_fraction(info.screen, planet) : 0.0f;
        f32 target = (hidden > BB_HUD_HIDE_LIMIT || outside > BB_EDGE_LIMIT ||
                      occlude > BB_SKY_HIDE_LIMIT) ? 0.0f : 1.0f;
        bb->fade += (target - bb->fade) * nf_minf(1.0f, dt * 9.0f);
        if (bb->fade < 0.04f) continue;

        f32 fade = bb->fade;
        f32 z = cam->zoom;
        // v8: snap the panel to the pixel grid BEFORE anything is derived
        // from it — the panel rect, the text anchors and the scissor all
        // share one integer grid and can no longer shimmer against each
        // other (the old code truncated the rect to ints but kept float
        // text positions).
        int ix = (int)floorf(info.screen.x + 0.5f);
        int iy = (int)floorf(info.screen.y + 0.5f);
        int iw = (int)floorf(info.screen.x + info.screen.width + 0.5f) - ix;
        int ih = (int)floorf(info.screen.y + info.screen.height + 0.5f) - iy;
        f32 sx = (f32)ix, sy = (f32)iy;
        f32 sw = (f32)iw, sh = (f32)ih;

        nf_stats_add(NF_ST_BILLBOARDS, 1);
        const Corp *corp = corps_get(bb->corp);
        int di = bb->buildingIdx >= 0 ? w->buildings[bb->buildingIdx].district
                                     : world_district_at(w, bb->x);
        f32 dl = env->districtLight[di];
        f32 light = (0.55f + 0.45f * env->windows) * dl * fade;
        Color frame = nf_fade(scenery_remap_ad(corp->primary), (u8)(220 * light));
        Color panel = nf_fade(scenery_remap_ad((Color){ 8, 9, 16, 255 }),
                              (u8)(245 * fade));
        Color txt = nf_fade(corp->logo, (u8)(235 * light));
        // v8: cached world-unit layout, scaled to screen ONCE here — every
        // case below keeps its screen-px code unchanged
        BbTextLayout t = bb->lay;
        t.fs *= z;
        t.brandFs *= z;
        if (bb->text[0] != '\0' && t.fs >= 16.0f) nf_stats_add(NF_ST_ADS16, 1);
        // v8 zoom registry: panel anchor + font size (text offset and size
        // must scale linearly with the panel across zooms)
        if (nf_dbg_active()) {
            nf_dbg_rec(nf_dbg_id('A', (u32)i), info.screen.x, info.screen.y,
                       info.screen.width);
            nf_dbg_rec(nf_dbg_id('T', (u32)i), info.screen.x,
                       info.screen.y + bb_kind_pad(bb->kind) * z, t.fs);
        }
        // v5 audit: every text of this ad must fit the panel (scrolling
        // kinds are width-exempt — their window is scissored by design)
        nf_text_push_container(
            (Rectangle){ (f32)sx, (f32)sy, sw, sh },
            bb->kind == BB_LED || bb->kind == BB_NEWS);

        // v9 draw-level tag: set AFTER the supports/shadows (drawn above,
        // before the colors existed) and around the glow calls below — the
        // tagged geometry is the PANEL + TEXT, which is what the zoom gate
        // asserts
        if (bb->anchor == BB_AN_WALL)
            bb_draw_wall_support(sx, sy, sw, sh, z, frame);
        else if (bb->anchor == BB_AN_ROOF)
            bb_draw_roof_brace(sx, sy, sw, sh, z);
        nf_globj_object(nf_dbg_id('A', (u32)i));

        // panel + border for EVERY kind (the holo uses a translucent field)
        if (bb->kind == BB_HOLO) {
            f32 bob = sinf(time * 1.2f + (bb->seed & 31)) * 4.0f * z;
            sy += bob;
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1,
                          nf_fade((Color){ 70, 180, 235, 255 }, (u8)(62 * fade)));
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1,
                               nf_fade(frame, 190));
            // v8: tethered emitter (visible support, owner rule)
            bb_draw_holo_emitter(sx, sy, sw, sh, z, bob, corp->primary,
                                 light);
            // corner brackets
            for (int c = 0; c < 4; c++) {
                int cx = (int)(c % 2 == 0 ? sx : sx + sw - 5);
                int cy = (int)(c < 2 ? sy : sy + sh - 5);
                DrawRectangle(cx, cy, 5, 2, frame);
                DrawRectangle(cx, cy, 2, 5, frame);
            }
        } else {
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, panel);
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, frame);
        }

        if (bb->anchor == BB_AN_POLE) bb_draw_pole_arm(sx, sy, z);
        nf_globj_object(0);   // v9: text/halo pieces are panel-relative by
                              // construction (cached world layout); the
                              // zoom gate asserts the panel bbox itself

        switch (bb->kind) {
        case BB_LED:
        case BB_NEWS: {
            if (env->glowOn) {
                nf_globj_object(0);   // glow is a halo, not the
                                      // tagged panel geometry
                bb_glow(sx, sy, sw, sh, corp->primary, 0.10f * light, z);
                nf_globj_object(nf_dbg_id('A', (u32)i));
            }
            const char *text = (bb->kind == BB_NEWS) ? b->headline : bb->text;
            f32 fs = t.fs;
            // v8: scroll in WORLD units at a constant world-px/s speed —
            // at zoom 0.5 the crawl is half as fast on screen, not smeared
            f32 fsW = bb->lay.fs;
            f32 twW = nf_text_size(text, fsW).x;
            f32 speed = (bb->kind == BB_NEWS) ? 64.0f : 42.0f;
            f32 off = fmodf(time * speed, twW + bb->w * 1.25f);
            int cx = (int)sx + 1, cy = (int)sy + 1;
            int cw = (int)sw - 1, ch = (int)sh - 1;
            if (cw > 2 && ch > 2) {
                BeginScissorMode(cx, cy, cw, ch);
                f32 startX = sx + sw - off * z;
                nf_text_ex(text, (Vector2){ startX, sy + (sh - fs) * 0.5f },
                           fs, txt, fs * 0.06f);
                EndScissorMode();
                // scanlines (only up close — a dozen rects per LED wall)
                if (z >= 0.6f) {
                    for (f32 ly = sy + 3; ly < sy + sh - 2; ly += 3.0f)
                        DrawRectangle((int)sx + 1, (int)ly, (int)sw - 1, 1,
                                      nf_fade(BLACK, 70));
                }
            }
            break;
        }
        case BB_PRICE: {
            f32 fs = t.fs;
            f32 logoSize = sh * 0.22f;
            nf_globj_object(0);   // logo mark: decorative
            corps_draw_logo(bb->corp, sx + sw * 0.5f, sy + sh * 0.15f,
                            logoSize, txt, light, z);
            nf_globj_object(nf_dbg_id('A', (u32)i));
            char brand[48];
            const char *line;
            bb_split_message(bb->text, brand, sizeof(brand), &line);
            ad_line_centered(brand[0] ? brand : corp->name,   // v5: brand row
                             sx + 10, sy + sh * 0.26f, sw - 20,
                             sh * 0.16f, nf_clampf(bb->h * 0.15f, 12.0f, 20.0f) * z, txt, z);
            ad_line_centered(line, sx + 10, sy + sh * 0.44f, sw - 20,
                             sh * 0.24f, fs, txt, z);
            // price countdown: 9999.99 -> real price, loops
            f32 cycle = fmodf(time * 0.55f + (bb->seed % 97) * 0.2f, 6.0f);
            int price = 9999 - (int)(cycle / 6.0f * 9500);
            Color priceCol = nf_fade((Color){ 255, 220, 80, 255 },
                                     (u8)(235 * light));
            if (cycle < 5.4f) {
                char pr[32];
                snprintf(pr, sizeof(pr), "%d CR", price);
                ad_line_centered(pr, sx + 10, sy + sh * 0.66f, sw - 20,
                                 sh * 0.28f, nf_clampf(bb->h * 0.26f, 22.0f, 46.0f) * z,
                                 priceCol, z);
            } else {
                ad_line_centered("BUY NOW", sx + 10, sy + sh * 0.66f, sw - 20,
                                 sh * 0.28f, nf_clampf(bb->h * 0.24f, 20.0f, 42.0f) * z,
                                 txt, z);
            }
            break;
        }
        case BB_STARS: {
            f32 fs = t.fs;
            f32 pad = bb_kind_pad(BB_STARS);
            f32 th = sh * 0.34f;
            f32 ty = sy + 6.0f;
            // tagline centered in the upper band (fit guaranteed by layout)
            char brand[48];
            const char *line;
            bb_split_message(bb->text, brand, sizeof(brand), &line);
            ad_line_centered(brand[0] ? brand : corp->name,   // v5: brand row
                             sx + pad, sy + sh * 0.50f, sw - 2 * pad,
                             sh * 0.14f, nf_clampf(bb->h * 0.14f, 12.0f, 20.0f) * z, txt, z);
            ad_line_centered(line, sx + pad, ty, sw - 2 * pad, th, fs, txt, z);
            // bouncing "product icon"
            f32 bounce = fabsf(sinf(time * 2.6f + (bb->seed % 71)));
            f32 byy = sy + sh * 0.62f + (1.0f - bounce) * sh * 0.16f;
            nf_globj_object(0);   // logo mark: decorative, not panel
            corps_draw_logo(bb->corp, sx + sw * 0.5f, byy, sh * 0.16f, txt, light, z);
            nf_globj_object(nf_dbg_id('A', (u32)i));
            draw_stars(sx + sw * 0.5f - 2.9f * sh * 0.075f, sy + sh * 0.9f,
                       sh * 0.075f, 3.6f + (bb->seed % 13) * 0.1f, txt);
            break;
        }
        case BB_MORPH: {
            f32 fs = t.fs;
            f32 pad = bb_kind_pad(BB_MORPH);
            f32 tm = fmodf(time * 0.5f + (bb->seed % 37) * 0.3f, 3.0f);
            char brand[48];
            const char *line;
            bb_split_message(bb->text, brand, sizeof(brand), &line);
            if (tm < 1.3f) {
                nf_globj_object(0);   // logo mark: decorative, not panel
                corps_draw_logo(bb->corp, sx + sw * 0.5f, sy + sh * 0.34f,
                                sh * 0.3f, txt, light, z);
                nf_globj_object(nf_dbg_id('A', (u32)i));
            } else if (tm < 2.0f) {
                f32 w1 = nf_text_size(line, fs).x;
                nf_text_ex(line, (Vector2){ sx + pad + (sw - 2 * pad - w1) * 0.5f,
                                            sy + 6 + (sh * 0.56f - fs) * 0.5f },
                           fs, txt, fs * 0.06f);
            } else {
                ad_line_centered(corp->name, sx + pad, sy + 6,
                                 sw - 2 * pad, sh * 0.56f, fs, txt, z);
            }
            break;
        }
        case BB_GLITCH: {
            f32 fs = t.fs;
            int slices = 4;
            for (int s = 0; s < slices; s++) {
                u32 hsh = nf_hash_u32(bb->seed + (u32)s * 131 + (u32)(time * 9.0f));
                // v5: jitter stays inside the audit's 4px padding margin
                f32 jx = nf_clampf(((hsh & 15) - 8) * 0.9f * z, -3.5f, 3.5f);
                int scy = (int)(sy + sh * s / slices);
                int sch = (int)(sh / slices) + 1;
                int cxs = (int)sx + 1, cws = (int)sw - 1;
                if (cws < 2 || sch < 1) continue;
                BeginScissorMode(cxs, scy, cws, sch);
                nf_text_ex(bb->text,
                           (Vector2){ sx + sw * 0.5f - nf_text_size(bb->text, fs).x * 0.5f + jx,
                                      sy + (sh - fs) * 0.5f },
                           fs, txt, 1.0f);
                EndScissorMode();
            }
            break;
        }
        case BB_FLICKER: {
            // misfiring sign: the WHOLE text flickers and jitters — letters
            // are never dropped, so the message is never cut off
            f32 fs = t.fs;
            u32 hsh = nf_hash_u32(bb->seed ^ (u32)(time * 7.0f));
            bool dark = ((hsh & 7) == 0) || (((hsh >> 5) & 31) < 2);
            if (!dark) {
                f32 jx = ((hsh & 15) - 8) * 0.5f * z;
                f32 px = sx + sw * 0.5f - nf_text_size(bb->text, fs).x * 0.5f + jx;
                nf_text_ex(bb->text, (Vector2){ px, sy + (sh - fs) * 0.5f },
                           fs, txt, 1.0f);
            }
            break;
        }
        case BB_BANNER: {
            // vertical neon banner: the slogan's WORDS stacked one per row,
            // each drawn horizontally, centered on the strip
            f32 fs = t.fs;
            char brand[48];
            const char *line;
            bb_split_message(bb->text, brand, sizeof(brand), &line);
            f32 rowH = fs * 1.18f;
            int words = word_count(line);
            if (words < 1) words = 1;
            f32 stackH = sh - 18.0f;   // v5: brand strip owns the bottom
            f32 startY = sy + (stackH - rowH * words) * 0.5f;
            const char *p = line;
            for (int row = 0; row < words; row++) {
                while (*p == ' ') p++;
                const char *start = p;
                while (*p && *p != ' ') p++;
                if (p <= start) break;
                char word[24];
                int n = (int)(p - start);
                if (n > 23) n = 23;
                snprintf(word, sizeof(word), "%.*s", n, start);
                u32 hsh = nf_hash_u32(bb->seed + (u32)row * 17);
                f32 flick = 0.74f + 0.26f * sinf(time * 2.6f + (hsh & 31));
                f32 w = nf_text_size(word, fs).x;
                nf_text_ex(word, (Vector2){ sx + (sw - w) * 0.5f,
                                            startY + row * rowH },
                           fs, nf_fade(corp->logo, (u8)(235 * light * flick)),
                           fs * 0.06f);
            }
            // v6 brand strip: the sign owner's name, bottom of the poster —
            // readable at zoom 1 (>= 12px; was an 8px whisper)
            if (sh > 60.0f) {
                DrawRectangle((int)sx, (int)(sy + sh - 18.0f), (int)sw + 1, 18,
                              nf_fade(frame, (u8)(150 * fade)));
                ad_line_centered(corp->name, sx + 2.0f, sy + sh - 17.0f,
                                 sw - 4.0f, 16.0f, t.brandFs,
                                 nf_fade(txt, 220), z);
            }
            break;
        }
        case BB_STREET: {
            // small neon shop sign: BRAND over TAGLINE, both rows traced
            // with a soft glow tube
            if (env->glowOn) {
                nf_globj_object(0);   // glow is a halo, not the
                                      // tagged panel geometry
                bb_glow(sx, sy, sw, sh, corp->primary, 0.14f * light, z);
                nf_globj_object(nf_dbg_id('A', (u32)i));
            }
            f32 fs = t.fs;
            f32 flick = 0.86f + 0.14f * sinf(time * 11.0f + (bb->seed % 53));
            if (((bb->seed >> 7) & 7) == 0)   // some signs misfire
                flick *= (fmodf(time * 1.3f, 1.0f) < 0.16f) ? 0.25f : 1.0f;
            Color c = nf_fade(corp->logo, (u8)(235 * light * flick));
            if (t.twoLines) {
                f32 w1 = nf_text_size(t.l1, fs).x, w2 = nf_text_size(t.l2, fs).x;
                f32 h1 = sh * 0.5f;
                nf_text_ex(t.l1, (Vector2){ sx + 6 + (sw - 12 - w1) * 0.5f,
                                            sy + 3 + (h1 - fs) * 0.5f }, fs, c, fs * 0.06f);
                nf_text_ex(t.l2, (Vector2){ sx + 6 + (sw - 12 - w2) * 0.5f,
                                            sy + 3 + h1 + (h1 - fs) * 0.5f }, fs, c, fs * 0.06f);
            } else {
                ad_line_centered(bb->text, sx + 6, sy + 3, sw - 12, sh - 6, fs, c, z);
            }
            break;
        }
        case BB_ROOFTOP: {
            // sign standing on the roof: legs + big readable panel
            f32 legY = sy + sh;
            for (int l = 0; l < 2; l++) {
                f32 lx = sx + sw * (l ? 0.78f : 0.18f);
                DrawRectangle((int)lx, (int)legY,
                              (int)(7 * z + 1.0f), (int)(56.0f * z + 1.0f),
                              (Color){ 34, 36, 46, 255 });
            }
            if (env->glowOn) {
                nf_globj_object(0);   // glow is a halo, not the
                                      // tagged panel geometry
                bb_glow(sx, sy, sw, sh, corp->primary, 0.13f * light, z);
                nf_globj_object(nf_dbg_id('A', (u32)i));
            }
            f32 fs = t.fs;
            f32 pad = bb_kind_pad(BB_ROOFTOP);
            f32 th = sh - 2 * pad;
            if (t.twoLines) {
                f32 w1 = nf_text_size(t.l1, fs).x, w2 = nf_text_size(t.l2, fs).x;
                nf_text_ex(t.l1, (Vector2){ sx + pad + (sw - 2 * pad - w1) * 0.5f,
                                            sy + pad + th * 0.5f - fs * 0.96f }, fs, txt, fs * 0.06f);
                nf_text_ex(t.l2, (Vector2){ sx + pad + (sw - 2 * pad - w2) * 0.5f,
                                            sy + pad + th * 0.5f + fs * 0.14f }, fs, txt, fs * 0.06f);
            } else {
                ad_line_centered(bb->text, sx + pad, sy + pad, sw - 2 * pad, th,
                                 fs, txt, z);
            }
            // blinking corner beacons
            bool on = fmodf(time * 1.4f + (bb->seed % 29) * 0.31f, 2.0f) < 0.7f;
            if (on) {
                DrawRectangle((int)sx, (int)sy, 4, 4, (Color){ 255, 70, 70, 235 });
                DrawRectangle((int)(sx + sw - 3), (int)(sy + sh - 3), 4, 4,
                              (Color){ 255, 70, 70, 235 });
            }
            break;
        }
        case BB_LAMP: {
            // corp logo tile on the lamp arm: a glowing brand mark (no text —
            // the shop signs carry the words; this is the exempt logo tile)
            DrawLine((int)(sx - 8 * z), (int)(sy + 2 * z),
                     (int)(sx + 4 * z), (int)sy, (Color){ 40, 44, 56, 255 });
            f32 flick = 0.85f + 0.15f * sinf(time * 9.0f + (bb->seed % 47));
            corps_draw_logo(bb->corp, sx + sw * 0.5f, sy + sh * 0.44f,
                            nf_minf(sw, sh) * 0.30f,
                            nf_fade(corp->logo, (u8)(225 * light * flick)), light, z);
            break;
        }
        case BB_KIOSK: {
            // freestanding totem: plinth + tall panel, logo over BRAND over
            // TAGLINE over a price countdown
            if (env->glowOn) {
                nf_globj_object(0);   // glow is a halo, not the
                                      // tagged panel geometry
                bb_glow(sx, sy, sw, sh, corp->primary, 0.12f * light, z);
                nf_globj_object(nf_dbg_id('A', (u32)i));
            }
            f32 fs = t.fs;
            nf_globj_object(0);   // logo mark: decorative
            corps_draw_logo(bb->corp, sx + sw * 0.5f, sy + sh * 0.15f,
                            sh * 0.085f, txt, light, z);
            nf_globj_object(nf_dbg_id('A', (u32)i));
            ad_line_centered(t.l1, sx + 6, sy + sh * 0.24f, sw - 12,
                             sh * 0.17f, fs, txt, z);
            ad_line_centered(t.l2[0] ? t.l2 : t.l1, sx + 6, sy + sh * 0.43f,
                             sw - 12, sh * 0.22f, fs, txt, z);
            f32 cycle = fmodf(time * 0.55f + (bb->seed % 97) * 0.2f, 6.0f);
            Color priceCol = nf_fade((Color){ 255, 220, 80, 255 },
                                    (u8)(235 * light));
            if (cycle < 5.4f) {
                int price = 9999 - (int)(cycle / 6.0f * 9500);
                char pr[32];
                snprintf(pr, sizeof(pr), "%d CR", price);
                ad_line_centered(pr, sx + 6, sy + sh * 0.68f, sw - 12,
                                 sh * 0.20f, nf_clampf(bb->h * 0.09f, 18.0f, 40.0f) * z,
                                 priceCol, z);
            } else {
                ad_line_centered("BUY NOW", sx + 6, sy + sh * 0.68f, sw - 12,
                                 sh * 0.20f, nf_clampf(bb->h * 0.09f, 18.0f, 40.0f) * z,
                                 txt, z);
            }
            // v8: plinth — a freestanding totem stands on its own base
            DrawRectangle((int)(sx - sw * 0.09f), (int)(sy + sh - 4.0f * z),
                          (int)(sw * 1.18f + 1), (int)(14.0f * z + 1),
                          nf_fade((Color){ 26, 28, 40, 255 }, 255));
            DrawRectangle((int)(sx - sw * 0.14f), (int)(sy + sh + 6.0f * z),
                          (int)(sw * 1.28f + 1), (int)(8.0f * z + 1),
                          nf_fade((Color){ 18, 19, 30, 255 }, 255));
            // blinking top beacons like the rooftop signs
            bool on = fmodf(time * 1.4f + (bb->seed % 29) * 0.31f, 2.0f) < 0.7f;
            if (on) {
                DrawRectangle((int)sx, (int)sy, 4, 4, (Color){ 255, 70, 70, 235 });
                DrawRectangle((int)(sx + sw - 3), (int)(sy + sh - 3), 4, 4,
                              (Color){ 255, 70, 70, 235 });
            }
            break;
        }
        case BB_HOLO: {
            // floating hologram: translucent framed panel + logo + brand +
            // tagline. One in four is a TILTED panel (angled parallelogram
            // frame) so the holo band is not a row of identical rectangles.
            f32 cx = sx + sw * 0.5f;
            bool tilted = ((bb->seed >> 5) & 3) == 2;
            if (tilted) {
                f32 skew = sw * 0.10f;
                Vector2 p0 = { sx + skew, sy }, p1 = { sx + sw + skew, sy };
                Vector2 p2 = { sx + sw - skew, sy + sh }, p3 = { sx - skew, sy + sh };
                DrawLineEx(p0, p1, 2.0f, frame);
                DrawLineEx(p1, p2, 2.0f, frame);
                DrawLineEx(p2, p3, 2.0f, frame);
                DrawLineEx(p3, p0, 2.0f, frame);
            }
            if (env->glowOn) {
                nf_globj_object(0);   // glow is a halo, not the
                                      // tagged panel geometry
                bb_glow(sx, sy, sw, sh, corp->primary, 0.12f * light, z);
                nf_globj_object(nf_dbg_id('A', (u32)i));
            }
            corps_draw_logo(bb->corp, cx, sy + sh * 0.26f, sh * 0.16f,
                            nf_fade(corp->logo, (u8)(210 * light)), light, z);
            f32 fs = t.fs;
            char brand[48];
            const char *line;
            bb_split_message(bb->text, brand, sizeof(brand), &line);
            ad_line_centered(brand[0] ? brand : corp->name,   // v6: >= 12px
                             sx + 8, sy + sh * 0.38f, sw - 16,
                             sh * 0.14f, t.brandFs,
                             nf_fade(corp->logo, (u8)(210 * light)), z);
            ad_line_centered(line, sx + 8, sy + sh * 0.54f, sw - 16,
                             sh * 0.38f, fs,
                             nf_fade(corp->logo, (u8)(190 * light)), z);
            break;
        }
        default:
            break;
        }
        nf_text_pop_container();   // v5 audit scope: this ad's panel
    }
}

// ---------------------------------------------------------------------------
// Ad blimps: dark hulls with a bright LED band, drifting through the sky.
void blimps_draw(const Billboards *b, const CameraState *cam,
                 int screenW, int screenH, f32 time, const Env *env) {
    Rectangle planet;
    bool hasPlanet = sky_celestial_rect(cam, screenW, screenH, &planet);
    for (int k = 0; k < b->blimpCount; k++) {
        const Blimp *bl = &b->blimps[k];
        if (bl->x < cam->x - screenW * 1.5f || bl->x > cam->x + screenW * 1.5f)
            continue;
        const Corp *corp = corps_get(bl->corp);
        Vector2 c = cam_world_to_screen(cam, (Vector2){ bl->x, bl->y },
                                        screenW, screenH);
        f32 z = cam->zoom;
        f32 len = 300.0f * z, hgt = 92.0f * z;
        if (c.x < -len || c.x > screenW + len || c.y < -hgt || c.y > screenH + hgt)
            continue;
        // never drift across the celestial body — the planet owns the sky
        if (hasPlanet) {
            Rectangle br = { c.x - len * 0.32f, c.y - hgt * 0.5f,
                             len * 0.64f, hgt };
            if (bb_planet_occluded_fraction(br, planet) > BB_SKY_HIDE_LIMIT)
                continue;
        }
        f32 dir = bl->speed > 0 ? 1.0f : -1.0f;
        f32 bob = sinf(time * 0.5f + (bl->seed % 43)) * 6.0f * z;
        f32 bx = c.x, by = c.y + bob;

        Color hull = { 16, 18, 30, 255 };
        DrawRectangle((int)(bx - len * 0.32f), (int)(by - hgt * 0.3f),
                      (int)(len * 0.64f), (int)(hgt * 0.6f), hull);
        DrawRectangle((int)(bx - len * 0.22f), (int)(by - hgt * 0.44f),
                      (int)(len * 0.44f), (int)(hgt * 0.88f), hull);
        DrawRectangle((int)(bx - len * 0.1f), (int)(by - hgt * 0.5f),
                      (int)(len * 0.2f), (int)(hgt), hull);
        DrawRectangle((int)(bx - len * 0.22f), (int)(by - hgt * 0.44f),
                      (int)(len * 0.44f), (int)(hgt * 0.12f),
                      (Color){ 40, 44, 62, 255 });
        DrawTriangle((Vector2){ bx - dir * len * 0.3f, by },
                     (Vector2){ bx - dir * len * 0.48f, by - hgt * 0.5f },
                     (Vector2){ bx - dir * len * 0.48f, by + hgt * 0.1f },
                     (Color){ 22, 24, 38, 255 });
        DrawRectangle((int)(bx - len * 0.06f), (int)(by + hgt * 0.5f),
                      (int)(len * 0.12f), (int)(hgt * 0.16f), hull);

        f32 fs = nf_clampf(hgt * 0.26f, 17.0f, 34.0f);
        f32 bandY = by - hgt * 0.06f;
        f32 tw = nf_text_size(bl->text, fs).x;
        f32 bandX = bx - len * 0.3f, bandW = len * 0.6f;
        f32 off = fmodf(time * 55.0f, tw + bandW);
        BeginScissorMode((int)bandX, (int)(bandY - fs * 0.7f),
                         (int)bandW, (int)(fs * 1.5f));
        nf_text_ex(bl->text, (Vector2){ bandX + bandW - off, bandY - fs * 0.55f },
                   fs, nf_fade(corp->logo, 240), fs * 0.06f);
        nf_text_ex(bl->text, (Vector2){ bandX + bandW - off + tw + bandW * 0.6f,
                                        bandY - fs * 0.55f },
                   fs, nf_fade(corp->logo, 240), fs * 0.06f);
        EndScissorMode();

        bool blink = fmodf(time * 1.1f + (bl->seed % 17) * 0.4f, 1.6f) < 0.6f;
        DrawRectangle((int)(bx - len * 0.32f), (int)by, 3, 3,
                      (Color){ 255, 70, 70, blink ? 235 : 90 });
        DrawRectangle((int)(bx + len * 0.32f) - 3, (int)by, 3, 3,
                      (Color){ 70, 255, 130, blink ? 235 : 90 });
        (void)env;
    }
}

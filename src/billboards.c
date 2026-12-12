// ---------------------------------------------------------------------------
// billboards.c — the advertising layer: LED walls, rooftop mega-signs,
// vertical banners, street-level neon shop signs, floating holo-ads, lamp
// flags and ad blimps.
//
// v3 LAYOUT RULES (see --selftest-layout, enforced geometrically):
//   1. Ads never overlap. Facade ads go through a per-building slot
//      allocator (20px breathing room); street-level ads live in fixed,
//      vertically separated bands (config.h NF_SIGN_*).
//   2. Every ad has an opaque or semi-opaque backing panel with a colored
//      neon border — text never sits directly on a facade.
//   3. Every ad's text fits its own panel: lines are picked by PIXEL width
//      at generation, and shrink-to-fit at draw time is a safety net only.
//   4. Ads more than 20% hidden by a HUD panel, or more than 35% off the
//      screen edge, fade out smoothly instead of being shown clipped.
//
// All copy is original, fictional and satirical; each corporation keeps its
// own voice. The rivalry lives in text and colors only.
// ---------------------------------------------------------------------------
#include "billboards.h"
#include "environment.h"
#include "scenery.h"
#include "font.h"
#include "stats.h"

#include "raylib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Ad copy. Each line belongs to one corporation's voice (index by CORP_*).
typedef struct AdLine {
    u8 corp;
    const char *text;
} AdLine;

static const AdLine AD_LINES[] = {
    // AEGIS DYNAMICS — defence / aero: calm, menacing confidence
    { 0, "PEACE THROUGH SUPERIORITY" },
    { 0, "YOUR TAXES, OUR DRONES" },
    { 0, "FAMILY BUNKERS 40% OFF" },
    { 0, "SKYSHIELD: NOW WITH LESS LEAKING" },
    { 0, "DANGER IS A FOREIGN CONCEPT" },
    { 0, "TRUST THE PERIMETER" },
    { 0, "SAFETY IS A SUBSCRIPTION" },
    { 0, "LOCK IN. LOCK DOWN." },
    { 0, "BEACONS WATCH YOU BACK" },
    { 0, "AEGIS: SINCE THE INCIDENT" },
    // HEXASOLAR — fusion energy: sun-baked optimism
    { 1, "SUN IN A CAN" },
    { 1, "FUSION: ALMOST SAFE" },
    { 1, "POWER OUTAGE? PERSONAL PROBLEM" },
    { 1, "12 MILLION MEGAWATTS OF SMUG" },
    { 1, "OUR STAR NEVER CALLS IN SICK" },
    { 1, "PLASMA, BUT FRIENDLY" },
    { 1, "GLOW UP YOUR GRID" },
    { 1, "TAN WHILE YOU SLEEP" },
    { 1, "HEXA: THE WARM KIND OF DANGER" },
    { 1, "FREE LIGHT. TERMS APPLY." },
    // KURINOWA HEAVY IND. — construction: stoic, brutal
    { 2, "WE POUR. YOU ENDURE." },
    { 2, "CRANES THAT OUTLIVE US ALL" },
    { 2, "MEGASTRUCTURE OR BUST" },
    { 2, "CONCRETE IS HONESTY" },
    { 2, "REBAR IN YOUR HEART" },
    { 2, "BUILT TO OUTLAST THE LEASE" },
    { 2, "KURINOWA: WE HELD THE SKY" },
    { 2, "FOUNDATIONS DEEPER THAN REGRET" },
    { 2, "SAFETY MEETING CANCELLED" },
    { 2, "BIG THINGS. FEW QUESTIONS." },
    // MERIDIAN FLUX — power grid: chirpy, passive-aggressive billing
    { 3, "WATTS HAPPENING?" },
    { 3, "PAY UP, LIGHT UP" },
    { 3, "BROWNOUTS BUILD CHARACTER" },
    { 3, "THE GRID REMEMBERS" },
    { 3, "VOLTS BEFORE FEELINGS" },
    { 3, "YOUR APPLUMENTS MISS US" },
    { 3, "MERIDIAN: FLUX YEAH!" },
    { 3, "LATE FEE? THAT'S STATIC." },
    { 3, "CUTTING COSTS, NOT CABLES" },
    { 3, "SHOCKINGLY RELIABLE" },
    // NYX BIOFORMS — gene-tailoring: seductive, unsettling
    { 4, "RESEQUENCE YOUR EX" },
    { 4, "TAILS: 20% OFF THIS GENEPOOL" },
    { 4, "YOUR GENOME, OUR CANVAS" },
    { 4, "LIVE DELICIOUSLY" },
    { 4, "HORNS ARE BACK IN SEASON" },
    { 4, "SPOUSE UPGRADE AVAILABLE" },
    { 4, "NYX: GROW SOMETHING NEW" },
    { 4, "AGING IS A CHOICE NOW" },
    { 4, "ALLERGIES? DELETE THEM." },
    { 4, "BE THE PLATYPUS" },
    // OBSIDIAN ORBITAL — orbital lift: luxury, altitude
    { 5, "ESCAPE VELOCITY, EASY PAYMENTS" },
    { 5, "ORBITAL CONDOS: VACUUM INCLUDED" },
    { 5, "GRAVITY IS OPTIONAL" },
    { 5, "THE VIEW BEATS THE RENT" },
    { 5, "RIDE THE TETHER TO TOMORROW" },
    { 5, "SEASONS? NEVER HEARD OF THEM" },
    { 5, "OBSIDIAN: LEAVE LOVELY" },
    { 5, "YOUR SUNSETS, 400 KM UP" },
    { 5, "BAGGAGE FEES ARE EARTH THINGS" },
    { 5, "UP IS THE ONLY DIRECTION" },
    // PULSECODE — AI wetware: slick, ominous, terms-laden
    { 6, "THINK FASTER THAN YOUR DEBTS" },
    { 6, "NEURAL RENT-TO-OWN" },
    { 6, "SIDE EFFECTS ARE A FEATURE" },
    { 6, "INSTALL CONFIDENCE" },
    { 6, "YOUR BRAIN, BUT SUBSCRIBED" },
    { 6, "OVERCLOCK YOUR DREAMS" },
    { 6, "PULSECODE: ACCEPT THE UPDATE" },
    { 6, "MEMORIES SOLD SEPARATELY" },
    { 6, "LAG IS A STATE OF MIND" },
    { 6, "PATCH NOTES: YOU 2.0" },
    // VERDANT SYSTEMS — vertical farms: wholesome, corporate-green
    { 7, "EAT THE BUILDING" },
    { 7, "KALE GREW HERE" },
    { 7, "PHOTOSYNTHESIS, SUBSCRIPTION" },
    { 7, "FRESH FROM FLOOR 214" },
    { 7, "SALAD WITH A VIEW" },
    { 7, "OUR PESTICIDES ARE SHY" },
    { 7, "VERDANT: GREEN GOES UP" },
    { 7, "TASTE THE TERRACE" },
    { 7, "WEEDS? WE CHARGE EXTRA" },
    { 7, "LOCAVORE? LOCA-FOURTEENTH-FLOOR" },
    // city-wide independents (corp 8 = none, any voice)
    { 8, "MEMORY RENTAL: FORGET RESPONSIBLY" },
    { 8, "HOVER INSURANCE: METEORS COVERED" },
    { 8, "SYNTH-NOODLES: NOW 12% FOOD" },
    { 8, "LEGALLY DISTINCT COLA" },
    { 8, "SEWER TOURS: ROMANCE BELOW" },
    { 8, "DRONE DELIVERY: TIP IN CASH" },
    { 8, "ANTIGRAV YOGA: LOSE YOUR CENTER" },
    { 8, "CLONE WARRANTY: VOID IF HUGGED" },
    { 8, "CHROME POLISH FOR THE SOUL" },
    { 8, "ORBITAL VACATION: 0.3G SPA" },
    { 8, "REPLACEMENT SKY, LOW MILES" },
    { 8, "TIME-SHARE A SUNBEAM" },
};
#define AD_COUNT ((int)(sizeof(AD_LINES) / sizeof(AD_LINES[0])))

// Short punchy lines for stacked-letter formats (banners, lamp flags, holos).
static const AdLine SHORT_LINES[] = {
    { 0, "AEGIS" },  { 0, "LOCK IN" },  { 1, "HEXA" },    { 1, "SUN!" },
    { 2, "KURIN" },  { 2, "WE POUR" },  { 3, "FLUX" },    { 3, "PAY UP" },
    { 4, "NYX" },    { 4, "GLOW UP" },  { 5, "OBSID" },   { 5, "GO UP" },
    { 6, "PULSE" },   { 6, "PATCHED" },  { 7, "VERD" },    { 7, "EAT IT" },
    { 8, "COLA" },   { 8, "NOODLE" },   { 8, "SLEEP" },   { 8, "OBEY" },
    { 8, "DREAM" },  { 8, "SMILE" },    { 8, "BUY!" },    { 8, "SYNTH" },
};
#define SHORT_COUNT ((int)(sizeof(SHORT_LINES) / sizeof(SHORT_LINES[0])))

// lamp flags / sidewalk posters: the vertical strip only fits 3-4 stacked
// letters in the 130px lamp band
static const AdLine FLAG_LINES[] = {
    { 0, "LOCK" },  { 1, "HEXA" },  { 2, "IRON" },  { 3, "FLUX" },
    { 4, "NYX" },   { 5, "UP" },    { 6, "SYNC" },  { 7, "VERD" },
    { 8, "COLA" },  { 8, "OBEY" },  { 8, "EAT" },   { 8, "BUY" },
    { 8, "SLEEP" },
};
#define FLAG_COUNT ((int)(sizeof(FLAG_LINES) / sizeof(FLAG_LINES[0])))

// Pick a line in the corp's voice (or city-wide) that FITS maxW pixels at fs.
static const AdLine *ad_for_px(Rng *r, int corp, f32 maxW, f32 fs,
                               const AdLine *table, int tableCount) {
    for (int tries = 0; tries < 18; tries++) {
        const AdLine *a = &table[rng_u32(r, 0, (u32)tableCount - 1)];
        if (corp >= 8 || (int)a->corp == corp || tries >= 12) {
            if (nf_text_size(a->text, fs).x <= maxW) return a;
        }
    }
    // fallback: the shortest line in the table
    const AdLine *best = &table[0];
    f32 bestW = nf_text_size(table[0].text, fs).x;
    for (int i = 1; i < tableCount; i++) {
        f32 w = nf_text_size(table[i].text, fs).x;
        if (w < bestW) { bestW = w; best = &table[i]; }
    }
    return best;
}

// ---------------------------------------------------------------------------
// Per-kind font sizing (screen px). Single source of truth: bb_ad_info,
// billboards_draw and the layout selftest all go through bb_kind_fs.
static f32 bb_kind_fs(u8 kind, f32 sw, f32 sh) {
    switch (kind) {
    case BB_LED:     return nf_clampf(sh * 0.42f, 19.0f, 52.0f);
    case BB_NEWS:    return nf_clampf(sh * 0.50f, 30.0f, 64.0f);
    case BB_PRICE:   return nf_clampf(sh * 0.20f, 19.0f, 34.0f);
    case BB_STARS:   return nf_clampf(sh * 0.20f, 19.0f, 34.0f);
    case BB_MORPH:   return nf_clampf(sh * 0.22f, 19.0f, 36.0f);
    case BB_GLITCH:  return nf_clampf(sh * 0.30f, 19.0f, 44.0f);
    case BB_BROKEN:  return nf_clampf(sh * 0.32f, 19.0f, 46.0f);
    case BB_BANNER:  return nf_clampf(sw * 0.62f, 18.0f, 40.0f);
    case BB_STREET:  return nf_clampf(sh * 0.52f, 18.0f, 30.0f);
    case BB_ROOFTOP: return nf_clampf(sh * 0.40f, 24.0f, 64.0f);
    case BB_LAMP:    return nf_clampf(sw * 0.55f, 18.0f, 26.0f);
    case BB_HOLO:    return nf_clampf(sh * 0.17f, 17.0f, 26.0f);
    default:         return 16.0f;
    }
}

// text padding inside the panel (screen px), per kind
static f32 bb_kind_pad(u8 kind) {
    switch (kind) {
    case BB_LED: case BB_NEWS: return 4.0f;
    case BB_PRICE: case BB_STARS: case BB_MORPH: return 10.0f;
    case BB_GLITCH: case BB_BROKEN: return 8.0f;
    case BB_ROOFTOP: case BB_HOLO: return 8.0f;
    default: return 6.0f;   // banner, street, lamp
    }
}

// ---------------------------------------------------------------------------
// Text layout, shared by draw and the layout selftest.
// Wraps (rooftop), stacks (banner/lamp), shrinks-to-fit (safety net).
void bb_text_layout(const Billboard *bb, f32 sw, f32 sh, BbTextLayout *t) {
    memset(t, 0, sizeof(*t));
    t->fits = true;
    t->fs = bb_kind_fs(bb->kind, sw, sh);
    snprintf(t->l1, sizeof(t->l1), "%s", bb->text);

    switch (bb->kind) {
    case BB_LED:
    case BB_NEWS:
        return;   // scrolling: only the height has to fit (guaranteed by gen)
    case BB_BANNER:
    case BB_LAMP: {
        // stacked letters: each letter must fit the width, the whole stack
        // the height
        f32 cell = t->fs * 1.12f;
        int n = (int)strlen(bb->text);
        if (n > 0 && cell * n > sh - 8.0f) {
            t->fits = false;
            t->fs = (sh - 8.0f) / (n * 1.12f);
        }
        t->stacked = true;
        return;
    }
    case BB_ROOFTOP: {
        // wrap into two lines near the middle space if needed, then shrink
        f32 maxW = sw - bb_kind_pad(bb->kind) * 2.0f;
        f32 w = nf_text_size(bb->text, t->fs).x;
        if (w <= maxW) return;
        int n = (int)strlen(bb->text);
        int best = n / 2;
        for (int i = n / 2; i > 2; i--)
            if (bb->text[i] == ' ') { best = i; break; }
        snprintf(t->l1, sizeof(t->l1), "%.*s", best, bb->text);
        snprintf(t->l2, sizeof(t->l2), "%s",
                 bb->text + best + (bb->text[best] == ' ' ? 1 : 0));
        t->twoLines = true;
        f32 w1 = nf_text_size(t->l1, t->fs).x, w2 = nf_text_size(t->l2, t->fs).x;
        f32 worst = nf_maxf(w1, w2);
        if (worst > maxW) {
            t->fits = false;
            t->fs *= maxW / worst;
        }
        return;
    }
    default: {
        // single line, shrink to fit as a safety net
        f32 maxW = sw - bb_kind_pad(bb->kind) * 2.0f;
        f32 w = nf_text_size(bb->text, t->fs).x;
        if (w > maxW && w > 0.01f) {
            t->fits = false;
            t->fs = t->fs * nf_maxf(0.35f, maxW / w);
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
    BbTextLayout t;
    bb_text_layout(bb, sw, sh, &t);
    out->fsNatural = bb_kind_fs(bb->kind, sw, sh);
    out->fs = t.fs;
    out->textFits = t.fits;
    // hard guarantee: the text as actually drawn fits the panel
    if (out->scrolls) {
        out->fitsEffective = t.fs <= sh - 6.0f;
    } else if (t.stacked) {
        f32 cw = nf_text_size("W", t.fs).x;
        out->fitsEffective = t.fs * 1.12f * strlen(bb->text) <= sh - 6.0f &&
                             cw <= sw - 6.0f;
    } else if (t.twoLines) {
        f32 w1 = nf_text_size(t.l1, t.fs).x, w2 = nf_text_size(t.l2, t.fs).x;
        out->fitsEffective = nf_maxf(w1, w2) <= sw - 4.0f;
    } else {
        out->fitsEffective = nf_text_size(bb->text, t.fs).x <= sw - 4.0f;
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
                   BillboardKind kind, u8 corp, u32 seed, const char *text) {
    if (b->count >= b->cap) return;
    Billboard *bb = &b->items[b->count++];
    memset(bb, 0, sizeof(*bb));
    bb->buildingIdx = bi;
    bb->x = x; bb->y = y; bb->w = w; bb->h = h;
    bb->kind = (u8)kind;
    bb->corp = corp;
    bb->seed = seed;
    bb->fade = 1.0f;
    if (text) snprintf(bb->text, sizeof(bb->text), "%s", text);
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

Billboards *billboards_create(World *w, u64 seed) {
    Billboards *b = calloc(1, sizeof(Billboards));
    if (!b) return NULL;
    rng_seed(&b->rng, seed ^ 0xB111B00B5A11ULL);
    b->newsA = b->newsB = -1;
    snprintf(b->headline, sizeof(b->headline), "NEONFALL LIVE // ");

    b->cap = w->buildingCount * 5 + 512;
    b->items = malloc(sizeof(Billboard) * (size_t)b->cap);
    if (!b->items) { free(b); return NULL; }

    Rng r;
    rng_seed(&r, seed ^ 0xFACEADE5ULL);

    for (int i = 0; i < w->buildingCount; i++) {
        Building *bd = &w->buildings[i];
        int corp = w->districts[bd->district].corpIndex;
        FacadeSlots fs;
        facade_init(&fs, bd);

        // --- rooftop sign: pokes above the skyline. Own x-range, above the
        // roof — cannot conflict with any facade ad. Tall towers get the big
        // mega format, medium towers a smaller one (more readable ads up
        // where the HUD cannot hide them).
        bool bigRoof = (bd->h >= 900.0f || bd->isMega);
        if (bigRoof && rng_chance(&r, 0.72f)) {
            f32 sw = nf_minf(rng_range(&r, 280.0f, 540.0f), bd->w - 24.0f);
            f32 sh = rng_range(&r, 96.0f, 150.0f);
            f32 sx = bd->x + 12.0f + (bd->w - 24.0f - sw) * rng_f32(&r);
            f32 fsn = bb_kind_fs(BB_ROOFTOP, sw, sh);
            // budget: one line, or two wrapped lines side by side
            const AdLine *ad = ad_for_px(&r, corp, (sw - 16.0f) * 1.72f, fsn,
                                         AD_LINES, AD_COUNT);
            add_bb(b, (i16)i, sx, bd->y - sh - 56.0f, sw, sh, BB_ROOFTOP,
                   (u8)corp, (u32)rng_next(&r), ad->text);
        } else if (!bigRoof && bd->h >= 620.0f && rng_chance(&r, 0.45f)) {
            f32 sw = nf_minf(rng_range(&r, 190.0f, 320.0f), bd->w - 24.0f);
            f32 sh = rng_range(&r, 76.0f, 112.0f);
            f32 sx = bd->x + 12.0f + (bd->w - 24.0f - sw) * rng_f32(&r);
            f32 fsn = bb_kind_fs(BB_ROOFTOP, sw, sh);
            const AdLine *ad = ad_for_px(&r, corp, (sw - 14.0f) * 1.72f, fsn,
                                         AD_LINES, AD_COUNT);
            add_bb(b, (i16)i, sx, bd->y - sh - 44.0f, sw, sh, BB_ROOFTOP,
                   (u8)corp, (u32)rng_next(&r), ad->text);
        }

        // --- LED walls / commercials on wide facades (slot-allocated)
        if (bd->w >= 220.0f && rng_chance(&r, 0.90f) && fs.bh >= 108.0f) {
            f32 ww = nf_minf(bd->w - 76.0f, rng_range(&r, 220.0f, 560.0f));
            f32 wh = rng_range(&r, 100.0f, 150.0f);
            if (wh > fs.bh - 16.0f) wh = fs.bh - 16.0f;   // fit the band
            f32 wx = fs.bx + (fs.bw - ww) * rng_range(&r, 0.0f, 0.35f);
            // street-adjacent placement by ABSOLUTE y: this primary wall is
            // ALWAYS fully on screen at the default framing in both 720p and
            // 1080p (wall2 provides the higher-up variety)
            f32 wBottom = rng_range(&r, NF_SIGN_FACADE_BOTTOM - 22.0f,
                                    NF_SIGN_FACADE_BOTTOM - 2.0f);
            f32 wy = wBottom - wh;
            if (wy < fs.by + 8.0f) wy = fs.by + 8.0f;
            static const BillboardKind WALL_KINDS[6] = {
                BB_LED, BB_LED, BB_PRICE, BB_STARS, BB_MORPH, BB_GLITCH,
            };
            BillboardKind k = WALL_KINDS[rng_u32(&r, 0, 5)];
            f32 fsn = bb_kind_fs(k, ww, wh);
            const AdLine *ad = (k == BB_LED)
                ? ad_for_px(&r, corp, 600.0f, 40.0f, AD_LINES, AD_COUNT)
                : ad_for_px(&r, corp, ww - 24.0f, fsn, AD_LINES, AD_COUNT);
            if (slots_try(&fs, wx, wy, ww, wh))
                add_bb(b, (i16)i, wx, wy, ww, wh, k, (u8)corp,
                       (u32)rng_next(&r), ad->text);
        }
        if (bd->w >= 380.0f && rng_chance(&r, 0.60f)) {   // second wall
            f32 ww = nf_minf(bd->w - 76.0f, rng_range(&r, 200.0f, 420.0f));
            f32 wh = rng_range(&r, 90.0f, 180.0f);
            f32 wx = fs.bx + (fs.bw - ww) * rng_range(&r, 0.45f, 0.9f);
            f32 wy = fs.by + 8.0f + (fs.bh - wh - 16.0f) * rng_range(&r, 0.6f, 1.0f);
            BillboardKind k = rng_chance(&r, 0.5f) ? BB_LED : BB_BROKEN;
            f32 fsn = bb_kind_fs(k, ww, wh);
            const AdLine *ad = (k == BB_LED)
                ? ad_for_px(&r, corp, 600.0f, 40.0f, AD_LINES, AD_COUNT)
                : ad_for_px(&r, corp, ww - 20.0f, fsn, AD_LINES, AD_COUNT);
            if (slots_try(&fs, wx, wy, ww, wh))
                add_bb(b, (i16)i, wx, wy, ww, wh, k, (u8)corp,
                       (u32)rng_next(&r), ad->text);
        }

        // --- vertical neon banner on a facade edge (stacked letters)
        if (bd->w >= 190.0f && rng_chance(&r, 0.60f)) {
            f32 bw = rng_range(&r, 44.0f, 68.0f);
            f32 bh = rng_range(&r, 170.0f, 340.0f);
            f32 fsn = bb_kind_fs(BB_BANNER, bw, bh);
            int maxChars = (int)((bh - 12.0f) / (fsn * 1.12f));
            const AdLine *ad = NULL;
            for (int tries = 0; tries < 10 && !ad; tries++) {
                const AdLine *cand = &SHORT_LINES[rng_u32(&r, 0, (u32)SHORT_COUNT - 1)];
                if ((int)strlen(cand->text) <= maxChars) ad = cand;
            }
            if (ad) {
                bool left = rng_chance(&r, 0.5f);
                f32 bx = left ? fs.bx + 4.0f
                              : fs.bx + fs.bw - bw - 4.0f;
                f32 by = fs.by + (fs.bh - bh) * rng_range(&r, 0.55f, 0.92f);
                if (slots_try(&fs, bx, by, bw, bh))
                    add_bb(b, (i16)i, bx, by, bw, bh, BB_BANNER, (u8)corp,
                           (u32)rng_next(&r), ad->text);
            }
        }

        // --- floating holo ad in front of the facade (framed panel)
        if (rng_chance(&r, 0.30f)) {
            f32 hw = rng_range(&r, 130.0f, 200.0f);
            f32 hh = rng_range(&r, 92.0f, 140.0f);
            f32 fsn = bb_kind_fs(BB_HOLO, hw, hh);
            const AdLine *ad = ad_for_px(&r, corp, hw - 20.0f, fsn,
                                        SHORT_LINES, SHORT_COUNT);
            f32 hx = fs.bx + (fs.bw - hw) * rng_f32(&r);
            f32 hy = fs.by + (fs.bh - hh) * rng_range(&r, 0.45f, 0.9f);
            if (slots_try(&fs, hx, hy, hw, hh))
                add_bb(b, (i16)i, hx, hy, hw, hh, BB_HOLO, (u8)corp,
                       (u32)rng_next(&r), ad->text);
        }

        // --- the two huge news screens on megatowers (different corps)
        if (bd->isMega && (b->newsA < 0 || b->newsB < 0)) {
            int thisCorp = w->districts[bd->district].corpIndex;
            int other = -1;
            if (b->newsA >= 0)
                other = w->districts[w->buildings[b->items[b->newsA].buildingIdx].district].corpIndex;
            if (thisCorp != other) {
                f32 nw = nf_minf(bd->w * 0.8f, 420.0f);
                f32 nx = bd->x + (bd->w - nw) * 0.5f;
                f32 ny = bd->y + bd->h * 0.30f;
                if (slots_try(&fs, nx, ny, nw, 92.0f)) {
                    add_bb(b, (i16)i, nx, ny, nw, 92.0f, BB_NEWS,
                           (u8)thisCorp, (u32)rng_next(&r), NULL);
                    if (b->newsA < 0) b->newsA = b->count - 1;
                    else b->newsB = b->count - 1;
                }
            }
        }

        // --- awning strip signs: neon strips at awning height, a second
        // street-level row on the same facades (own vertical band)
        if (bd->w >= 195.0f && rng_chance(&r, 0.75f)) {
            f32 inset = 26.0f, avail = bd->w - 2.0f * inset;
            f32 sh = rng_range(&r, 30.0f, 42.0f);
            f32 sw = rng_range(&r, 150.0f, nf_minf(avail, 320.0f));
            f32 ax = bd->x + inset + (avail - sw) * rng_f32(&r);
            f32 ay = rng_range(&r, NF_SIGN_AWNING_TOP, NF_SIGN_AWNING_BOT - sh);
            f32 fsn = bb_kind_fs(BB_STREET, sw, sh);
            const AdLine *ad = ad_for_px(&r, corp, sw - 12.0f, fsn,
                                         AD_LINES, AD_COUNT);
            add_bb(b, (i16)i, ax, ay, sw, sh, BB_STREET, (u8)corp,
                   (u32)rng_next(&r), ad->text);
        }

        // --- street-level neon shop signs: fixed band at storefront height,
        // placed straight on the facade (never through the facade allocator,
        // whose usable rect is empty on short buildings). Wide facades get a
        // second sign in the space right of the first.
        if (bd->w >= 195.0f) {
            f32 inset = 26.0f, avail = bd->w - 2.0f * inset;
            f32 sh = rng_range(&r, 38.0f, 50.0f);
            f32 sy = rng_range(&r, NF_SIGN_STREET_TOP,
                               NF_SIGN_STREET_BOT - sh);
            f32 sw1 = rng_range(&r, 150.0f, nf_minf(avail, 340.0f));
            f32 sx1 = bd->x + inset + (avail - sw1) * rng_f32(&r);
            f32 fsn = bb_kind_fs(BB_STREET, sw1, sh);
            const AdLine *ad = ad_for_px(&r, corp, sw1 - 12.0f, fsn,
                                         AD_LINES, AD_COUNT);
            add_bb(b, (i16)i, sx1, sy, sw1, sh, BB_STREET, (u8)corp,
                   (u32)rng_next(&r), ad->text);
            if (bd->w >= 440.0f && rng_chance(&r, 0.85f)) {
                f32 sw2 = rng_range(&r, 150.0f, 210.0f);
                f32 room = bd->x + bd->w - inset - (sx1 + sw1 + 24.0f);
                if (room >= sw2) {
                    f32 sx2 = sx1 + sw1 + 24.0f + (room - sw2) * rng_f32(&r);
                    f32 fsn2 = bb_kind_fs(BB_STREET, sw2, sh);
                    const AdLine *ad2 = ad_for_px(&r, corp, sw2 - 12.0f, fsn2,
                                                  AD_LINES, AD_COUNT);
                    add_bb(b, (i16)i, sx2, sy, sw2, sh, BB_STREET, (u8)corp,
                           (u32)rng_next(&r), ad2->text);
                }
            }
        }
    }

    // --- lamp flags: short neon banners on street-lamp poles, fixed band
    // above the shop-sign band (they cover plazas and road landing pads)
    for (i32 l = -1; l < (i32)(NF_WORLD_W / 300.0f) + 1; l++) {
        f32 lx = l * 300.0f + 90.0f;
        u32 hsh = nf_hash_u32((u32)l * 2654435761u + 7u);
        int corp = world_district_at(w, lx);
        f32 fw = 46.0f + (hsh & 15);
        f32 fsn = bb_kind_fs(BB_LAMP, fw, 100.0f);
        // pick a 3-4 letter word, then size the flag to the letter stack
        const AdLine *ad = NULL;
        for (int tries = 0; tries < 12 && !ad; tries++) {
            const AdLine *cand = &FLAG_LINES[rng_u32(&r, 0, (u32)FLAG_COUNT - 1)];
            f32 cell = fsn * 1.12f;
            if (cell * strlen(cand->text) + 14.0f <= NF_SIGN_LAMP_BOT - NF_SIGN_LAMP_TOP)
                ad = cand;
        }
        if (!ad) ad = &FLAG_LINES[0];
        int n = (int)strlen(ad->text);
        f32 fh = nf_clampf(fsn * 1.12f * n + 14.0f, 70.0f, 126.0f);
        f32 fy = rng_range(&r, NF_SIGN_LAMP_TOP, NF_SIGN_LAMP_BOT - fh);
        add_bb(b, -1, lx + 12.0f, fy, fw, fh, BB_LAMP, (u8)corp,
               hsh ^ (u32)rng_next(&r), ad->text);
    }

    // --- sidewalk poster panels: standing poster boards between lamp
    // pairs (own x-slot, same vertical band as the lamp flags, so no ad can
    // ever overlap) — they cover plazas and road landing pads
    for (i32 l = -1; l < (i32)(NF_WORLD_W / 300.0f) + 1; l++) {
        u32 hsh = nf_hash_u32((u32)l * 40503u + 991u);
        if ((hsh & 3) != 1) continue;   // every third gap between lamps
        int corp = world_district_at(w, l * 300.0f + 240.0f);
        f32 pw = 46.0f + (hsh & 15);
        f32 fsn = bb_kind_fs(BB_LAMP, pw, 100.0f);
        const AdLine *ad = NULL;
        for (int tries = 0; tries < 12 && !ad; tries++) {
            const AdLine *cand = &FLAG_LINES[rng_u32(&r, 0, (u32)FLAG_COUNT - 1)];
            f32 cell = fsn * 1.12f;
            if (cell * strlen(cand->text) + 16.0f <= NF_SIGN_LAMP_BOT - NF_SIGN_LAMP_TOP)
                ad = cand;
        }
        if (!ad) ad = &FLAG_LINES[0];
        int n = (int)strlen(ad->text);
        f32 ph = nf_clampf(fsn * 1.12f * n + 16.0f, 80.0f, 124.0f);
        f32 py = rng_range(&r, NF_SIGN_LAMP_TOP, NF_SIGN_LAMP_BOT - ph);
        add_bb(b, -1, l * 300.0f + 240.0f, py, pw, ph, BB_LAMP,
               (u8)corp, hsh ^ (u32)rng_next(&r), ad->text);
    }

    // keep the array x-sorted for binary-search culling
    qsort(b->items, (size_t)b->count, sizeof(Billboard), bb_xcmp);

    // --- blimps crossing the sky
    b->blimpCount = 3;
    for (int k = 0; k < b->blimpCount; k++) {
        Blimp *bl = &b->blimps[k];
        bl->x = rng_range(&r, 0.0f, NF_WORLD_W);
        bl->y = rng_range(&r, 4800.0f, 4940.0f);   // visible sky band
        bl->speed = rng_range(&r, 18.0f, 44.0f) * (rng_chance(&r, 0.5f) ? 1 : -1);
        bl->corp = (u8)rng_u32(&r, 0, (u32)NF_CORP_COUNT - 1);
        bl->seed = (u32)rng_next(&r);
        snprintf(bl->text, sizeof(bl->text), "%s",
                ad_for_px(&r, 8, 600.0f, 40.0f, AD_LINES, AD_COUNT)->text);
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
static void bb_glow(f32 cx, f32 cy, f32 r, Color c, f32 a) {
    if (a < 0.02f) return;
    DrawCircle((int)cx, (int)cy, r, nf_fade(c, (u8)(a * 255)));
}

// Draw one text line centered in a rect (the caller has already shrunk fs).
static void ad_line_centered(const char *text, f32 sx, f32 sy, f32 sw, f32 sh,
                             f32 fs, Color c) {
    f32 w = nf_text_size(text, fs).x;
    nf_text_ex(text, (Vector2){ sx + (sw - w) * 0.5f, sy + (sh - fs) * 0.5f },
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

    for (int i = lo; i < b->count; i++) {
        Billboard *bb = &b->items[i];
        if (bb->x > x1) break;

        BbAdInfo info;
        if (!bb_ad_info(bb, cam, screenW, screenH, &info)) continue;

        // fade rule: hide ads clipped by HUD panels or the screen edge
        f32 hidden = bb_hud_hidden_fraction(info.screen, hudPanels, hudPanelCount);
        f32 outside = bb_edge_outside_fraction(info.screen, screenW, screenH);
        f32 target = (hidden > BB_HUD_HIDE_LIMIT || outside > BB_EDGE_LIMIT)
                     ? 0.0f : 1.0f;
        bb->fade += (target - bb->fade) * nf_minf(1.0f, dt * 9.0f);
        if (bb->fade < 0.04f) continue;

        f32 sx = info.screen.x, sy = info.screen.y;
        f32 sw = info.screen.width, sh = info.screen.height;
        f32 fade = bb->fade;
        f32 z = cam->zoom;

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
        BbTextLayout t;
        bb_text_layout(bb, sw, sh, &t);
        if (t.fs >= 16.0f) nf_stats_add(NF_ST_ADS16, 1);

        // panel + border for EVERY kind (the holo uses a translucent field)
        if (bb->kind == BB_HOLO) {
            f32 bob = sinf(time * 1.2f + (bb->seed & 31)) * 4.0f * z;
            sy += bob;
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1,
                          nf_fade((Color){ 90, 200, 255, 255 }, (u8)(34 * fade)));
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1,
                               nf_fade(frame, 190));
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

        switch (bb->kind) {
        case BB_LED:
        case BB_NEWS: {
            if (env->glowOn)
                bb_glow(sx + sw * 0.5f, sy + sh * 0.5f, (sw + sh) * 0.4f,
                        corp->primary, 0.10f * light);
            const char *text = (bb->kind == BB_NEWS) ? b->headline : bb->text;
            f32 fs = t.fs;
            f32 tw = nf_text_size(text, fs).x;
            f32 speed = (bb->kind == BB_NEWS) ? 64.0f : 42.0f;
            f32 off = fmodf(time * speed, tw + sw * 1.25f);
            int cx = (int)sx + 1, cy = (int)sy + 1;
            int cw = (int)sw - 1, ch = (int)sh - 1;
            if (cw > 2 && ch > 2) {
                BeginScissorMode(cx, cy, cw, ch);
                f32 startX = sx + sw - off;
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
            f32 logoSize = sh * 0.3f;
            corps_draw_logo(bb->corp, sx + sw * 0.5f, sy + sh * 0.26f,
                            logoSize, txt, light);
            ad_line_centered(bb->text, sx + 10, sy + sh * 0.42f, sw - 20,
                             sh * 0.3f, fs, txt);
            // price countdown: 9999.99 -> real price, loops
            f32 cycle = fmodf(time * 0.55f + (bb->seed % 97) * 0.2f, 6.0f);
            int price = 9999 - (int)(cycle / 6.0f * 9500);
            Color priceCol = nf_fade((Color){ 255, 220, 80, 255 },
                                     (u8)(235 * light));
            if (cycle < 5.4f) {
                char pr[32];
                snprintf(pr, sizeof(pr), "%d CR", price);
                ad_line_centered(pr, sx + 10, sy + sh * 0.66f, sw - 20,
                                 sh * 0.28f, nf_clampf(sh * 0.26f, 22.0f, 46.0f),
                                 priceCol);
            } else {
                ad_line_centered("BUY NOW", sx + 10, sy + sh * 0.66f, sw - 20,
                                 sh * 0.28f, nf_clampf(sh * 0.24f, 20.0f, 42.0f),
                                 txt);
            }
            break;
        }
        case BB_STARS: {
            f32 fs = t.fs;
            f32 pad = bb_kind_pad(BB_STARS);
            f32 th = sh * 0.34f;
            f32 ty = sy + 6.0f;
            // (re)center the wrapped text like ad_line_centered with 2 lines
            f32 w1 = nf_text_size(t.l1, fs).x;
            if (t.twoLines) {
                f32 w2 = nf_text_size(t.l2, fs).x;
                nf_text_ex(t.l1, (Vector2){ sx + pad + (sw - 2 * pad - w1) * 0.5f,
                                            ty + th * 0.5f - fs * 0.96f }, fs, txt, fs * 0.06f);
                nf_text_ex(t.l2, (Vector2){ sx + pad + (sw - 2 * pad - w2) * 0.5f,
                                            ty + th * 0.5f + fs * 0.14f }, fs, txt, fs * 0.06f);
            } else {
                nf_text_ex(t.l1, (Vector2){ sx + pad + (sw - 2 * pad - w1) * 0.5f,
                                            ty + (th - fs) * 0.5f }, fs, txt, fs * 0.06f);
            }
            // bouncing "product icon"
            f32 bounce = fabsf(sinf(time * 2.6f + (bb->seed % 71)));
            f32 byy = sy + sh * 0.62f + (1.0f - bounce) * sh * 0.16f;
            corps_draw_logo(bb->corp, sx + sw * 0.5f, byy, sh * 0.16f, txt, light);
            draw_stars(sx + sw * 0.5f - 2.9f * sh * 0.075f, sy + sh * 0.9f,
                       sh * 0.075f, 3.6f + (bb->seed % 13) * 0.1f, txt);
            break;
        }
        case BB_MORPH: {
            f32 fs = t.fs;
            f32 pad = bb_kind_pad(BB_MORPH);
            f32 tm = fmodf(time * 0.5f + (bb->seed % 37) * 0.3f, 3.0f);
            if (tm < 1.3f) {
                corps_draw_logo(bb->corp, sx + sw * 0.5f, sy + sh * 0.34f,
                                sh * 0.3f, txt, light);
            } else if (tm < 2.0f) {
                f32 w1 = nf_text_size(t.l1, fs).x;
                nf_text_ex(t.l1, (Vector2){ sx + pad + (sw - 2 * pad - w1) * 0.5f,
                                            sy + 6 + (sh * 0.56f - fs) * 0.5f },
                           fs, txt, fs * 0.06f);
            } else {
                ad_line_centered(corp->name, sx + pad, sy + 6,
                                 sw - 2 * pad, sh * 0.56f, fs, txt);
            }
            break;
        }
        case BB_GLITCH: {
            f32 fs = t.fs;
            int slices = 4;
            for (int s = 0; s < slices; s++) {
                u32 hsh = nf_hash_u32(bb->seed + (u32)s * 131 + (u32)(time * 9.0f));
                f32 jx = ((hsh & 15) - 8) * 0.9f * z;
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
        case BB_BROKEN: {
            f32 fs = t.fs;
            f32 px = sx + sw * 0.5f - nf_text_size(bb->text, fs).x * 0.5f;
            int slen = (int)strlen(bb->text);
            for (int c = 0; c < slen; c++) {
                char ch[2] = { bb->text[c], 0 };
                f32 cw = nf_text_size(ch, fs).x;
                u32 hsh = nf_hash_u32(bb->seed + (u32)c * 31) ^ (u32)(time * 3.7f);
                bool dead = (hsh & 7) == 0 || ((hsh & 3) == 1 && ((hsh >> 8) & 15) < 3);
                if (!dead)
                    nf_text_ex(ch, (Vector2){ px, sy + (sh - fs) * 0.5f }, fs, txt, 1.0f);
                px += cw;
            }
            break;
        }
        case BB_BANNER: {
            // vertical neon banner: stacked letters running down the strip
            f32 fs = t.fs;
            int n = (int)strlen(bb->text);
            f32 cell = fs * 1.12f;
            f32 startY = sy + (sh - cell * n) * 0.5f;
            for (int c = 0; c < n; c++) {
                if (startY + c * cell + cell < sy || startY + c * cell > sy + sh) continue;
                char ch[2] = { bb->text[c], 0 };
                if (ch[0] == ' ') continue;
                u32 hsh = nf_hash_u32(bb->seed + (u32)c * 17);
                f32 flick = 0.72f + 0.28f * sinf(time * 3.0f + (hsh & 31));
                nf_text_ex(ch, (Vector2){ sx + (sw - fs) * 0.5f, startY + c * cell },
                           fs, nf_fade(corp->logo, (u8)(235 * light * flick)),
                           fs * 0.06f);
            }
            break;
        }
        case BB_STREET: {
            // small neon shop sign, letters traced with a soft glow tube
            if (env->glowOn)
                bb_glow(sx + sw * 0.5f, sy + sh * 0.5f, (sw + sh) * 0.32f,
                        corp->primary, 0.14f * light);
            f32 fs = t.fs;
            f32 flick = 0.86f + 0.14f * sinf(time * 11.0f + (bb->seed % 53));
            if (((bb->seed >> 7) & 7) == 0)   // some signs misfire
                flick *= (fmodf(time * 1.3f, 1.0f) < 0.16f) ? 0.25f : 1.0f;
            ad_line_centered(bb->text, sx + 6, sy + 3, sw - 12, sh - 6, fs,
                             nf_fade(corp->logo, (u8)(235 * light * flick)));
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
            if (env->glowOn)
                bb_glow(sx + sw * 0.5f, sy + sh * 0.5f, (sw + sh) * 0.36f,
                        corp->primary, 0.13f * light);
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
                                 fs, txt);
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
            // small neon flag hanging from the street lamp arm
            DrawLine((int)(sx - 8 * z), (int)(sy + 2 * z),
                     (int)(sx + 4 * z), (int)sy, (Color){ 40, 44, 56, 255 });
            f32 fs = t.fs;
            f32 flick = 0.85f + 0.15f * sinf(time * 9.0f + (bb->seed % 47));
            int n = (int)strlen(bb->text);
            f32 cell = fs * 1.12f;
            f32 startY = sy + (sh - cell * n) * 0.5f;
            for (int c = 0; c < n; c++) {
                if (startY + c * cell + cell < sy || startY + c * cell > sy + sh) continue;
                char ch[2] = { bb->text[c], 0 };
                if (ch[0] == ' ') continue;
                nf_text_ex(ch, (Vector2){ sx + (sw - fs * 0.9f) * 0.5f,
                                          startY + c * cell },
                           fs, nf_fade(corp->logo, (u8)(235 * light * flick)),
                           fs * 0.05f);
            }
            break;
        }
        case BB_HOLO: {
            // floating hologram: translucent framed panel + logo + text
            f32 cx = sx + sw * 0.5f;
            f32 cy = sy + sh * 0.5f;
            if (env->glowOn)
                bb_glow(cx, cy, (sw + sh) * 0.35f, corp->primary, 0.12f * light);
            corps_draw_logo(bb->corp, cx, sy + sh * 0.32f, sh * 0.22f,
                            nf_fade(corp->logo, (u8)(210 * light)), light);
            f32 fs = t.fs;
            ad_line_centered(bb->text, sx + 8, sy + sh * 0.48f, sw - 16,
                             sh * 0.44f, fs,
                             nf_fade(corp->logo, (u8)(190 * light)));
            break;
        }
        default:
            break;
        }
    }
}

// ---------------------------------------------------------------------------
// Ad blimps: dark hulls with a bright LED band, drifting through the sky.
void blimps_draw(const Billboards *b, const CameraState *cam,
                 int screenW, int screenH, f32 time, const Env *env) {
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

// ---------------------------------------------------------------------------
// billboards.c — the advertising layer: LED walls, rooftop mega-signs,
// vertical banners, street-level neon shop signs, floating holo-ads and
// ad blimps. Ads are BIG and readable at zoom 1.0 (text >= 18 world px) and
// dense: every building carries something, towers carry rooftop signs that
// poke above the skyline, so any view along the main street shows many ads.
//
// All copy is original, fictional and satirical; each corporation keeps its
// own voice. The rivalry lives in text and colors only.
// ---------------------------------------------------------------------------
#include "billboards.h"
#include "environment.h"
#include "font.h"
#include "stats.h"

#include "raylib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Ad copy. Each line belongs to one corporation's voice (index by CORP_*).
// Short lines go to street signs / banners, long ones to LED walls.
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

static const AdLine *ad_for(Rng *r, int corp, int maxLen) {
    // pick a random line in the corp's voice (or city-wide), retrying until
    // it fits the width budget
    for (int tries = 0; tries < 12; tries++) {
        const AdLine *a = &AD_LINES[rng_u32(r, 0, (u32)AD_COUNT - 1)];
        if (corp >= 8 || (int)a->corp == corp || tries >= 8) {
            if ((int)strlen(a->text) <= maxLen) return a;
        }
    }
    return &AD_LINES[rng_u32(r, 0, (u32)AD_COUNT - 1)];
}

// ---------------------------------------------------------------------------
// Generation: every building gets ads. Deterministic per seed.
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
    if (text) snprintf(bb->text, sizeof(bb->text), "%s", text);
}

static int bb_xcmp(const void *a, const void *b) {
    const Billboard *ba = a, *bb = b;
    return (ba->x < bb->x) ? -1 : (ba->x > bb->x) ? 1 : 0;
}

Billboards *billboards_create(World *w, u64 seed) {
    Billboards *b = calloc(1, sizeof(Billboards));
    if (!b) return NULL;
    rng_seed(&b->rng, seed ^ 0xB111B00B5A11ULL);
    b->newsA = b->newsB = -1;
    snprintf(b->headline, sizeof(b->headline), "NEONFALL LIVE // ");

    b->cap = w->buildingCount * 5 + 256;
    b->items = malloc(sizeof(Billboard) * (size_t)b->cap);
    if (!b->items) { free(b); return NULL; }

    Rng r;
    rng_seed(&r, seed ^ 0xFACEADE5ULL);

    for (int i = 0; i < w->buildingCount; i++) {
        Building *bd = &w->buildings[i];
        int corp = w->districts[bd->district].corpIndex;

        // --- rooftop mega sign: pokes above the skyline, so ads are
        // visible from anywhere along the street
        if ((bd->h >= 900.0f || bd->isMega) && rng_chance(&r, 0.72f)) {
            f32 sw = rng_range(&r, 280.0f, 540.0f);
            f32 sh = rng_range(&r, 96.0f, 150.0f);
            f32 sx = bd->x + (bd->w - sw) * rng_f32(&r);
            add_bb(b, (i16)i, sx, bd->y - sh - 56.0f, sw, sh, BB_ROOFTOP,
                   (u8)corp, (u32)rng_next(&r),
                   ad_for(&r, corp, 22)->text);
        }

        // --- LED walls / commercials on wide facades
        if (bd->w >= 220.0f && rng_chance(&r, 0.90f)) {
            f32 ww = nf_minf(bd->w * 0.76f, rng_range(&r, 220.0f, 560.0f));
            f32 wh = rng_range(&r, 100.0f, 290.0f);
            f32 wx = bd->x + (bd->w - ww) * rng_range(&r, 0.1f, 0.3f);
            f32 wy = bd->y + bd->h * rng_range(&r, 0.16f, 0.46f) - wh * 0.5f;
            static const BillboardKind WALL_KINDS[6] = {
                BB_LED, BB_LED, BB_PRICE, BB_STARS, BB_MORPH, BB_GLITCH,
            };
            BillboardKind k = WALL_KINDS[rng_u32(&r, 0, 5)];
            add_bb(b, (i16)i, wx, wy, ww, wh, k, (u8)corp,
                   (u32)rng_next(&r), ad_for(&r, corp, 34)->text);
        }
        if (bd->w >= 380.0f && rng_chance(&r, 0.60f)) {   // second wall
            f32 ww = nf_minf(bd->w * 0.6f, rng_range(&r, 200.0f, 420.0f));
            f32 wh = rng_range(&r, 90.0f, 200.0f);
            f32 wx = bd->x + (bd->w - ww) * rng_range(&r, 0.4f, 0.7f);
            f32 wy = bd->y + bd->h * rng_range(&r, 0.5f, 0.78f) - wh * 0.5f;
            BillboardKind k = rng_chance(&r, 0.5f) ? BB_LED : BB_BROKEN;
            add_bb(b, (i16)i, wx, wy, ww, wh, k, (u8)corp,
                   (u32)rng_next(&r), ad_for(&r, corp, 34)->text);
        }

        // --- vertical neon banner on a facade edge
        if (bd->w >= 170.0f && rng_chance(&r, 0.60f)) {
            f32 bw = rng_range(&r, 44.0f, 68.0f);
            f32 bh = rng_range(&r, 170.0f, 340.0f);
            bool left = rng_chance(&r, 0.5f);
            f32 bx = left ? bd->x + 6.0f : bd->x + bd->w - bw - 6.0f;
            f32 by = bd->y + bd->h * rng_range(&r, 0.16f, 0.3f);
            add_bb(b, (i16)i, bx, by, bw, bh, BB_BANNER, (u8)corp,
                   (u32)rng_next(&r), ad_for(&r, corp, 12)->text);
        }

        // --- street-level neon shop sign: small but zoom-1 readable
        if (rng_chance(&r, 0.85f)) {
            f32 sw = rng_range(&r, 90.0f, bd->w * 0.7f);
            f32 sh = rng_range(&r, 34.0f, 48.0f);
            f32 sx = bd->x + (bd->w - sw) * rng_f32(&r);
            f32 sy = NF_Y_STREET - sh - rng_range(&r, 96.0f, 190.0f);
            add_bb(b, (i16)i, sx, sy, sw, sh, BB_STREET, (u8)corp,
                   (u32)rng_next(&r), ad_for(&r, corp, 13)->text);
        }

        // --- floating holo ad in front of some facades
        if (rng_chance(&r, 0.22f)) {
            f32 hr = rng_range(&r, 42.0f, 92.0f);
            add_bb(b, (i16)i, bd->x + bd->w * 0.5f - hr,
                   bd->y + bd->h * rng_range(&r, 0.3f, 0.6f),
                   hr * 2.0f, hr * 2.0f, BB_HOLO, (u8)corp,
                   (u32)rng_next(&r), ad_for(&r, corp, 18)->text);
        }

        // --- the two huge news screens on megatowers (different corps)
        if (bd->isMega && (b->newsA < 0 || b->newsB < 0)) {
            int thisCorp = w->districts[bd->district].corpIndex;
            int other = -1;
            if (b->newsA >= 0)
                other = w->districts[w->buildings[b->items[b->newsA].buildingIdx].district].corpIndex;
            if (thisCorp != other) {
                f32 nw = nf_minf(bd->w * 0.8f, 420.0f);
                add_bb(b, (i16)i, bd->x + (bd->w - nw) * 0.5f,
                       bd->y + bd->h * 0.34f, nw, 92.0f, BB_NEWS,
                       (u8)thisCorp, (u32)rng_next(&r), NULL);
                if (b->newsA < 0) b->newsA = b->count - 1;
                else b->newsB = b->count - 1;
            }
        }
    }

    // --- lamp-post flag ads: one on every third street lamp, so every
    // stretch of the main street carries ads even across plazas and road
    // landing pads
    for (i32 l = -1; l < (i32)(NF_WORLD_W / 300.0f) + 1; l++) {
        f32 lx = l * 300.0f + 90.0f;
        u32 hsh = nf_hash_u32((u32)l * 2654435761u + 7u);
        if ((hsh & 1) != 0) continue;   // every other lamp
        int corp = world_district_at(w, lx);
        f32 fw = 46.0f + (hsh & 15);
        f32 fh = 88.0f + ((hsh >> 4) & 31);
        add_bb(b, -1, lx + 12.0f, NF_Y_STREET - 56.0f - fh, fw, fh, BB_LAMP,
               (u8)corp, hsh ^ (u32)rng_next(&r), ad_for(&r, corp, 9)->text);
    }

    // keep the array x-sorted for binary-search culling
    qsort(b->items, (size_t)b->count, sizeof(Billboard), bb_xcmp);

    // --- blimps crossing the sky
    b->blimpCount = 3;
    for (int k = 0; k < b->blimpCount; k++) {
        Blimp *bl = &b->blimps[k];
        bl->x = rng_range(&r, 0.0f, NF_WORLD_W);
        bl->y = rng_range(&r, 620.0f, 1250.0f);
        bl->speed = rng_range(&r, 18.0f, 44.0f) * (rng_chance(&r, 0.5f) ? 1 : -1);
        bl->corp = (u8)rng_u32(&r, 0, (u32)NF_CORP_COUNT - 1);
        bl->seed = (u32)rng_next(&r);
        snprintf(bl->text, sizeof(bl->text), "%s", ad_for(&r, 8, 30)->text);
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

// Draw one ad line centered in a rect at a font size, wrapping to at most
// two lines if it does not fit. Returns the used y advance.
static f32 ad_text_fit(const char *text, f32 sx, f32 sy, f32 sw, f32 sh,
                       f32 fs, Color c, f32 maxLines) {
    f32 total = nf_text_size(text, fs).x;
    if (total <= sw || maxLines < 2.0f) {
        f32 x = sx + (sw - total) * 0.5f;
        nf_text_ex(text, (Vector2){ x, sy + (sh - fs) * 0.5f }, fs, c, fs * 0.06f);
        return fs;
    }
    // split near the middle on a space, draw two lines
    int n = (int)strlen(text);
    int best = n / 2;
    for (int i = n / 2; i > 2; i--)
        if (text[i] == ' ') { best = i; break; }
    char l1[NF_STRING_MAX], l2[NF_STRING_MAX];
    snprintf(l1, sizeof(l1), "%.*s", best, text);
    snprintf(l2, sizeof(l2), "%s", text + best + (text[best] == ' ' ? 1 : 0));
    f32 w1 = nf_text_size(l1, fs).x, w2 = nf_text_size(l2, fs).x;
    nf_text_ex(l1, (Vector2){ sx + (sw - w1) * 0.5f, sy + sh * 0.5f - fs * 0.96f }, fs, c, fs * 0.06f);
    nf_text_ex(l2, (Vector2){ sx + (sw - w2) * 0.5f, sy + sh * 0.5f + fs * 0.14f }, fs, c, fs * 0.06f);
    return fs * 2.0f;
}

// stars row (for the BB_STARS "commercial")
static void draw_stars(f32 x, f32 y, f32 size, f32 rating, Color c) {
    for (int i = 0; i < 5; i++) {
        f32 px = x + i * size * 1.25f;
        bool full = rating >= i + 1;
        bool half = !full && rating > i + 0.25f;
        Color col = full ? c : nf_fade(c, 90);
        // five-point star as two triangles (cheap)
        f32 s = size * 0.5f;
        DrawTriangle((Vector2){ px + s, y - s }, (Vector2){ px - s * 0.6f, y + s * 0.8f },
                     (Vector2){ px + s * 0.6f, y + s * 0.8f }, col);
        DrawTriangle((Vector2){ px + s, y - s }, (Vector2){ px - s, y - s * 0.2f },
                     (Vector2){ px + s * 0.9f, y + s * 0.3f }, col);
        (void)half;
    }
}

// ---------------------------------------------------------------------------
void billboards_draw(const Billboards *b, const World *w, const CameraState *cam,
                     int screenW, int screenH, f32 time, const Env *env) {
    if (b->count <= 0) return;
    WorldRect vis = cam_visible_rect(cam, NF_PARALLAX_MAIN, screenW, screenH);
    f32 x0 = vis.x - 640.0f, x1 = vis.x + vis.w + 640.0f;   // wide ads (rooftops)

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
        if (sx + sw < -40.0f || sx > screenW + 40.0f ||
            sy + sh < -40.0f || sy > screenH + 40.0f) continue;

        nf_stats_add(NF_ST_BILLBOARDS, 1);
        const Corp *corp = corps_get(bb->corp);
        int di = bb->buildingIdx >= 0 ? w->buildings[bb->buildingIdx].district
                                     : world_district_at(w, bb->x);
        f32 dl = env->districtLight[di];
        f32 light = (0.55f + 0.45f * env->windows) * dl;   // screens self-lit
        Color frame = nf_fade(corp->primary, (u8)(220 * light));
        Color panel = nf_fade((Color){ 8, 9, 16, 255 }, 245);
        Color txt = nf_fade(corp->logo, (u8)(235 * light));

        switch (bb->kind) {
        case BB_LED:
        case BB_NEWS: {
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, panel);
            if (env->glowOn)
                bb_glow(sx + sw * 0.5f, sy + sh * 0.5f, (sw + sh) * 0.4f,
                        corp->primary, 0.10f * light);
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, frame);
            const char *text = (bb->kind == BB_NEWS) ? b->headline : bb->text;
            f32 fs = nf_clampf(sh * 0.42f, 19.0f, 52.0f);
            if (bb->kind == BB_NEWS) fs = nf_clampf(sh * 0.5f, 30.0f, 64.0f);
            if (fs >= 16.0f) nf_stats_add(NF_ST_ADS16, 1);
            f32 tw = nf_text_size(text, fs).x;
            f32 speed = (bb->kind == BB_NEWS) ? 64.0f : 42.0f;
            f32 off = fmodf(time * speed, tw + sw * 1.25f);
            int cx = (int)sx + 1, cy = (int)sy + 1;
            int cw = (int)sw - 1, ch = (int)sh - 1;
            if (cw > 2 && ch > 2) {
                BeginScissorMode(cx, cy, cw, ch);
                // the line starts scrolled in, slides left, then repeats
                f32 startX = sx + sw - off;
                nf_text_ex(text, (Vector2){ startX, sy + (sh - fs) * 0.5f },
                           fs, txt, fs * 0.06f);
                EndScissorMode();
                // scanlines
                for (f32 ly = sy + 3; ly < sy + sh - 2; ly += 3.0f)
                    DrawRectangle((int)sx + 1, (int)ly, (int)sw - 1, 1,
                                  nf_fade(BLACK, 70));
            }
            break;
        }
        case BB_PRICE: {
            // looping "commercial": logo, tagline, ticking-down price
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, panel);
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, frame);
            f32 fs = nf_clampf(sh * 0.2f, 19.0f, 34.0f);
            if (fs >= 16.0f) nf_stats_add(NF_ST_ADS16, 1);
            f32 logoSize = sh * 0.3f;
            corps_draw_logo(bb->corp, sx + sw * 0.5f, sy + sh * 0.26f,
                            logoSize, txt, light);
            ad_text_fit(bb->text, sx + 8, sy + sh * 0.42f, sw - 16, sh * 0.3f,
                        fs, txt, 1);
            // price countdown: 9999.99 -> real price, loops
            f32 cycle = fmodf(time * 0.55f + (bb->seed % 97) * 0.2f, 6.0f);
            int price = 9999 - (int)(cycle / 6.0f * 9500);
            if (cycle < 5.4f) {
                char pr[32];
                snprintf(pr, sizeof(pr), "%d CR", price);
                f32 pfs = nf_clampf(sh * 0.26f, 22.0f, 46.0f);
                f32 pw = nf_text_size(pr, pfs).x;
                nf_text_ex(pr, (Vector2){ sx + (sw - pw) * 0.5f, sy + sh * 0.66f },
                           pfs, nf_fade((Color){ 255, 220, 80, 255 }, (u8)(235 * light)),
                           pfs * 0.06f);
            } else {
                const char *go = "BUY NOW";
                f32 pfs = nf_clampf(sh * 0.24f, 20.0f, 42.0f);
                f32 pw = nf_text_size(go, pfs).x;
                nf_text_ex(go, (Vector2){ sx + (sw - pw) * 0.5f, sy + sh * 0.66f },
                           pfs, txt, pfs * 0.06f);
            }
            break;
        }
        case BB_STARS: {
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, panel);
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, frame);
            f32 fs = nf_clampf(sh * 0.2f, 19.0f, 34.0f);
            if (fs >= 16.0f) nf_stats_add(NF_ST_ADS16, 1);
            ad_text_fit(bb->text, sx + 8, sy + 6, sw - 16, sh * 0.34f, fs, txt, 2);
            // bouncing "product icon" (a corp-logo chip bouncing in a box)
            f32 bounce = fabsf(sinf(time * 2.6f + (bb->seed % 71)));
            f32 byy = sy + sh * 0.62f + (1.0f - bounce) * sh * 0.16f;
            corps_draw_logo(bb->corp, sx + sw * 0.5f, byy, sh * 0.16f, txt, light);
            draw_stars(sx + sw * 0.5f - 2.9f * sh * 0.075f, sy + sh * 0.9f,
                       sh * 0.075f, 3.6f + (bb->seed % 13) * 0.1f, txt);
            break;
        }
        case BB_MORPH: {
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, panel);
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, frame);
            f32 fs = nf_clampf(sh * 0.22f, 19.0f, 36.0f);
            if (fs >= 16.0f) nf_stats_add(NF_ST_ADS16, 1);
            f32 t = fmodf(time * 0.5f + (bb->seed % 37) * 0.3f, 3.0f);
            if (t < 1.3f) {
                corps_draw_logo(bb->corp, sx + sw * 0.5f, sy + sh * 0.34f,
                                sh * 0.3f, txt, light);
            } else if (t < 2.0f) {
                ad_text_fit(bb->text, sx + 8, sy + 6, sw - 16, sh * 0.56f, fs, txt, 2);
            } else {
                char buf[NF_STRING_MAX];
                snprintf(buf, sizeof(buf), "%s", corp->name);
                ad_text_fit(buf, sx + 8, sy + 6, sw - 16, sh * 0.56f, fs, txt, 1);
            }
            break;
        }
        case BB_GLITCH: {
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, panel);
            f32 fs = nf_clampf(sh * 0.34f, 19.0f, 44.0f);
            if (fs >= 16.0f) nf_stats_add(NF_ST_ADS16, 1);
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
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, frame);
            break;
        }
        case BB_BROKEN: {
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, panel);
            f32 fs = nf_clampf(sh * 0.36f, 19.0f, 46.0f);
            if (fs >= 16.0f) nf_stats_add(NF_ST_ADS16, 1);
            f32 totalW = nf_text_size(bb->text, fs).x;
            f32 px = sx + sw * 0.5f - totalW * 0.5f;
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
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1,
                               nf_fade(frame, 120));
            break;
        }
        case BB_BANNER: {
            // vertical neon banner: stacked letters running down the strip
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, panel);
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, frame);
            f32 fs = nf_clampf(sw * 0.64f, 18.0f, 40.0f);
            if (fs >= 16.0f) nf_stats_add(NF_ST_ADS16, 1);
            int n = (int)strlen(bb->text);
            f32 cell = fs * 1.12f;
            f32 startY = sy + (sh - cell * n) * 0.5f;
            for (int c = 0; c < n; c++) {
                if (startY + c * cell + cell < sy || startY + c * cell > sy + sh) continue;
                char ch[2] = { bb->text[c], 0 };
                if (ch[0] == ' ') continue;
                u32 hsh = nf_hash_u32(bb->seed + (u32)c * 17);
                // gentle flicker per letter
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
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, panel);
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1,
                               nf_fade(frame, 180));
            f32 fs = nf_clampf(sh * 0.52f, 18.0f, 30.0f);
            if (fs >= 16.0f) nf_stats_add(NF_ST_ADS16, 1);
            f32 flick = 0.86f + 0.14f * sinf(time * 11.0f + (bb->seed % 53));
            if (((bb->seed >> 7) & 7) == 0)   // some signs misfire
                flick *= (fmodf(time * 1.3f, 1.0f) < 0.16f) ? 0.25f : 1.0f;
            ad_text_fit(bb->text, sx + 4, sy + 2, sw - 8, sh - 4, fs,
                        nf_fade(corp->logo, (u8)(235 * light * flick)), 1);
            break;
        }
        case BB_ROOFTOP: {
            // sign standing on the roof: legs + big readable panel
            f32 legY = sy + sh;
            for (int l = 0; l < 2; l++) {
                f32 lx = sx + sw * (l ? 0.78f : 0.18f);
                DrawRectangle((int)(lx * 1.0f), (int)legY,
                             (int)(7 * z + 1.0f), (int)(56.0f * z + 1.0f),
                             (Color){ 34, 36, 46, 255 });
            }
            if (env->glowOn)
                bb_glow(sx + sw * 0.5f, sy + sh * 0.5f, (sw + sh) * 0.36f,
                        corp->primary, 0.13f * light);
            DrawRectangle((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, panel);
            DrawRectangleLines((int)sx, (int)sy, (int)sw + 1, (int)sh + 1, frame);
            f32 fs = nf_clampf(sh * 0.4f, 24.0f, 64.0f);
            if (fs >= 16.0f) nf_stats_add(NF_ST_ADS16, 1);
            ad_text_fit(bb->text, sx + 6, sy + 3, sw - 12, sh - 6, fs, txt, 2);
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
            DrawRectangle((int)sx, (int)sy, (int)(sw + 1), (int)(sh + 1), panel);
            DrawRectangleLines((int)sx, (int)sy, (int)(sw + 1), (int)(sh + 1),
                               nf_fade(frame, 170));
            f32 fs = nf_clampf(sw * 0.5f, 16.0f, 26.0f);
            if (fs >= 16.0f) nf_stats_add(NF_ST_ADS16, 1);
            f32 flick = 0.85f + 0.15f * sinf(time * 9.0f + (bb->seed % 47));
            // stacked letters, like the banners but smaller
            int n = (int)strlen(bb->text);
            f32 cell = fs * 1.06f;
            f32 startY = sy + (sh - cell * n) * 0.5f;
            for (int c = 0; c < n; c++) {
                if (startY + c * cell + cell < sy || startY + c * cell > sy + sh) continue;
                char ch[2] = { bb->text[c], 0 };
                if (ch[0] == ' ') continue;
                nf_text_ex(ch, (Vector2){ sx + (sw - fs * 0.7f) * 0.5f,
                                          startY + c * cell },
                           fs * 0.78f, nf_fade(corp->logo, (u8)(235 * light * flick)),
                           fs * 0.05f);
            }
            break;
        }
        case BB_HOLO: {
            // floating hologram: additive diamond + logo + text, bobbing
            f32 t = time * 1.2f + (bb->seed & 31);
            f32 cx = sx + sw * 0.5f;
            f32 cy = sy + sh * 0.5f + sinf(t) * 5.0f * z;
            f32 rr = sh * 0.5f;
            Color hc = nf_fade(corp->primary, (u8)(80 * light));
            Vector2 pts[4] = {
                { cx, cy - rr }, { cx + rr * 0.7f, cy },
                { cx, cy + rr }, { cx - rr * 0.7f, cy },
            };
            DrawTriangle(pts[0], pts[1], pts[2], hc);
            DrawTriangle(pts[0], pts[2], pts[3], hc);
            corps_draw_logo(bb->corp, cx, cy - rr * 0.2f, rr * 0.55f,
                            nf_fade(corp->logo, (u8)(210 * light)), light);
            f32 fs = nf_clampf(rr * 0.3f, 17.0f, 30.0f);
            f32 tw = nf_text_size(bb->text, fs).x;
            nf_text_ex(bb->text, (Vector2){ cx - tw * 0.5f, cy + rr * 0.34f },
                       fs, nf_fade(corp->logo, (u8)(190 * light)), fs * 0.06f);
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
        // cull in world space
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

        // hull (rounded via stacked rects — cheap and reads well)
        Color hull = { 16, 18, 30, 255 };
        DrawRectangle((int)(bx - len * 0.32f), (int)(by - hgt * 0.3f),
                      (int)(len * 0.64f), (int)(hgt * 0.6f), hull);
        DrawRectangle((int)(bx - len * 0.22f), (int)(by - hgt * 0.44f),
                      (int)(len * 0.44f), (int)(hgt * 0.88f), hull);
        DrawRectangle((int)(bx - len * 0.1f), (int)(by - hgt * 0.5f),
                      (int)(len * 0.2f), (int)(hgt), hull);
        // top highlight
        DrawRectangle((int)(bx - len * 0.22f), (int)(by - hgt * 0.44f),
                      (int)(len * 0.44f), (int)(hgt * 0.12f),
                      (Color){ 40, 44, 62, 255 });
        // tail fins
        DrawTriangle((Vector2){ bx - dir * len * 0.3f, by },
                     (Vector2){ bx - dir * len * 0.48f, by - hgt * 0.5f },
                     (Vector2){ bx - dir * len * 0.48f, by + hgt * 0.1f },
                     (Color){ 22, 24, 38, 255 });
        // gondola
        DrawRectangle((int)(bx - len * 0.06f), (int)(by + hgt * 0.5f),
                      (int)(len * 0.12f), (int)(hgt * 0.16f), hull);

        // LED ad band on the hull (scrolling text)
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

        // nav lights + a slow engine blink
        bool blink = fmodf(time * 1.1f + (bl->seed % 17) * 0.4f, 1.6f) < 0.6f;
        DrawRectangle((int)(bx - len * 0.32f), (int)by, 3, 3,
                      (Color){ 255, 70, 70, blink ? 235 : 90 });
        DrawRectangle((int)(bx + len * 0.32f) - 3, (int)by, 3, 3,
                      (Color){ 70, 255, 130, blink ? 235 : 90 });
        (void)env;
    }
}

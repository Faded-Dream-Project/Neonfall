// ---------------------------------------------------------------------------
// billboards.h — the advertising layer: LED walls, rooftop mega-signs,
// vertical word-stack banners, street-level neon shop signs, floating holo-ads,
// lamp logo tiles and ad blimps.
//
// v4 LAYOUT RULES (see --selftest-layout / --selftest-ads, enforced
// geometrically):
//   1. Ads never overlap each other, and never sit over the celestial body
//      (planet / moon): ads conflicting with it fade out (BB_SKY_HIDE_LIMIT).
//   2. Every ad has an opaque or semi-opaque backing panel with a neon border.
//   3. Every ad's text fits its own panel: lines are picked by PIXEL width at
//      generation, and shrink-to-fit at draw time is a safety net only —
//      text is NEVER cut off (no dropped-letter "broken" signs).
//   4. Every ad is a FULL message ("BRAND // tagline"); the only short texts
//      are logo tiles (BB_LAMP), price/countdown tiles (BB_PRICE) and the
//      ticker (BB_NEWS).
// ---------------------------------------------------------------------------
#ifndef NF_BILLBOARDS_H
#define NF_BILLBOARDS_H

#include "camera.h"
#include "world.h"

typedef enum {
    BB_LED = 0,      // big scrolling LED text wall
    BB_PRICE,        // "commercial": price countdown + logo
    BB_STARS,        // "commercial": bouncing icon + star rating
    BB_MORPH,        // "commercial": logo morph cycle
    BB_GLITCH,       // glitching (but complete) text slices
    BB_FLICKER,      // misfiring sign: whole-text flicker, never dropped
    BB_BANNER,       // vertical banner: complete slogan, one word per row
    BB_STREET,       // street-level neon shop sign (brand + tagline)
    BB_ROOFTOP,      // mega sign standing on the roofline
    BB_HOLO,         // floating hologram ad (translucent framed panel)
    BB_NEWS,         // huge in-world screen showing the ticker headline
    BB_LAMP,         // corp logo tile on a street-lamp pole (no text)
    BB_KIOSK,        // freestanding ad totem in plazas / landing pads
    BB_KIND_COUNT,
} BillboardKind;

typedef struct BbTextLayout {
    f32 fs;                          // effective font size (after shrink)
    f32 brandFs;                     // brand row/strip size (0 = no brand row);
                                     // --selftest-layout asserts >= 12 @ zoom 1
    bool fits;                       // text fit at the NATURAL size
    char l1[NF_STRING_MAX], l2[NF_STRING_MAX];  // rows (l2 empty = 1 row)
    bool twoLines;
    bool stacked;                    // one WORD per row (BB_BANNER)
} BbTextLayout;

// v8: EVERY ad is physically supported (owner rule). The anchor kind is
// recorded at generation and the draw path renders the support (brackets,
// bolts, shadow / roof legs / pole arm / emitter+beam / ground plinth).
typedef enum BbAnchor {
    BB_AN_WALL = 0,     // mounted on a building facade: brackets + bolts
                        // + soft shadow; the facade must be behind it
    BB_AN_ROOF = 1,     // rooftop frame: truss legs down to the roofline
    BB_AN_POLE = 2,     // hung from a street-lamp arm (banner/logo tiles)
    BB_AN_GROUND = 3,   // freestanding totem on a plinth at street level
    BB_AN_HOLO = 4,     // tethered holo-emitter bolted to the facade
} BbAnchor;

typedef struct Billboard {
    i16 buildingIdx;
    f32 x, y, w, h;                // world rect on the facade / above roof
    u8 kind;
    u8 corp;
    u32 seed;
    f32 fade;                      // draw-time visibility (HUD/edge fade-out)
    char text[NF_STRING_MAX];      // ad line (empty for logo kinds)
    u8 anchor;                     // BbAnchor — set at generation
    // v8: text layout computed ONCE in WORLD units at generation time
    // (font size, line split, shrink-to-fit). The draw path scales it by
    // cam->zoom, so line breaks and relative sizes never change with zoom
    // (the old code re-picked the font size from the panel's SCREEN size
    // every frame: text re-wrapped and jumped while zooming).
    BbTextLayout lay;
} Billboard;

// one ad blimp drifting through the sky (updated each frame, wraps)
typedef struct Blimp {
    f32 x, y;                      // world position
    f32 speed;                     // world px/s
    u8 corp;
    u32 seed;
    char text[NF_STRING_MAX];
} Blimp;

typedef struct Billboards {
    Billboard *items;
    int count;
    int cap;
    int newsA, newsB;              // indices of the 2 in-world news screens
    // shared ticker state (HUD reads this too)
    char headline[160];
    f32 headlineT;                 // seconds since last rotation
    Rng rng;                        // headline stream
    Blimp blimps[3];
    int blimpCount;
    f32 lastDrawTime;              // for per-ad fade smoothing in draw()
} Billboards;

// --- layout inspection (single source of truth for draw + selftest) --------
typedef struct BbAdInfo {
    Rectangle screen;    // screen rect of the ad panel (already zoomed)
    f32 fs;               // on-screen font size in px after shrink-to-fit
    f32 fsNatural;        // font size before shrink-to-fit
    bool textFits;        // text fits inside the panel at the natural size
    bool fitsEffective;   // text fits at the drawn size (post shrink) — the
                          // hard guarantee --selftest-layout asserts
    bool hasPanel;        // kind draws an opaque/semi-opaque backing + border
    bool scrolls;         // text scrolls through a scissored panel
} BbAdInfo;

// Wrapped / stacked / shrunk text layout for one ad (screen px). Shared by
// the draw path and --selftest-layout.
// v8: WORLD-unit layout — sw/sh are the panel's WORLD size. The result is
// cached in Billboard.lay at gen time; billboards_draw scales it by zoom.
void bb_text_layout(const Billboard *bb, f32 sw, f32 sh, BbTextLayout *t);

// Split a composed message "BRAND // TAGLINE": the brand is copied into
// `brand` (NUL-terminated; empty when there is no separator), *line points
// at the tagline inside `text` (or the whole text when there is none).
void bb_split_message(const char *text, char *brand, int n, const char **line);

// Fraction of `ad` covered by the celestial-body rect. Ads poking into the
// sky region fade out above BB_SKY_HIDE_LIMIT (the planet must never be
// covered by an ad). Shared by the draw path and the selftests.
#define BB_SKY_HIDE_LIMIT 0.10f
f32 bb_planet_occluded_fraction(Rectangle ad, Rectangle planet);

// Transform one billboard to screen space. Returns false if it is entirely
// off-screen (with cull margin). Pure function of geometry — no GL state.
bool bb_ad_info(const Billboard *bb, const CameraState *cam,
                int screenW, int screenH, BbAdInfo *out);

// Fraction (0..1) of an ad rect hidden by HUD panels, and fraction outside
// the screen. Ads exceeding HIDE_LIMIT / EDGE_LIMIT are faded out by the
// renderer instead of being shown clipped.
#define BB_HUD_HIDE_LIMIT 0.20f
#define BB_EDGE_LIMIT     0.35f
f32 bb_hud_hidden_fraction(Rectangle ad, const Rectangle *panels, int n);
f32 bb_edge_outside_fraction(Rectangle ad, int screenW, int screenH);

Billboards *billboards_create(World *w, u64 seed);
void billboards_destroy(Billboards *b);
void billboards_update(Billboards *b, const CameraState *cam,
                       int screenW, int screenH, f32 dt);
struct Env;
void billboards_draw(Billboards *b, const World *w, const CameraState *cam,
                     int screenW, int screenH, f32 time, const struct Env *env,
                     const Rectangle *hudPanels, int hudPanelCount);
// sky-level ads (blimps) — drawn between the far layers and the buildings
void blimps_draw(const Billboards *b, const CameraState *cam,
                 int screenW, int screenH, f32 time, const struct Env *env);

#endif // NF_BILLBOARDS_H

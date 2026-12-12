// ---------------------------------------------------------------------------
// billboards.h — the advertising layer: LED walls, rooftop mega-signs,
// vertical banners, street-level neon shop signs, floating holo-ads, lamp
// flags and ad blimps.
//
// Layout is RULE-BASED (v3): ads never overlap each other, every ad sits on
// an opaque/semi-opaque backing panel with a neon border, and every ad's
// text is guaranteed to fit its own panel (pixel-measured at generation,
// shrink-to-fit at draw time). The facade uses a slot allocator; the street
// level uses fixed, vertically separated sign bands. See --selftest-layout.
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
    BB_GLITCH,       // glitching logo slices
    BB_BROKEN,       // sign with dropped/flickering letters
    BB_BANNER,       // vertical neon banner on a facade edge
    BB_STREET,       // street-level neon shop sign
    BB_ROOFTOP,      // mega sign standing on the roofline
    BB_HOLO,         // floating hologram ad (translucent framed panel)
    BB_NEWS,         // huge in-world screen showing the ticker headline
    BB_LAMP,         // small neon flag on a street-lamp pole
    BB_KIND_COUNT,
} BillboardKind;

typedef struct Billboard {
    i16 buildingIdx;
    f32 x, y, w, h;                // world rect on the facade / above roof
    u8 kind;
    u8 corp;
    u32 seed;
    f32 fade;                      // draw-time visibility (HUD/edge fade-out)
    char text[NF_STRING_MAX];      // ad line (empty for logo kinds)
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
typedef struct BbTextLayout {
    f32 fs;                          // effective font size (after shrink)
    bool fits;                       // text fit at the NATURAL size
    char l1[NF_STRING_MAX], l2[NF_STRING_MAX];  // wrapped lines (l2 empty = 1)
    bool twoLines;
    bool stacked;                    // one letter per row
} BbTextLayout;

void bb_text_layout(const Billboard *bb, f32 sw, f32 sh, BbTextLayout *t);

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

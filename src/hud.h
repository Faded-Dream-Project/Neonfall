// ---------------------------------------------------------------------------
// hud.h — sci-fi HUD: readouts, news ticker, minimap, toggle panel, boot
// sequence, pause menu.
// ---------------------------------------------------------------------------
#ifndef NF_HUD_H
#define NF_HUD_H

struct App;

#include "util.h"

#define NF_HUD_MAX_BUTTONS 64

// Rects of the HUD panels that can hide world content. The renderer fades
// out ads under them and --selftest-layout asserts against them, so this
// must stay in sync with what hud_draw actually paints.
#define HUD_MAG    ((Color){ 255, 60, 180, 255 })

// HUD scale factor: the whole HUD scales with the window height (ui = H/720)
// multiplied by the user's HUD scale setting.
float hud_ui(const struct App *app);

int hud_panel_rects(const struct App *app, Rectangle *out, int max);

typedef enum {
    HUD_ACT_NONE = 0,
    HUD_ACT_TOD_DAWN, HUD_ACT_TOD_MIDDAY, HUD_ACT_TOD_DUSK, HUD_ACT_TOD_NIGHT,
    HUD_ACT_TOD_AUTO,
    HUD_ACT_WX_CLEAR, HUD_ACT_WX_RAIN, HUD_ACT_WX_HEAVYRAIN, HUD_ACT_WX_ACID,
    HUD_ACT_WX_FOG, HUD_ACT_WX_SMOG, HUD_ACT_WX_STORM, HUD_ACT_WX_SNOW,
    HUD_ACT_SE_SUMMER, HUD_ACT_SE_AUTUMN, HUD_ACT_SE_WINTER,
    HUD_ACT_GLOW, HUD_ACT_CRT, HUD_ACT_FPS, HUD_ACT_BLACKOUT,
    HUD_ACT_SCENERY0, HUD_ACT_SCENERY1, HUD_ACT_SCENERY2,
    HUD_ACT_SCENERY3, HUD_ACT_SCENERY4,
    HUD_ACT_PAUSE_RESUME, HUD_ACT_SETTINGS, HUD_ACT_QUIT,
} HudAction;

typedef struct Hud {
    bool visible;          // H toggles the whole HUD
    f32 bootT;             // boot sequence clock (~2.5s)
    bool paused;           // pause menu open (ESC); sim keeps running
    bool panelOpen;        // toggle panel open

    // button rects (screen space), rebuilt each frame
    Rectangle btn[NF_HUD_MAX_BUTTONS];
    int btnAct[NF_HUD_MAX_BUTTONS];
    int btnCount;
    int overflowWarned;            // v8: warn once when the registry is full
    Rectangle hover;       // currently hovered button (w=0 if none)

    Rectangle minimap;     // screen rect of the minimap strip
    bool mapDragging;
} Hud;

void hud_init(Hud *h);

// Handles ESC (pause), H (hide), mouse clicks on buttons/minimap.
void hud_update(Hud *h, struct App *app);
void hud_draw(Hud *h, struct App *app);

#endif // NF_HUD_H

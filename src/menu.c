// ---------------------------------------------------------------------------
// menu.c — v10: the Settings screen. Same cyberpunk panel style as the HUD,
// every label in the embedded pixel font, buttons auto-sized from their
// text, everything clickable and keyboard-navigable (Up/Down select,
// Left/Right change, Enter activate, Esc close). Every change applies live
// via settings_apply() and persists via settings_save().
// ---------------------------------------------------------------------------
#include "raylib.h"
#include "menu.h"
#include "settings.h"
#include "app.h"
#include "environment.h"
#include "hud.h"
#include "font.h"
#include "config.h"
#include "util.h"
#include "scenery.h"
#include "scenery.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

typedef enum {
    SEC_DISPLAY = 0,
    SEC_QUALITY,
    SEC_CAMERA,
    SEC_HUD,
    SEC_ATMOSPHERE,
    SEC_WORLD,
    SEC_COUNT,
} SectionId;

static const char *SEC_NAMES[SEC_COUNT] = {
    "DISPLAY", "QUALITY", "CAMERA/CONTROLS", "HUD", "ATMOSPHERE", "SEED/WORLD",
};

typedef enum { W_CYCLE, W_TOGGLE, W_SLIDE, W_ACT } WidgetKind;

typedef struct {
    const char *label;
    WidgetKind kind;
    // W_CYCLE: options list; W_TOGGLE: two options; W_SLIDE: min/max/step;
    // W_ACT: actId
    const char *const *options;
    int optCount;
    int *ival;              // CYCLE/TOGGLE target (index or bool)
    f32 *fval;              // SLIDE target (float settings)
    int *sval;              // SLIDE target (int settings: %, px)
    f32 fmin, fmax, fstep;
    int actId;              // W_ACT
} Item;

// option lists --------------------------------------------------------------
static const char *OPT_WINMODE[]   = { "WINDOWED", "BORDERLESS", "FULLSCREEN" };
static const char *OPT_FPS[]       = { "30", "60", "90", "120", "144", "165", "240", "MONITOR", "UNLIMITED" };
static const char *OPT_PARTICLES[] = { "OFF", "LOW", "MED", "HIGH" };
static const char *OPT_HAZE[]      = { "LOW", "MED", "HIGH" };
static const char *OPT_ADDENS[]    = { "LOW", "NORMAL", "HIGH" };
static const char *OPT_SCENERY[]   = { "MEGACITY", "ORBITAL", "FOUNDRY", "CRYO", "HARBOR", "KEEP" };
static const char *OPT_WEATHER[]   = { "KEEP", "CLEAR", "RAIN", "HEAVY", "ACID", "FOG", "SMOG", "STORM", "SNOW" };
static const char *OPT_SEASON[]    = { "KEEP", "SUMMER", "AUTUMN", "WINTER" };
static const char *OPT_ONOFF[]     = { "OFF", "ON" };
static const char *OPT_RESOLUTIONS[] = { "1280x720", "1600x900", "1920x1080" };

// section item tables (ival/fval point into g_settings). The tables are
// intentionally partially initialized (unused variant fields are zeroed by
// the compiler), so the -Wmissing-field-initializers warning is suppressed
// for exactly this block.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
static Item IT_DISPLAY[] = {
    { "WINDOW MODE",      W_CYCLE, OPT_WINMODE, 3, &g_settings.windowMode, NULL, NULL, 0, 0, 0, 0 },
    { "RESOLUTION",       W_CYCLE, OPT_RESOLUTIONS, 3, &g_settings.resolutionIdx, NULL, NULL, 0, 0, 0, 0 },
    { "VSYNC",            W_TOGGLE, OPT_ONOFF, 2, (int *)&g_settings.vsync, NULL, 0, 0, 0, 0 },
    { "FPS LIMIT",        W_CYCLE, OPT_FPS, 9, &g_settings.fpsLimitIdx, NULL, NULL, 0, 0, 0, 0 },
};
static Item IT_QUALITY[] = {
    { "PARTICLES",        W_CYCLE, OPT_PARTICLES, 4, &g_settings.particleDensity, NULL, NULL, 0, 0, 0, 0 },
    { "GLOW",             W_TOGGLE, OPT_ONOFF, 2, (int *)&g_settings.glow, NULL, 0, 0, 0, 0 },
    { "CRT FILTER",       W_TOGGLE, OPT_ONOFF, 2, (int *)&g_settings.crt, NULL, 0, 0, 0, 0 },
    { "HAZE / FOG QUALITY", W_CYCLE, OPT_HAZE, 3, &g_settings.hazeQuality, NULL, NULL, 0, 0, 0, 0 },
    { "CARS",             W_SLIDE, NULL, 0, NULL, NULL, &g_settings.carDensity, 0, 100, 5, 0 },
    { "PEDESTRIANS",      W_SLIDE, NULL, 0, NULL, NULL, &g_settings.pedDensity, 0, 100, 5, 0 },
    { "AD DENSITY",       W_CYCLE, OPT_ADDENS, 3, &g_settings.adDensity, NULL, NULL, 0, 0, 0, 0 },
    { "SHADOWS",          W_TOGGLE, OPT_ONOFF, 2, (int *)&g_settings.shadows, NULL, 0, 0, 0, 0 },
    { "PARALLAX STRENGTH", W_SLIDE, NULL, 0, NULL, &g_settings.parallax, NULL, 0.5f, 1.5f, 0.05f, 0 },
};
static Item IT_CAMERA[] = {
    { "EDGE SCROLL",      W_TOGGLE, OPT_ONOFF, 2, (int *)&g_settings.edgeScroll, NULL, 0, 0, 0, 0 },
    { "EDGE SPEED",       W_SLIDE, NULL, 0, NULL, &g_settings.edgeSpeed, NULL, 200, 6000, 100, 0 },
    { "EDGE ZONE",        W_SLIDE, NULL, 0, NULL, NULL, &g_settings.edgeZone, 8, 200, 4, 0 },
    { "ZOOM SPEED",       W_SLIDE, NULL, 0, NULL, &g_settings.zoomSpeed, NULL, 0.25f, 4.0f, 0.25f, 0 },
    { "MIN ZOOM",         W_SLIDE, NULL, 0, NULL, &g_settings.minZoom, NULL, 0.10f, 1.0f, 0.05f, 0 },
    { "MAX ZOOM",         W_SLIDE, NULL, 0, NULL, &g_settings.maxZoom, NULL, 1.5f, 6.0f, 0.25f, 0 },
    { "CAMERA SMOOTHING", W_SLIDE, NULL, 0, NULL, &g_settings.camSmoothing, NULL, 1.0f, 14.0f, 1.0f, 0 },
    { "INVERT DRAG",      W_TOGGLE, OPT_ONOFF, 2, (int *)&g_settings.invertDrag, NULL, 0, 0, 0, 0 },
    { "CURSOR SIZE",      W_SLIDE, NULL, 0, NULL, &g_settings.cursorSize, NULL, 0.5f, 2.5f, 0.25f, 0 },
    { "CURSOR TRAIL",     W_TOGGLE, OPT_ONOFF, 2, (int *)&g_settings.cursorTrail, NULL, 0, 0, 0, 0 },
};
static Item IT_HUD[] = {
    { "HUD SCALE",        W_SLIDE, NULL, 0, NULL, &g_settings.hudScale, NULL, 0.75f, 1.5f, 0.05f, 0 },
    { "HUD OPACITY",      W_SLIDE, NULL, 0, NULL, &g_settings.hudOpacity, NULL, 0.3f, 1.0f, 0.05f, 0 },
    { "CLOCK",            W_TOGGLE, OPT_ONOFF, 2, (int *)&g_settings.showClock, NULL, 0, 0, 0, 0 },
    { "FPS COUNTER",      W_TOGGLE, OPT_ONOFF, 2, (int *)&g_settings.showFps, NULL, 0, 0, 0, 0 },
    { "DRAW-CALL STATS",  W_TOGGLE, OPT_ONOFF, 2, (int *)&g_settings.showDrawStats, NULL, 0, 0, 0, 0 },
    { "MINIMAP",          W_TOGGLE, OPT_ONOFF, 2, (int *)&g_settings.showMinimap, NULL, 0, 0, 0, 0 },
    { "NEWS TICKER",      W_TOGGLE, OPT_ONOFF, 2, (int *)&g_settings.showTicker, NULL, 0, 0, 0, 0 },
    { "COORDINATES",      W_TOGGLE, OPT_ONOFF, 2, (int *)&g_settings.showCoords, NULL, 0, 0, 0, 0 },
    { "TICKER SPEED",     W_SLIDE, NULL, 0, NULL, &g_settings.tickerSpeed, NULL, 0.25f, 4.0f, 0.25f, 0 },
};
static Item IT_ATMOS[] = {
    { "DEFAULT SCENERY",  W_CYCLE, OPT_SCENERY, 6, &g_settings.defaultScenery, NULL, NULL, 0, 0, 0, 0 },
    { "TOD CYCLE SPEED",  W_SLIDE, NULL, 0, NULL, &g_settings.todCycleSpeed, NULL, 0, 8, 0.5f, 0 },
    { "DEFAULT WEATHER",  W_CYCLE, OPT_WEATHER, 9, &g_settings.defaultWeather, NULL, NULL, 0, 0, 0, 0 },
    { "DEFAULT SEASON",   W_CYCLE, OPT_SEASON, 4, &g_settings.defaultSeason, NULL, NULL, 0, 0, 0, 0 },
    { "WEATHER INTENSITY", W_SLIDE, NULL, 0, NULL, &g_settings.weatherIntensity, NULL, 0, 1.5f, 0.1f, 0 },
    { "LIGHTNING",        W_TOGGLE, OPT_ONOFF, 2, (int *)&g_settings.lightning, NULL, 0, 0, 0, 0 },
};
static Item IT_WORLD[] = {
    { "SEED",             W_ACT, NULL, 0, NULL, NULL, 0, 0, 0, 1 },
    { "RANDOM SEED",      W_ACT, NULL, 0, NULL, NULL, 0, 0, 0, 2 },
};

static Item *SEC_ITEMS[SEC_COUNT] = {
    IT_DISPLAY, IT_QUALITY, IT_CAMERA, IT_HUD, IT_ATMOS, IT_WORLD,
};
static int SEC_ITEM_COUNT[SEC_COUNT] = {
    4, 9, 10, 9, 6, 2,
};

#pragma GCC diagnostic pop

// menu state -----------------------------------------------------------------
static struct { int section, item; bool open; } M = { 0, 0, false };

static bool rect_contains(Rectangle r, Vector2 p) {
    return p.x >= r.x && p.x <= r.x + r.width &&
           p.y >= r.y && p.y <= r.y + r.height;
}

// clickable rects registered during draw (hit-tested in update — the HUD
// pattern: identical for a static layout, always current after a resize)
#define MRECTS 96
static Rectangle mrect[MRECTS];     // control buttons: value/prev/next/act
static int mitem[MRECTS];           // the item each rect belongs to
static int mcount = 0;
static Rectangle mresetRect, mcloseRect;

void menu_open(void)   { M.open = true;  }
void menu_close(void)  { M.open = false; settings_save(); }
bool menu_is_open(void){ return M.open; }

// value text for a widget ----------------------------------------------------
static void item_value_text(char *out, int n, const Item *it) {
    if (it->kind == W_CYCLE) {
        int v = *it->ival;
        if (it->options == OPT_FPS) {
            snprintf(out, n, "%s", OPT_FPS[v]);
            return;
        }
        if (v >= 0 && v < it->optCount) snprintf(out, n, "%s", it->options[v]);
        else snprintf(out, n, "%d", v);
    } else if (it->kind == W_TOGGLE) {
        snprintf(out, n, "%s", *it->ival ? "ON" : "OFF");
    } else if (it->kind == W_SLIDE) {
        if (it->sval) {
            if (it->fmax > 100.0f) snprintf(out, n, "%d px", *it->sval);
            else snprintf(out, n, "%d", *it->sval);
        }
        else if (it->fstep >= 1.0f) snprintf(out, n, "%.0f", *it->fval);
        else snprintf(out, n, "%.2f", *it->fval);
    } else if (it->actId == 1) {
        snprintf(out, n, "%u  [ +/- ]", (unsigned)g_settings.seed);
    } else {
        snprintf(out, n, "[ RANDOM ]");
    }
}

// change a widget's value (Left/Right/click); applies + saves live -----------
static void item_change(struct App *app, const Item *it, int delta) {
    if (it->kind == W_CYCLE) {
        *it->ival = (*it->ival + delta + it->optCount) % it->optCount;
    } else if (it->kind == W_TOGGLE) {
        *it->ival = !*it->ival;
    } else if (it->kind == W_SLIDE) {
        if (it->sval) {
            *it->sval += delta * (int)it->fstep;
            if (*it->sval < (int)it->fmin) *it->sval = (int)it->fmin;
            if (*it->sval > (int)it->fmax) *it->sval = (int)it->fmax;
        } else {
            *it->fval += delta * it->fstep;
            if (*it->fval < it->fmin) *it->fval = it->fmin;
            if (*it->fval > it->fmax) *it->fval = it->fmax;
        }
    } else if (it->actId == 1) {
        g_settings.seed = (int)((unsigned)g_settings.seed + delta);
    } else if (it->actId == 2) {
        g_settings.seed = (int)(time(NULL) & 0x7fffffff);
    }
    settings_apply(app);
    app_switch_scenery(app, scenery_current());   // re-gen densities/seed
    if (g_settings.defaultScenery >= 0 && scenery_current() != g_settings.defaultScenery)
        app_switch_scenery(app, g_settings.defaultScenery);
    settings_save();
}

// one pointer event against the rects registered by menu_draw last frame.
// Shared by the real mouse path and the --selftest-mouse-settings rig (which
// passes synthesized screen coordinates through the identical code path).
static void menu_pointer(struct App *app, Vector2 mp, bool clicked,
                         bool resetClicked, bool closeClicked) {
    for (int i = 0; i < mcount; i++) {
        if (!CheckCollisionPointRec(mp, mrect[i])) continue;
        if (!clicked) continue;
        int idx = mitem[i];
        M.item = idx;
        const Item *hit = &SEC_ITEMS[M.section][idx];
        // prev / next sub-buttons were registered in order: a rect followed
        // by a same-item rect is the "prev" button, preceded = "next"
        if (i < mcount - 1 && mitem[i + 1] == idx) {
            item_change(app, hit, -1);           // prev
        } else if (i > 0 && mitem[i - 1] == idx) {
            item_change(app, hit, +1);           // next
        } else {
            item_change(app, hit, +1);           // single / act
        }
    }
    if (resetClicked && mresetRect.width > 0.0f &&
        CheckCollisionPointRec(mp, mresetRect)) {
        settings_reset_defaults(app);
        app_switch_scenery(app, scenery_current());
    }
    if (closeClicked && mcloseRect.width > 0.0f &&
        CheckCollisionPointRec(mp, mcloseRect)) {
        menu_close();
    }
}

// test rig: click at a synthesized screen position (no XTest needed — the
// same pointer path as a real click)
void menu_test_click(struct App *app, Vector2 mp) {
    menu_pointer(app, mp, true, false, false);
}
int menu_test_rect_count(void) { return mcount; }
Rectangle menu_test_rect(int i) { return i >= 0 && i < mcount ? mrect[i] : (Rectangle){ 0, 0, 0, 0 }; }
int menu_test_rect_item(int i) { return i >= 0 && i < mcount ? mitem[i] : -1; }
void menu_test_select(int section, int item) {
    if (section >= 0 && section < SEC_COUNT) M.section = section;
    if (item >= 0 && item < SEC_ITEM_COUNT[M.section]) M.item = item;
}

void menu_update(struct App *app) {
    if (!M.open) return;
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_F10)) { menu_close(); return; }
    if (IsKeyPressed(KEY_TAB)) M.section = (M.section + 1) % SEC_COUNT;
    if (IsKeyPressed(KEY_UP))   M.item = (M.item + SEC_ITEM_COUNT[M.section] - 1) % SEC_ITEM_COUNT[M.section];
    if (IsKeyPressed(KEY_DOWN)) M.item = (M.item + 1) % SEC_ITEM_COUNT[M.section];

    const Item *items = SEC_ITEMS[M.section];
    if (M.item >= SEC_ITEM_COUNT[M.section]) M.item = 0;
    const Item *it = &items[M.item];
    if (IsKeyPressed(KEY_LEFT))  item_change(app, it, -1);
    if (IsKeyPressed(KEY_RIGHT)) item_change(app, it, +1);
    if (IsKeyPressed(KEY_ENTER)) item_change(app, it, +1);

    Vector2 mp = GetMousePosition();
    bool clicked = IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
    menu_pointer(app, mp, clicked, clicked, clicked);
}

void menu_draw(const struct App *app) {
    if (!M.open) { mcount = 0; mresetRect = mcloseRect = (Rectangle){ 0, 0, 0, 0 }; return; }
    mcount = 0;

    // v10: the menu lays out in RAW screen pixels (hud_ui's boot-time screen
    // height desynced the panel from the real window during selftests)
    f32 ui = 1.0f;
    Color dim = (Color){ 6, 7, 12, (u8)(235 * nf_st_hud_opacity()) };
    Color mag = HUD_MAG;
    Color cyan = (Color){ 90, 200, 255, 255 };
    Color txt = (Color){ 200, 210, 230, (u8)(255 * nf_st_hud_opacity()) };
    f32 fs = 15.0f * ui;

    // the panel: centered, 900 ui-px wide
    f32 pw = 900.0f * ui, ph = 620.0f * ui;
    f32 px = ((f32)app->screenW - pw) * 0.5f;
    f32 py = ((f32)app->screenH - ph) * 0.5f;
    DrawRectangle((int)px, (int)py, (int)pw, (int)ph, dim);
    DrawRectangleLines((int)px, (int)py, (int)pw, (int)ph, mag);

    // header: title + measured FPS + monitor refresh
    char hdr[96];
    snprintf(hdr, sizeof(hdr), "SETTINGS — %d FPS MEASURED / MONITOR %d HZ",
             GetFPS(), GetMonitorRefreshRate(GetCurrentMonitor()));
    nf_text(hdr, px + 18 * ui, py + 14 * ui, fs, mag);


    // section tabs
    f32 tabY = py + 44 * ui;
    f32 tabX = px + 18 * ui;
    for (int s = 0; s < SEC_COUNT; s++) {
        f32 tw = nf_text_size(SEC_NAMES[s], fs).x + 14 * ui;
        Color c = s == M.section ? mag : cyan;
        if (s == M.section)
            DrawRectangle((int)tabX, (int)(tabY - 4 * ui), (int)tw,
                          (int)(fs + 8 * ui), (Color){ 40, 20, 60, 220 });
        nf_text(SEC_NAMES[s], tabX, tabY, fs, c);
        if (s == M.section)
            DrawRectangle((int)tabX, (int)(tabY + fs + 3 * ui), (int)tw, 2, mag);
        Rectangle tabR = { tabX, tabY - 4 * ui, tw, fs + 8 * ui };
        if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) &&
            CheckCollisionPointRec(GetMousePosition(), tabR)) {
            // draw-only state change: safe because update runs before draw
            // on the NEXT frame; pointer casts away const for this one case
            M.section = s;
            M.item = 0;
        }
        tabX += tw + 10 * ui;
    }

    // items
    const Item *items = SEC_ITEMS[M.section];
    int n = SEC_ITEM_COUNT[M.section];
    f32 rowY = tabY + fs + 22 * ui;
    f32 rowH = 34.0f * ui;
    f32 labelX = px + 26 * ui;
    f32 ctlR = px + pw - 26 * ui;   // controls right-aligned

    for (int i = 0; i < n; i++) {
        const Item *it = &items[i];
        bool sel = i == M.item;
        if (sel)
            DrawRectangle((int)(px + 14 * ui), (int)(rowY - 3 * ui),
                          (int)(pw - 28 * ui), (int)(rowH - 4 * ui),
                          (Color){ 30, 24, 48, 180 });
        nf_text(it->label, labelX, rowY, fs, sel ? mag : txt);
        f32 ctlY = rowY + (rowH - fs) * 0.5f - 2 * ui;

        if (it->kind == W_ACT) {
            // one action button, right-aligned
            char val[64];
            item_value_text(val, sizeof(val), it);
            f32 bw = nf_text_size(val, fs).x + 18 * ui;
            Rectangle br = { ctlR - bw, ctlY, bw, fs + 8 * ui };
            DrawRectangle((int)br.x, (int)br.y, (int)bw, (int)br.height,
                          (Color){ 24, 30, 48, 220 });
            DrawRectangleLines((int)br.x, (int)br.y, (int)bw, (int)br.height, cyan);
            nf_text(val, br.x + 9 * ui, ctlY, fs, cyan);
            if (mcount < MRECTS) { mrect[mcount] = br; mitem[mcount] = i; mcount++; }
            rowY += rowH;
            continue;
        }

        char val[64];
        item_value_text(val, sizeof(val), it);
        f32 vw = nf_text_size(val, fs).x + 14 * ui;
        f32 bw = fs + 12 * ui;   // < > buttons
        // value box (prev)
        Rectangle prevR = { ctlR - vw - 2 * bw - 16 * ui, ctlY, bw, fs + 8 * ui };
        Rectangle nextR = { ctlR - vw - 6 * ui, ctlY, bw, fs + 8 * ui };
        Rectangle valR = { ctlR - vw - 8 * ui, ctlY, vw, fs + 8 * ui };
        DrawRectangle((int)valR.x, (int)valR.y, (int)valR.width, (int)valR.height,
                      (Color){ 24, 30, 48, 220 });
        DrawRectangleLines((int)valR.x, (int)valR.y, (int)valR.width,
                           (int)valR.height, cyan);
        nf_text(val, valR.x + 7 * ui, ctlY, fs, cyan);
        nf_text("<", prevR.x + bw * 0.28f, ctlY, fs, sel ? mag : txt);
        nf_text(">", nextR.x + bw * 0.28f, ctlY, fs, sel ? mag : txt);
        if (mcount + 2 < MRECTS) {
            mrect[mcount] = prevR; mitem[mcount] = i; mcount++;
            mrect[mcount] = nextR; mitem[mcount] = i; mcount++;
        }
        rowY += rowH;
    }

    // footer: reset + close
    f32 footY = py + ph - 44 * ui;
    const char *rs = "RESET DEFAULTS";
    const char *cl = "CLOSE (ESC)";
    f32 rw = nf_text_size(rs, fs).x + 18 * ui;
    f32 cw = nf_text_size(cl, fs).x + 18 * ui;
    mresetRect = (Rectangle){ px + 18 * ui, footY, rw, fs + 8 * ui };
    mcloseRect = (Rectangle){ px + pw - cw - 18 * ui, footY, cw, fs + 8 * ui };
    DrawRectangle((int)mresetRect.x, (int)mresetRect.y, (int)mresetRect.width,
                  (int)mresetRect.height, (Color){ 48, 24, 24, 220 });
    DrawRectangleLines((int)mresetRect.x, (int)mresetRect.y,
                       (int)mresetRect.width, (int)mresetRect.height,
                       (Color){ 255, 90, 90, 255 });
    nf_text(rs, mresetRect.x + 9 * ui, footY, fs, (Color){ 255, 140, 140, 255 });
    DrawRectangle((int)mcloseRect.x, (int)mcloseRect.y, (int)mcloseRect.width,
                  (int)mcloseRect.height, (Color){ 24, 30, 48, 220 });
    DrawRectangleLines((int)mcloseRect.x, (int)mcloseRect.y,
                       (int)mcloseRect.width, (int)mcloseRect.height, mag);
    nf_text(cl, mcloseRect.x + 9 * ui, footY, fs, mag);
}

// ---------------------------------------------------------------------------
// hud.c — the holographic HUD: readouts, news ticker, minimap, toggle panel,
// boot splash, pause menu. Screen-space, drawn after the world.
//
// Conventions that previous builds got wrong and now hold:
//   * h->btnCount is RESET at the top of every hud_draw — buttons are always
//     the rects drawn THIS frame, so clicks keep working after window
//     resizes and pause-menu buttons are always registered.
//   * Every button is sized from its measured text plus padding, so no
//     label can ever clip (BLACKOUT included).
//   * The whole HUD scales with the window height (ui = H/720), so
//     1280x720, 1920x1080 and fullscreen all look right.
//   * While paused, the world simulation is frozen (see main.c); the pause
//     menu still runs and every option on it is clickable.
// ---------------------------------------------------------------------------
#include "hud.h"

#include "app.h"
#include "scenery.h"
#include "font.h"
#include "stats.h"
#include "settings.h"
#include "menu.h"
#include "raylib.h"

#include <stdio.h>

#define HUD_CYAN   ((Color){ 90, 240, 255, 255 })
#define HUD_MAG    ((Color){ 255, 60, 180, 255 })
#define HUD_DIM    ((Color){ 96, 140, 160, 255 })
#define HUD_TEXT   ((Color){ 150, 200, 220, 230 })
#define HUD_PANEL  ((Color){ 6, 10, 18, 200 })
#define HUD_PANEL2 ((Color){ 3, 6, 12, 215 })

void hud_init(Hud *h) {
    h->visible = true;
    h->bootT = 0.0f;
    h->paused = false;
    h->panelOpen = true;
    h->btnCount = 0;
    h->hover = (Rectangle){ 0, 0, 0, 0 };
    h->minimap = (Rectangle){ 0, 0, 0, 0 };
    h->mapDragging = false;
}

// ---------------------------------------------------------------------------
static bool rect_contains(Rectangle r, Vector2 m) {
    return m.x >= r.x && m.x <= r.x + r.width && m.y >= r.y && m.y <= r.y + r.height;
}

static bool rect_eq(Rectangle a, Rectangle b) {
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

static void add_button(Hud *h, Rectangle r, int act) {
    if (h->btnCount >= NF_HUD_MAX_BUTTONS) {
        // v8: never silently drop buttons again — the old cap of 32 cut the
        // late rows (SEASON) out of the registry AND out of the click
        // handling, making SUMMER unreachable (owner-reported suspicion)
        if (h->overflowWarned != (int)NF_HUD_MAX_BUTTONS) {
            printf("WARN: HUD button registry full (%d) — a button is "
                   "unclickable\n", (int)NF_HUD_MAX_BUTTONS);
            h->overflowWarned = (int)NF_HUD_MAX_BUTTONS;
        }
        return;
    }
    h->btn[h->btnCount] = r;
    h->btnAct[h->btnCount] = act;
    h->btnCount++;
}

static void apply_action(Hud *h, App *app, int act) {
    if (app->debugButtons) { printf("CLICK act=%d\n", act); fflush(stdout); }
    Env *e = &app->env;
    switch (act) {
    case HUD_ACT_TOD_DAWN:   env_set_tod(e, TOD_DAWN); break;
    case HUD_ACT_TOD_MIDDAY: env_set_tod(e, TOD_MIDDAY); break;
    case HUD_ACT_TOD_DUSK:   env_set_tod(e, TOD_DUSK); break;
    case HUD_ACT_TOD_NIGHT:  env_set_tod(e, TOD_NIGHT); break;
    case HUD_ACT_TOD_AUTO:   env_set_tod(e, TOD_AUTO); break;
    case HUD_ACT_WX_CLEAR:    env_set_weather(e, WX_CLEAR); break;
    case HUD_ACT_WX_RAIN:     env_set_weather(e, WX_RAIN); break;
    case HUD_ACT_WX_HEAVYRAIN:env_set_weather(e, WX_HEAVYRAIN); break;
    case HUD_ACT_WX_ACID:     env_set_weather(e, WX_ACID); break;
    case HUD_ACT_WX_FOG:      env_set_weather(e, WX_FOG); break;
    case HUD_ACT_WX_SMOG:     env_set_weather(e, WX_SMOG); break;
    case HUD_ACT_WX_STORM:    env_set_weather(e, WX_STORM); break;
    case HUD_ACT_WX_SNOW:     env_set_weather(e, WX_SNOW); break;
    case HUD_ACT_SE_SUMMER: env_set_season(e, SE_SUMMER); break;
    case HUD_ACT_SE_AUTUMN: env_set_season(e, SE_AUTUMN); break;
    case HUD_ACT_SE_WINTER:  env_set_season(e, SE_WINTER); break;
    case HUD_ACT_GLOW:      e->glowOn = !e->glowOn; break;
    case HUD_ACT_CRT:       e->crtOn = !e->crtOn; break;
    case HUD_ACT_FPS:       app->showFps = !app->showFps; break;
    case HUD_ACT_BLACKOUT:  env_trigger_blackout(e, &app->world, &app->cam); break;
    case HUD_ACT_SCENERY0: case HUD_ACT_SCENERY1: case HUD_ACT_SCENERY2:
    case HUD_ACT_SCENERY3: case HUD_ACT_SCENERY4:
        app_switch_scenery(app, act - HUD_ACT_SCENERY0);  // regenerates
        break;
    case HUD_ACT_PAUSE_RESUME: h->paused = false; break;
    case HUD_ACT_SETTINGS:     menu_open(); break;
    case HUD_ACT_QUIT:       app->quit = true; break;
    default: break;
    }
}

// ---------------------------------------------------------------------------
// Update: keys (ESC pause, H hide) and mouse (buttons, minimap).
void hud_update(Hud *h, App *app) {
    // Buttons are re-registered by hud_draw every frame; hud_update runs
    // before hud_draw, so it sees the rects drawn in the previous frame —
    // identical for a static layout, and always current after any resize
    // because btnCount is reset each draw.

    if (IsKeyPressed(KEY_ESCAPE) && !menu_is_open()) {
        h->paused = !h->paused;
        h->mapDragging = false;
    }
    if (IsKeyPressed(KEY_H)) h->visible = !h->visible;

    Vector2 mouse = GetMousePosition();

    // hover feedback for the cursor
    h->hover = (Rectangle){ 0, 0, 0, 0 };
    if (h->visible || h->paused) {
        for (int i = 0; i < h->btnCount; i++) {
            if (rect_contains(h->btn[i], mouse)) {
                h->hover = h->btn[i];
                break;
            }
        }
    }

    // clicks — every button visible on screen (HUD panel and pause menu
    // alike) is registered in h->btn, so one pass handles both
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (h->paused) {
            for (int i = 0; i < h->btnCount; i++) {
                if (rect_contains(h->btn[i], mouse)) {
                    apply_action(h, app, h->btnAct[i]);
                    return;
                }
            }
        } else if (h->visible) {
            for (int i = 0; i < h->btnCount; i++) {
                if (rect_contains(h->btn[i], mouse)) {
                    apply_action(h, app, h->btnAct[i]);
                    return;
                }
            }
            // minimap click/drag jumps the camera
            if (rect_contains(h->minimap, mouse)) {
                h->mapDragging = true;
                f32 t = (mouse.x - h->minimap.x) / h->minimap.width;
                cam_jump_to(&app->cam, nf_clampf(t, 0, 1) * NF_WORLD_W, app->cam.y,
                            app->screenW, app->screenH);
            }
        }
    }
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && h->mapDragging &&
        rect_contains(h->minimap, mouse)) {
        f32 t = (mouse.x - h->minimap.x) / h->minimap.width;
        cam_jump_to(&app->cam, nf_clampf(t, 0, 1) * NF_WORLD_W, app->cam.y,
                    app->screenW, app->screenH);
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) h->mapDragging = false;
}

// ---------------------------------------------------------------------------
// Panel geometry (single source of truth: hud_draw paints these and
// hud_panel_rects exports them so the renderer can fade out ads below).
float hud_ui(const App *app) {
    return nf_clampf((f32)app->screenH / 720.0f, 0.75f, 2.0f) * nf_st_hud_scale();
}

static Rectangle hud_rect_topleft(const App *app) {
    float ui = hud_ui(app);
    return (Rectangle){ 8.0f, 8.0f, 204.0f * ui, 88.0f * ui };
}

static Rectangle hud_rect_topright(const App *app) {
    float ui = hud_ui(app);
    return (Rectangle){ (f32)app->screenW - 8.0f * ui - 224.0f * ui, 8.0f * ui,
                        224.0f * ui, 86.0f * ui };
}

static Rectangle hud_rect_topcenter(const App *app, f32 tw) {
    float ui = hud_ui(app);
    return (Rectangle){ app->screenW * 0.5f - tw * 0.5f - 30.0f * ui, 8.0f * ui,
                         tw + 60.0f * ui, 26.0f * ui };
}

static Rectangle hud_rect_ticker(const App *app) {
    float ui = hud_ui(app);
    return (Rectangle){ 8.0f * ui, (f32)app->screenH - 66.0f * ui,
                         (f32)app->screenW - 16.0f * ui, 18.0f * ui };
}

static Rectangle hud_rect_minimap(const App *app) {
    float ui = hud_ui(app);
    return (Rectangle){ 8.0f * ui, (f32)app->screenH - 44.0f * ui,
                         (f32)app->screenW - 16.0f * ui, 26.0f * ui };
}

static Rectangle hud_rect_toggle(const App *app) {
    float ui = hud_ui(app);
    f32 pw = 252.0f * ui;
    return (Rectangle){ (f32)app->screenW - pw - 8.0f * ui, 104.0f * ui,
                         pw, 416.0f * ui };
}

static Rectangle hud_rect_pause(const App *app) {
    float ui = hud_ui(app);
    f32 pw = 400.0f * ui, ph = 560.0f * ui;
    return (Rectangle){ app->screenW * 0.5f - pw * 0.5f,
                         app->screenH * 0.5f - ph * 0.5f, pw, ph };
}

static Rectangle hud_rect_boot(const App *app) {
    float ui = hud_ui(app);
    return (Rectangle){ app->screenW * 0.5f - 240.0f * ui,
                         app->screenH * 0.5f - 90.0f * ui,
                         480.0f * ui, 180.0f * ui };
}

int hud_panel_rects(const App *app, Rectangle *out, int max) {
    int n = 0;
    const Hud *h = &app->hud;
    if (h->bootT < 2.2f) out[n++] = hud_rect_boot(app);
    if (h->paused) out[n++] = hud_rect_pause(app);
    if (h->visible) {
        out[n++] = hud_rect_topleft(app);
        out[n++] = hud_rect_topright(app);
        out[n++] = hud_rect_ticker(app);
        out[n++] = hud_rect_minimap(app);
        if (h->panelOpen) out[n++] = hud_rect_toggle(app);
    }
    if (n > max) n = max;
    return n;
}

// ---------------------------------------------------------------------------
// Drawing helpers.
static void hud_frame(Rectangle r, Color c) {
    DrawRectangleLines((int)r.x, (int)r.y, (int)r.width, (int)r.height,
                       nf_fade(c, 110));
    int cx[4] = { (int)r.x, (int)(r.x + r.width - 6), (int)r.x, (int)(r.x + r.width - 6) };
    int cy[4] = { (int)r.y, (int)r.y, (int)(r.y + r.height - 6), (int)(r.y + r.height - 6) };
    for (int k = 0; k < 4; k++)
        DrawRectangle(cx[k], cy[k], 6, 2, c);
    for (int k = 0; k < 4; k++)
        DrawRectangle(cx[k], cy[k], 2, 6, c);
}

static void draw_clock(const Env *e, float x, float y, float ui) {
    int hrs = (int)e->todClock % 24;
    int mins = (int)((e->todClock - (f32)hrs) * 60.0f) % 60;
    char digits[8];
    snprintf(digits, sizeof(digits), "%02d:%02d", hrs, mins);
    nf_text(digits, x, y, 24.0f * ui, HUD_CYAN);
}

// A button sized from its measured label — labels can never clip.
static void draw_button(Hud *h, Rectangle r, const char *label, int act,
                        bool active, float ui) {
    (void)ui;
    Color base = active ? HUD_MAG : HUD_DIM;
    bool hovered = rect_eq(h->hover, r);
    DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)r.height,
                  hovered ? (Color){ 14, 26, 40, 235 } : HUD_PANEL);
    DrawRectangle((int)r.x, (int)r.y, 2, (int)r.height, base);
    nf_text(label, r.x + 8, r.y + (r.height - 15.0f) * 0.5f, 13.0f,
            active ? HUD_MAG : (hovered ? HUD_CYAN : HUD_TEXT));
    DrawRectangleLines((int)r.x, (int)r.y, (int)r.width, (int)r.height,
                       nf_fade(base, hovered ? 200 : 120));
    add_button(h, r, act);
}

// Lay a row of buttons left-to-right, each sized from its label. Returns
// the y of the next row.
static float draw_button_row(Hud *h, float x, float y, float maxW,
                             const char *const *labels, const int *acts,
                             const bool *actives, int n, float ui) {
    f32 fs = 13.0f;
    f32 bh = fs + 11.0f;
    f32 pad = 6.0f * ui;
    f32 cx = x;
    for (int i = 0; i < n; i++) {
        f32 tw = nf_text_size(labels[i], fs).x;
        f32 bw = tw + 16.0f;
        if (cx + bw > x + maxW) { cx = x; y += bh + pad; }   // wrap
        Rectangle r = { cx, y, bw, bh };
        draw_button(h, r, labels[i], acts[i], actives[i], ui);
        cx += bw + pad;
    }
    return y + bh + pad;
}

static void section_header(Hud *h, float x, float y, const char *label, float ui) {
    (void)h;
    nf_text(label, x + 10.0f * ui, y, 13.0f * ui, HUD_MAG);
    DrawRectangle((int)x, (int)(y + 20.0f * ui), (int)(10.0f * ui), 2, HUD_MAG);
}

// ---------------------------------------------------------------------------
void hud_draw(Hud *h, App *app) {
    int w = app->screenW, ht = app->screenH;
    float ui = nf_clampf((f32)ht / 720.0f, 0.75f, 2.0f);   // UI scale

    // test rig: dump every registered button rect once per second
    if (app->debugButtons && h->btnCount > 0) {
        static f32 lastDump = -10.0f;
        if (app->uiTime - lastDump >= 1.0f) {
            lastDump = app->uiTime;
            for (int i = 0; i < h->btnCount; i++)
                printf("BTN %d %d %d %d %d\n", (int)h->btn[i].x, (int)h->btn[i].y,
                       (int)h->btn[i].width, (int)h->btn[i].height, h->btnAct[i]);
            fflush(stdout);
        }
    }

    // CRITICAL: buttons are exactly what this frame draws. Without the
    // reset the array froze after two frames and pause-menu buttons were
    // never registered (the "nothing is clickable" bug).
    h->btnCount = 0;

    // ---- boot splash -------------------------------------------------------
    if (h->bootT < 2.2f) {
        Rectangle br = hud_rect_boot(app);
        DrawRectangle((int)br.x, (int)br.y, (int)br.width, (int)br.height,
                      (Color){ 2, 4, 10, 235 });
        hud_frame(br, HUD_CYAN);
        const char *word = "NEONFALL";
        f32 ww = nf_text_size(word, 40.0f * ui).x;
        nf_text(word, br.x + (br.width - ww) * 0.5f, br.y + 34.0f * ui,
                40.0f * ui, HUD_CYAN);
        f32 p = nf_clampf(h->bootT / 1.9f, 0.0f, 1.0f);
        Rectangle pb = { br.x + 40.0f * ui, br.y + 150.0f * ui, br.width - 80.0f * ui, 6.0f * ui };
        DrawRectangle((int)pb.x, (int)pb.y, (int)pb.width, (int)pb.height,
                      (Color){ 20, 40, 50, 255 });
        DrawRectangle((int)pb.x, (int)pb.y, (int)(pb.width * p), (int)pb.height, HUD_CYAN);
    }

    // ---- pause menu (drawn even when the HUD is hidden) ---------------------
    if (h->paused) {
        DrawRectangle(0, 0, w, ht, (Color){ 2, 3, 8, 150 });
        Rectangle pr = hud_rect_pause(app);
        DrawRectangle((int)pr.x, (int)pr.y, (int)pr.width, (int)pr.height,
                      (Color){ 4, 8, 16, 245 });
        hud_frame(pr, HUD_MAG);
        const char *title = "PAUSED";
        f32 tw2 = nf_text_size(title, 30.0f * ui).x;
        nf_text(title, pr.x + (pr.width - tw2) * 0.5f, pr.y + 18.0f * ui,
                30.0f * ui, HUD_MAG);

        // big RESUME / QUIT
        f32 by = pr.y + 66.0f * ui;
        const char *rl = "RESUME";
        f32 rw = nf_text_size(rl, 18.0f * ui).x + 40.0f * ui;
        Rectangle rb = { pr.x + (pr.width - rw) * 0.5f, by, rw, 40.0f * ui };
        nf_text(rl, rb.x + (rb.width - nf_text_size(rl, 18.0f * ui).x) * 0.5f,
                rb.y + 12.0f * ui, 18.0f * ui, HUD_TEXT);
        DrawRectangle((int)rb.x, (int)rb.y, (int)rb.width, (int)rb.height, HUD_PANEL);
        DrawRectangleLines((int)rb.x, (int)rb.y, (int)rb.width, (int)rb.height,
                           nf_fade(HUD_CYAN, 200));
        add_button(h, rb, HUD_ACT_PAUSE_RESUME);

        const char *sl = "SETTINGS";
        f32 sw2 = nf_text_size(sl, 18.0f * ui).x + 40.0f * ui;
        Rectangle sb = { pr.x + (pr.width - sw2) * 0.5f, rb.y + 50.0f * ui, sw2, 40.0f * ui };
        nf_text(sl, sb.x + (sb.width - nf_text_size(sl, 18.0f * ui).x) * 0.5f,
                sb.y + 12.0f * ui, 18.0f * ui, HUD_TEXT);
        DrawRectangle((int)sb.x, (int)sb.y, (int)sb.width, (int)sb.height, HUD_PANEL);
        DrawRectangleLines((int)sb.x, (int)sb.y, (int)sb.width, (int)sb.height,
                           nf_fade(HUD_CYAN, 200));
        add_button(h, sb, HUD_ACT_SETTINGS);

        const char *ql = "QUIT";
        f32 qw = nf_text_size(ql, 18.0f * ui).x + 40.0f * ui;
        Rectangle qb = { pr.x + (pr.width - qw) * 0.5f, rb.y + 105.0f * ui, qw, 40.0f * ui };
        nf_text(ql, qb.x + (qb.width - nf_text_size(ql, 18.0f * ui).x) * 0.5f,
                qb.y + 12.0f * ui, 18.0f * ui, HUD_TEXT);
        DrawRectangle((int)qb.x, (int)qb.y, (int)qb.width, (int)qb.height, HUD_PANEL);
        DrawRectangleLines((int)qb.x, (int)qb.y, (int)qb.width, (int)qb.height,
                           nf_fade(HUD_MAG, 200));
        add_button(h, qb, HUD_ACT_QUIT);

        // the toggles, all clickable from the pause menu
        f32 ty = qb.y + 60.0f * ui;
        nf_text("SCENERY", pr.x + 18.0f * ui, ty, 11.0f * ui, HUD_DIM);
        {
            const char *ls[NF_SCENERY_COUNT] = {
                "MEGACITY", "ORBITAL", "FOUNDRY", "CRYO", "HARBOR"
            };
            int as[NF_SCENERY_COUNT] = {
                HUD_ACT_SCENERY0, HUD_ACT_SCENERY1, HUD_ACT_SCENERY2,
                HUD_ACT_SCENERY3, HUD_ACT_SCENERY4,
            };
            bool ac[NF_SCENERY_COUNT];
            for (int k = 0; k < NF_SCENERY_COUNT; k++)
                ac[k] = scenery_current() == k;
            ty = draw_button_row(h, pr.x + 18.0f * ui, ty + 16.0f * ui,
                                 pr.width - 36.0f * ui, ls, as, ac,
                                 NF_SCENERY_COUNT, ui);
        }
        nf_text("TIME", pr.x + 18.0f * ui, ty, 11.0f * ui, HUD_DIM);
        {
            const char *ls[5] = { "DAWN", "MIDDAY", "DUSK", "NIGHT", "AUTO" };
            int as[5] = { HUD_ACT_TOD_DAWN, HUD_ACT_TOD_MIDDAY, HUD_ACT_TOD_DUSK,
                          HUD_ACT_TOD_NIGHT, HUD_ACT_TOD_AUTO };
            bool ac[5] = { false, false, false, false, app->env.autoCycle };
            if (!app->env.autoCycle)
                ac[(int)app->env.tod] = true;
            ty = draw_button_row(h, pr.x + 18.0f * ui, ty + 16.0f * ui,
                                 pr.width - 36.0f * ui, ls, as, ac, 5, ui);
        }
        nf_text("WEATHER", pr.x + 18.0f * ui, ty, 11.0f * ui, HUD_DIM);
        {
            const char *ls[8] = { "CLEAR", "RAIN", "HEAVY", "ACID", "FOG", "SMOG", "STORM", "SNOW" };
            int as[8];
            bool ac[8];
            for (int k = 0; k < 8; k++) {
                as[k] = HUD_ACT_WX_CLEAR + k;
                ac[k] = (int)app->env.weather == k;
            }
            ty = draw_button_row(h, pr.x + 18.0f * ui, ty + 16.0f * ui,
                                 pr.width - 36.0f * ui, ls, as, ac, 8, ui);
        }
        nf_text("SEASON", pr.x + 18.0f * ui, ty, 11.0f * ui, HUD_DIM);
        {
            const char *ls[3] = { "SUMMER", "AUTUMN", "WINTER" };
            int as[3] = { HUD_ACT_SE_SUMMER, HUD_ACT_SE_AUTUMN, HUD_ACT_SE_WINTER };
            bool ac[3] = { false, false, false };
            ac[(int)app->env.season] = true;
            ty = draw_button_row(h, pr.x + 18.0f * ui, ty + 16.0f * ui,
                                 pr.width - 36.0f * ui, ls, as, ac, 3, ui);
        }
        nf_text("FX", pr.x + 18.0f * ui, ty, 11.0f * ui, HUD_DIM);
        {
            const char *ls[4] = { "GLOW", "CRT", "FPS", "BLACKOUT" };
            int as[4] = { HUD_ACT_GLOW, HUD_ACT_CRT, HUD_ACT_FPS, HUD_ACT_BLACKOUT };
            bool ac[4] = { app->env.glowOn, app->env.crtOn, app->showFps,
                           app->env.blackoutT > 0.0f };
            draw_button_row(h, pr.x + 18.0f * ui, ty + 16.0f * ui,
                            pr.width - 36.0f * ui, ls, as, ac, 4, ui);
        }
    }

    if (!h->visible) return;

    // ---- top-left: clock + seed + camera ------------------------------------
    Rectangle tl = hud_rect_topleft(app);
    DrawRectangle((int)tl.x, (int)tl.y, (int)tl.width, (int)tl.height, HUD_PANEL);
    hud_frame(tl, HUD_CYAN);
    nf_text_push_container(tl, false);   // v5 audit: readouts must fit
    draw_clock(&app->env, tl.x + 10.0f * ui, tl.y + 10.0f * ui, ui);
    nf_text(TextFormat("SEED %llu", (unsigned long long)app->seed),
            tl.x + 10.0f * ui, tl.y + 46.0f * ui, 11.0f * ui, HUD_DIM);
    nf_text(TextFormat("CAM %.0f,%.0f  ZOOM %.2f", app->cam.x, app->cam.y,
                       app->cam.zoom),
            tl.x + 10.0f * ui, tl.y + 66.0f * ui, 11.0f * ui, HUD_TEXT);

    nf_text_pop_container();   // end of the topleft readout scope

    // ---- top-right: environment readout + fps/elements ----------------------
    Rectangle tr = hud_rect_topright(app);
    DrawRectangle((int)tr.x, (int)tr.y, (int)tr.width, (int)tr.height, HUD_PANEL);
    hud_frame(tr, HUD_CYAN);
    nf_text_push_container(tr, false);   // v5 audit: readouts must fit
    {
        // v5: the two readout lines shrink to fit the panel (they used to
        // clip at the right edge — caught by the text audit)
        char l1[64], l2[64];
        snprintf(l1, sizeof(l1), "TOD %-6s  WX %-6s", env_tod_name(&app->env),
                 env_weather_name(&app->env));
        snprintf(l2, sizeof(l2), "SEASON %-7s", env_season_name(&app->env));
        f32 fs = 11.0f * ui;
        f32 w1 = nf_text_size(l1, fs).x;
        f32 avail = tr.width - 20.0f * ui;
        if (w1 > avail) fs = fs * avail / w1;
        f32 w2 = nf_text_size(l2, fs).x;
        if (w2 > avail) fs = fs * avail / w2;
        nf_text(l1, tr.x + 10.0f * ui, tr.y + 10.0f * ui, fs, HUD_TEXT);
        nf_text(l2, tr.x + 10.0f * ui, tr.y + 28.0f * ui, fs, HUD_TEXT);
    }
    if (app->showFps) {
        // v5: shrink to fit — the counters grow past the panel on busy frames
        char f1[64], f2[64];
        snprintf(f1, sizeof(f1), "%d FPS  DC %d  API %d  PRM %d", GetFPS(),
                 nf_stats_get(NF_ST_DRAWS), nf_stats_get(NF_ST_API),
                 nf_stats_get(NF_ST_PRIMS));
        snprintf(f2, sizeof(f2), "SKY%d B%d BB%d C%d P%d", nf_stats_get(NF_ST_SKY),
                 nf_stats_get(NF_ST_BUILDINGS),
                 nf_stats_get(NF_ST_BILLBOARDS), nf_stats_get(NF_ST_CARS),
                 nf_stats_get(NF_ST_PEOPLE));
        f32 ffs = 11.0f * ui;
        f32 avail = tr.width - 20.0f * ui;
        f32 w1 = nf_text_size(f1, ffs).x, w2 = nf_text_size(f2, ffs).x;
        f32 worst = nf_maxf(w1, w2);
        if (worst > avail) ffs *= avail / worst;
        nf_text(f1, tr.x + 10.0f * ui, tr.y + 46.0f * ui, ffs, HUD_CYAN);
        nf_text(f2, tr.x + 10.0f * ui, tr.y + 64.0f * ui, ffs, HUD_DIM);
    }
    nf_text_pop_container();   // end of the topright readout scope

    // ---- top-center: district + corp -----------------------------------------
    int di = world_district_at(&app->world, app->cam.x);
    const District *d = &app->world.districts[di];
    const Corp *c = corps_get(d->corpIndex);
    char dtxt[80];
    snprintf(dtxt, sizeof(dtxt), "%s // %s", d->name, c->name);
    f32 tw = nf_text_size(dtxt, 14.0f * ui).x;
    Rectangle tc = hud_rect_topcenter(app, tw);
    DrawRectangle((int)tc.x, (int)tc.y, (int)tc.width, (int)tc.height, HUD_PANEL);
    hud_frame(tc, HUD_MAG);
    nf_text_push_container(tc, false);   // v5 audit scope
    nf_text(dtxt, tc.x + 34.0f * ui, tc.y + 6.0f * ui, 14.0f * ui, HUD_MAG);
    nf_text_pop_container();
    corps_draw_logo(d->corpIndex, tc.x + 16.0f * ui, tc.y + 13.0f * ui, 14, c->primary, 1.0f, 1.0f);

    // ---- bottom: news ticker + minimap ---------------------------------------
    Rectangle tick = hud_rect_ticker(app);
    if (!g_settings.showTicker) tick.height = 0.0f;   // v10: HUD element toggles
    DrawRectangle((int)tick.x, (int)tick.y, (int)tick.width, (int)tick.height, HUD_PANEL);
    nf_text("NEWS", tick.x + 4.0f * ui, tick.y + 4.0f * ui, 11.0f * ui, HUD_MAG);
    const char *head = app->bills->headline;
    f32 hw = nf_text_size(head, 11.0f * ui).x;
    f32 off = fmodf(app->uiTime * 60.0f * nf_st_ticker_speed(),
                    hw + tick.width - 60.0f * ui);
    BeginScissorMode((int)(tick.x + 40.0f * ui), (int)tick.y,
                     (int)(tick.width - 44.0f * ui), (int)tick.height);
    nf_text_push_container(tick, true);   // scrolling: width-exempt by design
    nf_text(head, tick.x + tick.width - off, tick.y + 4.0f * ui, 11.0f * ui,
            (Color){ 160, 220, 235, 230 });
    nf_text_pop_container();
    EndScissorMode();

    // minimap: whole world, district colors by corp, viewport rect
    Rectangle mm = hud_rect_minimap(app);
    DrawRectangle((int)mm.x, (int)mm.y, (int)mm.width, (int)mm.height,
                  (Color){ 4, 8, 14, 235 });
    DrawRectangleLines((int)mm.x, (int)mm.y, (int)mm.width, (int)mm.height,
                       nf_fade(HUD_CYAN, 110));
    h->minimap = mm;   // remembered for click handling
    for (int i = 0; i < app->world.districtCount; i++) {
        const District *dd = &app->world.districts[i];
        f32 x0 = mm.x + dd->x0 / NF_WORLD_W * mm.width;
        f32 x1 = mm.x + dd->x1 / NF_WORLD_W * mm.width;
        Color col = corps_get(dd->corpIndex)->primary;
        DrawRectangle((int)x0, (int)mm.y + 2, (int)(x1 - x0), (int)mm.height - 4,
                      nf_fade(col, 70));
        if (app->env.districtLight[i] < 0.5f)
            DrawRectangle((int)x0, (int)mm.y + 2, (int)(x1 - x0), (int)mm.height - 4,
                          (Color){ 0, 0, 0, 140 });
    }
    WorldRect vr = cam_visible_rect(&app->cam, NF_PARALLAX_MAIN, w, ht);
    f32 vx0 = mm.x + nf_clampf(vr.x / NF_WORLD_W, 0.0f, 1.0f) * mm.width;
    f32 vx1 = mm.x + nf_clampf((vr.x + vr.w) / NF_WORLD_W, 0.0f, 1.0f) * mm.width;
    DrawRectangleLines((int)vx0, (int)mm.y + 1, (int)(vx1 - vx0) + 1, (int)mm.height - 2,
                       HUD_CYAN);

    // ---- toggle panel (right side) --------------------------------------------
    if (h->panelOpen) {
        Rectangle panel = hud_rect_toggle(app);
        f32 pw = panel.width;
        f32 px = panel.x, py = panel.y;
        DrawRectangle((int)panel.x, (int)panel.y, (int)panel.width, (int)panel.height,
                      HUD_PANEL2);
        hud_frame(panel, HUD_CYAN);

        f32 ix = px + 8.0f * ui, iw = pw - 16.0f * ui;
        f32 y = py + 10.0f * ui;

        section_header(h, ix, y, "SCENERY", ui);
        {
            const char *ls[NF_SCENERY_COUNT] = {
                "MEGACITY", "ORBITAL", "FOUNDRY", "CRYO", "HARBOR"
            };
            int as[NF_SCENERY_COUNT] = {
                HUD_ACT_SCENERY0, HUD_ACT_SCENERY1, HUD_ACT_SCENERY2,
                HUD_ACT_SCENERY3, HUD_ACT_SCENERY4,
            };
            bool ac[NF_SCENERY_COUNT];
            for (int k = 0; k < NF_SCENERY_COUNT; k++)
                ac[k] = scenery_current() == k;
            y = draw_button_row(h, ix, y + 24.0f * ui, iw, ls, as, ac,
                                NF_SCENERY_COUNT, ui);
        }
        section_header(h, ix, y, "TIME", ui);
        {
            const char *ls[5] = { "DAWN", "MIDDAY", "DUSK", "NIGHT", "AUTO" };
            int as[5] = { HUD_ACT_TOD_DAWN, HUD_ACT_TOD_MIDDAY, HUD_ACT_TOD_DUSK,
                          HUD_ACT_TOD_NIGHT, HUD_ACT_TOD_AUTO };
            bool ac[5] = { false, false, false, false, app->env.autoCycle };
            if (!app->env.autoCycle) ac[(int)app->env.tod] = true;
            y = draw_button_row(h, ix, y + 24.0f * ui, iw, ls, as, ac, 5, ui);
        }
        section_header(h, ix, y, "WEATHER", ui);
        {
            const char *ls[7] = { "CLEAR", "RAIN", "HEAVY", "ACID", "FOG", "SMOG", "STORM" };
            int as[7];
            bool ac[7];
            for (int k = 0; k < 7; k++) {
                as[k] = HUD_ACT_WX_CLEAR + k;
                ac[k] = (int)app->env.weather == k;
            }
            y = draw_button_row(h, ix, y + 24.0f * ui, iw, ls, as, ac, 7, ui);
        }
        section_header(h, ix, y, "SEASON", ui);
        {
            const char *ls[3] = { "SUMMER", "AUTUMN", "WINTER" };
            int as[3] = { HUD_ACT_SE_SUMMER, HUD_ACT_SE_AUTUMN, HUD_ACT_SE_WINTER };
            bool ac[3] = { false, false, false };
            ac[(int)app->env.season] = true;
            y = draw_button_row(h, ix, y + 24.0f * ui, iw, ls, as, ac, 3, ui);
        }
        section_header(h, ix, y, "FX", ui);
        {
            const char *ls[4] = { "GLOW", "CRT", "FPS", "BLACKOUT" };
            int as[4] = { HUD_ACT_GLOW, HUD_ACT_CRT, HUD_ACT_FPS, HUD_ACT_BLACKOUT };
            bool ac[4] = { app->env.glowOn, app->env.crtOn, app->showFps,
                           app->env.blackoutT > 0.0f };
            draw_button_row(h, ix, y + 24.0f * ui, iw, ls, as, ac, 4, ui);
        }
    }
}

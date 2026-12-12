// ---------------------------------------------------------------------------
// hud.c — the holographic HUD: readouts, news ticker, minimap, toggle panel,
// boot sequence, pause menu. Screen-space, drawn after the world. The
// simulation keeps running behind the pause overlay.
// ---------------------------------------------------------------------------
#include "hud.h"

#include "app.h"
#include "raylib.h"

#include <stdio.h>

#define HUD_CYAN   ((Color){ 90, 240, 255, 255 })
#define HUD_MAG    ((Color){ 255, 60, 180, 255 })
#define HUD_DIM    ((Color){ 70, 110, 130, 255 })
#define HUD_PANEL  ((Color){ 6, 10, 18, 200 })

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

static void add_button(Hud *h, Rectangle r, int act) {
    if (h->btnCount >= NF_HUD_MAX_BUTTONS) return;
    h->btn[h->btnCount] = r;
    h->btnAct[h->btnCount] = act;
    h->btnCount++;
}

static const char *tod_short(int act) {
    switch (act) {
    case HUD_ACT_TOD_DAWN: return "DAWN";
    case HUD_ACT_TOD_MIDDAY: return "MIDDAY";
    case HUD_ACT_TOD_DUSK: return "DUSK";
    case HUD_ACT_TOD_NIGHT: return "NIGHT";
    default: return "AUTO";
    }
}

static const char *wx_short(int act) {
    switch (act) {
    case HUD_ACT_WX_CLEAR: return "CLEAR";
    case HUD_ACT_WX_RAIN: return "RAIN";
    case HUD_ACT_WX_HEAVYRAIN: return "HEAVY";
    case HUD_ACT_WX_ACID: return "ACID";
    case HUD_ACT_WX_FOG: return "FOG";
    case HUD_ACT_WX_SMOG: return "SMOG";
    case HUD_ACT_WX_STORM: return "STORM";
    default: return "?";
    }
}

static const char *se_short(int act) {
    switch (act) {
    case HUD_ACT_SE_SUMMER: return "SUMMER";
    case HUD_ACT_SE_AUTUMN: return "AUTUMN";
    default: return "WINTER";
    }
}

static void apply_action(Hud *h, App *app, int act) {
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
    case HUD_ACT_SE_SUMMER: env_set_season(e, SE_SUMMER); break;
    case HUD_ACT_SE_AUTUMN: env_set_season(e, SE_AUTUMN); break;
    case HUD_ACT_SE_WINTER:  env_set_season(e, SE_WINTER); break;
    case HUD_ACT_GLOW:      e->glowOn = !e->glowOn; break;
    case HUD_ACT_CRT:       e->crtOn = !e->crtOn; break;
    case HUD_ACT_FPS:       app->showFps = !app->showFps; break;
    case HUD_ACT_BLACKOUT:  env_trigger_blackout(e, &app->world, &app->cam); break;
    case HUD_ACT_PAUSE_RESUME: h->paused = false; break;
    case HUD_ACT_QUIT:       app->quit = true; break;
    default: break;
    }
}

// ---------------------------------------------------------------------------
// Update: keys (ESC pause, H hide) and mouse (buttons, minimap).
void hud_update(Hud *h, App *app) {
    // buttons are registered during hud_draw; the rects from the previous
    // frame persist in h->btn/h->btnAct and are used for input here

    if (IsKeyPressed(KEY_ESCAPE)) {
        h->paused = !h->paused;
        h->mapDragging = false;
    }
    if (IsKeyPressed(KEY_H)) h->visible = !h->visible;

    Vector2 mouse = GetMousePosition();

    // hover feedback for the cursor
    h->hover = (Rectangle){ 0, 0, 0, 0 };
    if (h->visible) {
        for (int i = 0; i < h->btnCount; i++) {
            if (rect_contains(h->btn[i], mouse)) {
                h->hover = h->btn[i];
                break;
            }
        }
    }

    // clicks
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (h->paused) {
            // pause menu buttons only
            for (int i = 0; i < h->btnCount; i++) {
                if (h->btnAct[i] == HUD_ACT_PAUSE_RESUME ||
                    h->btnAct[i] == HUD_ACT_QUIT) {
                    if (rect_contains(h->btn[i], mouse))
                        apply_action(h, app, h->btnAct[i]);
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
// helpers: framed box, corner brackets, glitchy digits
static void hud_frame(Rectangle r, Color c) {
    DrawRectangleLines((int)r.x, (int)r.y, (int)r.width, (int)r.height,
                       nf_fade(c, 110));
    // corner brackets
    int cx[4] = { (int)r.x, (int)(r.x + r.width - 6), (int)r.x, (int)(r.x + r.width - 6) };
    int cy[4] = { (int)r.y, (int)r.y, (int)(r.y + r.height - 6), (int)(r.y + r.height - 6) };
    for (int k = 0; k < 4; k++)
        DrawRectangle(cx[k], cy[k], 6, 2, c);
    for (int k = 0; k < 4; k++)
        DrawRectangle(cx[k], cy[k], 2, 6, c);
}

static void draw_clock(const Hud *h, const Env *e, int x, int y) {
    (void)h;
    int hrs = (int)e->todClock % 24;
    int mins = (int)((e->todClock - (f32)hrs) * 60.0f) % 60;
    char digits[8];
    snprintf(digits, sizeof(digits), "%02d:%02d", hrs, mins);
    // flickering digit glitch: briefly swap one digit
    u32 gh = nf_hash_u32((u32)(e->todClock * 113.0f) & 0xffffu);
    if ((gh & 31u) < 2u) digits[gh % 5] = (char)('0' + (gh % 10));
    DrawText(digits, x, y, 22, HUD_CYAN);
}

static void draw_button(Hud *h, Rectangle r, const char *label, int act,
                        bool active) {
    Color base = active ? HUD_MAG : HUD_DIM;
    DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)r.height, HUD_PANEL);
    DrawRectangle((int)r.x, (int)r.y, 2, (int)r.height, base);
    DrawText(label, (int)r.x + 8, (int)r.y + 2, 12,
             active ? HUD_MAG : (Color){ 150, 200, 220, 230 });
    DrawRectangleLines((int)r.x, (int)r.y, (int)r.width, (int)r.height,
                       nf_fade(base, 120));
    add_button(h, r, act);
}

// ---------------------------------------------------------------------------
void hud_draw(Hud *h, App *app) {
    int w = app->screenW, ht = app->screenH;

    // scanning line sweeping across the HUD band
    if (h->visible) {
        f32 sy = fmodf(app->time * 60.0f, (f32)ht);
        DrawLine(0, (int)sy, w, (int)sy, (Color){ 90, 240, 255, 14 });
    }

    // ---- boot sequence ---------------------------------------------------
    if (h->bootT < 2.6f) {
        Rectangle br = { w * 0.5f - 240.0f, ht * 0.5f - 90.0f, 480.0f, 180.0f };
        DrawRectangle((int)br.x, (int)br.y, (int)br.width, (int)br.height,
                      (Color){ 2, 4, 10, 235 });
        hud_frame(br, HUD_CYAN);
        const char *lines[] = {
            "NEONFALL OS 2.7.13 // Faded Dream Project",
            "linking district power grids ......... OK",
            "waking corporate ad networks .......... OK",
            "calibrating rain probability matrix ... OK",
            "syncing ambient traffic fields ........ OK",
        };
        int nLines = (int)((h->bootT - 0.2f) / 0.42f);
        if (nLines < 0) nLines = 0;
        if (nLines > 5) nLines = 5;
        for (int i = 0; i < nLines; i++)
            DrawText(lines[i], (int)br.x + 20, (int)br.y + 18 + i * 22, 12,
                     (Color){ 150, 220, 235, 230 });
        // progress bar
        f32 p = nf_clampf(h->bootT / 2.4f, 0.0f, 1.0f);
        Rectangle pb = { br.x + 20, br.y + 150, br.width - 40, 8 };
        DrawRectangle((int)pb.x, (int)pb.y, (int)pb.width, (int)pb.height,
                      (Color){ 20, 40, 50, 255 });
        DrawRectangle((int)pb.x, (int)pb.y, (int)(pb.width * p), (int)pb.height,
                      HUD_CYAN);
        if (h->bootT > 2.4f)
            DrawText("ENTERING THE CITY", (int)br.x + 20, (int)br.y + 128, 12, HUD_MAG);
    }

    if (!h->visible) return;

    // ---- top-left: clock + seed -------------------------------------------
    Rectangle tl = { 8, 8, 190, 78 };
    DrawRectangle((int)tl.x, (int)tl.y, (int)tl.width, (int)tl.height, HUD_PANEL);
    hud_frame(tl, HUD_CYAN);
    draw_clock(h, &app->env, (int)tl.x + 10, (int)tl.y + 8);
    DrawText(TextFormat("SEED %llu", (unsigned long long)app->seed),
             (int)tl.x + 10, (int)tl.y + 36, 10, HUD_DIM);
    DrawText(TextFormat("CAM %.0f,%.0f  ZOOM %.2f", app->cam.x, app->cam.y,
                        app->cam.zoom),
             (int)tl.x + 10, (int)tl.y + 52, 10, (Color){ 150, 200, 220, 220 });

    // ---- top-right: environment readout -----------------------------------
    Rectangle tr = { w - 208, 8, 200, 62 };
    DrawRectangle((int)tr.x, (int)tr.y, (int)tr.width, (int)tr.height, HUD_PANEL);
    hud_frame(tr, HUD_CYAN);
    DrawText(TextFormat("TOD %-6s  WX %-7s", env_tod_name(&app->env),
                        env_weather_name(&app->env)),
             (int)tr.x + 10, (int)tr.y + 8, 11, (Color){ 150, 200, 220, 230 });
    DrawText(TextFormat("SEASON %-7s", env_season_name(&app->env)),
             (int)tr.x + 10, (int)tr.y + 24, 11, (Color){ 150, 200, 220, 230 });
    if (app->showFps)
        DrawText(TextFormat("%d FPS", GetFPS()), (int)tr.x + 10, (int)tr.y + 40,
                 11, HUD_CYAN);

    // ---- top-center: district + corp ---------------------------------------
    int di = world_district_at(&app->world, app->cam.x);
    const District *d = &app->world.districts[di];
    const Corp *c = corps_get(d->corpIndex);
    char dtxt[80];
    snprintf(dtxt, sizeof(dtxt), "%s // %s", d->name, c->name);
    int tw = MeasureText(dtxt, 13);
    Rectangle tc = { w * 0.5f - tw * 0.5f - 30, 8, (f32)tw + 60, 24 };
    DrawRectangle((int)tc.x, (int)tc.y, (int)tc.width, (int)tc.height, HUD_PANEL);
    hud_frame(tc, HUD_MAG);
    DrawText(dtxt, (int)tc.x + 24, (int)tc.y + 6, 13, HUD_MAG);
    corps_draw_logo(d->corpIndex, tc.x + 12, tc.y + 12, 14, c->primary, 1.0f);

    // ---- bottom: news ticker + minimap --------------------------------------
    // ticker
    Rectangle tick = { 8, (f32)ht - 66, (f32)w - 16, 16 };
    DrawRectangle((int)tick.x, (int)tick.y, (int)tick.width, (int)tick.height, HUD_PANEL);
    DrawText("NEWS", (int)tick.x + 4, (int)tick.y + 3, 10, HUD_MAG);
    const char *head = app->bills->headline;
    f32 hw = (f32)MeasureText(head, 10);
    f32 off = fmodf(app->time * 60.0f, hw + tick.width - 60.0f);
    BeginScissorMode((int)tick.x + 34, (int)tick.y, (int)tick.width - 38, (int)tick.height);
    DrawText(head, (int)(tick.x + tick.width - off), (int)tick.y + 3, 10,
             (Color){ 160, 220, 235, 230 });
    EndScissorMode();

    // minimap: whole world, district colors by corp, viewport rect
    Rectangle mm = { 8, (f32)ht - 44, (f32)w - 16, 26 };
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
        // blackout flicker on the minimap
        if (app->env.districtLight[i] < 0.5f)
            DrawRectangle((int)x0, (int)mm.y + 2, (int)(x1 - x0), (int)mm.height - 4,
                          (Color){ 0, 0, 0, 140 });
    }
    // viewport rectangle
    WorldRect vr = cam_visible_rect(&app->cam, NF_PARALLAX_MAIN, w, ht);
    f32 vx0 = mm.x + nf_clampf(vr.x / NF_WORLD_W, 0.0f, 1.0f) * mm.width;
    f32 vx1 = mm.x + nf_clampf((vr.x + vr.w) / NF_WORLD_W, 0.0f, 1.0f) * mm.width;
    DrawRectangleLines((int)vx0, (int)mm.y + 1, (int)(vx1 - vx0) + 1, (int)mm.height - 2,
                       HUD_CYAN);
    // ---- toggle panel (right side) -------------------------------------------
    if (h->panelOpen) {
        f32 px = (f32)w - 190, py = 84;
        Rectangle panel = { px, py, 182, 320 };
        DrawRectangle((int)panel.x, (int)panel.y, (int)panel.width, (int)panel.height,
                      (Color){ 3, 6, 12, 215 });
        hud_frame(panel, HUD_CYAN);
        DrawText("ATMOSPHERE", (int)px + 8, (int)py + 4, 11, HUD_MAG);
            // tod: 5 buttons in a 3-column grid
        for (int k = 0; k < 5; k++) {
            Rectangle r = { px + 6 + (k % 3) * 57, py + 18 + (k / 3) * 17, 55, 15 };
            int act = HUD_ACT_TOD_DAWN + k;
            bool active = (k < 4 && !app->env.autoCycle && (int)app->env.tod == k) ||
                          (k == 4 && app->env.autoCycle);
            draw_button(h, r, tod_short(act), act, active);
        }
        DrawText("WEATHER", (int)px + 8, (int)py + 56, 11, HUD_MAG);
        for (int k = 0; k < 7; k++) {
            Rectangle r = { px + 6 + (k % 3) * 57, py + 36 + (k / 3) * 17, 55, 15 };
            int act = HUD_ACT_WX_CLEAR + k;
            draw_button(h, r, wx_short(act), act, (int)app->env.weather == k);
        }
        DrawText("SEASON", (int)px + 8, (int)py + 4 + 94, 11, HUD_MAG);
        for (int k = 0; k < 3; k++) {
            Rectangle r = { px + 6 + (k % 3) * 57, py + 112 + (k / 3) * 17, 55, 15 };
            int act = HUD_ACT_SE_SUMMER + k;
            draw_button(h, r, se_short(act), act, (int)app->env.season == k);
        }
        DrawText("FX", (int)px + 8, (int)py + 152, 11, HUD_MAG);
        const char *fxLabels[4] = { "GLOW", "CRT", "FPS", "BLACKOUT" };
        bool fxAct[4];
        fxAct[0] = app->env.glowOn;
        fxAct[1] = app->env.crtOn;
        fxAct[2] = app->showFps;
        fxAct[3] = app->env.blackoutT > 0.0f;
        for (int k = 0; k < 4; k++) {
            Rectangle r = { px + 6 + (k % 3) * 57, py + 170 + (k / 3) * 17, 55, 15 };
            int act = HUD_ACT_GLOW + k;
            draw_button(h, r, fxLabels[k], act, fxAct[k]);
        }
        DrawText("[H] hide HUD  [ESC] menu", (int)px + 8, (int)py + 212, 9, HUD_DIM);
    }

    // ---- pause menu ----------------------------------------------------------
    if (h->paused) {
        DrawRectangle(0, 0, w, ht, (Color){ 2, 3, 8, 150 });
        Rectangle pr = { w * 0.5f - 150.0f, ht * 0.5f - 110.0f, 300.0f, 220.0f };
        DrawRectangle((int)pr.x, (int)pr.y, (int)pr.width, (int)pr.height,
                      (Color){ 4, 8, 16, 240 });
        hud_frame(pr, HUD_MAG);
        DrawText("NEONFALL // PAUSED VIEW", (int)pr.x + 18, (int)pr.y + 16, 13, HUD_MAG);
        DrawText("the city keeps running", (int)pr.x + 18, (int)pr.y + 34, 10, HUD_DIM);
        Rectangle rb = { pr.x + 18, pr.y + 60, pr.width - 36, 26 };
        draw_button((Hud *)h, rb, "RESUME", HUD_ACT_PAUSE_RESUME, false);
        Rectangle qb = { pr.x + 18, pr.y + 94, pr.width - 36, 26 };
        draw_button((Hud *)h, qb, "QUIT", HUD_ACT_QUIT, false);
        const char *help[] = {
            "edge of screen / WASD / drag .. pan",
            "wheel ........................ zoom",
            "1-5 tod   6-0,-,= weather",
            "Z/X/C seasons   G glow  V CRT",
            "B blackout  F fps  H hud",
        };
        for (int i = 0; i < 5; i++)
            DrawText(help[i], (int)pr.x + 18, (int)pr.y + 132 + i * 16, 10,
                     (Color){ 150, 200, 220, 210 });
    }
}

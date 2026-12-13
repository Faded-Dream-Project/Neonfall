// ---------------------------------------------------------------------------
// settings.c — v10: defaults, INI persistence, live apply. See settings.h.
// ---------------------------------------------------------------------------
#include "raylib.h"
#include "settings.h"
#include "app.h"
#include "scenery.h"
#include "environment.h"
#include "camera.h"
#include "hud.h"
#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

Settings g_settings;

const int SETTINGS_FPS_LIMITS[9] = { 30, 60, 90, 120, 144, 165, 240, -1, 0 };
// -1 = monitor refresh, 0 = unlimited (SetTargetFPS(0))

int settings_fps_limit_value(int idx) {
    if (idx < 0 || idx > 8) idx = 7;
    if (SETTINGS_FPS_LIMITS[idx] == -1) {
        int r = GetMonitorRefreshRate(GetCurrentMonitor());
        return r > 0 ? r : 60;   // fall back to 60 if unknown
    }
    return SETTINGS_FPS_LIMITS[idx];
}

void settings_defaults(Settings *s) {
    memset(s, 0, sizeof(*s));
    s->version = 1;
    s->windowMode = WIN_WINDOWED;
    s->resolutionIdx = 2;
    s->vsync = true;
    s->fpsLimitIdx = 7;                 // monitor refresh

    s->particleDensity = 3;
    s->glow = true;
    s->crt = true;
    s->hazeQuality = 1;
    s->carDensity = 100;
    s->pedDensity = 100;
    s->adDensity = 1;
    s->shadows = true;
    s->parallax = 1.0f;

    s->edgeSpeed = NF_EDGE_MAX_SPEED;
    s->edgeZone = 56;
    s->edgeScroll = true;
    s->zoomSpeed = 1.0f;
    s->minZoom = NF_ZOOM_MIN;
    s->maxZoom = NF_ZOOM_MAX;
    s->camSmoothing = 6.0f;
    s->invertDrag = false;
    s->cursorSize = 1.0f;
    s->cursorTrail = true;

    s->hudScale = 1.0f;
    s->hudOpacity = 1.0f;
    s->showClock = true;
    s->showFps = true;
    s->showDrawStats = true;
    s->showMinimap = true;
    s->showTicker = true;
    s->showCoords = true;
    s->tickerSpeed = 1.0f;

    s->defaultScenery = -1;             // -1 = keep the boot scenery
    s->todCycleSpeed = 1.0f;
    s->defaultWeather = -1;             // -1 = keep the boot weather
    s->defaultSeason = -1;              // -1 = keep the boot season
    s->weatherIntensity = 1.0f;
    s->lightning = true;

    s->seed = 0;                        // 0 = keep the --seed/--random choice
}

const char *settings_path(void) {
    static char path[512];
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = ".";
    snprintf(path, sizeof(path), "%s/.config/neonfall/settings.ini", home);
    return path;
}

static const char *bool_str(bool b) { return b ? "true" : "false"; }
static bool parse_bool(const char *v, bool dflt) {
    if (!v[0]) return dflt;
    return strcmp(v, "1") == 0 || strcmp(v, "true") == 0 ||
           strcmp(v, "on") == 0 || strcmp(v, "yes") == 0;
}
static int parse_int(const char *v, int dflt) {
    if (!v[0]) return dflt;
    return atoi(v);
}
static f32 parse_f32(const char *v, f32 dflt) {
    if (!v[0]) return dflt;
    f32 out = (f32)atof(v);
    return out == 0.0f && v[0] != '0' ? dflt : out;
}

void settings_load(void) {
    settings_defaults(&g_settings);
    FILE *f = fopen(settings_path(), "r");
    if (!f) return;                     // missing file = defaults
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        // strip newline + comments
        char *nl = strchr(line, '\n');
        if (nl) *nl = 0;
        char *hash = strchr(line, '#');
        if (hash) *hash = 0;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *key = line, *val = eq + 1;
        while (*key == ' ' || *key == '\t') key++;
        while (*val == ' ' || *val == '\t') val++;

        // per-key parse: a bad/unknown value falls back to the default that
        // settings_defaults() already wrote into g_settings
        Settings *s = &g_settings;
        if      (!strcmp(key, "version"))       s->version = parse_int(val, 1);
        else if (!strcmp(key, "windowMode"))    s->windowMode = parse_int(val, WIN_WINDOWED);
        else if (!strcmp(key, "resolutionIdx")) s->resolutionIdx = parse_int(val, 2);
        else if (!strcmp(key, "vsync"))         s->vsync = parse_bool(val, true);
        else if (!strcmp(key, "fpsLimitIdx"))   s->fpsLimitIdx = parse_int(val, 7);
        else if (!strcmp(key, "particleDensity")) s->particleDensity = parse_int(val, 3);
        else if (!strcmp(key, "glow"))          s->glow = parse_bool(val, true);
        else if (!strcmp(key, "crt"))           s->crt = parse_bool(val, true);
        else if (!strcmp(key, "hazeQuality"))   s->hazeQuality = parse_int(val, 1);
        else if (!strcmp(key, "carDensity"))    s->carDensity = parse_int(val, 100);
        else if (!strcmp(key, "pedDensity"))    s->pedDensity = parse_int(val, 100);
        else if (!strcmp(key, "adDensity"))     s->adDensity = parse_int(val, 1);
        else if (!strcmp(key, "shadows"))       s->shadows = parse_bool(val, true);
        else if (!strcmp(key, "parallax"))      s->parallax = parse_f32(val, 1.0f);
        else if (!strcmp(key, "edgeSpeed"))     s->edgeSpeed = parse_f32(val, NF_EDGE_MAX_SPEED);
        else if (!strcmp(key, "edgeZone"))      s->edgeZone = parse_int(val, 56);
        else if (!strcmp(key, "edgeScroll"))    s->edgeScroll = parse_bool(val, true);
        else if (!strcmp(key, "zoomSpeed"))     s->zoomSpeed = parse_f32(val, 1.0f);
        else if (!strcmp(key, "minZoom"))       s->minZoom = parse_f32(val, NF_ZOOM_MIN);
        else if (!strcmp(key, "maxZoom"))       s->maxZoom = parse_f32(val, NF_ZOOM_MAX);
        else if (!strcmp(key, "camSmoothing"))  s->camSmoothing = parse_f32(val, 6.0f);
        else if (!strcmp(key, "invertDrag"))    s->invertDrag = parse_bool(val, false);
        else if (!strcmp(key, "cursorSize"))    s->cursorSize = parse_f32(val, 1.0f);
        else if (!strcmp(key, "cursorTrail"))   s->cursorTrail = parse_bool(val, true);
        else if (!strcmp(key, "hudScale"))      s->hudScale = parse_f32(val, 1.0f);
        else if (!strcmp(key, "hudOpacity"))    s->hudOpacity = parse_f32(val, 1.0f);
        else if (!strcmp(key, "showClock"))     s->showClock = parse_bool(val, true);
        else if (!strcmp(key, "showFps"))       s->showFps = parse_bool(val, true);
        else if (!strcmp(key, "showDrawStats")) s->showDrawStats = parse_bool(val, true);
        else if (!strcmp(key, "showMinimap"))   s->showMinimap = parse_bool(val, true);
        else if (!strcmp(key, "showTicker"))    s->showTicker = parse_bool(val, true);
        else if (!strcmp(key, "showCoords"))    s->showCoords = parse_bool(val, true);
        else if (!strcmp(key, "tickerSpeed"))   s->tickerSpeed = parse_f32(val, 1.0f);
        else if (!strcmp(key, "defaultScenery")) s->defaultScenery = parse_int(val, -1);
        else if (!strcmp(key, "todCycleSpeed")) s->todCycleSpeed = parse_f32(val, 1.0f);
        else if (!strcmp(key, "defaultWeather")) s->defaultWeather = parse_int(val, -1);
        else if (!strcmp(key, "defaultSeason")) s->defaultSeason = parse_int(val, -1);
        else if (!strcmp(key, "weatherIntensity")) s->weatherIntensity = parse_f32(val, 1.0f);
        else if (!strcmp(key, "lightning"))     s->lightning = parse_bool(val, true);
        else if (!strcmp(key, "seed"))          s->seed = parse_int(val, 0);
        // unknown keys: silently skipped
    }
    fclose(f);

    // range clamps: never trust the file
    Settings *s = &g_settings;
    if (s->windowMode < 0 || s->windowMode > 2) s->windowMode = WIN_WINDOWED;
    if (s->resolutionIdx < 0 || s->resolutionIdx > 15) s->resolutionIdx = 2;
    if (s->fpsLimitIdx < 0 || s->fpsLimitIdx > 8) s->fpsLimitIdx = 7;
    if (s->particleDensity < 0 || s->particleDensity > 3) s->particleDensity = 3;
    if (s->hazeQuality < 0 || s->hazeQuality > 2) s->hazeQuality = 1;
    if (s->carDensity < 0 || s->carDensity > 100) s->carDensity = 100;
    if (s->pedDensity < 0 || s->pedDensity > 100) s->pedDensity = 100;
    if (s->adDensity < 0 || s->adDensity > 2) s->adDensity = 1;
    if (s->parallax < 0.5f || s->parallax > 1.5f) s->parallax = 1.0f;
    if (s->edgeSpeed < 200.0f || s->edgeSpeed > 6000.0f) s->edgeSpeed = NF_EDGE_MAX_SPEED;
    if (s->edgeZone < 8 || s->edgeZone > 200) s->edgeZone = 56;
    if (s->zoomSpeed < 0.25f || s->zoomSpeed > 4.0f) s->zoomSpeed = 1.0f;
    if (s->minZoom < 0.1f || s->minZoom > 1.0f) s->minZoom = NF_ZOOM_MIN;
    if (s->maxZoom < 1.5f || s->maxZoom > 6.0f) s->maxZoom = NF_ZOOM_MAX;
    if (s->camSmoothing < 1.0f || s->camSmoothing > 14.0f) s->camSmoothing = 6.0f;
    if (s->cursorSize < 0.5f || s->cursorSize > 2.5f) s->cursorSize = 1.0f;
    if (s->hudScale < 0.75f || s->hudScale > 1.5f) s->hudScale = 1.0f;
    if (s->hudOpacity < 0.3f || s->hudOpacity > 1.0f) s->hudOpacity = 1.0f;
    if (s->tickerSpeed < 0.25f || s->tickerSpeed > 4.0f) s->tickerSpeed = 1.0f;
    if (s->defaultScenery < -1 || s->defaultScenery > 4) s->defaultScenery = -1;
    if (s->todCycleSpeed < 0.0f || s->todCycleSpeed > 8.0f) s->todCycleSpeed = 1.0f;
    if (s->defaultWeather < -1 || s->defaultWeather >= WX_COUNT) s->defaultWeather = -1;
    if (s->defaultSeason < -1 || s->defaultSeason >= SE_COUNT) s->defaultSeason = -1;
    if (s->weatherIntensity < 0.0f || s->weatherIntensity > 1.5f) s->weatherIntensity = 1.0f;
}

void settings_save(void) {
    // create ~/.config/neonfall/ if missing (no sudo, no crash on failure)
    char dir[512];
    snprintf(dir, sizeof(dir), "%s/.config", getenv("HOME") ? getenv("HOME") : ".");
    mkdir(dir, 0755);
    snprintf(dir, sizeof(dir), "%s/.config/neonfall", getenv("HOME") ? getenv("HOME") : ".");
    mkdir(dir, 0755);

    FILE *f = fopen(settings_path(), "w");
    if (!f) return;
    const Settings *s = &g_settings;
    fprintf(f, "# Neonfall settings (v%d) — rewritten by the settings menu\n", s->version);
    fprintf(f, "[display]\n");
    fprintf(f, "windowMode=%d\n", s->windowMode);
    fprintf(f, "resolutionIdx=%d\n", s->resolutionIdx);
    fprintf(f, "vsync=%s\n", bool_str(s->vsync));
    fprintf(f, "fpsLimitIdx=%d\n", s->fpsLimitIdx);
    fprintf(f, "[quality]\n");
    fprintf(f, "particleDensity=%d\n", s->particleDensity);
    fprintf(f, "glow=%s\n", bool_str(s->glow));
    fprintf(f, "crt=%s\n", bool_str(s->crt));
    fprintf(f, "hazeQuality=%d\n", s->hazeQuality);
    fprintf(f, "carDensity=%d\n", s->carDensity);
    fprintf(f, "pedDensity=%d\n", s->pedDensity);
    fprintf(f, "adDensity=%d\n", s->adDensity);
    fprintf(f, "shadows=%s\n", bool_str(s->shadows));
    fprintf(f, "parallax=%.2f\n", s->parallax);
    fprintf(f, "[camera]\n");
    fprintf(f, "edgeSpeed=%.0f\n", s->edgeSpeed);
    fprintf(f, "edgeZone=%d\n", s->edgeZone);
    fprintf(f, "edgeScroll=%s\n", bool_str(s->edgeScroll));
    fprintf(f, "zoomSpeed=%.2f\n", s->zoomSpeed);
    fprintf(f, "minZoom=%.2f\n", s->minZoom);
    fprintf(f, "maxZoom=%.2f\n", s->maxZoom);
    fprintf(f, "camSmoothing=%.2f\n", s->camSmoothing);
    fprintf(f, "invertDrag=%s\n", bool_str(s->invertDrag));
    fprintf(f, "cursorSize=%.2f\n", s->cursorSize);
    fprintf(f, "cursorTrail=%s\n", bool_str(s->cursorTrail));
    fprintf(f, "[hud]\n");
    fprintf(f, "hudScale=%.2f\n", s->hudScale);
    fprintf(f, "hudOpacity=%.2f\n", s->hudOpacity);
    fprintf(f, "showClock=%s\n", bool_str(s->showClock));
    fprintf(f, "showFps=%s\n", bool_str(s->showFps));
    fprintf(f, "showDrawStats=%s\n", bool_str(s->showDrawStats));
    fprintf(f, "showMinimap=%s\n", bool_str(s->showMinimap));
    fprintf(f, "showTicker=%s\n", bool_str(s->showTicker));
    fprintf(f, "showCoords=%s\n", bool_str(s->showCoords));
    fprintf(f, "tickerSpeed=%.2f\n", s->tickerSpeed);
    fprintf(f, "[atmosphere]\n");
    fprintf(f, "defaultScenery=%d\n", s->defaultScenery);
    fprintf(f, "todCycleSpeed=%.2f\n", s->todCycleSpeed);
    fprintf(f, "defaultWeather=%d\n", s->defaultWeather);
    fprintf(f, "defaultSeason=%d\n", s->defaultSeason);
    fprintf(f, "weatherIntensity=%.2f\n", s->weatherIntensity);
    fprintf(f, "lightning=%s\n", bool_str(s->lightning));
    fprintf(f, "[world]\n");
    fprintf(f, "seed=%d\n", s->seed);
    fclose(f);
}

void settings_apply(App *app) {
    const Settings *s = &g_settings;
    Env *e = &app->env;
    bool winReady = IsWindowReady();

    // window / frame pacing (the pure-CPU selftest has no window: quality
    // and atmosphere below always apply, the window parts are skipped)
    if (winReady) {
    if (s->vsync) SetWindowState(FLAG_VSYNC_HINT);
    else ClearWindowState(FLAG_VSYNC_HINT);
    SetTargetFPS(settings_fps_limit_value(s->fpsLimitIdx));
    if (s->windowMode == WIN_FULLSCREEN) {
        if (!IsWindowFullscreen()) {
            SetWindowSize(GetMonitorWidth(GetCurrentMonitor()),
                          GetMonitorHeight(GetCurrentMonitor()));
            ToggleFullscreen();
        }
    } else if (IsWindowFullscreen()) {
        ToggleFullscreen();
        if (s->windowMode == WIN_WINDOWED)
            SetWindowSize(NF_WINDOW_W, NF_WINDOW_H);
    }
    if (s->windowMode == WIN_WINDOWED && !IsWindowFullscreen()) {
        static const int RES[3][2] = { { 1280, 720 }, { 1600, 900 }, { 1920, 1080 } };
        if (s->resolutionIdx >= 0 && s->resolutionIdx < 3)
            SetWindowSize(RES[s->resolutionIdx][0], RES[s->resolutionIdx][1]);
    }
    if (s->windowMode == WIN_BORDERLESS) {
        SetWindowState(FLAG_WINDOW_UNDECORATED);
        int mx = GetMonitorWidth(GetCurrentMonitor());
        int my = GetMonitorHeight(GetCurrentMonitor());
        SetWindowPosition(0, 0);
        SetWindowSize(mx, my);
    } else {
        ClearWindowState(FLAG_WINDOW_UNDECORATED);
    }
    }   // end of the winReady window section

    // quality
    fprintf(stderr, "APPLY glow=%d -> env=%p\n", s->glow, (void *)e);
    e->glowOn = s->glow;
    e->crtOn = s->crt;

    // atmosphere defaults (applied at boot and when the user picks them)
    if (s->defaultScenery >= 0 && scenery_current() != s->defaultScenery)
        app_switch_scenery(app, s->defaultScenery);
    if ((int)s->defaultWeather >= 0 && (int)e->weather != s->defaultWeather)
        env_set_weather(e, (WeatherId)s->defaultWeather);
    if ((int)s->defaultSeason >= 0 && (int)e->season != s->defaultSeason)
        env_set_season(e, (SeasonId)s->defaultSeason);
}

void settings_reset_defaults(App *app) {
    settings_defaults(&g_settings);
    settings_apply(app);
    settings_save();
}

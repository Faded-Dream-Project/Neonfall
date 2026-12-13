// ---------------------------------------------------------------------------
// settings.h — v10: user settings, persisted in ~/.config/neonfall/settings.ini.
//
// Every knob the owner asked for lives here; the menu (menu.c) edits the
// struct, settings_apply() pushes values into the live systems (raylib window
// flags, env, camera, cursor, HUD, traffic/people/ad density), and the
// hot-path getters (nf_st_*) are read directly inside the draw/update loops.
// Load never crashes: unknown keys are skipped, bad values fall back to the
// default for that key, and a corrupt file yields plain defaults.
// ---------------------------------------------------------------------------
#ifndef NF_SETTINGS_H
#define NF_SETTINGS_H

#include "util.h"

typedef struct App App;   // defined in app.h

typedef enum {
    WIN_WINDOWED = 0,
    WIN_BORDERLESS,
    WIN_FULLSCREEN,
} WindowMode;

typedef struct Settings {
    int version;                    // INI schema version

    // DISPLAY
    int  windowMode;                // WindowMode
    int  resolutionIdx;             // index into the fullscreen/windowed list
    bool vsync;
    int  fpsLimitIdx;               // index into SETTINGS_FPS_LIMITS

    // QUALITY
    int  particleDensity;           // 0 off, 1 low, 2 med, 3 high
    bool glow;
    bool crt;
    int  hazeQuality;               // 0 low, 1 med, 2 high
    int  carDensity;                // 0..100 %
    int  pedDensity;                // 0..100 %
    int  adDensity;                 // 0 low, 1 normal, 2 high
    bool shadows;
    f32  parallax;                  // 0.5..1.5 multiplier on layer offsets

    // CAMERA / CONTROLS
    f32  edgeSpeed;                 // world px/s at the very edge
    int  edgeZone;                  // screen px
    bool edgeScroll;
    f32  zoomSpeed;                 // wheel steps/s equivalent
    f32  minZoom, maxZoom;
    f32  camSmoothing;              // exp approach rate 1..14 /s
    bool invertDrag;
    f32  cursorSize;
    bool cursorTrail;

    // HUD
    f32  hudScale;                  // 0.75..1.5
    f32  hudOpacity;                // 0.3..1.0
    bool showClock, showFps, showDrawStats, showMinimap, showTicker, showCoords;
    f32  tickerSpeed;               // 0.25..4.0 multiplier

    // ATMOSPHERE
    int  defaultScenery;            // 0..4
    f32  todCycleSpeed;             // 0 = off (frozen auto cycle)
    int  defaultWeather;            // WX_*
    int  defaultSeason;             // SE_*
    f32  weatherIntensity;          // 0..1.5 multiplier on rain/snow/fog
    bool lightning;

    // SEED/WORLD
    int  seed;                      // 0 = keep the --seed/--random choice
} Settings;

extern Settings g_settings;

// the FPS limit selector (idx 0..8); -1 = monitor refresh (default)
extern const int SETTINGS_FPS_LIMITS[9];
int settings_fps_limit_value(int idx);          // resolved value (monitor → GetMonitorRefreshRate)

void settings_defaults(Settings *s);
void settings_load(void);                       // read the INI, per-key fallback
void settings_save(void);                       // write the INI (creates dirs)
const char *settings_path(void);                // ~/.config/neonfall/settings.ini
void settings_apply(App *app);                  // push into live systems
void settings_reset_defaults(App *app);         // defaults + apply + save

// hot-path getters (draw/update loops read these every frame)
static inline f32  nf_st_particles(void)   { return (f32)g_settings.particleDensity / 3.0f; }
static inline bool nf_st_shadows(void)     { return g_settings.shadows; }
static inline f32  nf_st_parallax(void)    { return g_settings.parallax; }
static inline f32  nf_st_cars(void)        { return (f32)g_settings.carDensity / 100.0f; }
static inline f32  nf_st_peds(void)        { return (f32)g_settings.pedDensity / 100.0f; }
static inline f32  nf_st_ads(void)         { return g_settings.adDensity == 0 ? 0.55f : g_settings.adDensity == 1 ? 1.0f : 1.45f; }
static inline f32  nf_st_hud_scale(void)   { return g_settings.hudScale; }
static inline f32  nf_st_hud_opacity(void) { return g_settings.hudOpacity; }
static inline f32  nf_st_ticker_speed(void){ return g_settings.tickerSpeed; }
static inline f32  nf_st_cursor_size(void) { return g_settings.cursorSize; }
static inline bool nf_st_cursor_trail(void){ return g_settings.cursorTrail; }
static inline f32  nf_st_edge_speed(void)  { return g_settings.edgeSpeed; }
static inline int  nf_st_edge_zone(void)   { return g_settings.edgeZone; }
static inline bool nf_st_edge_on(void)     { return g_settings.edgeScroll; }
static inline f32  nf_st_zoom_speed(void)  { return g_settings.zoomSpeed; }
static inline f32  nf_st_min_zoom(void)    { return g_settings.minZoom; }
static inline f32  nf_st_max_zoom(void)    { return g_settings.maxZoom; }
static inline f32  nf_st_smoothing(void)   { return g_settings.camSmoothing; }
static inline bool nf_st_invert_drag(void) { return g_settings.invertDrag; }
static inline f32  nf_st_tod_speed(void)   { return g_settings.todCycleSpeed; }
static inline f32  nf_st_wx_intensity(void){ return g_settings.weatherIntensity; }
static inline bool nf_st_lightning(void)   { return g_settings.lightning; }
static inline int  nf_st_haze(void)        { return g_settings.hazeQuality; }

#endif // NF_SETTINGS_H

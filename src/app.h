// ---------------------------------------------------------------------------
// app.h — the central App struct: every subsystem owns state in here and
// receives it by pointer, no globals.
// ---------------------------------------------------------------------------
#ifndef NF_APP_H
#define NF_APP_H

#include "util.h"
#include "config.h"
#include "camera.h"
#include "cursor.h"
#include "traffic.h"
#include "people.h"
#include "billboards.h"
#include "environment.h"
#include "hud.h"
#include "world.h"

// Debug: NF_DEBUG_INPUT=1 prints per-second input state (test rig only).
#ifdef NF_DEBUG_INPUT
#define NFDBG(...) printf(__VA_ARGS__)
#else
#define NFDBG(...) ((void)0)
#endif

typedef struct App {
    u64 seed;               // world seed (fixed default; --seed/--random)
    f32 time;               // seconds of simulated time (frozen while paused)
    f32 uiTime;             // seconds of UI time (always advances)
    f32 dt;                 // last frame delta (clamped)
    int screenW, screenH;

    bool quit;
    bool showFps;

    CameraState cam;
    CursorState cursor;
    Traffic *traffic;
    People *people;
    Billboards *bills;
    Env env;
    Hud hud;
    World world;

    // --- self-test harness (--selftest FRAMES OUTDIR) ----------------------
    int  selftestFrames;    // <0 = run forever
    int  selftestShotEvery; // take a screenshot every N frames
    char selftestDir[256];
    bool debugInput;         // --debug-input: log mouse/key/wheel state
    bool debugButtons;       // --debug-buttons: dump HUD button rects (test rig)
    bool noTour;             // --no-tour: plain selftest (no scripted env tour)
    bool budgetTest;         // --selftest-budget: zoom 0.35 + heavy weather run
    int  sceneryStart;       // --scenery N: initial scenery index
    f32  camX, camY, camZ;   // --cam X Y Z: pinned camera for screenshots
    int winW, winH;          // --window W H override (0 = default)
    char shotsDir[256];      // --selftest-shots DIR: owner-review set, then exit
    bool mouseSettingsTest;  // --selftest-mouse-settings: drive the menu
} App;

// switch scenery AND regenerate the world + ads from the same seed
// (keys 1-5, HUD buttons, selftests — see main.c)
void app_switch_scenery(App *app, int idx);

#endif // NF_APP_H

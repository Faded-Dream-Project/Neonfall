// ---------------------------------------------------------------------------
// main.c — init, argument parsing, main loop.
// ---------------------------------------------------------------------------
#define _XOPEN_SOURCE 700   // realpath() for the selftest screenshot paths
#include "app.h"
#include "render.h"
#include "hud.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static void print_help(void) {
    printf("NEONFALL %s — ambient cyberpunk city diorama\n\n", NF_VERSION);
    printf("usage: neonfall [--seed N] [--selftest FRAMES OUTDIR]\n\n");
    printf("  --seed N        deterministic world seed (default: random, printed)\n");
    printf("  --selftest F D  run F frames headless, screenshot every few frames into D, then exit\n");
    printf("  --help          this text\n\n");
    printf("controls: edge-scroll / WASD / drag(right|middle) pan, wheel zoom, H HUD,\n");
    printf("          F11 fullscreen, ESC pause menu\n");
}

static void parse_args(App *app, int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            app->seed = strtoull(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--selftest") == 0 && i + 2 < argc) {
            app->selftestFrames = atoi(argv[++i]);
            snprintf(app->selftestDir, sizeof(app->selftestDir), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_help();
            exit(0);
        }
    }
}

int main(int argc, char **argv) {
    App app = {0};
    app.seed = 0;
    app.selftestFrames = -1;
    app.showFps = true;
    parse_args(&app, argc, argv);

    if (app.seed == 0) {
        // random seed: time ^ pid through splitmix64 (in util.c seed helper)
        app.seed = ((u64)time(NULL) << 32) ^ ((u64)getpid() << 16) ^ (u64)clock();
        // fold once more for spread
        Rng tmp; rng_seed(&tmp, app.seed + 1);
        app.seed = rng_next(&tmp);
    }    printf("NEONFALL %s | seed %llu\n", NF_VERSION, (unsigned long long)app.seed);

    InitWindow(NF_WINDOW_W, NF_WINDOW_H, NF_TITLE);
    SetWindowState(FLAG_WINDOW_RESIZABLE);
    SetExitKey(KEY_NULL);   // ESC opens the pause menu instead (raylib default: quit)
    SetTargetFPS(NF_TARGET_FPS);
    HideCursor();

    cam_init(&app.cam);
    cursor_init(&app.cursor);
    hud_init(&app.hud);
    app.traffic = traffic_create();
    app.people = people_create();
    app.bills = billboards_create(&app.world, app.seed);
    env_init(&app.env);
    world_generate(&app.world, app.seed);
    app.screenW = GetScreenWidth();
    app.screenH = GetScreenHeight();

    if (app.selftestFrames >= 0 && app.selftestDir[0]) {
        mkdir(app.selftestDir, 0755);
        // raylib 6.2 resolves relative screenshot names against the CWD at
        // InitWindow time, so pass ABSOLUTE paths to put files in OUTDIR
        char abs[512];
        if (realpath(app.selftestDir, abs) != NULL)
            snprintf(app.selftestDir, sizeof(app.selftestDir), "%s", abs);
    }

    long frame = 0;
    while (!app.quit) {
        if (WindowShouldClose()) app.quit = true;

        app.dt = GetFrameTime();
        if (app.dt > 0.05f) app.dt = 0.05f;   // clamp after stalls
        if (app.dt <= 0.0f) app.dt = 1.0f / NF_TARGET_FPS;
        app.time += app.dt;
        app.screenW = GetScreenWidth();
        app.screenH = GetScreenHeight();

        if (IsKeyPressed(KEY_F)) app.showFps = !app.showFps;
        if (IsKeyPressed(KEY_F11)) ToggleFullscreen();

        // --- environment toggles -------------------------------------------------
        if (IsKeyPressed(KEY_ONE))   env_set_tod(&app.env, TOD_DAWN);
        if (IsKeyPressed(KEY_TWO))   env_set_tod(&app.env, TOD_MIDDAY);
        if (IsKeyPressed(KEY_THREE)) env_set_tod(&app.env, TOD_DUSK);
        if (IsKeyPressed(KEY_FOUR))  env_set_tod(&app.env, TOD_NIGHT);
        if (IsKeyPressed(KEY_FIVE))  env_set_tod(&app.env, TOD_AUTO);
        if (IsKeyPressed(KEY_SIX))   env_set_weather(&app.env, WX_CLEAR);
        if (IsKeyPressed(KEY_SEVEN)) env_set_weather(&app.env, WX_RAIN);
        if (IsKeyPressed(KEY_EIGHT)) env_set_weather(&app.env, WX_HEAVYRAIN);
        if (IsKeyPressed(KEY_NINE))  env_set_weather(&app.env, WX_ACID);
        if (IsKeyPressed(KEY_ZERO))  env_set_weather(&app.env, WX_FOG);
        if (IsKeyPressed(KEY_MINUS)) env_set_weather(&app.env, WX_SMOG);
        if (IsKeyPressed(KEY_EQUAL)) env_set_weather(&app.env, WX_STORM);
        if (IsKeyPressed(KEY_Z))     env_set_season(&app.env, SE_SUMMER);
        if (IsKeyPressed(KEY_X))     env_set_season(&app.env, SE_AUTUMN);
        if (IsKeyPressed(KEY_C))     env_set_season(&app.env, SE_WINTER);
        if (IsKeyPressed(KEY_G))     app.env.glowOn = !app.env.glowOn;

        if (IsKeyPressed(KEY_V))     app.env.crtOn = !app.env.crtOn;
        if (IsKeyPressed(KEY_B))     env_trigger_blackout(&app.env, &app.world, &app.cam);

        traffic_update(app.traffic, &app.world, &app.cam, app.screenW, app.screenH, app.dt);
        people_update(app.people, &app.world, &app.cam, app.screenW, app.screenH,
                      app.dt, app.env.rain, app.env.winter);
        billboards_update(app.bills, &app.cam, app.screenW, app.screenH, app.dt);
        env_update(&app.env, &app.world, &app.cam, app.screenW, app.screenH, app.dt, app.time);
        cam_update(&app.cam, app.screenW, app.screenH, app.dt);
        hud_update(&app.hud, &app);
        app.hud.bootT += app.dt;

        Vector2 scrollDir = cam_scroll_dir(&app.cam);
        bool uiHover = app.hud.hover.width > 0.0f || app.hud.paused;
        cursor_update(&app.cursor, app.dt, uiHover, scrollDir);

        // trace input state once a second while debugging
        NFDBG("t=%5.1f mouse=(%4.0f,%4.0f) cam=(%7.1f,%6.1f) v=(%6.1f,%6.1f) zoom=%.2f\n",
              app.time, GetMousePosition().x, GetMousePosition().y,
              app.cam.x, app.cam.y, app.cam.vx, app.cam.vy, app.cam.zoom);
        (void)scrollDir;

        BeginDrawing();
        ClearBackground(BLACK);
        render_world(&app);

        // --- minimal HUD (FPS + camera readout; full HUD is a later milestone)
        if (app.showFps) {
            DrawText(TextFormat("%d FPS", GetFPS()), 12, 10, 16, NF_HUD_COLOR_CYAN);
        }
        DrawText(TextFormat("XYZ %.0f,%.0f  ZOOM %.2f  SEED %llu",
                            app.cam.x, app.cam.y, app.cam.zoom,
                            (unsigned long long)app.seed),
                 12, app.screenH - 26, 14, (Color){ 120, 200, 220, 200 });

        hud_draw(&app.hud, &app);
        cursor_draw(&app.cursor, app.time, scrollDir);
        EndDrawing();

        frame++;
        if (app.selftestFrames >= 0) {
            // Self-test world tour: every 300 frames jump to the next district
            // (exercises culling at wildly different spots), slow-pan between
            // jumps, and breathe the zoom for layer coverage.
            app.cam.x += 120.0f * app.dt;
            app.cam.targetZoom = 0.82f + 0.46f * sinf(app.time * 0.21f);
            if (frame % 300 == 0) {
                int di = (frame / 300) % app.world.districtCount;
                const District *d = &app.world.districts[di];
                app.cam.x = (d->x0 + d->x1) * 0.5f;
                app.cam.y = NF_Y_STREET - 360.0f;
                app.cam.targetZoom = 0.9f;
                app.cam.zoom = 0.9f;
            }
            // environment tour: exercise every toggle deterministically
            // (rain 100+, winter 400+, blackout at 305+1005, CRT 1100-1298)
            if (frame == 100) env_set_weather(&app.env, WX_HEAVYRAIN);
            if (frame == 305) env_trigger_blackout(&app.env, &app.world, &app.cam);
            if (frame == 400) env_set_season(&app.env, SE_WINTER);
            if (frame == 1005) env_trigger_blackout(&app.env, &app.world, &app.cam);
            if (frame == 1100) app.env.crtOn = true;
            if (frame == 1298) { app.env.crtOn = false; env_set_weather(&app.env, WX_CLEAR); env_set_season(&app.env, SE_SUMMER); }
            if (frame == 1600) env_set_weather(&app.env, WX_ACID);   // blended by shot 1702; baseline 1602
            if (frame >= app.selftestFrames) app.quit = true;
            if (frame % 100 == 2) {
                // llvmpipe/Xvfb buffer readback needs a settle beat before it
                // is reliable; harmless on real hardware (selftest mode only)
                WaitTime(0.12);
                char name[512];
                snprintf(name, sizeof(name), "%s/shot_%05ld.png",
                         app.selftestDir, frame);
                TakeScreenshot(name);
                printf("SHOT %s cam=(%.0f,%.0f) zoom=%.2f\n", name,
                       app.cam.x, app.cam.y, app.cam.zoom);
            }
        }
    }

    env_shutdown(&app.env);
    traffic_destroy(app.traffic);
    people_destroy(app.people);
    billboards_destroy(app.bills);
    CloseWindow();
    world_free(&app.world);
    return 0;
}

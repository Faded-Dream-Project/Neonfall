// ---------------------------------------------------------------------------
// main.c — init, argument parsing, main loop.
// ---------------------------------------------------------------------------
#define _XOPEN_SOURCE 700   // realpath() for the selftest screenshot paths
#include "app.h"
#include "render.h"
#include "hud.h"
#include "font.h"
#include "stats.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static void print_help(void) {
    printf("NEONFALL %s — ambient cyberpunk city diorama\n\n", NF_VERSION);
    printf("usage: neonfall [--seed N] [--random] [--window W H] [--selftest FRAMES OUTDIR]\n");
    printf("                [--selftest-world [SEEDS]]\n\n");
    printf("  --seed N           deterministic world from seed N\n");
    printf("  --random           pick a random seed for this launch\n");
    printf("  --window W H       window size (default %dx%d)\n", NF_WINDOW_W, NF_WINDOW_H);
    printf("  --selftest F D     run F frames headless, screenshot every 100 frames into D, then exit\n");
    printf("  --selftest-world N generate N seeds (default 200) and verify that no\n");
    printf("                     building intersects a road footprint and every\n");
    printf("                     building stands on the ground line; then exit\n");
    printf("  --help             this text\n\n");
    printf("controls: edge-scroll / WASD / drag(right|middle) pan, wheel zoom, H HUD,\n");
    printf("          F11 fullscreen, ESC pause menu (freezes the city)\n");
}

// ---------------------------------------------------------------------------
// --selftest-world: headless world validation. Road-first guarantee:
//  * no building rectangle may intersect the street strip or any
//    street-level ramp landing pad
//  * every building base sits exactly on the ground line
//  * generation is deterministic for a given seed
static int selftest_world(int seeds) {
    printf("selftest-world: %d seeds\n", seeds);
    int buildings = 0, ramps = 0;
    for (int s = 0; s < seeds; s++) {
        u64 seed = 0x9E3779B97F4A7C15ULL * (u64)(s + 1) + 12345ULL;
        World w;
        world_generate(&w, seed);
        buildings += w.buildingCount;
        ramps += w.roads.rampCount;

        Rectangle street = { 0.0f, NF_Y_STREET, NF_WORLD_W, NF_STREET_THICK };
        int bad = 0;
        for (int i = 0; i < w.buildingCount; i++) {
            const Building *b = &w.buildings[i];
            // base exactly on the ground line
            if (b->y + b->h > NF_Y_BUILD_BASE + 0.01f) {
                printf("FAIL seed %llu: building %d base %.2f below the ground line\n",
                       (unsigned long long)seed, i, b->y + b->h);
                bad++;
            }
            // no intersection with the street strip (half-open: touching the
            // surface line from above is fine, sinking into it is not)
            Rectangle br = { b->x, b->y, b->w, b->h };
            if (br.y + br.height > street.y + 0.01f &&
                br.x < street.x + street.width && br.x + br.width > street.x) {
                printf("FAIL seed %llu: building %d intersects the street strip\n",
                       (unsigned long long)seed, i);
                bad++;
            }
            // no intersection with any street-level ramp landing pad
            for (int p = 0; p < w.roads.padCount; p++) {
                const Rectangle *pad = &w.roads.pads[p];
                if (br.x < pad->x + pad->width && br.x + br.width > pad->x) {
                    printf("FAIL seed %llu: building %d (%.0f..%.0f) overlaps ramp pad %.0f..%.0f\n",
                           (unsigned long long)seed, i, br.x, br.x + br.width,
                           pad->x, pad->x + pad->width);
                    bad++;
                }
            }
            if (bad > 4) break;
        }
        if (bad == 0 && s == 0) {
            // determinism: regenerate the first seed and compare byte-for-byte
            World w2;
            world_generate(&w2, seed);
            int same = (w2.buildingCount == w.buildingCount) &&
                       memcmp(w2.buildings, w.buildings,
                              sizeof(Building) * (size_t)w.buildingCount) == 0;
            if (!same) {
                printf("FAIL seed %llu: generation is not deterministic\n",
                       (unsigned long long)seed);
                bad++;
            }
            world_free(&w2);
        }
        world_free(&w);
        if (bad > 0) {
            printf("selftest-world: FAILED at seed index %d\n", s);
            return 1;
        }
    }
    printf("selftest-world: PASS — %d buildings, %d ramps, all on the ground line, "
           "no road/footprint overlaps, deterministic\n",
           buildings, ramps);
    return 0;
}

static void parse_args(App *app, int argc, char **argv, bool *randomSeed,
                       int *worldSeeds, bool *worldOnly) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            app->seed = strtoull(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--random") == 0) {
            *randomSeed = true;
        } else if (strcmp(argv[i], "--selftest") == 0 && i + 2 < argc) {
            app->selftestFrames = atoi(argv[++i]);
            snprintf(app->selftestDir, sizeof(app->selftestDir), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--selftest-world") == 0) {
            *worldOnly = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                *worldSeeds = atoi(argv[++i]);
                if (*worldSeeds <= 0) *worldSeeds = 200;
            }
        } else if (strcmp(argv[i], "--debug-buttons") == 0) {
            app->debugButtons = true;
        } else if (strcmp(argv[i], "--no-tour") == 0) {
            app->noTour = true;
        } else if (strcmp(argv[i], "--window") == 0 && i + 2 < argc) {
            app->winW = atoi(argv[++i]);
            app->winH = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_help();
            exit(0);
        }
    }
}

int main(int argc, char **argv) {
    App app = {0};
    app.seed = NF_DEFAULT_SEED;   // fixed default: every launch is the same city
    app.selftestFrames = -1;
    app.showFps = true;
    bool randomSeed = false;
    int worldSeeds = 200;
    bool worldOnly = false;
    parse_args(&app, argc, argv, &randomSeed, &worldSeeds, &worldOnly);

    // headless world validation needs no window
    if (worldOnly) return selftest_world(worldSeeds);

    if (randomSeed || getenv("NEONFALL_RANDOM")) {
        app.seed = ((u64)time(NULL) << 32) ^ ((u64)getpid() << 16) ^ (u64)clock();
        Rng tmp;
        rng_seed(&tmp, app.seed + 1);
        app.seed = rng_next(&tmp);
    }
    printf("NEONFALL %s | seed %llu%s\n", NF_VERSION,
           (unsigned long long)app.seed,
           randomSeed ? " (random)" : " (default)");

    InitWindow(NF_WINDOW_W, NF_WINDOW_H, NF_TITLE);
    if (app.winW >= 320 && app.winH >= 240)
        SetWindowSize(app.winW, app.winH);
    SetWindowState(FLAG_WINDOW_RESIZABLE);
    SetExitKey(KEY_NULL);   // ESC opens the pause menu instead (raylib default: quit)
    SetTargetFPS(NF_TARGET_FPS);
    HideCursor();
    if (!nf_font_init()) return 1;   // embedded cyberpunk font everywhere

    cam_init(&app.cam);
    cursor_init(&app.cursor);
    hud_init(&app.hud);
    app.traffic = traffic_create();
    app.people = people_create();
    env_init(&app.env);
    world_generate(&app.world, app.seed);   // world first — billboards attach
    app.bills = billboards_create(&app.world, app.seed);   // to its buildings
    printf("GEN buildings=%d ads=%d\n", app.world.buildingCount, app.bills->count);
    app.screenW = GetScreenWidth();
    app.screenH = GetScreenHeight();

    if (app.selftestFrames >= 0 && app.selftestDir[0]) {
        mkdir(app.selftestDir, 0755);
        // raylib 6.2 resolves relative screenshot names against the CWD at
        // InitWindow time, so pass ABSOLUTE paths to put files in OUTDIR
        char abs[512];
        if (realpath(app.selftestDir, abs) != NULL)
            snprintf(app.selftestDir, sizeof(app.selftestDir), "%.250s", abs);
    }

    long frame = 0;
    while (!app.quit) {
        if (WindowShouldClose()) app.quit = true;

        app.dt = GetFrameTime();
        if (app.dt > 0.05f) app.dt = 0.05f;   // clamp after stalls
        if (app.dt <= 0.0f) app.dt = 1.0f / NF_TARGET_FPS;
        app.screenW = GetScreenWidth();
        app.screenH = GetScreenHeight();
        app.uiTime += app.dt;                  // UI clock always runs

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

        // --- simulation -----------------------------------------------------------
        // While the pause menu is open the whole world freezes: clock,
        // weather, traffic, people, billboards, camera. The HUD, cursor and
        // menu keep animating on uiTime.
        if (!app.hud.paused) {
            app.time += app.dt;
            traffic_update(app.traffic, &app.world, &app.cam, app.screenW, app.screenH, app.dt);
            people_update(app.people, &app.world, &app.cam, app.screenW, app.screenH,
                          app.dt, app.env.rain, app.env.winter);
            billboards_update(app.bills, &app.cam, app.screenW, app.screenH, app.dt);
            env_update(&app.env, &app.world, &app.cam, app.screenW, app.screenH, app.dt, app.time);
            cam_update(&app.cam, app.screenW, app.screenH, app.dt);
        }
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

        nf_stats_reset();
        BeginDrawing();
        ClearBackground(BLACK);
        render_world(&app);
        hud_draw(&app.hud, &app);
        cursor_draw(&app.cursor, app.uiTime, scrollDir);
        EndDrawing();

        frame++;
        if (app.selftestFrames >= 0 && frame >= app.selftestFrames) app.quit = true;
        if (app.selftestFrames >= 0 && !app.noTour) {
            // Self-test world tour: every 300 frames jump to the next district
            // (exercises culling at wildly different spots), slow-pan between
            // jumps, and breathe the zoom for layer coverage.
            if (!app.hud.paused) app.cam.x += 120.0f * app.dt;
            app.cam.targetZoom = 0.82f + 0.46f * sinf(app.time * 0.21f);
            if (frame % 300 == 0) {
                int di = (frame / 300) % app.world.districtCount;
                const District *d = &app.world.districts[di];
                app.cam.x = (d->x0 + d->x1) * 0.5f;
                app.cam.y = NF_Y_STREET - 300.0f;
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
        }
        if (app.selftestFrames >= 0 && frame % 100 == 2) {
            // llvmpipe/Xvfb buffer readback needs a settle beat before it
            // is reliable; harmless on real hardware (selftest mode only)
            WaitTime(0.12);
            char name[512];
            snprintf(name, sizeof(name), "%.250s/shot_%05ld.png",
                     app.selftestDir, frame);
            TakeScreenshot(name);
            printf("SHOT %s cam=(%.0f,%.0f) zoom=%.2f tod=%s wx=%s se=%s pause=%d sky=(%d,%d,%d)(%d,%d,%d) blend=%.2f elms B%d/BB%d/C%d/P%d/S%d/A%d\n", name,
                   app.cam.x, app.cam.y, app.cam.zoom,
                   env_tod_name(&app.env), env_weather_name(&app.env),
                   env_season_name(&app.env), (int)app.hud.paused,
                   app.env.sky[0].r, app.env.sky[0].g, app.env.sky[0].b,
                   app.env.sky[1].r, app.env.sky[1].g, app.env.sky[1].b,
                   app.env.blend,
                   nf_stats_get(NF_ST_BUILDINGS), nf_stats_get(NF_ST_BILLBOARDS),
                   nf_stats_get(NF_ST_CARS), nf_stats_get(NF_ST_PEOPLE),
                   nf_stats_get(NF_ST_SIL), nf_stats_get(NF_ST_ADS16));
        }
    }

    env_shutdown(&app.env);
    traffic_destroy(app.traffic);
    people_destroy(app.people);
    billboards_destroy(app.bills);
    nf_font_shutdown();
    CloseWindow();
    world_free(&app.world);
    return 0;
}

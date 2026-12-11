// ---------------------------------------------------------------------------
// main.c — init, argument parsing, main loop.
// ---------------------------------------------------------------------------
#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

// Debug tracing of every distinct input sample (test rig only).
#ifdef NF_DEBUG_INPUT
#define NFDBG(...) printf(__VA_ARGS__)
#else
#define NFDBG(...) ((void)0)
#endif

static void print_help(void) {
    printf("NEONFALL %s — ambient cyberpunk city diorama\n\n", NF_VERSION);
    printf("usage: neonfall [--seed N] [--selftest FRAMES OUTDIR]\n\n");
    printf("  --seed N        deterministic world seed (default: random, printed)\n");
    printf("  --selftest F D  run F frames headless, screenshot every few frames into D, then exit\n");
    printf("  --help          this text\n\n");
    printf("controls: edge-scroll / WASD / drag(right|middle) pan, wheel zoom, H HUD,\n");
    printf("          F11 fullscreen, ESC quit\n");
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

// ---------------------------------------------------------------------------
// Placeholder scene (milestone 1): a dark sky plus stateless parallax bands so
// camera motion, zoom and clamping are visible. Replaced by the real world
// renderer in milestone 2.
// ---------------------------------------------------------------------------
static void draw_placeholder(App *app) {
    CameraState *c = &app->cam;
    int w = app->screenW, h = app->screenH;

    // sky
    DrawRectangleGradientV(0, 0, w, h, (Color){ 8, 6, 20, 255 }, (Color){ 40, 10, 50, 255 });

    // parallax silhouette bands: shape from a position hash, so they are
    // infinite and stable without any stored state
    for (int layer = 0; layer < 3; layer++) {
        f32 p = layer == 0 ? NF_PARALLAX_SKYLINE : (layer == 1 ? NF_PARALLAX_DISTANT : NF_PARALLAX_MID);
        WorldRect vis = cam_visible_rect(c, p, w, h);
        f32 cell = 140.0f - layer * 30.0f;
        i32 i0 = (i32)floorf(vis.x / cell) - 1;
        i32 i1 = (i32)ceilf((vis.x + vis.w) / cell) + 1;
        f32 alpha = 90 + layer * 45;
        Color col = layer == 0 ? (Color){ 14, 10, 30, 255 }
                  : layer == 1 ? (Color){ 22, 14, 44, 255 }
                               : (Color){ 34, 20, 60, 255 };
        col.a = (u8)alpha;
        f32 baseY = h * (0.55f + layer * 0.08f);
        for (i32 i = i0; i <= i1; i++) {
            u32 hash = nf_hash_u32((u32)(i * 7 + layer * 131));
            f32 bw = cell * (0.55f + (hash & 15) / 24.0f);
            f32 bh = (60.0f + (hash >> 4 & 255) * 0.9f) * (0.6f + layer * 0.3f);
            f32 lx = i * cell - vis.x;     // layer x -> screen x
            f32 sx = lx * c->zoom + w * 0.5f;
            DrawRectangle((int)sx, (int)(baseY - bh * c->zoom), (int)(bw * c->zoom) + 1,
                          (int)(bh * c->zoom) + 2, col);
        }
    }

    // world-space ground band + grid (main layer, p = 1)
    WorldRect vis = cam_visible_rect(c, 1.0f, w, h);
    Vector2 g0 = cam_world_to_screen(c, (Vector2){ vis.x, NF_Y_STREET }, w, h);
    Vector2 g1 = cam_world_to_screen(c, (Vector2){ vis.x + vis.w, NF_Y_STREET + NF_STREET_THICK }, w, h);
    DrawRectangle((int)g0.x, (int)g0.y, (int)(g1.x - g0.x), (int)(g1.y - g0.y),
                  (Color){ 18, 16, 26, 255 });

    // vertical grid every 500 px, brighter every 5000 px (district scale)
    i32 i0 = (i32)floorf(vis.x / 500.0f) - 1;
    i32 i1 = (i32)ceilf((vis.x + vis.w) / 500.0f) + 1;
    for (i32 i = i0; i <= i1; i++) {
        Vector2 a = cam_world_to_screen(c, (Vector2){ i * 500.0f, vis.y }, w, h);
        Vector2 b = cam_world_to_screen(c, (Vector2){ i * 500.0f, vis.y + vis.h }, w, h);
        bool major = (i % 10 == 0);
        DrawLine((int)a.x, (int)a.y, (int)b.x, (int)b.y,
                 major ? (Color){ 90, 240, 255, 120 } : (Color){ 60, 120, 150, 40 });
    }

    // world bounds
    Vector2 bl = cam_world_to_screen(c, (Vector2){ 0, 0 }, w, h);
    Vector2 tr = cam_world_to_screen(c, (Vector2){ NF_WORLD_W, NF_WORLD_H }, w, h);
    DrawRectangleLines((int)bl.x, (int)bl.y, (int)(tr.x - bl.x), (int)(tr.y - bl.y),
                       (Color){ 255, 60, 180, 200 });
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
    SetTargetFPS(NF_TARGET_FPS);
    HideCursor();

    cam_init(&app.cam);
    cursor_init(&app.cursor);
    app.screenW = GetScreenWidth();
    app.screenH = GetScreenHeight();

    if (app.selftestFrames >= 0 && app.selftestDir[0]) {
        mkdir(app.selftestDir, 0755);
        if (chdir(app.selftestDir) != 0) {
            fprintf(stderr, "neonfall: cannot chdir to '%s'\n", app.selftestDir);
            app.selftestFrames = -1;
        }
    }

    long frame = 0;
    while (!app.quit) {
        if (WindowShouldClose()) app.quit = true;
        if (IsKeyPressed(KEY_ESCAPE)) app.quit = true;

        app.dt = GetFrameTime();
        if (app.dt > 0.05f) app.dt = 0.05f;   // clamp after stalls
        if (app.dt <= 0.0f) app.dt = 1.0f / NF_TARGET_FPS;
        app.time += app.dt;
        app.screenW = GetScreenWidth();
        app.screenH = GetScreenHeight();

        if (IsKeyPressed(KEY_F)) app.showFps = !app.showFps;
        if (IsKeyPressed(KEY_F11)) ToggleFullscreen();

        cam_update(&app.cam, app.screenW, app.screenH, app.dt);
        Vector2 scrollDir = cam_scroll_dir(&app.cam);
        cursor_update(&app.cursor, app.dt, false, scrollDir);

        // trace input state once a second while debugging
        NFDBG("t=%5.1f mouse=(%4.0f,%4.0f) cam=(%7.1f,%6.1f) v=(%6.1f,%6.1f) zoom=%.2f\n",
              app.time, GetMousePosition().x, GetMousePosition().y,
              app.cam.x, app.cam.y, app.cam.vx, app.cam.vy, app.cam.zoom);
        (void)scrollDir;

        BeginDrawing();
        ClearBackground(BLACK);
        draw_placeholder(&app);

        // --- minimal HUD (FPS + camera readout; full HUD is a later milestone)
        if (app.showFps) {
            DrawText(TextFormat("%d FPS", GetFPS()), 12, 10, 16, NF_HUD_COLOR_CYAN);
        }
        DrawText(TextFormat("XYZ %.0f,%.0f  ZOOM %.2f  SEED %llu",
                            app.cam.x, app.cam.y, app.cam.zoom,
                            (unsigned long long)app.seed),
                 12, app.screenH - 26, 14, (Color){ 120, 200, 220, 200 });

        cursor_draw(&app.cursor, app.time, scrollDir);
        EndDrawing();

        frame++;
        if (app.selftestFrames >= 0) {
            if (frame >= app.selftestFrames) app.quit = true;
            if (frame % 120 == 1) {
                char name[64];
                snprintf(name, sizeof(name), "shot_%05ld.png", frame);
                TakeScreenshot(name);
            }
        }
    }

    CloseWindow();
    return 0;
}

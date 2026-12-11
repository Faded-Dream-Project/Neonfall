// Single-frame repro: render the world at an exact camera state and save.
#include "app.h"
#include "render.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    u64 seed = argc > 1 ? strtoull(argv[1], 0, 10) : 777;
    f32 cx = argc > 2 ? strtof(argv[2], 0) : 22330;
    f32 cy = argc > 3 ? strtof(argv[3], 0) : 5080;
    f32 zoom = argc > 4 ? strtof(argv[4], 0) : 0.91f;
    const char *out = argc > 5 ? argv[5] : "repro.png";

    InitWindow(1280, 720, "repro");
    SetTargetFPS(60);
    App app = {0};
    app.seed = seed;
    app.screenW = 1280;
    app.screenH = 720;
    world_generate(&app.world, seed);
    cam_init(&app.cam);
    app.cam.x = cx;
    app.cam.y = cy;
    app.cam.zoom = zoom;
    app.cam.targetZoom = zoom;
    app.time = 20.0f;

    for (int i = 0; i < 3; i++) {
        app.dt = 1.0f / 60.0f;
        app.time += app.dt;
        BeginDrawing();
        ClearBackground(BLACK);
        render_world(&app);
        EndDrawing();
    }
    WaitTime(0.05);
    TakeScreenshot((char *)out);
    printf("saved %s (cam %.0f,%.0f zoom %.2f)\n", out, cx, cy, zoom);
    world_free(&app.world);
    CloseWindow();
    return 0;
}

// Logo isolation test: draws each corp logo on its own screenshot.
#include <stdio.h>
#include "corps.h"
#include "raylib.h"

int main(void) {
    InitWindow(320, 240, "logotest");
    SetTargetFPS(60);
    for (int frame = 0; frame < 20; frame++) {
        BeginDrawing();
        ClearBackground((Color){ 10, 8, 20, 255 });
        int id = frame / 2;
        if (frame % 2 == 0) {
            DrawRectangle(20, 100, 280, 60, (Color){ 60, 60, 70, 255 });
            DrawText("bg", 24, 110, 20, RAYWHITE);
        }
        corps_draw_logo(id, 160, 120, 120.0f, (Color){ 0, 0, 0, 0 }, 1.0f);
        DrawRectangle(280, 200, 30, 30, (Color){ 255, 255, 0, 255 });
        EndDrawing();
        if (frame % 2 == 1) {
            char name[64];
            snprintf(name, sizeof(name), "logo_%d.png", id);
            TakeScreenshot(name);
            printf("shot %s done\n", name);
        }
    }
    CloseWindow();
    return 0;
}

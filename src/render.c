// ---------------------------------------------------------------------------
// render.c — draws the whole scene: sky, three parallax silhouette layers,
// the main street layer, and a placeholder street band until the roads
// module lands. Every layer is culled against the camera view.
// ---------------------------------------------------------------------------
#include "render.h"

#include "app.h"
#include "buildings.h"
#include "roads.h"
#include "traffic.h"
#include "raylib.h"

// ---------------------------------------------------------------------------
// Sky: gradient + stars + moon, with a very slow parallax so panning shifts
// the sky slightly.
static void draw_sky(const CameraState *cam, int screenW, int screenH) {
    Color top = { 5, 5, 16, 255 };
    Color mid = { 16, 12, 38, 255 };
    Color bot = { 34, 16, 56, 255 };
    int half = screenH / 2;
    DrawRectangleGradientV(0, 0, screenW, half, top, mid);
    DrawRectangleGradientV(0, half, screenW, half, mid, bot);

    // stars: deterministic positions, slight parallax, dim near the horizon
    for (int i = 0; i < 130; i++) {
        u32 h = nf_hash_u32((u32)i * 2654435761u + 12345u);
        f32 sx = (f32)((h & 0xffff) % 1920);
        f32 sy = (f32)((h >> 16) % 520);
        f32 drift = (sx - cam->x * 0.018f);
        drift = fmodf(drift, 1920.0f);
        if (drift < 0) drift += 1920.0f;
        u8 a = (u8)(90 - (u32)(sy * 0.14f));
        DrawPixel((int)drift, (int)sy, (Color){ 200, 210, 255, a });
        if ((h & 7) == 0) { // a few brighter twinkle stars
            DrawPixel((int)drift + 1, (int)sy, (Color){ 160, 170, 220, a });
        }
    }

    // moon
    f32 mx = fmodf(1500.0f - cam->x * 0.012f, 2100.0f);
    if (mx < 0) mx += 2100.0f;
    DrawCircle((int)mx, 96, 26, (Color){ 235, 238, 250, 235 });
    DrawCircle((int)(mx + 11), (int)(96 - 7), 24, (Color){ 14, 10, 34, 235 });
}

// ---------------------------------------------------------------------------
// A parallax silhouette layer. Each layer space scrolls at its parallax rate;
// shapes are found by a scan from a binary-searched index.
static void draw_sil_layer(const SilLayer *l, const CameraState *cam,
                           int screenW, int screenH, bool detailed, f32 time) {
    WorldRect vis = cam_visible_rect(cam, l->parallax, screenW, screenH);

    // binary search the first item whose right edge could enter the view
    int lo = 0, hi = l->count;
    f32 x0 = vis.x - 100.0f;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (l->items[mid].x + l->items[mid].w < x0) lo = mid + 1;
        else hi = mid;
    }

    Vector2 origin = { screenW * 0.5f - cam->x * l->parallax * cam->zoom,
                       screenH * 0.5f - cam->y * l->parallax * cam->zoom };
    f32 zoom = cam->zoom;

    for (int i = lo; i < l->count; i++) {
        const SilItem *it = &l->items[i];
        if (it->x > vis.x + vis.w + 100.0f) break;

        Color col;
        if (l->parallax < 0.2f)      col = (Color){ 12, 9, 26, 255 };
        else if (l->parallax < 0.4f) col = (Color){ 19, 14, 40, 255 };
        else                          col = (Color){ 27, 20, 52, 255 };
        if (it->corpTint != 255) col = nf_lerp_color(col, corps_get(it->corpTint)->secondary, 0.06f);

        int sx = (int)(origin.x + it->x * zoom);
        int sy = (int)(origin.y + it->y * zoom);
        int sw = (int)(it->w * zoom) + 1;
        int sh = (int)(it->h * zoom) + 1;
        DrawRectangle(sx, sy, sw, sh, col);

        // mega silhouettes get red aviation beacons
        if (it->kind >= 2) {
            bool on = fmodf(time * 0.7f + (it->seed % 71) * 0.13f, 1.8f) < 0.25f;
            if (on) DrawCircle(sx + sw / 2, sy - 3, 2.0f, (Color){ 255, 60, 60, 220 });
        }
        if (!detailed) continue;

        // distant / mid layers: sparse window dots along the top part
        Color winCol = (l->parallax < 0.4f) ? (Color){ 120, 140, 190, 90 }
                                            : (Color){ 150, 170, 210, 130 };
        if (zoom > 0.45f) {
            int rows = (int)(it->h / 40.0f);
            int cols = (int)(it->w / 26.0f);
            for (int r = 0; r < rows; r++) {
                for (int c = 0; c < cols; c++) {
                    u32 h = nf_hash_u32((u32)(it->x + r * 31 + c * 17));
                    if ((h & 7) < 2) {
                        int px = sx + (int)((c + 0.6f) * 26.0f * zoom);
                        int py = sy + (int)((r + 0.6f) * 40.0f * zoom);
                        DrawPixel(px, py, winCol);
                    }
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Placeholder street surface (replaced by the roads module).
static void draw_street(const CameraState *cam, int screenW, int screenH) {
    WorldRect vis = cam_visible_rect(cam, NF_PARALLAX_MAIN, screenW, screenH);
    Vector2 a = { screenW * 0.5f - cam->x * cam->zoom,
                  screenH * 0.5f - cam->y * cam->zoom };
    f32 zoom = cam->zoom;
    int sy = (int)(a.y + NF_Y_STREET * zoom);
    int sh = (int)(NF_STREET_THICK * zoom) + 1;
    DrawRectangle(0, sy, screenW, sh, (Color){ 15, 14, 22, 255 });
    int hy = (int)(a.y + (NF_Y_STREET + 8.0f) * zoom);
    DrawLine(0, hy, screenW, hy, (Color){ 60, 70, 95, 120 });
    (void)vis;
}

// ---------------------------------------------------------------------------
void render_world(App *app) {
    draw_sky(&app->cam, app->screenW, app->screenH);
    draw_sil_layer(&app->world.skyline, &app->cam, app->screenW, app->screenH, false, app->time);
    draw_sil_layer(&app->world.distant, &app->cam, app->screenW, app->screenH, true, app->time);
    draw_sil_layer(&app->world.mid, &app->cam, app->screenW, app->screenH, true, app->time);
    roads_draw(&app->world, &app->cam, app->screenW, app->screenH, app->time);
    buildings_draw(&app->world, &app->cam, app->screenW, app->screenH, app->time, 1.0f);
    traffic_draw(app->traffic, &app->world, &app->cam, app->screenW, app->screenH, app->time, 1.0f);
}

// ---------------------------------------------------------------------------
// camera.c — input handling and smoothing for the free camera.
//
// Control scheme:
//   * mouse near a screen edge / corner -> auto-scroll that way, speed ramps
//     with proximity to the edge; the whole middle of the screen is a dead
//     zone
//   * WASD / arrow keys           -> pan
//   * middle or right mouse drag  -> pan
//   * wheel                       -> zoom (aimed at the cursor), smoothed
//
// All motion goes through exponential smoothing (nf_approach), so there are
// no jerky steps; velocities are in world pixels per second.
// ---------------------------------------------------------------------------
#include "camera.h"
#include "settings.h"

#include "raylib.h"

// Edge auto-scroll: writes a target velocity (world px/s) for each axis.
static void edge_scroll_target(f32 *tx, f32 *ty) {
    Vector2 m = GetMousePosition();
    f32 sw = (f32)GetScreenWidth(), sh = (f32)GetScreenHeight();
    if (!nf_st_edge_on()) { *tx = 0.0f; *ty = 0.0f; return; }
    f32 mg = (f32)nf_st_edge_zone();

    f32 dx = 0.0f, dy = 0.0f;
    if (m.x > sw - mg) dx =  (m.x - (sw - mg)) / mg;  // 0..1 toward right edge
    if (m.x < mg)       dx = -(mg - m.x) / mg;        // 0..-1 toward left edge
    if (m.y > sh - mg) dy =  (m.y - (sh - mg)) / mg;
    if (m.y < mg)       dy = -(mg - m.y) / mg;

    // Smooth ramp so speed eases in instead of stepping.
    *tx = nf_smoothstep(dx) * nf_st_edge_speed();
    *ty = nf_smoothstep(dy) * nf_st_edge_speed();
}

void cam_init(CameraState *c) {
    c->x = NF_WORLD_W * 0.5f;
    // frame the street at ~62% of the screen: towers above, the whole
    // ground cross-section (street + soil) visible below
    c->y = NF_Y_STREET - 110.0f;
    c->zoom = NF_ZOOM_DEFAULT;
    c->targetZoom = NF_ZOOM_DEFAULT;
    c->anchoring = false;
}

void cam_update(CameraState *c, int screenW, int screenH, f32 dt) {
    // --- drag pan (middle / right button) -----------------------------------
    if (IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
        c->dragging = true;
        c->vx = c->vy = 0.0f;
        c->anchoring = false;
    }
    if (!IsMouseButtonDown(MOUSE_BUTTON_MIDDLE) && !IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
        c->dragging = false;
    }

    if (c->dragging) {
        Vector2 d = GetMouseDelta();
        if (nf_st_invert_drag()) { d.x = -d.x; d.y = -d.y; }
        c->x -= d.x / c->zoom;
        c->y -= d.y / c->zoom;
        c->vx = c->vy = 0.0f;
    } else {
        // --- keyboard + edge auto-scroll target velocity ---------------------
        f32 kx = 0.0f, ky = 0.0f;
        if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT))  kx -= 1.0f;
        if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) kx += 1.0f;
        if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP))    ky -= 1.0f;
        if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN))  ky += 1.0f;
        f32 klen = sqrtf(kx * kx + ky * ky);
        if (klen > 0.0f) { kx /= klen; ky /= klen; }

        f32 ex = 0.0f, ey = 0.0f;
        edge_scroll_target(&ex, &ey);

        f32 tx = kx * NF_KEY_PAN_SPEED + ex;
        f32 ty = ky * NF_KEY_PAN_SPEED + ey;
        f32 speed = sqrtf(tx * tx + ty * ty);
        f32 cap = nf_maxf(NF_EDGE_MAX_SPEED, NF_KEY_PAN_SPEED);
        if (speed > cap) { tx *= cap / speed; ty *= cap / speed; }

        c->vx = nf_approach(c->vx, tx, NF_EDGE_ACCEL, dt);
        c->vy = nf_approach(c->vy, ty, NF_EDGE_ACCEL, dt);
        c->x += c->vx * dt;
        c->y += c->vy * dt;
    }

    // --- wheel zoom, anchored at the cursor ----------------------------------
    f32 wheel = GetMouseWheelMove();
    if (wheel != 0.0f && !c->dragging) {
        f32 nz = c->targetZoom;
        if (wheel > 0) for (int i = 0; i < (int)wheel; i++) nz *= NF_ZOOM_WHEEL_FACTOR;
        if (wheel < 0) for (int i = 0; i < -(int)wheel; i++) nz /= NF_ZOOM_WHEEL_FACTOR;
        // v10: zoom speed scales the per-notch wheel factor
        f32 zf = 1.0f + (NF_ZOOM_WHEEL_FACTOR - 1.0f) * nf_st_zoom_speed();
        if (wheel > 0) for (int i = 0; i < (int)wheel; i++) nz *= zf;
        if (wheel < 0) for (int i = 0; i < -(int)wheel; i++) nz /= zf;
        c->targetZoom = nf_clampf(nz, nf_st_min_zoom(), nf_st_max_zoom());
        c->anchorScreen = GetMousePosition();
        c->anchorWorld = cam_screen_to_world(c, c->anchorScreen, screenW, screenH);
        c->anchoring = true;
    }

    // --- zoom interpolation ----------------------------------------------------
    c->zoom = nf_approach(c->zoom, c->targetZoom, nf_st_smoothing(), dt);
    if (fabsf(c->zoom - c->targetZoom) < 0.0015f) {
        c->zoom = c->targetZoom;
        c->anchoring = false;
    }
    if (c->anchoring) {
        // Keep the anchored world point pinned under the anchor screen point
        // while the zoom interpolates — wheel-zoom aims at the cursor.
        c->x = c->anchorWorld.x - (c->anchorScreen.x - screenW * 0.5f) / c->zoom;
        c->y = c->anchorWorld.y - (c->anchorScreen.y - screenH * 0.5f) / c->zoom;
    }

    // --- clamp to world bounds ---------------------------------------------------
    f32 vw = (f32)screenW / c->zoom, vh = (f32)screenH / c->zoom;
    if (vw >= NF_WORLD_W) c->x = NF_WORLD_W * 0.5f;
    else c->x = nf_clampf(c->x, vw * 0.5f, NF_WORLD_W - vw * 0.5f);
    if (vh >= NF_WORLD_H) c->y = NF_WORLD_H * 0.5f;
    else c->y = nf_clampf(c->y, vh * 0.5f, NF_WORLD_H - vh * 0.5f);
}

Vector2 cam_world_to_screen(const CameraState *c, Vector2 p, int screenW, int screenH) {
    return (Vector2){ (p.x - c->x) * c->zoom + screenW * 0.5f,
                      (p.y - c->y) * c->zoom + screenH * 0.5f };
}

Vector2 cam_screen_to_world(const CameraState *c, Vector2 p, int screenW, int screenH) {
    return (Vector2){ (p.x - screenW * 0.5f) / c->zoom + c->x,
                      (p.y - screenH * 0.5f) / c->zoom + c->y };
}

WorldRect cam_visible_rect(const CameraState *c, f32 parallax, int screenW, int screenH) {
    WorldRect r;
    r.w = screenW / c->zoom;
    r.h = screenH / c->zoom;
    // The layer scrolls at rate `parallax`: sample its coordinate space at
    // camera*p, centered like the main layer.
    r.x = c->x * parallax - r.w * 0.5f;
    r.y = c->y * parallax - r.h * 0.5f;
    return r;
}

Vector2 cam_scroll_dir(const CameraState *c) {
    f32 len = sqrtf(c->vx * c->vx + c->vy * c->vy);
    if (len < 40.0f) return (Vector2){ 0.0f, 0.0f };
    return (Vector2){ c->vx / len, c->vy / len };
}

void cam_jump_to(CameraState *c, f32 wx, f32 wy, int screenW, int screenH) {
    c->x = wx;
    c->y = wy;
    f32 vw = screenW / c->zoom, vh = screenH / c->zoom;
    if (vw < NF_WORLD_W) c->x = nf_clampf(c->x, vw * 0.5f, NF_WORLD_W - vw * 0.5f);
    if (vh < NF_WORLD_H) c->y = nf_clampf(c->y, vh * 0.5f, NF_WORLD_H - vh * 0.5f);
    c->vx = c->vy = 0.0f;
    c->anchoring = false;
}

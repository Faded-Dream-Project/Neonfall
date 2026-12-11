// ---------------------------------------------------------------------------
// camera.h — free 2D camera: edge auto-scroll, keys, drag pan, smooth zoom.
// ---------------------------------------------------------------------------
#ifndef NF_CAMERA_H
#define NF_CAMERA_H

#include "util.h"

typedef struct CameraState {
    f32 x, y;              // camera center in world coordinates
    f32 zoom;              // current zoom
    f32 targetZoom;        // zoom we are smoothing toward
    f32 vx, vy;            // current edge/key scroll velocity (world px/s)
    bool dragging;         // middle/right mouse drag in progress
    // zoom anchoring: keep this world point pinned under this screen point
    // while the zoom interpolates, so wheel-zoom aims at the cursor.
    bool  anchoring;
    Vector2 anchorScreen;
    Vector2 anchorWorld;
} CameraState;

void cam_init(CameraState *c);
void cam_update(CameraState *c, int screenW, int screenH, f32 dt);

// World <-> screen. Screen origin is the window top-left.
Vector2 cam_world_to_screen(const CameraState *c, Vector2 p, int screenW, int screenH);
Vector2 cam_screen_to_world(const CameraState *c, Vector2 p, int screenW, int screenH);

// Visible world-space rectangle at a parallax factor (1.0 = main layer).
// For p != 1, the layer's own coordinate space is measured in world units but
// scrolls at rate p — the returned rect is in that layer's coordinate space.
typedef struct WorldRect { f32 x, y, w, h; } WorldRect;
WorldRect cam_visible_rect(const CameraState *c, f32 parallax, int screenW, int screenH);

// Current edge-scroll velocity direction, normalized (0,0 when idle) — used by
// the cursor to hint at active auto-scroll.
Vector2 cam_scroll_dir(const CameraState *c);

// Jump instantly (minimap click).
void cam_jump_to(CameraState *c, f32 wx, f32 wy, int screenW, int screenH);

#endif // NF_CAMERA_H

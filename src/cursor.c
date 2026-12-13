// ---------------------------------------------------------------------------
// cursor.c — the custom mouse cursor.
//
// Layers, back to front:
//   1. afterimage trail: fading, slightly glitched past positions
//   2. rotating corner brackets + glow ring (pulses over UI buttons)
//   3. crosshair ticks + center dot
//   4. click ripple on left click
//   5. chevrons at the screen edges that hint at active auto-scroll
// The system cursor is hidden by main.c.
// ---------------------------------------------------------------------------
#include "cursor.h"
#include "settings.h"

#include "raylib.h"

#define CUR_CYAN     ((Color){ 90, 240, 255, 255 })
#define CUR_MAGENTA  ((Color){ 255, 60, 180, 255 })
#define CUR_WHITEISH ((Color){ 220, 250, 255, 255 })


static Vector2 bracket[4][2] = {
    { { -1, -1 }, { 1, -1 } },
    { {  1, -1 }, { 1,  1 } },
    { {  1,  1 }, { -1,  1 } },
    { { -1,  1 }, { -1, -1 } },
};

static Vector2 rotate2(Vector2 v, f32 a) {
    f32 c = cosf(a), s = sinf(a);
    return (Vector2){ v.x * c - v.y * s, v.x * s + v.y * c };
}

void cursor_init(CursorState *cs) {
    for (int i = 0; i < NF_CURSOR_TRAIL; i++) {
        cs->trail[i] = (Vector2){ 0, 0 };
        cs->trailAge[i] = 99.0f;
    }
    cs->pos = (Vector2){ 0, 0 };
    cs->pulse = 0.0f;
    cs->clickRipple = -1.0f;
}

void cursor_update(CursorState *cs, f32 dt, bool uiHover, Vector2 scrollDir) {
    (void)scrollDir;
    cs->pos = GetMousePosition();

    // age the trail, then push the current position in
    for (int i = NF_CURSOR_TRAIL - 1; i > 0; i--) {
        cs->trail[i] = cs->trail[i - 1];
        cs->trailAge[i] = cs->trailAge[i - 1] + dt;
    }
    cs->trail[0] = cs->pos;
    cs->trailAge[0] = 0.0f;

    cs->pulse = nf_approach(cs->pulse, uiHover ? 1.0f : 0.0f, 10.0f, dt);

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        cs->clicking = true;
        cs->clickRipple = 0.0f;
        cs->ripplePos = cs->pos;
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) cs->clicking = false;
    if (cs->clickRipple >= 0.0f) {
        cs->clickRipple += dt * 3.2f;
        if (cs->clickRipple > 1.0f) cs->clickRipple = -1.0f;
    }
}

void cursor_draw(const CursorState *cs, f32 time, Vector2 scrollDir) {
    Color accent = nf_lerp_color(CUR_CYAN, CUR_MAGENTA, cs->pulse);
    const f32 sc = nf_st_cursor_size();          // v10: cursor size setting

    // --- afterimage trail ---------------------------------------------------
    for (int i = (nf_st_cursor_trail() ? NF_CURSOR_TRAIL - 1 : 0); i >= 1; i--) {
        f32 a = 1.0f - cs->trailAge[i] / 0.35f;
        if (a <= 0.02f) continue;
        u8 alpha = (u8)(70.0f * a * a);
        // glitch: jitter old positions horizontally
        Vector2 p = cs->trail[i];
        if (((i * 7 + (int)(time * 24.0f)) & 15) == 0) p.x += ((i % 2) ? 3.0f : -3.0f);
        DrawCircleLines((int)p.x, (int)p.y, (4.0f + i * 0.8f) * sc, nf_fade(CUR_CYAN, alpha));
    }

    // --- click ripple ---------------------------------------------------------
    if (cs->clickRipple >= 0.0f) {
        f32 t = cs->clickRipple;
        DrawCircleLines((int)cs->ripplePos.x, (int)cs->ripplePos.y,
                        6.0f + t * 26.0f, nf_fade(CUR_WHITEISH, (u8)(160.0f * (1.0f - t))));
        DrawCircleLines((int)cs->ripplePos.x, (int)cs->ripplePos.y,
                        3.0f + t * 16.0f, nf_fade(accent, (u8)(140.0f * (1.0f - t))));
    }

    f32 px = cs->pos.x, py = cs->pos.y;

    // --- glow rings ------------------------------------------------------------
    f32 spin = time * 0.9f;
    f32 hover = cs->pulse;
    f32 base = (15.0f + hover * 5.0f + sinf(time * 6.0f) * 1.2f) * sc;

    DrawCircleLines((int)px, (int)py, base * 1.7f, nf_fade(accent, 46));
    DrawCircleLines((int)px, (int)py, base * 1.25f, nf_fade(CUR_CYAN, 90));

    // rotating corner brackets
    for (int k = 0; k < 4; k++) {
        Vector2 a = rotate2(bracket[k][0], spin);
        Vector2 b = rotate2(bracket[k][1], spin);
        Vector2 mid = { (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f };
        (void)mid;
        Vector2 pa = { px + a.x * base, py + a.y * base };
        Vector2 pb = { px + b.x * base, py + b.y * base };
        DrawLineEx(pa, pb, 1.6f, accent);
    }

    // --- crosshair ticks + center dot -------------------------------------------
    f32 snap = (7.0f + hover * 2.0f) * sc;
    for (int k = 0; k < 4; k++) {
        f32 ang = k * (PI * 0.5f) + spin * 0.35f;
        Vector2 d = { cosf(ang), sinf(ang) };
        Vector2 p1 = { px + d.x * snap, py + d.y * snap };
        Vector2 p2 = { px + d.x * (snap + 6.0f), py + d.y * (snap + 6.0f) };
        DrawLineEx(p1, p2, 1.4f, CUR_WHITEISH);
    }
    DrawPixel((int)px, (int)py, CUR_WHITEISH);
    if (cs->clicking) {
        DrawCircle((int)px, (int)py, 3.0f, nf_fade(accent, 200));
    }

    // --- edge auto-scroll hints ----------------------------------------------------
    // Chevrons at whichever border the camera is scrolling toward.
    int w = GetScreenWidth(), h = GetScreenHeight();
    f32 t = time * 3.0f;
    f32 pulseAmt = 0.5f + 0.5f * sinf(t);
    if (scrollDir.x > 0.2f || scrollDir.x < -0.2f || scrollDir.y > 0.2f || scrollDir.y < -0.2f) {
        for (int k = 0; k < 3; k++) {
            f32 fade = (0.35f + 0.65f * ((k == ((int)(t * 2.0f)) % 3) ? pulseAmt : 0.4f));
            u8 a = (u8)(190.0f * fade);
            f32 off = (f32)k * 16.0f;
            if (scrollDir.x > 0.2f) {  // right edge, chevrons pointing right
                f32 x = w - 40.0f - off;
                for (int s = 0; s < 10; s++)
                    DrawLine((int)x - s, (int)(h / 2 - 10 + s), (int)x - s, (int)(h / 2 + 10 - s), nf_fade(CUR_CYAN, (u8)(a * (1.0f - s / 12.0f))));
            }
            if (scrollDir.x < -0.2f) {  // left edge
                f32 x = 40.0f + off;
                for (int s = 0; s < 10; s++)
                    DrawLine((int)x + s, (int)(h / 2 - 10 + s), (int)x + s, (int)(h / 2 + 10 - s), nf_fade(CUR_CYAN, (u8)(a * (1.0f - s / 12.0f))));
            }
            if (scrollDir.y > 0.2f) {   // bottom edge
                f32 y = h - 40.0f - off;
                for (int s = 0; s < 10; s++)
                    DrawLine((int)(w / 2 - 10 + s), (int)y - s, (int)(w / 2 + 10 - s), (int)y - s, nf_fade(CUR_CYAN, (u8)(a * (1.0f - s / 12.0f))));
            }
            if (scrollDir.y < -0.2f) {  // top edge
                f32 y = 40.0f + off;
                for (int s = 0; s < 10; s++)
                    DrawLine((int)(w / 2 - 10 + s), (int)y + s, (int)(w / 2 + 10 - s), (int)y + s, nf_fade(CUR_CYAN, (u8)(a * (1.0f - s / 12.0f))));
            }
        }
        // soft glow bar on the engaged border
        if (scrollDir.x > 0.2f) DrawRectangle(w - 5, 0, 5, h, nf_fade(CUR_CYAN, 26));
        if (scrollDir.x < -0.2f) DrawRectangle(0, 0, 5, h, nf_fade(CUR_CYAN, 26));
        if (scrollDir.y > 0.2f) DrawRectangle(0, h - 5, w, 5, nf_fade(CUR_CYAN, 26));
        if (scrollDir.y < -0.2f) DrawRectangle(0, 0, w, 5, nf_fade(CUR_CYAN, 26));
    }
}

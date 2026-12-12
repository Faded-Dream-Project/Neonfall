// ---------------------------------------------------------------------------
// glcount.c — link-time draw-call instrumentation.
//
// The final link passes -Wl,--wrap=... for every raylib draw API the app
// uses (see the Makefile WRAPFLAGS); each wrapper counts one draw call plus
// an estimate of the primitives it submits (raylib batches these into its
// internal vertex buffer, so the real GPU draw-call count is at most this).
// The FPS overlay prints both numbers per frame — the software-GL sandbox
// cannot measure real FPS, so this is the workload budget proxy.
// ---------------------------------------------------------------------------
#include "raylib.h"
#include "stats.h"
#include <string.h>

#define COUNT(prims_)                        \
    do {                                     \
        nf_stats_add(NF_ST_API, 1);           \
        nf_stats_add(NF_ST_PRIMS, (prims_));  \
    } while (0)

// the linker provides __real_<fn> for every --wrap=<fn>
void __real_rlSetTexture(unsigned int id);
void __real_BeginScissorMode(int x, int y, int w, int h);
void __real_EndScissorMode(void);
void __real_DrawRectangle(int x, int y, int w, int h, Color c);
void __real_DrawRectangleLines(int x, int y, int w, int h, Color c);
void __real_DrawRectangleGradientV(int x, int y, int w, int h, Color a, Color b);
void __real_DrawLine(int x0, int y0, int x1, int y1, Color c);
void __real_DrawLineEx(Vector2 a, Vector2 b, float t, Color c);
void __real_DrawLineStrip(Vector2 *pts, int n, Color c);
void __real_DrawCircle(int cx, int cy, float r, Color c);
void __real_DrawCircleLines(int cx, int cy, float r, Color c);
void __real_DrawEllipse(int cx, int cy, float a, float b, Color c);
void __real_DrawPixel(int x, int y, Color c);
void __real_DrawTriangle(Vector2 a, Vector2 b, Vector2 c, Color col);
void __real_DrawTriangleStrip(Vector2 *pts, Color *cols, int n);
void __real_DrawTextEx(Font font, const char *text, Vector2 pos,
                       float size, float spacing, Color tint);
void __real_DrawTextureRec(Texture2D t, Rectangle src, Vector2 pos, Color tint);
void __real_DrawTexturePro(Texture2D t, Rectangle src, Rectangle dst,
                           Vector2 origin, float rot, Color tint);

// Real draw-call estimation: raylib batches all shape/text draws into one
// vertex buffer and only sends a batch when the texture CHANGES (rlSetTexture
// flushes), when the scissor box toggles, or when the buffer fills up. Each
// such flush is one GPU draw call. Buffer-overflow flushes are estimated in
// the overlay from the primitive count (~3 vertices each / 8192 per batch).
// Real draw-call estimation, matching raylib 6.2's batch semantics exactly:
// a batch entry (GPU draw call) is closed ONLY when rlSetTexture is called
// with a non-zero id different from the batch's current texture (rlSetTexture(0)
// just resets the state and closes nothing). Scissor toggles force a flush.
// Buffer-overflow flushes are estimated from the primitive count instead.
static unsigned int s_batchTex = 0xffffffffu;

void __wrap_rlSetTexture(unsigned int id) {
    if (id != 0 && id != s_batchTex) {
        s_batchTex = id;
        nf_stats_add(NF_ST_DRAWS, 1);   // texture change => new batch entry
    }
    __real_rlSetTexture(id);
}

void __wrap_BeginScissorMode(int x, int y, int w, int h) {
    nf_stats_add(NF_ST_DRAWS, 1);       // scissor toggle => flush
    __real_BeginScissorMode(x, y, w, h);
}

void __wrap_EndScissorMode(void) {
    nf_stats_add(NF_ST_DRAWS, 1);
    __real_EndScissorMode();
}

void __wrap_DrawRectangle(int x, int y, int w, int h, Color c) {
    COUNT(2);
    __real_DrawRectangle(x, y, w, h, c);
}

void __wrap_DrawRectangleLines(int x, int y, int w, int h, Color c) {
    COUNT(8);   // raylib draws it as four thin quads
    __real_DrawRectangleLines(x, y, w, h, c);
}

void __wrap_DrawRectangleGradientV(int x, int y, int w, int h, Color a, Color b) {
    COUNT(2);
    __real_DrawRectangleGradientV(x, y, w, h, a, b);
}

void __wrap_DrawLine(int x0, int y0, int x1, int y1, Color c) {
    COUNT(1);
    __real_DrawLine(x0, y0, x1, y1, c);
}

void __wrap_DrawLineEx(Vector2 a, Vector2 b, float t, Color c) {
    COUNT(2);   // thick line = a quad
    __real_DrawLineEx(a, b, t, c);
}

void __wrap_DrawLineStrip(Vector2 *pts, int n, Color c) {
    COUNT(n > 0 ? n - 1 : 0);
    __real_DrawLineStrip(pts, n, c);
}

void __wrap_DrawCircle(int cx, int cy, float r, Color c) {
    COUNT(36);   // triangle fan
    __real_DrawCircle(cx, cy, r, c);
}

void __wrap_DrawCircleLines(int cx, int cy, float r, Color c) {
    COUNT(36);
    __real_DrawCircleLines(cx, cy, r, c);
}

void __wrap_DrawEllipse(int cx, int cy, float a, float b, Color c) {
    COUNT(36);
    __real_DrawEllipse(cx, cy, a, b, c);
}

void __wrap_DrawPixel(int x, int y, Color c) {
    COUNT(1);
    __real_DrawPixel(x, y, c);
}

void __wrap_DrawTriangle(Vector2 a, Vector2 b, Vector2 c, Color col) {
    COUNT(1);
    __real_DrawTriangle(a, b, c, col);
}

void __wrap_DrawTriangleStrip(Vector2 *pts, Color *cols, int n) {
    COUNT(n >= 3 ? n - 2 : 0);   // triangle strip: n points -> n-2 triangles
    __real_DrawTriangleStrip(pts, cols, n);
}

void __wrap_DrawTextEx(Font font, const char *text, Vector2 pos,
                       float size, float spacing, Color tint) {
    int n = (int)strlen(text);
    COUNT(n > 0 ? n * 2 : 0);   // one quad per glyph
    __real_DrawTextEx(font, text, pos, size, spacing, tint);
}

void __wrap_DrawTextureRec(Texture2D t, Rectangle src, Vector2 pos, Color tint) {
    COUNT(2);
    __real_DrawTextureRec(t, src, pos, tint);
}

void __wrap_DrawTexturePro(Texture2D t, Rectangle src, Rectangle dst,
                           Vector2 origin, float rot, Color tint) {
    COUNT(2);
    __real_DrawTexturePro(t, src, dst, origin, rot, tint);
}

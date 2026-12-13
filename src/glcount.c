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
#include <stdio.h>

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


// --------------------------------- v9 DRAW-LEVEL zoom capture ------------
static struct {
    bool active;
    uint32_t cur;
    int count;
    GlObjRec rec[4096];
} GOBJ;

void nf_globj_begin(void) {
    GOBJ.active = true;
    GOBJ.count = 0;
    GOBJ.cur = 0;
}

void nf_globj_end(void) { GOBJ.active = false; GOBJ.cur = 0; }

void nf_globj_object(uint32_t id) { GOBJ.cur = id; }

int nf_globj_count(void) { return GOBJ.count; }

const GlObjRec *nf_globj_at(int i) {
    return (i >= 0 && i < GOBJ.count) ? &GOBJ.rec[i]
                                      : (const GlObjRec *)0;
}

// merge one primitive's screen bbox into the current object's record
// (searched from the end: an object's primitives are consecutive, so the
// hit is almost always the last entry)
static void gobj_merge(float x0, float y0, float x1, float y1) {
    if (!GOBJ.active || GOBJ.cur == 0) return;
    // v9: callers pass raw primitive coords — DrawLine endpoints may be in
    // either order, so normalize to a proper box first
    float t;
    if (x0 > x1) { t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { t = y0; y0 = y1; y1 = t; }
    // a NaN/inf coordinate would poison the record with INT_MIN-edge boxes
    // (int casts) — skip it here; it is a rendering bug, not zoom drift
    if (!(x0 > -1e9f && x1 < 1e9f && y0 > -1e9f && y1 < 1e9f)) return;
    for (int i = 0; i < GOBJ.count; i++) {
        if (GOBJ.rec[i].id == GOBJ.cur) {
            if (x0 < GOBJ.rec[i].x0) GOBJ.rec[i].x0 = x0;
            if (y0 < GOBJ.rec[i].y0) GOBJ.rec[i].y0 = y0;
            if (x1 > GOBJ.rec[i].x1) GOBJ.rec[i].x1 = x1;
            if (y1 > GOBJ.rec[i].y1) GOBJ.rec[i].y1 = y1;
            GOBJ.rec[i].count++;
            return;
        }
    }
    if (GOBJ.count >= 4096) return;
    GOBJ.rec[GOBJ.count++] = (GlObjRec){ GOBJ.cur, x0, y0, x1, y1, 1 };
}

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
    gobj_merge((float)x, (float)y, (float)(x + w), (float)(y + h));
    __real_DrawRectangle(x, y, w, h, c);
}

void __wrap_DrawRectangleLines(int x, int y, int w, int h, Color c) {
    COUNT(8);   // raylib draws it as four thin quads
    gobj_merge((float)x, (float)y, (float)(x + w), (float)(y + h));
    __real_DrawRectangleLines(x, y, w, h, c);
}

void __wrap_DrawRectangleGradientV(int x, int y, int w, int h, Color a, Color b) {
    COUNT(2);
    gobj_merge((float)x, (float)y, (float)(x + w), (float)(y + h));
    __real_DrawRectangleGradientV(x, y, w, h, a, b);
}

void __wrap_DrawLine(int x0, int y0, int x1, int y1, Color c) {
    COUNT(1);
    gobj_merge((float)x0, (float)y0, (float)x1, (float)y1);
    __real_DrawLine(x0, y0, x1, y1, c);
}

void __wrap_DrawLineEx(Vector2 a, Vector2 b, float t, Color c) {
    COUNT(2);   // thick line = a quad
    gobj_merge(a.x - t, a.y - t, b.x + t, b.y + t);
    __real_DrawLineEx(a, b, t, c);
}

void __wrap_DrawLineStrip(Vector2 *pts, int n, Color c) {
    COUNT(n > 0 ? n - 1 : 0);
    if (n > 0) {
        float x0 = pts[0].x, y0 = pts[0].y, x1 = pts[0].x, y1 = pts[0].y;
        for (int k = 1; k < n; k++) {
            if (pts[k].x < x0) x0 = pts[k].x;
            if (pts[k].y < y0) y0 = pts[k].y;
            if (pts[k].x > x1) x1 = pts[k].x;
            if (pts[k].y > y1) y1 = pts[k].y;
        }
        gobj_merge(x0, y0, x1, y1);
    }
    __real_DrawLineStrip(pts, n, c);
}

void __wrap_DrawCircle(int cx, int cy, float r, Color c) {
    COUNT(36);   // triangle fan
    gobj_merge((float)cx - r, (float)cy - r, (float)cx + r, (float)cy + r);
    __real_DrawCircle(cx, cy, r, c);
}

void __wrap_DrawCircleLines(int cx, int cy, float r, Color c) {
    COUNT(36);
    gobj_merge((float)cx - r, (float)cy - r, (float)cx + r, (float)cy + r);
    __real_DrawCircleLines(cx, cy, r, c);
}

void __wrap_DrawEllipse(int cx, int cy, float a, float b, Color c) {
    COUNT(36);
    gobj_merge((float)cx - a, (float)cy - b, (float)cx + a, (float)cy + b);
    __real_DrawEllipse(cx, cy, a, b, c);
}

void __wrap_DrawPixel(int x, int y, Color c) {
    COUNT(1);
    gobj_merge((float)x, (float)y, (float)x, (float)y);
    __real_DrawPixel(x, y, c);
}

void __wrap_DrawTriangle(Vector2 a, Vector2 b, Vector2 c, Color col) {
    COUNT(1);
    gobj_merge(a.x < b.x ? (a.x < c.x ? a.x : c.x) : (b.x < c.x ? b.x : c.x),
               a.y < b.y ? (a.y < c.y ? a.y : c.y) : (b.y < c.y ? b.y : c.y),
               a.x > b.x ? (a.x > c.x ? a.x : c.x) : (b.x > c.x ? b.x : c.x),
               a.y > b.y ? (a.y > c.y ? a.y : c.y) : (b.y > c.y ? b.y : c.y));
    __real_DrawTriangle(a, b, c, col);
}

void __wrap_DrawTriangleStrip(Vector2 *pts, Color *cols, int n) {
    COUNT(n >= 3 ? n - 2 : 0);   // triangle strip: n points -> n-2 triangles
    if (n > 0) {
        float x0 = pts[0].x, y0 = pts[0].y, x1 = pts[0].x, y1 = pts[0].y;
        for (int k = 1; k < n; k++) {
            if (pts[k].x < x0) x0 = pts[k].x;
            if (pts[k].y < y0) y0 = pts[k].y;
            if (pts[k].x > x1) x1 = pts[k].x;
            if (pts[k].y > y1) y1 = pts[k].y;
        }
        gobj_merge(x0, y0, x1, y1);
    }
    __real_DrawTriangleStrip(pts, cols, n);
}

void __wrap_DrawTextEx(Font font, const char *text, Vector2 pos,
                       float size, float spacing, Color tint) {
    int n = (int)strlen(text);
    COUNT(n > 0 ? n * 2 : 0);   // one quad per glyph
    if (n > 0) {
        Vector2 m = MeasureTextEx(font, text, size, spacing);
        gobj_merge(pos.x, pos.y, pos.x + m.x, pos.y + size);
    }
    __real_DrawTextEx(font, text, pos, size, spacing, tint);
}

void __wrap_DrawTextureRec(Texture2D t, Rectangle src, Vector2 pos, Color tint) {
    COUNT(2);
    gobj_merge(pos.x, pos.y, pos.x + src.width, pos.y + src.height);
    __real_DrawTextureRec(t, src, pos, tint);
}

void __wrap_DrawTexturePro(Texture2D t, Rectangle src, Rectangle dst,
                           Vector2 origin, float rot, Color tint) {
    COUNT(2);
    gobj_merge(dst.x - origin.x, dst.y - origin.y,
               dst.x - origin.x + dst.width, dst.y - origin.y + dst.height);
    __real_DrawTexturePro(t, src, dst, origin, rot, tint);
}

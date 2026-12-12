// ---------------------------------------------------------------------------
// font.c — embedded Orbitron (SIL OFL 1.1) loader and text helpers.
// ---------------------------------------------------------------------------
#include "font.h"
#include "font_data.h"
#include "util.h"   // f32 / Rectangle helpers for the text audit

#include <stdio.h>
#include <string.h>

static Font g_font;
static bool g_ready = false;

// ---------------------------------------------------------------------------
// v5 TEXT AUDIT (--selftest-layout): every text drawn while the audit runs is
// measured (MeasureTextEx) and must fit its innermost container with 4 px
// padding. Scrolling containers (LED walls, news screens, the HUD ticker)
// are width-exempt by design — the text travels through a scissored window —
// but their text HEIGHT must still fit.
#define NF_AUDIT_MAX 512
typedef struct NfAuditRect { f32 x, y, w, h; } NfAuditRect;
static bool g_audit = false;
static Rectangle g_containers[16];
static bool g_contScroll[16];
static int g_contN = 0;
static int g_violations = 0;
static char g_firstBad[96];

void nf_text_audit_begin(void) {
    g_audit = true;
    g_contN = 0;
    g_violations = 0;
    g_firstBad[0] = '\0';
}
void nf_text_audit_end(int *violations, const char **firstBad) {
    g_audit = false;
    g_contN = 0;
    if (violations) *violations = g_violations;
    if (firstBad) *firstBad = g_firstBad;
}
void nf_text_push_container(Rectangle r, bool scrolling) {
    if (g_contN < 16) {
        g_containers[g_contN] = r;
        g_contScroll[g_contN] = scrolling;
    }
    g_contN++;
}
void nf_text_pop_container(void) {
    if (g_contN > 0) g_contN--;
}

static void audit_text(const char *text, f32 x, f32 y, f32 fs) {
    if (!g_audit || g_contN == 0) return;
    // the innermost container that actually pushed (cap overflowed stacks)
    int c = g_contN - 1;
    if (c >= 16) c = 15;
    Vector2 sz = nf_text_size(text, fs);
    Rectangle r = g_containers[c];
    bool scroll = g_contScroll[c];
    f32 x0 = x, y0 = y, x1 = x + sz.x, y1 = y + fs;
    bool bad = false;
    if (scroll) {
        bad = y0 < r.y - 0.5f || y1 > r.y + r.height + 0.5f;
    } else {
        bad = x0 < r.x - 4.0f || x1 > r.x + r.width + 4.0f ||
              y0 < r.y - 4.0f || y1 > r.y + r.height + 4.0f;
    }
    if (bad) {
        g_violations++;
        if (g_firstBad[0] == '\0')
            snprintf(g_firstBad, sizeof(g_firstBad), "%s", text);
    }
}

bool nf_font_init(void) {
    if (g_ready) return true;
    // ASCII 32..126 covers every string the game prints.
    int count = 126 - 32 + 1;
    int cps[count];
    for (int i = 0; i < count; i++) cps[i] = 32 + i;
    // Base size 64 keeps small sizes crisp and large sizes smooth with the
    // bilinear filter; the atlas stays small (95 glyphs).
    g_font = LoadFontFromMemory(".ttf", nf_orbitron_ttf, (int)nf_orbitron_ttf_len,
                                64, cps, count);
    if (g_font.texture.id == 0) {
        fprintf(stderr, "font: failed to parse embedded Orbitron\n");
        return false;
    }
    SetTextureFilter(g_font.texture, TEXTURE_FILTER_BILINEAR);
    g_ready = true;
    return true;
}

const Font *nf_font(void) { return &g_font; }

Vector2 nf_text_size(const char *text, float size) {
    if (!g_ready) return (Vector2){ 0, 0 };
    return MeasureTextEx(g_font, text, size, size * 0.06f);
}

void nf_text(const char *text, float x, float y, float size, Color tint) {
    if (!g_ready) return;
    audit_text(text, x, y, size);
    DrawTextEx(g_font, text, (Vector2){ x, y }, size, size * 0.06f, tint);
}

void nf_text_ex(const char *text, Vector2 pos, float size, Color tint,
                float spacing) {
    if (!g_ready) return;
    audit_text(text, pos.x, pos.y, size);
    DrawTextEx(g_font, text, pos, size, spacing, tint);
}

void nf_font_shutdown(void) {
    if (!g_ready) return;
    UnloadFont(g_font);
    g_ready = false;
}

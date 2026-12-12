// ---------------------------------------------------------------------------
// font.c — embedded Orbitron (SIL OFL 1.1) loader and text helpers.
// ---------------------------------------------------------------------------
#include "font.h"
#include "font_data.h"

#include <stdio.h>

static Font g_font;
static bool g_ready = false;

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
    DrawTextEx(g_font, text, (Vector2){ x, y }, size, size * 0.06f, tint);
}

void nf_text_ex(const char *text, Vector2 pos, float size, Color tint,
                float spacing) {
    if (!g_ready) return;
    DrawTextEx(g_font, text, pos, size, spacing, tint);
}

void nf_font_shutdown(void) {
    if (!g_ready) return;
    UnloadFont(g_font);
    g_ready = false;
}

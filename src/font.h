// ---------------------------------------------------------------------------
// font.h — the embedded cyberpunk display font (Orbitron, SIL OFL 1.1).
//
// One TTF lives in font_data.h as a byte array; it is loaded once into a
// single large glyph atlas (base size 64, bilinear) so every DrawTextEx
// size scales smoothly. Used by the HUD, menus, ticker and billboards.
// ---------------------------------------------------------------------------
#ifndef NF_FONT_H
#define NF_FONT_H

#include "raylib.h"

// Load the atlas. Call once after InitWindow (graphics context required).
// Returns false if the embedded data failed to parse.
bool nf_font_init(void);

// The shared font (never NULL after a successful init).
const Font *nf_font(void);

// Measure / draw helpers so callers never touch GetFontDefault().
Vector2 nf_text_size(const char *text, float size);
void nf_text(const char *text, float x, float y, float size, Color tint);
void nf_text_ex(const char *text, Vector2 pos, float size, Color tint,
                float spacing);

// Unload the atlas.
void nf_font_shutdown(void);

// --- v5 text audit (--selftest-layout) ----------------------------------
// Begin recording; every nf_text/nf_text_ex call must fit its innermost
// pushed container (4 px padding). Scrolling containers (LED / ticker) are
// width-exempt, height still checked.
void nf_text_audit_begin(void);
void nf_text_audit_end(int *violations, const char **firstBad);
void nf_text_push_container(Rectangle r, bool scrolling);
void nf_text_pop_container(void);

#endif // NF_FONT_H

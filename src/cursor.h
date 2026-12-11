// ---------------------------------------------------------------------------
// cursor.h — procedural cyberpunk reticle with afterimage trail, edge hints.
// ---------------------------------------------------------------------------
#ifndef NF_CURSOR_H
#define NF_CURSOR_H

#include "util.h"

#define NF_CURSOR_TRAIL 14

typedef struct CursorState {
    Vector2 pos;                        // current mouse position
    Vector2 trail[NF_CURSOR_TRAIL];     // recent positions (0 = newest)
    f32 trailAge[NF_CURSOR_TRAIL];      // seconds since recorded
    f32 pulse;                          // hover pulse 0..1
    bool  clicking;
    f32  clickRipple;                   // >= 0 while a click ripple animates
    Vector2 ripplePos;
} CursorState;

void cursor_init(CursorState *cs);
void cursor_update(CursorState *cs, f32 dt, bool uiHover, Vector2 scrollDir);
void cursor_draw(const CursorState *cs, f32 time, Vector2 scrollDir);

#endif // NF_CURSOR_H

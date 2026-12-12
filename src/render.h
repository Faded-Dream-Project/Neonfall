// ---------------------------------------------------------------------------
// render.h — layered world renderer with per-layer culling.
// ---------------------------------------------------------------------------
#ifndef NF_RENDER_H
#define NF_RENDER_H

#include "util.h"
#include "camera.h"
#include "world.h"

struct App;

// Draw the whole world (sky, parallax layers, main layer). HUD/cursor are
// drawn separately by main.c.
void render_world(struct App *app);

// Foreground (parallax 1.35) street furniture: the tallest prop in cell
// `idx`, in world px above the street line. --selftest-layout walks every
// visible cell and asserts the NF_FG_MAX_HEIGHT cap, so nothing in the close
// layer can ever cross the sky or tower over the facades.
f32 render_foreground_prop_height(i32 idx);
f32 render_foreground_max_height(void);

#endif // NF_RENDER_H

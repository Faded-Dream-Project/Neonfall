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

#endif // NF_RENDER_H

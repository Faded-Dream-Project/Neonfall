// ---------------------------------------------------------------------------
// traffic.h — vehicles on the street, both highway levels and the hover lane.
// ---------------------------------------------------------------------------
#ifndef NF_TRAFFIC_H
#define NF_TRAFFIC_H

#include "camera.h"
#include "world.h"

typedef struct Traffic Traffic;

Traffic *traffic_create(void);
void traffic_destroy(Traffic *t);

#include "environment.h"   // Env for night-aware lights

// Simulation + drawing, only near the camera.
void traffic_update(Traffic *t, const World *w, const CameraState *cam,
                    int screenW, int screenH, f32 dt);
void traffic_draw(const Traffic *t, const World *w, const CameraState *cam,
                  int screenW, int screenH, f32 time, const Env *env);

#endif // NF_TRAFFIC_H

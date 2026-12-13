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
void traffic_reset(Traffic *t);   // scenery switch: respawn the whole pool

// v9: test accessors — is pool slot idx an ACTIVE LIT vehicle (ferry=false)
// and is it a ground vehicle (pool on the road applies)?
bool traffic_car_lit(const Traffic *t, int idx);
f32  traffic_car_x(const Traffic *t, int idx);     // world x (0 if inactive)
int  traffic_active_count(const Traffic *t);
bool traffic_car_flying(const Traffic *t, int idx);

// visible-vehicle type histogram (structure profiling for --selftest-diff)
struct CameraState;
int traffic_visible_types(const Traffic *t, const struct CameraState *cam,
                          int screenW, int screenH, int out[9]);

#include "environment.h"   // Env for night-aware lights

// Simulation + drawing, only near the camera.
void traffic_update(Traffic *t, const World *w, const CameraState *cam,
                    int screenW, int screenH, f32 dt);
void traffic_draw(const Traffic *t, const World *w, const CameraState *cam,
                  int screenW, int screenH, f32 time, const Env *env);

#endif // NF_TRAFFIC_H

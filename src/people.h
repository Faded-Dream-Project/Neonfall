// ---------------------------------------------------------------------------
// people.h — tiny pixel pedestrians near the camera.
// ---------------------------------------------------------------------------
#ifndef NF_PEOPLE_H
#define NF_PEOPLE_H

#include "camera.h"
#include "world.h"

typedef struct People People;

People *people_create(void);
void people_destroy(People *p);
int  people_active_count(const People *p);   // v10: sim gate

// `rain` (0..1) controls umbrellas, `winter` (0..1) breath puffs — both fed
// from the environment module when it exists.
void people_update(People *p, const World *w, const CameraState *cam,
                   int screenW, int screenH, f32 dt, f32 rain, f32 winter);
void people_draw(const People *p, const World *w, const CameraState *cam,
                 int screenW, int screenH, f32 time, f32 light);

#endif // NF_PEOPLE_H

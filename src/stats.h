// ---------------------------------------------------------------------------
// stats.h — lightweight per-frame element counters for the perf readout.
//
// Software GL in the test sandbox cannot measure real FPS, so the HUD shows
// how many world elements each subsystem actually drew last frame (the
// workload the GPU sees). Counters are file-scope singletons, reset once
// per frame by the renderer — instrumentation only, no gameplay state.
// ---------------------------------------------------------------------------
#ifndef NF_STATS_H
#define NF_STATS_H

#include <stdint.h>

typedef enum {
    NF_ST_BUILDINGS = 0,
    NF_ST_BILLBOARDS,
    NF_ST_CARS,
    NF_ST_PEOPLE,
    NF_ST_SIL,          // parallax silhouette items
    NF_ST_ADS16,        // visible ads with >=16px text (readable at zoom 1)
    NF_ST_SKY,          // sky draw operations (static cache + live elements)
    NF_ST_DRAWS,        // real draw-call estimate: batch FLUSH events this
                        // frame (texture switches + scissor toggles; the GPU
                        // draws one batch per flush — see glcount.c)
    NF_ST_API,          // raw raylib draw-API calls this frame (workload size;
                        // raylib batches these, so this is NOT the draw count)
    NF_ST_PRIMS,        // estimated primitives (quads/tris/lines) this frame
    NF_ST_COUNT_
} NfStatSlot;

void nf_stats_reset(void);
void nf_stats_add(int slot, int n);
int  nf_stats_get(int slot);

// --------------------------------- v9 DRAW-LEVEL zoom capture (glcount.c)
// While a debug "current object id" is set, every wrapped primitive merges
// its REAL screen-space bbox into that object's record. --selftest-zoom
// uses this to assert what was ACTUALLY DRAWN (the old registry recorded
// the intended anchor and missed the double-zoom bug).
typedef struct GlObjRec {
    uint32_t id;
    float x0, y0, x1, y1;   // union bbox of all primitives, screen px
    int count;              // how many primitives merged into this record
} GlObjRec;

void           nf_globj_begin(void);        // clear + activate capture
void           nf_globj_end(void);
void           nf_globj_object(uint32_t id);     // set current object (0 = none)
int            nf_globj_count(void);
const GlObjRec *nf_globj_at(int i);

#endif // NF_STATS_H

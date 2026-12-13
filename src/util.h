// ---------------------------------------------------------------------------
// util.h — deterministic RNG, small math and color helpers.
// ---------------------------------------------------------------------------
#ifndef NF_UTIL_H
#define NF_UTIL_H

#include "config.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   i8;
typedef int16_t  i16;
typedef int32_t  i32;
typedef int64_t  i64;
typedef float    f32;
typedef double   f64;

// ----------------------------------------------- v8 zoom-stability registry
// A debug facility used by --selftest-zoom: while active, every drawn
// object records a stable id and its screen anchor. The test renders the
// same fixed camera at zooms 0.5/0.75/1.0/1.5 and asserts that
// (screen - screenCenter) / zoom is identical for every id at every zoom
// (and that text size scales linearly with the panel). Zero cost when
// inactive (one flag check per draw call).
typedef struct DbgRec {
    u32 id;      // stable per object: hash(class letter, index)
    f32 sx, sy;  // screen anchor
    f32 sz;      // class-dependent size (e.g. ad font size, panel width)
} DbgRec;

#define NF_DBG_MAX 4096

void   nf_dbg_begin(void);              // clear + activate
void   nf_dbg_end(void);
bool   nf_dbg_active(void);
void   nf_dbg_rec(u32 id, f32 sx, f32 sy, f32 sz);
int    nf_dbg_count(void);
const DbgRec *nf_dbg_rec_at(int i);
u32    nf_dbg_id(char cls, u32 idx);    // stable id from class + index

// ------------------------------------------------------------------ RNG
// xorshift64* — fast, fully deterministic, no global state anywhere.
typedef struct Rng { u64 s; } Rng;

void   rng_seed   (Rng *r, u64 seed);     // seed -> internal state (splitmix64)
u64    rng_next   (Rng *r);               // raw 64-bit value
u32    rng_u32    (Rng *r, u32 lo, u32 hi);   // inclusive range
i32    rng_i32    (Rng *r, i32 lo, i32 hi);    // inclusive range
f32    rng_f32    (Rng *r);                   // [0, 1)
f32    rng_range  (Rng *r, f32 lo, f32 hi);   // [lo, hi)
bool   rng_chance (Rng *r, f32 p);            // true with probability p

// Stateless position hash: stable value for an integer index, independent of
// call order — used for decor that must not depend on the RNG stream.
static inline u32 nf_hash_u32(u32 x) {
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

// ------------------------------------------------------------------ math
static inline f32 nf_clampf (f32 v, f32 lo, f32 hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline f32 nf_maxf   (f32 a, f32 b) { return a > b ? a : b; }
static inline f32 nf_minf   (f32 a, f32 b) { return a < b ? a : b; }
static inline f32 nf_lerpf (f32 a, f32 b, f32 t) { return a + (b - a) * t; }

// Frame-rate independent exponential approach: moves `cur` toward `target`.
static inline f32 nf_approach(f32 cur, f32 target, f32 rate, f32 dt) {
    return target + (cur - target) * expf(-rate * dt);
}

static inline f32 nf_smoothstep(f32 t) { t = nf_clampf(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
static inline f32 nf_wrapf(f32 v, f32 span) { v = fmodf(v, span); return v < 0 ? v + span : v; }

// ------------------------------------------------------------------ color
static inline Color nf_fade(Color c, u8 a) { c.a = a; return c; }
static inline Color nf_lerp_color(Color a, Color b, f32 t) {
    t = nf_clampf(t, 0.0f, 1.0f);
    return (Color){
        (u8)(a.r + (b.r - a.r) * t),
        (u8)(a.g + (b.g - a.g) * t),
        (u8)(a.b + (b.b - a.b) * t),
        (u8)(a.a + (b.a - a.a) * t),
    };
}

// HSL in [0,1] -> RGB; for generating varied but controlled palettes.
Color nf_hsl(f32 h, f32 s, f32 l, u8 a);

#endif // NF_UTIL_H

// ---------------------------------------------------------------------------
// util.c — RNG and color helpers.
// ---------------------------------------------------------------------------
#include "util.h"

#include <math.h>

// --- RNG -------------------------------------------------------------------

// splitmix64: spreads seed entropy into the xorshift state.
static u64 splitmix64(u64 *state) {
    u64 z = (*state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

void rng_seed(Rng *r, u64 seed) {
    u64 sm = seed;
    r->s = splitmix64(&sm);
    if (r->s == 0) r->s = 0x9e3779b97f4a7c15ULL; // xorshift must not hit zero
}

u64 rng_next(Rng *r) {
    u64 x = r->s;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    r->s = x;
    return x * 0x2545F4914F6CDD1DULL;
}

u32 rng_u32(Rng *r, u32 lo, u32 hi) {
    if (hi <= lo) return lo;
    return lo + (u32)(rng_next(r) % (u64)(hi - lo + 1));
}

i32 rng_i32(Rng *r, i32 lo, i32 hi) {
    if (hi <= lo) return lo;
    return lo + (i32)(rng_next(r) % (u64)(hi - lo + 1));
}

f32 rng_f32(Rng *r) {
    return (f32)(rng_next(r) >> 40) * (1.0f / (f32)(1U << 24));
}

f32 rng_range(Rng *r, f32 lo, f32 hi) {
    return lo + (hi - lo) * rng_f32(r);
}

bool rng_chance(Rng *r, f32 p) {
    return rng_f32(r) < p;
}

// --- color -----------------------------------------------------------------

static f32 hue2rgb(f32 p, f32 q, f32 t) {
    if (t < 0.0f) t += 1.0f;
    if (t > 1.0f) t -= 1.0f;
    if (t < 1.0f / 6.0f) return p + (q - p) * 6.0f * t;
    if (t < 0.5f)       return q;
    if (t < 2.0f / 3.0f) return p + (q - p) * (2.0f / 3.0f - t) * 6.0f;
    return p;
}

Color nf_hsl(f32 h, f32 s, f32 l, u8 a) {
    h = nf_wrapf(h, 1.0f);
    s = nf_clampf(s, 0.0f, 1.0f);
    l = nf_clampf(l, 0.0f, 1.0f);
    if (s == 0.0f) {
        u8 v = (u8)(l * 255.0f + 0.5f);
        return (Color){ v, v, v, a };
    }
    f32 q = l < 0.5f ? l * (1.0f + s) : l + s - l * s;
    f32 p = 2.0f * l - q;
    return (Color){
        (u8)(hue2rgb(p, q, h + 1.0f / 3.0f) * 255.0f + 0.5f),
        (u8)(hue2rgb(p, q, h) * 255.0f + 0.5f),
        (u8)(hue2rgb(p, q, h - 1.0f / 3.0f) * 255.0f + 0.5f),
        a,
    };
}


// ---------------------------------------------- v8 zoom-stability registry
static struct {
    bool active;
    int count;
    DbgRec rec[NF_DBG_MAX];
} DBG;

void nf_dbg_begin(void) {
    DBG.active = true;
    DBG.count = 0;
}

void nf_dbg_end(void) { DBG.active = false; }

bool nf_dbg_active(void) { return DBG.active; }

void nf_dbg_rec(u32 id, f32 sx, f32 sy, f32 sz) {
    if (!DBG.active || DBG.count >= NF_DBG_MAX) return;
    DBG.rec[DBG.count++] = (DbgRec){ id, sx, sy, sz };
}

int nf_dbg_count(void) { return DBG.count; }

const DbgRec *nf_dbg_rec_at(int i) {
    return (i >= 0 && i < DBG.count) ? &DBG.rec[i] : (const DbgRec *)0;
}

u32 nf_dbg_id(char cls, u32 idx) {
    // class in the top byte (the zoom test treats sky objects — 'S', which
    // are screen-anchored backdrop elements — differently from world
    // objects), index in the low 24 bits
    return ((u32)(u8)cls << 24) | (idx & 0xFFFFFFu);
}

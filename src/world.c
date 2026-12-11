// ---------------------------------------------------------------------------
// world.c — city generation: districts, parallax layers, buildings.
//
// Everything derives from the world seed with a fixed call order, so the
// same seed always reproduces the exact same city.
// ---------------------------------------------------------------------------
#include "world.h"

#include "buildings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Districts.
static const char *WARD_PREFIX[] = {
    "NEO", "SUN", "KAGEMURA", "VULCAN", "MERIDIAN", "KURO", "AZURE", "RUST",
    "HALCYON", "TSUKI", "OBSIDIAN", "VELVET", "IRON", "SAFFRON", "ZENITH", "GLASS",
};
static const char *WARD_SUFFIX[] = {
    "HEIGHTS", "DOCKS", "SPRAWL", "WARD", "TERRACES", "GATE", "EXCHANGE",
    "DECKS", "STRIP", "COMMONS", "JUNCTION", "PYLONS", "HOLLOW", "CIRCUIT",
};
#define WARD_P_COUNT ((int)(sizeof(WARD_PREFIX) / sizeof(WARD_PREFIX[0])))
#define WARD_S_COUNT ((int)(sizeof(WARD_SUFFIX) / sizeof(WARD_SUFFIX[0])))

static void gen_districts(World *w, Rng *r) {
    f32 x = 0;
    f32 weights[NF_DISTRICT_COUNT];
    f32 total = 0;
    for (int i = 0; i < NF_DISTRICT_COUNT; i++) {
        weights[i] = rng_f32(r) * 0.5f + 0.75f;
        total += weights[i];
    }
    for (int i = 0; i < NF_DISTRICT_COUNT; i++) {
        District *d = &w->districts[i];
        d->x0 = x;
        x = nf_minf(x + NF_WORLD_W * weights[i] / total, NF_WORLD_W);
        d->x1 = x;

        // first NF_CORP_COUNT districts each own one corp (shuffled at the
        // end so strip positions don't correlate with corp order)
        d->corpIndex = (i < NF_CORP_COUNT) ? (u8)i
                                           : (u8)rng_u32(r, 0, (u32)(NF_CORP_COUNT - 1));
        const Corp *c = corps_get(d->corpIndex);
        snprintf(d->name, sizeof(d->name), "%s %s",
                 WARD_PREFIX[rng_u32(r, 0, WARD_P_COUNT - 1)],
                 WARD_SUFFIX[rng_u32(r, 0, WARD_S_COUNT - 1)]);

        // neon accents from the owning corp
        d->neonA = c->primary;
        d->neonB = c->secondary;

        // facade tones: dark blue-gray family, lightly tinted toward the corp
        f32 tintR = (f32)c->primary.r / 255.0f, tintG = (f32)c->primary.g / 255.0f,
            tintB = (f32)c->primary.b / 255.0f;
        for (int k = 0; k < 3; k++) {
            u8 base = (u8)(13 + k * 3 + rng_i32(r, -3, 3));
            d->facade[k] = (Color){
                (u8)(base + (u8)(tintR * 14.0f)),
                (u8)(base + (u8)(tintG * 10.0f)),
                (u8)(base + (u8)(tintB * 22.0f) + 6),
                255,
            };
        }
        d->windowTint = rng_chance(r, 0.5f) ? (Color){ 255, 214, 160, 255 }   // warm
                                            : (Color){ 170, 225, 255, 255 };  // cool
        d->windowDensity = rng_range(r, 0.28f, 0.55f);
        d->style = (u8)rng_u32(r, 0, 3);
        d->towerChance = rng_range(r, 0.5f, 1.3f);
        d->plazaChance = rng_range(r, 0.04f, 0.12f);
        d->billboardSeed = (u32)rng_next(r);
    }
    w->districts[NF_DISTRICT_COUNT - 1].x1 = NF_WORLD_W;
}

// ---------------------------------------------------------------------------
// Parallax layers.
static void gen_sil_layer(SilLayer *l, Rng *r, f32 parallax,
                          f32 cellMin, f32 cellMax, f32 hMin, f32 hMax,
                          f32 megaChance, f32 megaH, int kind) {
    l->parallax = parallax;
    l->baseY = NF_WORLD_H * 0.86f * parallax;  // ground line in layer space
    l->count = 0;

    f32 minStep = cellMin * 0.55f;
    int cap = (int)((NF_WORLD_W + 1200.0f) / minStep) + 16;
    l->items = malloc(sizeof(SilItem) * (size_t)cap);
    if (!l->items) return;

    f32 x = -600.0f;
    while (x < NF_WORLD_W + 600.0f && l->count < cap) {
        SilItem *it = &l->items[l->count];
        it->x = x;
        it->w = rng_range(r, cellMin, cellMax);
        f32 h = rng_range(r, hMin, hMax);
        it->kind = (u8)kind;
        if (rng_chance(r, megaChance)) {
            h = rng_range(r, megaH * 0.75f, megaH);
            it->kind = (u8)(kind + 2);   // mega variant
        }
        it->h = h;
        it->y = l->baseY - h;
        it->corpTint = rng_chance(r, 0.45f) ? (u8)rng_u32(r, 0, (u32)(NF_CORP_COUNT - 1)) : 255;
        it->seed = (u32)rng_next(r);
        l->count++;
        x += rng_range(r, cellMin, cellMax) * rng_range(r, 0.55f, 1.05f);
    }
}

static void gen_parallax(World *w, Rng *r) {
    //                      factor              cellWmin cellWmax  hMin  hMax  mega%  megaH kind
    gen_sil_layer(&w->skyline,  r, NF_PARALLAX_SKYLINE,  150, 340,  70, 420, 0.045f,  980, 0);
    gen_sil_layer(&w->distant,  r, NF_PARALLAX_DISTANT,  130, 320, 100, 560, 0.050f, 1250, 1);
    gen_sil_layer(&w->mid,  r, NF_PARALLAX_MID,      120, 300,  90, 620, 0.060f, 1500, 2);
}

// ---------------------------------------------------------------------------
// Buildings (main layer): walk every district strip, place buildings with
// gaps; each district forces one megatower; some districts get a plaza gap.
static void gen_buildings(World *w, Rng *r) {
    int cap = 4096;
    w->buildings = malloc(sizeof(Building) * (size_t)cap);
    w->buildingCount = 0;
    if (!w->buildings) return;

    for (int di = 0; di < w->districtCount; di++) {
        District *d = &w->districts[di];
        f32 x = d->x0 + rng_range(r, 10.0f, 60.0f);
        bool megaDone = false;
        bool plazaGap = false;
        f32 plazaX = 0, plazaW = 0;
        if (rng_chance(r, d->plazaChance)) {
            plazaGap = true;
            plazaW = rng_range(r, 420.0f, 1100.0f);
            plazaX = rng_range(r, d->x0 + 200.0f, d->x1 - 200.0f - plazaW);
        }

        while (x < d->x1 - 60.0f && w->buildingCount < cap) {
            // leave the plaza open (people gather there in a later milestone)
            if (plazaGap && x > plazaX && x < plazaX + plazaW) {
                x = plazaX + plazaW + rng_range(r, 4.0f, 30.0f);
                continue;
            }

            Building *b = &w->buildings[w->buildingCount];
            b->x = x;
            b->w = rng_range(r, NF_BLDG_MIN_W, NF_BLDG_MAX_W);
            b->h = rng_range(r, NF_BLDG_MIN_H, NF_BLDG_MAX_H) * (0.7f + d->towerChance * 0.4f);

            bool mega = !megaDone &&
                        (rng_chance(r, NF_MEGATOWER_CHANCE) || (d->x1 - x < 900.0f));
            if (mega) {
                b->h = rng_range(r, NF_MEGA_MIN_H, NF_MEGA_MAX_H);
                b->w = rng_range(r, 360.0f, 560.0f);
                b->isMega = true;
                megaDone = true;
            } else {
                b->isMega = false;
            }
            b->h = nf_clampf(b->h, 260.0f, NF_MEGA_MAX_H);
            b->y = NF_Y_BUILD_BASE - b->h;

            b->district = (u8)di;
            b->seed = (u32)rng_next(r);
            b->hasNeon = rng_chance(r, 0.55f);
            b->neonColorIdx = (rng_next(r) & 1) != 0 ? (u8)1 : (u8)0;
            b->logoSide = rng_chance(r, mega ? 0.9f : 0.12f);
            b->tiers = mega ? 2 : (u8)rng_u32(r, 0, 2);
            b->roofKind = (u8)rng_u32(r, 0, 5);
            b->billboardIdx = -1;   // attached by the billboards module later

            x += b->w + rng_range(r, NF_BLDG_GAP_MIN, NF_BLDG_GAP_MAX);
            w->buildingCount++;
        }
    }
}

void world_generate(World *w, u64 seed) {
    memset(w, 0, sizeof(*w));
    w->seed = seed;
    w->districtCount = NF_DISTRICT_COUNT;

    Rng r;
    rng_seed(&r, seed);

    gen_districts(w, &r);
    gen_parallax(w, &r);
    gen_buildings(w, &r);

    // shuffle corp ownership so corp order does not correlate with strip order
    for (int i = w->districtCount - 1; i > 0; i--) {
        int j = (int)rng_u32(&r, 0, (u32)i);
        u8 tmp = w->districts[i].corpIndex;
        w->districts[i].corpIndex = w->districts[j].corpIndex;
        w->districts[j].corpIndex = tmp;
    }
}

void world_free(World *w) {
    free(w->buildings);
    w->buildings = NULL;
    w->buildingCount = 0;
    free(w->skyline.items);
    free(w->distant.items);
    free(w->mid.items);
    w->skyline.items = w->distant.items = w->mid.items = NULL;
}

int world_district_at(const World *w, f32 x) {
    for (int i = 0; i < w->districtCount; i++) {
        if (x < w->districts[i].x1 || i == w->districtCount - 1) return i;
    }
    return w->districtCount - 1;
}

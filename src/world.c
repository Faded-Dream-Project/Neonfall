// ---------------------------------------------------------------------------
// world.c — city generation: districts, parallax layers, buildings.
//
// Everything derives from the world seed with a fixed call order, so the
// same seed always reproduces the exact same city.
// ---------------------------------------------------------------------------
#include "world.h"

#include "buildings.h"
#include "scenery_gen.h"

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
                          const SceneryGen *gp, int layer) {
    l->parallax = parallax;
    l->baseY = NF_WORLD_H * 0.86f * parallax;  // ground line in layer space
    l->count = 0;

    f32 cellMin = gp->silCellW[layer][0], cellMax = gp->silCellW[layer][1];
    f32 hMin = gp->silH[layer][0], hMax = gp->silH[layer][1];
    f32 megaH = gp->silMegaH[layer];
    u8 kind = gp->silKind[layer];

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
        it->kind = kind;
        if (megaH > 0.0f && rng_chance(r, 0.05f)) {
            h = rng_range(r, megaH * 0.75f, megaH);
            it->kind = (u8)(kind | 0x80);      // mega variant: base kind + bit 7
        }
        it->h = h;
        it->y = l->baseY - h;
        it->corpTint = rng_chance(r, 0.45f) ? (u8)rng_u32(r, 0, (u32)(NF_CORP_COUNT - 1)) : 255;
        it->seed = (u32)rng_next(r);
        l->count++;
        x += rng_range(r, cellMin, cellMax) * rng_range(r, 0.55f, 1.05f);
    }
}

static void gen_parallax(World *w, Rng *r, const SceneryGen *gp) {
    gen_sil_layer(&w->skyline,  r, NF_PARALLAX_SKYLINE,  gp, 0);
    gen_sil_layer(&w->distant,  r, NF_PARALLAX_DISTANT, gp, 1);
    gen_sil_layer(&w->mid,      r, NF_PARALLAX_MID,      gp, 2);
}

// ---------------------------------------------------------------------------
// Road network FIRST: one ramp per district boundary (alternating top->mid
// and mid->street), and a ground-level landing pad for every ramp that comes
// down to the street. The street strip itself spans the full world width.
// Buildings are generated after this and must keep the pads clear.
static void gen_roads(World *w) {
    memset(&w->roads, 0, sizeof(w->roads));
    for (int di = 1; di < w->districtCount; di++) {
        Ramp *rp = &w->roads.ramps[w->roads.rampCount++];
        rp->bx = w->districts[di].x0;
        if (di % 2 == 0) {
            rp->yTop = NF_Y_HIGHWAY_TOP;
            rp->yBot = NF_Y_HIGHWAY_MID;
            rp->toStreet = false;
        } else {
            rp->yTop = NF_Y_HIGHWAY_MID;
            rp->yBot = NF_Y_STREET - 40.0f;
            rp->toStreet = true;
            // the ramp body is at building depth near the ground — reserve
            // its x-range so no building can sit on the landing
            Rectangle *pad = &w->roads.pads[w->roads.padCount++];
            pad->x = rp->bx - 60.0f;
            pad->y = 0.0f;
            pad->width = 800.0f;    // bx-60 .. bx+740 (ramp + flare room);
                                    // v6: wide enough for three ad kiosks
            pad->height = 1.0f;     // x-range footprint, height unused
        }
    }
}

// does [x0, x1] overlap any street-level landing pad?
static bool on_road_pad(const World *w, f32 x0, f32 x1) {
    for (int i = 0; i < w->roads.padCount; i++) {
        const Rectangle *p = &w->roads.pads[i];
        if (x0 < p->x + p->width && x1 > p->x) return true;
    }
    return false;
}

// weighted shape pick from the scenery's mix
static u8 pick_shape(Rng *r, const SceneryGen *gp) {
    int total = 0;
    for (int i = 0; i < BSHAPE_COUNT; i++) total += gp->shapeMix[i];
    if (total <= 0) return BSHAPE_TOWER;
    int roll = (int)rng_u32(r, 0, (u32)(total - 1));
    for (int i = 0; i < BSHAPE_COUNT; i++) {
        roll -= gp->shapeMix[i];
        if (roll < 0) return (u8)i;
    }
    return BSHAPE_TOWER;
}

// the megatower shape of each scenery (index = scenery id)
static const u8 MEGA_SHAPE[5] = {
    BSHAPE_TOWER,       // megacity: classic tiered megatower
    BSHAPE_STALK_RING,  // orbital: tall hub ring on a stalk
    BSHAPE_STACK,       // foundry: stack cluster
    BSHAPE_DOME,        // cryo: giant glass dome
    BSHAPE_TOWER,       // harbor: tiered tower from the water
};

// ---------------------------------------------------------------------------
// Buildings (main layer): walk every district strip, place buildings with
// the scenery's gaps and shape mix; each district forces one megatower;
// some districts get a plaza gap. Road pads are skipped, so no building
// footprint touches a road.
static void gen_buildings(World *w, Rng *r, const SceneryGen *gp, int scIdx) {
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
            plazaW = rng_range(r, 300.0f, 680.0f);
            plazaX = rng_range(r, d->x0 + 200.0f, d->x1 - 200.0f - plazaW);
            if (w->plazaCount < 8) {
                w->plazas[w->plazaCount++] = (Rectangle){
                    plazaX, NF_Y_STREET - 330.0f, plazaW, 320.0f };
            }
        }

        while (x < d->x1 - 60.0f && w->buildingCount < cap) {
            // leave the plaza open (people gather there; ad kiosks stand in
            // it — see billboards.c)
            if (plazaGap && x > plazaX && x < plazaX + plazaW) {
                x = plazaX + plazaW + rng_range(r, 4.0f, 30.0f);
                continue;
            }

            f32 wTry = rng_range(r, gp->bldgMinW, gp->bldgMaxW);
            bool mega = !megaDone && rng_chance(r, gp->megaChance);
            if (mega) wTry = rng_range(r, 360.0f, 560.0f);
            u8 shape = mega ? MEGA_SHAPE[scIdx < 0 || scIdx >= 5 ? 0 : scIdx]
                            : pick_shape(r, gp);

            // final geometry (shape overrides applied BEFORE the placement
            // checks, so the checked rect is the real one)
            f32 bw = wTry;
            f32 bh = rng_range(r, gp->bldgMinH, gp->bldgMaxH) *
                     (0.7f + d->towerChance * gp->towerChanceMul * 0.4f);
            switch (shape) {
            case BSHAPE_STACK:
                bw = rng_range(r, 60.0f, 100.0f);
                bh = rng_range(r, 900.0f, 1500.0f);
                break;
            case BSHAPE_STALK_DISC:
            case BSHAPE_STALK_RING:
                bw = nf_clampf(bw * 0.45f, 60.0f, 170.0f);
                break;
            case BSHAPE_COOLING:
                bw *= 1.25f;
                break;
            case BSHAPE_ICE_SPIRE:
                bw *= 0.55f;
                break;
            case BSHAPE_DOME:
                bw = mega ? rng_range(r, 620.0f, 820.0f)
                         : rng_range(r, 280.0f, 420.0f);
                bh = mega ? rng_range(r, 900.0f, 1500.0f) : bw * 0.72f;
                break;
            case BSHAPE_CRANE_BLDG:
                bh = rng_range(r, 240.0f, 420.0f);
                break;
            default:
                break;
            }
            if (mega && shape != BSHAPE_DOME && shape != BSHAPE_STACK)
                bh = rng_range(r, gp->megaMinH, gp->megaMaxH);

            // v5: a building may not poke past its district's end into the
            // next district's strip (the last trial rect used to overhang by
            // up to bldgMaxW, overlapping the neighbor's buildings)
            if (x + bw > d->x1 - 4.0f) {
                bw = d->x1 - 4.0f - x;
                if (bw < 70.0f) {   // not enough room left in this district
                    x = d->x1 + 10.0f;
                    continue;
                }
            }

            // a trial rect may not STRADDLE the plaza start either: jump
            // past it, exactly like a road pad
            if (plazaGap && x < plazaX + plazaW && x + bw > plazaX) {
                x = plazaX + plazaW + rng_range(r, 4.0f, 30.0f);
                continue;
            }

            // road-first guarantee: never place a building on a street-level
            // ramp landing pad — skip past the whole pad instead
            if (on_road_pad(w, x, x + bw)) {
                // jump to the end of the overlapping pad and retry
                f32 skipTo = x;
                for (int i = 0; i < w->roads.padCount; i++) {
                    const Rectangle *p = &w->roads.pads[i];
                    if (x < p->x + p->width && x + bw > p->x)
                        skipTo = nf_maxf(skipTo, p->x + p->width + 4.0f);
                }
                x = skipTo + rng_range(r, 4.0f, 30.0f);
                continue;
            }

            Building *b = &w->buildings[w->buildingCount];
            memset(b, 0, sizeof(*b));   // deterministic padding bytes
            b->x = x;
            b->w = bw;
            b->h = nf_clampf(bh, 240.0f, gp->megaMaxH);
            b->isMega = mega;
            if (mega) megaDone = true;
            b->y = NF_Y_BUILD_BASE - b->h;

            b->district = (u8)di;
            b->seed = (u32)rng_next(r);
            b->hasNeon = rng_chance(r, scIdx == 0 ? 0.85f : 0.55f);
            b->neonColorIdx = (rng_next(r) & 1) != 0 ? (u8)1 : (u8)0;
            b->logoSide = rng_chance(r, mega ? 0.9f : 0.12f);
            b->tiers = mega ? 2 : (u8)rng_u32(r, 0, 2);
            b->roofKind = (u8)rng_u32(r, 0, 5);
            b->shape = shape;
            b->billboardIdx = -1;   // attached by the billboards module later

            x += b->w + rng_range(r, gp->gapMin, gp->gapMax);
            w->buildingCount++;
        }
    }
}

void world_generate_ex(World *w, u64 seed, int sceneryIdx) {
    memset(w, 0, sizeof(*w));
    w->seed = seed;
    w->districtCount = NF_DISTRICT_COUNT;

    const SceneryGen *gp = scenery_gen(sceneryIdx);

    Rng r;
    rng_seed(&r, seed);

    gen_districts(w, &r);
    gen_roads(w);          // road network first ...
    gen_parallax(w, &r, gp);
    gen_buildings(w, &r, gp, sceneryIdx);  // ... buildings fill the free space

    // shuffle corp ownership so corp order does not correlate with strip order
    for (int i = w->districtCount - 1; i > 0; i--) {
        int j = (int)rng_u32(&r, 0, (u32)i);
        u8 tmp = w->districts[i].corpIndex;
        w->districts[i].corpIndex = w->districts[j].corpIndex;
        w->districts[j].corpIndex = tmp;
    }
}

void world_generate(World *w, u64 seed) {
    world_generate_ex(w, seed, 0);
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

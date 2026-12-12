// ---------------------------------------------------------------------------
// scenery_gen.h — per-scenery WORLD GENERATION parameters.
//
// v3's sceneries were palette swaps: one shared city layout, different tints.
// v4 gives every scenery its own generator: building widths/heights/gaps,
// megatower frequency, silhouette kinds on the parallax layers and the shape
// mix of the main-layer towers (see Building.shape / buildings.c). The world
// is regenerated on every scenery switch (deterministic: seed + scenery).
// ---------------------------------------------------------------------------
#ifndef NF_SCENERY_GEN_H
#define NF_SCENERY_GEN_H

#include "util.h"

// Building.shape flavors (draw-time shapes in buildings.c). A scenery mixes
// several shapes; the mix is what makes the skylines read differently.
enum {
    BSHAPE_TOWER = 0,     // classic tiered tower (megacity)
    BSHAPE_STALK_DISC,    // thin stalk with a disc/box crown (orbital)
    BSHAPE_STALK_RING,    // thin stalk with an open ring crown (orbital)
    BSHAPE_STACK,         // industrial smokestack (foundry)
    BSHAPE_REFINERY,      // low wide refinery block w/ pipes (foundry)
    BSHAPE_COOLING,      // cooling tower: waist silhouette (foundry)
    BSHAPE_ICE_SPIRE,     // hex ice spire (cryo)
    BSHAPE_DOME,          // giant glass dome (cryo)
    BSHAPE_WATER_TOWER,  // tower on a pier deck (harbor)
    BSHAPE_CRANE_BLDG,    // warehouse/containers block (harbor)
    BSHAPE_COUNT,
};

// silhouette kinds for the parallax layers (render.c draw_sil_layer)
enum {
    SILK_BLOCK = 0,       // plain block
    SILK_TOWER,          // tower with a cap stripe
    SILK_SPIRE,          // thin spire
    SILK_STACK,          // smokestack with a wider base
    SILK_COOLING,        // cooling tower (waist)
    SILK_DOME,           // dome on a podium
    SILK_DISC,           // disc on a stalk
    SILK_CRANE,          // harbor crane silhouette
    SILK_COUNT,
};

typedef struct SceneryGen {
    // main street layer
    f32 bldgMinW, bldgMaxW;
    f32 bldgMinH, bldgMaxH;
    f32 gapMin, gapMax;          // gap between buildings
    f32 megaChance;
    f32 megaMinH, megaMaxH;
    f32 towerChanceMul;          // district height character multiplier
    u8  shapeMix[BSHAPE_COUNT];  // relative weights (0 = never)

    // parallax layers: skyline, distant, mid
    f32 silCellW[3][2];          // cell width min/max
    f32 silH[3][2];               // height min/max
    f32 silMegaH[3];              // mega variant height (0 = none)
    u8  silKind[3];               // SilItem kind for the layer
} SceneryGen;

// The parameter set of scenery idx (0..4). Static storage, valid forever.
const SceneryGen *scenery_gen(int idx);

#endif // NF_SCENERY_GEN_H

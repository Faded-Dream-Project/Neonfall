// ---------------------------------------------------------------------------
// scenery_gen.c — the five per-scenery generation profiles. Each table entry
// is a skyline CHARACTER, not a palette: widths, heights, gaps, megatower
// frequency, tower shapes and parallax silhouette kinds all differ. Tinting
// alone cannot reproduce any of these numbers.
// ---------------------------------------------------------------------------
#include "scenery_gen.h"
#include "world.h"

#include <string.h>

static SceneryGen GEN[5];   // one per scenery (NF_SCENERY_COUNT)

static void gen_init(void) {
    SceneryGen *g;

    // --- 0. NEON MEGACITY: dense tall overlapping towers, tight gaps ------
    g = &GEN[0];
    memset(g, 0, sizeof(*g));
    g->bldgMinW = 190.0f;  g->bldgMaxW = 460.0f;
    g->bldgMinH = 500.0f;  g->bldgMaxH = 1900.0f;
    g->gapMin = 26.0f;     g->gapMax = 80.0f;      // sky shows between towers
    g->megaChance = 0.08f;
    g->megaMinH = 2100.0f; g->megaMaxH = 2900.0f;
    g->towerChanceMul = 1.0f;
    g->shapeMix[BSHAPE_TOWER] = 10;
    g->silCellW[0][0] = 150; g->silCellW[0][1] = 340;
    g->silCellW[1][0] = 130; g->silCellW[1][1] = 320;
    g->silCellW[2][0] = 120; g->silCellW[2][1] = 300;
    g->silH[0][0] = 60;  g->silH[0][1] = 220;
    g->silH[1][0] = 70;  g->silH[1][1] = 210;
    g->silH[2][0] = 60;  g->silH[2][1] = 170;
    g->silMegaH[0] = 300; g->silMegaH[1] = 240; g->silMegaH[2] = 190;
    g->silKind[0] = SILK_BLOCK;
    g->silKind[1] = SILK_TOWER;
    g->silKind[2] = SILK_BLOCK;

    // --- 1. ORBITAL SKY CITY: airy thin stalks with discs/rings, huge gaps
    g = &GEN[1];
    memset(g, 0, sizeof(*g));
    g->bldgMinW = 200.0f;  g->bldgMaxW = 480.0f;   // stalk shapes use ~45%
    g->bldgMinH = 700.0f;  g->bldgMaxH = 2200.0f;
    g->gapMin = 280.0f;    g->gapMax = 900.0f;     // sky between towers
    g->megaChance = 0.10f;
    g->megaMinH = 2200.0f; g->megaMaxH = 3000.0f;
    g->towerChanceMul = 0.8f;
    g->shapeMix[BSHAPE_STALK_DISC] = 6;
    g->shapeMix[BSHAPE_STALK_RING] = 3;
    g->shapeMix[BSHAPE_TOWER] = 3;                 // podium platforms
    g->silCellW[0][0] = 150; g->silCellW[0][1] = 340;   // v5: fill the sky
    g->silCellW[1][0] = 130; g->silCellW[1][1] = 300;
    g->silCellW[2][0] = 110; g->silCellW[2][1] = 260;
    g->silH[0][0] = 110; g->silH[0][1] = 300;
    g->silH[1][0] = 120; g->silH[1][1] = 330;
    g->silH[2][0] = 100; g->silH[2][1] = 270;
    g->silMegaH[0] = 340; g->silMegaH[1] = 300; g->silMegaH[2] = 260;
    g->silKind[0] = SILK_DISC;
    g->silKind[1] = SILK_DISC;
    g->silKind[2] = SILK_DISC;   // v6: SPIRE triangles read as pine trees

    // --- 2. TOXIC FOUNDRY: low wide refineries + tall thin stacks ----------
    g = &GEN[2];
    memset(g, 0, sizeof(*g));
    g->bldgMinW = 260.0f;  g->bldgMaxW = 620.0f;
    g->bldgMinH = 240.0f;  g->bldgMaxH = 640.0f;   // low skyline
    g->gapMin = 60.0f;     g->gapMax = 160.0f;     // pipe bridges cross them
    g->megaChance = 0.05f;
    g->megaMinH = 1200.0f; g->megaMaxH = 1700.0f;  // stack clusters
    g->towerChanceMul = 0.45f;
    g->shapeMix[BSHAPE_REFINERY] = 6;
    g->shapeMix[BSHAPE_STACK] = 4;
    g->shapeMix[BSHAPE_COOLING] = 2;
    g->shapeMix[BSHAPE_TOWER] = 1;
    g->silCellW[0][0] = 180; g->silCellW[0][1] = 420;
    g->silCellW[1][0] = 160; g->silCellW[1][1] = 380;
    g->silCellW[2][0] = 140; g->silCellW[2][1] = 340;
    g->silH[0][0] = 140; g->silH[0][1] = 380;
    g->silH[1][0] = 120; g->silH[1][1] = 320;
    g->silH[2][0] = 100; g->silH[2][1] = 260;
    g->silMegaH[0] = 420; g->silMegaH[1] = 360; g->silMegaH[2] = 300;
    g->silKind[0] = SILK_STACK;
    g->silKind[1] = SILK_COOLING;
    g->silKind[2] = SILK_BLOCK;

    // --- 3. CRYO ARCOLOGY: sparse giants, glass domes, ice spires ---------
    g = &GEN[3];
    memset(g, 0, sizeof(*g));
    g->bldgMinW = 240.0f;  g->bldgMaxW = 520.0f;
    g->bldgMinH = 600.0f;  g->bldgMaxH = 1500.0f;
    g->gapMin = 160.0f;    g->gapMax = 420.0f;     // breathing room
    g->megaChance = 0.28f;                          // the domes ARE megas
    g->megaMinH = 900.0f;  g->megaMaxH = 1600.0f;
    g->towerChanceMul = 0.85f;
    g->shapeMix[BSHAPE_ICE_SPIRE] = 5;
    g->shapeMix[BSHAPE_TOWER] = 4;
    g->shapeMix[BSHAPE_DOME] = 1;                   // non-mega small domes
    g->silCellW[0][0] = 300; g->silCellW[0][1] = 700;
    g->silCellW[1][0] = 260; g->silCellW[1][1] = 600;
    g->silCellW[2][0] = 220; g->silCellW[2][1] = 520;
    g->silH[0][0] = 120; g->silH[0][1] = 320;
    g->silH[1][0] = 130; g->silH[1][1] = 340;
    g->silH[2][0] = 110; g->silH[2][1] = 280;
    g->silMegaH[0] = 380; g->silMegaH[1] = 340; g->silMegaH[2] = 300;
    g->silKind[0] = SILK_DOME;
    g->silKind[1] = SILK_SPIRE;
    g->silKind[2] = SILK_DOME;

    // --- 4. SUNKEN HARBOR: towers rising from water, cranes, containers ---
    g = &GEN[4];
    memset(g, 0, sizeof(*g));
    g->bldgMinW = 220.0f;  g->bldgMaxW = 480.0f;
    g->bldgMinH = 500.0f;  g->bldgMaxH = 1700.0f;
    g->gapMin = 90.0f;     g->gapMax = 260.0f;
    g->megaChance = 0.05f;
    g->megaMinH = 1900.0f; g->megaMaxH = 2500.0f;
    g->towerChanceMul = 1.05f;
    g->shapeMix[BSHAPE_TOWER] = 6;
    g->shapeMix[BSHAPE_WATER_TOWER] = 2;
    g->shapeMix[BSHAPE_CRANE_BLDG] = 2;             // low container blocks
    // v6: taller + denser far layers — with 90-260px gaps the old 80-300px
    // silhouettes left huge black voids between the harbor towers
    g->silCellW[0][0] = 150; g->silCellW[0][1] = 340;
    g->silCellW[1][0] = 130; g->silCellW[1][1] = 300;
    g->silCellW[2][0] = 115; g->silCellW[2][1] = 270;
    g->silH[0][0] = 180; g->silH[0][1] = 520;
    g->silH[1][0] = 160; g->silH[1][1] = 460;
    g->silH[2][0] = 140; g->silH[2][1] = 380;
    g->silMegaH[0] = 320; g->silMegaH[1] = 280; g->silMegaH[2] = 240;
    g->silKind[0] = SILK_CRANE;
    g->silKind[1] = SILK_BLOCK;
    g->silKind[2] = SILK_TOWER;
}

const SceneryGen *scenery_gen(int idx) {
    static bool ready = false;
    if (!ready) { gen_init(); ready = true; }
    return &GEN[idx < 0 || idx >= 5 ? 0 : idx];
}

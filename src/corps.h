// ---------------------------------------------------------------------------
// corps.h — the fictional corporations of Neonfall.
// Purely visual flavor: corps own districts, tint palettes, draw their logos
// on towers/billboards and feed the news ticker. There is no simulated
// rivalry logic — only names, colors and shapes.
// ---------------------------------------------------------------------------
#ifndef NF_CORPS_H
#define NF_CORPS_H

#include "util.h"

#define NF_CORP_COUNT 8

typedef enum {
    CORP_AEGIS,        // AEGIS DYNAMICS
    CORP_HEXASOLAR,    // HEXASOLAR
    CORP_KURINOWA,     // KURINOWA HEAVY INDUSTRIES
    CORP_MERIDIAN,     // MERIDIAN FLUX
    CORP_NYX,          // NYX BIOFORMS
    CORP_OBSIDIAN,     // OBSIDIAN ORBITAL
    CORP_PULSECODE,    // PULSECODE
    CORP_VERDANT,      // VERDANT SYSTEMS
} CorpId;

// procedural logo styles
typedef enum {
    LOGO_SHIELD,    // shield outline + chevron
    LOGO_HEX,       // hexagon + sun disc
    LOGO_GATE,      // torii gate + rising bar
    LOGO_PULSE,     // circle + pulse line
    LOGO_EYE,       // eye with slit pupil
    LOGO_ORBIT,     // planet + orbit ellipse
    LOGO_WAVE,      // square wave trace
    LOGO_LEAF,      // leaf + circuit vein
    LOGO_KIND_COUNT,
} LogoKind;

typedef struct Corp {
    const char *name;
    const char *tagline;
    Color primary;     // main brand color
    Color secondary;   // accent / trim
    Color logo;        // logo stroke color
    int logoKind;      // LogoKind
} Corp;

const Corp *corps_get(int id);            // id in [0, NF_CORP_COUNT)

// Draw the corp logo centered at (x, y) with half-size `size`.
// tint.a == 0 uses the corp's own logo color.
void corps_draw_logo(int id, f32 x, f32 y, f32 size, Color tint, f32 glow,
                     f32 z);

// Fictional corporate-rivalry headline for the news ticker. Fills `out`
// (n bytes) from a template with random corps/products/figures. Purely
// narrative flavor — nothing here is simulated anywhere.
void corps_next_headline(Rng *r, char *out, int n);

#endif // NF_CORPS_H

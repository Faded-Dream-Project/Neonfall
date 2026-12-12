// ---------------------------------------------------------------------------
// adcopy.h — the advertising copy library.
//
// Every ad is a FULL message: "BRAND // tagline [price/CTA]". Single-word
// banners are gone; short vertical banners stack the 2-3 words of a complete
// slogan. All copy is original, fictional and satirical, one voice per
// corporation.
//
// Dedupe rule (the owner's requirement): within a district a line may repeat
// only after every other line of that district's pool was used — a
// per-district round-robin over a seed-shuffled pool. Because generation
// walks buildings left-to-right, consecutive ads in a view get consecutive
// pool entries, so a frame can never show the same message twice (well under
// the "no message more than twice per frame" bar).
// ---------------------------------------------------------------------------
#ifndef NF_ADCOPY_H
#define NF_ADCOPY_H

#include "util.h"

#define NF_AD_CORP_COUNT 9   // 8 corporations + 8 = citywide independents

typedef struct AdMessage {
    u8 corp;              // 0..7 corp voice, 8 = independent (brand baked into line)
    const char *line;     // complete tagline, may include price/CTA
} AdMessage;

typedef struct AdSlogan {
    u8 corp;              // voice for coloring only
    const char *words;    // 2-3 short words, space separated — a complete
                          // (if terse) slogan for stacked vertical banners
} AdSlogan;

// Build the per-district pools from the world seed and the district->corp map.
// corpOfDistrict[i] is district i's owning corp index (see World.districts).
void adcopy_init(u64 seed, const u8 *corpOfDistrict, int districtCount);

// Pick + consume the next line of district `d` whose message fits `maxW`
// pixels at font size `fs` (two-line measure: the wider of brand / tagline).
// `x` is the world-x of the panel: a line never re-serves within
// NF_AD_SPACING world px of its previous serving (spatial dedupe — one
// zoom-1 view can never show the same message twice).
// Returns NULL when no line of the pool fits: the caller then SKIPS the ad
// (nothing unreadable is ever placed; the draw-time shrink-to-fit net only
// covers transient window/zoom sizes, not generation).
const AdMessage *ad_next_for_px(int d, f32 maxW, f32 fs, f32 x);

// Same, but measures only the TAGLINE (for kinds that draw logo + tagline
// with no brand row: PRICE / STARS / MORPH / HOLO).
const AdMessage *ad_next_line_for_px(int d, f32 maxW, f32 fs, f32 x);

// Pick + consume the next line regardless of width (scrolling formats).
const AdMessage *ad_next(int d);

// Pick + consume the next stacked-banner slogan of district `d` whose longest
// word fits `maxWordW` px at `fs` and whose word stack fits `maxStackH` px.
const AdSlogan *ad_slogan_for_px(int d, f32 maxWordW, f32 maxStackH, f32 fs,
                                 f32 x);

// v6 per-corp pools: billboards on a district's facades may advertise OTHER
// corps too (the owner's brand-mix rule). Same fitting/round-robin rules as
// the district pickers, but served from the corp's own voice pool.
const AdMessage *ad_next_corp_for_px(int corp, f32 maxW, f32 fs, f32 x);
const AdMessage *ad_next_line_corp_for_px(int corp, f32 maxW, f32 fs, f32 x);
const AdSlogan *ad_slogan_corp_for_px(int corp, f32 maxWordW, f32 maxStackH,
                                      f32 fs, f32 x);

// Compose the display message into buf: "BRAND // LINE" (independents carry
// their brand inside the line already). Returns the written length.
int ad_compose(const AdMessage *m, char *buf, int n);

// Total line counts (for the selftest's 150+ assertion).
int adcopy_message_count(void);
int adcopy_slogan_count(void);
int adcopy_fallback_count(void);  // diagnostics: picks that fit nothing

#endif // NF_ADCOPY_H


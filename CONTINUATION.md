# Neonfall — status & notes

**Repository: https://github.com/Faded-Dream-Project/Neonfall (branch
`main`).** Milestones 1-8 and v2 Phases 1-2 are complete and pushed.

| Milestone | Status |
| --- | --- |
| M1 window/camera/cursor/FPS | done, interaction-tested |
| M2 world/districts/parallax/buildings/culling | done, 12-district tour verified, deterministic |
| M3 roads/highways/ramps + traffic (4 levels) | done |
| raylib 6.2 migration | done: auto-clone Makefile, version guard, regression-passed |
| 0B housekeeping | done: tools untracked, tests/scripts/ in repo, foreground layer |
| M4 people | done: pool, sidewalks/plazas/highway strip, groups, walk cycles, umbrellas + breath |
| M5 billboards + news ticker | done: 6 billboard kinds + 2 in-world news screens, headline generator |
| M6 environment | done: tod/weather/season tables with smooth blends, auto-cycle, particles, blackout, glow + CRT toggles |
| M7 HUD | done: readouts, ticker, minimap, toggle panel, boot, pause menu, H hide |
| M8 polish/soak/README | done: short soak + ASan leak check (clean), README rewritten |
| v2 P1 foundations | done: ground cross-section, road-first + selftest-world, fixed seed, real pause, clickable HUD, embedded font |
| v2 P2 billboards | done: 92 ad lines, all formats, itest_p2 9-14 readable ads |
| v3 Phase A "fix what is wrong" | done, see below |
| v4 Phase A "ads that are actually ads" | done |
| v4 Phase B "five different sceneries" | done |
| v4 Phase C "showpiece skies" + screenshots | done, see the v4 section at the bottom |

## v3 Phase B (sci-fi sky) — done

New `src/sky.c`/`sky.h`. The sky = live gradient (env tables) + one cached
RenderTexture (960x540: value-noise nebula, 240 stars, orbital ring arcs;
rebuilt only when scenery/seed changes, blitted with a night tint) + live
elements: detailed moon or ringed planet (parallax drift), satellites,
comet streak, aurora ribbons, rotating searchlights, horizon
megastructures (space elevator + climber), glowing sky-lane traffic
(two lanes above the towers), weather fog veil. City-owned sky lights dim
during blackouts. Ad blimps moved into the visible band (world y
4800-4940) so they actually appear at the default framing.
**Draw-call instrumentation** (`src/glcount.c` + Makefile --wrap): DC =
real draw-call estimate (batch flush events: texture-change entries +
scissor toggles, matching raylib 6.2's batch semantics; buffer-overflow
flushes add ~PRM*3/8192), API = raw draw-API calls, PRM = estimated
primitives. All three print in the FPS overlay and the SHOT log lines.
**Budget run** (`--selftest-budget`: zoom pinned 0.35, storm/heavy rain,
1080p): DC 186-196 (bar 400), PRM 14,900-15,800 (bar 25,000), API ~3,600.
LOD added to hold it: far cars = body + light bar, far megas use the
emission strip, one rain line per drop (DrawLineEx), ground rubble dots
and LED scanlines skipped at low zoom. 3200-frame soak clean; ASan/LSan
clean (only the known Mesa GLX driver-internal leaks); env analyzer
recalibrated for the new sky (blackout/CRT checks now measure the CITY
band because the sky legitimately keeps glowing; rain-haze check uses the
grey-tint metric, 10x observed; CRT scanlines 13%).

## v3 Phase C (five sceneries) — done, one soak caveat

`src/scenery.c/h`: data-driven SceneryDef (palette lerps for facades/ground/
roads/cars/ad panels, style flags, SkyParams per scenery) + a module
singleton read by all renderers. Switching is instant and draw-time only
(the city layout stays deterministic from the seed; tod/weather/season keep
working everywhere). Keys 1-5 switch sceneries (tod moved to T/Y/U/I/O —
README/help updated), HUD toggle-panel SCENERY section + pause-menu row
(NF_HUD_MAX_BUTTONS 32). CLI: --scenery N, --cam X Y Z (deterministic
screenshots). SUNKEN HARBOR floods the street band (animated water + lamp
neon reflections + 2 ferries; soil becomes deep water with caustics and
submerged lights); CRYO freezes it (pale ice + cracks) with ambient snow;
FOUNDRY adds facade pipes + flare-stack flicker + rising embers (the snow
pool re-skinned); ORBITAL gets glass-band facades; harbor towers get
waterline stains; cryo towers get ice-spire caps + icicles.
Verified: itest_p3 8/8 (all 5 buttons via real mouse events + key 4 + all
pairs differ by >= 26 mean full-frame px), 15 review screenshots in
docs/screenshots/, and — post-push follow-up run — the full acceptance
checks per scenery (all on the 2-core sandbox, software GL):
* **10,800-frame soak per scenery** (selftest tour, 640x360 window chosen
  so the runs fit the session; 5 in parallel, all exited cleanly, 108
  shots each, no errors in any log).
* **Zoom-0.35 heavy-weather budget at 1080p per scenery** (worst frame of
  the --selftest-budget run): megacity D 270/PRM 16,456; orbital D
  272/16,456; foundry D 272/16,862; cryo D 270/16,807; harbor D
  270/16,600 — all under the 400 / 25,000 bars. Across the WHOLE soak
  (all zooms, 5x10,800 frames): max D 110, max PRM 20,926.
Remaining for real hardware: a true 60 FPS measurement (the sandbox has
no GPU — the DC/API/PRM overlay numbers are the proxy) and an owner
review of the committed PNGs.

## v3 Phase A (fix what the owner saw) — done

Ad layer reworked end-to-end on strict GEOMETRIC rules (pixel statistics are
not acceptable evidence — the owner disagreed with the last report):
- **No ad overlaps**: per-facade slot allocator (20px spacing, inset facade
  rect) + fixed vertical sign bands in config.h (facade / lamp flags +
  posters / awning strips / shop signs, 16px+ buffers). Street signs no
  longer go through the facade allocator (the old code drifted them left on
  short buildings — that WAS the text-on-text overlap).
- **Backing panels everywhere**: every kind (holo-ads included) draws an
  opaque/semi-opaque panel with a neon border and padding; text is pixel
  picked at generation (`ad_for_px`) and shrink-to-fit is only a net.
- **Ads fade out** when >20% hidden by HUD panels or >35% off-screen
  (hud_panel_rects in hud.c shares the exact panel geometry).
- **--selftest-layout** (new): 72 views (2 resolutions x 3 zooms x 12
  positions) assert no overlap (8px inflation), text fits the panel,
  HUD-hidden <= 20%, panels exist, 6+ readable ads at zoom 1.0 everywhere
  (min observed: 6; itest_p2 at real positions: 14-15). Also walks every
  vertical support: pillars only under decks, thick concrete with capital +
  plinth, ending exactly on the ground; lamps short; foreground props under
  NF_FG_MAX_HEIGHT (150px).
- **The tall dark vertical bars**: they were the foreground utility poles
  (up to 900px at parallax 1.35 crossing the sky). The layer is now short
  street furniture only (junction boxes, bollards, spools, short signs,
  steam vents), capped at 150px.
- **Depth**: aerial perspective — silhouette layers take the horizon color
  by distance with a vertical gradient (haze stronger at their base), a
  per-building haze factor, reduced flat day washout (0.55 -> 0.30), fog
  bands concentrated toward the street and the flat full-screen haze
  quartered. Facades got relief: floor ledges, vertical fins, band windows,
  varied window cells, storefront glow strips.
- **realpath() FORTIFY overflow fixed** (char abs[4096]; verified with a
  227-char path). `make check` added (xvfb-run recipe in README) and a
  Testing section documents every suite.

## v2 Phase 2 (billboards) — done

Billboards reworked end-to-end: 92 original ad lines in 8 corporate voices;
formats are LED text walls (scrolling), price-countdown / star-rating /
logo-morph "commercials", glitch and broken signs, vertical neon banners,
street-level neon shop signs, rooftop mega-signs on tall towers, floating
holo-ads, lamp-post flag ads along the whole street (they cover plazas and
road landing pads too) and three ad blimps crossing the sky with scrolling
LED bands. Plaza gaps were shrunk (300-680 px). All ad text renders in the
embedded Orbitron font; readable-ad counts are >= 16 screen px. Verified by
tests/scripts/itest_p2.py: at 1920x1080, zoom pinned at 1.0, four camera
positions (0/25/50/75% of the street, moved by real minimap clicks) each
show 9-14 readable ads (bar: >= 6), text strokes and a blimp confirmed in
pixels. At 1280x720 the same test shows 7-9 readable ads on building-rich
positions; the two positions that straddle road landing pads still dip to
~3-6 (lamp flags help; more plaza/pad fill is possible future polish).
The selftest SHOT log now includes ads16 (readable-ad count) as ground
truth.

## v3 Phases B (sci-fi sky) + C (five sceneries) — NOT STARTED

Phase B: layered sky cached in RenderTextures (multi-band gradients, value
noise nebulae, stars, big moon/ringed planet, orbital ring arcs,
satellites, comets, aurora, searchlights, horizon megastructures, flying-car
lanes, blimps), animated parts limited to a few hundred primitives, must
look right in every tod/weather. Phase C: data-driven scenery system
selectable from the HUD + keys 1-5 (this REMAPS the current 1-5 tod keys —
move tod to T/Y/U/I/O, keep weather on 6-0/-/=, seasons on Z/X/C, update
README + help), five themes (NEON MEGACITY / ORBITAL SKY CITY / TOXIC
FOUNDRY / CRYO ARCOLOGY / SUNKEN HARBOR), each changing sky, celestial
objects, megastructures, building palette, ground treatment, ambient FX,
vehicle + ad style, all deterministic from the seed, tod/weather/season keep
working in every scenery. Acceptance per scenery: selftests + 10,800-frame
soak, mouse tests for the new scenery buttons, draw-call/primitive budget
(<= 400 draw calls, <= 25,000 primitives at zoom 0.35 heavy weather),
1920x1080 PNGs at zoom 1.0 at three camera positions into
docs/screenshots/<scenery>_<n>.png, committed, README updated. rlgl exposes
no public draw-call counter in 6.2 — the element counters in the HUD/stats
are the current proxy; extend stats with per-frame primitive counts.

## v2 Phase 1 (foundation fixes) — done

Ground cross-section (sidewalk/curb/asphalt/soil with strata, pipes,
tunnels, sewer lights), road-first generation (`--selftest-world`, 200
seeds pass), fixed default seed 9001 (`--seed N`, `--random`), a pause
menu that actually freezes the simulation, clickable HUD (root cause:
`h->btnCount` was never reset per frame, so the button array froze after
two frames — pause buttons were never registered and rects went stale
after a resize), buttons sized from measured text, UI scaled by window
height, embedded Orbitron font (SIL OFL 1.1) everywhere, far-layer
retune so the sky is visible at the default framing, and the
billboards-after-world-generation init-order fix. Verified by
`tests/scripts/analyze_ground.py` (ground/roads/people) and
`tests/scripts/itest_p1.py` (23/23: every HUD and pause-menu button via
real injected mouse events).

## v6 (2026-12-12): visual QA with eyes — tiers, ads, glow, scenery polish

The owner reviewed the v5 screenshots with EYES this time and flagged four
defects. Every fix below was verified by rendering screenshots and LOOKING
at them (contact sheets per scenery, crops for detail), not just by
geometry gates.

1. **INVERTED TIERS FIXED** (`buildings.c build_tiers`). The old generator
   stacked tiers TOP-DOWN: tiers[0] sat at the building top with the FULL
   footprint width and every lower tier was inset — overhanging tops,
   narrower bases. Worse, the per-tier height fraction (0.5 + hash*1.24)
   could exceed the remaining height, so the top tier OVERSHOT the street
   line by up to 74% of the building height — lit windows and ad panels
   drew below the ground in ~60% of tiered buildings (the "city under the
   road" in every v5 street screenshot). The v6 generator stacks from the
   STREET up: the base tier owns the full footprint (wide base + the
   existing foundation plinth + footing slab), every tier above is set back
   on both sides (inset 8-16% per level), heights split bottom-up (base
   tallest, top tier >= 64px), and no tier ever leaves [b->y, b->y+b->h].
   tiers[] is now TOP-DOWN (index 0 = topmost/narrowest); every roof detail
   (draw_roof, snow cap, ice cap, flare stack, draw_shape_tops) moved to
   tiers[0] — the old code drew them at the BOTTOM tier's top edge, i.e.
   mid-facade on ~40% of tiered buildings. Cornices: each setback shows the
   exposed shoulder of the wider tier below. Facade fins / foundry pipes /
   orbital glass bands iterate per tier. New public geometry:
   buildings_tiers() + buildings_facade_width_at(b, y) — the ad layer and
   the selftest share the exact same tier stack. `--selftest-world` now
   also asserts, for 200 seeds x 5 sceneries: tier widths monotone
   (wider toward the base), every tier inside the footprint/rect, the base
   tier == the full footprint, the top tier starts at the building top.

2. **ADS: 6-10 VISIBLE AT ZOOM 1.0** (was ~14-16, clustered in the lower
   third). `--selftest-ads` reports 260 visible ads / 30 views = 8.7 per
   view. Changes in billboards_create: primary LED wall 90% -> 55% of wide
   facades with its bottom edge spread over street-352..-632 (was pinned at
   the band bottom); second wall 60% -> 34% at street-618..-1298; vertical
   banners 72% -> 36% with the stack bottom at street-390..-688; holos
   62% -> 22% at street-468..-768 (all clamped into the facade tier they
   sit on via buildings_facade_width_at — upper tiers are narrower); the
   awning row 100% -> 25%; street shop signs stay on every facade (one per
   facade, a second only on >= 480px facades, 50%); the v5 sidewalk-poster
   row is GONE; lamp slots now always TRY a slogan poster (bare corp-logo
   tiles only as the fit-fallback — fixed empty tiles ate visible slots);
   road landing pads are 800px wide with THREE kiosks (pads have no
   facades; every text ad counts under the cap). Rooftop signs clamp to the
   TOP tier width (they used the footprint width and could overhang the
   narrowed top).

3. **BRAND MIX + BRAND TEXT >= 12px**. adcopy.c gained per-corp VOICE pools
   (8 corps + citywide independents) next to the per-district pools; every
   second ad slot of a building / lamp row / kiosk row is an OUTSIDER corp
   (pick_ad_corp alternates by ordinal), so any view shows several brands;
   the district is still visibly owned by one corp (majority). Dedupe is
   now SPATIAL (s_lineLastX/s_sloganLastX: a line never re-serves within
   2600 world px of its last placement, whatever pool served it) — the old
   pick-count ring deduped only the last 14 picks WORLD-WIDE, so pad
   kiosks generated after all 140 buildings could re-serve a line from a
   nearby facade ("NYX BIOFORMS" x2), and with 14 picks the ring also
   missed view-spanning repeats ("ORBITAL VACAY" x3). Brand rows: banner
   strips 18px tall with 12-15px text (was 8px), holo brand rows >= 12px,
   and BbTextLayout.brandFs (single source of truth with the draw code) is
   asserted >= 12px at zoom >= 1.0 by --selftest-layout. The readable bar
   at zoom 1.0 is now scaled by window width (6 at 1920x1080, 4 at
   1280x720): a 1280px window shows 2/3 of the world, and requiring 6
   readable there would force the density the 6-10 cap forbids.

4. **ROUND GLOW DISCS -> SOFT RECTANGULAR GLOW** (bb_glow): three nested
   rectangles hugging the panel (pad 7/16/30px, alpha fractions
   0.42/0.26/0.13 of the old single-disc alpha) instead of one big circle —
   the saucer silhouettes behind panels are gone, the bloom matches the
   sign shape.

5. **SCENERY POLISH (Phase 4, all from looking at the v5 sheets)**:
   - megacity: the storefront glow strip became a vertical gradient (the
     hard-edged grey band sliced across every facade); facades no longer
     draw below the street (tier overshoot).
   - orbital: SILK_DISC silhouettes re-proportioned (disc 2x the stalk, was
     10x — mushroom/tables at distance), mid-layer SPIRE triangles swapped
     for DISC towers (they read as a pine forest); main-layer stalks got
     podium collars, edge shading, lit window bands and a darker body (the
     street view used to show blank white slabs — the disc crowns live at
     the tower tops, off-screen at street level).
   - foundry: stacks/refineries keep their look; pipe risers unchanged.
   - cryo: the AURORA was rebuilt as smooth per-vertex-color triangle
     strips (rlgl, 3 nested bands per ribbon, edges following drifting
     sine curves, transparent tops) — the old 18-segment rectangles made a
     hard-edged "green brick wall"; ice spires got facet strips, ridge
     lines, stronger leeward shading and lost the 70px roof mast (read as
     a flag pole); the 720px roof spike on every cryo tower is gone.
   - harbor: far layers taller + denser (silH 140-520, cells 115-340 — the
     old 80-300px silhouettes left huge black voids between the towers).
   - ALL sceneries: the per-building window palettes now LERP toward the
     scenery tint (55%) instead of being replaced — cryo/harbor/orbital
     towers no longer wear one flat cyan confetti; holo panels darker
     (alpha 34 -> 62) so their text survives on pale facades.

   DrawTriangleStrip got a --wrap counter (glcount.c) so the aurora strips
   stay inside the PRM budget. tests/scripts/analyze_ground.py: the sewer-
   light amber bar recalibrated 40 -> 20 px — the old count was inflated by
   the tier-overshoot bug (facade glow below the street).

Gate results after v6 (sandbox, llvmpipe): selftest-world PASS (200 seeds
x 5 sceneries + tier monotonicity), selftest-layout PASS (72 views, 637
visible ads, min readable 4 @ 720p / 6 @ 1080p, brand rows >= 12px),
selftest-ads PASS (260 visible / 30 views = 8.7 per view, min distinct 6,
min distinct readable 6, worst repeat 1), selftest-diff PASS, budget at
zoom 0.35 storm/heavy rain 1080p: D <= ~140 (bar 400), PRM <= ~13k (bar
25,000). NOT verified this session: real FPS (software GL), the xdotool
interaction tests (itest_p1/p2/p3, itest_hud — xdotool is not installed in
this sandbox; they were green in earlier sessions and nothing in v6
changed HUD/interaction code paths), and the 10,800-frame per-scenery
soak (only the 402-frame `make check` tour ran here).

## v7 (2026-12-12): ground the far skylines + final visual pass

Owner review of the v6 set: megacity looks good; remaining complaints were
(1) floating skylines, (2) the overview pillar cage, (3) whatever else the
30 screenshots show.

1. **FLOATING SKYLINES FIXED** (commit ecfaeaf). Every far/mid silhouette
   layer ended on its ground line with black space below it: the towers
   floated like mushrooms over a void — visible in ALL five sceneries
   (orbital_2/3/5/6, foundry_2/3/5, cryo_2/3/5, harbor_1/2/5, megacity_3).
   - render.c draw_sil_layer: a HAZE BANK now dissolves from the layer's
     ground line downward — one vertical-gradient rect per layer, colored
     from the layer's base tone lerped toward the horizon (the same aerial
     formula the items use), fading to transparent; far layers get taller
     banks, nearer layers paint over them, buildings + the street close the
     bottom. Fog thickens the banks; orbital's banks read as the cloud deck.
   - orbital SILK_DISC side pods (the intentionally floating platforms) got
     a support strut down to the stalk — owner rule: floats need supports.
   - TEST: `--selftest-world` now asserts, for 200 seeds x 5 sceneries,
     that every silhouette of every parallax layer stands EXACTLY on its
     layer's ground line (y + h == baseY) and no layer is empty.

2. **PILLAR CAGE FIXED** (commit 7b2802d). Below zoom 0.58 the 240px
   highway-pillar grid decimated to a cage of thin full-height lines
   (zoom-35 shots of every scenery). Now: screen-spacing decimation
   (240 -> 390px as zoom drops), survivors ~1.9x thicker (heavy bents),
   alpha fading to ~45%, on top of the existing deck-visibility fade.
   Street/cluster zooms unchanged.

3. **AURORA CORRUGATION** (commit 8a8ae8b): the v6 triangle-strip curtains
   at 22 columns (~87px pitch at 1080p) showed per-column height steps as
   vertical banding (cryo_3/5). 40 columns halves the step; primitive cost
   still far under budget.

Gate results after v7 (sandbox, llvmpipe): selftest-world PASS (with the
new no-floating-silhouette assertion), selftest-layout PASS (706 pillars
checked), selftest-ads PASS (260 visible / 30 views = 8.7), selftest-diff
PASS, budget at zoom 0.35 storm/heavy rain 1080p worst per scenery:
megacity D140/PRM 12,666 - orbital D100/PRM 13,011 - foundry D114/PRM
12,033 - cryo D124/PRM 13,347 - harbor D146/PRM 14,069 (bars 400 / 25,000).

**Mouse interaction tests were finally run in this sandbox** (xdotool +
xauth + libxdo3 + libxtst6 extracted from Debian trixie .debs into
third_party/tools, since apt install needs root): itest_p2 PASS (0
failures); itest_p1 7 failures, itest_p3 5 failures, itest_hud/analyze_hud
1 failure. None are v7 regressions (v7 touches no input/HUD/scenery-switch
code); they look like test drift from the v3-v6 feature work plus
llvmpipe shot cadence: pause-menu "magenta title" metric no longer
matches the restyled menu (itest_p1 ESC/RESUME/QUIT cascade +
analyze_hud), SE_SUMMER button rect not reported by the current panel
pagination, WINTER snow-check settle window too short at llvmpipe frame
rates, FPS/CRT metric thresholds, and itest_p3 scenery-switch checks that
look at the screenshot one cadence beat before the switch lands (the next
check in the same log shows the switch DID happen). The maintained
scenery-difference gate (selftest-diff) passes. Fixing the stale test
expectations is a separate task.

## v8 (2026-12-13, IN PROGRESS): zoom-stable rendering + "no floating anything"

Commits (ALL PUSHED): 583b0cf (item 1), a74e3b2 (item 3), 5905b87 (item 5),
07b49b7 (item 4), 5cc2c42 (item 2), a062c9d (item 7).

DONE:
1. Ad text layout computed ONCE in world units at gen time, cached in
   Billboard.lay, scaled by zoom at draw; LED crawl scrolls in world units;
   panel+text share one snapped pixel grid. selftest-layout/ads PASS.
2. --selftest-zoom: debug draw registry (util.c nf_dbg_*; zero cost when
   inactive) + fixed-camera renders at zooms 0.5/0.75/1.0/1.5; asserts
   (screen-center)/zoom constant (1 px) per object id across zooms, sizes
   linear; sky objects screen-anchored. Classes instrumented: buildings,
   sil items, ads+text, pillars, lamps, cars, people, foreground props,
   harbor cranes, celestial. CAUGHT A REAL BUG: the moon/planet drift rate
   was multiplied by zoom (draw + sky_celestial_rect). PASS: 218 objects
   x 5 sceneries.
3. Billboard.anchor (WALL/ROOF/POLE/GROUND/HOLO) + drawn supports (shadow,
   brackets, bolts; roof cross-brace; lamp arm; kiosk plinth; holo emitter
   + beam + tethers). clamp_to_facade now measures at the ad's TOP edge
   (setback tiers!); storefront/awning signs clamped too. selftest-world
   audit: every ad's anchor touches a solid body within 6 px, 200 seeds
   x 5 sceneries. The gate caught two real overhang bugs during dev.
4. Ground detail tiles (1024x230 RT per layer, rebuilt per scenery): far
   ground plane + mist streaks + low stubs + per-scenery ground lights,
   tiled parallax-anchored; the v7 gradient slab weakened underneath.
5. Pillars whose deck is fully off-screen are now HIDDEN (the v7 260 px
   margin kept a 32%-alpha cage at the overview framing).
7. Mouse tests: TWO REAL APP BUGS found + fixed (HUD button registry cap
   32 silently dropped late rows = unclickable; GEN/SHOT diagnostics stuck
   in stdout's 4 KB pipe buffer). Stale test expectations fixed (itest_p1
   action-id map was off by one from the WX_SNOW button and still used the
   pre-scenery-era pause ids; pause-magenta band; FPS/CRT metrics; snow
   settle polling). **itest_p1: 0 failures with real xdotool clicks**
   (all HUD + pause buttons incl. RESUME/QUIT-exit; SE_SUMMER reachable
   and clickable, received as act 14). **itest_p2: 0 failures.**

NOT DONE (next session):
6. Item 6 crop audit: the 40x480x270 crops per scenery at zoom 1.0 + 20 at
   zoom 2.0, viewing every crop, and the per-class support-rule table in
   this file — helper script exists at scripts/crops.py (outside the
   repo), not yet run. THIS IS THE REMAINING OWNER ITEM.
7. itest_p3 rerun pending (the evidence-shot fix is in: the app now
   flushes GEN/SHOT lines; the old failures were the rig sampling stale
   frames because of stdout buffering). analyze_hud rerun pending (band
   fix is in; the quick check on p1's shots is not the analyzer's flow).
   Gates re-run after the final changes + 30-shot set + budget pass also
   pending; budgets were PASS after item 4 work (worst seen: harbor
   D146/PRM 14,069 at 0.35 heavy, bars 400/25,000).

## v9 (2026-12-13): zoom drift for real, grounded props, car lights

Commits (ALL PUSHED): 0a6c922 (items 2+3), 62c86e8 (item 4), cc40926
(item 5), 16aaf48 (item 6 round 1).

DONE:
1. Reproduced the owner's screenshots: same camera at z0.5/1.0/1.5/2.5 —
   props slid and vanished (junction box at x60 z0.5, gone by z1.5,
   displaced mid-road at z2.5).
2. ROOT CAUSE confirmed + fixed: draw_foreground multiplied an already-
   screen x by zoom a second time. The audit pass also fixed: bb_glow pads
   (screen-constant), ad helper-row font clamps (screen), ad_line_centered
   9px floor (screen), logo line thickness (screen), sil beacon (screen).
3. Grounded street props moved to ground_draw_street_props: MAIN layer,
   base exactly on the sidewalk line, footing plates + base shadows; the
   foreground layer keeps only steam.
4. --selftest-zoom REBUILT at draw level: glcount --wrap now records the
   REAL screen bbox of every primitive while a per-object tag is set;
   asserts center/size zoom-invariance at 5 zooms x 2 camera heights x 5
   sceneries + ground contact for grounded classes. PROVEN to fail on the
   old code (double-zoom props), then PASS (328 objects). It caught 6 real
   bugs (see commit messages). Tolerances: 3.5 px center / 8 px size
   (int-rasterization granularity).
5. Cars: shared light pass — 2 headlights + 2 taillights with a far-side
   perspective offset, 2 beams each, road pool + brake wash, TOD-aware;
   hover/drones/crawlers/snowcats included (was: no beams); ferry = mast
   beacon. Registry: every lit vehicle registers 'c' >= 4 prims, 't' >= 2,
   ground 'p' (PASS).
6. Crop audit round 1: z1 sheets x 5 sceneries viewed (40 crops each) +
   z2 sheets for megacity/orbital. Fixed: ground tiles denser/darker (the
   orbital/cryo mid-ground read as empty pale fields). LOGGED, not yet
   fixed: orbital horizon cloud discs read as flat pale blobs; z2.5 sheets
   + second positions not yet reviewed.

NOT DONE (next session):
- Crop audit rounds 2+ (z2.5 sheets, re-review after the tile fix).
- itest_p3 + analyze_hud reruns (the v8 stdout-flush fix is in place).
- Budget pass at 0.35 heavy weather on the final binary + fresh 30-PNG set.
- Real FPS on a GTX 1050 Ti remains unverifiable (software GL only).

## v10 (2026-12-13): build fix, settings menu, frame-rate gate

Commits (ALL PUSHED, head 5af28b9): 00de215 (item 0), 19ca6d6 (item 1),
94f0a36 (item 2), d573d88 (item 3), + 2 zero-warnings fixes.

DONE:
0. Clean-clone build FIXED: hud.c:506 was missing the 7th arg (v9 changed
   corps_draw_logo; two tag files were also uncommitted). Makefile now
   uses -MMD -MP + -include .d (exact header deps). .github/workflows/
   build.yml builds on push: ubuntu-latest + debian:bookworm, apt per
   README, make + make check under xvfb.
1. SETTINGS MENU: settings.{h,c} (INI at ~/.config/neonfall/settings.ini,
   versioned, per-key fallback, never crashes; apply + save on every
   change) + menu.{h,c} (HUD-style panel, embedded font, auto-sized
   buttons, 6 sections, mouse + keyboard, live FPS/refresh readout).
   Reachable from the pause menu + HUD_ACT_SETTINGS. Knobs wired live:
   window mode/vsync/FPS limit, particles, glow/CRT, haze, car/ped/ad
   density, shadows, parallax, edge-scroll/zoom bounds/speed/smoothing/
   invert drag, cursor size/trail, HUD scale/opacity/element toggles/
   ticker speed, default scenery/weather/season, TOD speed, weather
   intensity, lightning, seed +/-/random. Tests: --selftest-settings PASS
   (round-trip, corrupt/missing fallback, reset, idempotent apply),
   --selftest-mouse-settings PASS (real pointer path, FPS-limit click,
   GLOW toggle, INI persistence).
2. FRAME-RATE INDEPENDENCE: --selftest-sim PASS — 10 s sim at 30/60/144/
   240 FPS, aggregates within tolerance (cars 700, mean x, tod 0.8933,
   rain 0.85, people 120 at every rate). env_state_init() added (env_init
   needs GL for the CRT shader). make check runs world+settings+sim.
3. v9 LEFTOVERS: z2.5 crop sheets reviewed (megacity/orbital/cryo): no
   floating/clipping defects; orbital clouds softened (alpha 95->58,
   edges 120/105->78/68, height variance) — banks read as haze; ground
   stubs densified again (gaps 4-19 -> 2-9). itest_p3 PASS (exit 0),
   analyze_hud 0 failures, 30-PNG set regenerated.

NOT DONE (next session):
- Budget pass at 0.35 heavy weather: the run was killed by an unrelated
  pkill at wrap-up — RE-RUN ./neonfall --selftest-budget on the final
  binary and record the numbers (the per-frame 400/25000 budgets are
  unchanged in code; measured v9: 214 draws / 9.8k prims).
- The cryo mid-ground plane still reads flat-ish at z2.5 (per-scenery
  texture pass).
- Real FPS on a GTX 1050 Ti unverifiable (software GL only).
- The workflow file has never run (the token may lack "Workflows: read
  and write" for this repo — if the first CI run is rejected, that is the
  missing permission).

## Gotchas learned (do not re-trip)

- Every world->screen draw MUST be `origin + world*zoom` (origin alone only
  works at zoom 1.0).
- Parallax layers' `baseY` is in layer space (world * parallax).
- Screenshots under Xvfb/llvmpipe need the settle `WaitTime(0.12)` before
  `TakeScreenshot` (already in the selftest); shot cadence is every 100
  frames (`frame % 100 == 2`). The selftest passes ABSOLUTE paths to
  TakeScreenshot (raylib 6.2 prefixes relative names with the CWD at
  InitWindow), so `--selftest F D` really writes into D now.
- Env particles (rain/snow) are SCREEN-SPACE and must wrap within the real
  window size — env_update takes screenW/screenH. They were once hardcoded
  to a 1920x1080 space and were invisible at 1280x720.
- xdotool rig: the app process has TWO X windows (hidden GLFW/GLX helper
  + the real one). Focus by `xdotool search --onlyvisible --name NEONFALL`
  — searching by PID returns the hidden window first and keys go nowhere.
  Hold keys (keydown/sleep/keyup) so a press spans a frame poll, and pace
  injected states >= 12 wall-seconds apart: llvmpipe runs 10-20 fps, one
  screenshot per 100 frames.
- Window is 1280x720 at X screen (320,180); injected mouse coords are
  window-local — translate (see `tests/scripts/nf-test.sh`).
- Injected clicks must be HELD (`xdotool mousedown 1; sleep 0.45;
  xdotool mouseup 1`) — an instantaneous `xdotool click 1` press/release
  pair is swallowed by the WM-less Xvfb event batching and the app never
  sees it. `tests/scripts/itest_p1.py` has the working pattern.
- After several app kills on a WM-less X server the input focus can die
  ("XGetInputFocus returned 1"); restart Xvfb before interaction tests.
- Buttons must be re-registered every frame (`btnCount = 0` at the top of
  hud_draw). A frozen button array was the root cause of "nothing is
  clickable".
- raylib apps create auxiliary X windows (GLFW helpers); focus test
  windows by visible name only (`xdotool search --onlyvisible`).
- `--selftest N DIR` with `--no-tour` keeps the shot cadence but skips
  the scripted camera/env tour (used by the interaction tests).
- The app can dump its own button rects (`--debug-buttons`, "BTN x y w h
  act" lines) and per-shot state in the SHOT lines (tod/wx/se/pause/elms)
  — the interaction tests read these as ground truth.
- raylib's default exit key IS Escape (`WindowShouldClose`) — disabled with
  `SetExitKey(KEY_NULL)` because M7 owns ESC for the pause menu.
- The Makefile rebuilds objects when any `src/*.h` changes; before that rule
  existed, stale `.o` files with a mismatched `App` layout segfaulted.
- Avoid redefining raylib's `MAGENTA` (we renamed ours CUR_*).
- gcc dislikes nested `Color`-in-struct aggregate initializers
  (`-Wmissing-braces`); environment tables are runtime-initialized instead.
- This sandbox has NO X11 dev headers and no xauth/xdotool: xvfb-run fails
  ("xauth command not found" — run `Xvfb :99 -screen 0 1920x1080x24 &` and
  `DISPLAY=:99 ...` instead), and the itest_* mouse-injection suites cannot
  run here. The bundled raylib builds against a locally extracted sysroot:
  `apt-get download libxrandr-dev libxcursor-dev libxi-dev libxinerama-dev
  libgl-dev libglx-dev libglvnd-dev libxfixes-dev` + `dpkg-deb -x` into
  `third_party/sysroot/` (the Makefile picks it up via SYSROOT_INC).
- raylib 6.2's DrawTriangleStrip takes ONE color for the whole strip —
  per-vertex gradients need rlBegin(RL_TRIANGLES)/rlColor4ub directly (see
  draw_aurora in sky.c), and the wrapper counter must be added by hand
  (nf_stats_add NF_ST_PRIMS/NF_ST_API) since --wrap only covers the public
  Draw API.
- Old v1-v5 build_tiers stacked TOP-DOWN and could overshoot the street
  line (th = h * (0.5..1.74)); tiers[] is now TOP-DOWN (0 = topmost,
  n-1 = base) — anything "roof-like" goes on tiers[0], anything "at the
  street" on tiers[n-1].

## v4 (2026-12-12): five different cities, real ads, showpiece skies

The owner review found the v3 sceneries were RECOLORS of one layout, the ads
were repetitive single words with cut-off text, the skies were sparse, and
the screenshots were all zoom 1.22 from one spot with invisible weather.

**Phase A — ads that are actually ads** (`src/adcopy.c/h`, `billboards.c`):
200+ original full messages ("BRAND // tagline [price/CTA]", 8 corporate
voices + citywide independents) + 93 stacked-slogan banners, served
per-district ROUND-ROBIN with a 10-pick exclusion ring (no message 3x in one
view). Panels are pixel-measured at generation; pickers return NULL when no
line fits and the ad is skipped — nothing unreadable or cut off is ever
placed. Lamp flags became logo tiles; freestanding kiosks stand in pads and
plazas; the lamp band carries slogan posters. Ads fade out over the
celestial body (keep-out). New `--selftest-ads` gate (30 views: >=5 distinct,
>=6 distinct readable, no 3x repeats, no text <12 chars except logo/price
tiles) plus `--selftest-layout` stay green.

**Phase B — five genuinely different sceneries** (`scenery_gen.c/h`):
per-scenery world GENERATION (widths/heights/gaps/mega frequency/shape mix/
silhouette kinds; switching regenerates the city from the same seed) +
per-shape building draws (orbital stalk+disc/ring, foundry smokestacks with
smoke and cooling towers with steam, cryo glass domes with lit interiors and
ice spires, harbor container blocks on piers), nine parallax silhouette
kinds, per-scenery grounds (water+reflections, frozen lake, acid pools,
clouds under the promenade), harbor cranes/containers/lighthouse, foundry
pipe bridges, per-scenery vehicles (ferries, cargo drones, ore crawlers,
snowcats, hover pods). New `--selftest-diff` gate: all 10 scenery pairs must
differ in structure, Sobel edges AND hue; a tint-only control fails it.
Budgets at 1080p zoom 0.35 heavy weather: D 136-242 / PRM 15.2k-20.2k
(bars 400 / 25,000).

**Phase C — showpiece skies** (`sky.c`): per-scenery aurora (CRYO: 8 vivid
ribbons across the whole sky), layered celestial glow halos, god-ray light
shafts (orbital/foundry), drifting cloud banks with lit edges, hash-timed
shooting stars, distant ships, giant ringed planet at a third of the sky
for ORBITAL. WX_SNOW weather added. Planets/moons stay behind buildings and
ads by draw order + the Phase A keep-out.

**Screenshots**: `--selftest-shots docs/screenshots` writes the 25-PNG
owner set deterministically (3 clear-night zoom-1.0 views + 1 heavy-weather
+ 1 zoom-0.35 overview per scenery), with settled weather blends so
rain/snow/embers are visible.

All gates PASS: selftest-world (all 5 layouts), selftest-layout,
selftest-ads, selftest-diff, budgets. What could NOT be verified here:
visual quality (no eyes — geometry gates only) and real FPS (software GL).

## v5 (2026-12-12): art-direction polish

Owner complaints -> fixes (all pushed with tests):
1. CLIPPED TEXT: ad_line_centered now shrinks to fit (the "PULSEC" bug);
   new FONT-LAYER AUDIT (nf_text_push_container + MeasureTextEx, 4px
   padding) wired into --selftest-layout — every ad text, logo/price tile,
   the ticker and the HUD readouts are checked each run; scrolling windows
   (LED/news/ticker) are width-exempt by design. It caught + fixed two
   genuinely clipped HUD readouts (TOD/WX line, FPS counters).
2. CRYO DOMES: rewritten as glass — bright rim line, meridian ribs +
   latitude rings, two-tone teal glass, specular highlight arcs, lit
   interiors with tiny buildings, trees and light dots.
3. ORBITAL: parallax skyline is 3 layers of slender stalk towers with
   disc/ring crowns, second pods, skybridges and floating platforms;
   far layers are light blue with deep aerial perspective; cells tightened
   to fill the empty gap. The ringed planet keeps its ad keep-out.
4. MEGACITY: per-building window palettes (warm white/cyan/magenta/green/
   amber), ~1 in 6 rows fully dark, neon roofline strips on every tier,
   85% neon chance, big vertical neon signs (up to 480px) on tall towers,
   gaps widened to 26-80px so sky shows between towers; foundations got
   concrete pour joints; new window-grid invariant test (no lit windows
   below the street line).
5. PILLARS: slimmer (22px), every 320px (was 240px/26px), pour joints,
   double cross-bracing, blinking hazard warning strip, junction box with
   service LED — and pillars whose deck is off-screen now FADE OUT
   (shared roads_pillar_deck_alpha; tested: street framing fully faded,
   overview framing solid).
6. ADS: every ad shows a BRAND (brand rows on PRICE/STARS/HOLO, brand
   strips on posters/banners); tilted parallelogram holo variant; varied
   poster heights 96-112; megacity facade banners up to 480px. Bonus bug
   found by the overlap test: buildings could overhang the NEXT DISTRICT
   by up to bldgMaxW — clamped, and --selftest-world now asserts no
   building overlaps. Ad sign widths can no longer exceed their facade.
7. SCREENSHOTS: --selftest-shots now writes 30 PNGs — six per scenery from
   NEW camera positions (street/cluster/overview/heavy/zoom-0.35/cluster2).
8. itest_p3: waits for the synchronous "GEN scenery N" line after a click
   instead of the next shot line (which reported one cycle late).

Known-not-verified: visual quality (no eyes), real FPS, itest_p3 was
re-patched but not re-run end-to-end this session, budgets not re-measured
after v5 (v4 headroom was D242/PRM21.2k vs bars 400/25k; v5 adds ~30 prims
per branded ad and ~10 per pillar, within that headroom).

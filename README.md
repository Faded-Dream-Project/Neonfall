# Neonfall

An ambient, pannable, procedurally generated **2D cyberpunk city diorama**.
No player, no score, no win or lose — a huge living postcard you explore with
the mouse and reshape with environment toggles. C11 + raylib, fully
procedural (no asset files), and deterministic from a seed.

## Build & run

```sh
make          # build the program
make run      # build + run
make tools    # build debug tools (worlddump, repro, logotest)
make clean    # remove artifacts
make distclean  # also remove the fetched raylib and the local sysroot
```

Requirements: Debian Linux 64-bit, gcc, GNU make, git, and — when raylib is
built automatically, see below — the X11/OpenGL dev packages:

```
libxcursor-dev libxrandr-dev libxi-dev libxinerama-dev libgl-dev libglx-dev
```

**Raylib policy** (nothing raylib-related is committed; raylib is
zlib-licensed and fetched at build time): if a system raylib >=
`RAYLIB_VERSION` — currently **6.2**, pinned in the Makefile — is found via
pkg-config, it is used directly; otherwise the Makefile clones raylib at
that tag into the git-ignored `.deps/raylib` and builds it as a static
library automatically (first build only). A compile-time guard in
`src/config.h` rejects anything older than 6.2. Bump raylib by changing
`RAYLIB_VERSION ?= x.y` in the Makefile.

```sh
./neonfall                  # fixed default world (seed 9001, same city every launch)
./neonfall --seed N         # deterministic world from seed N
./neonfall --random         # pick a fresh random seed for this launch
./neonfall --selftest F D   # dev: run F frames, screenshot every 100 into D
./neonfall --selftest-world N  # dev: verify N seeds (building/road guarantees), then exit
./neonfall --scenery N      # start in scenery N (0-4)
./neonfall --cam X Y Z      # pin the camera (deterministic screenshots)
./neonfall --selftest-layout  # dev: verify the ad layout + verticals (see Testing), then exit
./neonfall --selftest-ads     # dev: ad CONTENT gate — 30 zoom-1.0 views need >=5 distinct messages, >=6 distinct readable ads, no message twice+ per frame, no text <12 chars (logo/price tiles exempt)
./neonfall --help
```

## Controls

| Input | Action |
| --- | --- |
| mouse near screen edge / corner | auto-scroll (speed ramps with proximity, corners diagonal, center is a dead zone) |
| WASD / arrows | pan |
| right / middle mouse drag | pan |
| mouse wheel | zoom 0.35x–2.5x (smoothed, aimed at the cursor) |
| minimap strip (bottom) | click / drag to jump the camera |
| **1 / 2 / 3 / 4 / 5** | scenery: NEON MEGACITY / ORBITAL SKY CITY / TOXIC FOUNDRY / CRYO ARCOLOGY / SUNKEN HARBOR |
| **T / Y / U / I / O** | time of day: dawn / midday / dusk / night / auto cycle (blends over ~1.6 s) |
| **6 / 7 / 8 / 9 / 0** | weather: clear / rain / heavy rain / acid rain / fog |
| **- / =** | weather: smog / storm |
| **Z / X / C** | season: summer / autumn / winter |
| **G** | neon glow on / off |
| **V** | CRT / scanline filter on / off |
| **B** | blackout event in the district under the camera |
| **F** | FPS counter |
| **H** | hide / show the HUD (clean screenshot mode) |
| **F11** | fullscreen |
| **ESC** | pause menu — freezes the whole city (clock, weather, traffic, people, billboards, camera); the HUD keeps animating |


All of these are also clickable buttons on the right-side toggle panel.

## What is in the world

- **12 districts** across a 60,000 × 6,000 px strip (constants in
  `src/config.h` — raise freely; per-frame cost depends only on the visible
  area), each owned by one of **8 fictional corporations** with its own neon
  palette, facade tones, window tint/density and skyline character, one
  forced megatower and occasional plaza gaps.
- **5 depth layers**: the layered sci-fi sky (below), far/mid parallax
  skyline silhouettes (each grounded in a haze bank that dissolves from the
  layer's ground line toward the street — no floating towers over black
  space), distant towers, mid city, main street layer, and a close
  foreground layer of short street furniture (junction boxes, bollards,
  cable spools, traffic signs, steam vents — nothing tall enough to cross
  the sky; `--selftest-layout` enforces the 150 px cap).
- **Science-fiction sky** (`src/sky.c`): multi-band gradient from the
  environment tables, value-noise nebula clouds, 240 stars and orbital ring
  arcs baked into a cached RenderTexture (rebuilt only when the scenery or
  seed changes), a detailed moon (craters, crescent) or ringed planet with
  latitude bands, blinking satellites, a periodic comet streak, aurora
  ribbons, rotating searchlights, horizon megastructures (space elevator
  with a crawling climber light), glowing sky-lane traffic weaving above
  the towers, and the ad blimps. City-owned sky lights (searchlights,
  sky-lane traffic) go dark during blackouts.
- **Buildings**: setback tiers that widen toward the base (the v6
  generator stacks from the street up — wide base on the ground line,
  cornices at every setback, roof details on the narrow top), windows
  drawn as run-length merged strips from position hashes (stable, some
  flickering), neon edge strips, rooftop details (beacons, water tanks,
  dishes, AC units, spires), procedural corporate logos on facades, snow
  caps in winter.
- **Roads on 3 levels**: the street plus two elevated highways on pillars
  (lane dashes, guard rails, sodium lamps) with ramps at district boundaries.
  The road network is generated FIRST and buildings are placed only in the
  free space (`--selftest-world` verifies this across 200 seeds); roads and
  highways always render in front of buildings.
- **Ground**: a continuous cross-section — sidewalk with a visible top
  edge, curb, asphalt with crosswalks, and below it soil with rock strata,
  service pipes, tunnels and amber sewer lights down to the bottom of the
  world. Buildings stand on the ground line with foundations sunk into the
  rock; pedestrians' feet sit exactly on the sidewalk and cast soft
  shadows, cars too.
- **Traffic on 4 levels**: street, both highways and a hover-car sky lane —
  sedans/sports/trucks/buses/hover pods, follow-the-leader spacing, headlight
  cones, taillights that brighten when braking. Only cars near the camera
  are simulated or drawn.
- **People**: pixel pedestrians with 2-frame walk cycles in groups, idle
  folks under street lamps, umbrellas that raise in rain, breath puffs in
  winter; simulated only near the camera.
- **Billboards**: scrolling ad panels (scissor-clipped), pulsing logos,
  color bars, glitch slices, broken signs with dropped letters, holo-diamonds
  plus **two huge in-world news screens** — all run off the corporate news
  ticker with generated headlines. The rivalry is purely narrative: text and
  colors only, nothing is simulated.
- **Environment**: time of day (incl. auto cycle), 7 weather states, 3
  seasons, smooth blends, rain/snow particles, lightning storms, fog/smog
  haze, blackout events, neon glow and CRT toggles.
- **HUD**: clock, seed, weather readouts, district + corp banner, news
  ticker, minimap, toggle panel, pause menu. The FPS overlay prints the
  frame budget: **DC** (real draw-call estimate — batch flush events,
  counted via link-time instrumentation in `src/glcount.c`), **API**
  (raw raylib draw-API calls, which raylib batches) and **PRM**
  (estimated primitives). At the heaviest framing (zoom 0.35, heavy
  weather, 1080p) Neonfall holds ~190 draw calls and ~15,000 primitives
  — run `./neonfall --selftest-budget --selftest 1200 DIR` to measure. Everything is drawn in the
  embedded cyberpunk display font (Orbitron, SIL OFL 1.1, see
  `licenses/OFL-Orbitron.txt`), every button is sized from its measured
  text (labels can never clip) and the whole UI scales with the window
  height. The pause menu freezes the simulation; all its options
  (resume, quit, time/weather/season/FX toggles) are clickable, as is the
  whole side panel — verified with real mouse-event injection
  (`tests/scripts/itest_p1.py`).

## The five sceneries (v4: five different cities, not five palettes)

v3's sceneries were palette swaps over one shared layout — the owner review
called it out, and v4 fixes it at the generator level. Every scenery owns its
own WORLD GENERATION (`src/scenery_gen.c`: building widths/heights/gaps,
megatower frequency, tower SHAPE mix, parallax silhouette kinds) and
switching (HUD panel, pause menu, keys 1-5) regenerates the whole city
deterministically from the same seed. Time of day, weather and seasons keep
working in every scenery.

1. **NEON MEGACITY** — dense tall towers pressed together (12-40px gaps),
   classic tiered shapes, block/tower parallax layers, flying-car sky lanes.
2. **ORBITAL SKY CITY** — airy stalk towers with disc and ring crowns
   (the disc is about twice the stalk width), huge gaps, podium collars,
   lit window bands and edge-shaded stalks at street level, disc-on-stalk
   parallax at matching proportions, hover pods and big cargo drones
   between the spires.
3. **TOXIC FOUNDRY** — a LOW skyline of wide refineries with roof pipe racks,
   tanks and flare stacks, tall thin smokestacks with drifting smoke and red
   beacons, cooling towers with steam plumes, pipe bridges across the gaps,
   ore crawlers on the streets, acid pools in the ground.
4. **CRYO ARCOLOGY** — sparse giants: huge glass domes with lit interiors
   and tiny buildings inside, hex ice spires with facet ridges and a bright
   windward edge, flowing aurora curtains (per-vertex-gradient strips), dome
   parallax, a frozen lake with cracks and window reflections, tracked
   snowcats.
5. **SUNKEN HARBOR** — towers with pier legs rising from water that takes
   the lower third: animated surface, neon reflections, ferries on a water
   lane, cargo drones, harbor cranes with swinging containers, container
   stacks, and a lighthouse with a rotating beam; a tall, dense far-port
   skyline fills the gaps between the towers.

`--selftest-diff` verifies this GEOMETRICALLY: every scenery pair must differ
in structure (building-shape / silhouette-kind / vehicle-type / ad-kind
histograms), in Sobel edge composition, AND in hue histogram — a tint-only
change (summer vs winter) fails the gate by construction. The diff matrix
is printed by the test.

Owner-review screenshots at 1920x1080: per scenery three clear-night zoom-1.0
views (street / tower cluster / skyline overview: `_1.._3`), one heavy-weather
frame (`_4`: rain / storm / rain+embers / snow / storm) and one zoom-0.35
overview (`_5`), written by `./neonfall --selftest-shots docs/screenshots`
(weather blends settle before every shot, so particles are visible).

## Configuration

Every tuning knob lives in `src/config.h`: world size, vertical layout,
district count, parallax factors, camera feel (zoom limits, edge-scroll
speed/margins), building sizes and window density, car pool sizes, pedestrian
pool size, environment fade/cycle timings, HUD colors. Environment states
are one table line each in `src/environment.c`.

## Architecture

```
src/
  main.c         init, args, main loop, selftest tour
  config.h       all tuning knobs (+ raylib >= 6.2 guard)
  util.c/h       xorshift64* RNG, math/color helpers
  camera.c/h     free 2D camera: edge-scroll, keys, drag, wheel zoom
  world.c/h      generation: districts, buildings, parallax layers
  buildings.c/h  facades, windows, roofs, neon, logos
  roads.c/h      street, elevated highways, ramps
  traffic.c/h    cars on all road levels + hover lane
  people.c/h     pixel pedestrians
  corps.c/h      the 8 corps, procedural logos, headline generator
  billboards.c/h animated billboards + news ticker
  environment.c/h tod/weather/seasons, particles, blackout, CRT pass
  render.c/h     layer composition, culling, post effects
  hud.c/h        HUD, minimap, toggle panel, boot, pause menu
  cursor.c/h     custom reticle
  sky.c/h        layered sci-fi sky (cache + live elements)
  glcount.c      link-time draw-call/primitive instrumentation
tests/           worlddump / repro / logotest + scripts/ (Xvfb test rig)
```

All state lives in one `App` struct passed by pointer; no globals; nothing
allocated per frame; every layer culled against the camera view. The world
reproduces exactly from `--seed`.

## Testing (CI-style)

Run everything headless in a virtual display:

```sh
xvfb-run -a -s "-screen 0 1920x1080x24" make check
```

`make check` runs the world selftest (200 seeds, road/ground guarantees,
determinism) and, when a display is present, the layout selftest plus a short
screenshot tour with the pixel analyzers. The individual pieces:

| Test | What it verifies |
| --- | --- |
| `./neonfall --selftest-world 200` | no building intersects a road footprint, every building stands on the ground line, setback tiers widen monotonically toward the base, every parallax-silhouette layer item stands exactly on its layer's ground line (no floating skylines — the renderer grounds each line with a haze bank), generation is deterministic (200 seeds x 5 sceneries) |
| `./neonfall --selftest-ads` | the ad CONTENT gate: 30 zoom-1.0 views at 1080p assert >= 5 distinct ad messages per frame, >= 6 distinct READABLE ads (>= 16 px text), no message repeated more than twice per frame, and no ad text shorter than 12 characters (corp logo tiles, price/countdown tiles and the news ticker are exempt). The ad library must hold 150+ full messages. v6: ads come from per-corp voice pools (district facades advertise other corps too, every second slot), and dedupe is spatial — a line never re-serves within 2600 world px of its last placement |
| `./neonfall --selftest-layout` | the ad layer is geometrically sound: 72 views (1280x720 + 1920x1080, zooms 0.6/1.0/1.5, 12 positions each) assert that **no two ads overlap** (inflated 8 px), every ad's text **fits its own panel** (pixel-measured), every ad has a **backing panel + border**, no ad is more than **20% hidden by a HUD panel**, every **brand row is >= 12 px** at zoom >= 1.0, and every zoom-1.0 view shows enough readable ads (text >= 16 px): **6 at 1920x1080, 4 at 1280x720** — scaled by window width, because the owner's v6 cap of 6-10 visible ads per zoom-1.0 1080p view would otherwise be impossible in the narrower 720p window. It also walks every vertical support on screen: highway pillars only under decks, thick concrete, ending exactly on the ground; street lamps and foreground props short |
| `./neonfall --selftest F D` | screenshot tour (12 districts, environment changes, blackouts) |
| `python3 tests/scripts/itest_p1.py` | every HUD and pause-menu button via REAL injected mouse events (xdotool), 23 checks |
| `python3 tests/scripts/itest_p2.py` | readable-ad count at four real minimap-clicked camera positions at 1080p zoom 1.0 (bar: >= 6) |
| `bash tests/scripts/itest_hud.sh` + `analyze_hud.py` | ESC pause overlay, H hide, B blackout via injected keys |
| `python3 tests/scripts/itest_p3.py` | every SCENERY button via REAL mouse events + key 4, scenery switching verified from the app's own SHOT log, all pairs measurably different |

The ad-rendering rules behind `--selftest-layout` / `--selftest-ads`
(backing panels with neon borders, fixed vertically separated sign bands, a
per-building facade slot allocator, pixel-measured text that is never cut
off, HUD/edge/planet fade rules) live in `src/billboards.c`. The copy is a
library of 200+ original full messages ("BRAND // tagline [price]") in
`src/adcopy.c`, one voice per corporation plus citywide independents, served
per-district AND per-corp round-robin (v6: a district is owned by one corp,
but its billboards advertise other corps too — every second ad slot is an
outsider brand). A line never re-serves within 2600 world px of its last
placement (spatial dedupe), so a single view never shows the same message
twice. Density targets the owner's v6 cap: **6-10 ads visible at zoom 1.0
at 1920x1080** (the selftest reports ~8.7), spread over facade heights
instead of stacked in the lower third, and every brand row is >= 12 px tall
at zoom 1.0. Short texts survive only as the formats the spec allows: corp
logo tiles (lamp-band fallback), price/countdown tiles (commercials,
kiosks) and stacked-slogan posters/banners whose words still form a complete
12+ character slogan.

## Verification & known limitations

Verified headless under Xvfb/llvmpipe: 12-district camera tour, environment
toggle tour (rain, blackout, CRT, recovery — `tests/scripts/analyze_env.py`
7/7), HUD interactions (`analyze_hud.py` 4/4), leak check via ASan/LSan
(zero leaks in Neonfall code; the ~100 KB reported at exit are internal
allocations of Mesa's GLX driver, not freed by the driver itself). A short
soak (10,800 frames) runs in this sandbox; the full 30-minute soak is up to
you on real hardware.

Known limitations:

- Bloom ("neon glow") is additive halos on emitters, not a multipass blur.
- Traffic follows lanes; cars never take ramps between levels.
- People/billboards ignore the district blackout.
- Screenshots under software GL (Xvfb/llvmpipe) occasionally read a stale
  buffer; the selftest includes a settle delay — if you script it, keep that.

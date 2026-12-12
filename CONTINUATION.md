# Neonfall — status & notes

**Repository: https://github.com/Faded-Dream-Project/Neonfall (branch
`main`).** All milestones are complete and pushed.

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

## Verification summary

- `make` builds with **zero warnings** (`-Wall -Wextra`) against
  **raylib 6.2** (auto-cloned into `.deps/raylib`; system raylib used when
  >= 6.2 via pkg-config; guard in `src/config.h`).
- Headless tour (`--selftest`): all 12 districts render; env-tour analyzer
  `tests/scripts/analyze_env.py` 7/7 (blackout + recovery, CRT scanlines,
  rain haze); HUD interaction analyzer `analyze_hud.py` 4/4 (pause overlay,
  H-hide, ESC does not quit).
- Leak check: ASan/LSan over 600 frames — **zero leaks in Neonfall code**
  (the ~100 KB LSan reports are Mesa GLX driver-internal allocations).
- Sandbox perf (software GL, llvmpipe): ~21 fps at 1280x720 — CPU-limited;
  the scene is batched 2D rectangles + one optional post pass and is
  trivially fast on real GPUs (target: 60 fps @1080p on an i5-8400 +
  GTX 1050 Ti). The **full 30-minute soak on real hardware is the one
  remaining item for the user to run** (`./neonfall --seed N` and leave it
  panning; or `--selftest 108000 OUTDIR` headless).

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

## v2 Phase 3 (five sceneries) — NOT STARTED

Everything below remains to do: data-driven scenery system (sky, celestial
objects, megastructures, building palette, ground palette, ambient FX,
vehicle/ad style, all deterministic from the seed), the five themes
(NEON MEGACITY / ORBITAL SKY CITY / TOXIC FOUNDRY / CRYO ARCOLOGY /
SUNKEN HARBOR), HUD buttons + keys 1-5 (this REMAPS the current 1-5 tod
keys — move tod/weather/season to other keys, e.g. T/Y/U cycles), per-
scenery sky caching in RenderTextures, per-scenery selftests + soaks
(10,800 frames each) and draw-call budgets. Also remaining from the task
text: per-frame draw-call reporting (rlgl exposes no public counter in
6.2 — the element counters in the HUD/stats are the current proxy) and
updating README/--help for the scenery controls.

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

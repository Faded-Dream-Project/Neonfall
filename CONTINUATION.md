# Neonfall — continuation plan

**State of the repo (committed on `main`, pushed to
`https://github.com/Faded-Dream-Project/Neonfall`):**

| Milestone | Status |
| --- | --- |
| M1 window/camera/cursor/FPS | done, committed, interaction-tested |
| M2 world/districts/parallax/buildings/culling | done, committed, 12-district tour verified, deterministic |
| M3 roads/highways/ramps + traffic (4 levels) | done, committed |
| raylib 6.2 migration | done: auto-clone Makefile, version guard, regression-passed |
| 0B housekeeping | done: tools untracked, tests/scripts/ in repo, foreground layer added |
| M4 people | done: pool, sidewalks/plazas/highway strip, groups, 2-frame walk, umbrellas + breath puffs wired to env params (env feeds real values from M6) |
| M5 billboards + news ticker | done: 6 billboard kinds + 2 in-world news screens, headline generator, scissor-clipped scrollers |
| M6 environment toggles | done: tod/weather/season tables with smooth blends, auto-cycle, particles, blackout, glow + CRT toggles, keyboard shortcuts; verified by tests/scripts/analyze_env.py (7/7) |
| M7 full HUD/minimap/boot/pause | done: clock/env readouts, district+corp banner, ticker, minimap (click to jump), toggle panel, boot sequence, pause menu, H hide; ESC quits disabled (SetExitKey(KEY_NULL)) |
| M8 polish/README/soak/push | README updated for 6.2; final polish/soak pending |

## How to build and test (works right now)

```sh
cd Neonfall && make && make run
# headless verification (needs Xvfb; see /home/z/my-project/scripts/):
Xvfb :99 -screen 0 1920x1080x24 &
DISPLAY=:99 ./neonfall --seed 777 --selftest 3700 shots
# deterministic: ./worlddump 777 28000 32000; tests/repro.c renders one frame
```

Zero warnings with `-Wall -Wextra` currently. Selftest tours all 12 districts
(jumps every 300 frames, zoom breathing, screenshot every 100 frames).

## Exact remaining work (in order, with file sketches)

1. **M3 finish — traffic.c/h.** Pool of `NF_CARS_MAX` cars (config.h). Levels:
   0 = street `NF_Y_STREET+90` (4 lanes, 2/dir), 1 = `NF_Y_HIGHWAY_MID+24`,
   2 = `NF_Y_HIGHWAY_TOP+22`, 3 = hover lane `NF_Y_SKYLANE_HOVER` with bob.
   Per lane: sorted-by-x follow-the-leader (min gap `NF_CAR_MIN_GAP`), spawn
   ahead of `camX +/- NF_CAR_SPAWN_MARGIN`, despawn beyond; types sedan/truck/
   bus/hover from `nf_hash_u32(lane,slot)`; draw as rects + headlight cone +
   red taillights (brighter when braking); use the `View` transform pattern
   from buildings.c (`origin + world*zoom` — keep this or zoom breaks).
   Update only within margin of the camera. `app.h`: add `Traffic traffic;`
   `main.c`: `traffic_update/draw` after buildings; draw cars per level so
   street cars sit above the street rect.
2. **M4 — people.c/h.** `NF_PEOPLE_MAX` pool, spawn on sidewalks near camera
   (`NF_Y_STREET-14`), plaza gaps and highway pedestrian strips; 2-frame walk
   cycle (leg pixels alternate via `(int)(t*6+p.seed)%2`), heights 9..17px,
   coat colors from hash, groups of 2..4 share spawn point; idle folks stand
   under street lamps; umbrella = arc when env rain > 0.3; breath puffs in
   winter. Umbrella/breath hooks read env state (M6), stub for now.
3. **M5 — billboards.c/h + corps headlines.** At gen time attach slots to
   buildings (facade rect + kind: scroller/logo pulse/color bars/glitch/broken/
   holo-diamond; corp from district). Only update/draw visible ones
   (binary-search range like buildings). Scrolling text needs
   `BeginScissorMode` around the world rect converted to screen. Broken sign:
   letter dropout via `nf_hash_u32(seed+i*31) ^ (int)time` flicker. News
   ticker: corps.c gains template arrays (~14 templates, `{corp}`, `{corp2}`,
   `{product}`, `{n}B credits`, `{up/down}`) + `corps_next_headline(Rng*)`;
   HUD (M7) and 1-2 in-world mega screens show it.
4. **M6 — environment.c/h.** Data-driven tables:
   `typedef struct { const char* name; Color sky[3]; f32 neon, windows, glow, rain, snow, fog, lightning; Color tint; } TodDef;`
   dawn/midday/dusk/night. Weather: clear/rain/heavy/acid/fog/smog/storm
   (params: rain intensity, fog density, tint, lightning rate). Season:
   summer/autumn/winter. State = current blended toward target over
   `NF_ENV_FADE` seconds (lerp every Color + numeric param). Auto-cycle tod:
   phase = fmodf(time/NF_TOD_CYCLE_SECONDS,1) interpolating the 4 keys.
   Particles: rain (screen-space lines, count = intensity, wind slant; acid =
   green tint + tiny splash sparks at street screen line), snow (slow sine
   drift), lightning (random flash envelope brightening sky + white overlay).
   Blackout: pick district under camera, 4s flicker-out of its
   window/neon/billboard emission (pass a per-district light multiplier to
   buildings_draw). Glow toggle: additive soft quads on neon/windows. CRT:
   fullscreen shader (`#version 330`, scanlines + vignette + slight RGB
   shift), loaded from a C string, drawn as post pass over the world only.
   Keys: 1..5 tod, 6..8 weather(?), Q/W/E seasons — pick + document.
5. **M7 — hud.c/h.** Thin glowing frames + corner brackets (lines), in-world
   clock (drives auto-cycle when on), weather/season/district+corp readouts,
   camera coords, FPS (F), news ticker strip, minimap strip at the bottom
   (whole world scaled, district colors by corp, viewport rect, click to
   jump), toggle panel (buttons for every env state + glow/CRT/FPS; keyboard
   too), boot overlay ~2.5s (typed lines + progress), pause menu on ESC
   (sim keeps running behind), H hides HUD. Cursor already pulses over UI —
   feed button hover rects back into cursor_update.
6. **M8 — polish + ship.** README (build/run/controls/config/architecture,
  note that bloom is additive-glow quads, not a multipass bloom). Soak: run
  `--selftest 108000` (30 min @60fps; ~2-3h wall time on llvmpipe — start it
  in background early and check before finishing). Valgrind quick pass
  (`--selftest 600`). Final tour screenshot check. `git push`. Copy repo
  tarball to /home/z/my-project/download/.

## Gotchas learned (do not re-trip)

- Every world->screen draw MUST be `origin + world*zoom` (origin alone only
  works at zoom 1.0 — this bug cost hours).
- Parallax layers' `baseY` is in layer space (world * parallax).
- Screenshots under Xvfb/llvmpipe need the settle `WaitTime(0.06)` (already in
  main.c selftest); shot cadence is every 100 frames (`frame % 100 == 2`).
- Window is 1280x720 at X screen (320,180); injected mouse coords are
  window-local — translate (see `tests/scripts/nf-test.sh`).
- raylib default exit key IS Escape (WindowShouldClose) — disabled with
  SetExitKey(KEY_NULL) since M7 owns ESC for the pause menu.
- The Makefile rebuilds objects when any src/*.h changes; before that rule
  existed, stale .o files with a mismatched App layout caused a segfault.
- raylib has no `DrawLineStrip` batching issue but avoid redefining its
  `MAGENTA` (we renamed ours CUR_*).
- TakeScreenshot (raylib 6.2): relative names are resolved against the
  working dir at InitWindow time (basePath), but subdirectories in the name
  are now preserved (5.5 stripped them). The selftest chdirs into the output
  dir after InitWindow, so names are plain `shot_%05ld.png` and files land in
  the process CWD at save time; the test harness moves them afterwards.
- Neonfall now builds against raylib 6.2 (Makefile pins RAYLIB_VERSION and
  auto-clones into .deps/raylib when no system raylib >= 6.2 exists; guard in
  src/config.h). M1-M3 APIs were unchanged by 6.2; regression selftest OK.

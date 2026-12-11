# Neonfall

An ambient, pannable, procedurally generated **2D cyberpunk city diorama**.
No player, no score, no win or lose — a huge living postcard you explore with
the mouse. Built in C11 with raylib, fully procedural (no asset files),
deterministic from a seed.

**Status: core milestones 1-3 complete** (world, districts, parallax,
buildings, roads, traffic). The environment toggles, pedestrians, animated
billboards, news ticker and full HUD are specified in `CONTINUATION.md` and
not yet implemented — see "What is not finished yet" below.

## Build & run

```sh
make         # build the program
make run     # build and run
make tools   # build the debug tools (worlddump, repro, logotest)
make clean   # remove artifacts
```

Requires Debian Linux 64-bit, gcc, GNU make, git, and — for the automatic
raylib build below — the X11/OpenGL dev packages
(`libxcursor-dev libxrandr-dev libxi-dev libxinerama-dev libgl-dev libglx-dev`).

**Raylib policy** (raylib is zlib-licensed and fetched at build time —
nothing is vendored in this repo): if a system raylib >= `RAYLIB_VERSION`
(currently 6.2, pinned in the Makefile) is found via pkg-config, it is used
directly; otherwise the Makefile clones raylib at that tag into the
git-ignored `.deps/raylib` directory, builds it as a static library and
links against that. A compile-time guard in `src/config.h` rejects anything
older than 6.2.

```sh
./neonfall              # random seed (printed to the terminal)
./neonfall --seed N     # deterministic world from seed N
./neonfall --selftest F D   # dev: run F frames, screenshot every 100 into D
./neonfall --help
```

The world is a **60,000 × 6,000 px** strip (constants in `src/config.h` —
raise them freely; per-frame cost depends only on the visible area).

## Controls

| Input | Action |
| --- | --- |
| mouse near screen edge / corner | auto-scroll that way (speed ramps with proximity; corners scroll diagonally; center is a dead zone) |
| WASD / arrows | pan |
| right / middle mouse drag | pan |
| mouse wheel | zoom (0.35x … 2.5x, smoothed, aimed at the cursor) |
| F | toggle FPS counter |
| F11 | fullscreen |
| ESC | quit |
| H | hide HUD (planned) |

## What is in the world today

- **12 districts**, each owned by one of **8 fictional corporations**
  (Aegis Dynamics, Hexasolar, Kurinowa Heavy Industries, Meridian Flux, Nyx
  Bioforms, Obsidian Orbital, Pulsecode, Verdant Systems) with its own neon
  palette, facade tones, window tint/density and skyline character; one
  forced megatower per district plus plaza gaps.
- **5 depth layers**: star sky + moon, far skyline silhouettes, distant
  towers, mid city, main street layer — each in its own parallax space,
  binary-search culled.
- **Procedural buildings**: setback tiers, windows drawn as run-length merged
  strips from position hashes (stable + flickering windows), neon edge
  strips, rooftop details (antennas with beacons, water tanks, dishes, AC
  units, spires), procedural corporate logos on facades.
- **Roads on 3 levels**: the street plus **two elevated highways** on
  concrete pillars (lane dashes, guard rails, sodium lamps) with
  ramps/overpasses at district boundaries.
- **Traffic on 4 levels**: street, both highway levels and a hover-car sky
  lane; sedans/sports/trucks/buses/hover pods, follow-the-leader spacing,
  headlight cones, taillights that brighten when braking. Only cars near
  the camera are simulated or drawn.
- **Custom procedural cursor**: rotating bracket reticle, afterimage trail,
  click ripple, edge-scroll hint chevrons. The system cursor is hidden.

Performance: everything is culled per layer against the camera view; the
world size does not affect frame cost. Verified headless under Xvfb (see
`tests/`) including a deterministic 12-district camera tour and
`--selftest` screenshot verification.

## What is not finished yet (see `CONTINUATION.md` for the exact plan)

- pedestrians with walk cycles, umbrellas, breath puffs (M4)
- animated billboards / holo-ads / broken signs + corporate news ticker (M5)
- time of day / weather / seasons with smooth blending, blackout event,
  neon glow and CRT toggles (M6 — `src/environment.h` interface is staged)
- full HUD: clock, minimap strip, toggle panel, boot sequence, pause menu (M7)
- 30-minute soak + valgrind pass (M8)

## Architecture

```
src/
  main.c        init, args, main loop
  config.h      every tuning knob (world size, counts, speeds, colors)
  util.c/h      xorshift64* RNG, math/color helpers
  camera.c/h    free 2D camera: edge-scroll, keys, drag, wheel zoom
  world.c/h     generation: districts, buildings, parallax layers
  buildings.c/h facades, windows, roofs, neon, logos
  roads.c/h     street, elevated highways, ramps
  traffic.c/h   cars on all road levels + hover lane
  corps.c/h     the 8 corporations, procedural logos
  render.c/h    layered draw with per-layer culling
  cursor.c/h    custom reticle
tests/          worlddump (world dumper), repro (single-frame render), logotest
tests/scripts/  headless test rig (Xvfb + xdotool helpers, screenshot analyzers)
```

All state lives in one `App` struct passed by pointer; no globals. A fixed
seed reproduces the exact same city. Nothing is allocated per frame.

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
- raylib's default exit key IS Escape (`WindowShouldClose`) — disabled with
  `SetExitKey(KEY_NULL)` because M7 owns ESC for the pause menu.
- The Makefile rebuilds objects when any `src/*.h` changes; before that rule
  existed, stale `.o` files with a mismatched `App` layout segfaulted.
- Avoid redefining raylib's `MAGENTA` (we renamed ours CUR_*).
- gcc dislikes nested `Color`-in-struct aggregate initializers
  (`-Wmissing-braces`); environment tables are runtime-initialized instead.

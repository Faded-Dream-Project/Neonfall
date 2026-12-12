#!/bin/bash
# M7 HUD interaction test: ESC pause overlay, H HUD hide, B blackout.
#
# Notes learned the hard way:
# - the app process has TWO X windows (hidden GLFW/GLX helper + the real
#   one); focus the real one by NAME ONLY, or keys go to the void
# - llvmpipe runs ~10-20 fps, so wall-clock key timing must leave >= 10s
#   per state for a screenshot (every 100 frames) to catch it
# - hold keys with keydown/keyup so a press spans at least one frame poll
set -u
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TOOLS=$ROOT/third_party/tools/usr
export DISPLAY=:99
export LD_LIBRARY_PATH=$TOOLS/lib/x86_64-linux-gnu
export PATH=$TOOLS/bin:$PATH

pkill Xvfb 2>/dev/null; pkill -f "$ROOT/neonfall" 2>/dev/null; sleep 0.5
Xvfb :99 -screen 0 1920x1080x24 > /tmp/xvfb.log 2>&1 &
sleep 1.5

cd "$ROOT" || exit 1
rm -rf shots; mkdir -p shots

"$ROOT/neonfall" --seed 777 --selftest 1800 shots > /tmp/nf_m7.log 2>&1 &
APP=$!

# wait for the real window (by name, visible only)
W=""
for i in $(seq 1 60); do
    W=$(xdotool search --onlyvisible --name "NEONFALL" 2>/dev/null | head -1)
    [ -n "$W" ] && break
    sleep 0.25
done
if [ -z "$W" ]; then echo "ERROR: app window not found"; kill $APP 2>/dev/null; exit 1; fi
echo "app window: $W"
xdotool windowfocus "$W"
xdotool mousemove 960 540   # park mouse (window-local center = dead zone)

hold_key() {   # hold a key ~0.5s so it spans at least one frame poll
    xdotool keydown "$1"; sleep 0.5; xdotool keyup "$1"
}

sleep 4                    # let the boot sequence finish
hold_key Escape            # open pause (stays open ~12s -> >=1 screenshot)
sleep 12
hold_key Escape            # close pause
sleep 3
hold_key h                 # hide HUD (~12s)
sleep 12
hold_key h                 # show HUD again
sleep 3
hold_key b                # blackout event (visual)

wait $APP 2>/dev/null
mv shot_*.png shots/ 2>/dev/null
ls shots/ | wc -l

#!/bin/bash
# M7 interaction test: ESC pause overlay, H HUD hide (via xdotool under Xvfb).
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

"$ROOT/neonfall" --seed 777 --selftest 1000 shots > /tmp/nf_m7.log 2>&1 &
APP=$!
for i in $(seq 1 40); do
    W=$(xdotool search --pid "$APP" --name NEONFALL 2>/dev/null | head -1)
    [ -n "$W" ] && break
    sleep 0.1
done
xdotool windowfocus "$W" >/dev/null 2>&1
sleep 0.5
xdotool mousemove 960 540   # park mouse (dead zone)

sleep 2.0                   # let boot sequence finish
xdotool key Escape          # open pause menu
sleep 1.2
xdotool key Escape          # close it again
sleep 1.2
xdotool key h               # hide HUD
sleep 1.2
xdotool key h               # show HUD again
sleep 1.2
xdotool key b               # trigger blackout (visual + hud minimap flicker)
sleep 1.5

wait $APP 2>/dev/null
mv shot_*.png shots/ 2>/dev/null
ls shots/ | wc -l

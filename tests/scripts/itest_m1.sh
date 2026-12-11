#!/bin/bash
# Milestone-1 interaction test, v3.
# All coordinates are WINDOW-local (the harness translates to screen).
# Screenshot cadence: every 120 frames = ~2s @60fps.
set -u
source /home/z/my-project/scripts/nf-test.sh

pkill Xvfb 2>/dev/null; pkill -f "$ROOT/neonfall" 2>/dev/null; sleep 0.5
Xvfb :99 -screen 0 1920x1080x24 > /tmp/xvfb.log 2>&1 &
sleep 1.5

cd "$ROOT" || exit 1
rm -rf shots shot_*.png; mkdir -p shots

nf_start_app --seed 1234 --selftest 1600 shots

# t=0s: park dead center (dead zone)
nf_move_local 640 360
sleep 1.6                       # shot_00121 t=2 (baseline, idle)

# 1) hold RIGHT edge ~3s -> camera pans right
nf_move_local 1272 360
sleep 3.0                       # shot_00241/361 during/after pan
nf_move_local 640 360
sleep 1.0                       # settle

# 2) dead zone 2.5s -> camera stops
sleep 2.5                       # shot_00481/601 (idle)

# 3) 8 wheel-up notches at center -> zoom in
nf_move_local 640 360
sleep 0.2
nf_wheel 8 4
sleep 2.0                       # shot_00721/841

# 4) right-button drag right->left -> camera pans right? (drag left = look right)
nf_move_local 1000 300
nf_drag 1000 300 200 500 3
sleep 2.0                       # shot_00961/1081

# 5) F toggles FPS counter off
nf_key f
sleep 2.6                       # shot_01201/1321

wait $NF_PID 2>/dev/null
nf_collect_shots

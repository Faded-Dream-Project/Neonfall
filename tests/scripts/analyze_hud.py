#!/usr/bin/env python3
"""Analyze the M7 HUD interaction test (tests/scripts/itest_hud.sh).

Key sequence injected (held keydown/keyup, ~12s per state):
  ESC (pause open) ... ESC (close) ... H (hide) ... H (show) ... B (blackout)

Checks, across the shot set (screenshot cadence: every 100 frames):
  - pause menu appears: magenta panel-title pixels in the pause frame
    (HUD is drawn after weather overlays, so weather cannot fake this)
  - H hides the HUD: clock-box text (bright cyan) disappears in later frames
  - ESC did NOT quit: the app kept running past the pause (>= 10 shots)
  - HUD visible early (boot/HUD-on frames have bright clock-box text)
"""
import glob
import re
import sys
import numpy as np
from PIL import Image

S = "shots"
fails = []

def check(name, cond, detail=""):
    print(("OK   " if cond else "FAIL ") + name + (f"  [{detail}]" if detail else ""))
    if not cond:
        fails.append(name)

def frame_no(path):
    m = re.search(r"shot_(\d+)\.png$", path)
    return int(m.group(1)) if m else -1

def load(path):
    return np.asarray(Image.open(path).convert("RGB"), dtype=np.int32)

files = sorted(glob.glob(f"{S}/shot_*.png"))
check("ESC no longer quits (>= 10 shots)", len(files) >= 10, f"{len(files)} shots")

pause_seen = hud_on = hud_off = False
for f in files:
    n = frame_no(f)
    a = load(f)
    h, w = a.shape[:2]
    gray = a.mean(axis=2)

    # v8: pause panel is 560*ui tall and centered; the "PAUSED" title sits
    # at panel_y + 18*ui (the old band pointed at the pre-v3 menu layout)
    ui = max(0.75, min(2.0, h / 720.0))
    py = h / 2.0 - 280.0 * ui
    tx0, tx1 = w // 2 - 170, w // 2 + 170
    ty0, ty1 = int(py + 12 * ui), int(py + 54 * ui)
    band = a[ty0:ty1, tx0:tx1]
    magenta = ((band[:, :, 0] > 180) & (band[:, :, 1] < 120) & (band[:, :, 2] > 120)).sum()
    if magenta > 40:
        pause_seen = True

    # clock glyphs are bright CYAN (90,240,255); the world behind (warm
    # windows) never matches, so count cyan pixels instead of brightness
    box = a[10:70, 10:200]
    cyan = ((box[:, :, 2] > 150) & (box[:, :, 1] > 140) & (box[:, :, 0] < 120)).sum()
    if cyan > 40:
        hud_on = True
    if n > 100 and cyan < 10:
        hud_off = True

check("pause menu appears (magenta title)", pause_seen)
check("HUD visible early (clock text)", hud_on)
check("H hides the HUD (clock text gone)", hud_off)

print(f"\n{len(fails)} failure(s)")
sys.exit(1 if fails else 0)

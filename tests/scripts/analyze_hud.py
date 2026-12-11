#!/usr/bin/env python3
"""Analyze the M7 HUD interaction test (tests/scripts/itest_hud.sh).

Key sequence injected: ESC (pause), ESC (close), H (hide), H (show), B.
Checks, across the whole shot set:
  - boot/hud visible early: bright clock-box pixels (>150)
  - pause menu visible at some frame: bright center panel (>35 mean)
  - HUD hidden at some later frame: clock box dims to city background (<120)
  - ESC did NOT quit: >= 10 shots exist (the app ran to frame 1000)
"""
import sys
import numpy as np
from PIL import Image

S = "shots"
fails = []

def check(name, cond, detail=""):
    print(("OK   " if cond else "FAIL ") + name + (f"  [{detail}]" if detail else ""))
    if not cond:
        fails.append(name)

import glob
files = sorted(glob.glob(f"{S}/shot_*.png"))
check("ESC no longer quits (10 shots)", len(files) >= 10, f"{len(files)} shots")

hud_on = pause_on = hud_off = False
for f in files:
    a = np.asarray(Image.open(f).convert("L"), dtype=np.float32)
    if a[10:70, 10:200].max() > 150:
        hud_on = True
    if a[300:420, 480:800].mean() > 35:
        pause_on = True
    if a[10:70, 10:200].max() < 120 and a.mean() > 15:
        hud_off = True

check("HUD visible (clock box bright)", hud_on)
check("pause menu appears (center panel)", pause_on)
check("H hides the HUD (clock box dims)", hud_off)

print(f"\n{len(fails)} failure(s)")
sys.exit(1 if fails else 0)

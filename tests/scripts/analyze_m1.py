#!/usr/bin/env python3
"""Analyze milestone-1 interaction test.

Two evidence sources:
  A) screenshots in shots/ (cursor blob, FPS-counter region, line counts)
  B) the app's --debug-input trace log (/tmp/nf_app.<pid>.log, newest) with
     per-0.1s camera state: authoritative for pan/zoom numbers.

Timeline (window-local mouse):
  park -> hold right edge 3s -> park -> 8x wheel up -> drag (1000,300)->(200,500)
  right button -> park -> F key
"""
import glob
import os
import re
import os
import sys
import numpy as np
from PIL import Image

S = os.environ.get("NF_SHOTS", "shots")

def L(n):
    return np.asarray(Image.open(f"{S}/shot_{n:05d}.png").convert("L"), dtype=np.float32)

def vlines(a, row0=240, row1=320, minprom=6.0):
    col = a[row0:row1, :].mean(axis=0)
    col = col - np.convolve(col, np.ones(5) / 5, mode="same")
    return [x for x in range(4, len(col) - 4)
            if col[x] > col[x - 1] and col[x] >= col[x + 1] and col[x] > minprom]

def blob(a, min_row=100):
    ys, xs = np.where(a[min_row:, :] > 200)
    if len(xs) == 0:
        return None
    return float(xs.mean()), float(ys.mean() + min_row)

fails = []

def check(name, cond, detail=""):
    print(("OK   " if cond else "FAIL ") + name + (f"  [{detail}]" if detail else ""))
    if not cond:
        fails.append(name)

# --- A) screenshot evidence -------------------------------------------------
g481, g841 = vlines(L(481)), vlines(L(841))
check("wheel zoom-in reduces visible grid lines (3+ -> 1-2)",
      len(g481) >= 3 and len(g841) <= 2, f"{len(g481)} -> {len(g841)}")

h_on = float(L(841)[8:32, 8:150].max())
h_off = float(L(1081)[8:32, 8:150].max())
check("F key toggles FPS counter", h_on > 120 and h_off < h_on - 40,
      f"{h_on:.0f} -> {h_off:.0f}")

c = blob(L(481))
check("custom cursor at parked spot", c is not None and abs(c[0] - 640) < 8
      and abs(c[1] - 360) < 8, f"at ({c[0]:.0f},{c[1]:.0f})" if c else "no blob")

# --- B) app trace evidence ----------------------------------------------------
logs = sorted(glob.glob("/tmp/nf_app.*.log"), key=os.path.getmtime)
if not logs:
    check("app trace available", False, "no /tmp/nf_app.*.log")
else:
    pat = re.compile(
        r"t=\s*([\d.]+) mouse=\(\s*(\d+),\s*(\d+)\) cam=\(\s*([\d.-]+),\s*([\d.-]+)\)"
        r" v=\(\s*([\d.-]+),\s*([\d.-]+)\) zoom=([\d.]+)")
    rows = []
    for line in open(logs[-1]):
        m = pat.match(line)
        if m:
            rows.append(tuple(float(x) for x in m.groups()))
    if not rows:
        check("trace parse", False, "0 rows")
    else:
        # edge phase: while the mouse is at x=1272, vx must ramp up and stay high
        edge = [r for r in rows if 1270 <= r[1] <= 1274]
        maxvx = max((r[5] for r in edge), default=0)
        check("edge-scroll reaches high rightward speed", maxvx > 1500,
              f"maxvx={maxvx:.0f} over {len(edge)} samples")

        # camera x must increase a lot during the edge hold
        if edge:
            x0 = edge[0][3]
            x1 = edge[-1][3]
            check("camera pans right during edge hold", x1 - x0 > 1500,
                  f"dx={x1 - x0:.0f}px in {edge[-1][0] - edge[0][0]:.1f}s")

        # zoom: must reach the clamped max 2.5 after the wheel phase
        maxzoom = max(r[7] for r in rows)
        check("wheel zoom reaches 2.5 clamp", maxzoom > 2.3, f"max zoom {maxzoom:.2f}")

        # drag: any leftward/rightward camera move with mouse buttons held
        # (the trace shows mouse x<640 with y>400 while cam moves)
        dragzone = [r for r in rows if r[1] < 700 and r[2] > 400]
        moved = any(abs(dragzone[i + 1][3] - dragzone[i][3]) > 3
                    for i in range(len(dragzone) - 1)) if len(dragzone) > 1 else False
        check("drag pans camera", moved, f"{len(dragzone)} samples in drag zone")

        # after everything parks, camera must be idle (last second)
        tail = rows[-8:]
        idle = all(abs(t[3] - tail[0][3]) < 0.5 for t in tail)
        check("camera settles when idle", idle,
              f"last x {tail[-1][3]:.1f} vs {tail[0][3]:.1f}")

print(f"\n{len(fails)} failure(s)")
sys.exit(1 if fails else 0)

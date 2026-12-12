#!/usr/bin/env python3
"""analyze_ground.py — Phase 1 foundation checks on selftest screenshots.

Verifies, from pixels (no ground truth needed):
  1. ground structure: sidewalk / curb / asphalt / soil bands below the
     street line, with pipes and tunnel lights in the soil
  2. roads in front of buildings: full-width deck rows crossing facades
  3. people's feet on the sidewalk surface + shadows under them (ASCII crop)
  4. HUD: clock text renders in the cyberpunk font

Usage: python3 tests/scripts/analyze_ground.py shots/shot_00102.png [low-zoom shot]
The second file (a zoomed-out frame where the elevated decks are on screen)
is used for the roads-in-front check when present.
"""
import sys
import numpy as np
from PIL import Image

def load(path):
    return np.asarray(Image.open(path).convert("RGB"), dtype=np.int32)

def ascii_crop(a, y0, y1, x0, x1, w=120):
    im = Image.fromarray(a[y0:y1, x0:x1].astype(np.uint8)).convert("L")
    h = max(4, int(w * (y1 - y0) / (x1 - x0) * 0.5))
    im = im.resize((w, h))
    g = np.asarray(im, dtype=np.int32)
    ramp = " .:-=+*#%@"
    return "\n".join("".join(ramp[min(9, v * 10 // 256)] for v in row) for row in g)

def main(paths):
    fails = []
    def check(name, cond, detail=""):
        print(("OK   " if cond else "FAIL ") + name + (f"  [{detail}]" if detail else ""))
        if not cond: fails.append(name)

    a = load(paths[0])
    H, W = a.shape[:2]

    # --- locate the street bands adaptively -----------------------------
    base = int(H * 0.35)
    row_bright = a[base:H, :, :].mean(axis=2).mean(axis=1)
    sw = base + int(np.argmax(row_bright))          # sidewalk surface row
    lo, hi = min(sw + 10, H - 1), min(sw + 110, H)
    asph = lo + int(np.argmin(row_bright[lo - base:hi - base]))
    print("street bands: sidewalk row %d (%.0f), asphalt row %d (%.0f)"
          % (sw, row_bright[sw - base], asph, row_bright[asph - base]))

    # --- 1. ground bands --------------------------------------------------
    check("ground: sidewalk band brighter than asphalt",
          row_bright[sw - base] > row_bright[asph - base] + 12,
          "sidewalk %.0f vs asphalt %.0f" % (row_bright[sw - base], row_bright[asph - base]))

    soilY = max(asph + 25, int(H * 0.75))
    soil = a[soilY:H, :, :].mean(axis=2)
    check("ground: soil has texture variance", soil.size > 0 and soil.std() > 4.0,
          "std %.1f over rows %d..%d" % (soil.std(), soilY, H))

    soilRGB = a[soilY:H, :, :]
    amber = ((soilRGB[:, :, 0] > 130) & (soilRGB[:, :, 0] > soilRGB[:, :, 1] + 25) &
             (soilRGB[:, :, 1] > soilRGB[:, :, 2] + 12)).sum()
    # v6: the bar was 40 px, but that count was accidentally inflated by the
    # inverted-tier bug (lit windows and ad panels drew below the street).
    # With correct setbacks only the real sewer/tunnel lights remain (~35 px
    # at the tour framings).
    check("ground: sewer/tunnel amber lights present", amber > 20, "%d amber px" % amber)

    pipe_row = None
    for y in range(soilY, H):
        r = a[y, :, :].mean(axis=1)
        y0b, y1b = max(0, y - 12), min(H, y + 12)
        bg = a[y0b:y1b, :, :].mean(axis=2).mean()   # local background
        run = best = 0
        for v in r:
            run = run + 1 if v > bg + 6 else 0
            best = max(best, run)
        if best > 300:
            pipe_row = y
            break
    check("ground: pipe runs span the view", pipe_row is not None, "row %s" % pipe_row)

    # --- 2. roads in front of buildings ------------------------------------
    deck_img = load(paths[1]) if len(paths) > 1 else a
    dH, dW = deck_img.shape[:2]
    # A deck in FRONT of the facades is a near-uniform dark band spanning
    # the full width: no bright building windows may break it.
    deck_rows = []
    for y in range(0, dH):
        r = deck_img[y, :, :].mean(axis=1)
        if r.mean() < 70 and (r.max() - r.min()) < 45 and r.std() < 14:
            deck_rows.append(y)
    groups = []
    for y in deck_rows:
        if groups and y - groups[-1][-1] <= 2:
            groups[-1].append(y)
        else:
            groups.append([y])
    big = [g for g in groups if len(g) >= 4]
    print("uniform full-width dark bands >=4px (deck surfaces):", [g[0] for g in big][:10])
    check("roads: full-width deck rows present (in front of facades)",
          len(big) >= 1, "%d band groups" % len(big))

    # --- 3. people on the sidewalk (ASCII crop for eyeballing) -------------
    print("\nstreet crop x[center-300,center+300], rows %d..%d (people stand ON the line):"
          % (max(0, sw - 120), min(H, sw + 80)))
    print(ascii_crop(a, max(0, sw - 120), min(H, sw + 80), W // 2 - 300, W // 2 + 300))

    # --- 4. HUD clock ------------------------------------------------------
    clock = a[10:44, 16:130, :]
    cyan = ((clock[:, :, 2] > 150) & (clock[:, :, 1] > 120) & (clock[:, :, 0] < 120)).sum()
    check("hud: clock text renders (cyan pixels)", cyan > 60, "%d px" % cyan)

    print("\n%d failure(s)" % len(fails))
    return 1 if fails else 0

if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

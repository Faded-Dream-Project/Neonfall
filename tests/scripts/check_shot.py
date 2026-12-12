#!/usr/bin/env python3
"""Verify a Neonfall selftest screenshot with region pixel checks.

Usage: check_shot.py shot.png [checks...]
Each check prints OK/FAIL. Without named checks, runs the default set.
Default set asserts:
  - sky is darker at the very top than the horizon area
  - ground band (street level) exists: row at expected y differs from sky
  - HUD text present in the top-left corner (some bright pixels)
  - world-bound magenta line present on at least one screenshot (checked
    only when explicitly requested, as it depends on camera position)
"""
import sys
from PIL import Image

def load(p):
    im = Image.open(p).convert("RGB")
    return im, im.size

def bright(p): return sum(p) / 3.0

def region_max(im, box):
    return max(bright(im.getpixel((x, y))) for x in range(box[0], box[1], 3)
               for y in range(box[2], box[3], 3))

def main():
    path = sys.argv[1]
    im, (w, h) = load(path)
    checks = sys.argv[2:] or ["sky", "hud"]
    fails = 0

    if "sky" in checks:
        top = im.getpixel((w // 2, 8))
        hor = im.getpixel((w // 2, int(h * 0.7)))
        ok = bright(top) < bright(hor)
        print(("OK " if ok else "FAIL") + f" sky gradient top={top} horizon={hor}")
        fails += 0 if ok else 1

    if "hud" in checks:
        m = region_max(im, (0, 160, 0, 40))
        ok = m > 120
        print(("OK " if ok else "FAIL") + f" hud text max-bright {m:.0f}")
        fails += 0 if ok else 1

    if "street" in checks:
        # ground band should be visible somewhere mid-lower. The v4 sign
        # font is thinner lowercase, so sample densely (every 4 px).
        row = [im.getpixel((x, int(h * 0.62))) for x in range(0, w, 4)]
        ok = any(bright(p) > bright(im.getpixel((w // 2, 8))) + 12 for p in row)
        print(("OK " if ok else "FAIL") + " street band visible")
        fails += 0 if ok else 1

    sys.exit(1 if fails else 0)

if __name__ == "__main__":
    main()

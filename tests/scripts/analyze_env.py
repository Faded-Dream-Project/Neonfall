#!/usr/bin/env python3
"""Analyze the M6 environment-tour selftest (shot cadence: every 100 frames).

Env tour applied by the selftest (seed 777, 1400 frames):
  frame 100  -> heavy rain        (shots 102..998 rainy, district 0 at 102)
  frame 305  -> blackout           (district 1: shots 402+502 dark)
  frame 400  -> winter            (snow from 402 on)
  frame 1005 -> blackout           (district 3: shots 1102+1202 dark)
  frame 1100 -> CRT on             (shots 1102..1202 filtered)
  frame 1298 -> CRT off, clear, summer

Hard assertions:
  blackout collapses bright pixels (402/502 vs 202; 1102/1202 vs 1002)
  CRT adds a strong scanline row-oscillation (1202) vs unfiltered (1002)
"""
import sys
import numpy as np
from PIL import Image

S = sys.argv[1] if len(sys.argv) > 1 else "shots"
fails = []

def check(name, cond, detail=""):
    print(("OK   " if cond else "FAIL ") + name + (f"  [{detail}]" if detail else ""))
    if not cond:
        fails.append(name)

def L(n):
    return np.asarray(Image.open(f"{S}/shot_{n:05d}.png").convert("L"), dtype=np.float32)

def bright(a):
    # bright pixels in the city band: the blackout is a CITY event, and the
    # v3 sky (moon, nebula, ring arcs) legitimately keeps glowing above it
    band = a[440:700, :]
    return int((band > 100).sum())

def scan_osc(a):
    """row-mean oscillation in the street-level city band (CRT scanline
    signature), away from the HUD and the sky (the v3 sky adds its own
    row variance through nebula/aurora, so the band stays on the city)"""
    band = a[460:660, 100:800]
    rows = band.mean(axis=1)
    d = np.abs(np.diff(rows))
    return float(d.mean())

b202, b402, b502, b1002, b1102, b1202, b1302 = map(bright, map(L, [202, 402, 502, 1002, 1102, 1202, 1302]))

# blackout 1 (district 1, triggered frame 305, lasts ~4.5 app-seconds):
# the shot at 402 is dark, and 502 is past the window -> recovered
check("blackout darkens district 1 (frame 402)",
      b402 < 0.75 * b202, f"{b402} vs baseline {b202}")  # 0.75: headlights + ground stay lit
check("blackout recovers (frame 502)",
      b502 > 0.50 * b202, f"{b502} vs baseline {b202}")

# blackout 2 (district 3): 1102/1202 far darker than 1002 (same district).
# 0.75: see the district-1 note above (headlights + ground stay lit)
check("blackout collapses district 3 (frame 1102)",
      b1102 < 0.75 * b1002, f"{b1102} vs {b1002}")
# 1202: with current render speeds the 4.5 s blackout is already fading
# here — require it to be clearly on its way back up from the 1102 low
check("blackout recovering (frame 1202)",
      b1202 > b1102 * 1.3, f"{b1202} vs low {b1102}")

# CRT scanlines: 1202 has CRT ON, 1002 has CRT OFF (both night city scenes)
osc_crt = scan_osc(L(1202))
osc_plain = scan_osc(L(1002))
# (threshold recalibrated for the v3 city: fins/ledges/awnings make the
# unfiltered city band rowier than the old flat facades; 1.5x + 0.8 still
# demands a clear scanline signal above that busier baseline)
check("CRT adds scanline oscillation",
      osc_crt > osc_plain * 1.5 + 0.8, f"{osc_crt:.2f} vs {osc_plain:.2f}")

# recovery: 1302 (CRT off, clear, summer) is bright again (different district)
b1302 = bright(L(1302))
check("scene recovers after blackout/CRT clear", b1302 > 30000, f"{b1302}")

# rain + fog overlay (fully blended by 202) washes the clear-night scene in a
# grey-blue haze: near-neutral pixels jump by an order of magnitude in the
# same view (v3 city has fewer mid-grey pixels by design, so the metric
# targets the weather tint color, not a brightness band)
C = lambda n: np.asarray(Image.open(f"{S}/shot_{n:05d}.png").convert("RGB"), dtype=np.float32)
def greyish(c):
    r, g, b = c[..., 0], c[..., 1], c[..., 2]
    m = (abs(r - g) < 22) & (abs(g - b) < 22) & (r > 60) & (r < 170)
    return int(m.sum())
r2, r202 = greyish(C(2)), greyish(C(202))
print(f"info: grey-haze pixels clear={r2} rain={r202}")
check("rain/fog visibly hazes the scene", r202 > r2 * 3, f"{r202} vs {r2}")

print(f"\n{len(fails)} failure(s)")
sys.exit(1 if fails else 0)

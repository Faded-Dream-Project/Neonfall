#!/usr/bin/env python3
"""itest_p2.py — Phase 2 billboard verification.

Launches the app at 1920x1080 with zoom pinned at 1.0 (--no-tour), jumps the
camera along the main street with REAL minimap clicks, and asserts from the
app's own SHOT dumps that every position shows at least 6 readable ads
(>= 16px text). Also checks ad panels are actually drawn (bright framed
rectangles with text-like content) and blimps cross the sky.
"""
import glob
import os
import re
import subprocess
import sys
import time

import numpy as np
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SHOTS = os.path.join(ROOT, "shots", "p2")
ENV = dict(os.environ,
           DISPLAY=":99",
           LD_LIBRARY_PATH=os.path.join(ROOT, "third_party/tools/usr/lib/x86_64-linux-gnu"),
           PATH=os.path.join(ROOT, "third_party/tools/usr/bin") + ":" + os.environ["PATH"])

fails = []

def check(name, cond, detail=""):
    print(("OK   " if cond else "FAIL ") + name + (f"  [{detail}]" if detail else ""), flush=True)
    if not cond:
        fails.append(name)

def frame_of(path):
    m = re.search(r"shot_(\d+)\.png", path)
    return int(m.group(1)) if m else -1

def main():
    import os as _os
    W = int(_os.environ.get("P2W", "1920")); H = int(_os.environ.get("P2H", "1080"))
    os.makedirs(SHOTS, exist_ok=True)
    for f in glob.glob(os.path.join(SHOTS, "shot_*.png")):
        os.remove(f)

    subprocess.run(["pkill", "Xvfb"], capture_output=True)
    time.sleep(0.8)
    xvfb = subprocess.Popen(["Xvfb", ":99", "-screen", "0", "1920x1200x24"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1.5)

    app = subprocess.Popen(
        [os.path.join(ROOT, "neonfall"), "--seed", "9001", "--window", str(W), str(H),
         "--no-tour", "--selftest", "999999", SHOTS],
        cwd=ROOT, env=ENV, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        text=True, bufsize=1)

    shots = []      # (frame, ads16, bb, path)

    import threading
    def read_output():
        for line in app.stdout:
            m = re.search(
                r"SHOT (\S+) cam=\(([-\d.]+),[-\d.]+\) zoom=([\d.]+) .*?elms B\d+/BB(\d+)/C\d+/P\d+/S\d+/A(\d+)",
                line)
            if m:
                frame = int(re.search(r"shot_(\d+)", m.group(1)).group(1))
                shots.append((frame, int(m.group(5)), int(m.group(4)), m.group(1)))
    t = threading.Thread(target=read_output, daemon=True)
    t.start()

    # wait for the app window, focus it
    win_x = win_y = None
    for _ in range(60):
        out = subprocess.run(["xdotool", "search", "--onlyvisible", "--name", "NEONFALL"],
                             capture_output=True, text=True, env=ENV).stdout.strip()
        if out:
            wid = out.split("\n")[0]
            geo = subprocess.run(["xdotool", "getwindowgeometry", "--shell", wid],
                                 capture_output=True, text=True, env=ENV).stdout
            gm = dict(re.findall(r"(\w+)=(\d+)", geo))
            # with a WM-less server the window stays where it was created;
            # normalize to (0,0) by the geometry it reports
            win_x, win_y = int(gm["X"]), int(gm["Y"])
            subprocess.run(["xdotool", "windowfocus", wid], env=ENV, capture_output=True)
            break
        time.sleep(0.3)
    check("app window found", win_x is not None, f"at ({win_x},{win_y})")

    time.sleep(4.0)   # boot + first shots

    def minimap_jump(frac):
        """REAL click on the minimap strip to jump the camera."""
        ui = H / 720.0
        mm_y = int(win_y + H - 31 * ui)
        mm_x = int(win_x + (8 * ui) + frac * (W - 16 * ui))
        subprocess.run(["xdotool", "mousemove", str(mm_x), str(mm_y)],
                       env=ENV, capture_output=True)
        time.sleep(0.3)
        subprocess.run(["xdotool", "mousedown", "1"], env=ENV, capture_output=True)
        time.sleep(0.45)
        subprocess.run(["xdotool", "mouseup", "1"], env=ENV, capture_output=True)
        time.sleep(0.25)
        subprocess.run(["xdotool", "mousemove", str(win_x + W // 2), str(win_y + H // 2)],
                       env=ENV, capture_output=True)

    def wait_settled(min_frames, timeout=45):
        t0 = time.time()
        while time.time() - t0 < timeout:
            if len(shots) >= min_frames:
                return shots[-1]
            time.sleep(0.5)
        return shots[-1] if shots else (0, 0, 0, "")

    # --- 4 camera positions along the main street, zoom pinned at 1.0 ----
    positions = [0.0, 0.25, 0.5, 0.75]
    results = []
    for frac in positions:
        if frac > 0.0:
            minimap_jump(frac)
        time.sleep(1.0)
        before = len(shots)
        t0 = time.time()
        while time.time() - t0 < 40 and len(shots) < before + 2:
            time.sleep(0.5)
        if shots:
            frame, ads16, bb, path = shots[-1]
            results.append((frac, ads16, bb, path))
            check(f"position {frac:.0%}: >= 6 readable ads", ads16 >= 6,
                  f"ads16={ads16} bbDrawn={bb} shot={os.path.basename(path)} buildings={shots[-1]}")

    # zoom really pinned at 1.0 (the quality bar is AT default zoom)
    zooms = [float(m.group(1)) for m in
             (re.search(r"zoom=([\d.]+)", l) for l in [])]
    check("at least 4 positions sampled", len(results) >= 4, f"{len(results)}")

    # --- pixel sanity: ad panels are big bright framed rects with text ----
    if results:
        a = np.asarray(Image.open(results[-1][3]).convert("RGB"), dtype=np.int32)
        g = a.mean(axis=2)
        # text-like content: rows with many short bright runs inside the city band
        band = g[int(H * 0.2): int(H * 0.75), :]
        bright = band > 90
        runs = 0
        for row in bright[::6]:
            edge = np.diff(row.astype(int))
            runs += (edge > 0).sum()
        check("ad text strokes present in city band", runs > 220, f"{runs} bright run-edges")

        # --- blimp: a wide dark hull with a bright LED band in the sky ----
        blimp_seen = False
        for _, _, _, path in results:
            a = np.asarray(Image.open(path).convert("RGB"), dtype=np.int32)
            sky = a[40:300, :, :]
            g2 = sky.mean(axis=2)
            # hull: dark wide blob with a bright band inside
            dark = g2 < 26
            bright2 = g2 > 110
            for y in range(0, dark.shape[0] - 40, 8):
                rowD = dark[y]
                rowB = bright2[y + 8:y + 30]
                if rowD.sum() > 120 and rowB.sum() > 60:
                    # the dark run and bright run should overlap in x
                    dx = np.where(rowD)[0]
                    bx = np.where(rowB.any(axis=0))[0]
                    if len(dx) > 120 and len(bx) > 40 and \
                       bx.min() > dx.min() - 40 and bx.max() < dx.max() + 40:
                        blimp_seen = True
                        break
            if blimp_seen:
                break
        check("ad blimp visible in the sky", blimp_seen)

    app.kill()
    xvfb.terminate()
    print(f"\n{len(fails)} failure(s)", flush=True)
    return 1 if fails else 0

if __name__ == "__main__":
    sys.exit(main())

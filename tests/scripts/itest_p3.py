#!/usr/bin/env python3
"""itest_p3.py — v3 Phase C scenery interaction test.

Launches the app at 1280x720 (the window must fit FULLY on the X screen:
at 1920x1080 the window hangs over the 1200px screen edge and the mouse
coordinate mapping drifts — see itest_p1's notes), then clicks every
SCENERY button on the HUD panel with REAL mouse events and asserts from the
app's own SHOT dumps that the scenery really changed (scr= field), and that
the sky palette of each scenery is measurably different. Finally presses
key "4" and asserts the scenery switches by keyboard too (keys 1-5).
"""
import glob
import os
import re
import subprocess
import sys
import threading
import time

import numpy as np
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SHOTS = os.path.join(ROOT, "shots", "p3")
ENV = dict(os.environ,
           DISPLAY=":99",
           LD_LIBRARY_PATH=os.path.join(ROOT, "third_party/tools/usr/lib/x86_64-linux-gnu"),
           PATH=os.path.join(ROOT, "third_party/tools/usr/bin") + ":" + os.environ["PATH"])

fails = []

def check(name, cond, detail=""):
    print(("OK   " if cond else "FAIL ") + name + (f"  [{detail}]" if detail else ""), flush=True)
    if not cond:
        fails.append(name)

SCENERIES = ["megacity", "orbital", "foundry", "cryo", "harbor"]
ACT_SCENERY0 = 20   # hud.h enum order

def main():
    os.makedirs(SHOTS, exist_ok=True)
    for f in glob.glob(os.path.join(SHOTS, "shot_*.png")):
        os.remove(f)

    subprocess.run(["pkill", "Xvfb"], capture_output=True)
    time.sleep(0.8)
    subprocess.Popen(["Xvfb", ":99", "-screen", "0", "3200x1200x24"],
                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1.5)

    app = subprocess.Popen(
        [os.path.join(ROOT, "neonfall"), "--seed", "9001",
         "--window", "1280", "720", "--debug-buttons", "--no-tour",
         "--selftest", "999999", SHOTS],
        cwd=ROOT, env=ENV, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        text=True, bufsize=1)

    shots = []          # (frame, scr, path)
    gens = []           # v5: scenery names from "GEN" lines
    buttons = {}        # act -> (x, y)

    def read_output():
        for line in app.stdout:
            m = re.search(r"SHOT (\S+).*?scr=([a-z]+)", line)
            if m:
                frame = int(re.search(r"shot_(\d+)", m.group(1)).group(1))
                shots.append((frame, m.group(2), m.group(1)))
            m = re.search(r"GEN scenery \d+ \(([A-Z ]+)\)", line)
            if m:
                gens.append(m.group(1).strip().lower().replace(" ", "_"))
            for x, y, w, h, act in re.findall(r"BTN (-?\d+) (-?\d+) (\d+) (\d+) (\d+)", line):
                a = int(act)
                if ACT_SCENERY0 <= a < ACT_SCENERY0 + 5:
                    buttons[a] = (int(x) + int(w) // 2, int(y) + int(h) // 2)
    t = threading.Thread(target=read_output, daemon=True)
    t.start()

    # wait for the app window
    win_x = win_y = None
    for _ in range(60):
        out = subprocess.run(["xdotool", "search", "--onlyvisible", "--name", "NEONFALL"],
                             capture_output=True, text=True, env=ENV).stdout.strip()
        if out:
            wid = out.split("\n")[0]
            geo = subprocess.run(["xdotool", "getwindowgeometry", "--shell", wid],
                                 capture_output=True, text=True, env=ENV).stdout
            gm = dict(re.findall(r"(\w+)=(\d+)", geo))
            win_x, win_y = int(gm["X"]), int(gm["Y"])
            subprocess.run(["xdotool", "windowfocus", wid], env=ENV, capture_output=True)
            break
        time.sleep(0.3)
    check("app window found", win_x is not None, f"at ({win_x},{win_y})")

    # wait for the button dump (once per second) and the first shot
    t0 = time.time()
    while time.time() - t0 < 30 and (len(buttons) < 5 or not shots):
        time.sleep(0.5)
    check("all 5 scenery buttons registered", len(buttons) == 5,
          f"{sorted(buttons)}")
    time.sleep(4.0)

    def wait_for_scenery(target, timeout=170):
        # v5: the REGENERATING switch prints "GEN scenery N (NAME)" the
        # moment the click registers — wait for that (waiting for the next
        # shot line reported one shot-cycle late under software GL), then
        # confirm with a shot if one arrives in time
        t0 = time.time()
        n0 = len(gens)
        gen_seen_at = None
        while time.time() - t0 < timeout:
            if len(gens) > n0 and gens[-1] == target:
                # v8: the switch registered — now WAIT for the evidence shot
                # instead of sampling once (under software GL a shot cycle
                # can take >20 s; the old single 1.5 s beat always sampled
                # the previous scenery and failed although the switch had
                # happened, as the next check's evidence showed)
                if gen_seen_at is None:
                    gen_seen_at = time.time()
                for fr, scr, path in reversed(shots):
                    if scr == target:
                        return (fr, scr, path)
                if time.time() - gen_seen_at > 150:
                    return shots[-1] if shots else None
            time.sleep(0.5)
        return shots[-1] if shots else None

    def click(x, y):
        subprocess.run(["xdotool", "mousemove", str(win_x + x), str(win_y + y)],
                       env=ENV, capture_output=True)
        time.sleep(0.3)
        subprocess.run(["xdotool", "mousedown", "1"], env=ENV, capture_output=True)
        time.sleep(0.45)
        subprocess.run(["xdotool", "mouseup", "1"], env=ENV, capture_output=True)
        time.sleep(0.3)

    frames = {}
    for i, name in enumerate(SCENERIES):
        act = ACT_SCENERY0 + i
        if act not in buttons:
            continue
        bx, by = buttons[act]
        click(bx, by)
        sh = wait_for_scenery(name)
        ok = sh is not None and sh[1] == name
        check(f"click {name.upper()} button -> scenery switches", ok,
              f"scr={sh[1] if sh else '?'} shot={os.path.basename(sh[2]) if sh else '-'}")
        if sh:
            frames[name] = np.asarray(Image.open(sh[2]).convert("RGB"),
                                       dtype=np.float32)

    # every pair of sceneries must look measurably different: mean absolute
    # full-frame difference (sky + street + palettes; a sky-band mean alone
    # is too blunt — orbital and cryo share the cold family by design, but
    # their streets, palettes and megastructures differ)
    if len(frames) == len(SCENERIES):
        worst = 1e9
        worst_edge = 1e9
        pair = None
        for i in range(len(SCENERIES)):
            for j in range(i + 1, len(SCENERIES)):
                a = frames[SCENERIES[i]]
                b = frames[SCENERIES[j]]
                d = float(np.abs(a - b).mean())
                # v8: edge-shape difference (mean absolute gradient of the
                # gray difference) — silhouettes/palettes differ strongly
                # even when the shared night-sky template dominates the
                # plain mean diff
                ga = np.abs(np.diff(a.mean(axis=2), axis=0)).mean() + \
                     np.abs(np.diff(a.mean(axis=2), axis=1)).mean()
                gb = np.abs(np.diff(b.mean(axis=2), axis=0)).mean() + \
                     np.abs(np.diff(b.mean(axis=2), axis=1)).mean()
                gd = float(np.abs(ga - gb))
                if min(d, gd * 4.0) < worst:
                    worst, worst_edge, pair = min(d, gd * 4.0), gd, \
                        (SCENERIES[i], SCENERIES[j])
        check("sceneries look measurably different (all pairs)", worst >= 12.0,
              f"smallest combined diff {worst:.1f} (edge {worst_edge:.2f}) "
              f"({pair[0]}/{pair[1]})")
    else:
        check("sceneries look measurably different (all pairs)", False,
              "missing screenshots")

    # keyboard: key "4" switches to CRYO (keys 1-5 -> sceneries 0-4)
    subprocess.run(["xdotool", "mousemove", str(win_x + 640), str(win_y + 360)],
                   env=ENV, capture_output=True)
    subprocess.run(["xdotool", "keydown", "4"], env=ENV, capture_output=True)
    time.sleep(0.5)
    subprocess.run(["xdotool", "keyup", "4"], env=ENV, capture_output=True)
    sh = wait_for_scenery("cryo")
    check("key 4 switches to CRYO", sh is not None and sh[1] == "cryo",
          f"scr={sh[1] if sh else '?'}")

    app.terminate()
    try:
        app.wait(timeout=10)
    except subprocess.TimeoutExpired:
        app.kill()
    subprocess.run(["pkill", "Xvfb"], capture_output=True)

    print(f"\n{len(fails)} failure(s)")
    sys.exit(1 if fails else 0)

if __name__ == "__main__":
    main()

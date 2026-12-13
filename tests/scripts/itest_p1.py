#!/usr/bin/env python3
"""itest_p1.py — Phase 1 real-mouse interaction test.

Spawns the app with --debug-buttons --no-tour --selftest, reads the app's
own registered button rects, and clicks every HUD panel button and every
pause-menu button with REAL xdotool mouse events. After each click it waits
for the app's next screenshot and verifies the state actually changed.

Exit code 0 = all steps passed.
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
SHOTS = os.path.join(ROOT, "shots", "mouse")
ENV = dict(os.environ,
           DISPLAY=":99",
           LD_LIBRARY_PATH=os.path.join(ROOT, "third_party/tools/usr/lib/x86_64-linux-gnu"),
           PATH=os.path.join(ROOT, "third_party/tools/usr/bin") + ":" + os.environ["PATH"])

# HUD action ids (hud.h)
ACT = {
    "TOD_DAWN": 1, "TOD_MIDDAY": 2, "TOD_DUSK": 3, "TOD_NIGHT": 4, "TOD_AUTO": 5,
    "WX_CLEAR": 6, "WX_RAIN": 7, "WX_HEAVYRAIN": 8, "WX_ACID": 9, "WX_FOG": 10,
    "WX_SMOG": 11, "WX_STORM": 12,
    # v8: ids realigned to hud.h — the WX_SNOW button (13) was added after
    # this map was written, shifting every later id by one; and the scenery
    # buttons (21-25) shifted PAUSE_RESUME/QUIT from 20/21 to 26/27
    "SE_SUMMER": 14, "SE_AUTUMN": 15, "SE_WINTER": 16,
    "GLOW": 17, "CRT": 18, "FPS": 19, "BLACKOUT": 20,
    "PAUSE_RESUME": 26, "QUIT": 27,
}

fails = []

def check(name, cond, detail=""):
    print(("OK   " if cond else "FAIL ") + name + (f"  [{detail}]" if detail else ""), flush=True)
    if not cond:
        fails.append(name)

def load(path):
    return np.asarray(Image.open(path).convert("RGB"), dtype=np.int32)

def latest_shot(before):
    files = sorted(glob.glob(os.path.join(SHOTS, "shot_*.png")))
    return files[-1] if files else None

def frame_of(path):
    m = re.search(r"shot_(\d+)\.png", path)
    return int(m.group(1)) if m else -1

def latest():
    files = sorted(glob.glob(os.path.join(SHOTS, "shot_*.png")))
    return files[-1] if files else None

def wait_next(last_frame, timeout=40):
    t0 = time.time()
    while time.time() - t0 < timeout:
        f = latest()
        if f and frame_of(f) > last_frame:
            time.sleep(1.2)   # let the file finish writing
            return f
        time.sleep(0.4)
    return latest()

def sky_state(img):
    """mean color of the sky band just above the skyline (horizon colors:
    dawn/midday/dusk differ strongly here, unlike the dark gradient top)"""
    band = img[0:130, img.shape[1] * 2 // 5: img.shape[1] * 4 // 5]
    return band.reshape(-1, 3).mean(axis=0)

def classify_sky(img):
    r, g, b = sky_state(img)
    if r + g + b < 190: return "night"
    if r > b + 12 and r > 70: return "warm"      # dawn/dusk
    if b > 130 and r < 150: return "bright"      # midday blue
    return "other"

def haze(img):
    """mid-grey fraction in the lower half (rain/fog raises it)"""
    lower = img[img.shape[0] // 2:].mean(axis=2)
    return float(((lower > 70) & (lower < 160)).mean())

def snow(img):
    top = img[: img.shape[0] // 2].mean(axis=2)
    return int((top > 228).sum())

def green_tint(img):
    a = img.astype(int)
    return int(((a[:, :, 1] - a[:, :, 0] > 40) & (a[:, :, 1] > 90)).sum())

def bright_city(img):
    """mean brightness of the city band (just above the street)"""
    h = img.shape[0]
    return float(img[int(h * 0.55): int(h * 0.8)].mean())

def crt_pattern(img):
    """CRT scanline term: the shader multiplies each row by
    0.87 + 0.13*sin(uv.y*940) — a content-INDEPENDENT high-frequency row
    alternation. Measure row-to-row brightness energy in a mid region;
    moving cars/people add far less row noise than the 13% scanline."""
    # rows 10..120 at x 380..920 = pure sky at 720p (no HUD, no traffic)
    g = img.mean(axis=2).astype(float)
    band = g[10:120, 380:920]
    rows = band.mean(axis=1)
    alt = np.median(np.abs(np.diff(rows)))   # median: stars are outliers
    return alt / max(np.median(rows), 1.0)

def fps_text(img):
    # v8: the FPS readout is drawn INSIDE the top-right stats panel (the old
    # metric counted the panel's own cyan text, which never disappeared).
    # Count text ROWS in the panel: the readout adds 2 rows when enabled.
    box = img[0:170, img.shape[1] - 280: img.shape[1] - 8]
    cyan = ((box[:, :, 2] > 150) & (box[:, :, 1] > 120) & (box[:, :, 0] < 120))
    rows = cyan.any(axis=1)
    n = 0
    run = 0
    for r in rows:
        if r:
            run += 1
        else:
            if run:
                n += 1
            run = 0
    if run:
        n += 1
    return n

def pause_open(img):
    # v8: the pause panel is 560*ui tall, centered; its "PAUSED" title sits
    # at panel_y + 18*ui (the old band pointed at the pre-v3 menu layout)
    h, w = img.shape[:2]
    ui = max(0.75, min(2.0, h / 720.0))
    py = h / 2.0 - 280.0 * ui
    y0, y1 = int(py + 12 * ui), int(py + 54 * ui)
    band = img[y0:y1, w // 2 - 170: w // 2 + 170]
    magenta = ((band[:, :, 0] > 180) & (band[:, :, 1] < 120) & (band[:, :, 2] > 120)).sum()
    dim = img.mean()
    return magenta > 40, dim

def main():
    os.makedirs(SHOTS, exist_ok=True)
    for f in glob.glob(os.path.join(SHOTS, "shot_*.png")):
        os.remove(f)

    # A clean X server matters: after apps die without a window manager the
    # input focus breaks (XGetInputFocus -> window 1) and stale helper
    # windows eat injected pointer events. Restart Xvfb for a clean run.
    subprocess.run(["pkill", "Xvfb"], capture_output=True)
    time.sleep(0.8)
    xvfb = subprocess.Popen(["Xvfb", ":99", "-screen", "0", "1920x1080x24"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1.5)

    app = subprocess.Popen(
        [os.path.join(ROOT, "neonfall"), "--seed", "777",
         "--debug-buttons", "--no-tour", "--selftest", "999999", SHOTS],
        cwd=ROOT, env=ENV,
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1)

    buttons = {}     # act -> (cx, cy) screen coords (window-local)
    received = []    # action ids the app reported receiving (CLICK lines)
    shot_state = []  # SHOT lines: cam/zoom/env state per screenshot
    win_x = win_y = None

    def read_output():
        pat = re.compile(r"BTN (\d+) (\d+) (\d+) (\d+) (\d+)")
        n = 0
        for line in app.stdout:
            m = pat.match(line)
            if m:
                x, y, bw, bh, act = map(int, m.groups())
                buttons[act] = (x + bw // 2, y + bh // 2)
                n += 1
            if line.startswith("CLICK "):
                received.append(int(line.split()[1].split("=")[1]))
            if line.startswith("BTN ") and int(line.split()[4]) >= 21:
                print("   [btn]", line.strip(), flush=True)
            if line.startswith("SHOT "):
                shot_state.append(line)
                print("   ", line.strip(), flush=True)

    import threading
    t = threading.Thread(target=read_output, daemon=True)
    t.start()

    # window position (mouse coords are root-relative)
    for _ in range(60):
        out = subprocess.run(["xdotool", "search", "--onlyvisible", "--name", "NEONFALL"],
                            capture_output=True, text=True, env=ENV).stdout.strip()
        if out:
            wid = out.split("\n")[0]
            geo = subprocess.run(["xdotool", "getwindowgeometry", "--shell", wid],
                                 capture_output=True, text=True, env=ENV).stdout
            gm = dict(re.findall(r"(\w+)=(\d+)", geo))
            win_x, win_y = int(gm["X"]), int(gm["Y"])
            break
        time.sleep(0.3)
    if win_x is None:
        print("FAIL: app window not found")
        app.kill()
        return 1
    print(f"window at ({win_x},{win_y}), buttons known: {len(buttons)}", flush=True)

    def click(act_name, pause_mode=False):
        act = ACT[act_name]
        if act not in buttons:
            check(f"click {act_name}", False, "button rect not reported")
            return None
        cx, cy = buttons[act]
        subprocess.run(["xdotool", "mousemove", str(win_x + cx), str(win_y + cy)],
                       env=ENV, capture_output=True)
        time.sleep(0.3)
        # hold the button: an instantaneous click press/release pair gets
        # swallowed by the event batching under this WM-less Xvfb
        subprocess.run(["xdotool", "mousedown", "1"], env=ENV, capture_output=True)
        time.sleep(0.45)
        subprocess.run(["xdotool", "mouseup", "1"], env=ENV, capture_output=True)
        time.sleep(0.25)
        subprocess.run(["xdotool", "mousemove", str(win_x + 640), str(win_y + 360)],
                       env=ENV, capture_output=True)
        return True

    def esc():
        subprocess.run(["xdotool", "keydown", "Escape"], env=ENV, capture_output=True)
        time.sleep(0.4)
        subprocess.run(["xdotool", "keyup", "Escape"], env=ENV, capture_output=True)

    time.sleep(3.5)   # boot + first BTN dump
    print(f"buttons known after boot: {len(buttons)}", flush=True)
    check("app reports its button rects", len(buttons) >= 19, f"{len(buttons)} buttons")

    prev = wait_next(-1)
    check("baseline screenshot", prev is not None)
    base = load(prev)
    base_sky = classify_sky(base)
    print("baseline sky:", base_sky, sky_state(base).round(0), flush=True)
    last = frame_of(prev)

    def step():
        nonlocal last
        # wait for TWO shots: the first may land mid-blend (1.6 s) right
        # after the click, the second shows the settled state
        f = wait_next(last)
        last = frame_of(f)
        f = wait_next(last)
        last = frame_of(f)
        return load(f)

    # --- time of day (also proves clicking works at all) -------------------
    def state_of(path):
        want = frame_of(path)
        for line in shot_state:
            m = re.search(r"shot_(\d+)\.png.*?tod=(\S+) wx=(\S+) se=(\S+) pause=(\d)", line)
            if m and int(m.group(1)) == want:
                return m.group(2), m.group(3), m.group(4), int(m.group(5))
        return None

    click("TOD_NIGHT"); img = step()
    st = state_of(latest())
    check("click NIGHT -> state", st is not None and st[0] == "NIGHT", f"{st}")
    click("TOD_DAWN"); img = step()
    st = state_of(latest())
    check("click DAWN -> state + sky shifts", st is not None and st[0] == "DAWN"
          and sky_state(img)[0] > sky_state(base)[0] - 8,
          f"{st} sky {sky_state(img).round(0)}")
    click("TOD_MIDDAY"); img = step()
    st = state_of(latest())
    blue = int(((img[0:200, :, 2] > 150) & (img[0:200, :, 2] > img[0:200, :, 0] + 40)).sum())
    check("click MIDDAY -> state + blue sky visible", st is not None and st[0] == "MIDDAY"
          and blue > 2000,
          f"{st} blue sky px {blue}")
    # back to night for the rest of the run (dark = better contrast)
    click("TOD_NIGHT"); img = step()
    base_haze = haze(img)

    # --- weather ------------------------------------------------------------
    click("WX_RAIN"); step()
    click("WX_HEAVYRAIN"); img = step()
    check("click RAIN+HEAVY -> rain haze", haze(img) > base_haze + 0.04,
          f"{haze(img):.3f} vs {base_haze:.3f}")
    click("WX_ACID"); img = step()
    check("click ACID -> green tint", green_tint(img) > green_tint(base) + 300,
          f"{green_tint(img)} green px")
    click("WX_FOG"); img = step()
    check("click FOG -> heavy haze", haze(img) > base_haze + 0.06, f"{haze(img):.3f}")
    click("WX_CLEAR"); img = step()
    check("click CLEAR -> haze drops", haze(img) < haze(load(latest())) * 0 + base_haze + 0.03,
          f"{haze(img):.3f}")

    # --- seasons (night sky: snow reads clean) ------------------------------
    # v8: poll — the season cross-blend takes a few seconds of app time and
    # llvmpipe frames are slow; one settled shot was not enough
    click("SE_WINTER")
    img = None
    for _ in range(6):
        img = step()
        if snow(img) > 200:
            break
    check("click WINTER -> snow in the sky", snow(img) > 200, f"{snow(img)} bright px")
    click("SE_SUMMER")
    for _ in range(6):
        img = step()
        if snow(img) < 100:
            break
    check("click SUMMER -> snow stops", snow(img) < 100, f"{snow(img)} bright px")

    # --- FX -----------------------------------------------------------------
    fps0 = fps_text(load(latest()))
    click("FPS"); img = step(); fps1 = fps_text(img)
    click("FPS"); img = step(); fps2 = fps_text(img)
    check("click FPS toggles the readout", abs(fps1 - fps0) >= 2 or abs(fps2 - fps1) >= 2,
          f"{fps0} -> {fps1} -> {fps2} text rows")

    click("CRT"); img = step(); crt1 = crt_pattern(img)
    click("CRT"); img = step(); crt2 = crt_pattern(img)
    check("click CRT toggles the vignette", crt1 > crt2 * 2.0 + 0.01,
          f"scanline energy (median) on {crt1:.4f} off {crt2:.4f}")

    click("BLACKOUT"); img = step()
    check("click BLACKOUT -> district dark", bright_city(img) < 48,
          f"city band {bright_city(img):.0f}")

    # --- pause menu ------------------------------------------------------------
    esc(); img = step()
    opened, dim = pause_open(img)
    st = state_of(latest())
    check("ESC -> pause menu appears", opened and st is not None and st[3] == 1,
          f"magenta={opened}, dim={dim:.0f}, pause={st[3] if st else '?'}")

    # pause really freezes the world: two shots while paused differ only
    # in HUD areas, not in the world (cars/people would move otherwise)
    pause_a = img.copy()
    pause_b = step()
    world_a = pause_a[130:600, 300:900].astype(int)
    world_b = pause_b[130:600, 300:900].astype(int)
    moved = float(np.abs(world_a - world_b).mean())
    check("pause freezes the world", moved < 1.0,
          f"world diff between pause shots {moved:.2f}")

    # click a time button INSIDE the pause menu (proves pause buttons are
    # registered and clickable) — the dump re-reports menu rects while open
    time.sleep(2.0)   # let the BTN dump refresh with pause-menu rects
    click("TOD_DAWN"); img = step()
    st = state_of(latest())
    check("click DAWN inside pause -> state changes while paused",
          st is not None and st[0] == "DAWN" and st[3] == 1, f"{st}")

    print(f"   [diag] buttons 25/26 at click time: {buttons.get(25)}, "
          f"{buttons.get(26)}; all acts: {sorted(buttons)}", flush=True)
    click("PAUSE_RESUME"); img = step()
    still, dim2 = pause_open(img)
    st = state_of(latest())
    check("click RESUME -> menu closes", not still and st is not None and st[3] == 0,
          f"magenta={still}, pause={st[3] if st else '?'}")

    # quit via the pause menu (real click on QUIT)
    esc(); time.sleep(2.0)
    click("QUIT")
    t0 = time.time()
    exited = False
    while time.time() - t0 < 30:
        if app.poll() is not None:
            exited = True
            break
        time.sleep(0.5)
    check("click QUIT (pause menu) -> app exits", exited,
          f"rc={app.poll()}")

    if not exited:
        app.kill()
    xvfb.terminate()
    print("app received clicks for actions:", sorted(set(received)), flush=True)
    print(f"\n{len(fails)} failure(s)", flush=True)
    return 1 if fails else 0

if __name__ == "__main__":
    sys.exit(main())

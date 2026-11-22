"""C308 (Infrastructure #103, user 10.11. probe 46): the PRO stamp must be part of the menu screen - drawn in the SAME
frame as the menu picture (no late pop-in) and on every frontend screen that shows the DRIVER logo.

Evidence from the GP0 ring (gpu_frame_dump, frame = the runtime's frame count), independent of the plugin's own logic:
  * the logo frame: the first frame whose GP0 stream draws the main menu's DRIVER logo prims under the stamp's rectangle
  * the stamp frame: the first frame whose stream holds our SPRT (op 0x64, CLUT (928, 480) = 0x783A)
MODE (default all):
  boot    fresh boot to the main menu: logo frame vs stamp frame (must be equal) + every main-menu frame after it has both
  screens visit every main-menu row (cross, then triangle back) + Take a Ride's city list / Day-Night screen: per screen
          the logo prims under the stamp vs our SPRT in the last drawn frames, screenshot each
  return  idle attract demo -> back to the menu: logo and stamp in the same first frame again; no stamp during the demo
Run (devtools): MODE=boot python -m runner run c308_stamp --build build-infra103 --copy infra103 --port 4450"""
import json, os, struct, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from runner.session import probe_env, StepFailed  # noqa: E402

ENV = probe_env("d2 cities 46")
SESSION = dict(day="var_m46_chi_day.lev", night="var_m46_chi_night.lev", s4=True, env=ENV)
MODE = os.environ.get("MODE", "all")
IN_FRONTEND, CH_SCREEN, MAIN_CUR, IDLE, DEMO, FC = 0x800967C8, 0x801CDE5C, 0x801CDE60, 0x801CDE68, 0x80096844, 0x800970D8
STAMP_CLUT = (480 << 6) | (928 >> 4)
RX0, RY0, RX1, RY1 = 216, 32, 320, 155            # the stamp's screen rectangle (+ margin), menu draw offsets 0 / 8
ROWS = ["Undercover", "Car Chases", "Training", "Cheats", "Driving Games", "Take a Ride", "Options", "High Scores"]


def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


def _ints(e):
    op = int(e["op"], 16) if isinstance(e["op"], str) else int(e["op"])
    w = [int(x, 16) if isinstance(x, str) else int(x) for x in e.get("w", [])]
    return op, w


def frame_info(s, f):
    """(stamp drawn, set of logo signatures under the rectangle, prim count) of one frame; None = not in the ring"""
    try:
        r = s.d.cmd("gpu_frame_dump", frame=int(f), count=8192)
    except Exception:
        return None
    ents = r.get("entries", [])
    if not ents:
        return None
    stamp, logo, n = False, set(), 0
    for e in ents:
        op, w = _ints(e)
        n += 1
        if op == 0x64 and len(w) >= 4 and (w[2] >> 16) == STAMP_CLUT:
            stamp = True
            continue
        if 0x2C <= op <= 0x2F and len(w) >= 9:          # textured quads: xy at 1 3 5 7, clut 2, tpage 4
            xs = [s16(w[i]) for i in (1, 3, 5, 7)]; ys = [s16(w[i] >> 16) for i in (1, 3, 5, 7)]
            key = "q%04X/%04X" % (w[2] >> 16, (w[4] >> 16) & 0xFFFF)
        elif 0x64 <= op <= 0x67 and len(w) >= 4:         # free sprites
            x, y = s16(w[1]), s16(w[1] >> 16); ww, hh = w[3] & 0xFFFF, w[3] >> 16
            xs, ys = [x, x + ww], [y, y + hh]
            key = "s%04X" % (w[2] >> 16)
        elif op in (0x74, 0x75, 0x76, 0x77, 0x7C, 0x7D, 0x7E, 0x7F) and len(w) >= 3:
            x, y = s16(w[1]), s16(w[1] >> 16); sz = 8 if op < 0x7C else 16
            xs, ys = [x, x + sz], [y, y + sz]
            key = "t%04X" % (w[2] >> 16)
        else:
            continue
        if max(xs) > RX0 and min(xs) < RX1 and max(ys) > RY0 and min(ys) < RY1:
            logo.add(key)
    return stamp, logo, n


def scan(s, f0, f1, what):
    out = []
    for f in range(f0, f1):
        fi = frame_info(s, f)
        if fi is not None:
            out.append((f,) + fi)
    runs = []
    for f, st, lg, n in out:
        k = "%s|%s" % ("S" if st else "-", ",".join(sorted(lg))[:80])
        if runs and runs[-1][0] == k:
            runs[-1][1] += 1
        else:
            runs.append([k, 1, f])
    s.record("frames " + what, detail=" | ".join("%d+%d %s" % (f, c, k) for k, c, f in runs)[:3500])
    return out


def no_demo(s):
    s.d.cmd("write_ram", addr="0x801CDE68", val=0); s.d.cmd("write_ram", addr="0x801CDE69", val=0)


def wait_menu_loop(s, timeout=150):
    """the main-menu loop runs (its idle counter moves): returns the runtime frame of the first move seen"""
    t0, a = time.time(), s.word(IDLE)
    while time.time() - t0 < timeout:
        b = s.word(IDLE)
        if b != a and s.word(CH_SCREEN) == 1 and s.word(IN_FRONTEND) == 1 and s.word(DEMO) == 0:
            return s.d.frame() or 0
        a = b
        time.sleep(0.01)
    raise StepFailed("main-menu loop not seen in %d s" % timeout)


def first_logo_frame(frames, logo_keys):
    for f, st, lg, n in frames:
        if lg & logo_keys:
            return f, st
    return None, None


def run_boot(s):
    fm = wait_menu_loop(s)
    time.sleep(1.0)
    frames = scan(s, max(0, fm - int(os.environ.get("BACK", "900"))), fm + 40, "boot -> main menu")
    # the logo signature = what stands under the rectangle in the steady main menu (last frames)
    steady = [x for x in frames if x[0] >= fm + 20]
    if not steady:
        raise StepFailed("no steady main-menu frames in the ring")
    keys = set.intersection(*[x[2] for x in steady]) if steady else set()
    s.record("logo keys", detail=" ".join(sorted(keys)))
    fl, st = first_logo_frame(frames, keys)
    fs = next((f for f, st2, lg, n in frames if st2), None)
    s.check("C308 stamp drawn in the logo's first frame", fl is not None and fs is not None and fs <= fl,
            "logo first frame %s, stamp first frame %s (%s frames late)" % (fl, fs, (fs - fl) if fl and fs else "?"))
    after = [x for x in frames if fl is not None and x[0] >= fl and (x[2] & keys)]
    miss = [x[0] for x in after if not x[1]]
    s.check("C308 every main-menu frame after it has the stamp", not miss, "%d logo frames, %d without stamp %s" % (len(after), len(miss), miss[:10]))
    no_demo(s)
    s.screenshot("main_menu")
    return keys


def screen_check(s, keys, what, n=40):
    no_demo(s)
    time.sleep(0.6)
    f = s.d.frame() or 0
    frames = scan(s, f - n, f, what)
    lf = [x for x in frames if x[2] & keys]
    st = [x for x in frames if x[1]]
    s.screenshot(what.replace(" ", "_").replace("/", "_"))
    s.record("screen %s" % what, detail="screen word %d, %d frames, %d with the logo, %d with the stamp, logo w/o stamp %d, stamp w/o logo %d" % (
        s.word(CH_SCREEN), len(frames), len(lf), len(st), len([x for x in lf if not x[1]]), len([x for x in st if not (x[2] & keys)])))
    return len(frames), len(lf), len(st), len([x for x in lf if not x[1]])


def run_screens(s, keys):
    res = {}
    for r in range(8):
        no_demo(s)
        s.main_to(r)
        s.fe_press("cross"); time.sleep(1.5)
        res[ROWS[r]] = screen_check(s, keys, ROWS[r])
        if r == 5:                                          # Take a Ride: city list -> first row (Miami) -> Day / Night
            s.fe_press("cross"); time.sleep(1.5)
            res["Take a Ride/Day-Night"] = screen_check(s, keys, "Take a Ride day-night")
            s.fe_press("triangle"); time.sleep(1.2)
        s.fe_press("triangle"); time.sleep(1.5)
        if s.word(CH_SCREEN) != 1:
            s.fe_press("triangle"); time.sleep(1.5)
    bad = {k: v for k, v in res.items() if v[3] > 0}
    s.check("C308 every screen that draws the logo draws the stamp too", not bad, json.dumps(res))


def run_return(s, keys):
    s.d.cmd("write_ram", addr="0x801CDE68", val=0xD0); s.d.cmd("write_ram", addr="0x801CDE69", val=0x05)   # idle 1488
    s.wait_for(lambda: s.word(DEMO) == 1, 30, "attract demo started")
    time.sleep(4.0)
    f = s.d.frame() or 0
    fr = scan(s, f - 40, f, "during the demo")
    s.check("C308 no stamp during the attract demo", not any(x[1] for x in fr), "%d frames" % len(fr))
    s.press("start", gap=0.0)
    s.wait_for(lambda: s.word(DEMO) == 0, 30, "demo ended")
    fm = wait_menu_loop(s, 60)
    time.sleep(1.0)
    frames = scan(s, fm - 60, fm + 30, "demo -> main menu")
    fl, st = first_logo_frame(frames, keys)
    fs = next((x[0] for x in frames if x[1] and fl is not None and x[0] >= fl - 5), None)
    s.check("C308 stamp in the first menu frame after the demo", fl is not None and fs is not None and fs <= fl,
            "logo first frame %s, stamp first frame %s" % (fl, fs))


def run(s):
    keys = run_boot(s)
    if MODE in ("all", "screens"):
        run_screens(s, keys)
    if MODE in ("all", "return"):
        run_return(s, keys)

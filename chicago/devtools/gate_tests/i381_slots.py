"""#381: RETURN TO FAULTS + save slots. CITY; phases b1 (slot without faults saved before the cheat was EVER used, later frame), b2 (the same once
the block exists), a (slot with faults, restart, load), x (another city, then the faulted slot of CITY). Needs CHI_C876=1 CHI_C876_FORCE=1."""
import glob, os, sys, time
CITY = os.environ.get("CITY", "chicago"); OTHER = os.environ.get("OTHER", "havana"); PH = os.environ.get("PH", "b1,b2,a,x").split(",")
D2 = ("chicago", "havana", "vegas", "rio"); FC = 0x800970D8
SESSION = dict(day=os.environ.get("DAY", "var_p77_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_p77_chi_night.lev"), s4=True)
def log(s):
    l = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    return open(l[-1], errors="replace").read() if l else ""
def c876(s, m): return " / ".join(l.replace("driver.chicago: ", "")[:110] for l in log(s)[m:].splitlines() if "C876 " in l and "sky" not in l or "C466" in l)[:420]
def slot(s, op, n):
    r = s.d.cmd("savestate", op=op, slot=n); time.sleep(2.0)
    f = glob.glob(str(s.copy_dir / "cards" / "**" / ("*slot%02d.*" % n)), recursive=True)
    s.record("%s slot %d" % (op, n), detail="%s | %s" % (str(r)[:140], [(os.path.basename(x), os.path.getsize(x)) for x in f]))
    if op == "save":
        s.check("slot %d file, no .tmp left" % n, any(x.endswith(".pst") for x in f) and not any(x.endswith(".tmp") for x in f), str(len(f)))
def inv(s): s.poke32(0x8009681C, 1); s.poke32(0x80096820, 1)
def restart(s):
    s.release(); f0 = s.word(FC)
    for b in ("start", "down", "cross", "left", "cross"): s.press(b, gap=1.0)
    t = time.time(); seen = False
    while time.time() - t < 60:                          # counter back to 0, then running again
        f = s.word(FC); seen = seen or f < 40 or f < f0 - 200
        if seen and f > 45: break
        time.sleep(0.2)
    s.record("restart", ok=seen, detail="f%d -> f%d" % (f0, s.word(FC))); inv(s); s.release()
def fall(s, land=False):
    for k in range(4):                                   # the press counts once its log line is there
        m = len(log(s)); y0 = s.car(0)[1]; f = s.word(FC); s.press("l1", hold=0.3, gap=0.0); t = time.time()
        while "RETURN TO FAULTS f" not in log(s)[m:] and time.time() - t < 4: time.sleep(0.2)
        if "RETURN TO FAULTS f" in log(s)[m:]: break
    s.record("L1", detail="press %d" % (k + 1)); t = time.time(); lim = -130000 if land else -4000
    while s.car(0)[1] > lim and time.time() - t < 150: time.sleep(0.2)
    if land: time.sleep(4.0)
    return y0, f, s.car(0)[1]
def ys(s, secs=6.0):
    o, t = [], time.time()
    while time.time() - t < secs: o.append(s.car(0)[1]); time.sleep(0.4)
    return o
def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/car=0" if CITY in D2 else "")); s.wait_world(what=CITY); inv(s); s.release(); time.sleep(1.5); base = s.car(0)[1]
    for ph, n in (("b1", 5), ("b2", 6)):
        if ph not in PH: continue
        s.drive(2); s.release(); time.sleep(9.0); ysv = s.car(0)[1]; fs = s.word(FC); slot(s, "save", n); restart(s)
        y0, fp, y1 = fall(s); s.check("%s: falls after the restart, pressed at an earlier frame" % ph, y1 < y0 - 3000 and fp < fs, "y %d -> %d, press f%d, slot f%d" % (y0, y1, fp, fs))
        m = len(log(s)); slot(s, "load", n); o = ys(s); s.screenshot("%s_loaded" % ph)
        s.check("%s: slot without faults loaded -> ground back" % ph, all(abs(v - ysv) < 700 for v in o), "slot y %d, after the load %s | f%d | %s" % (ysv, o[::3], s.word(FC), c876(s, m)))
        restart(s)
    if "n" in PH: s.drive(2); s.release(); time.sleep(4.0); y1 = s.car(0)[1]; slot(s, "save", 7)       # x without any faults
    elif "a" in PH or "x" in PH:
        y0, fp, y1 = fall(s, True); s.check("a: lands 131072 lower", abs(y1 - (y0 - 131071)) < 200, "y %d -> %d" % (y0, y1)); slot(s, "save", 7); s.screenshot("a_saved")
    if "a" in PH:
        restart(s); yr = s.car(0)[1]; s.check("a: restart = normal street", abs(yr - base) < 700, "y %d" % yr)
        m = len(log(s)); slot(s, "load", 7); o = ys(s); s.screenshot("a_loaded")
        s.check("a: slot with faults loaded after a restart -> ground down, car stays on it", all(abs(v - y1) < 700 for v in o), "slot y %d, after %s | %s" % (y1, o[::3], c876(s, m)))
        s.hold("cross"); time.sleep(4.0); s.release(); s.check("a: drives there", abs(s.car(0)[1] - y1) < 1500 and s.alive(3.0), "y %d" % s.car(0)[1])
    if "x" in PH:
        sys.path.insert(0, r"D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago/devtools/runner/tests")
        from city_switch import quit_to_menu, menu_again
        restart(s); quit_to_menu(s); menu_again(s, CITY, OTHER)
        s.wait_for(s.in_level, 120, "in " + OTHER); s.wait_world(what=OTHER); time.sleep(3.0); v = s.word(0x80093620); s.check("x: %s is loaded" % OTHER, (v >> 24) != 0x56 or OTHER not in D2 or (v & 15) in {"chicago": (1, 2), "havana": (3, 4), "vegas": (6, 7), "rio": (8, 9)}[OTHER], "%#x CITY %d" % (v, s.word(0x80096834))); s.screenshot("x_other")
        m = len(log(s)); slot(s, "load", 7); o = ys(s, 8.0); s.screenshot("x_loaded"); s.record("x n=%s" % ("n" in PH), detail="slot y %d" % y1)
        s.check("x: faulted %s slot loaded from %s -> ground down" % (CITY, OTHER), all(abs(v - y1) < 700 for v in o), "slot y %d, after %s | CITY %d | %s" % (y1, o[::3], s.word(0x80096834), c876(s, m)))
    s.check("alive", s.alive(3.0))

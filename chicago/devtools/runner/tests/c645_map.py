"""C645 (Infrastructure #210, 23.11.): pause-menu 'Show Map' open / close x N must leave VRAM exactly as before.

Take a Ride CITY (default rio, NIGHT=1 = night), settle, pause -> VRAM 'p0' + screenshot 'play' (before the pause) / 'pause0'.
Then N times (N, default 20): cursor to Show Map (Driver 1's pause cursor 0x80096F08 = row MAPROW 9), cross, wait for the map
flag 0x800967E8 + OPEN s, (shots of the first / last map), cross back to the pause menu, wait CLOSE s -> VRAM 'pK' and compare
with 'p0' outside the draw buffers (x >= 512; DYN = 'x,y,w,h;..' extra areas that may change, reported but not failed).
Finally start resumes: screenshots 'after_0..2' (3 frames) + VRAM 'resumed' vs a resumed VRAM taken before the first map
('r0', after one pause / resume without the map) on the texture area.
SAVE=1 saves every VRAM image (vram_*.npy).
Checks: per cycle 'texture VRAM identical' + the map open / closed flags; perf of the open map (FPS / EMU, as c483_map)."""
import os, time

CITY = os.environ.get("CITY", "rio")
NIGHT = os.environ.get("NIGHT", "0") == "1"
N = int(os.environ.get("N", "20"))
OPEN = float(os.environ.get("OPEN", "1.0"))
CLOSE = float(os.environ.get("CLOSE", "1.0"))
MAPROW = int(os.environ.get("MAPROW", "9"))
SAVE = os.environ.get("SAVE", "0") == "1"
PERF = float(os.environ.get("PERF", "0"))
FLAG, VSYNC = 0x800967E8, 0x80095250
SESSION = dict(day=os.environ.get("DAY", "var_m57_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m57_chi_night.lev"), s4=True)
PAN = os.environ.get("PAN", "")          # 'up:30,down:30': d-pad held N vblanks while each map is open (C565 scroll plans)
BITS = {"up": 4, "right": 5, "down": 6, "left": 7}
DYN = [tuple(int(v) for v in r.split(",")) for r in os.environ.get("DYN", "").split(";") if r]


def blocks(d):
    """differing pixels -> '64x64 block (x, y): n' list (texture-page granularity, x >= 512 only)"""
    import numpy as np
    out = []
    for by in range(0, 512, 64):
        for bx in range(512, 1024, 64):
            n = int(d[by:by + 64, bx:bx + 64].sum())
            if n:
                ys, xs = np.nonzero(d[by:by + 64, bx:bx + 64])
                out.append("(%d,%d)+%d..%d,%d..%d:%d" % (bx, by, xs.min(), xs.max(), ys.min(), ys.max(), n))
    return out


def vdiff(v0, v1):
    import numpy as np
    d = v0 != v1
    d[:, :512] = False
    dyn = np.zeros_like(d)
    for (x, y, w, h) in DYN:
        dyn[y:y + h, x:x + w] = True
    return d & ~dyn, d & dyn


HIRES = os.environ.get("HIRES", "0") == "1"   # + the supersampled frame (screenshot_hires, Vulkan / GL: what the player sees)


def shot(s, name):
    s.screenshot(name)
    if HIRES:                                              # (the presented frame, as i211_car's present_shot)
        try:
            q0 = s.d.cmd("present_shot_seq").get("seq", 0)
            s.d.cmd("present_shot", path=str(s.dir / ("%s_hr.png" % name)))
            t0 = time.time()
            while s.d.cmd("present_shot_seq").get("seq", 0) == q0 and time.time() - t0 < 5:
                time.sleep(0.05)
        except Exception as ex:
            s.record("hires shot", ok=False, detail=str(ex)[:120])


def to_pause_row(s, row):
    cur, tries = s.word(s.PAUSE_CURSOR), 0
    while cur != row and tries < 16 and 0 <= cur <= 15:
        tries += 1
        s.vpress("down" if cur < row else "up", 0.25, 0.4)
        t0 = time.time()
        while s.word(s.PAUSE_CURSOR) == cur and time.time() - t0 < 1.0:
            time.sleep(0.05)
        cur = s.word(s.PAUSE_CURSOR)
    return cur


def resume(s):
    """pause menu -> 'Continue' (row CONTROW, default 1) + cross (start on another row selects that row: Show Map reopened)"""
    to_pause_row(s, int(os.environ.get("CONTROW", "1")))
    s.vpress("cross", 0.25, 0.3)


def wait_flag(s, want, secs=6.0):
    t0 = time.time()
    while (s.word(FLAG) != 0) != want and time.time() - t0 < secs:
        time.sleep(0.05)
    return (s.word(FLAG) != 0) == want


def vram(s, tag):
    import numpy as np
    v = s.d.vram()
    if SAVE or tag in ("p0", "r0", "resumed", "p1"):
        np.save(s.dir / ("vram_%s.npy" % tag), v)
    return v


def run(s):
    from runner.tests.c483_map import perf
    if os.environ.get("CHEATS"):                           # CHEATS=minis,giant,buses: the cheat words in the frontend (c190_replay's WORDS)
        from runner.tests.c190_replay import WORDS
        want = {}
        for n in os.environ["CHEATS"].split(","):
            a, dv = WORDS[n]; want[a] = want.get(a, 0) | dv
        for a, v in want.items(): s.poke32(a, v)
        s.record("cheats", detail=os.environ["CHEATS"])
    s.menu("take_a_ride/" + CITY + ("/night" if NIGHT else "") + ("/spawn=" + os.environ["SPAWN"] if os.environ.get("SPAWN") else ""))
    if os.environ.get("EARLY") != "1":                     # EARLY=1: the first map right after the level start (user snap 190321: f14)
        s.wait_world(what=CITY)
        time.sleep(3)
    shot(s, "play")
    if os.environ.get("DMG"):                              # (cause split: the player's damage zones 0x8009B0A4 + 0x114, 6 ints)
        for z in range(6):
            s.poke32(0x8009B0A4 + 0x114 + 4 * z, int(os.environ["DMG"], 0))
        time.sleep(1.5)
        s.screenshot("play_dmg")
    if os.environ.get("CRASH"):                            # (cause split: drive + crash for CRASH s, shots of the car)
        for i in range(int(os.environ.get("CRASHN", "3"))):
            s.drive(float(os.environ["CRASH"]))
            time.sleep(1.0)
            z = [s.word(0x8009B0A4 + 0x114 + 4 * k) for k in range(6)]
            s.screenshot("crash_%d" % i)
            s.record("crash %d" % i, detail="zones %s total %d" % (z, s.word(0x8009B0A4 + 0x17C)))
    if os.environ.get("REWIND") == "1":                    # REWIND=1 (+ RUNNER_REWIND=1): drive, rewind 3 snapshots back, then the maps
        s.drive(float(os.environ.get("REWIND_DRIVE", "6")))
        r = s.d.cmd("rewind", op="go", delta=-int(os.environ.get("STEP", "3")))
        time.sleep(3.0)
        s.record("rewind", detail=str(r)[:160])
        shot(s, "rewound")
    # baseline in game (resume reference): pause + resume once without the map
    s.vpress("start", 0.25, 1.2)
    resume(s)
    time.sleep(1.0)
    r0 = vram(s, "r0")
    s.vpress("start", 0.25, 1.2)                           # pause
    time.sleep(0.8)
    p0 = vram(s, "p0")
    ram0 = s.d.ram_all()
    s.screenshot("pause0")
    bad_total, worst = 0, ""
    for k in range(1, N + 1):
        cur = to_pause_row(s, MAPROW)
        s.vpress("cross", 0.25, 0.3)
        ok_open = wait_flag(s, True)
        time.sleep(OPEN)
        if k in (1, N):
            shot(s, "map_%02d" % k)
        if k == 1 and PERF:
            perf(s, "map", PERF)
        for item in filter(None, PAN.split(",")):
            dname, nv = item.split(":")
            s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << BITS[dname])))
            v0, t0 = s.word(VSYNC), time.time()
            while ((s.word(VSYNC) - v0) & 0xFFFFFFFF) < int(nv) and time.time() - t0 < 20:
                time.sleep(0.01)
            s.d.cmd("clear_input")
            time.sleep(0.3)
        if PAN and k in (1, N):
            s.screenshot("map_%02d_pan" % k)
        s.vpress("cross", 0.25, 0.3)
        ok_close = wait_flag(s, False)
        time.sleep(CLOSE)
        v = vram(s, "p%d" % k)
        d, dd = vdiff(p0, v)
        n = int(d.sum())
        bad_total += n
        bl = blocks(d)
        if n and not worst:
            worst = "cycle %d: %s" % (k, " ".join(bl[:12]))
        s.check("cycle %d: map opened / closed (cursor %d)" % (k, cur), ok_open and ok_close, "open %s close %s" % (ok_open, ok_close))
        s.record("cycle %d VRAM" % k, ok=(n == 0), detail="%d px differ outside the draw buffers%s; dyn %d px %s" % (
            n, (": " + " ".join(bl[:16])) if n else "", int(dd.sum()), " ".join(blocks(dd)[:6])))
    s.check("%s%s: texture VRAM identical after %d map cycles" % (CITY, " night" if NIGHT else "", N), bad_total == 0,
            worst or "identical")
    ram1 = s.d.ram_all()                                   # RAM in the pause menu before / after the maps
    pages = {}
    for o in range(0x10000, 0x200000, 4):
        if ram0[o:o + 4] != ram1[o:o + 4]:
            pages[o >> 12] = pages.get(o >> 12, 0) + 1
    code = sum(n for pg, n in pages.items() if pg < 0x80)  # exe text + data below 0x80080000
    s.record("RAM pause before / after the maps", detail="%d words in %d 4 KB pages differ; below 0x80080000: %d words (%s); top %s" % (
        sum(pages.values()), len(pages), code, " ".join("%05X:%d" % (pg << 12, n) for pg, n in sorted(pages.items()) if pg < 0x80)[:600],
        " ".join("%05X:%d" % (pg << 12, n) for pg, n in sorted(pages.items(), key=lambda a: -a[1])[:12])))
    s.screenshot("pause_end")
    resume(s)
    for i in range(3):
        time.sleep(0.5)
        shot(s, "after_%d" % i)
    time.sleep(1.0)
    if os.environ.get("DRIVE"):                            # DRIVE=s: drive after the maps (area switches), shots on the way
        for i in range(int(os.environ.get("DRIVEN", "3"))):
            s.drive(float(os.environ["DRIVE"]) / int(os.environ.get("DRIVEN", "3")), want=None)
            shot(s, "drive_%d" % i)
    v = vram(s, "resumed")
    d, dd = vdiff(r0, v)
    s.record("resumed vs before the maps", ok=not d.any(), detail="%d px: %s" % (int(d.sum()), " ".join(blocks(d)[:16])))

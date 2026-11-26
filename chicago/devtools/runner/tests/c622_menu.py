"""C622 (Infrastructure #197): the main menu after Driver 2 attract demos (probe 56 F37: a 46 x 64 block in the menu picture
after the Havana-night demo).

Steps: main menu (settled) -> VRAM + RAM + screenshot 'before'; then each Driver 2 demo in turn (CHI_C309_POOL=all: starts
400, 401, 402, 403 in that order; DEMOS = how many, default 4), EXIT = seconds after the demo start to press START (the
user's way out; 0 = the demo runs to its end) -> main menu back -> settle -> screenshot + VRAM + RAM.
Checks per demo: the menu picture pages (VRAM (320, 0) 64 x 256, (448, 0) 16 x 256) and their CLUT rows ((960, 256..257))
identical to 'before'; Driver 1's exe text (0x80010000..0x80080000) and the kernel (0x80000000..0x80010000) identical.
Every VRAM / RAM image is saved (vram_*.npy, ram_*.bin) for offline diffs.
Run: bash devtest/infra197/run.sh c622_menu [DEMOS=4] [EXIT=0]"""
import os, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from runner.session import probe_env, StepFailed  # noqa: E402

HERE = Path(__file__).resolve()
TRK = HERE.parents[3] / "work" / "c309"
DEMOS = int(os.environ.get("DEMOS", "4"))
EXIT = float(os.environ.get("EXIT", "0"))
ENV = probe_env(os.environ.get("PROBE", "d2 cities 55"))
ENV.update({"CHI_C309": "1", "CHI_C309_DIR": str(TRK), "CHI_C309_POOL": "all"})
SESSION = dict(day=os.environ.get("DAY", "var_m56c_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m56c_chi_night.lev"),
               s4=True, env=ENV)
IN_FRONTEND, CH_SCREEN, IDLE, DEMOW = 0x800967C8, 0x801CDE5C, 0x801CDE68, 0x80096844
REGIONS = {"picture0": (320, 0, 64, 256), "picture1": (448, 0, 16, 256), "clut": (960, 256, 16, 2),
           # #197 round 2 (runner c622_quads): the menu's other layers (Tanner / cars / Undercover, semi-transparent POLY_FT4):
           # tpage 6 rows 0..127, 7, 0x0B (Havana FLARE rect (704, 64) = snapshot 52's emblem), 0x0C, 0x0E + their CLUT rows
           "page6": (384, 0, 64, 128), "page7": (448, 0, 64, 256), "page0B": (704, 0, 64, 256), "page0C": (768, 0, 32, 192),
           "page0E": (896, 0, 32, 224), "clut40BC": (960, 258, 16, 1), "clut417C": (960, 261, 16, 1),
           "clut44BC": (960, 274, 16, 1), "clut46FC": (960, 283, 16, 1), "clut4B7C": (960, 301, 16, 1)}


def clog(s, key="driver.chicago: C3"):
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return [l.strip() for l in open(src, encoding="latin1") if key in l]
    except OSError:
        return []


def menu_loop(s, timeout=90):
    t0 = time.time()
    while time.time() - t0 < timeout:
        a = s.word(IDLE); time.sleep(0.3)
        if s.word(IDLE) != a and s.word(CH_SCREEN) == 1 and s.word(IN_FRONTEND) == 1 and s.word(DEMOW) == 0:
            return True
    return False


def capture(s, tag):
    import numpy as np
    time.sleep(2.0)
    s.screenshot("menu_" + tag)
    v = s.d.vram()
    np.save(s.dir / ("vram_%s.npy" % tag), v)
    ram = s.d.ram_all()
    (s.dir / ("ram_%s.bin" % tag)).write_bytes(ram)
    return v, ram


def compare(s, tag, v0, r0, v1, r1):
    import numpy as np
    bad = []
    for name, (x, y, w, h) in REGIONS.items():
        d = v0[y:y + h, x:x + w] != v1[y:y + h, x:x + w]
        n = int(d.sum())
        if n:
            ys, xs = np.nonzero(d)
            bad.append("%s %d px, VRAM x %d..%d y %d..%d" % (name, n, x + xs.min(), x + xs.max(), y + ys.min(), y + ys.max()))
    s.check("C622 %s: menu picture + CLUTs as before the demos" % tag, not bad, "; ".join(bad) or "identical")
    d = v0[:, 320:] != v1[:, 320:]
    if d.any():
        ys, xs = np.nonzero(d)
        s.record("C622 %s: VRAM x >= 320 differs" % tag, detail="%d px, x %d..%d y %d..%d" % (int(d.sum()), 320 + xs.min(), 320 + xs.max(), ys.min(), ys.max()))
    for name, a, b in (("kernel", 0x80000000, 0x80010000), ("exe text", 0x80010000, 0x80080000)):
        o0, o1 = a - 0x80000000, b - 0x80000000
        n = sum(1 for k in range(o0, o1, 4) if r0[k:k + 4] != r1[k:k + 4])
        s.record("C622 %s: %s words differing" % (tag, name), detail="%d (per-city code words: compare the set with a clean run, vdiff.py)" % n)


def c646_icons(s, tag, v):
    """C646 (#210, additive): Driver 1's director icons (C360's 32 x 128 block, assets/c360_icons.bin) must not sit in any
    texture page while the main menu runs (user probe 58 snap 193525: EDIT / ZOOM / OK over the title screen)"""
    import numpy as np
    f = s.copy_dir / "mods" / "packages" / "driver.chicago" / "0.1.0" / "assets" / "c360_icons.bin"
    try:
        b = f.read_bytes()
    except OSError:
        s.record("C646 %s: no c360_icons.bin" % tag); return
    img = np.frombuffer(b[8 + 20 * 16:8 + 20 * 16 + 128 * 32 * 2], dtype="<u2").reshape(128, 32)
    hits = []
    for y in (0, 256):
        for x in range(512 + 32, 1024, 64):
            blk = v[y:y + 128, x:x + 32]
            same = float((blk == img).mean())
            if same > 0.9: hits.append("(%d,%d) %.0f%%" % (x, y, 100 * same))
    s.check("C646 %s: no director icons in the menu's VRAM" % tag, not hits, " ".join(hits) or "none")


def gp0_scan(s, i, rect=(320, 0, 527, 255)):
    """the GP0 ring of the last SCANF runtime frames: every VRAM upload (A0), VRAM copy (80) and fill (02) touching rect"""
    x0, y0, x1, y1 = [int(v) for v in os.environ.get("SCANRECT", "").split(",")] if os.environ.get("SCANRECT") else rect
    cur = s.d.frame() or 0
    hits, frames = [], 0
    for f in range(max(0, cur - int(os.environ.get("SCANF", "900"))), cur + 1):
        r = s.d.cmd("gpu_frame_dump", frame=f, count=65536)
        es = r.get("entries") or []
        frames += bool(es)
        for e in es:
            op = int(e["op"], 16); w = [int(x, 16) if isinstance(x, str) else x for x in e.get("w", [])]
            if op in (0xA0, 0x02) and len(w) >= 3: dx, dy, ww, hh = w[1] & 0xFFFF, w[1] >> 16, w[2] & 0xFFFF, w[2] >> 16; sx = sy = None
            elif op == 0x80 and len(w) >= 4: sx, sy, dx, dy, ww, hh = w[1] & 0xFFFF, w[1] >> 16, w[2] & 0xFFFF, w[2] >> 16, w[3] & 0xFFFF, w[3] >> 16
            else: continue
            if dx <= x1 and dx + ww - 1 >= x0 and dy <= y1 and dy + hh - 1 >= y0:
                hits.append("f%d op%02X %s(%d,%d %dx%d) pc %s ra %s" % (f, op, "src(%d,%d) " % (sx, sy) if sx is not None else "", dx, dy, ww, hh, e.get("pc"), e.get("ra")))
    s.record("GP0 scan after demo %d" % i, detail="%d frames with entries, %d hits: %s" % (frames, len(hits), " | ".join(hits[:60])))


def run(s):
    if not menu_loop(s, 120):
        raise StepFailed("main menu not reached")
    s.d.cmd("write_ram", addr="0x801CDE68", val=0); s.d.cmd("write_ram", addr="0x801CDE69", val=0)
    if os.environ.get("CHI_C287") == "0": time.sleep(4.0)
    else: s.wait_for(lambda: any("menu picture, page 1" in l for l in clog(s, "driver.chicago: C327")), 60, "C327 patched the menu picture")
    s.d.cmd("write_ram", addr="0x801CDE68", val=0); s.d.cmd("write_ram", addr="0x801CDE69", val=0)   # idle 0: no demo during 'before'
    if os.environ.get("CHI_C622_TEST") == "1":               # the aid's 12 x 64 block at menu frame 90 -> C622 must put the picture back
        s.wait_for(lambda: clog(s, "driver.chicago: C622 test aid"), 30, "C622 test aid block written")
        s.wait_for(lambda: clog(s, "driver.chicago: C622 foreign"), 30, "C622 repair logged", fail=False)
        s.record("C622 aid", detail=" | ".join(l.split("driver.chicago: ")[-1] for l in clog(s, "driver.chicago: C622")))
        s.d.cmd("write_ram", addr="0x801CDE68", val=0); s.d.cmd("write_ram", addr="0x801CDE69", val=0)
    v0, r0 = capture(s, "before")
    if os.environ.get("CHI_C622_TEST") == "1":
        import numpy as np
        blk = v0[160:224, 362:374]
        s.check("C622 aid block gone from the picture", not (blk == np.array([[(0x5A3C ^ ((i * 0x2468) & 0xFFFF)) & 0xFFFF for i in range(r * 12, r * 12 + 12)] for r in range(64)], dtype=v0.dtype)).all(axis=1).any(), "rows 160..223 x 362..373")
    for i in range(DEMOS):
        n0 = len(clog(s))
        s.d.cmd("write_ram", addr="0x801CDE68", val=0xD0); s.d.cmd("write_ram", addr="0x801CDE69", val=0x05)   # idle 1488
        s.wait_for(lambda: s.word(DEMOW) == 1, 30, "attract demo %d started" % i)
        time.sleep(2.0)
        st = [l for l in clog(s)[n0:] if "demo start" in l]
        s.record("C309 start", detail=st[-1] if st else "no Driver 2 start line")
        if os.environ.get("DEMOVRAM", "6") != "0":           # mid-demo VRAM: where a stray block in the menu came from
            import numpy as np
            time.sleep(float(os.environ.get("DEMOVRAM", "6")))
            if s.word(DEMOW) == 1: np.save(s.dir / ("vram_demo%d.npy" % i), s.d.vram())
        if EXIT > 0:
            time.sleep(EXIT)
            s.press("start", gap=1.0)
        s.wait_for(lambda: s.word(DEMOW) == 0, 900, "demo %d ended" % i, poll=0.5)
        new = clog(s)[n0:]
        s.record("C309 / C328 log", detail=" | ".join(l.split("driver.chicago: ")[-1] for l in new if "ended" in l or "fx texture" in l)[:1500])
        c341 = [l.split("driver.chicago: ")[-1] for l in clog(s, "driver.chicago: C341") + clog(s, "driver.chicago: C622")]
        s.record("C341 stray writes so far", detail=" | ".join(c341)[:1500] or "none")
        ok = menu_loop(s, 90)
        s.check("C622 main menu back after demo %d" % i, ok, "screen %d inf %d" % (s.word(CH_SCREEN), s.word(IN_FRONTEND)))
        if os.environ.get("SCAN") == "1": gp0_scan(s, i)
        v1, r1 = capture(s, "after%d" % i)
        compare(s, "demo %d" % i, v0, r0, v1, r1)
        c646_icons(s, "demo %d" % i, v1)
    s.check("C622 alive", s.alive(), "")

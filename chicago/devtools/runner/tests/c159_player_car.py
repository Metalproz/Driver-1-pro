"""C159 (user 'd2 cities 9': no player car in Las Vegas / Rio): Take a Ride CITY (default vegas), NIGHT=1|0, CHOICE (poked
before the menu like car_choice; default: the script's 0). After the world is up: one GPU frame; the textured polygons
inside the chase camera's player-car box (screen x 170..342, y 100..210 of 512 x 240 at the start; C163: Driver 2 per-car camera, lower and closer for small cars) must number >= MIN (100;
a drawn car gives 150-190 there, a missing body ~40: wheels + glows). POKES="addr=val,.."
(32-bit) are applied before the capture (A/B tests). Records the pair page, its CLUT word 0 and the textured count."""
import os, sys, time

CITY = os.environ.get("CITY", "vegas")
NIGHT = os.environ.get("NIGHT", "0") == "1"
MIN = int(os.environ.get("MIN", "100"))
SESSION = dict(day="var_polish_chi10_day.lev", night="var_polish_chi10_night.lev", s4=True)
TOOLS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "..", "..", "psxrecomp", "tools")


def count(prims):
    """textured prims in the car box; the drawing area is either buffer (y 0 or 256; the captured state offset can lag)"""
    best = (0, 0)
    for oy in (0, 256):
        n = semi = 0
        for p in prims:
            v = p.get("verts") or []
            if not v or not p.get("textured"):
                continue
            xs = [q[0] for q in v]; ys = [q[1] - oy for q in v]
            if 170 <= min(xs) and max(xs) <= 342 and 100 <= min(ys) and max(ys) <= 210:
                n += 1; semi += 1 if p.get("semi") else 0
        best = max(best, (n, semi))
    return best


def run(s):
    sys.path.insert(0, os.path.abspath(TOOLS))
    import psx_gpu_frame as g
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    time.sleep(2)
    for kv in filter(None, os.environ.get("POKES", "").split(",")):
        a, v = kv.split("=")
        s.poke32(int(a, 16), int(v, 16))
    time.sleep(1)
    s.screenshot("car")
    page = s.word(0x800974B4)
    s.record("pair", detail="page %d clut0 %04X tpage %04X choice %d" % (page, s.word(0x80087030 + 64 * page) & 0xFFFF,
                                                                       s.word(0x80086F30 + 2 * page) & 0xFFFF, s.word(0x8009683C)))
    st = s.ram(0x800A1078, 6 * 0x3C)
    import struct as _st
    for m in range(2):
        w = _st.unpack_from("<15I", st, 0x3C * m)
        s.record("group %d" % m, detail=" ".join("%08X" % x for x in w))
    conn = g.DebugConn(port=s.port)
    for attempt in range(3):                                 # a capture can catch a partial frame: up to 3 tries
        dump = g.capture(conn, label="%s_%s" % (CITY, "night" if NIGHT else "day"))
        n, semi = count(dump["prims"])
        if n >= MIN:
            break
        time.sleep(0.5)
    g.save_dump(dump, str(s.dir / "frame.json"))
    s.record("car prims", detail="%d textured in the car box (%d semi) of %d" % (n, semi, len(dump["prims"])))
    s.check("player car drawn (>= %d textured prims in its box)" % MIN, n >= MIN, "%d" % n)
    s.check("alive", s.alive())

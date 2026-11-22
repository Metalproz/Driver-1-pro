"""C204 (d) diagnostic (Infrastructure #30): Take a Ride CITY, get out, run TURN (left) for SECS; then mirrors the plugin's
scenery walk (Driver 1's cell objects around Tanner) in Python from RAM and records per object: model, filters passed,
boxes and whether Tanner's box would collide. No checks besides alive."""
import os, struct, time

os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_LOG", "1")
CITY = os.environ.get("CITY", "chicago")
TURN = os.environ.get("TURN", "left")
SECS = float(os.environ.get("SECS", "1.2"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC = 0x800970D8
CAR0 = 0x8009B0A4


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 10:
        time.sleep(0.01)


def i32(s, a): return struct.unpack("<i", s.ram(a, 4))[0]
def u16(s, a): return struct.unpack("<H", s.ram(a, 2))[0]
def s16(s, a): return struct.unpack("<h", s.ram(a, 2))[0]


def walk(s, x, z, rec):
    N, W = i32(s, 0x8009733C), i32(s, 0x80096A24)
    heads, lst, objs = s.word(0x800970E0), s.word(0x800970D4), s.word(0x80097108)
    xo, zo = i32(s, 0x80097398), i32(s, 0x80097368)
    rec("ptrs", detail="N %d W %d heads %08x list %08x objs %08x xo %d zo %d" % (N, W, heads, lst, objs, xo, zo))
    cx0 = int((x + xo - 1500) / 3000); cz0 = int((z + zo - 1500) / 3000)
    out = []
    for i in range(2):
        for j in range(2):
            cx, cz = cx0 + i, cz0 + j
            rx, rz = int(cx / N), int(cz / N)
            q = (rx & 1) + (rz & 1) * 2
            idx = q * N * N + (cx - rx * N) + (cz - rz * N) * N
            e = u16(s, heads + 2 * idx)
            reg = i32(s, 0x8009E734 + 4 * q)
            rec("cell", detail="cell %d,%d region %d,%d q %d idx %d head %04x regionword %d want %d" % (cx, cz, rx, rz, q, idx, e, reg, rx + rz * (W // N)))
            if reg != rx + rz * (W // N) or e == 0xFFFF:
                continue
            g = 0
            while e != 0xFFFF and g < 0x128:
                le = lst + 4 * e
                out.append(objs + 16 * u16(s, le))
                e = u16(s, le + 2); g += 1
    return out


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(2.0)
    s.hold("up", "triangle"); frames(s, 3); s.release(); frames(s, 40)
    s.hold("cross"); time.sleep(2.0); s.release()
    s.hold(TURN); frames(s, 18); s.release(); frames(s, 4)
    s.hold("cross"); time.sleep(SECS); s.release(); frames(s, 10)
    x, y, z = struct.unpack("<3i", s.ram(CAR0 + 0x18, 12))
    s.record("tanner", detail="%d %d %d" % (x, y, z))
    s.screenshot("spot")
    objs = walk(s, x, z, s.record)
    s.record("objects", detail="%d in the 2x2 cells" % len(objs))
    near = []
    for o in objs:
        ox, oy, oz = struct.unpack("<3i", s.ram(o, 12))
        yang = s.ram(o + 0xD, 1)[0]; mi = u16(s, o + 0xE)
        mdl = s.word(0x80115600 + 4 * mi)
        mdl = (mdl & 0x1FFFFFFF) | 0x80000000
        d = ((ox - x) ** 2 + (oz - z) ** 2) ** 0.5
        if d > 6000: continue
        if not (0x80010000 <= mdl < 0x80200000):
            near.append("obj %d,%d model %d ptr %08x BAD" % (ox, oz, mi, mdl)); continue
        coll = s.word(mdl + 0x20); rad = s16(s, mdl + 8)
        cnt = (u16(s, mdl + 0xA), u16(s, mdl + 0xC), u16(s, mdl + 0xE)); sf = u16(s, mdl); f2 = u16(s, mdl + 2)
        coll = (coll & 0x1FFFFFFF) | 0x80000000 if coll else 0
        nb = i32(s, coll) if 0x80010000 <= coll < 0x80200000 else -1
        boxes = []
        for k in range(max(0, min(nb, 8))):
            b = struct.unpack("<10h", s.ram(coll + 4 + 20 * k, 20))
            boxes.append("t%d p(%d,%d,%d) yang %d s7 %d s8 %d s9 %d" % (b[0], b[1], b[2], b[3], b[5], b[7], b[8], b[9]))
        near.append("obj (%d,%d,%d) d %d yang %d model %d rad %d counts %s shape %04x flags2 %04x coll %08x n %d %s" % (
            ox, oy, oz, d, yang, mi, rad, cnt, sf, f2, coll, nb, " | ".join(boxes)))
    near.sort(key=lambda t: int(t.split(" d ")[1].split()[0]) if " d " in t else 0)
    for t in near[:40]:
        s.record("near", detail=t[:400])
    s.check("alive", s.alive())

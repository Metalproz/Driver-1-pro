"""C362 / C363 showroom (Infrastructure #117 11.11.): every car model of a Driver 2 city side-on in front of Tanner, for the
per-model shadow (C362) and wheel (C363) crops and numbers. Take a Ride CITY (default chicago) with player choice CAR (0..3 =
the city's Driver 2 player cars), Tanner gets out (C204), then each AI resident model in MODELS (default 1,2,3,4,5: cop,
civilians, special slot) and the own car left behind (car 24, the player choice's model) are held one by one DIST (1300) ahead
of Tanner, turned 90 degrees (plugin test aid CHI_C363_SHOW: a parked Driver 1 car at x / z, yaw only, y by the physics),
optionally steered (STEER, car +0xF4), then shot after SETTLE s. Numbers per car (record 'car m<model>'): suspension
bytes (car +0x78), position y, its runtime cosmetics row wheels, corners + SHD -> the drawn shadow rect in the car frame,
its clean model's vertex box (physics frame = model x / z negated). With car_shadow.bin in the copy: the expected Driver 2
rect and the error (check with CHI_C362=1: <= 12). Shots m<model>.png (crop sheets: c362/sheet.py)."""
import math, os, struct, tempfile, time
from pathlib import Path

from runner.session import AI_REC, CARS, CAR_SIZE

os.environ.setdefault("CHI_C204", "1")
os.environ["CHI_C363_SHOW"] = os.environ.get("SHOWFILE") or str(Path(tempfile.gettempdir()) / ("c363_show_%d.txt" % os.getpid()))
SHOW = Path(os.environ["CHI_C363_SHOW"])
CITY = os.environ.get("CITY", "chicago")
CAR = int(os.environ.get("CAR", "0"))
MODELS = [int(v) for v in os.environ.get("MODELS", "1,2,3,4,5").split(",") if v.strip()]
DIST = int(os.environ.get("DIST", "900"))
SIDE = int(os.environ.get("SIDE", "-650"))   # sideways from Tanner (+ = his right): out of his way
SETTLE = float(os.environ.get("SETTLE", "1.5"))
STEER = os.environ.get("STEER")
CID = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}.get(CITY, -1)
COS = 0x800A0E20


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def tap(s, *b, hold=0.25, after=1.0, frames=3):
    bits = {"up": 0x1000, "triangle": 0x10, "cross": 0x40, "square": 0x80}
    want = sum(bits.get(x, 0) for x in b)
    s.hold(*b)
    t = time.time()
    while (s.word(0x8009705C) & want) != want and time.time() - t < 3.0:
        time.sleep(0.005)
    f0 = s.word(0x800970D8)
    while s.word(0x800970D8) < f0 + frames - 1 and time.time() - t < 3.0:
        time.sleep(0.005)
    s.release(); time.sleep(after)


def table(s, name):
    d = s.copy_dir / "mods" / "packages" / "driver.chicago" / "0.1.0" / "assets"
    for p in (d / {0: "", 1: "havana", 2: "vegas", 3: "rio"}.get(CID, "") / name, d / name):   # the city's own first
        if p.exists():
            return p.read_bytes()
    return None


def shd_table(s):
    b = table(s, "car_shadow.bin")
    if not b or b[:4] != b"CSH1":
        return {}
    return {(c, m): struct.unpack_from("<4h", b, 12 + 12 * (13 * c + m)) for c in range(4) for m in range(13)}


def pack_info(s):
    """(game, city id, model) of car-list entry CAR (assets/cars/index.bin row CAR - 1 -> its pack's INFO chunk)"""
    d = s.copy_dir / "mods" / "packages" / "driver.chicago" / "0.1.0" / "assets" / "cars"
    if CAR <= 0 or not (d / "index.bin").exists():
        return None
    idx = open(d / "index.bin", "rb").read()
    f = idx[8 + 84 * (CAR - 1): 8 + 84 * CAR][:32].split(b"\0")[0].decode()
    b = open(d / f, "rb").read()
    n, p = struct.unpack_from("<I", b, 8)[0], 12
    for _ in range(n):
        t, sz = b[p:p + 4], struct.unpack_from("<I", b, p + 4)[0]
        if t == b"INFO":
            return struct.unpack_from("<3i", b, p + 8)
        p += 8 + ((sz + 3) & ~3)
    return None


def cbx(s):
    b = table(s, "car_cbx.bin")
    out = {}
    if b:
        n = struct.unpack_from("<i", b, 8)[0]
        for k in range(n):
            r = struct.unpack_from("<7h", b, 12 + 14 * k)
            out[(r[0], r[1])] = r[2]
    return out


def measure(s, ci, model):
    raw = s.ram(CARS + CAR_SIZE * ci, CAR_SIZE)
    pos = struct.unpack_from("<3i", raw, 0x18)
    m = [s16(struct.unpack_from("<H", raw, 4 + 2 * k)[0]) / 4096.0 for k in range(9)]
    pts = [struct.unpack_from("<3i", raw, 0x88 + 0x10 * k) for k in range(4)]
    shd = [s.word(0x80093480 + 16 * ci + 4 * k) for k in range(4)]
    drawn = [(p[0] + s16(d & 0xFFFF), p[2] + s16(d >> 16)) for p, d in zip(pts, shd)]
    # car frame: world = pos + M . local (rows m0..2 / m6..8) or M^T: pick the one that maps Driver 1's table onto the corners
    q = [(185, 520), (-185, 520), (185, -520), (-185, -520)]
    def fwd(T, lx, lz):
        return (pos[0] + T[0] * lx + T[1] * lz, pos[2] + T[2] * lx + T[3] * lz)
    cands = {"M": (m[0], m[2], m[6], m[8]), "MT": (m[0], m[6], m[2], m[8])}
    best = None
    for nm, T in cands.items():
        for perm in ((0, 1, 2, 3), (0, 2, 1, 3), (1, 0, 3, 2), (2, 3, 0, 1), (3, 2, 1, 0), (1, 3, 0, 2), (2, 0, 3, 1), (3, 1, 2, 0)):
            err = sum(math.hypot(*(a - b for a, b in zip(fwd(T, *q[perm[k]]), (pts[k][0], pts[k][2])))) for k in range(4))
            if best is None or err < best[0]:
                best = (err, nm, T)
    _, nm, T = best
    det = T[0] * T[3] - T[1] * T[2]
    inv = (T[3] / det, -T[1] / det, -T[2] / det, T[0] / det)
    loc = [(inv[0] * (x - pos[0]) + inv[1] * (z - pos[2]), inv[2] * (x - pos[0]) + inv[3] * (z - pos[2])) for x, z in drawn]
    rect = (min(p[0] for p in loc), max(p[0] for p in loc), min(p[1] for p in loc), max(p[1] for p in loc))
    susp = list(raw[0x78:0x88:4])
    mdl = s.word(0x800A1AB0 + 4 * model)
    body = None
    if 0x80010000 <= mdl < 0x80200000:
        nv = struct.unpack_from("<H", s.ram(mdl + 12, 2))[0]
        vo = s.word(mdl + 0x10)
        if vo < 0x10000:                             # an offset inside the model (level layout)
            vo += mdl
        if 0 < nv <= 200 and 0x80010000 <= vo < 0x80200000:
            vv = s.ram(vo, 8 * nv)
            V = [struct.unpack_from("<3h", vv, 8 * k) for k in range(nv)]
            body = (min(-v[0] for v in V), max(-v[0] for v in V), min(-v[2] for v in V), max(-v[2] for v in V), max(v[1] for v in V))
    row = s.ram(COS + 100 * (0 if ci in (0, 24) else model), 100)
    wheels = [struct.unpack_from("<3h", row, 64 + 8 * k) for k in range(4)]
    return dict(pos=pos, frame=nm, corner_fit=round(best[0], 1), rect=tuple(round(v) for v in rect), susp=susp, body=body,
                wheels=wheels, up=round(m[4], 3))


def run(s):
    s.menu("take_a_ride/%s/car=%d" % (CITY, CAR))
    s.wait_world(what=CITY)
    time.sleep(2.0)
    tap(s, "up", "triangle")
    time.sleep(2.0)
    x0, y0, z0, h, _ = s.car(0)
    rec23 = s.ram(AI_REC + 0x50 * 23, 2)
    s.check("on foot (own car parked in record 23)", rec23[1] == 1, str(list(rec23)))
    fx, fz = math.sin(h), math.cos(h)
    sx, sz = int(x0 + DIST * fx + SIDE * fz), int(z0 + DIST * fz - SIDE * fx)
    dside = (int(round(h * 4096 / (2 * math.pi))) + 1024) & 4095
    park = []                                        # earlier cars: held far behind the camera
    tab, cm = shd_table(s), cbx(s)
    lines = {}
    def write():
        SHOW.write_text("".join("%d %d %d %d%s\n" % (c, a, b, d, (" %s" % st) if st is not None else "") for c, (a, b, d, st) in lines.items()))
    jobs = [(m, None) for m in MODELS] + [(0, 24)]
    for m, fixed in jobs:
        ci = fixed
        if ci is None:
            t = time.time()
            while time.time() - t < float(os.environ.get("WAIT", "25")):
                rec = s.ram(AI_REC, 0x50 * 23)
                cand = [i + 1 for i in range(23) if rec[0x50 * i + 1] in (1, 2, 3, 10) and rec[0x50 * i + 0x10] == m and (i + 1) not in lines]
                if cand:
                    ci = cand[0]; break
                time.sleep(0.5)
        if ci is None:
            s.record("model %d" % m, ok=False, detail="no car of this model within %s s" % os.environ.get("WAIT", "25"))
            continue
        for c in list(lines):                         # move the previous show car out of the picture
            if lines[c][0] == sx and lines[c][1] == sz:
                k = len(park); park.append(c)
                lines[c] = (int(x0 - 6000 * fx + (k - 3) * 1500 * fz), int(z0 - 6000 * fz - (k - 3) * 1500 * fx), dside, None)
        lines[ci] = (sx, sz, dside, int(STEER) if STEER else None)
        write()
        time.sleep(SETTLE)
        model = m if fixed is None else 0
        meas = measure(s, ci, model if model else 0)
        cid = CID
        d2m = cm.get((1, s.word(0x8009683C) & 3)) if model == 0 else cm.get((0, model))
        if model == 0 and CAR > 0:                   # a car-list pack: its INFO (game, city, model)
            inf = pack_info(s)
            if inf and inf[0] == 2:
                cid, d2m = inf[1], inf[2]
            else:
                d2m = None
        exp = tab.get((cid, d2m)) if d2m is not None else None
        err = max(abs(a - b) for a, b in zip(meas["rect"], exp)) if exp else None
        if model == 5:                               # the loaded special (swapped per area): the closest of the city's models
            best = min(((max(abs(a - b) for a, b in zip(meas["rect"], r)), mm) for (cc, mm), r in tab.items()
                        if cc == CID and mm >= 4 and r[1] > r[0]), default=None)
            if best and (err is None or best[0] < err):
                err, d2m = best; exp = tab[(CID, d2m)]
        s.screenshot("m%d" % model)
        s.record("car m%d" % model, detail="car %d d2 model %s: shadow rect %s expected %s err %s | body %s | susp %s y %d up %.3f | wheels %s | frame %s fit %.0f"
                 % (ci, d2m, meas["rect"], exp, err, meas["body"], meas["susp"], meas["pos"][1], meas["up"], meas["wheels"], meas["frame"], meas["corner_fit"]),
                 model=model, d2=d2m, rect=meas["rect"], expected=exp, err=err, body=meas["body"], susp=meas["susp"])
        if os.environ.get("CHI_C362", "1") != "0" and exp:
            s.check("m%d (d2 %s) shadow = Driver 2's quad (<= 12)" % (model, d2m), err is not None and err <= 12, "err %s" % err)
    SHOW.unlink(missing_ok=True)
    s.check("alive", s.alive())

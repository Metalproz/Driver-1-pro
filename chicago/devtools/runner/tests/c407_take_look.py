"""C407 (Infrastructure #137, user probe 50 snapshots 20261114-001957 / 002019 / 002038 / 002115 / 002226 / 002235 / 002337):
'entering a traffic ambulance, it glitches; other cars too; weird colours once I get in; the shadow does not match the car'.
Take a Ride CITY (default vegas); get out; per model in MODELS (default '5,3,2'; 5 = the city's special, e.g. the Vegas
ambulance) the nearest traffic car of that model (else a civilian turned into it by the C245 test aid, with fresh dent
vertices) is set down at Tanner's door; shots 'a_before' (beside Tanner, as in traffic), 'b_in' (chase view 2.5 s after
getting in), 'b2_stale' (after the stale-pointer injection), 'c_hit' (after driving HIT_S s into whatever comes), then out.
Checks per model: got in; the model slot still holds the car Tanner got into (clean model fingerprint before = in = hit:
C407 (a), the special spool must not swap under car 0); dent vertices inside model m's clean..damaged box; group m's vertex
pointer (+0x38) at a car of model m, also 20 frames after pointing it at another model's car (C407 (b), STALE=0 skips);
shadow quad (car corners + SHD, C362) / body extents of the taken car = the same model's in traffic (within 10 %).
CRUISE_S: optional long drive with a shot every 8 s. Visual verdict = sheet.png (one row per model).
Package = probe env (PROBE, default 'd2 cities 50') + run_env; shell CHI_* win."""
import importlib.util, math, os, struct, time
from pathlib import Path
from runner import session as _session

HERE = Path(__file__).resolve().parent
_spec = importlib.util.spec_from_file_location("c245_door_mod", str(HERE / "c245_door.py"))
os.environ.setdefault("PROBE", "d2 cities 50")
D = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(D)

ENV = dict(D.ENV)
SESSION = dict(D.SESSION, env=ENV)
CITY = os.environ.get("CITY", "vegas")
MODELS = [int(v) for v in os.environ.get("MODELS", "5,3,2").split(",")]
CAR0, CSZ = 0x8009B0A4, 0x18C
GRP = 0x800A1078
HITS = float(os.environ.get("HIT_S", "4"))


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def verts(s, mdl):
    n = struct.unpack("<H", s.ram(mdl + 0xC, 2))[0]
    vp = s.word(mdl + 0x10)
    raw = s.ram(vp, 8 * n) if 0 < n <= 256 else b""
    return n, [struct.unpack_from("<4h", raw, 8 * i) for i in range(len(raw) // 8)]


def mesh(s, k, m):
    """car k drawn as model m: dent vertices vs clean / damaged (outside the clean..damaged box by > 64 = spike)"""
    cl, dm = s.word(0x800A1AB0 + 4 * m), s.word(0x800A11E0 + 4 * m)   # clean[m], damage[m] (DentCar 0x8003E730 / 34)
    n, c = verts(s, cl)
    n2, d = verts(s, dm)
    raw = s.ram(0x800B09BC + 0x400 * k, 8 * min(n, 128))
    b = [struct.unpack_from("<4h", raw, 8 * i) for i in range(min(n, 128))]
    bad = 0; worst = 0
    for i in range(len(b)):
        lo = [min(c[i][j], d[i][j] if i < len(d) else c[i][j]) for j in range(3)]
        hi = [max(c[i][j], d[i][j] if i < len(d) else c[i][j]) for j in range(3)]
        e = max(max(lo[j] - b[i][j], b[i][j] - hi[j], 0) for j in range(3))
        worst = max(worst, e); bad += e > 64
    return dict(n=n, nd=n2, bad=bad, worst=worst, over128=n > 128)


def pick_model(s, m, used):
    """the nearest live traffic car that already IS model m (its own dent vertices), else the nearest civilian"""
    me = D.car(s, 0); best = None
    for i in range(22):
        r = D.rec(s, i)
        if not r["st"] or r["id"] != i or i + 1 in used or r["slot"] or r["st"] not in (1, 2, 3, 10) or r["model"] != m:
            continue
        c = D.car(s, i + 1)
        d = math.hypot(c["x"] - me["x"], c["z"] - me["z"])
        if best is None or d < best[0]:
            best = (d, i)
    return (best[1], True) if best else (D.pick(s, "civ", used), False)


def fresh_dents(s, k, m):
    """a car the aid turned into model m keeps the old model's dent vertices: Driver 1's spawn state = model m's clean
    vertices, w 0 (REDRIVER2 denting.c CreateDentableCar), written byte-wise through the debug server"""
    n, c = verts(s, s.word(0x800A1AB0 + 4 * m))
    raw = b"".join(struct.pack("<4h", v[0], v[1], v[2], 0) for v in c[:128])
    for j, b in enumerate(raw):
        s.d.cmd("write_ram", addr="0x%08X" % (0x800B09BC + 0x400 * k + j), val=b)
    s.record("aid: car %d dent vertices = model %d clean (%d)" % (k, m, len(c)))


def shd(s, k=0):
    return [s.word(0x80093480 + 16 * k + 4 * j) for j in range(4)]


def fingerprint(s, m):
    """model slot m's clean model as loaded now (vertex count + vertices): a swap of the slot changes it"""
    n, c = verts(s, s.word(0x800A1AB0 + 4 * m))
    return n, hash(tuple(c))


def vptr(s, m):
    """group m's vertex pointer (+0x38) between draws -> (car, its model): Driver 1 leaves the last drawn car of model m there"""
    v = s.word(GRP + 0x3C * m + 0x38) & 0x1FFFFF
    k = (v - 0xB09BC) // 0x400
    return (k, D.car(s, k)["model"]) if 0 <= k < 25 and (v - 0xB09BC) % 0x400 == 0 else (-1, -1)


def stale_inject(s, m):
    """C407 (b): point group m's vertex pointer at a live traffic car of ANOTHER model (what the user's dumps showed: group 5
    -> a sedan's vertices, group 3 -> a model 4's) and let 20 frames pass; Driver 1 re-points it at every DrawCar"""
    for i in range(22):
        r = D.rec(s, i)
        if r["st"] and r["id"] == i and r["model"] not in (m, 0):
            s.poke32(GRP + 0x3C * m + 0x38, 0x800B09BC + 0x400 * (i + 1))
            D.frames(s, 20)
            return i + 1, r["model"]
    return None, None


def shadow_vs_body(s, k, m):
    """car k's shadow quad (Driver 1's corner points car +0x88 / 98 / A8 / B8 + SHD[k], C362) vs model m's clean body
    extents: (shadow long side / body length, shadow short side / body width)"""
    raw = s.ram(CAR0 + CSZ * k + 0x88, 0x40)
    d = shd(s, k)
    pts = []
    for j in range(4):
        x, _, z = struct.unpack_from("<3i", raw, 16 * j)
        pts.append((x + s16(d[j] & 0xFFFF), z + s16(d[j] >> 16)))
    l1 = math.hypot(pts[0][0] - pts[1][0], pts[0][1] - pts[1][1])
    l2 = math.hypot(pts[0][0] - pts[2][0], pts[0][1] - pts[2][1])
    n, c = verts(s, s.word(0x800A1AB0 + 4 * m))
    if not c:
        return None
    bx = max(v[0] for v in c) - min(v[0] for v in c); bz = max(v[2] for v in c) - min(v[2] for v in c)
    return round(max(l1, l2) / max(1, bz), 3), round(min(l1, l2) / max(1, bx), 3), int(max(l1, l2)), int(min(l1, l2)), bz, bx


def run(s):
    pre = os.environ.get("PRE", "")                      # C418 (#142): a Driver 1 city first (PRE=miami), drive PRE_S s, quit to the menu
    if pre:
        _cs = importlib.util.spec_from_file_location("city_switch_c418", str(HERE / "city_switch.py"))
        CS = importlib.util.module_from_spec(_cs); _cs.loader.exec_module(CS)
        s.menu("take_a_ride/%s" % pre)
        s.wait_for(s.in_level, 120, "in level (%s)" % pre)
        s.drive(float(os.environ.get("PRE_S", "20")))
        s.screenshot("pre_%s" % pre)
        CS.quit_to_menu(s)
        s.wait_for(s.in_frontend, 60, "back in the menu after %s" % pre)
        time.sleep(2)
        CS.menu_again(s, pre, CITY)
    else:
        s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(1.0)
    sb = shadow_vs_body(s, 0, 0)                         # the own car (car select / pack) before getting out
    s.record("own car: shadow/body (len, width, shadow, body) %s" % (sb,))
    if sb:
        s.check("own car: shadow within 0.75..1.25 of the body", 0.75 <= sb[0] <= 1.25 and 0.75 <= sb[1] <= 1.25, str(sb))
    s.screenshot("m0_a_own")
    s.check("got out", D.get_out(s))
    blk = D.block_addr(s); size = D.block_size(s)
    s.record("block", detail="%s size %s" % (hex(blk or 0), size))
    used = set()
    for m in MODELS:
        i, natural = pick_model(s, m, used)
        if i is None:
            s.record("model %d: no traffic car" % m, ok=False); continue
        k = i + 1
        t = blk + size - 24
        for n, v in ((1, 0), (2, m), (3, -1), (4, -1), (0, k), (5, 400)):
            s.poke32(t + 4 * n, v & 0xFFFFFFFF)
        D.frames(s, 8)
        mk = D.car(s, k)["model"]
        s.record("m%d: car %d %s" % (m, k, "natural traffic car of this model" if natural else "turned into the model (aid)"))
        if not natural and mk == m:
            fresh_dents(s, k, m)                         # slow (byte-wise): re-arm the aid so the car is at the door again
            for n, v in ((1, 0), (2, m), (3, -1), (4, -1), (0, k), (5, 120)):
                s.poke32(t + 4 * n, v & 0xFFFFFFFF)
            D.frames(s, 8)
        fp0 = fingerprint(s, mk)
        ms = mesh(s, k, mk)
        sb0 = shadow_vs_body(s, k, mk)
        s.record("m%d traffic car %d model %d: mesh %s, shadow/body (len, width, shadow, body) %s" % (m, k, mk, ms, sb0))
        time.sleep(0.4)
        s.screenshot("m%d_a_before" % m)
        D.tap(s, "triangle", after=0.1); D.frames(s, 6); time.sleep(2.2)
        got = not D.on_foot(s)
        m0 = D.car(s, 0)["model"]
        s.check("m%d got in (car 0 model %d)" % (m, m0), got and m0 == mk)
        if not got:
            continue
        used.add(k)
        s.hold("cross"); time.sleep(0.6); s.release()
        D.frames(s, 75)                                  # > the special spool's 2 s 'unused' wait (60 game frames)
        s.screenshot("m%d_b_in" % m)
        ms = mesh(s, 0, m0)
        sb1 = shadow_vs_body(s, 0, m0)
        s.check("m%d in: the model slot still holds the car Tanner got into (no swap under car 0)" % m, fingerprint(s, m0) == fp0)
        s.check("m%d in: dent vertices inside the model's clean..damaged box" % m, ms["bad"] == 0 and not ms["over128"], str(ms))
        k1, m1 = vptr(s, m0)
        s.check("m%d in: group %d's vertex pointer at a car of model %d (car %d, model %d)" % (m, m0, m0, k1, m1), m1 == m0)
        if os.environ.get("STALE", "1") == "1":
            j, mj = stale_inject(s, m0)
            if j:
                time.sleep(0.5)
                s.screenshot("m%d_b2_stale" % m)
                k1, m1 = vptr(s, m0)
                s.check("m%d stale pointer (car %d, model %d) replaced by a model-%d car's (car %d, model %d)" % (m, j, mj, m0, k1, m1),
                        m1 == m0)
        s.record("m%d in: shadow/body %s, SHD %s" % (m, sb1, " ".join("%08X" % v for v in shd(s))))
        if sb0 and sb1:
            s.check("m%d in: shadow = the same model's in traffic (within 10 %%)" % m,
                    abs(sb1[0] - sb0[0]) <= 0.1 * sb0[0] and abs(sb1[1] - sb0[1]) <= 0.1 * sb0[1], "traffic %s taken %s" % (sb0, sb1))
        cruise = float(os.environ.get("CRUISE_S", "0"))
        t_end = time.time() + cruise; nshot = 0
        while time.time() < t_end:
            s.drive(min(8.0, t_end - time.time()))
            nshot += 1; s.screenshot("m%d_cruise%02d" % (m, nshot))
            s.record("m%d cruise: area %d, slot unchanged %s" % (m, s.word(0x800972C0) & 0xFF, fingerprint(s, m0) == fp0))
        s.drive(HITS)
        time.sleep(0.6)
        s.screenshot("m%d_c_hit" % m)
        ms = mesh(s, 0, m0)
        s.record("m%d hit: mesh %s" % (m, ms))
        s.check("m%d hit: the model slot still holds the car" % m, fingerprint(s, m0) == fp0)
        s.check("m%d hit: dent vertices inside the model's clean..damaged box" % m, ms["bad"] == 0 and not ms["over128"], str(ms))
        s.hold("square"); time.sleep(0.8); s.release(); time.sleep(1.5)   # stop (getting out needs D2's speed window)
        out = D.get_out(s)                               # harness step (a wall at the door can refuse it), not a C407 check
        s.record("m%d out again: %s" % (m, "yes" if out else "NO (stuck at a wall?): the remaining models are skipped"))
        if not out:
            break
        time.sleep(0.5)
    _sheet(s)


def _sheet(s):
    try:
        from PIL import Image, ImageDraw
        shots = sorted(p for p in s.dir.glob("m*_*.png") if "cruise" not in p.name)
        if not shots:
            return
        rows = {}
        for p in shots:
            rows.setdefault(p.name.split("_")[0], []).append(p)
        W, H = 400, 300
        im = Image.new("RGB", (W * 4, H * len(rows)), "black")
        dr = ImageDraw.Draw(im)
        for r, (m, ps) in enumerate(sorted(rows.items())):
            for c, p in enumerate(ps[:4]):
                im.paste(Image.open(p).convert("RGB").resize((W, H)), (c * W, r * H))
                dr.text((c * W + 6, r * H + 4), "%s %s %s" % (CITY, m, p.stem.split("_", 2)[2]), fill="yellow")
        im.save(s.dir / "sheet.png")
        s.record("sheet", detail=str(s.dir / "sheet.png"))
    except Exception as e:
        s.record("sheet", ok=False, detail=str(e))

"""C245 / C248 (Infrastructure #63 08.11., user review of probe 44): getting into cars only at the driver door (C245) and
the enter rule 'only patrol / pursuit / roadblock police are locked' (C248). Package = probe env + run_env.
Take a Ride CITY; get out; then per case a traffic car is set down beside Tanner (car poked to rest, heading = Tanner's
street), Tanner is placed in CAR SPACE (dx sideways, dz along the heading, front = +dz; Driver 2 FindPointOfCollision
frame) and TRIANGLE is pressed; checks whether he got in (car 0 = that model) or stayed on foot. After a successful
entry he gets out again (UP + TRIANGLE) and the next case runs.
CASES (env, comma list) of kind:spot with kind = civ (nearest civilian), spc (a civilian turned into the special model 5:
bus / ambulance / fire truck), cop (the patrol cop: model 1 + cop slot), pcop (a civilian turned into a parked
police-model car: model 1, state 1, no slot) and spot = door (middle of the door window, left side), rdoor (right side),
mid (middle of the body side), front (ahead of the bonnet), rear (behind the boot).
Expected: door / rdoor enterable (not cop), mid / front / rear not when CHI_C245=1 (long cars only: 'mid' of a short car
lies in its door window), cop never, pcop enterable with CHI_C248=1."""
import math, os, struct, time
from runner import session as _session

os.environ.setdefault("CHI_C204_LOG", "1")
ENV = _session.probe_env()
ENV.setdefault("CHI_C204", "1")
ENV["CHI_C245_TEST"] = "1"
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "vegas")
CASES = os.environ.get("CASES", "spc:door,spc:mid,spc:front,civ:door,civ:rdoor,civ:front,cop:door,pcop:door").split(",")
C245 = ENV.get("CHI_C245", "1") != "0"
C248 = ENV.get("CHI_C248", "1") != "0"
FC, CAR0, CSZ, REC = 0x800970D8, 0x8009B0A4, 0x18C, 0x80098950
W_JOIN, J_FOOT = 0x80023244, 0x08008C9E
CBXT, SPBX, SPBZ = 0x80093770, 0x800933AC, 0x800933B0
DOORS = {(124, 277): (-61, 159), (138, 307): (-71, 173), (162, 451): (184, 464), (180, 501): (232, 512),
         (263, 891): (525, 805), (292, 989): (611, 891), (238, 920): (523, 803), (264, 1021): (608, 888),
         (261, 1059): (641, 921), (290, 1175): (739, 1019), (191, 467): (-10, 310)}
D2 = CITY in ("chicago", "havana", "vegas", "rio")


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 30:
        time.sleep(0.005)


def log_text(s):
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    return open(logs[-1], errors="replace").read() if logs else ""


def block_addr(s):
    for _ in range(40):
        ls = [l for l in log_text(s).splitlines() if "C204 block at" in l]
        if ls:
            return int(ls[-1].split("C204 block at ")[1].split()[0], 16)
        time.sleep(0.25)
    return None


def car(s, i):
    raw = s.ram(CAR0 + i * CSZ, 0x110)
    x, y, z = struct.unpack_from("<3i", raw, 0x18)
    return dict(x=x, y=y, z=z, h=struct.unpack_from("<i", raw, 0xF8)[0] & 4095, model=raw[2])


def rec(s, i):
    r = s.ram(REC + 0x50 * i, 0x14)
    return dict(st=r[1], slot=r[5], model=r[0x10] & 7, id=r[0])


def box(s, m):
    """the box the plugin uses for a traffic model (model_box / chi_c210_car_box)"""
    w = l = 0
    if D2 and 1 <= m <= 4:
        v = s.word(CBXT + 8 * m)
        w, l = s16(v & 0xFFFF), s16(v >> 16)
    elif D2 and m == 5:
        w, l = s16(s.word(SPBX) & 0xFFFF), s16(s.word(SPBZ) & 0xFFFF)
    w = w if 40 < w < 600 else 186
    l = l if 100 < l < 2000 else 520
    return w, l


def window(w, l):
    for (bw, bl), v in DOORS.items():
        if bw == w and bl == l:
            return v
    return (l - 634, l - 264)


def on_foot(s):
    return s.word(W_JOIN) == J_FOOT


def tap(s, *b, after=1.6):
    s.hold(*b); frames(s, 3); s.release(); time.sleep(after)


def get_out(s):
    for _ in range(4):
        tap(s, "up", "triangle", after=1.2)
        if on_foot(s):
            return True
    return False


def tanner(s, blk):
    raw = s.ram(blk + 60, 16)
    x, y, z = struct.unpack_from("<3i", raw, 0)
    return x, y, z, struct.unpack_from("<h", raw, 12)[0]


def set_car(s, k, x, z, h):
    """car k at rest at (x, z) heading h (place_car's words: position + <<4 copies, map pos, heading, matrix, velocities)"""
    a = CAR0 + k * CSZ
    y = s.word(a + 0x1C)
    hr = h * math.pi / 2048
    sn, cs = int(round(math.sin(hr) * 4096)), int(round(math.cos(hr) * 4096))
    hs, hc = int(round(math.sin(hr / 2) * 4096)), int(round(math.cos(hr / 2) * 4096))
    for kk, v in enumerate((x, y, z)):
        s.poke32(a + 0x18 + 4 * kk, v & 0xFFFFFFFF); s.poke32(a + 0x24 + 4 * kk, (v << 4) & 0xFFFFFFFF)
    s.poke32(a + 0xC8, x & 0xFFFFFFFF); s.poke32(a + 0xD0, z & 0xFFFFFFFF); s.poke32(a + 0xF8, h)
    m = [cs, 0, sn, 0, 4096, 0, -sn, 0, cs]
    for kk in range(0, 9, 2):
        lo, hi = m[kk] & 0xFFFF, (m[kk + 1] & 0xFFFF) if kk + 1 < 9 else (s.word(a + 4 + 2 * kk) >> 16)
        s.poke32(a + 4 + 2 * kk, lo | (hi << 16))
    s.poke32(a + 0x30, 0); s.poke32(a + 0x34, hs & 0xFFFFFFFF); s.poke32(a + 0x38, 0); s.poke32(a + 0x3C, hc & 0xFFFFFFFF)
    for off in list(range(0x40, 0x58, 4)) + [0xD8, 0xDC, 0xE0, 0xF0, 0xF4, 0x104, 0x108]:
        s.poke32(a + off, 0)


def pick(s, kind, used):
    me = car(s, 0); best = None
    for i in range(22):
        r = rec(s, i)
        if not r["st"] or r["id"] != i or i + 1 in used:
            continue
        cop = r["model"] == 1 and r["slot"] != 0
        if kind == "cop" and not cop:
            continue
        if kind != "cop" and (cop or r["st"] == 4 or r["slot"] or not 2 <= r["model"] <= (4 if kind == "civ" else 5)
                              or r["st"] not in (1, 2, 3, 10)):
            continue
        c = car(s, i + 1)
        d = math.hypot(c["x"] - me["x"], c["z"] - me["z"])
        if best is None or d < best[0]:
            best = (d, i)
    return best[1] if best else None


def block_size(s):
    for l in reversed(log_text(s).splitlines()):
        if "C204 block at" in l and "(" in l:
            return int(l.split("(")[1].split()[0])
    return None


SPOTS = {"door": 0, "rdoor": 1, "mid": 2, "front": 3, "rear": 4}


def run_case(s, blk, size, kind, spot, used):
    i = pick(s, kind, used)
    if i is None:
        s.record("%s:%s: no such car" % (kind, spot), ok=False); return
    k = i + 1
    model, state, slot = {"spc": (5, -1, -1), "pcop": (1, 1, 0)}.get(kind, (-1, -1, -1))
    t = blk + size - 24
    for n, v in ((1, SPOTS[spot]), (2, model), (3, state), (4, slot), (0, k), (5, 10)):
        s.poke32(t + 4 * n, v & 0xFFFFFFFF)
    frames(s, 3)
    m = car(s, k)["model"]
    tap(s, "triangle", after=0.1)
    frames(s, 6)
    time.sleep(1.6)
    got = not on_foot(s)
    m0 = car(s, 0)["model"]
    want = spot in ("door", "rdoor") and kind != "cop" and (kind != "pcop" or C248)
    if not C245:
        want = None if spot in ("door", "rdoor", "mid") and kind == "spc" else (
            spot in ("door", "rdoor", "mid") and kind != "cop" and (kind != "pcop" or C248))
    lines = [l.split("driver.personal: ")[1] for l in log_text(s).splitlines() if "C245 f" in l][-2:]
    s.record("%s:%s car %d model %d -> %s (car 0 model %d)" % (kind, spot, k, m, "IN" if got else "on foot", m0),
             detail=" | ".join(lines))
    if want is not None:
        s.check("%s:%s model %d %s" % (kind, spot, m, "enterable" if want else "refused"), got == want,
                "got in" if got else "stayed on foot")
    if got:
        used.add(k)
        time.sleep(0.5)
        ok = get_out(s)
        s.check("%s:%s out again" % (kind, spot), ok or kind == "pcop", "a police-model car has felony max (C204 m): stuck like Driver 2" if kind == "pcop" else "")


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(1.0)
    s.check("got out", get_out(s))
    blk = block_addr(s)
    s.record("block", detail=hex(blk or 0))
    s.record("switches", detail="CHI_C245=%s CHI_C248=%s TAKE=%s" % (ENV.get("CHI_C245"), ENV.get("CHI_C248"), ENV.get("CHI_C204_TAKE")))
    size = block_size(s)
    s.record("block size", detail=str(size))
    used = set()
    for c in CASES:
        kind, spot = c.split(":")
        run_case(s, blk, size, kind, spot, used)
    s.screenshot("end")

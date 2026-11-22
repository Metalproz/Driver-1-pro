"""C347 (Infrastructure #113 11.11., user probe 48): Tanner's exit side like Driver 2. Driver 2 (pedest.c
ActivatePlayerPedestrian): the door side first, point P0 = car - (colBox.vx + 90) x (cos d, -sin d), P1 = the mirror;
QuickBuildingCollisionCheck(P, 10, 10, 10) (a 10 x 10 box vs every collision box grown by 100, |y + box y| < ysize / 2,
model sphere + 10) or TannerCarCollisionCheck(P, quick) (a 60 x 60 box vs every car's colBox) blocks a side; door side
blocked -> the other side; both -> no exit. Ours x 1.32 (119 / 13 / 132 / 79).
Take a Ride CITY (probe env, PROBE default 'd2 cities 49'), the C322 spots of a D2 city (NAMES=a,b subset; NSPOTS) or the
start of a Driver 1 city. Per spot the C347 test aid (CHI_C347_TEST=<file>) lists the scenery collision boxes within 2500;
for the WALLS nearest long boxes (one side >= 600, height >= 300) the car is posed parallel to the box on the spot's side,
GAP from its face (hugging), once with the wall on the door side (wall0) and once on the other side (wall1); 'both' = wall0
+ a parked traffic car set down on the other side; 'car0' / 'car1' = only a parked car beside it; 'none' = the spot.
UP + TRIANGLE at rest -> the C204 / C347 log. Expected = Driver 2's rule evaluated here (Python, from REDRIVER2) on the
listed boxes at the car's real pose (no sphere test: a box the game's sphere test drops shows as a mismatch with the C347
log's diagnosis 'beyond its model's sphere'). Screenshots per case."""
import importlib.util, math, os, struct, time
from pathlib import Path

_spec = importlib.util.spec_from_file_location("c348_mod", str(Path(__file__).with_name("c348_tanner.py")))
H = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(H)
SESSION = H.SESSION
AIDFILE = Path(os.environ.get("TEMP", ".")) / ("c347_aid_%d.txt" % os.getpid())
SESSION["env"]["CHI_C347_TEST"] = str(AIDFILE)
CITY, SPOTS = H.CITY, H.SPOTS[:int(os.environ.get("NSPOTS", "99"))]
CASES = os.environ.get("CASES", "none,wall0,wall1,both,car0,car1").split(",")
GAP = int(os.environ.get("GAP", "25"))                        # car side face -> wall face
CGAP = int(os.environ.get("CGAP", "60"))                      # car side face -> the parked car's face
WALLS = int(os.environ.get("WALLS", "2"))
if "own" not in CASES:                                        # back in = the C204 aid brings the own car to Tanner (a walk
    SESSION["env"]["CHI_C204_TEST_BRING"] = "0" * 400         # off the door window made TRIANGLE miss); the own case needs
                                                              # real presses (run it alone: CASES=none,own)
FC, CAR0, CSZ, REC = H.FC, H.CAR0, H.CSZ, 0x80098950
W_JOIN, J_FOOT = H.W_JOIN, H.J_FOOT
FELONY, PURSUIT = 0x80097708, 0x8009770C
HW = 186                                                      # player car half width (C204 CAR_HALF_W)


def side_vec(d, side):
    a = 2 * math.pi * d / 4096.0
    u = (-math.cos(a), math.sin(a))                           # Driver 2's side 0 (door side) offset direction
    return u if side == 0 else (-u[0], -u[1])


def carpos(s, i=0):
    raw = s.ram(CAR0 + i * CSZ, 0x100)
    x, y, z = struct.unpack_from("<3i", raw, 0x18)
    return x, y, z, struct.unpack_from("<i", raw, 0xF8)[0] & 4095


def _poke(s, a, v):
    for k, b in enumerate(struct.pack("<I", v & 0xFFFFFFFF)):
        s.d.cmd("write_ram", addr="0x%08X" % (a + k), val=b)


def hold_at(s, x, y, z, d, secs=0.4):
    s._write_pose(int(x), int(y), int(z), d * 2 * math.pi / 4096.0)
    time.sleep(secs)
    H.zero_vel(s)
    s._release_pose()


def boxes_near(s, x, z):
    n0 = len(H.log_lines(s))
    AIDFILE.write_text("%d %d" % (x, z))
    t, new = time.time(), []
    while time.time() - t < 5:
        new = H.log_lines(s)[n0:]
        if any("C347 wall boxes listed" in l for l in new):
            break
        time.sleep(0.1)
    out = []
    for l in new:
        if "C347 wall box " in l:
            f = l.split("C347 wall box ")[1].split()
            out.append(dict(x=int(f[0]), y=int(f[1]), z=int(f[2]), th=int(f[4]), xs=int(f[6]), zs=int(f[8]), h=int(f[10]),
                            face=int(f[12])))
    return out


# ---- the oracle: Driver 2's QuickBuildingCollisionCheck on a listed box (bcollided2d = SAT of two rectangles) ----------
def rect(cx, cz, th, l0, l1):
    a = 2 * math.pi * (th & 4095) / 4096.0
    return (cx, cz, (math.sin(a), math.cos(a)), (math.cos(a), -math.sin(a)), l0, l1)


def overlap(r1, r2):
    for r in (r1, r2):
        for ax in (r[2], r[3]):
            def proj(q):
                c = q[0] * ax[0] + q[1] * ax[1]
                e = q[4] * abs(q[2][0] * ax[0] + q[2][1] * ax[1]) + q[5] * abs(q[3][0] * ax[0] + q[3][1] * ax[1])
                return c - e, c + e
            a0, a1 = proj(r1); b0, b1 = proj(r2)
            if a1 < b0 or b1 < a0:
                return False
    return True


def oracle_blocked(px, pz, cy, d, boxes):
    q = rect(px, pz, (d - 2048) & 4095, 13, 13)
    for b in boxes:
        if abs(cy + b["y"]) >= b["h"] / 2:
            continue
        if overlap(q, rect(b["x"], b["z"], b["th"], b["xs"] + 132, b["zs"] + 132)):
            return True
    return False


def wall_poses(b, sx, sz):
    """{side: (x, z, dir)}: the car parallel to box b's long face toward (sx, sz), wall on that side"""
    a = 2 * math.pi * (b["th"] & 4095) / 4096.0
    ax0, ax1 = (math.sin(a), math.cos(a)), (math.cos(a), -math.sin(a))
    if b["xs"] >= b["zs"]:                                    # long along axis 0: the face normal = axis 1
        n, half, d = ax1, b["zs"], b["th"] & 4095
    else:
        n, half, d = ax0, b["xs"], (b["th"] + 1024) & 4095
    sgn = 1 if (sx - b["x"]) * n[0] + (sz - b["z"]) * n[1] >= 0 else -1
    cx, cz = b["x"] + sgn * n[0] * (half + GAP + HW), b["z"] + sgn * n[1] * (half + GAP + HW)
    out = {}
    for dd in (d, (d + 2048) & 4095):
        u0 = side_vec(dd, 0)
        side = 0 if (u0[0] * -sgn * n[0] + u0[1] * -sgn * n[1]) > 0 else 1   # the wall lies at -sgn n
        out[side] = (cx, cz, dd)
    return out


def live_traffic(s, near, maxd=40000):
    out = []
    for r in range(20):
        rec = s.ram(REC + 0x50 * r, 4)
        if rec[1] and 0 < rec[0] + 1 < 23:
            k = rec[0] + 1
            if s.ram(CAR0 + k * CSZ + 2, 1)[0] & 7 == 1:      # the police model: no felony
                continue
            p = carpos(s, k)
            out.append((math.hypot(p[0] - near[0], p[2] - near[2]), (k, r)))
    return [k for dd, k in sorted(out) if dd < maxd]


def bring(s, kr, pose, side, gap):
    """traffic car k parked parallel beside the player car on 'side', box gap 'gap' (own half sizes from the C150 table),
    held there by the C347 test aid ('car k x z dir frames'); returns its centre / heading / half sizes for the oracle"""
    k, r = kr
    x, y, z, d = pose
    u = side_vec(d, side)
    m = s.ram(CAR0 + k * CSZ + 2, 1)[0] & 7
    ow, ol = struct.unpack("<2h", s.ram(0x80093770 + 8 * m, 4)) if 1 <= m <= 4 else (HW, 520)
    ow = ow if 40 < ow < 600 else HW
    ol = ol if 100 < ol < 2000 else 520
    dist = HW + ow + gap
    nx, nz = int(x + u[0] * dist), int(z + u[1] * dist)
    n0 = len(H.log_lines(s))
    AIDFILE.write_text("car %d %d %d %d 240" % (k, nx, nz, d))
    t = time.time()
    while time.time() - t < 5 and not any("C347 holding car" in l for l in H.log_lines(s)[n0:]):
        time.sleep(0.1)
    H.frames(s, 6)
    q = carpos(s, k)
    s.record("bring", detail="car %d model %d (half %d x %d) held at %d %d, now %s" % (k, m, ow, ol, nx, nz, q))
    return dict(k=k, x=q[0], z=q[2], d=q[3], w=ow, l=ol)


def exit_try(s, pose, what, boxes, before=None):
    x, y, z, d = pose
    hold_at(s, x, y, z, d, 0.6)
    H.frames(s, 30)
    for _ in range(3):
        _poke(s, FELONY, 0); _poke(s, PURSUIT, 0); H.frames(s, 2)
    p = carpos(s)
    if math.hypot(p[0] - x, p[2] - z) > 150 or ((p[3] - d + 2048) % 4096 - 2048) not in range(-40, 41):
        s.record("pose " + what, ok=True, detail="the car did not stay (now %s, wanted %d %d %d): case skipped" % (p, x, z, d))
        return None
    car = before() if before else None
    if before:
        H.frames(s, 3)
        _poke(s, FELONY, 0); _poke(s, PURSUIT, 0)
    boxes = boxes_near(s, p[0], p[2]) or boxes               # the boxes around the real pose (not only the spot's)
    cars = []                                                 # every live car (records + the parked own car 24): its box
    for r_ in range(20):
        rec = s.ram(REC + 0x50 * r_, 4)
        if rec[1] and 0 < rec[0] + 1 < 23:
            k_ = rec[0] + 1
            q = carpos(s, k_)
            if abs(q[1] - p[1]) < 660 and math.hypot(q[0] - p[0], q[2] - p[2]) < 3000:
                m_ = s.ram(CAR0 + k_ * CSZ + 2, 1)[0] & 7
                w_, l_ = struct.unpack("<2h", s.ram(0x80093770 + 8 * m_, 4)) if 1 <= m_ <= 4 else (HW, 520)
                cars.append(rect(q[0], q[2], q[3], l_ if 100 < l_ < 2000 else 520, w_ if 40 < w_ < 600 else HW))
    if s.ram(REC + 0x50 * 23 + 1, 1)[0] == 1:
        q = carpos(s, 24)
        cars.append(rect(q[0], q[2], q[3], 520, HW))
    exp_b = []                                                # the oracle at the real pose
    for sd in (0, 1):
        u = side_vec(p[3], sd)
        px, pz = p[0] + u[0] * (HW + 119), p[2] + u[1] * (HW + 119)
        b = oracle_blocked(px, pz, p[1], p[3], boxes)
        if car is not None and not b:
            b = overlap(rect(px, pz, p[3], 79, 79), rect(car["x"], car["z"], car["d"], car["l"], car["w"]))
        if not b:
            b = any(overlap(rect(px, pz, p[3], 79, 79), c_) for c_ in cars)
        exp_b.append(b)
    exp = "none" if all(exp_b) else (1 if exp_b[0] else 0)
    n0 = len(H.log_lines(s))
    new = []
    for _ in range(3):                                        # a press lost under load: again (the request is logged)
        H.tap(s, "up", "triangle"); H.frames(s, 45)
        new = H.log_lines(s)[n0:]
        if any("exit request" in l for l in new):
            break
    req = [l for l in new if "exit request" in l]
    stuck = bool(req) and "stuck 1" in req[0]
    out = [l for l in new if "getting out at" in l]
    c347 = [l.split("personal: ")[-1] for l in new if "C347" in l]
    side = int(out[-1].split(" side ")[1].split(",")[0]) if out else None
    foot = s.word(W_JOIN) == J_FOOT
    got = side if out else ("none" if req and not stuck and not foot else ("stuck" if stuck else "no request"))
    if car is not None:                                       # the held car is put 9000 away (a parked car would stay)
        AIDFILE.write_text("car %d %d %d %d 3" % (car["k"], car["x"] + 9000, car["z"] + 9000, car["d"])); H.frames(s, 8)
    s.screenshot("exit_" + what.replace(" ", "_"))
    s.record("exit " + what, ok=True, detail="oracle blocked %s -> %s; got %s; car %s; %s" % (exp_b, exp, got, p, c347))
    if foot:
        H.frames(s, 30)
        for _ in range(4):
            H.tap(s, "triangle"); H.frames(s, 75)
            if s.word(W_JOIN) != J_FOOT:
                break
        else:
            s.record("back in", ok=False, detail="still on foot")
    return exp, got, c347


def own_case(s, base, boxes, name):
    """Driver 2 counts the player's own EMPTY car too (controlType CIV_AI): out of the own car at the spot, a traffic car is
    held with Tanner at its door, Tanner takes it (TRIANGLE); that car now stands parallel 60 beside the parked own car with
    its door side toward it -> Driver 2 exits on the other side (CHI_C347=1); before C347 the own car was not checked."""
    x, y, z, d = base
    hold_at(s, x, y, z, d, 0.6); H.frames(s, 30)
    for _ in range(3):
        _poke(s, FELONY, 0); _poke(s, PURSUIT, 0); H.frames(s, 2)
    n0 = len(H.log_lines(s))
    H.tap(s, "up", "triangle"); H.frames(s, 60)
    out = [l for l in H.log_lines(s)[n0:] if "getting out at" in l]
    if not out or s.word(W_JOIN) != J_FOOT or " side 0" not in out[-1]:
        s.record("own " + name, ok=True, detail="no door-side exit from the own car (%s): case skipped" % out[-1:])
        if s.word(W_JOIN) == J_FOOT:
            H.tap(s, "triangle"); H.frames(s, 75)
        return None
    f = out[-1].split("getting out at ")[1].split()
    tx, tz = int(f[0]), int(f[2])
    tr = live_traffic(s, (x, y, z))
    if not tr:
        return None
    k = tr[0][0]
    m = s.ram(CAR0 + k * CSZ + 2, 1)[0] & 7
    ow, ol = struct.unpack("<2h", s.ram(0x80093770 + 8 * m, 4)) if 1 <= m <= 4 else (HW, 520)
    ow = ow if 40 < ow < 600 else HW
    ol = ol if 100 < ol < 2000 else 520
    u0 = side_vec(d, 0)
    a = 2 * math.pi * d / 4096.0
    fw = (math.sin(a), math.cos(a))
    dk = (d + 2048) & 4095                                    # its door side (side 0) faces the own car
    kx = tx + u0[0] * (ow + 60) + fw[0] * (ol - 450)
    kz = tz + u0[1] * (ow + 60) + fw[1] * (ol - 450)
    AIDFILE.write_text("car %d %d %d %d 120" % (k, kx, kz, dk)); H.frames(s, 8)
    n1 = len(H.log_lines(s))
    for _ in range(3):
        H.tap(s, "triangle"); H.frames(s, 70)
        if s.word(W_JOIN) != J_FOOT:
            break
    AIDFILE.write_text("car 0 0 0 0 0"); H.frames(s, 4)
    took = [l for l in H.log_lines(s)[n1:] if "getting into car" in l]
    if s.word(W_JOIN) == J_FOOT or not took or ("getting into car %d " % k) not in took[-1]:
        s.record("own " + name, ok=False, detail="could not take car %d (%s)" % (k, took[-1:]))
        return None
    H.frames(s, 60)                                           # the get-in animation ends
    own = carpos(s, 24)
    px0 = own[0] + u0[0] * (HW + ow + 60); pz0 = own[2] + u0[1] * (HW + ow + 60)
    hold_at(s, px0, own[1], pz0, dk, 0.8)                     # the taken car (car 0) posed 60 beside the own car, door side
    H.frames(s, 30)                                           # toward it
    p = carpos(s)
    s.record("own took", detail="%s; held at %d %d dir %d; car 0 now %s, car 24 %s" % (took[-1].split("personal: ")[-1][:90], kx, kz, dk, p, own))
    gap = abs((p[0] - own[0]) * u0[0] + (p[2] - own[2]) * u0[1]) - HW - ow
    exp_b = []
    for sd in (0, 1):
        u = side_vec(p[3], sd)
        px, pz = p[0] + u[0] * (ow + 119), p[2] + u[1] * (ow + 119)
        b = oracle_blocked(px, pz, p[1], p[3], boxes) or overlap(rect(px, pz, p[3], 79, 79), rect(own[0], own[2], own[3], 520, HW))
        exp_b.append(b)
    exp = "none" if all(exp_b) else (1 if exp_b[0] else 0)
    n2 = len(H.log_lines(s))
    for _ in range(3):
        _poke(s, FELONY, 0); _poke(s, PURSUIT, 0); H.frames(s, 2)
    H.tap(s, "up", "triangle"); H.frames(s, 45)
    new = H.log_lines(s)[n2:]
    out = [l for l in new if "getting out at" in l]
    got = int(out[-1].split(" side ")[1].split(",")[0]) if out else "none"
    c347 = [l.split("personal: ")[-1] for l in new if "C347" in l]
    s.screenshot("exit_%s_own" % name)
    s.record("exit %s own" % name, detail="taken car %d (model %d) gap %d to the own car; oracle %s -> %s; got %s; %s" % (k, m, gap, exp_b, exp, got, c347[-1:]))
    # back into the own car: out of the taken car, walk is not scripted -> leave the taken car and re-pose is not possible
    # on foot; get back into the taken car instead (the session goes on driving it)
    if s.word(W_JOIN) == J_FOOT:
        H.frames(s, 30)
        for _ in range(4):
            H.tap(s, "triangle"); H.frames(s, 75)
            if s.word(W_JOIN) != J_FOOT:
                break
    return exp, got, c347


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(1.5)
    s.poke32(0x8009681C, 1)
    res, fails = [], []
    spots = SPOTS or [None]
    for i, sp in enumerate(spots):
        if not H.resume(s) or s.word(W_JOIN) == J_FOOT:
            s.record("state", ok=False, detail="menu up / on foot before %s: session ends" % (sp["name"] if sp else "start")); break
        name = sp["name"] if sp else "start"
        try:
            base = H.go_spot(s, sp, first=(i == 0)) if sp else carpos(s)
        except Exception as e:
            s.record("spot " + name, ok=False, detail="%s: %s" % (type(e).__name__, str(e)[:150]))
            s.release(); s._release_pose(); continue
        boxes = boxes_near(s, base[0], base[2])
        longs = sorted([b for b in boxes if max(b["xs"], b["zs"]) >= 600 and b["h"] >= 300], key=lambda b: b["face"])[:WALLS]
        s.record("boxes " + name, detail="%d boxes within 2500, long walls used: %s" % (
            len(boxes), [(b["x"], b["z"], b["th"], b["xs"], b["zs"], b["face"]) for b in longs]))
        jobs = []
        if "none" in CASES:
            jobs.append(("none", base, None))
        boths = []
        for wi, b in enumerate(longs):
            wp = wall_poses(b, base[0], base[2])
            for sd in (0, 1):
                pose = (wp[sd][0], base[1], wp[sd][1], wp[sd][2])
                if "wall%d" % sd in CASES:
                    jobs.append(("w%d wall%d" % (wi, sd), pose, None))
                if sd == 0 and "both" in CASES:
                    boths.append(("w%d both" % wi, pose, 1))
        jobs += boths
        for sd in (0, 1):
            if "car%d" % sd in CASES:
                jobs.append(("car%d" % sd, base, sd))
        if "own" in CASES and i == len(spots) - 1:              # last spot only: the session drives the taken car after it
            jobs.append(("own", base, "own"))
        for what, pose, carside in jobs:
            if s.word(W_JOIN) == J_FOOT:
                break
            before = None
            if carside == "own":
                r = own_case(s, pose, boxes, name)
                if r is not None:
                    exp, got, c347 = r
                    res.append((name, what, exp, got))
                    if got != exp:
                        fails.append((name, what, exp, got, c347[-1:]))
                    s.record("result %s %s" % (name, what), ok=got == exp, detail="expected %s got %s" % (exp, got))
                continue
            if carside is not None:
                tr = live_traffic(s, pose)
                if not tr:
                    s.record("case " + what, ok=False, detail="no traffic car near"); continue
                before = (lambda kr=tr[0], sd=carside: bring(s, kr, carpos(s), sd, CGAP))
            r = exit_try(s, pose, "%s %s" % (name, what), boxes, before)
            if r is None:
                continue
            exp, got, c347 = r
            ok = got == exp
            res.append((name, what, exp, got))
            if not ok:
                fails.append((name, what, exp, got, c347[-1:]))
            s.record("result %s %s" % (name, what), ok=ok, detail="expected %s got %s" % (exp, got))
    s.record("summary", detail=str(res))
    judged = [r for r in res if r[3] not in ("stuck", "no request")]
    bad = [f for f in fails if f[3] not in ("stuck", "no request")]
    s.check("Driver 2's exit side in every judged case", bool(judged) and not bad, "%d cases, %d judged, fails %s" % (len(res), len(judged), bad))
    s.check("alive", s.alive())
    try:
        AIDFILE.unlink()
    except Exception:
        pass

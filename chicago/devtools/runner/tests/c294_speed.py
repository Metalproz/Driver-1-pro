"""C294 (Infrastructure #81 09.11.): the player car's full-throttle curve, game-frame exact. Take a Ride CITY (default chicago),
optional pose POSE="x,z,headingdeg" (D1 units; default for Chicago = #79's straight, D2 (-39936, 153000) heading +z), then
cross held for SECS game seconds (default 12). Every sample reads the frame counter 0x800970D8 + car 0's record: speed from
the car's linear velocity (+0x40 / +0x48, units / frame = v / 4096, x 30 = per game second) and from positions. Records the
speed at 2 / 4 / 6 / 10 s, the top, THRS and the thrust word (+0xF0). CAR=N = car list row N, POKES=addr=val,..., PADS="cross:240,square:120" (pad sequence in game frames; records the trace) Compare: Driver 2 (u2_simtest,
#79) 2494 / 4049 / 5180 / 5871 D2/s, top ~6100 -> x 1.32 = 3292 / 5345 / 6838 / 7750 D1/s, top ~8050. EXPECT="a,b,c,d"
(D1/s at 2/4/6/10 s) + TOL (default 0.08) turns the record into a check. Package = probe env + run_env."""
import math, os, struct, time
from runner import session as _session

_E = os.environ
CITY = _E.get("CITY", "chicago")
SECS = float(_E.get("SECS", "12"))
ENV = _session.probe_env()
MISSION = _E.get("MISSION")                         # MISSION=1: Undercover (Driver 2) M1's own car (CHI_U2=1, u2_mission's start)
UM = None
if MISSION:
    import importlib.util
    from pathlib import Path
    _E.setdefault("MODE", "speed")
    _sp = importlib.util.spec_from_file_location("u2_mission_c294", Path(__file__).with_name("u2_mission.py"))
    UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
    ENV = dict(ENV, **UM.ENV)
SESSION = dict(day=_E.get("DAY", "var_m45_chi_day.lev"), night=_E.get("NIGHTLEV", "var_m45_chi_night.lev"), s4=True, env=ENV)
FC, CAR0, THRS = 0x800970D8, 0x8009B0A4, 0x800933B8
POSES = {"chicago": (105008, 114861, 0.0)}


def s32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def sample(s):
    f = s.word(FC)
    raw = s.ram(CAR0, 0x110)
    x, y, z = struct.unpack_from("<3i", raw, 0x18)
    vx, vy, vz = struct.unpack_from("<3i", raw, 0x40)
    thrust, = struct.unpack_from("<i", raw, 0xF0)
    return f, x, z, vx, vz, thrust


def run(s):
    car = _E.get("CAR")
    if UM:                                           # M1: on foot -> the mission's target car -> pose on the straight
        UM.start(s)
        UM.wait_state(s, lambda st: UM.target(s, st, 0)[6] > 0, 15, "car target 0 created")
        UM.to_door(s, UM.target(s, UM.status(s), 0)[6])
        UM.wait_state(s, lambda st: st["ptype"] == 1, 15, "in the car")
        x, z = UM.d2_to_d1(s, -39936, 153000)
        POSES[CITY] = (x, z, 0.0)
        s.record("m1 pose", detail="%d %d (POSES chicago %s)" % (x, z, (105008, 114861)))
    else:
        s.menu("take_a_ride/%s%s" % (CITY, "/car=%s" % car if car else "")); s.wait_world(what="start")
    for item in [x for x in _E.get("POKES", "").split(",") if x]:    # e.g. NOCLIP 0x800937D8=1
        a, _, v = item.partition("="); s.poke32(int(a, 0), int(v, 0))
    pose = _E.get("POSE")
    p = tuple(float(v) for v in pose.split(",")) if pose else POSES.get(CITY)
    if p:
        s.pose(int(p[0]), int(p[1]), math.radians(p[2]) if pose else p[2])
    time.sleep(1.0)
    seq = [(tuple(a.split(":")[0].split("+")), int(a.split(":")[1])) for a in _E.get("PADS", "cross:%d" % int(SECS * 30)).split(",")]
    ends, acc = [], 0
    for b, n in seq:
        acc += n; ends.append(acc)
    total = acc
    s.hold(*seq[0][0])
    f0 = s.word(FC); tw = time.time()
    rows, k = [], 0
    while True:
        r = sample(s)
        rows.append(r)
        df = (r[0] - f0) & 0xFFFFFFFF
        if df >= total or time.time() - tw > total / 30 * 3 + 10:   # wall limit: a stopped frame counter (drowned / game over)
            break
        if df >= ends[k]:
            k += 1; s.hold(*seq[k][0]); rows.append(("pad", df, seq[k][0]))
    s.release()
    marks = [r for r in rows if r[0] == "pad"]
    rows = [r for r in rows if r[0] != "pad"]
    if marks:
        s.record("pads", detail=str([(m[1], m[2]) for m in marks]))
    if _E.get("PADS"):                               # braking / cornering run: per-sample (frame, v, x, z) for offline comparison
        s.record("trace", rows=[((r[0] - f0) & 0xFFFFFFFF, round(math.hypot(r[3], r[4]) / 4096 * 30), r[1], r[2], r[5]) for r in rows])
    thrs = s.word(THRS)
    by_f = {}
    for r in rows:
        by_f.setdefault((r[0] - f0) & 0xFFFFFFFF, r)
    def v_at(t):                                     # velocity-based speed (D1 units / game second) at game time t
        k = min(by_f, key=lambda q: abs(q - t * 30))
        r = by_f[k]
        return math.hypot(r[3], r[4]) / 4096 * 30, k
    def d_at(t):                                     # position-based over the 1 s before t
        a = min(by_f, key=lambda q: abs(q - (t * 30 - 30))); b = min(by_f, key=lambda q: abs(q - t * 30))
        ra, rb = by_f[a], by_f[b]
        return math.hypot(rb[1] - ra[1], rb[2] - ra[2]) / max(1, b - a) * 30
    pts = {t: v_at(t) for t in (2, 4, 6, 10) if t <= SECS}
    top = max(math.hypot(r[3], r[4]) for r in rows) / 4096 * 30
    dist = math.hypot(rows[-1][1] - rows[0][1], rows[-1][2] - rows[0][2])
    thr = sorted({r[5] for r in rows})
    s.record("speed", detail="v(2/4/6/10 s) %s D1/s; pos-based %s; top %.0f; dist %.0f in %.1f s; THRS %d; thrust words %s; %d samples"
             % ({t: round(v[0]) for t, v in pts.items()}, {t: round(d_at(t)) for t in pts}, top, dist, SECS, thrs,
                thr[:6], len(rows)),
             curve=[(k, round(math.hypot(by_f[k][3], by_f[k][4]) / 4096 * 30), by_f[k][1], by_f[k][2]) for k in sorted(by_f)][::3], thrs=thrs,
             top=top, at={t: v[0] for t, v in pts.items()})
    exp = _E.get("EXPECT")
    if exp:
        tol = float(_E.get("TOL", "0.08"))
        want = dict(zip((2, 4, 6, 10), (float(v) for v in exp.split(","))))
        for t, w in want.items():
            if t in pts:
                s.check("speed at %d s within %.0f %% of %.0f" % (t, tol * 100, w), abs(pts[t][0] - w) <= tol * w,
                        "%.0f D1/s" % pts[t][0])
    s.check("alive", s.alive())

"""C253 (Infrastructure #65 08.11.): Chicago lifting bridge round 2 - the jump over a partly raised bridge.
User: "while the bridge goes up, the player is supposed to drive over it (while its halfway up already) and sort of jump
over the bridges gap to reach the other end". Bridge entry 1 (LiftingBridges[0], crossing D2 z -162304 = D1 -301340;
leaf 0 pivot D1 x -83551, leaves meet at -74089, leaf 1 pivot -64627), every timer held at HOLD (plugin test aid
CHI_C235_HOLD; 500 = 35 deg = 'halfway up'). Attempts in one session: pose RUN units before the first pivot (east- and
westbound), full throttle until the car is past the far pivot, in the water, stopped or SECS are over. Before every
attempt the car is repaired and the felony cleared every tick (a chase wrecked FAN's run on the leaf, 08.11.).
Each attempt is classified:
  crossed  = past the far leaf's pivot without water (the jump worked),
  fell     = the car came down in the gap (Driver 1 drowning / game end) after it was on the leaf = a REAL failure,
  blocked  = stopped / wrecked before the leaf (traffic, a cop, an object on the approach: east x ~-95100) = no result,
  stalled  = on the leaf but neither across nor in the water (rolled back / too slow off a late start) = no result,
  invalid  = the game had already ended before the attempt (a wreck in an earlier attempt) = no result.
PASS = no 'fell' and at least one 'crossed' per direction. Defaults = the case that must pass with CHI_C253 + CHI_C267
(build-wip 08.11.): HOLD 500, RUNS 8000,7000 (run-ups > ~11000 hit the objects on the approaches), DIRS e,w. Other HOLDs
are measurements: HOLD 700+ (52+ deg) is not jumpable (the check then only reports). Level = SESSION day (chi17; the
probe 44 / 45 Chicago levels behave the same at the leaves: C253_PIERS / DECKTEX only change looks)."""
import os, time
from runner import session as _session
HOLD = os.environ.get("HOLD", "500")
os.environ["CHI_C235_HOLD"] = HOLD
os.environ.setdefault("CHI_C235_LOG", "1")
os.environ.setdefault("CHI_C236_LOG", "1")
ENV = _session.probe_env()
SESSION = dict(day=os.environ.get("DAY", "var_infra62_chi17_day.lev"), night="var_infra62_chi17_night.lev", s4=True,
               dev_mode=True, env=ENV)
SECS = float(os.environ.get("SECS", "8"))
RUNS = [int(v) for v in os.environ.get("RUNS", "8000,7000").split(",")]
DIRS = os.environ.get("DIRS", "e,w").split(",")
SHOTS = os.environ.get("SHOTS") == "1"
V0 = float(os.environ.get("V0", "0"))   # C321 (#100): initial speed (units / s along x) after the pose; 0 = standing start
Z = -301340
P0, MID, P1 = -83551, -74089, -64627
CAR, FELONY, END = 0x8009B0A4, 0x80097708, 0x8009709C


def sgn(v): return v - (1 << 32) if v >> 31 else v


def attempt(s, d, run):
    east = d == "e"
    if s.word(END):
        s.record("attempt", detail="%s run %d: INVALID (the game already ended)" % (d, run))
        return "invalid", 0
    px = (P0 - run) if east else (P1 + run)
    s.pose(px, Z, 1.5708 if east else -1.5708)
    time.sleep(1.0)
    w = s.word(CAR + 0x17C)
    s.poke32(CAR + 0x17C, w & 0xFFFF0000)            # undamaged car (damage = half word +0x17C)
    s.poke32(FELONY, 0)
    _, y0, _, _, dmg0 = s.car(0)
    if V0:                                            # C321 (#100): start at V0 units / s (= full speed) toward the leaf
        v = int(V0 * 4096 / 30) * (1 if east else -1)
        s.poke32(CAR + 0x40, v & 0xFFFFFFFF)
    m = 0xFFFF & ~(1 << 14)
    t0 = time.time(); rows = []; wet = False
    near, far = (P0, P1) if east else (P1, P0)
    past = lambda x: (x > far) if east else (x < far)
    onleaf = lambda x: (x > near) if east else (x < near)
    while time.time() - t0 < SECS:
        s.d.cmd("set_input", buttons="0x%04X" % m)
        s.poke32(FELONY, 0)                           # no chase (a cop rammed FAN's car on the leaf)
        x, y, z, h, dmg = s.car(0)
        m11 = s.word(CAR + 0xC) & 0xFFFF
        m11 = m11 - 0x10000 if m11 & 0x8000 else m11            # C321: car matrix m[1][1] (4096 = upright, < 0 = upside down)
        rows.append((round(time.time() - t0, 2), x, y, z, dmg, s.word(END), m11))
        if (x > far + 6000) if east else (x < far - 6000):
            break
        if s.word(0x80097004) < 25 or sgn(s.word(0x800970DC)) < 100 or y < -800:   # in the water
            wet = True
            break
        if rows[-1][5]:                               # game over (wreck) without water
            break
        if len(rows) >= 3 and all(abs(r[1] - x) < 30 for r in rows[-3:]) and time.time() - t0 > 1.5:
            break                                     # stopped
        time.sleep(0.1)
    s.release()
    ymax = max(r[2] for r in rows)
    crossed = any(past(r[1]) for r in rows) and not wet
    reached = any(onleaf(r[1]) for r in rows)
    kind = "crossed" if crossed else ("fell" if wet and reached else ("stalled" if reached else "blocked"))
    vx = [abs(b[1] - a[1]) / max(b[0] - a[0], 0.01) for a, b in zip(rows, rows[1:])]
    s.record("attempt", detail="%s run %d: %s, y0 %d ymax %d, min m11 %d, max |vx| %d u/s, dmg %d -> %d, path %s" % (
        d, run, kind.upper(), y0, ymax, min(r[6] for r in rows), max(vx) if vx else 0, dmg0, rows[-1][4],
        [(r[0], r[1], r[2], r[6]) for r in rows][:40]))
    if V0 or SHOTS:
        s.screenshot("%s_%s_%d_end" % (kind, d, run))
    if kind != "crossed":
        s.screenshot("%s_%s_%d" % (kind, d, run))
    if wet:                                           # watch Driver 1's drowning to the end (C253), then stop the series
        sink = []
        for k in range(30):
            x, y, z, h, dmg = s.car(0)
            sink.append((y, s.word(0x80097004), sgn(s.word(0x800970DC)), s.word(END)))
            if sink[-1][3]: break
            time.sleep(0.25)
        s.record("sink", detail="y / countdown / timer / end: %s" % sink[::2])
    return kind, ymax - y0


def run(s):
    s.menu("take_a_ride/chicago/car=0")
    s.wait_world(what="start chicago"); time.sleep(1)
    s.check_city("chicago", "level")
    s.record("words", detail="HOLD %s, sea level 0x80097888 = %d, gravity delta 0x800939E0 = %d" % (
        HOLD, sgn(s.word(0x80097888)), sgn(s.word(0x800939E0))))
    res = []
    for d in DIRS:
        for r in RUNS:
            kind, rise = attempt(s, d, r)
            res.append((d, r, kind, rise))
    s.record("summary", detail=str(res))
    fell = [x for x in res if x[2] == "fell"]
    per_dir = {d: [x for x in res if x[0] == d and x[2] == "crossed"] for d in DIRS}
    if int(HOLD) % 8000 in range(1, 650):             # up to ~45 deg: must be jumpable
        s.check("HOLD %s: no attempt falls into the gap" % HOLD, not fell, str(fell))
        s.check("HOLD %s: at least one valid crossing per direction" % HOLD, all(per_dir.values()),
                "%s (blocked / invalid attempts are no result: rerun)" % {d: len(v) for d, v in per_dir.items()})
    else:
        s.record("measurement", detail="HOLD %s: no pass rule (52+ deg is not jumpable; 0 = down)" % HOLD)

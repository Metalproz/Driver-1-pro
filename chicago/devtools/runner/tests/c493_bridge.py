"""C493 / C515 (Infrastructure #171 18.11., user probe 54 snap 172729): Chicago lifting bridge at FULL speed throws the car or
stops it dead (slow / medium is fine); at the very start / end of a lift (< ~10 deg) a car on the deck drops into the water.
Bridge entry BRIDGE (1..8, c235_tab order; 1 = the c253_bridge crossing D2 z -162304), crossing CROSS (index into c235_cross,
default 0 = its first), every leaf held at HOLD (CHI_C235_HOLD timer: 0 down, 100 ~1.7 deg, 200 ~6.7, 245 ~10, 350 ~19,
500 ~35, 650 ~48, 800 ~60, 1000+ 70). Attempts (one session): MODES 'drive' (pose RUN before the near pivot, kick V0 u/s along
the road, full throttle until past the far pivot + 6000 / water / stop / SECS) and 'park' (pose ON the near leaf at fraction
FRAC of its length, no input for PARK_S) per direction DIRS (e / w = towards +axis / -axis).
Per attempt: samples (frame, x, y, z, speed u/s from the car velocity, m11, drowning countdown); classes
  crossed = past the far pivot, dry, upright (m11 > 2000) | fell = drowning / game end after reaching the leaf |
  thrown = m11 < 2000 (more than ~60 deg pitch / roll) or a yaw change > 60 deg | stopped = speed < 15 % of the speed at the
  near pivot within the bridge span (not at a > 50 deg leaf: that is C433's wall) | blocked = never reached the leaf |
  parked_ok / parked_fell (park mode).
#179: C493_KICKFILE=path (set by devtest/infra179/br.sh) kicks through the game (CHI_C493_KICK, one frame, atomic) - the
byte-wise poke32 of the kick velocity raced the physics and gave one-frame 110-120k u/s spikes (#171's 'tunnel', 'spin-round'
and run-up throws); CLEAR=R / OTH=1 traffic aids (slow; prefer CHI_C493_NOTRAF=R in the game); per-attempt pitch / roll / f0..f1.
Per-frame classification: devtest/infra179/summ.py (CHI_C493_TRACE=1 C493R lines, same classifier as the REDRIVER2 reference).
Checks: no 'fell' at HOLD < 650 (a lower leaf / park), no 'thrown' anywhere, no 'stopped' at HOLD < 650. Writes c493.json."""
import json, math, os, time
from runner import session as _session
HOLD = os.environ.get("HOLD", "0")
os.environ["CHI_C235_HOLD"] = "" if HOLD == "none" else HOLD   # none = the natural timers (mode 'lift')
os.environ.setdefault("CHI_C235_LOG", "1")
os.environ.setdefault("CHI_C236_LOG", "1")
ENV = _session.probe_env()
ENV.update({k: v for k, v in os.environ.items() if k.startswith("CHI_C235") or k.startswith("CHI_C236") or k.startswith("CHI_C493")
            or k.startswith("CHI_C515") or k.startswith("CHI_C433") or k.startswith("CHI_C253") or k.startswith("CHI_C321")
            or k.startswith("CHI_C421") or k.startswith("CHI_D2SF") or k.startswith("CHI_C492")})
KICKF = os.environ.get("C493_KICKFILE", "")       # #179: kick through the game (CHI_C493_KICK): no byte-wise velocity race
if KICKF:
    ENV["CHI_C493_KICK"] = KICKF
SESSION = dict(day=os.environ.get("DAY", "var_m53b_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m53b_chi_night.lev"),
               s4=True, dev_mode=True, env=ENV)
TAB = [(-182784, -175616, -168448, 1), (-312832, -305664, -298496, 1), (-311808, -304640, -297472, 1),
       (-256512, -249344, -242176, 1), (-262656, -255488, -248320, 1), (170496, 177664, 184832, 0),
       (-12800, -5632, 1536, 0), (-6656, 512, 7680, 0)]
CROSSES = [[-227328, -162304, -141824, -121344, -100864, -80384, -59904], [324096], [247296], [247296], [324096], [-271360],
           [-162304, -102912, -82432, -61952, -39936], [4137, 27648, 128000]]
BR = int(os.environ.get("BRIDGE", "1")) - 1
CR = CROSSES[BR][int(os.environ.get("CROSS", "0"))]
P0, MID, P1, AX = TAB[BR]
SX, SZ = 157724, -87099
d1 = lambda v2, sx: round(v2 * 1.32 + sx)
if AX == 1:      # pivots along x, the road along x at z = CR
    A0, A1, C = d1(P0, SX), d1(P1, SX), d1(CR, SZ)
else:            # pivots along z, the road along z at x = CR
    A0, A1, C = d1(P0, SZ), d1(P1, SZ), d1(CR, SX)
SECS = float(os.environ.get("SECS", "8"))
PARK_S = float(os.environ.get("PARK_S", "6"))
RUN = int(os.environ.get("RUN", "6000"))
V0S = [float(v) for v in os.environ.get("V0", "0,7000,12000").split(",")]
DIRS = os.environ.get("DIRS", "e,w").split(",")
MODES = os.environ.get("MODES", "drive").split(",")
FRACS = [float(v) for v in os.environ.get("FRAC", "0.3,0.7,0.95").split(",")]
REPS = int(os.environ.get("REPS", "1"))
SERIES = int(os.environ.get("SERIES", "0"))          # proof / debug frames per attempt near the bridge (max)
SERIES_EVERY = int(os.environ.get("SERIES_EVERY", "1"))
HDG = float(os.environ.get("HDG", "0"))
OFF = int(os.environ.get("LANE", "0"))         # sideways offset from the crossing's centre line (D1)
CAR, FELONY, END = 0x8009B0A4, 0x80097708, 0x8009709C
CLEAR = int(os.environ.get("CLEAR", "0"))     # #179: other cars within CLEAR (D1) of the player are moved 80000 away (test aid)


def others(s, px, pz):
    """#179: min xz distance (D1) of another car to the player; with CLEAR moves the near ones far away (x + 80000)."""
    blk = s.ram(CAR, 0x18C * 20)
    best = 10 ** 9
    for i in range(1, 20):
        ox, oy, oz = (int.from_bytes(blk[0x18C * i + 0x18 + 4 * k: 0x18C * i + 0x1C + 4 * k], "little", signed=True) for k in range(3))
        if not (ox or oz):
            continue
        dd = math.hypot(ox - px, oz - pz)
        if CLEAR and dd < CLEAR:
            b = CAR + 0x18C * i
            for off, sc in ((0x18, 1), (0xC8, 1), (0x24, 16)):
                s.poke32(b + off, (int.from_bytes(blk[0x18C * i + off: 0x18C * i + off + 4], "little", signed=True) + 80000 * sc) & 0xFFFFFFFF)
            continue
        best = min(best, dd)
    return round(best)


def sgn(v): return v - (1 << 32) if v >> 31 else v


def rot_deg(timer):
    """event.c GetBridgeRotation in degrees (c235_bridge_rotation)."""
    t = timer % 8000
    if t > 2600: return 0.0
    if t > 1600: t = 2600 - t
    elif t > 1000: t = 1000
    r = (4096 - round(4096 * math.cos(t * 2048 / 1000 * math.pi / 2048))) * 800 // 8192
    return r * 360 / 4096


def pt(a, side=0):
    """D1 (x, z) of a point at axis coordinate a on the crossing (side = sideways offset)."""
    return (a, C + side) if AX == 1 else (C + side, a)


def axis_of(x, z): return x if AX == 1 else z


def heading(east):
    if AX == 1:
        return 1.5708 if east else -1.5708
    return 0.0 if east else math.pi


def read_state(s):
    x, y, z, h, dmg = s.car(0)
    v = [int.from_bytes(s.ram(CAR + 0x40 + 4 * k, 4), "little", signed=True) for k in range(3)]
    m = s.ram(CAR, 0x18)                          # car matrix m[i][j] = int16 at car + 4 + 2 (3 i + j)
    m11 = int.from_bytes(m[0xC:0xE], "little", signed=True)
    m02, m22 = int.from_bytes(m[8:10], "little", signed=True), int.from_bytes(m[0x14:0x16], "little", signed=True)
    yaw = math.degrees(math.atan2(m02, m22))      # forward = column 2 (heading 0 = +z)
    read_state.pr = (int.from_bytes(m[0xE:0x10], "little", signed=True), int.from_bytes(m[0xA:0xC], "little", signed=True))  # m12 pitch, m10 roll
    return x, y, z, round(math.hypot(v[0], v[2]) * 30 / 4096), m11, yaw, dmg


def attempt(s, mode, d, v0, frac=None):
    east = d == "e"
    if s.word(END):
        return dict(kind="invalid")
    near, far = (A0, A1) if east else (A1, A0)
    sg = 1 if east else -1
    if mode == "drive":
        a = near - sg * RUN
    else:
        a = near + sg * frac * abs(d1(MID, 0) - d1(P0 if east else P1, 0))
    px, pz = pt(a, OFF + (round(RUN * math.tan(math.radians(HDG))) if mode == "drive" and AX == 1 else 0))   # aim at the crossing
    hd = heading(east) + math.radians(HDG) * (1 if east else -1)        # #179 r3: HDG = approach angle off the road axis (deg)
    s.pose(px, pz, hd if mode == "drive" else heading(east), y=600 if mode == "park" else None)
    time.sleep(0.5)
    s.poke32(CAR + 0x17C, s.word(CAR + 0x17C) & 0xFFFF0000)
    s.poke32(FELONY, 0)
    if CLEAR:
        others(s, px, pz)
    hv = (1, 0) if AX == 1 else (0, 1)
    if mode == "drive" and HDG:                                          # kick along the posed heading (heading 0 = +z)
        hv = (math.sin(hd) * sg, math.cos(hd) * sg)
    if mode == "drive" and (v0 or KICKF):
        v = int(v0 * 4096 / 30) * sg
        if KICKF:                                 # (v0 0: a zero kick marks the attempt's start in the game log)
            open(KICKF + ".t", "w").write("%d %d" % (v * hv[0], v * hv[1]))
            os.replace(KICKF + ".t", KICKF)
            t_k = time.time()
            while os.path.exists(KICKF) and time.time() - t_k < 3:
                time.sleep(0.01)
        else:
            s.poke32(CAR + 0x40, (v * hv[0]) & 0xFFFFFFFF)
            s.poke32(CAR + 0x48, (v * hv[1]) & 0xFFFFFFFF)
    m = 0xFFFF & ~(1 << 14) if mode == "drive" else 0xFFFF
    t0 = time.time(); rows = []; wet = False; nshot = 0; oth = 10 ** 9; pmax = rmax = 0
    lim = SECS if mode == "drive" else PARK_S
    past = lambda x: (x > far) if east else (x < far)
    onleaf = lambda x: (x > near) if east else (x < near)
    while time.time() - t0 < lim:
        s.d.cmd("set_input", buttons="0x%04X" % m)
        s.poke32(FELONY, 0)
        f = s.d.frame() or 0
        x, y, z, sp, m11, yaw, dmg = read_state(s)
        pmax = max(pmax, abs(read_state.pr[0])); rmax = max(rmax, abs(read_state.pr[1]))
        if CLEAR or os.environ.get("OTH") == "1":
            oth = min(oth, others(s, x, z))
        cd = s.word(0x80097004); tm = sgn(s.word(0x800970DC))
        rows.append((f, x, y, z, sp, m11, round(yaw), dmg, cd, s.word(END)))
        ax = axis_of(x, z)
        if SERIES and nshot < SERIES and abs(ax - near) < 2500 + abs(far - near) and len(rows) % SERIES_EVERY == 0:
            s.screenshot("ser_%s_%s_v%d_%02d" % (mode, d, v0, nshot)); nshot += 1
        if mode == "drive" and ((ax > far + 6000) if east else (ax < far - 6000)):
            break
        if cd < 25 or tm < 100 or y < -900:
            wet = True
            break
        if rows[-1][9]:
            break
        time.sleep(0.03)
    s.release()
    axs = [axis_of(r[1], r[3]) for r in rows]
    reached = any(onleaf(a_) for a_ in axs) or mode == "park"
    crossed = any(past(a_) for a_ in axs) and not wet
    m11min = min(r[5] for r in rows)
    yaws = [r[6] for r in rows]
    dyaw = max(abs(((y_ - yaws[0]) + 180) % 360 - 180) for y_ in yaws) if yaws else 0
    sp_near = 0
    for r, a_ in zip(rows, axs):
        if onleaf(a_):
            sp_near = r[4]; break
    span = [r[4] for r, a_ in zip(rows, axs) if onleaf(a_) and not past(a_)]
    stopped = mode == "drive" and sp_near > 1500 and span and min(span) < 0.15 * sp_near and not crossed
    thrown = m11min < 2000 or dyaw > 60
    if mode == "park":
        kind = "parked_fell" if wet else ("thrown" if thrown else "parked_ok")
    else:
        kind = "fell" if wet and reached else ("thrown" if thrown else ("crossed" if crossed else ("stopped" if stopped else
                ("stalled" if reached else "blocked"))))
    r = dict(kind=kind, mode=mode, d=d, v0=v0, frac=frac, sp_near=sp_near, span_min=min(span) if span else None,
             m11min=m11min, dyaw=round(dyaw), ymax=max(r_[2] for r_ in rows), ymin=min(r_[2] for r_ in rows),
             dmg=rows[-1][7], n=len(rows), frames=rows[-1][0] - rows[0][0], f0=rows[0][0], f1=rows[-1][0], oth=oth,
             pitch=round(math.degrees(math.asin(min(1, pmax / 4096)))), roll=round(math.degrees(math.asin(min(1, rmax / 4096)))))
    if kind not in ("crossed", "parked_ok") or os.environ.get("ROWS") == "1":
        r["rows"] = rows[::2]
    if wet:
        sink = []
        for k in range(16):
            x, y, z, h, dmg = s.car(0)
            sink.append((y, s.word(0x80097004), sgn(s.word(0x800970DC)), s.word(END)))
            if sink[-1][3]: break
            time.sleep(0.25)
        r["sink"] = sink[::2]
    return r


def bridge_timer(fc):
    off = ((0x6EF3 >> BR) & 255) * 32 % 8000
    return (off + fc) % 8000


def lift(s, d, frac):
    """C515: park on the leaf before it rises (natural timer, HOLD=none), no input, watch the whole lift (timer 7700 .. 2700)."""
    east = d == "e"
    near = A0 if east else A1
    sg = 1 if east else -1
    a = near + sg * frac * abs(d1(MID, 0) - d1(P0 if east else P1, 0))
    px, pz = pt(a, OFF)
    qx, qz = pt(near - sg * 3000, OFF)             # wait on the street before the leaf (the world around it loaded)
    s.pose(qx, qz, heading(east))
    tw = time.time()
    while not (7300 <= bridge_timer(s.word(0x800970D8)) < 7700):
        s.d.cmd("set_input", buttons="0xFFFF")
        s.unsink(); s.poke32(FELONY, 0)
        if s.word(END) or time.time() - tw > 240:
            return dict(kind="invalid", mode="lift", d=d, v0=0, frac=frac, fell_at=None, ymin=0, ymax=0, n=0, frames=0)
        time.sleep(0.2)
    s.pose(px, pz, heading(east), y=600, settle=0.3)
    s.poke32(CAR + 0x17C, s.word(CAR + 0x17C) & 0xFFFF0000)
    rows, wet, t0 = [], False, time.time()
    seen = {}
    while time.time() - t0 < 200:
        s.d.cmd("set_input", buttons="0xFFFF")
        s.poke32(FELONY, 0)
        fcn = s.word(0x800970D8); tm_ = bridge_timer(fcn)
        x, y, z, sp, m11, yaw, dmg = read_state(s)
        cd = s.word(0x80097004); tmr = sgn(s.word(0x800970DC))
        rows.append((fcn, tm_, round(rot_deg(tm_), 1), x, y, z, sp, cd))
        blk = s.ram(CAR, 0x18C * 20)                  # C515: other cars on the leaves (traffic / cops)
        for i in range(1, 20):
            ox, oy, oz = (int.from_bytes(blk[0x18C * i + 0x18 + 4 * k: 0x18C * i + 0x1C + 4 * k], "little", signed=True) for k in range(3))
            if not (ox or oz):
                continue
            oa, oo = axis_of(ox, oz), (oz if AX == 1 else ox)
            if min(A0, A1) - 200 < oa < max(A0, A1) + 200 and abs(oo - C) < 2000:
                seen.setdefault(i, []).append((tm_, round(rot_deg(tm_), 1), oa, oy))
        if cd < 25 or tmr < 100 or y < -900 or s.word(END):
            wet = True; break
        if 2700 < tm_ < 7000 and len(rows) > 5:
            break
        time.sleep(0.1)
    fell_at = rows[-1][1:3] if wet else None
    others = {i: (v[0], min(v, key=lambda q: q[3])) for i, v in seen.items()}
    others_fell = {i: o for i, o in others.items() if o[1][3] < -600}
    return dict(kind="parked_fell" if wet else "parked_ok", mode="lift", d=d, v0=0, frac=frac, fell_at=fell_at,
                others=len(others), others_fell=others_fell,
                ymax=max(r[4] for r in rows), ymin=min(r[4] for r in rows), n=len(rows), frames=rows[-1][0] - rows[0][0],
                rows=rows[::4] if wet or os.environ.get("ROWS") == "1" else None)


def run(s):
    s.menu("take_a_ride/chicago/car=0")
    s.wait_world(what="start chicago"); time.sleep(1)
    s.check_city("chicago", "level")
    if os.environ.get("NOINV") != "1":            # #179 r3: NOINV=1 keeps damage (compare with Driver 2's totalDamage)
        s.poke32(0x8009681C, 1)                   # invincibility: no wrecks from the impacts themselves
    s.record("bridge", detail="entry %d crossing %d: pivots %d / %d (D1 axis %s), road at %d, HOLD %s = %.1f deg" % (
        BR + 1, CR, A0, A1, "x" if AX else "z", C, HOLD, rot_deg(int(HOLD)) if HOLD != "none" else -1))
    res = []
    for mode in MODES:
        if mode == "lift":
            for d in DIRS:
                for fr in FRACS:
                    for rep in range(REPS):
                        if s.word(END):
                            break
                        r = lift(s, d, fr); r["rep"] = rep; res.append(r)
                        (s.dir / "c493.json").write_text(json.dumps(res))
                        s.record("attempt", ok=r["kind"] in ("parked_ok", "invalid") and not r.get("others_fell"),
                                 detail="lift %s frac %s: %s fell at (timer, deg) %s y %s..%s (%d samples, %s frames); other cars on the leaves %s, fell %s" % (
                            d, fr, r["kind"].upper(), r["fell_at"], r["ymin"], r["ymax"], r["n"], r["frames"], r.get("others"), r.get("others_fell")))
                        if r["kind"] == "parked_fell":
                            s.screenshot("lift_fell_%s_%s_%d" % (d, fr, rep))
                            return finish(s, res, aborted=True)
            continue
        for d in DIRS:
            for v0 in (V0S if mode == "drive" else [0]):
                for fr in (FRACS if mode == "park" else [None]):
                    for rep in range(REPS):
                        r = attempt(s, mode, d, v0, fr)
                        r["rep"] = rep
                        res.append(r)
                        (s.dir / "c493.json").write_text(json.dumps(res))
                        bad = r["kind"] in ("fell", "thrown", "stopped", "parked_fell")
                        s.record("attempt", ok=not bad, detail="%s %s v%d frac %s: %s sp_near %s span_min %s m11min %s dyaw %s pitch %s roll %s y %s..%s dmg %s oth %s f %s..%s (%d samples, %s frames)" % (
                            mode, d, v0, fr, r["kind"].upper(), r.get("sp_near"), r.get("span_min"), r.get("m11min"), r.get("dyaw"),
                            r.get("pitch"), r.get("roll"), r.get("ymin"), r.get("ymax"), r.get("dmg"), r.get("oth"), r.get("f0"), r.get("f1"),
                            r.get("n", 0), r.get("frames")))
                        if bad or os.environ.get("SHOTS") == "1":
                            s.screenshot("%s_%s_%s_v%d_%s_%d" % (r["kind"], mode, d, v0, fr, rep))
                        if r["kind"] in ("fell", "parked_fell") or s.word(END):
                            return finish(s, res, aborted=True)
    return finish(s, res)


def finish(s, res, aborted=False):
    low = HOLD == "none" or rot_deg(int(HOLD)) < 48
    s.record("summary", detail=str([(r.get("mode"), r.get("d"), r.get("v0"), r.get("frac"), r["kind"]) for r in res]))
    s.check("no fall at HOLD %s" % HOLD, not (low and any(r["kind"] in ("fell", "parked_fell") for r in res)),
            str([(r["mode"], r["d"], r["v0"], r.get("frac")) for r in res if r["kind"] in ("fell", "parked_fell")]))
    s.check("never thrown", not any(r["kind"] == "thrown" for r in res),
            str([(r["mode"], r["d"], r["v0"], r.get("m11min"), r.get("dyaw")) for r in res if r["kind"] == "thrown"]))
    s.check("no dead stop at HOLD %s" % HOLD, not (low and any(r["kind"] == "stopped" for r in res)),
            str([(r["mode"], r["d"], r["v0"], r.get("sp_near"), r.get("span_min")) for r in res if r["kind"] == "stopped"]))
    if aborted:
        s.record("aborted", detail="series stopped after a fall / game end")

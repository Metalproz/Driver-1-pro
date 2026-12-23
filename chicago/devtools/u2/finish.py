"""U2-A (C268 finish round, 10.11.): shared helpers for the FUNCTIONAL tier of runner u2_mission (MODE=functional).

Goal: every Driver 2 mission FINISHED by the mission's own logic ("complete" from the core). Aids that get the player
through are fine (brief devtest/_strategy/u2_finish_brief.md); writing mission state / targets / timers / felony words /
the end reason is NOT. Every aid used goes through aid() and lands in status.json (run "aids", mission "functional").

Run:  MISSION=n MODE=functional python -m runner run u2_mission --port 4461 --copy u2a1 --build build-wip
      (from chicago/devtools; one module per city: devtools/u2/fin_<city>.py, FIN = {mission: fn(s, F)}, F = this module)

Helpers (s = runner Session, U = the u2_mission test module, bound by u2_mission.run):
- aid(s, name, detail)                record an aid (shown in the report, written to status.json)
- select_cheats(s, names)             Cheats screen (title menu) -> each named cheat On, checked in RAM; call BEFORE start()
                                      (names = C252 labels: INVINCIBILITY, IMMUNITY, INFINITE MASS, SUPER SPEED, NOCLIP, ...)
- check_cheats(s, names)              the cheat words are still on inside the running mission (C265 keeps them over demos)
- start(s, n, early=None)             mission pages -> row -> cross, then polls the core from its FIRST frame (no 3 s menu
                                      sleeps, no wait for the level picture): early(st) runs at once (a chase follow starts
                                      at core frame ~1; headless copies only show the level from ~frame 186)
- conv(s) / inv(s)                    D2 -> D1 / D1 -> D2 point transforms (x 1.32 + the city offset, one read)
- hold(s, x, y, z, rot) / release(s)  quick pose (D1 units, rot 0..4095): the plugin test pose holds the player car / Tanner
                                      there every vblank while held (no world wait: for follows / hops)
- pose_d2(s, x, z, rot)               full pose (world loaded, ground re-pose) at a Driver 2 point
- follow(s, slot_fn, gap, ...)        hold the player on the target car's own trail `gap` D1 units behind it (re-posed
                                      ~10 x / s) until stop(st) (default: the mission ended); tail missions: gap in the
                                      4000..15900 D2 band (x 1.32)
- park_beside(s, k, side, dist)       pose the player car beside Driver 1 car k (parallel, at rest)
- getin(s, k)                         Tanner set at car k's door (CHI_U2_TEST door aid) + TRIANGLE, until he is in
- hop(s, pts_d1, step, dt)            pose-hop along a D1 polyline (teleport drive; the point checks fire on the way)
- drive_route(s)                      u2_mission's racer bot on the lead route (devtools/u2/m<N>_lead.json), with whatever
                                      cheats are on (INFINITE MASS pushes traffic, IMMUNITY keeps D1 cops off)
- wait_end(s, timeout)                the mission's own end: state 3 / 5 (complete) or a fail; returns the status
- finish_check(s)                     the pass check: 'complete' by the mission, Driver 1's end menu reached
"""
import importlib.util, math, struct, sys, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
TESTS = HERE.parent / "runner" / "tests"
U = None                                             # the u2_mission test module (bind)
CITY_OF = lambda n: "chicago" if n <= 10 else "havana" if n <= 21 else "vegas" if n <= 31 else "rio"
FIN_MOD = {"chicago": "fin_chicago", "havana": "fin_havana", "vegas": "fin_vegas", "rio": "fin_rio"}


def bind(u):
    global U
    U = u


# ---- aids ---------------------------------------------------------------------------------------------------------
def aid(s, name, detail=""):
    lst = s.__dict__.setdefault("u2_aids", [])
    if name not in lst:
        lst.append(name)
    s.record("aid", detail=name + (": " + detail if detail else ""))


def aids(s):
    return list(s.__dict__.get("u2_aids", []))


# ---- cheats (the Cheats screen, as a player selects them) ----------------------------------------------------------
_C252 = []
PAGE1 = {"INVINCIBILITY": 1, "IMMUNITY": 2, "REAR WHEEL": 3, "MINIS": 4, "STILTS": 5}


def _c252():
    if not _C252:
        spec = importlib.util.spec_from_file_location("u2fin_c252", str(TESTS / "c252_cheats.py"))
        m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
        _C252.append(m)
    return _C252[0]


_EXTRA_WORDS = {"MIRROR": (0x8009D8F0, 1),
                "GIANT": (0x800933CC, 0x40), "ALL BUSES": (0x800933CC, 0x80), "GHOST": (0x800933CC, 0x100),   # #225 (additive)
                "HORN JUMP": (0x800933CC, 0x200), "FREEZE TIMER": (0x800933CC, 0x400), "SUPER HORN JUMP": (0x800933CC, 0x800),
                "MEGA HORN JUMP": (0x800933CC, 0xA00), "HIGH GRAVITY": (0x800933CC, 4), "HANDLING": (0x800933CC, 8),
                "CHAOS": (0x800933CC, 0x10)}   # #215 C642 (SHARED GATE TEST EDIT, additive): rows not in c252_cheats.WORDS


def _sabotage():
    """#407 negative control: U2_SABOTAGE=1 = the mission is made to fail before the first pose (u2_mission.sabotage; without
    INVINCIBILITY): the functional test must say FAIL. Never set in a real run."""
    return U._E.get("U2_SABOTAGE", "") == "1"


def _without_inv(names):
    return [n for n in names if n != "INVINCIBILITY"] if _sabotage() else names


def select_cheats(s, names):
    """title / main menu -> Cheats -> page -> row On -> leave, per cheat; then back on the main menu. Checked in RAM."""
    C = _c252()
    first = True
    names = _without_inv(names)
    for name in names:
        page = 1 if name in PAGE1 else 2 if name in C.PAGE2 else 3
        C.enter(s, first=first); first = False
        k = None
        lab1 = C.labels(s)
        c662 = lab1.get(0) == "CREDITS" and len(lab1) > 1 and not any("REAR" in v.upper() for v in lab1.values())
        if c662:                                         # #225 C662 layout (page 1 = CREDITS + cheats; SHARED GATE TEST EDIT, additive):
            ks = [r for r, v in lab1.items() if v == name]   # the row on page 1, else RIGHT until its page (below)
            if ks: k = ks[0]
        if (list(lab1.values()) == ["CREDITS"] or c662) and k is None:   # #207 C641 layout (page 1 = CREDITS only): RIGHT until the row's page
            for _p in range(6):
                lab0 = C.labels(s)
                for _try in range(4):
                    s.fe_press("right", gap=0.35); C.settle(s, 8)
                    if C.labels(s) != lab0: break
                ks = [r for r, v in C.labels(s).items() if v == name]
                if ks: k = ks[0]; break
            if k is None:
                s.check("cheat row %s (C641 pages)" % name, False, str(C.labels(s))); C.leave(s); continue
        elif k is None:                                  # #225: (was 'elif True'; k is set only by the C641 / C662 search)
            C.to_page(s, page)
        if k is not None:
            pass
        elif page == 1:
            k = PAGE1[name]
        else:
            ks = [r for r, v in C.labels(s).items() if v == name]
            if not ks:
                s.check("cheat row %s" % name, False, str(C.labels(s))); C.leave(s); continue
            k = ks[0]
        if C.on_off(s, k) != 1:
            C.toggle(s, k)
        shown = C.on_off(s, k)
        C.leave(s)
        w, v = C.WORDS[name] if name in C.WORDS else _EXTRA_WORDS[name]
        ok = (s.word(w) & v) == v
        s.check("cheat %s On (Cheats screen)" % name, shown == 1 and ok, "row %d shown %d word %08x = %x" % (k, shown, w, s.word(w)))
        aid(s, name, "Cheats screen")


def check_cheats(s, names):
    C = _c252()
    for name in _without_inv(names):
        w, v = C.WORDS[name] if name in C.WORDS else _EXTRA_WORDS[name]
        s.check("cheat %s on in the mission" % name, (s.word(w) & v) == v, "word %08x = %x" % (w, s.word(w)))


# ---- start -------------------------------------------------------------------------------------------------------
def start(s, n, early=None, timeout=300.0):
    """mission pages -> row; cross; poll the core from frame 1. early(st) is called with the first running status.
    Without early: waits for the level picture + 2 s like u2_mission.start. Returns the status.
    #155: env U2_CHEATS="INVINCIBILITY,..." (test aid) selects those cheats first (the follow aid's player car must not wreck)."""
    if U._E.get("U2_CHEATS") and not getattr(s, "_u2_cheats_done", False):
        s._u2_cheats_done = True
        select_cheats(s, [c.strip().replace("_", " ") for c in U._E["U2_CHEATS"].split(",") if c.strip()])
    U.menu_mission(s, n, confirm=False)
    for _ in range(3):
        s.fe_press("cross", gap=0.2)
        if s.wait_for(lambda: s.word(0x801CDE5C) != 2 or s.in_level() or _running(s, n), 8, "mission row confirmed",
                      poll=0.05, fail=False):
            break
    # #194 (probe-56 integration, additive): CHI_C561=1 (#189) opens the car list after the mission row; take the mission's own
    # car (cross, cross) like u2_mission.menu_mission. Without CHI_C561 this block does nothing.
    if U._E.get("CHI_C561") == "1" and (s.in_frontend() or not s.in_level()) and \
            s.wait_for(lambda: s.word(0x801CDE5C) == 6, 10, "C561 car list", poll=0.1, fail=False):
        time.sleep(1.5)
        car = int(U._E.get("C561_CAR", "0"))             # #407: N = another car (index row N - 1), as u2_mission.menu_mission
        if car:
            s._car_pick_raw(car, None, s.car_groups(None))
        else:
            s.fe_press("cross", gap=1.0); s.fe_press("cross")
        s.record("C561 car", detail="car %d" % car if car else "car 0 (cross, cross)")
    t0 = time.time()
    while time.time() - t0 < timeout:
        st = _running(s, n)
        if st:
            s.record("core running", detail="core frame %d, timer %d, ptype %d, game fc %d (%.1f s after the press)"
                     % (st["frame"], st["timer"], st["ptype"], s.word(U.FC), time.time() - t0))
            if early:
                early(st)
                return U.status(s)
            s.wait_for(s.in_level, 120, "in level")
            time.sleep(2)
            return U.status(s)
        time.sleep(0.03)
    raise AssertionError("mission %d core not running after %ds" % (n, timeout))


def _running(s, n):
    try:
        st = U.status(s)
    except Exception:
        return None
    if st and st["mission"] == n and st["state"] >= 1 and st["frame"] >= 1:
        return st
    return None


# ---- coordinates / poses -----------------------------------------------------------------------------------------
def conv(s):
    return U.d2_to_d1_fn(s)


def inv(s):
    st = U.status(s)
    x1, z1 = U.s32(s.word(U.CAR0 + 0x18)), U.s32(s.word(U.CAR0 + 0x20))
    return lambda x, z: (st["px"] + (x - x1) / 1.32, st["pz"] + (z - z1) / 1.32)


def hold(s, x, y, z, rot):
    s._write_pose(int(x), int(y), int(z), 2 * math.pi * (int(rot) & 4095) / 4096.0)


def release(s):
    s._release_pose()


def pose_d2(s, x, z, rot=0, why=""):
    if _sabotage():
        U.sabotage(s)
    x1, z1 = conv(s)(x, z)
    aid(s, "pose", why or "player posed at D2 %d %d" % (x, z))
    s.pose(x1, z1, 2 * math.pi * (rot & 4095) / 4096.0)


def car_xyz(s, k):
    b = U.CAR0 + k * U.CARSZ
    raw = s.ram(b, 0x24)
    x, y, z = struct.unpack_from("<3i", raw, 0x18)
    m2, m8 = struct.unpack_from("<h", raw, 4 + 2 * 2)[0], struct.unpack_from("<h", raw, 4 + 2 * 8)[0]
    return x, y, z, int(round(math.atan2(m2, m8) * 4096 / (2 * math.pi))) & 4095


def cut_playing(s, st):
    """#155: a played in-game cutscene runs (U2State kp_state, status + 256 + 9468)"""
    try:
        return struct.unpack("<i", s.ram(st["base"] + 256 + 9468, 4))[0] != 0 and st["frame"] > 3
    except Exception:
        return False


def follow(s, slot_fn, gap=3000.0, stop=None, timeout=900.0, min_gap=None, log_every=5.0, keep=False, pos_fn=None, y=None):
    """(pos_fn(k) -> (x, z) D1 replaces the car read, y = the held height then; slot_fn still gives k)
    hold the player on the target car's trail `gap` D1 units behind it (trail = the car's own positions: on its
    road, round its corners). min_gap: the straight-line distance never below it (tails: D2 TAIL_TOOCLOSE 4000 x 1.32).
    slot_fn(st) -> Driver 1 car slot or None (not there yet). stop(st) -> True ends (default: mission not running)."""
    stop = stop or (lambda st: st["state"] != 1)
    aid(s, "follow", "player re-posed on the target's trail %.0f D1 behind it" % gap)
    trail, t0, tlog, st, k = [], time.time(), 0.0, None, None
    still, ntrail, shot = time.time(), 0, False
    try:
        while time.time() - t0 < timeout:
            st = U.status(s)
            if not st or stop(st):
                break
            if cut_playing(s, st):                                   # #155: a mid / end cutscene plays (Driver 2 moves the cars and
                s.record("follow", detail="cutscene playing: aid released")   # the player): a runner pose fighting it
                release(s); keep = True                              # flipped the world centre (M2 sub 3 / M6 cut 1 sky)
                break
            k = slot_fn(st)
            if k is None or k <= 0:
                time.sleep(0.05); continue
            if pos_fn:                                               # a non-car target (M3's train: event record)
                x, z = pos_fn(k)
                ty_, rot = y, 0
            else:
                x, ty_, z, rot = car_xyz(s, k)
            y_ = ty_
            if not trail or math.hypot(x - trail[-1][0], z - trail[-1][2]) > 150:
                trail.append((x, y_, z, rot))
            # walk back along the trail until `gap` of path is behind the car
            need, q = gap, len(trail) - 1
            px, py, pz, prot = trail[0]
            cx, cz = x, z
            while q >= 0:
                tx, ty, tz, trot = trail[q]
                d = math.hypot(cx - tx, cz - tz)
                if d >= need:
                    f = need / d if d else 0.0
                    px, py, pz = cx + (tx - cx) * f, ty, cz + (tz - cz) * f
                    prot = int(round(math.atan2(cx - tx, cz - tz) * 4096 / (2 * math.pi))) & 4095 if d > 50 else trot
                    break
                need -= d; cx, cz = tx, tz; q -= 1
                px, py, pz, prot = tx, ty, tz, trot
            if q < 0:                                                # trail shorter than gap: straight back from its
                a_ = 2 * math.pi * trail[0][3] / 4096.0              # first point along the car's own heading
                px, pz, prot = trail[0][0] - need * math.sin(a_), trail[0][2] - need * math.cos(a_), trail[0][3]
            if min_gap and math.hypot(px - x, pz - z) < min_gap:     # a tight corner: the straight line is too short
                pass                                                 # (hold the last pose: the car moves away again)
            else:
                hold(s, px, (py if y is None else y) + 60, pz, prot)
            if time.time() - tlog > log_every:
                tlog = time.time()
                s.record("follow", detail="core f%d car %d at %d %d, player held %.0f behind (line %.0f), timer %d, msg %r, "
                         "ptype %d pcar %d, status player D2 %d %d" % (st["frame"], k, x, z, gap, math.hypot(px - x, pz - z), st["timer"],
                                                                      st["msg"], st["ptype"], st["pcar"], st["px"], st["pz"]))
            if len(trail) > 4000:
                trail = trail[-2000:]
            still = still if trail and len(trail) == ntrail else time.time()
            ntrail = len(trail)
            if time.time() - still > 3.0 and not shot:
                shot = True
                s.record("follow", ok=False, detail="target car %d still for 3 s at %d %d (core f%d, chase %s)"
                         % (k, x, z, st["frame"], U.chase_status(s, st)))
                s.screenshot("follow_target_still")
            time.sleep(0.1)                                          # (the plugin re-reads the pose file every 6 vblanks)
    finally:
        if not keep:
            release(s)
    return st


def eltrain(s):
    """D1 (x, z) of the Chicago El train engine (C240 event record of model 1158 in the city-3 list 0x80089E84[3]; as
    u2_mission train_pace) or None"""
    lst = s.word(0x80089E84 + 12)
    if lst >> 24 not in (0x80, 0x9F):
        return None
    for q in range(24):
        r_ = s.word(lst + 4 * q)
        if r_ >> 24 not in (0x80, 0x9F):
            break
        if s.word(r_ + 0x28) & 0xFFFF == 1158:
            return struct.unpack("<i", s.ram(r_ + 0x14, 4))[0], struct.unpack("<i", s.ram(r_ + 0x1C, 4))[0]
    return None


def eltrain_debug(s):
    lst = s.word(0x80089E84 + 12)
    out = ["list %08x" % lst]
    if lst >> 24 in (0x80, 0x9F):
        for q in range(24):
            r_ = s.word(lst + 4 * q)
            if r_ >> 24 not in (0x80, 0x9F):
                out.append("end %08x" % r_); break
            out.append("%08x m%d" % (r_, s.word(r_ + 0x28) & 0xFFFF))
    return " ".join(out)


def park_beside(s, k, side=1, dist=420):
    x, y, z, rot = car_xyz(s, k)
    a = 2 * math.pi * ((rot + side * 1024) & 4095) / 4096.0
    aid(s, "park beside", "player posed beside car %d" % k)
    s.pose(x + dist * math.sin(a), z + dist * math.cos(a), 2 * math.pi * rot / 4096.0, y=y)


def getin(s, k, tries=3, timeout=4.0):
    """Tanner set at car k's left door (CHI_U2_TEST status +0xE0 aid), TRIANGLE held until he is in (fast: no 3 s
    gaps, for missions whose chase runs from frame 1; headless copies run ~3 x real time). C204 then copies car k ->
    car 0, so the pose / follow tools move the player's car."""
    from runner.session import BTN
    if k > 22:                                       # #407: the own / picked car (24): the +0xE0 aid takes traffic slots only
        aid(s, "door pose", "Tanner posed at the own car's door (car %d)" % k)
        for fwd in (80, 320, 660)[:tries]:           # (a long vehicle's door window sits further forward)
            U.to_door(s, k, fwd)
            if s.wait_for(lambda: (U.status(s) or {}).get("ptype") == 1, 8, "into car %d" % k, fail=False):
                return True
        return False
    aid(s, "door pose", "Tanner set at car %d's door (CHI_U2_TEST)" % k)
    for _ in range(tries):
        b = U.status(s)["base"]
        U.poke(s, b + 0xE4, 260)
        U.poke(s, b + 0xE0, k)
        s.wait_for(lambda: s.word(b + 0xE0) == 0, 5, "Tanner at car %d's door" % k, poll=0.02)
        s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << BTN["triangle"])))
        ok = s.wait_for(lambda: (U.status(s) or {}).get("ptype") == 1, timeout, "into car %d" % k, poll=0.03, fail=False)
        s.d.cmd("clear_input")
        if ok:
            st = U.status(s)
            s.record("in car", detail="core f%d pcar %d" % (st["frame"], st["pcar"]))
            return True
    # #120: long vehicles (limo / bus / truck: C245 door window further forward, e.g. 168..537) - the +0xE0 aid stands Tanner
    # at dz 80; U2-B's frame-exact pose (+0xB8 = 2, on foot = Tanner) at the left door with forward offsets
    if (U.status(s) or {}).get("ptype") == 2:
        b = U.status(s)["base"]
        for fwd in (320, 660, 200):
            x, y, z, h = car_xyz(s, k)
            sd = (h + 3072) & 4095
            a, c = 2 * math.pi * sd / 4096.0, 2 * math.pi * h / 4096.0
            for o, v in ((0xB0, int(x + 260 * math.sin(a) + fwd * math.sin(c))), (0xB4, int(z + 260 * math.cos(a) + fwd * math.cos(c))),
                         (0xBC, (sd + 2048) & 4095)):
                U.poke(s, b + o, v & 0xFFFFFFFF)
            U.poke(s, b + 0xB8, 2)
            s.wait_for(lambda: s.word(b + 0xB8) == 0, 5, "Tanner posed at car %d's door (fwd %d)" % (k, fwd), poll=0.02, fail=False)
            s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << BTN["triangle"])))
            ok = s.wait_for(lambda: (U.status(s) or {}).get("ptype") == 1, timeout, "into car %d (fwd %d)" % (k, fwd), poll=0.03, fail=False)
            s.d.cmd("clear_input")
            if ok:
                return True
    return False


def wait_released(s, timeout=60.0):
    """#120 (C356): with CHI_U2_CUTPLAY the intro is PLAYED while the core sits at frame 1; its kept cars (CutsceneEvent)
    and the chase stream exist only from the intro's release (core frame >= 2). Car slots read before it are the
    intro's own stream cars and change at the release. Returns the status at core frame >= 2 (or the end)."""
    s.wait_for(lambda: (U.status(s) or {}).get("frame", 0) >= 2 or (U.status(s) or {}).get("state", 1) != 1, timeout,
               "intro released (core frame 2)", poll=0.03, fail=False)
    return U.status(s)


def nearest_civ(s, maxd=6000.0, skip=()):
    """#120: the nearest standing Driver 1 civilian car (record state 1 / 2 / 10, Driver 1 model 2..4 = not a special:
    long vehicles have their door window elsewhere, #115) to the player (D1); None if none within maxd"""
    raw, recs = s.ram(0x8009B0A4, 0x18C * 23), s.ram(0x80098950, 0x50 * 22)
    px, pz = struct.unpack_from("<i", raw, 0x18)[0], struct.unpack_from("<i", raw, 0x20)[0]
    best = None
    for k in range(1, 23):
        if k in skip:
            continue
        x, z = struct.unpack_from("<i", raw, 0x18C * k + 0x18)[0], struct.unpack_from("<i", raw, 0x18C * k + 0x20)[0]
        stt, mdl = recs[0x50 * (k - 1) + 1], recs[0x50 * (k - 1) + 0x10]
        d = math.hypot(x - px, z - pz)
        if stt in (1, 2, 10) and 2 <= mdl <= 4 and (x or z) and d < maxd and (best is None or d < best[0]):
            best = (d, k)
    return best[1] if best else None


def hop(s, pts, step=3000.0, dt=0.12, stop=None, y=None):
    """pose-hop along a D1 polyline [(x, z), ..] (held between hops; released at the end)"""
    stop = stop or (lambda st: st["state"] != 1)
    aid(s, "hop", "teleport-drive along %d points" % len(pts))
    yy = s.pos()[1] if y is None else y
    st = U.status(s)
    try:
        for (ax, az), (bx, bz) in zip(pts, pts[1:]):
            L = math.hypot(bx - ax, bz - az)
            rot = int(round(math.atan2(bx - ax, bz - az) * 4096 / (2 * math.pi))) & 4095
            for j in range(max(1, int(L // step))):
                f = j * step / L if L else 0
                hold(s, ax + (bx - ax) * f, yy, az + (bz - az) * f, rot)
                time.sleep(dt)
                st = U.status(s)
                if st and stop(st):
                    return st
        hold(s, pts[-1][0], yy, pts[-1][1], rot)
        time.sleep(0.5)
    finally:
        release(s)
    return U.status(s)


def route_d1(s):
    """the lead route (u2_mission route_ahead, Driver 2 road graph) as D1 points; joins the builder thread"""
    if U.ROUTE.get("thread"):
        U.ROUTE["thread"].join()
    c = conv(s)
    return [c(x, z) for x, z in U.ROUTE["wps"]]


def hop_route(s, step=25000.0, dt=0.25, stop=None, end_pose=None):
    """teleport drive along the lead route (route_ahead before start); end_pose = D2 (x, z) to pose at with the world
    loaded (ground) once the route is done and the mission still runs"""
    pts = route_d1(s)
    s.record("route", detail="%d points, %.0f D1" % (len(pts), sum(math.dist(a, b) for a, b in zip(pts, pts[1:]))))
    t0, f0 = time.time(), (U.status(s) or {}).get("frame", 0)
    st = hop(s, pts, step=step, dt=dt, stop=stop)
    s.record("hop done", detail="%.0f s wall, %d core frames, state %s timer %s" % (time.time() - t0, (st or {}).get("frame", 0) - f0,
             (st or {}).get("state"), (st or {}).get("timer")))
    if st and st["state"] == 1 and end_pose:
        pose_d2(s, end_pose[0], end_pose[1], 0, "end of the route")
    return U.status(s)


def drive_route(s):
    """u2_mission's racer on the mission's lead route (Driver 2 road graph; built in a thread while the game boots:
    call route_ahead() before start)"""
    aid(s, "bot drive", "racer on the lead route")
    return U.bot_points(s)


def wait_end(s, timeout=60.0):
    s.wait_for(lambda: (U.status(s) or {}).get("state", 1) != 1, timeout, "mission end", fail=False)
    return U.status(s)


def finish_check(s, what=""):
    """pass = the core says complete (state 3 / 5 = D2 SetMissionComplete), then Driver 1's end of the game"""
    st = wait_end(s, 30)
    done = bool(st) and st["state"] in (3, 5)
    s.check("M%d complete by the mission's own logic%s" % (st["mission"] if st else 0, (" (" + what + ")") if what else ""), done,
            "state %s reason %s timer %s msg %r done %#x msgs %s" % (st and st["state"], st and st["reason"], st and st["timer"],
                                                                    st and st["msg"], st and st["done"] or 0, U.messages(s)[-6:]))
    s.screenshot("functional_end")
    if done:
        # U2-B: Driver 1 can show its game-over menu inside D2's 60-frame end delay (M14: the last lead car = a wreck the
        # player sits in) - the game pauses there, the core stays at state 3 (complete): that is the end too
        U.wait_state(s, lambda st: st["state"] == 5 or (st["state"] == 3 and s.word(U.EXIT) != 0), 90, "end (Driver 1's end of the game)")   # U2-D: 20 s ran out on the loaded host
        s.wait_for(lambda: s.word(U.EXIT) != 0, 20, "Driver 1 game over", fail=False)
    return done


def run_functional(s, n):
    mod = FIN_MOD[CITY_OF(n)]
    p = HERE / (mod + ".py")
    if not p.exists():
        s.check("functional script for M%d" % n, False, "no %s" % p.name); return False
    spec = importlib.util.spec_from_file_location("u2" + mod, str(p))
    m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
    fn = getattr(m, "FIN", {}).get(n)
    if not fn:
        s.check("functional script for M%d" % n, False, "%s has no FIN[%d]" % (p.name, n)); return False
    ts = U._E.get("CHI_U2_TIMESCALE", "")
    if ts and float(ts) != 1.0:
        aid(s, "timescale x" + ts)
    return fn(s, sys.modules[__name__])

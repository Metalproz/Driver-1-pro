"""U2-C (C268 finish round, 10.11.): FUNCTIONAL finishes of the Las Vegas story missions M22-M30 + M31 (Rio map, Vegas
chapter). FIN = {mission: fn(s, F)}; F = devtools/u2/finish.py, F.U = runner u2_mission. Every aid goes through F.aid
(-> status.json). Run: MISSION=n MODE=functional (finish.py docstring), probe-45 package env (CHI_VEGAS_* / CHI_RIO_*).

Aids used here (all allowed by the brief): cheats from the Cheats screen (IMMUNITY = Driver 1's cops ignore the player,
so 'Lose the tail.' points pass; INVINCIBILITY; INFINITE MASS for rams), poses of the player car / Tanner (finish.pose_d2,
the plugin's 'Tanner at target' aid CHI_U2_TEST status +0xF8, the door aid), CHI_U2_TIMESCALE. Never written: mission
state, targets, timers, felony / pursuit words, the end reason."""
import math, os, time

FX = None                                            # finish module (set per call)
TF8 = 0xF8                                           # status +0xF8: 0xA5 << 24 | look << 8 | 0xF0 | k = Tanner at target k


def _u():
    return FX.U


def st_(s):
    return _u().status(s) or {}


def tgt(s, i):
    """MS_TARGET i (16 ints): [0] type, [3] / [4] x / z (D2), [5] radius (points), [6] car slot (cars, -1 = none)"""
    return _u().target(s, _u().status(s), i)


def done(s, i):
    return bool(st_(s).get("done", 0) & (1 << i))


def running(s):
    return st_(s).get("state", 0) == 1


def wait_done(s, i, timeout=30.0, what=""):
    return s.wait_for(lambda: done(s, i) or not running(s), timeout, what or "target %d done" % i)


def wait_msg(s, text, timeout=20.0, fail=False):
    return s.wait_for(lambda: any(text in m for m in _u().messages(s)), timeout, "message %r" % text, fail=fail)


def slot(s, i, timeout=30.0):
    """Driver 1 slot of car target i once the mission created it"""
    _u().wait_state(s, lambda st: _u().target(s, st, i)[6] > 0, timeout, "car target %d created" % i)
    return tgt(s, i)[6]


def getin_target(s, i):
    k = slot(s, i)
    ok = FX.getin(s, k)
    s.check("into car target %d (car %d)" % (i, k), ok, str(st_(s)))
    return k


def getin_long(s, i, lon=780.0):
    """into a long vehicle (M31's bus: C245 measured door window dz 641..921 D1 from its centre; the door aid sets Tanner
    at dz ~80): door aid next to it, then Tanner WALKS (pad, autopilot.walk_to) to the front-door window and TRIANGLE"""
    import importlib.util
    from pathlib import Path
    k = slot(s, i)
    spec = importlib.util.spec_from_file_location("u2c_autopilot", str(Path(__file__).with_name("autopilot.py")))
    ap = importlib.util.module_from_spec(spec); spec.loader.exec_module(ap)
    pl = ap.Pilot(s, log=lambda a, b: s.record(a, detail=b))
    pl.in_car = lambda: st_(s).get("ptype") == 1
    FX.aid(s, "door pose", "Tanner set beside car %d (CHI_U2_TEST door aid), then walks to its front door" % k)
    _u().to_door(s, k)
    if s.wait_for(lambda: st_(s).get("ptype") == 1, 4, "into car %d" % k, fail=False):
        return True
    hw, _hl = pl.box(k)
    for side in (-1, 1, -1, 1):
        def door(sn, side=side):
            cx, _cy, cz, ch = sn.car(k)
            c, sn_ = math.cos(ch), math.sin(ch)
            lat = side * (hw + 95)
            return cx + lat * c + lon * sn_, cz - lat * sn_ + lon * c
        ok, d = pl.walk_to(door, stop=30, timeout=15.0)
        s.record("walk", detail="car %d front door side %+d: %s (%.0f off)" % (k, side, ok, d))
        time.sleep(0.3)
        pl.tap(["triangle"], 3)
        if s.wait_for(lambda: st_(s).get("ptype") == 1, 5, "into car %d" % k, fail=False):
            return True
    s.check("into car target %d (car %d, long vehicle)" % (i, k), False, str(st_(s)))
    return False


def get_out(s):
    if st_(s).get("ptype") != 1:
        return True
    last = s.pos(); t0 = time.time()                 # at rest first (C204 refuses an exit while the car moves;
    while time.time() - t0 < 6.0:                    # never SQUARE here: at rest it reverses the car)
        time.sleep(0.3)
        p = s.pos()
        if math.hypot(p[0] - last[0], p[2] - last[2]) < 15:
            break
        last = p
    for _ in range(5):
        _u().tap2(s, ("up", "triangle"), 4)
        if s.wait_for(lambda: st_(s).get("ptype") == 2, 5, "on foot", fail=False):
            time.sleep(0.5)
            return True
    s.check("got out of the car", False, str(st_(s)))
    return False


def tanner_at(s, k, look=0):
    """the plugin aid (CHI_U2_TEST, Havana / Vegas / Rio): Tanner set down at target k's point (on foot only)"""
    FX.aid(s, "Tanner pose", "Tanner set at a target point (CHI_U2_TEST status +0xF8)")
    t = tgt(s, k)
    tx, tz = FX.conv(s)(t[3], t[4])
    for i in range(8):                               # the aid refuses (log ': 0') while C204 still plays the exit
        _u().poke(s, st_(s)["base"] + TF8, 0xA5000000 | (look & 4095) << 8 | 0xF0 | (k & 15))
        s.wait_for(lambda: s.word(st_(s)["base"] + TF8) == 0, 10, "Tanner at target %d" % k, fail=False)   # #120: retried below
        time.sleep(0.5)
        p = s.pos()
        if math.hypot(p[0] - tx, p[2] - tz) < 800 or done(s, k):
            if os.environ.get("CHI_C530", "0") == "1":   # #342 (as #332's fin_havana): with C530 (probe default) a switch needs TRIANGLE
                for _ in range(3):                        # (D2 SetupPressButton); a point target is done before any press
                    if s.wait_for(lambda: done(s, k) or st_(s).get("state") != 1, 3, "T%d done (before a press)" % k, fail=False):
                        break
                    s.press("triangle", hold=0.2, gap=0.5)
                    FX.aid(s, "press", "TRIANGLE at T%d (C530 switch press, a real pad press)" % k)
            return True
        s.record("Tanner pose", detail="try %d: Tanner at %d %d, target %d at %d %d: again" % (i, p[0], p[2], k, tx, tz))
        time.sleep(1.0)
    s.check("Tanner set at target %d" % k, False, str(st_(s)))
    return False


def car_to(s, x, z, rot=None, why=""):
    """the player car to D2 (x, z) (full pose: world loaded); rot None = facing along the way from where it stands"""
    if rot is None:
        st = st_(s)
        rot = int(round(math.atan2(x - st["px"], z - st["pz"]) * 4096 / (2 * math.pi))) & 4095
    FX.pose_d2(s, x, z, rot, why)


def car_to_target(s, i, dx=0, dz=0, rot=None):
    t = tgt(s, i)
    car_to(s, t[3] + dx, t[4] + dz, rot, "player car posed at target %d" % i)


def drive_to(s, x2, z2, stop, timeout=40.0, near=300.0, trace=None):
    """real driving (pad: throttle + steering toward the D2 point), until stop() or within `near` (D2) of it"""
    from runner.session import BTN
    cv = FX.conv(s)
    tx, tz = cv(x2, z2)
    t0 = time.time(); last = s.pos(); stuck = rev = 0
    try:
        while time.time() - t0 < timeout:
            if stop():
                return True
            p = s.pos()
            if trace is not None:                    # #120: (frame, car 0 damage, pos)
                trace.append((s.d.frame(), s.word(FX.U.CAR0 + 0x17C) & 0xFFFF, p))
            mvx, mvz = p[0] - last[0], p[2] - last[2]; spd = math.hypot(mvx, mvz); last = p
            dist = math.hypot(tx - p[0], tz - p[2])
            if dist < near * 1.32:
                break
            want = math.atan2(tx - p[0], tz - p[2])
            stuck = stuck + 1 if spd < 20 else 0
            m = 0xFFFF & ~(1 << BTN["cross"])
            if rev:
                m = 0xFFFF & ~(1 << BTN["square"]); rev -= 1
            elif stuck > 15:
                rev = 8; stuck = 0
            elif spd > 30:
                err = (math.atan2(mvx, mvz) - want + math.pi) % (2 * math.pi) - math.pi
                if abs(err) > math.radians(5):
                    m &= ~(1 << BTN["left" if err > 0 else "right"])
                if abs(err) > math.radians(50) and spd > 120:
                    m = (m | (1 << BTN["cross"])) & ~(1 << BTN["square"])
            s.d.cmd("set_input", buttons="0x%04X" % m)
            time.sleep(0.05)
    finally:
        s.release()
    return stop()


def start(s, n, early=None):
    st = FX.start(s, n, early=early)
    if CHEATS.get(n):
        FX.check_cheats(s, CHEATS[n])
    return st


def carp(s, k):
    """Driver 1 car k: x, y, z (D1), heading 0..4095 (+0xF8)"""
    b = _u().CAR0 + _u().CARSZ * k
    return (_u().s32(s.word(b + 0x18)), _u().s32(s.word(b + 0x1C)), _u().s32(s.word(b + 0x20)), s.word(b + 0xF8) & 4095)


def throttle_frames(s, frames, steer_to=None):
    """full throttle for `frames` game frames (frame-counted: fast headless copies), optional steering at a car"""
    from runner.session import BTN
    f0 = s.d.frame() or 0; last = s.pos()
    try:
        while (s.d.frame() or 0) < f0 + frames:
            m = 0xFFFF & ~(1 << BTN["cross"])
            if steer_to is not None:
                p = s.pos(); x, _y, z, _h = carp(s, steer_to)
                mvx, mvz = p[0] - last[0], p[2] - last[2]; last = p
                if math.hypot(mvx, mvz) > 20:
                    err = (math.atan2(mvx, mvz) - math.atan2(x - p[0], z - p[2]) + math.pi) % (2 * math.pi) - math.pi
                    if abs(err) > math.radians(4):
                        m &= ~(1 << BTN["left" if err > 0 else "right"])
            s.d.cmd("set_input", buttons="0x%04X" % m)
            time.sleep(0.02)
    finally:
        s.release()


def ram(s, k, stop, tries=12, back=2600.0, side=True, ahead=0.0, frames=75, what="ram"):
    """INFINITE MASS rams on car k: the player car held `back` D1 from it (side: across its heading; else head-on
    from `ahead` D1 in front of it on its heading), released, full throttle at it; until stop()"""
    FX.aid(s, "ram pose", "player car posed %d D1 from car %d before each ram" % (back, k))
    for i in range(tries):
        if stop():
            return True
        x, y, z, h = carp(s, k)
        if side:
            a = 2 * math.pi * ((h + 1024 * (1 if i % 2 else -1)) & 4095) / 4096.0
            px, pz = x + back * math.sin(a), z + back * math.cos(a)
        else:
            a = 2 * math.pi * h / 4096.0
            px, pz = x + (ahead + back) * math.sin(a), z + (ahead + back) * math.cos(a)
        face = int(round(math.atan2(x - px, z - pz) * 4096 / (2 * math.pi))) & 4095
        FX.hold(s, px, y + 80, pz, face)
        time.sleep(0.35)
        p0 = s.pos()
        FX.release(s)
        throttle_frames(s, frames, steer_to=k)
        time.sleep(0.3)
        s.record(what, detail="try %d: car %d at %d %d, %s; player held %d %d -> %s -> %s (#120)" % (
            i, k, x, z, st_(s).get("msg"), px, pz, p0, s.pos()))
    return stop()


def end_check(s, what):
    return FX.finish_check(s, what)


# ---- missions -----------------------------------------------------------------------------------------------------
def m22(s, F):
    """Beat the train (car, 45 s): T0 = the car on the track (steal), T1 = the bridge point (r 5359) -> timer 10 s, doors
    locked -> T2 (r 490) -> complete. The train (TriggerEvent 0) runs south on x -68855 from z 982000 at 123 / frame and
    reaches T0 at ~frame 1382. Aids: player car posed beside the track at the bridge (east, out of the train's way), the
    door aid into T0; the last leg (13k D2 south-east, off the track) is DRIVEN by pad."""
    st = start(s, 22)
    # #120 (C356): the Vegas train now wrecks the T0 car when it reaches it (~core f1382, 'Failed.' + 'Your vehicle's
    # wrecked.' as soon as Tanner takes it); the full pose (2 world waits + ground re-pose, ~13 s = ~1100 frames on a
    # fast host) was too slow -> quick held pose after the played intro's release, one world wait, release, out, in.
    FX.wait_released(s)
    t0 = tgt(s, 0)
    x1, z1 = FX.conv(s)(t0[3] + 3000, t0[4] + 2500)
    FX.aid(s, "pose", "player car held east of the track at the bridge (T1 radius), quick pose")
    FX.hold(s, x1, 81, z1, 2048)                     # (D1 y up = negative; ground there ~161)
    time.sleep(0.5)
    s.wait_world(what="world at the bridge (held)")
    s.wait_for(lambda: tgt(s, 0)[6] > 0 or not running(s), 20, "T1 done -> car target 0 created", fail=False)
    FX.release(s)
    time.sleep(0.8)
    s.record("M22", detail="released at the bridge: core f%d, player %s" % (st_(s).get("frame", 0), s.pos()))
    get_out(s)
    k = getin_target(s, 0)
    _u().wait_state(s, lambda st: (st["done"] & 3) == 3 or st["state"] != 1, 20, "T0 + T1 done (in the car at the bridge)")
    s.record("M22", detail="in T0 (car %d), timer %d s, core f%d" % (k, st_(s)["timer"], st_(s)["frame"]))
    t2 = tgt(s, 2)
    dmg = lambda: "car0 damage %d / max %d, pos %s" % (s.word(FX.U.CAR0 + 0x17C) & 0xFFFF, s.word(0x80096E7C) & 0xFFFF, s.pos())
    s.record("M22 car", detail="taken: " + dmg())                 # #120 diagnostics
    stop2 = lambda: done(s, 2) or not running(s)
    # #120 (C356): T0 is now Driver 2's own model (D2 model 2 = not in day Las Vegas' civilian set -> the special slot, C354);
    # the pad bot overshot / dropped it off the track bridge and ran out of the 10 s (x4) -> one pose at T2 (r 490)
    car_to_target(s, 2)
    return end_check(s, "rescued him off the track")


def m23(s, F):
    """Car bomb (foot, 180 s): into the bomb car T0 (+ T2 at the start) -> doors locked -> T4 (r 524) 'Get out the car and
    into the alleyway.' (timer 10 s) -> on foot to T5 (r 500) -> complete. Aids: door aid, car posed at T4, Tanner at T5."""
    start(s, 23)
    getin_target(s, 0)
    _u().wait_state(s, lambda st: (st["done"] & 5) == 5 or st["state"] != 1, 20, "T0 + T2 done")
    car_to_target(s, 4, dx=200, dz=400)              # NE inside the 524 ring: the casino pool (water) is SW of T4
    wait_done(s, 4, 20)
    wait_msg(s, "alleyway", 10)
    get_out(s)
    tanner_at(s, 5)
    return end_check(s, "bomb car left at the casino, Tanner in the alley")


def m24(s, F):
    """Get back to the safehouse (foot, 120 s, felony 1000): any car (T0) -> T7 (r 500, 'Lose the tail.') -> complete.
    Aids: IMMUNITY (cheat), door aid, car posed at T7."""
    start(s, 24)
    getin_target(s, 0)
    car_to_target(s, 7)
    return end_check(s, "at the safehouse, no tail")


def m25(s, F):
    """The bank job (foot, 140 s): Tanner action T3 (bank switch, 30 frames) -> TriggerEvent 5 (DOOR01 opens) -> T7 (r 10000)
    -> mid-mission cutscene 1 (car moved) + 180 s, doors locked, felony 2000 -> T12 (r 8000, lose the tail) -> unlocked ->
    T13 (r 490, in a car: the lock-up) -> T14 Tanner action 'Close the door.' -> TriggerEvent 6 -> complete.
    Aids: IMMUNITY, Tanner at T3 / T14, door aid into T0, car posed at T7 / T12 / T13."""
    start(s, 25)
    time.sleep(1.0)
    tanner_at(s, 3, 0)
    wait_done(s, 3, 20, "T3 (the bank switch) done")
    getin_target(s, 0)
    car_to_target(s, 7)
    wait_done(s, 7, 30, "T7 done (cutscene 1)")
    time.sleep(3.0)
    car_to_target(s, 12)
    wait_done(s, 12, 30, "T12 done (no tail)")
    car_to_target(s, 13)
    wait_done(s, 13, 30, "T13 done (in the lock-up)")
    get_out(s)
    tanner_at(s, 14, 0)
    return end_check(s, "the lock-up door closed")


def m27(s, F):
    """Get Jones to the airport (car, 210 s, felony 2000, doors locked): T8 (r 490, lose the tail) -> complete.
    Aids: IMMUNITY, car posed at T8."""
    start(s, 27)
    car_to_target(s, 8)
    return end_check(s, "Jones at the airport")


def m29(s, F):
    """Get to the car lot without a tail (foot, 180 s): T0 car -> T3 (r 10000; T2 r 15000 lose the tail) -> cutscene ->
    complete. Aids: IMMUNITY, door aid, car posed at T3."""
    start(s, 29)
    getin_target(s, 0)
    car_to_target(s, 3)
    return end_check(s, "at the car lot")


def m30(s, F):
    """Vasquez's supplies (foot, 150 s): T0 car -> T6 / T10 / T11 (yard door switch, Tanner action) -> TriggerEvent 4 (door
    opens) -> detonators T12..T14 (Tanner actions, BombTimer 15 s) -> T15 (r 524, get clear) -> complete.
    Aids: IMMUNITY, door aid, car posed at T11, Tanner at T11..T15."""
    start(s, 30)
    getin_target(s, 0)
    car_to_target(s, 11, dz=-1500)
    get_out(s)
    tanner_at(s, 11, 2048)
    wait_done(s, 11, 20, "T11 (yard door switch) done")
    time.sleep(4.0)                                  # the switch animation
    for k in (12, 13, 14):
        tanner_at(s, k, 0)
        wait_done(s, k, 20, "T%d (detonator) done" % k)
    tanner_at(s, 15, 0)
    return end_check(s, "3 detonators planted, got clear")


def lead_words(s):
    import struct
    w = struct.unpack("<4i", s.ram(st_(s)["base"] + 0x80, 16))
    return dict(on=w[0] & 0xFF, fake=(w[0] >> 16) & 1, car=w[1], dmg=w[2], speed=w[3])


def m28(s, F):
    """Steal the keys (foot, 240 s): T0 car -> the lead car T2 (Driver 2's lead AI, CNR + to-be-stolen, maxDamage 6000)
    wrecked by rams -> 'Get in and take the key.' -> into it -> complete.
    Aids: INFINITE MASS + INVINCIBILITY, door aid, car posed 3000 behind the lead, ram poses."""
    start(s, 28)
    getin_target(s, 0)
    k = slot(s, 2)
    x, y, z, h = carp(s, k)
    a = 2 * math.pi * h / 4096.0
    FX.aid(s, "pose", "player car posed 3000 D1 behind the lead")
    s.pose(x - 3000 * math.sin(a), z - 3000 * math.cos(a), a)
    s.wait_for(lambda: lead_words(s)["fake"] == 0, 15, "lead out of FakeMotion", fail=False)
    stop = lambda: lead_words(s)["dmg"] >= 6000 or not running(s) or any("take the key" in m for m in _u().messages(s))
    ram(s, k, stop, tries=20, back=1800, side=False, ahead=600, frames=60, what="ram lead")
    s.record("M28", detail="lead %s" % lead_words(s))
    wait_msg(s, "take the key", 15)
    time.sleep(1.0)
    get_out(s)
    FX.getin(s, slot(s, 2))
    return end_check(s, "lead wrecked and stolen")


def m31(s, F):
    """Vasquez' cars (Rio map, foot, 360 s): T0 car -> T3 (r 4262) + into the bus T4 -> locked, 'Now go wreck Vasquez'
    cars.' -> T5 (r 3062) + T6..T10 wrecked (CNR, damage 7500..10000) -> +60 s, unlocked -> T12 (r 593, lose the tail) ->
    complete. Aids: IMMUNITY + INVINCIBILITY + INFINITE MASS, door aid, car posed at T3 / T5 / T12, ram poses."""
    start(s, 31)
    getin_target(s, 0)
    t4 = tgt(s, 4)
    car_to(s, t4[3] + 1500, t4[4], None, "player car posed beside the bus (T3)")
    get_out(s)
    getin_long(s, 4)
    _u().wait_state(s, lambda st: (st["done"] & 0x18) == 0x18 or st["state"] != 1, 20, "T3 + T4 done (in the bus)")
    car_to_target(s, 5)
    for i in range(6, 11):
        k = slot(s, i)
        # #120: the bus (INFINITE MASS) covers only ~500 D1 in 70 frames from rest on build-wip e53bdc86+ -> from 1500, 110 frames
        ram(s, k, lambda i=i: done(s, i) or not running(s), tries=15, back=1500, side=True, frames=110, what="ram T%d" % i)
        cb = FX.U.CAR0 + k * FX.U.CARSZ                  # #120: diagnostics (T6 / T7 in slots 1 / 2 never took damage once)
        rec = s.ram(FX.U.REC + 0x50 * (k - 1), 0x50)
        s.record("T%d car %d" % (i, k), detail="damage %d xyz %s rec %s car %s" % (s.word(cb + 0x17C) & 0xFFFF, FX.car_xyz(s, k),
                                                                           rec[:0x20].hex(), s.ram(cb, 0x10).hex()))
        s.check("T%d wrecked" % i, done(s, i), str(st_(s)))
    _u().wait_state(s, lambda st: st["done"] & (1 << 5) or st["state"] != 1, 20, "T5 done")
    wait_msg(s, "lock up", 15)
    car_to_target(s, 12)
    return end_check(s, "Vasquez' cars wrecked, back at the lock up")


def _havana():
    import importlib.util
    from pathlib import Path
    spec = importlib.util.spec_from_file_location("u2c_fin_havana", str(Path(__file__).with_name("fin_havana.py")))
    m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
    return m


def m26(s, F):
    """Steal the ambulance (car, dusk, felony 1500): T0 = the ambulance's chase stream (cut 2; maxDamage 8 x 3/4 = 6 hits,
    RegisterChaseHit = U2-D's CHI_U2_CHASEHIT=1) -> confused, the driver runs, 'Get in the ambulance.' (to be stolen) + T1
    (a parked cop car, CF_ESCAPE: done while cops pursue) -> 'Take him to the safe house.' 180 s, doors locked -> T3 (r 500)
    -> complete. Aids: INVINCIBILITY + INFINITE MASS (NOT IMMUNITY: T1 needs a pursuit), U2-B's plugin ram cycles
    (chicago/u2/u2_aids_b.c status +0xA4 mode 2, from core frame ~2), door pose into the ambulance, car posed at T3.
    Needs a build with u2_aids_b.c + CHI_U2_CHASEHIT (build-u2b until the build-wip window)."""
    H = _havana()
    start(s, 26, early=lambda st: H.chase_aid(s, F, 2, 1400, "ram cycles: player car set 1400 D2 behind the ambulance every 36 frames"))
    if not H.ram_chase(s, F, 0):
        return end_check(s, "ambulance rammed to a halt")
    k = tgt(s, 0)[6]
    if os.environ.get("U2_DIAG26") == "1":           # #120 diagnostics: the released ambulance's Driver 1 words
        cb, rb = FX.U.CAR0 + k * FX.U.CARSZ, FX.U.REC + 0x50 * (k - 1)
        smp = []
        for _ in range(40):
            smp.append((s.d.frame(), st_(s).get("frame"), s.ram(rb, 2).hex(), FX.U.s32(s.word(cb + 0x18)), FX.U.s32(s.word(cb + 0x20)),
                        FX.U.s32(s.word(cb + 0xC8)), FX.U.s32(s.word(cb + 0xD0)), s.pos()[0], s.pos()[2],
                        FX.U.s32(s.word(FX.U.CAR0 + 0xC8)), FX.U.s32(s.word(FX.U.CAR0 + 0xD0)), s.word(0x8009677C), s.word(0x80096780)))
            time.sleep(0.08)
        s.record("diag26", detail=str(smp))
    # #120 (C356): T1 = the parked cop car right at the ambulance (CF_ESCAPE: done once cops pursue; on build-wip
    # e53bdc86+ it sees the player at once, f4) -> felony 1500 + rams, pursuit on -> Driver 2's TannerStuckInCar (ai.c:
    # felony > 658 and the position known) refuses every exit, and the cops' rams wreck the stopped ambulance
    # ('Your vehicle's wrecked.'). A player loses the cops first: the car is posed away from them (toward the safe house
    # T3) until Driver 1's pursuit word (0x8009770C, read only) is 0, then out; the door aid takes Tanner to the
    # ambulance (a mission car: never pinged out, u2_plugin.c).
    pur = lambda: FX.U.s32(s.word(0x8009770C))
    ta = tgt(s, 0)
    if os.environ.get("U2_M26_OLD") != "1":
        # #166 (C470): the ram aid leaves the player's car stopped against the released ambulance with the cops ramming it
        # (felony 4096): their rams wrecked the ambulance (16500 -> 22000+ D1 = 'Your vehicle's wrecked.' f568 / f642, runs
        # 193418 / 011233) before the slow full pose (world waits, ~100 frames) moved the player. A player drives off at
        # once: the frame-exact plugin pose takes the car 14000 D2 away first, the world wait after it.
        s.record("player car damage", detail="%d of max %d (C204 refuses every exit at max: Driver 1's wrecked-car rule)" % (
            s.word(FX.U.CAR0 + 0x17C) & 0xFFFF, s.word(0x80096E7C) & 0xFFFF))
        x1, z1 = FX.conv(s)(ta[3] + 14000, ta[4])
        H.pose_car(s, F, x1, z1, 1024, why="player car straight off the released ambulance (14000 D2 east)", settle=False)
        s.wait_world(what="world after the quick pose")
    def lost(hold=1.5 if os.environ.get("U2_M26_OLD") == "1" else 0.3):   # pursuit 0 for `hold` s in a row
        # (#166: 0.3 s - Driver 1's cops re-acquire within ~1 s at felony 3800+ (f1825 'exit request: stuck 1 ... pursuit 2'
        # right after a 1.5 s 'lost'); Driver 2's TannerStuckInCar lets him out the moment the position is unknown)
        t1 = None
        def f():
            nonlocal t1
            if pur() >= 1:
                t1 = None; return not running(s)
            t1 = t1 or time.time()
            return time.time() - t1 >= hold
        return f
    # (within D2's 24000 ping-out range of the ambulance: D2's CheckPingOut drops a mission car farther away)
    ta = tgt(s, 0)
    far = os.environ.get("U2_M26_FAR") == "1"        # #120 C356 test: lose them FAR away (> 24000 D2), come back on foot
    t3 = tgt(s, 3)
    spots = [(t3[3] + dx, t3[4] + dz) for dx, dz in ((0, 0), (9000, 0), (0, 9000), (-9000, 0), (0, -9000))] if far else [(ta[3] + dx, ta[4] + dz) for dx, dz in ((14000, 0), (0, 14000), (-14000, 0), (0, -14000), (10000, 10000), (-10000, -10000))]
    out = False
    for i, (x, z) in enumerate(spots):
        if not running(s):
            break
        if pur() >= 1 or far:
            car_to(s, x, z, None, "player car posed away from the pursuing cops, spot %d" % i)
            # #169: U2_M26_LOSE = s per spot (default 30; a spot the cops still watch wastes the mission timer: sub 2 out of time)
            if not s.wait_for(lost(), float(os.environ.get("U2_M26_LOSE", "30")), "pursuit lost (0 for 1.5 s)", fail=False, poll=0.05):
                continue
        old = os.environ.get("U2_M26_OLD") == "1"
        for _ in range(3 if old else 8):             # out at once (C204: stuck while the cops know where he is)
            if not old:                              # #166: tap only in a frame the cops lost him (pursuit word 0) and the car is at
                # rest (TannerStuckInCar's speed check: 'exit request: stuck 1 (... pursuit 0 speed -157065 ...)', run 064631)
                ws = lambda: abs(FX.U.s32(s.word(FX.U.CAR0 + 0x104)))
                s.wait_for(lambda: ws() < 8192 or not running(s), 4, "player car at rest before the exit tap", fail=False, poll=0.03)
                s.wait_for(lambda: pur() < 1 or not running(s), 4, "pursuit 0 before the exit tap", fail=False, poll=0.03)
            FX.U.tap2(s, ("up", "triangle"), 4)
            if s.wait_for(lambda: st_(s).get("ptype") == 2, 3 if old else 1.5, "on foot", fail=False):
                out = True; break
        if out:
            break
        s.record("cops", detail="spot %d: exit refused, pursuit %d felony %d" % (i, pur(), FX.U.s32(s.word(0x80097708))))
    s.check("out of the car after losing the cops", out, "pursuit %d felony %d %s" % (pur(), FX.U.s32(s.word(0x80097708)), st_(s)))
    if not out:
        return end_check(s, "could not lose the cops")
    if far:                                          # the ambulance was pinged out (D2: PingOutCar) -> Tanner back at its
        s.record("far", detail="T0 slot %d, log %s" % (tgt(s, 0)[6], [l[-90:] for l in _u().u2_log(s) if "beyond D2" in l][-2:]))
        tanner_at(s, 0)                              # last spot (T0's point): MRRequestCar makes the car again (< 18000)
        s.wait_for(lambda: tgt(s, 0)[6] > 0 or not running(s), 30, "T0's car made again (MRRequestCar)", fail=False)
        s.record("far", detail="T0 slot %d, made %s" % (tgt(s, 0)[6], [l[-90:] for l in _u().u2_log(s) if "car target ->" in l][-1:]))
    k = tgt(s, 0)[6]
    mdl = s.ram(FX.U.REC + 0x50 * (k - 1) + 0x10, 1)[0] if k and k > 0 else -1
    up = s.word(FX.U.CAR0 + k * FX.U.CARSZ + 0xC) & 0xFFFF if k and k > 0 else 0
    up = up - 0x10000 if up >= 0x8000 else up            # m11 (the car's up axis . y: 4096 upright)
    s.check("T0 car %s is still the ambulance (Driver 1 model 5 = the D2 special) and upright" % k, mdl == 5 and up > 2048,
            "model %s m11 %d" % (mdl, up))                # #120: a record handed to another car / a car on its side
    if os.environ.get("U2_M26_OLD") != "1":
        # #166 (C470): C248 (user rule Q105, beyond Driver 2) refuses every car while ANY Driver 1 cop is still in its pursuit
        # state 4 ('C248 TRIANGLE refused: a pursuit is on (position known 0)', run 204929: 6 door poses, out of time). Driver
        # 1's cops drop back to patrol on their own once he is lost: wait for that (on foot, out of their sight), then the door.
        cop4 = lambda: sum(1 for i in range(22) if s.ram(FX.U.REC + 0x50 * i + 1, 1)[0] == 4)
        if os.environ.get("CHI_C474") == "1":        # #169 C474: the door rule counts state 4 only while the cops know the position
            s.wait_for(lambda: cop4() == 0 or pur() < 1 or not running(s), 60, "no pursuit by C474's rule (cops lost him)", fail=False, poll=0.2)
        else:
            s.wait_for(lambda: cop4() == 0 or not running(s), 60, "no Driver 1 cop in pursuit any more (C248)", fail=False, poll=0.2)
        s.record("C474 door", detail="state-4 records %d, position known %d" % (cop4(), pur()))
    FX.getin(s, k)
    for i in range(6):                               # T1: a pursuit (felony 1500 from the script); ram the parked cop car
        if done(s, 1) or not running(s):
            break
        if s.wait_for(lambda: done(s, 1), 8, "T1 (cops in pursuit)", fail=False):
            break
        kc = tgt(s, 1)[6]
        if kc and kc > 0:
            ram(s, kc, lambda: done(s, 1) or not running(s), tries=2, back=2200, side=True, frames=60, what="ram cop car T1")
    s.check("T0 + T1 done (in the ambulance, cops on the tail)", (st_(s).get("done", 0) & 3) == 3, str(st_(s)))
    wait_msg(s, "safe house", 15)
    car_to_target(s, 3)
    return end_check(s, "the driver at the safe house")


CHEATS = {22: ["INVINCIBILITY"], 23: ["IMMUNITY", "INVINCIBILITY"], 24: ["IMMUNITY", "INVINCIBILITY"], 25: ["IMMUNITY", "INVINCIBILITY"],
          26: ["INVINCIBILITY"], 27: ["IMMUNITY", "INVINCIBILITY"], 28: ["INVINCIBILITY", "INFINITE MASS"],
          29: ["IMMUNITY", "INVINCIBILITY"], 30: ["IMMUNITY", "INVINCIBILITY"], 31: ["IMMUNITY", "INVINCIBILITY", "INFINITE MASS"]}


def _wrap(n, fn):
    def run(s, F):
        global FX
        FX = F
        ch = CHEATS.get(n, [])
        if ch:
            F.select_cheats(s, ch)
        return fn(s, F)
    return run


FIN = {n: _wrap(n, f) for n, f in {22: m22, 23: m23, 24: m24, 25: m25, 26: m26, 27: m27, 28: m28, 29: m29, 30: m30, 31: m31}.items()}

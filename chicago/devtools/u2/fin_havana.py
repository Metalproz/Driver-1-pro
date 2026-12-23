"""U2-B (C268 finish round, 10.11.): FUNCTIONAL finishes of the Havana story missions M11, M13-M20 and M21 (Las Vegas map,
Havana's chapter). FIN = {mission: fn(s, F)}; F = devtools/u2/finish.py (U2-A), F.U = runner u2_mission.
Run (from chicago/devtools): MISSION=n MODE=functional python -m runner run u2_mission --port 4463 --copy u2b1 --build build-u2b

Plugin test aids used here (chicago/u2/u2_aids_b.c, CHI_U2_TEST only; they move the PLAYER, nothing of the mission):
- status +0xA4 = 0xA5 << 24 | mode << 16 | dist: chase follow (mode 1: the player's car on the chase stream car's trail
  `dist` D2 behind it, every frame, with its velocity) / ram cycles (mode 2: set `dist` behind every 36 frames with a
  closing speed, Driver 1's physics makes the contact); 0 = off. Frame-exact from core frame ~2.
- status +0xB8 = 2 with +0xB0 / +0xB4 (D1 x / z) / +0xBC (heading): the player's car (or Tanner) set there at once.
Existing aids: +0xE0 (Tanner at a car's door, F.getin), +0xF8 (Tanner set down at a target, #89)."""
import math, os, time

A4, B0, B4, B8, BC, F8 = 0xA4, 0xB0, 0xB4, 0xB8, 0xBC, 0xF8


# ---- helpers ------------------------------------------------------------------------------------------------------
def base(F, s):
    return F.U.status(s)["base"]


def chase_aid(s, F, mode, dist, why=""):
    """plugin follow / ram aid (mode 0 off, 1 follow, 2 ram); acknowledged when the plugin clears the 0xA5 byte"""
    b = base(F, s)
    F.U.poke(s, b + A4, 0xA5000000 | (mode & 0xFF) << 16 | (dist & 0xFFFF))
    if mode:
        F.aid(s, "chase " + ("follow" if mode == 1 else "ram"), why or "player car on the chase car's trail %d D2 behind" % dist)
    s.wait_for(lambda: s.word(b + A4) >> 24 == 0, 15, "follow aid mode %d acknowledged" % mode, poll=0.03, fail=bool(mode))   # #332: 5 -> 15 s (M11's played intro is 158 frames ~5.3 s; the aid acts after it)


def pose_car(s, F, x1, z1, h, why="", settle=True):
    """plugin pose (frame-exact, at rest): the player's car / Tanner at D1 (x1, z1) heading h (0..4095)"""
    b = base(F, s)
    for o, v in ((B0, int(x1)), (B4, int(z1)), (BC, int(h) & 4095)):
        F.U.poke(s, b + o, v)
    F.U.poke(s, b + B8, 2)
    s.wait_for(lambda: s.word(b + B8) == 0, 5, "plugin pose done", poll=0.03)
    F.aid(s, "pose", why or "player posed at D1 %d %d" % (x1, z1))
    if settle:
        s.wait_world(what="world after the plugin pose")
        s.ensure_area()


def tgt(s, F, i):
    return F.U.target(s, F.U.status(s), i)


def to_target(s, F, i, back=0, rot=None, why=""):
    """full pose (world loaded) of the player at target i's point (D2), `back` D2 units short of it along rot"""
    t = tgt(s, F, i)
    x, z = t[3], t[4]
    r = 0 if rot is None else rot
    if back:
        a = 2 * math.pi * r / 4096.0
        x, z = x - back * math.sin(a), z - back * math.cos(a)
    F.pose_d2(s, int(x), int(z), r, why or "player posed at T%d" % i)


def done(s, F, i):
    return bool(F.U.status(s)["done"] & (1 << i))


def wait_done(s, F, i, timeout=30, fail=True):
    return F.U.wait_state(s, lambda st: st["done"] & (1 << i) or st["state"] != 1, timeout, "T%d done" % i) if fail else \
        s.wait_for(lambda: done(s, F, i) or F.U.status(s)["state"] != 1, timeout, "T%d done" % i, fail=False)


def get_out(s, F):
    for _ in range(3):
        if F.U.status(s)["ptype"] == 2:
            return True
        F.U.tap2(s, ("up", "triangle"), 4)
        s.wait_for(lambda: F.U.status(s)["ptype"] == 2, 6, "out of the car", fail=False)
    return F.U.status(s)["ptype"] == 2


def tanner_at_target(s, F, i, look=0):
    """#89's aid +0xF8: Tanner (on foot) set down at target i"""
    F.U.poke(s, base(F, s) + F8, 0xA5000000 | (look & 4095) << 8 | 0xF0 | i)
    s.wait_for(lambda: s.word(base(F, s) + F8) == 0, 6, "Tanner at T%d" % i, fail=False)
    F.aid(s, "Tanner pose", "Tanner set down at T%d" % i)
    if os.environ.get("CHI_C530", "0") == "1":     # #332: with C530 (probe default) a switch needs TRIANGLE (D2 SetupPressButton), as a player
        for _ in range(3):
            if s.wait_for(lambda: done(s, F, i) or F.U.status(s)["state"] != 1, 3, "T%d done (before a press)" % i, fail=False):
                break
            s.press("triangle", hold=0.2, gap=0.5)
            F.aid(s, "press", "TRIANGLE at T%d (C530 switch press, a real pad press)" % i)


def car_slot_of(s, F, i):
    """Driver 1 car slot of car target i (0 = the player drives it, -1 = none)"""
    return tgt(s, F, i)[6]


def nearest_car(s, F, maxd=3000.0, skip=()):
    """the nearest Driver 1 car (1..24) to the player (D1): getting back into a car the player just left"""
    px, py, pz, _ = F.car_xyz(s, 0)
    best = None
    for k in range(1, 25):
        if k in skip:
            continue
        x, y, z, _ = F.car_xyz(s, k)
        d = math.hypot(x - px, z - pz)
        if (x or z) and d < maxd and (best is None or d < best[0]):
            best = (d, k)
    return best[1] if best else None


def elog(s):
    """the U2 + U2E2 lines of the running copy's log (F.U.u2_log only has 'driver.chicago: U2 ' lines)"""
    import glob, os
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return [l.strip() for l in open(src, encoding="latin1") if "driver.chicago: U2" in l]
    except OSError:
        return []


def getin_any(s, F, k, tries=4):
    """into car k by a Tanner pose at its left door (plugin pose, +0xB8 = 2) + TRIANGLE (C204's rules); works for every
    slot incl. the own parked car 24 (the +0xE0 aid takes traffic slots only)"""
    for fwd in (80, 320, 660, 200)[:tries]:          # (C245: a truck door window sits further forward: 184..464 / 523..803)
        x, y, z, h = F.car_xyz(s, k)
        sd = (h + 3072) & 4095
        a, b = 2 * math.pi * sd / 4096.0, 2 * math.pi * h / 4096.0
        tx, tz = x + 260 * math.sin(a) + fwd * math.sin(b), z + 260 * math.cos(a) + fwd * math.cos(b)
        pose_car(s, F, tx, tz, (sd + 2048) & 4095, settle=False, why="Tanner at car %d's door" % k)
        time.sleep(0.3)
        s.press("triangle", gap=3.0)
        if s.wait_for(lambda: F.U.status(s)["ptype"] == 1, 8, "into car %d" % k, fail=False):
            return True
    return False


def into_car(s, F, k):
    if F.U.status(s)["ptype"] == 1:
        return True
    ok = bool(k) and k > 0 and getin_any(s, F, k)
    s.check("into car %s" % k, ok, str(F.U.status(s)))
    return ok


def lead_words(s, F):
    import struct
    w = struct.unpack("<4i", s.ram(base(F, s) + 0x80, 16))
    return dict(on=w[0] & 0xFF, dstate=(w[0] >> 8) & 0xFF, fake=(w[0] >> 16) & 1, car=w[1], dmg=w[2], speed=w[3])


def lockup(s, F, reach, opn, inside, close, car_ti=None, rot=0):
    """Havana's lock-up (havanaFixed[0] DOOR = TriggerEvent 2, #89): to `reach` (a point; the doors are locked until then),
    on foot to the action point `opn` (the script opens the door), back into the car (car target car_ti, else the nearest),
    into the lock-up (`inside`, must be in a car), on foot to the action point `close` (the script shuts it)"""
    to_target(s, F, reach, rot=rot, why="teleport-drive to the lock-up (T%d)" % reach)
    wait_done(s, F, reach, 30)
    get_out(s, F)
    k = car_slot_of(s, F, car_ti) if car_ti is not None else nearest_car(s, F)
    tanner_at_target(s, F, opn)
    wait_done(s, F, opn, 30)
    s.wait_for(lambda: any("TriggerEvent 2" in l for l in elog(s)), 10, "the lock-up door opens (TriggerEvent 2)", fail=False)
    if car_ti is not None:
        k = car_slot_of(s, F, car_ti)
    if not k or k <= 0:
        k = nearest_car(s, F, 6000)
    into_car(s, F, k)
    t = tgt(s, F, inside)
    x1, z1 = F.conv(s)(t[3], t[4])
    pose_car(s, F, x1, z1, rot, why="player's car set inside the lock-up (T%d)" % inside)
    wait_done(s, F, inside, 30)
    get_out(s, F)
    tanner_at_target(s, F, close)
    wait_done(s, F, close, 30, fail=False)


def ram_chase(s, F, ti, timeout=240):
    """ram cycles (plugin aid mode 2, started by the caller) until car target ti stops being a chase (RegisterChaseHit
    counted it down: SetCarToBeStolen makes it a parked steal target, type 1) or the mission ends"""
    t0, last = time.time(), 0
    while time.time() - t0 < timeout:
        st = F.U.status(s)
        if st["state"] != 1:
            break
        t = F.U.target(s, st, ti)
        if t[9] != 3:
            break
        if time.time() - last > 4:
            last = time.time()
            s.record("ram", detail="core f%d T%d hits left %d chase %s timer %d msg %r" % (st["frame"], ti, t[13], F.U.chase_status(s, st), st["timer"], st["msg"]))
        time.sleep(0.25)
    chase_aid(s, F, 0, 0)
    t = tgt(s, F, ti)
    ok = t[9] == 1 and F.U.status(s)["state"] == 1
    s.check("chase target T%d rammed to a halt (hits counted by the mission)" % ti, ok,
            "target %s state %s msgs %s" % (list(t[6:14]), F.U.status(s)["state"], F.U.messages(s)[-3:]))
    return ok


def ram_lead(s, F, k, stop, tag, n=40, behind=1200, drive_s=2.0):
    """rear rams on a lead AI car: the player's car set (plugin pose, at rest on the ground) on the lead's own trail ~behind
    D1 back, facing it, then the pad drives into it (pure pursuit, full throttle) for drive_s; repeated until stop()"""
    trail, rams = [], 0
    while rams < n and not stop() and F.U.status(s)["state"] == 1:
        lx, ly, lz, lh = F.car_xyz(s, k)
        trail.append((lx, lz))
        back = [p for p in reversed(trail) if math.hypot(p[0] - lx, p[1] - lz) >= behind]
        if back:
            px, pz = back[0]
        else:
            a = 2 * math.pi * lh / 4096.0
            px, pz = lx - behind * math.sin(a), lz - behind * math.cos(a)
        ph = int(round(math.atan2(lx - px, lz - pz) * 4096 / (2 * math.pi))) & 4095
        pose_car(s, F, px, pz, ph, settle=(rams == 0), why="player car ~%d D1 behind lead %s on its trail, facing it" % (behind, tag))
        t0 = time.time()
        while time.time() - t0 < drive_s and not stop():
            px_, py_, pz_, prot = F.car_xyz(s, 0); lx, ly, lz, lh = F.car_xyz(s, k)
            trail.append((lx, lz))
            want = math.atan2(lx - px_, lz - pz_)
            err = (want - 2 * math.pi * prot / 4096 + math.pi) % (2 * math.pi) - math.pi
            s.hold(*(["cross"] + (["right"] if err > 0.06 else ["left"] if err < -0.06 else [])))
            time.sleep(0.05)
        s.release()
        rams += 1
        trail = trail[-300:]
        s.record("lead %s ram %d" % (tag, rams), detail=str(lead_words(s, F)))
    return rams


# ---- missions -----------------------------------------------------------------------------------------------------
def m16(s, F):
    """'Follow up the Rosanna Soto clue' (Havana dusk, timer 220 s): the player starts on ferry 2 as it leaves (CutsceneEvent
    1 = TriggerEvent 1, #89 r4); T8 = the docks point (r 524) far south -> complete. Aids: the ride is real; then one pose
    at T8 (the point check fires)."""
    F.start(s, 16)
    s.wait_for(lambda: F.U.status(s)["frame"] >= 420 or F.U.status(s)["state"] != 1, 400, "the ferry crossing (core frame 420)")
    st = F.U.status(s)
    s.record("after the ferry", detail="player D2 %d %d state %d" % (st["px"], st["pz"], st["state"]))
    to_target(s, F, 8, back=0, why="teleport-drive to the docks point T8")
    return F.finish_check(s, "posed at the docks point")


def m18(s, F):
    """'Tail Jericho' (Havana night, doors locked): T1 = the chase stream car with the proximity rules (fail < 4000 'He saw
    you', > 15900 D2 'lost him'); it completes when the stream ends (gInGameChaseActive 0) -> PlayCutscene(1) -> complete.
    Aids: plugin follow, the player's car on Jericho's trail 9500 D2 behind him from core frame ~2."""
    F.start(s, 18, early=lambda st: chase_aid(s, F, 1, 9500, "player car on Jericho's trail 9500 D2 behind (tail band 4000..15900)"))
    t0 = time.time(); last = 0
    while time.time() - t0 < 400 and F.U.status(s)["state"] == 1:
        if time.time() - last > 5:
            st = F.U.status(s); cs = F.U.chase_status(s, st); last = time.time()
            s.record("tail", detail="core f%d chase %s proxy %d timer %d msg %r" % (st["frame"], cs, s.word(st["base"] + 0xDC), st["timer"], st["msg"]))
        time.sleep(0.5)
    return F.finish_check(s, "tailed Jericho to the end of his drive")


def m11(s, F):
    """'Steal the ammunition truck' (Havana day): T1 = the truck's chase stream (7 hits x 3/4 = 5, RegisterChaseHit), then
    the driver runs ('Get in.') -> T1 steal -> 'Drive the ammunition back to the lock up' (+90 s) -> the lock-up chain
    T4 (reach) / T5 (open) / T6 (inside) / T8 (close) -> complete. Aids: INVINCIBILITY + IMMUNITY (Cheats screen),
    plugin ram cycles behind the truck, door pose into the truck, teleport to the lock-up, Tanner poses at the switches."""
    F.select_cheats(s, ["INVINCIBILITY", "IMMUNITY"])   # IMMUNITY: felony 4096 + pursuit = TannerStuckInCar; INFINITE MASS rams threw the truck 17k up
    F.start(s, 11, early=lambda st: chase_aid(s, F, 2, 1400, "ram cycles: player car set 1400 D2 behind the truck every 36 frames"))
    if not ram_chase(s, F, 1):
        return F.finish_check(s)
    get_out(s, F)
    into_car(s, F, car_slot_of(s, F, 1))
    wait_done(s, F, 1, 20)
    lockup(s, F, 4, 5, 6, 8, car_ti=1)
    return F.finish_check(s, "rammed, stolen, driven into the lock-up")


def m13(s, F):
    """'Stop the explosives truck' (Havana day): T2 = the bomb-throwing truck's chase stream (7 x 3/4 = 5 hits), then steal
    it -> 'Get to the lock up' (+210 s) -> T4 (reach) / T5 (open) / T6 (inside) / T9 (close) -> complete. Aids as M11."""
    F.select_cheats(s, ["INVINCIBILITY", "IMMUNITY"])   # IMMUNITY: felony 4096 + pursuit = TannerStuckInCar; INFINITE MASS rams threw the truck 17k up
    F.start(s, 13, early=lambda st: chase_aid(s, F, 2, 1400, "ram cycles: player car set 1400 D2 behind the truck every 36 frames"))
    if not ram_chase(s, F, 2):
        return F.finish_check(s)
    get_out(s, F)
    into_car(s, F, car_slot_of(s, F, 2))
    wait_done(s, F, 2, 20)
    lockup(s, F, 4, 5, 6, 9, car_ti=2)
    return F.finish_check(s, "rammed, stolen, driven into the lock-up")


def m14(s, F):
    """'Find the clue' (Havana wet, 420 s, on foot): T0 = the player's car; T1..T4 = Driver 2's lead AI cars (#90), each
    wrecked by player rams (bcollide.c: only player hits count) -> 'Check the car.' (steal) -> the next one; T4 -> complete.
    Aids: INVINCIBILITY (Cheats screen; INFINITE MASS rams flipped the leads onto their roofs = no way in); the player's car
    set (plugin aid +0xA4 mode 3) 1200 D1 behind the lead on its trail every 36 frames with its velocity + a closing speed
    (rear rams); door pose into each wreck."""
    F.select_cheats(s, ["INVINCIBILITY"])   # (INFINITE MASS rams flipped the lead onto its roof twice: no way in)
    F.start(s, 14)
    F.U.getin_target(s, 0)
    F.aid(s, "door pose", "into the mission car T0")
    for ti in (1, 2, 3, 4):
        if F.U.status(s)["state"] != 1:
            break
        s.wait_for(lambda: any("lead AI: target %d car" % ti in l for l in F.U.u2_log(s)), 60, "lead T%d starts" % ti)
        line = [l for l in F.U.u2_log(s) if "lead AI: target %d car" % ti in l][-1]
        k = int(line.split("lead AI: target %d car " % ti)[1].split()[0])
        if F.U.status(s)["ptype"] != 1:
            into_car(s, F, nearest_car(s, F, 4000, skip=(k,)))
        nw = len([l for l in F.U.u2_log(s) if "wrecked (damage" in l])
        wrecked = lambda: len([l for l in F.U.u2_log(s) if "wrecked (damage" in l]) > nw
        lx, ly, lz, lh = F.car_xyz(s, k)                # a full pose near it first (its region / area loaded)
        ang = 2 * math.pi * lh / 4096.0
        pose_car(s, F, lx - 2500 * math.sin(ang), lz - 2500 * math.cos(ang), lh, why="player car near lead T%d (world load)" % ti)
        chase_aid(s, F, 3, k | (56 << 8), "plugin ram cycles on lead T%d (car %d): set 900 D1 behind on its trail every 36 frames with its velocity + a closing speed" % (ti, k))
        s.wait_for(lambda: wrecked() or F.U.status(s)["state"] != 1, 90, "lead T%d wrecked by the rams" % ti, fail=False)
        chase_aid(s, F, 0, 0)
        rams = len([l for l in elog(s) if "test ram car %d:" % k in l])
        s.check("lead T%d (car %d) wrecked by %d rams" % (ti, k, rams), wrecked(), str(lead_words(s, F)))
        if not wrecked():
            break
        def still(k=k):                              # (a wrecked lead slides on: Tanner's door pose needs it at rest)
            a0 = F.car_xyz(s, k); time.sleep(0.3); a1 = F.car_xyz(s, k)
            return math.hypot(a1[0] - a0[0], a1[2] - a0[2]) < 60
        s.wait_for(still, 30, "wrecked lead T%d at rest" % ti, fail=False)
        get_out(s, F)
        time.sleep(1.5)                              # #342: the door aid refuses (log ': 0') while C204 still plays the exit;
        for _ in range(3):                           # TRIANGLE then took the player's own car beside Tanner (T not done)
            F.getin(s, k)
            if s.wait_for(lambda: done(s, F, ti), 8, "T%d done (wreck checked)" % ti, fail=False):
                break
    return F.finish_check(s, "4 lead cars rammed to wrecks and checked")


def m15(s, F):
    """'Escape to the ferry' (Havana day, rain, cops felony 2000): T5 (r 7500 near the quay) or T7 (the jump point) ->
    TriggerEvent 0 = ferry 1 leaves (-452 -> 20000 at 40 / frame, #89) -> 'Hurry the ferry is leaving soon.' -> T9 (r 10000 at
    the far dock) -> complete. #407: the real way (as #307's i307_ferry): the car posed on the quay road 12000 D2 before the
    jump point, then PAD-driven at ~70 D1 / frame (M15_V; full throttle flies over the ferry) through T7 (the mission's own trigger) onto the leaving ferry, braked on the
    deck, carried across. (Before: T5 by a teleport and a pose onto the moving deck; since the eased ferry (C789) that pose
    put the car into the water = 'Your vehicle's wrecked', 3 of 3 on 08.12.) M15_JUMP=0 = not driven: must FAIL.
    Aids: INVINCIBILITY + IMMUNITY (Cheats screen), one teleport."""
    F.select_cheats(s, ["INVINCIBILITY", "IMMUNITY"])
    F.start(s, 15)
    to_target(s, F, 7, back=12000, why="teleport-drive to the quay road, 12000 before the jump point")
    c = F.conv(s)
    lip, deck = c(425445, -3444)[1], c(425555, -452)[1]
    boat = lambda: F.U.s32(s.word(base(F, s) + 0xFC))
    from runner.session import BTN
    import os
    tr, last, t0, v = [], None, time.time(), 0.0
    vmax = float(os.environ.get("M15_V", "70"))
    while time.time() - t0 < 60 and F.U.status(s)["state"] == 1:
        x, y, z, h = F.car_xyz(s, 0)
        fc = s.word(F.U.FC)
        if last and fc > last[1]:
            v = (z - last[0]) / (fc - last[1])       # D1 per game frame
        if last is None or fc > last[1]:
            last = (z, fc)
        tr.append((fc, x, y, z, round(v), boat()))
        m = 0xFFFF
        if z < lip + 300:
            if os.environ.get("M15_JUMP") == "0" and z > lip - 9000:
                break                                # negative control: stop short of T7
            if v < vmax:
                m &= ~(1 << BTN["cross"])
            e = ((h + 2048) & 4095) - 2048           # heading error to 0 (north)
            if abs(e) > 40:
                m &= ~(1 << BTN["left" if e > 0 else "right"])
        elif v > 25:                                 # (SQUARE at rest = reverse: the car backs off the deck)
            m &= ~(1 << BTN["square"])
        else:
            break
        s.d.cmd("set_input", buttons="0x%04X" % m)
        time.sleep(0.04)
    s.release()
    s.record("jump", detail="lip %d deck %d, (frame, x, y, z, v, ferry) %s" % (lip, deck, tr[:60:15] + tr[60::4] + tr[-1:]))
    s.screenshot("m15_after_jump")
    s.check("M15: the ferry left by the mission's own trigger (TriggerEvent 0)", any("TriggerEvent 0" in l for l in elog(s)), "")
    ride, t0, last = [], time.time(), None
    while time.time() - t0 < 60 and F.U.status(s)["state"] == 1:      # the crossing: short taps keep the car near the deck's middle
        x, y, z, h = F.car_xyz(s, 0)
        off = z - c(425555, boat())[1]
        dv = 0 if last is None else off - last       # drift against the deck per poll
        last = off
        ride.append((x, y, z, boat(), off))
        m = 0xFFFF
        if off + 6 * dv < -350:
            m &= ~(1 << BTN["cross"])
        elif off + 6 * dv > 350:
            m &= ~(1 << BTN["square"])
        s.d.cmd("set_input", buttons="0x%04X" % m)
        time.sleep(0.1)
    s.release()
    s.record("ride", detail="(x, y, z, ferry D2 z, z against the deck's middle) %s" % (ride[::12] + ride[-1:]))
    s.check("M15: the car rode the ferry (on the deck at the end)", bool(ride) and abs(ride[-1][4]) < 1500 and ride[-1][1] > 120,
            str(ride[-1:]))
    return F.finish_check(s, "rode ferry 1 across")


def m17(s, F):
    """'Back to Jones' (Havana night, 150 s, on foot): T1 = a car near the start (steal), T3 = Jones' place (r 5000), T4 =
    Jones' car (steal) -> complete when all three are done. Aids: door pose into T1, teleport to T3, door pose into T4."""
    F.start(s, 17)
    F.U.getin_target(s, 1)
    F.aid(s, "door pose", "into T1")
    to_target(s, F, 3, why="teleport-drive to Jones (T3)")
    wait_done(s, F, 3, 20)
    get_out(s, F)
    F.U.wait_state(s, lambda st: F.U.target(s, st, 4)[6] > 0, 20, "Jones' car T4 there")
    into_car(s, F, car_slot_of(s, F, 4))
    return F.finish_check(s, "car, Jones, Jones' car")


def m19(s, F):
    """'Pursue Jericho' (Havana night, on foot): T0 = Jericho's chase stream (7 hits, RegisterChaseHit) from core frame 1 ->
    steal it ("Get into Jerricho's car") -> complete. Aids: INVINCIBILITY + IMMUNITY, CHI_U2_TIMESCALE=4 (run env: Tanner
    gets into a car before the 15900 line, as U2-D's M38), door pose into the nearest car at once, plugin ram cycles, door
    pose into Jericho's car."""
    F.select_cheats(s, ["INVINCIBILITY", "IMMUNITY"])   # IMMUNITY: felony 4096 + pursuit = TannerStuckInCar; INFINITE MASS rams threw the truck 17k up

    def early(st):
        chase_aid(s, F, 2, 1400, "ram cycles behind Jericho (armed at once: they start when Tanner is in a car)")
        # #120: with CHI_U2_CUTPLAY the played intro's cars sit in the slots until its release (then the kept cars, car 4 =
        # a long vehicle Tanner cannot enter from the door aid's spot) -> pick a civilian after the release
        st = F.wait_released(s)
        k = F.nearest_civ(s, 8000, skip=(F.U.chase_status(s, st)["slot"],)) or nearest_car(s, F, 6000, skip=(F.U.chase_status(s, st)["slot"],))
        s.check("into the nearest civilian car (%s)" % k, bool(k) and F.getin(s, k), str(F.U.status(s)))
    F.start(s, 19, early=early)
    if not ram_chase(s, F, 0):
        return F.finish_check(s)
    get_out(s, F)
    into_car(s, F, car_slot_of(s, F, 0))
    return F.finish_check(s, "rammed Jericho, took his car")


def m20(s, F):
    """'Escape the Brazilians' (Havana dawn, doors locked): T1 = the lock-up area (r 7000) -> doors open -> T2 (open) -> T6
    (inside, in a car) -> T7 (close) -> complete. Aids: INVINCIBILITY + IMMUNITY, teleport, Tanner at the switches."""
    F.select_cheats(s, ["INVINCIBILITY", "IMMUNITY"])
    F.start(s, 20)
    lockup(s, F, 1, 2, 6, 7)
    return F.finish_check(s, "drove Jericho into the lock-up")


def m21(s, F):
    """'Caine's gang' (Las Vegas night, 165 s, on foot): T0 = the car at the start -> T1 casino (r 3500) -> PlayCutscene 1
    (moves the car, #87) -> T5 (r 5000) -> 'Get into the lock up.' T6 (r 490, no cops: 'Lose the tail.') -> TriggerEvent 5
    (vegasDoor DOOR01 opens) -> T8 inside (r 500) -> complete. Aids: INVINCIBILITY + IMMUNITY, door pose, teleports."""
    F.select_cheats(s, ["INVINCIBILITY", "IMMUNITY"])
    F.start(s, 21)
    F.U.getin_target(s, 0)
    F.aid(s, "door pose", "into T0")
    to_target(s, F, 1, why="teleport-drive to the casino (T1)")
    wait_done(s, F, 1, 30)
    time.sleep(2)
    to_target(s, F, 5, why="teleport-drive toward the safe house (T5)")
    wait_done(s, F, 5, 30)
    to_target(s, F, 6, why="teleport-drive to the lock-up door (T6)")
    wait_done(s, F, 6, 30)
    s.wait_for(lambda: any("TriggerEvent 5" in l for l in elog(s)), 10, "the lock-up door opens (TriggerEvent 5)", fail=False)
    t = tgt(s, F, 8)
    x1, z1 = F.conv(s)(t[3], t[4])
    pose_car(s, F, x1, z1, 1024, why="player's car set inside the lock-up (T8)")
    return F.finish_check(s, "the gang delivered to the lock-up")


FIN = {11: m11, 13: m13, 14: m14, 15: m15, 16: m16, 17: m17, 18: m18, 19: m19, 20: m20, 21: m21}

"""U2-D (C268 finish round, 10.11.): FUNCTIONAL finishes of the Rio story missions (M32 33 34 35 37 38 39 40).
FIN = {mission: fn(s, F)}; F = devtools/u2/finish.py, F.U = runner u2_mission. Every aid goes through F.aid -> status.json;
the mission's own core must declare 'complete' (no mission-state writes). Aids per mission in the docstrings.
Run (probe-45 package env in the shell): MISSION=n MODE=functional python -m runner run u2_mission --port 4467 --copy u2d1
--build build-wip   (from chicago/devtools)"""
import math, os, re, time

RIO = 3


def _log(s, F):
    """the copy's U2 / U2E2 lines (u2_mission.u2_log keeps only 'U2 ')"""
    import glob
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return [l.strip() for l in open(src, encoding="latin1") if "driver.chicago: U2" in l]
    except OSError:
        return []


def tg(s, F, i):
    return F.U.target(s, F.U.status(s), i)


def done(s, F, i):
    st = F.U.status(s)
    return bool(st) and bool(st["done"] & (1 << i))


def wait_done(s, F, i, timeout=30, what=""):
    return F.U.wait_state(s, lambda st: st["done"] & (1 << i) or st["state"] != 1, timeout, what or "T%d done" % i)


def pose_at(s, F, i, rot=0, dx=0, dz=0, why=""):
    """full pose (world loaded) of the player (car or Tanner) at target i's D2 point (+ an offset in D2 units)"""
    t = tg(s, F, i)
    F.pose_d2(s, t[3] + dx, t[4] + dz, rot, why=why or "player posed at T%d" % i)


def out_of_car(s, F):
    for _ in range(3):
        if F.U.status(s)["ptype"] == 2:
            return True
        F.U.tap2(s, ("up", "triangle"), 4, gap=2.0)
        s.wait_for(lambda: F.U.status(s)["ptype"] == 2, 6, "out of the car", fail=False)
    return F.U.status(s)["ptype"] == 2


def tanner_at(s, F, k, look=0, world=True):
    """Tanner set down at target k (CHI_U2_TEST aid status +0xF8 = 0xA5 << 24 | look << 8 | 0xF0 | k, #89); from a car: the
    car is posed there first (world + area loaded), Tanner gets out (TRIANGLE)"""
    if F.U.status(s)["ptype"] == 1:                  # the car outside the target's radius (a point target may take a car too)
        r = tg(s, F, k)[5] if tg(s, F, k)[0] == 1 else 0
        pose_at(s, F, k, look, dz=-(r + 1200), why="car posed %d short of T%d (to get out there)" % (r + 1200, k))
        out_of_car(s, F)
    n0 = len(_log(s, F))
    F.aid(s, "Tanner pose", "Tanner set at T%d (CHI_U2_TEST +0xF8)" % k)
    F.U.poke(s, F.U.status(s)["base"] + 0xF8, 0xA5000000 | (look & 4095) << 8 | 0xF0 | k)
    s.wait_for(lambda: any("Tanner at target %d" % k in l for l in _log(s, F)[n0:]), 10, "Tanner at target %d" % k)
    time.sleep(0.5)
    if world:
        s.wait_world(what="world at target %d" % k)
        s.ensure_area()
    if os.environ.get("CHI_C530", "0") == "1":       # #342 (as #332's fin_havana): with C530 (probe default) a switch needs TRIANGLE
        dn = lambda: bool(F.U.status(s)["done"] & (1 << k)) or F.U.status(s)["state"] != 1   # (a point target is done before any press)
        for _ in range(3):
            if s.wait_for(dn, 3, "T%d done (before a press)" % k, fail=False):
                break
            s.press("triangle", hold=0.2, gap=0.5)
            F.aid(s, "press", "TRIANGLE at T%d (C530 switch press, a real pad press)" % k)


def car_of(s, F, i, timeout=30):
    F.U.wait_state(s, lambda st: F.U.target(s, st, i)[6] > 0, timeout, "car target %d created" % i)
    return F.U.target(s, F.U.status(s), i)[6]


# ---- missions ----------------------------------------------------------------------------------------------------
def m37(s, F):
    """Jones in trouble ('Vasquez is onto Jones, save him.'): T2 (r 8000 round the cabin) -> 'Get out and run into the cabin'
    -> T3 (r 524) -> complete. Aids: pose (car to T2), Tanner pose at T3."""
    F.start(s, 37)
    pose_at(s, F, 2, dz=-5000, why="car posed 5000 short of the cabin (inside T2 r 8000)")
    wait_done(s, F, 2, 20)
    s.wait_for(lambda: "run into the cabin" in " ".join(F.U.messages(s)), 10, "message 'Get out and run into the cabin'", fail=False)
    tanner_at(s, F, 3)
    return F.finish_check(s, "car to the cabin area, Tanner into the cabin")


def m35(s, F):
    """Boat jump ('Get to the docks.' / 'Drive onto the ship and set the detonators'): into the mission car T1, the car onto
    the idle boat's deck inside T0 (r 2000) -> TriggerEvent 0 (the boat leaves), Tanner plants T4..T6 on the moving deck
    (TriggerEvent 1..3, BombTimer 25 s), escapes to T7 (r 2479) -> complete. Aids: door pose (T1), pose (car on the deck),
    Tanner pose at T4..T7."""
    F.start(s, 35)
    k = car_of(s, F, 1)
    F.getin(s, k)
    F.pose_d2(s, 200384, 386424, 0, why="car posed on the boat's deck (inside T0: the jump onto the ship)")
    wait_done(s, F, 0, 20, "T0 (on the ship) done")
    time.sleep(2.0)
    out_of_car(s, F)
    for i in (4, 5, 6):
        tanner_at(s, F, i, world=(i == 4))
        wait_done(s, F, i, 25, "T%d (detonator) done" % i)
    tanner_at(s, F, 7, world=False)
    return F.finish_check(s, "3 detonators on the moving ship, escaped to T7")


def m32(s, F):
    """Steal a cop car ('Get to the police station and steal a cop car.'): T0 (r 75000) / T1 (r 2033, lose the tail) at the
    station -> 'Get out and open the door' -> Tanner at the switch T2 (r 250, 1 s) -> TriggerEvent 6 (DOOR2 opens) -> into
    the cop car T3 -> TriggerEvent 5 (DOOR1 opens), doors locked, felony 2500 -> drive out -> T4 (r 75000) / T5 (r 456,
    lose the tail) at the hideout -> complete. Aids: IMMUNITY (cheat), poses, Tanner pose (T2), door pose (T3)."""
    F.select_cheats(s, ["IMMUNITY", "INVINCIBILITY"])
    F.start(s, 32)
    pose_at(s, F, 1, dz=1500, why="car posed beside the station (inside T1 r 2033)")
    wait_done(s, F, 1, 30, "T1 (station, tail lost) done")
    tanner_at(s, F, 2)
    wait_done(s, F, 2, 20, "T2 (door switch) done")
    s.wait_for(lambda: any("TriggerEvent 6" in l for l in _log(s, F)), 10, "TriggerEvent 6 (DOOR2)", fail=False)
    time.sleep(2.0)
    k = car_of(s, F, 3)
    F.getin(s, k)
    wait_done(s, F, 3, 15, "T3 (the cop car) done")
    s.wait_for(lambda: any("TriggerEvent 5" in l for l in _log(s, F)), 10, "TriggerEvent 5 (DOOR1)", fail=False)
    time.sleep(2.0)
    # drive out through DOOR1 (D2 -123328, -254720; inside = -x): posed inside facing the door, then the pad
    cx, cz = F.conv(s)(-123328, -254720)
    F.aid(s, "pose", "cop car posed inside the garage facing DOOR1")
    s.pose(cx - 1300, cz, math.pi / 2)
    x0 = s.pos()[0]
    s.drive(3.0, want=math.pi / 2)
    s.record("out of the garage", detail="x %d -> %d (door at %d)" % (x0, s.pos()[0], cx))
    pose_at(s, F, 5, dz=-300, why="cop car posed at the hideout (T5 r 456)")
    return F.finish_check(s, "station door, cop car stolen, back to the hideout")


def m40(s, F):
    """Chase the helicopter ('Stay with the chopper. Keep it in sight.'): event target T0 = the helicopter (lose check > 30000),
    T1 (r 75000) / T2 (r 20000) -> TriggerEvent 7 (the crash) -> T3 (r 5000) -> complete. Aids: follow (CHI_U2E2_FOLLOW=1:
    the plugin holds the player car 3000 D2 south of the helicopter every frame), INVINCIBILITY."""
    if os.environ.get("CHI_U2E2_FOLLOW") != "1":
        s.check("M40 needs CHI_U2E2_FOLLOW=1 in the env", False, ""); return False
    F.aid(s, "follow", "CHI_U2E2_FOLLOW: player car held 3000 D2 south of the helicopter")
    F.select_cheats(s, ["INVINCIBILITY"])
    F.start(s, 40)
    s.wait_for(lambda: any("helicopter crashed" in l for l in _log(s, F)) or F.U.status(s)["state"] != 1, 400,
               "the helicopter goes down", fail=False)
    s.wait_for(lambda: F.U.status(s)["state"] != 1, 120, "mission end", fail=False)
    return F.finish_check(s, "followed the helicopter to its crash")


def m39(s, F):
    """Jericho ('Get to Jericho.'): into the mission car T0, T1 / T2 (r 75000 / 7000) -> 'Get into Jericho's car.' -> steal T3
    -> 'Lenny is escaping in the chopper, move it.' (timer 170) -> T4 (r 75000) / T5 (r 20000, lose the tail) -> complete.
    Aids: IMMUNITY + INVINCIBILITY (cheats), door pose (T0, T3), poses."""
    F.select_cheats(s, ["IMMUNITY", "INVINCIBILITY"])
    F.start(s, 39)
    F.getin(s, car_of(s, F, 0))
    pose_at(s, F, 3, dz=-3000, why="car posed 3000 short of Jericho's car (inside T2 r 7000)")
    k = car_of(s, F, 3)
    out_of_car(s, F)
    F.getin(s, k)
    wait_done(s, F, 3, 15, "T3 (Jericho's car) done")
    pose_at(s, F, 5, dz=-15000, why="Jericho's car posed inside T5 (r 20000)")
    return F.finish_check(s, "Jericho's car taken, away to T5")


def m33(s, F):
    """Caine's cash ('Stop the limo before it gets away.'): the limo T0 (PingInCivCar 666, drives) pulls over when the
    player's police car sounds its siren within 4000 (R1 toggles the siren, D2) -> Tanner takes it (steal, doors locked) ->
    'Now get to the mansion and collect the cash.' -> T3 (r 6000) -> cutscene 1 (the car moved, mid-mission) -> 'Get out of
    there.' (timer 120) -> T5 (r 75000) / T6 (r 524, lose the tail) -> complete.
    Aids: IMMUNITY + INVINCIBILITY (cheats), pose beside the limo, door pose (limo), poses."""
    F.select_cheats(s, ["IMMUNITY", "INVINCIBILITY"])
    F.start(s, 33)
    s.wait_for(lambda: any("limo pinged in" in l for l in F.U.u2_log(s)), 30, "the limo pings in")
    line = next(l for l in F.U.u2_log(s) if "limo pinged in" in l)
    k = int(re.search(r"car (\d+)", line.split("PingInCivCar(666)):")[1]).group(1))
    pf = int(os.environ.get("U2_M33_POSE_FRAME", "0") or 0)    # #125 C400 test aid: first pose from core frame N (traffic timing)
    if pf > 0:
        s.wait_for(lambda: F.U.status(s)["frame"] >= pf, 60, "core frame %d (U2_M33_POSE_FRAME)" % pf)
    for attempt in range(3):
        x, y, z, rot = F.car_xyz(s, k)
        a = 2 * math.pi * rot / 4096
        F.aid(s, "pose", "police car posed behind / beside the limo (siren range) at core f%d" % F.U.status(s)["frame"])
        s.pose(x - 1800 * math.sin(a) + 900 * math.cos(a), z - 1800 * math.cos(a) - 900 * math.sin(a), a, settle=0.5)
        sf = int(os.environ.get("U2_M33_SIREN_FRAME", "0") or 0)   # #125 C400 test aid: siren (= the pull-over) from core frame N
        if sf > 0 and attempt == 0:
            s.wait_for(lambda: F.U.status(s)["frame"] >= sf, 60, "core frame %d (U2_M33_SIREN_FRAME)" % sf)
        if sf >= 0 and s.word(0x80097080) == 0:      # < 0: no press (the plugin's CHI_U2_M33_PO sets the siren at a frame)
            s.press("r1"); time.sleep(0.5)           # the horn button toggles the siren (D2 ProcessCarPad horn.on ^= 8)
        if s.wait_for(lambda: any("limo pull-over 1" in l for l in F.U.u2_log(s)), 15, "the limo pulls over", fail=False):
            break
    def limo_rec(what):                              # #127: READ only - the limo's Driver 1 damage (+0x17C) and pose (M33 'wrecked' fails)
        lx, ly, lz, lr = F.car_xyz(s, k); px, py, pz, pr = F.car_xyz(s, 0)
        d = s.word(F.U.CAR0 + k * F.U.CARSZ + 0x17C) & 0xFFFF
        s.record("limo", detail="%s: core f%d limo car %d damage %d at %d %d rot %d, player car at %d %d (dist %.0f), msg %r" % (
            what, F.U.status(s)["frame"], k, d, lx, lz, lr, px, pz, math.hypot(px - lx, pz - lz), F.U.status(s)["msg"]))
    def stopped():
        a_ = F.car_xyz(s, k); time.sleep(0.4); b_ = F.car_xyz(s, k)
        limo_rec("pulling over")
        return math.hypot(b_[0] - a_[0], b_[2] - a_[2]) < 20
    s.wait_for(stopped, 30, "the limo stands")
    limo_rec("stands")
    out_of_car(s, F)
    limo_rec("out of the car")
    if not F.getin(s, k, tries=1):                   # #120: the limo is long (C245 door window dz 168..537; the +0xE0
        import importlib.util                        # aid stands Tanner at dz 80) -> U2-B's getin_any (fwd 80 / 320 / ..)
        spec = importlib.util.spec_from_file_location("u2b_fin_havana", os.path.join(os.path.dirname(__file__), "fin_havana.py"))
        H = importlib.util.module_from_spec(spec); spec.loader.exec_module(H)
        H.getin_any(s, F, k)
    wait_done(s, F, 0, 15, "T0 (the limo) done")
    pose_at(s, F, 3, dz=-3000, why="limo posed inside T3 (r 6000, the mansion)")
    s.wait_for(lambda: "Get out of there." in F.U.messages(s), 60, "message 'Get out of there.' (after cutscene 1)")
    time.sleep(2.0)
    pose_at(s, F, 6, dz=-250, why="limo posed at T6 (r 524)")
    return F.finish_check(s, "limo stopped by the siren, taken to the mansion and back")


def _lead_slot(s, F, ti):
    ls = [l for l in F.U.u2_log(s) if "lead AI: target %d car" % ti in l]
    return int(re.search(r"car (\d+)", ls[-1].split("lead AI: target")[1]).group(1)) if ls else None


def m34(s, F):
    """The hitman ('Chase the green sedan and wreck it.'): into the mission car T0; T1 = Driver 2's lead AI car (maxDamage
    15000): wrecked by the player's real rams (bcollide.c: only the player's hits count) -> SetConfusedCar -> complete.
    Aids: INFINITE MASS + INVINCIBILITY + SUPER SPEED (cheats), door pose (T0), ram cycles (the player car held 1100 behind the lead (no box contact while held),
    facing its way, then released and driven into it by the pad)."""
    F.select_cheats(s, ["INFINITE MASS", "INVINCIBILITY", "SUPER SPEED"])
    F.start(s, 34)
    F.getin(s, car_of(s, F, 0))
    s.wait_for(lambda: _lead_slot(s, F, 1) is not None, 40, "lead AI starts")
    k = _lead_slot(s, F, 1)
    x, y, z, rot = F.car_xyz(s, k)
    a = 2 * math.pi * rot / 4096
    F.aid(s, "pose", "player car posed 2500 behind the lead (world load)")
    s.pose(x - 2500 * math.sin(a), z - 2500 * math.cos(a), a, settle=0.3)
    ram_cycles(s, F, lambda: k, lambda: F.U.status(s)["state"] != 1 or done(s, F, 1), n=40, behind=1100, drive_s=5.0, tag="lead ram")
    return F.finish_check(s, "lead wrecked by rams")


def ram_cycles(s, F, slot_fn, stop, n=60, behind=700, drive_s=1.5, tag="ram"):
    """the player car held `behind` D1 behind car slot_fn() facing its way (0.3 s), released, then the pad drives into it
    (pure pursuit, full throttle) for drive_s; repeated until stop() or n cycles"""
    F.aid(s, "ram cycles", "player held %d behind the target facing its way, released, pad ram %.1f s (repeated)" % (behind, drive_s))
    for cyc in range(n):
        if stop():
            return True
        k = slot_fn()
        if not k:
            time.sleep(0.2); continue
        x, y, z, rot = F.car_xyz(s, k)
        a = 2 * math.pi * rot / 4096
        F.hold(s, x - behind * math.sin(a), y, z - behind * math.cos(a), rot)
        time.sleep(0.3)
        F.release(s)
        t0 = time.time()
        while time.time() - t0 < drive_s and not stop():
            px, py, pz, prot = F.car_xyz(s, 0); lx, ly, lz, lrot = F.car_xyz(s, k)
            want = math.atan2(lx - px, lz - pz)
            err = (want - 2 * math.pi * prot / 4096 + math.pi) % (2 * math.pi) - math.pi
            s.hold(*(["cross"] + (["right"] if err > 0.06 else ["left"] if err < -0.06 else [])))
            time.sleep(0.04)
        s.release()
        st = F.U.status(s)
        s.record("%s cycle %d" % (tag, cyc), detail="car %d, done %#x, timer %d, msg %r" % (k, st["done"], st["timer"], st["msg"]))
    return stop()


def m38(s, F):
    """The gunman ('Run the gunman off the road.'): on foot; T0 = a random chase (CUT38 stream, TriggerChase at once: the car
    is 3k away) with chasing.maxDamage 12 = player hits (RegisterChaseHit, CHI_U2_CHASEHIT, ON inside CHI_U2); D2's chase timer here is
    the stream length - 5 s, so only the 12 hits finish it -> ReleaseInGameCutscene + SetConfusedCar -> complete.
    Aids: CHI_U2_TIMESCALE (the chase + timers slower: Tanner reaches a car before the 15900 'got away' line), INFINITE MASS +
    INVINCIBILITY, door pose (the kept car beside Tanner), ram cycles."""
    if os.environ.get("CHI_U2_CHASEHIT") == "0":                 # (default ON inside CHI_U2 since build-wip c57c09db)
        s.check("M38 needs RegisterChaseHit (CHI_U2_CHASEHIT not 0)", False, ""); return False
    F.select_cheats(s, ["INFINITE MASS", "INVINCIBILITY"] if os.environ.get("U2_M38_RAM", "plugin") == "runner" else ["INVINCIBILITY"])
    F.start(s, 38, early=lambda st: None)
    s.wait_for(lambda: any("kept car model" in l for l in F.U.u2_log(s)), 20, "the cutscene's kept cars")
    s.wait_for(lambda: F.U.status(s)["ptype"] == 2, 20, "Tanner on foot")
    tx, ty, tz, _ = F.car_xyz(s, 0)
    ks = [int(re.search(r"car (\d+)$", l).group(1)) for l in F.U.u2_log(s) if "kept car model" in l and re.search(r"car (\d+)$", l)]
    cs = F.U.chase_status(s)
    ks = [k for k in ks if k != cs["slot"]] or ks
    k = min(ks, key=lambda k: math.hypot(F.car_xyz(s, k)[0] - tx, F.car_xyz(s, k)[2] - tz))
    s.record("kept cars", detail="%s -> car %d (%.0f from Tanner)" % (ks, k, math.hypot(F.car_xyz(s, k)[0] - tx, F.car_xyz(s, k)[2] - tz)))
    F.getin(s, k)
    def slot():
        c = F.U.chase_status(s)
        return c["slot"] if c["cs"] == 1 and c["slot"] > 0 else None
    s.wait_for(lambda: slot() is not None or F.U.status(s)["state"] != 1, 30, "the chase runs")
    stop = lambda: F.U.status(s)["state"] != 1 or done(s, F, 0)
    if os.environ.get("U2_M38_RAM", "plugin") == "runner":
        ram_cycles(s, F, slot, stop, n=80, behind=1400, drive_s=1.5, tag="chase ram")
    else:
        # #127 (C356 pass 4): since C386 / C397 the gunman's car is a real Driver 1 car at Driver 2's pace; the runner's
        # 1.5 s pad rams lost it (0 hits, 'you let him get away'). The plugin ram aid (U2-B, frame-exact on the REAL
        # car's trail, as M11 / M13 / M19 / M26) keeps up.
        import importlib.util
        from pathlib import Path
        spec = importlib.util.spec_from_file_location("u2c_fin_havana", str(Path(__file__).with_name("fin_havana.py")))
        fin_havana = importlib.util.module_from_spec(spec); spec.loader.exec_module(fin_havana)
        fin_havana.chase_aid(s, F, 2, 1400, "plugin ram cycles: player car set 1400 D2 behind the gunman's car every 36 frames")
        t0, last = time.time(), 0
        while time.time() - t0 < 300 and not stop():
            if time.time() - last > 4:
                last = time.time(); st = F.U.status(s)
                s.record("ram", detail="core f%d chase %s timer %d msg %r" % (st["frame"], F.U.chase_status(s, st), st["timer"], st["msg"]))
            time.sleep(0.25)
        fin_havana.chase_aid(s, F, 0, 0)
    hits = [l for l in F.U.u2_log(s) if "chase hit:" in l]
    s.record("chase hits", detail="%d: %s" % (len(hits), hits[-2:]))
    return F.finish_check(s, "%d hits on the gunman's car" % len(hits))


FIN = {32: m32, 33: m33, 34: m34, 35: m35, 37: m37, 38: m38, 39: m39, 40: m40}

"""C268 #89 (Infrastructure #89): Driver 2's mission events in Havana / Las Vegas / Rio (chicago/u2/u2_events2.c, CHI_U2_EVENTS2).

EVENT=door MISSION=n [DOOR=k]: the mission runs (Undercover > Select Mission); the player (car or Tanner) is posed 2200 in
front of the door's closed stand-in and drives / runs at it (must stay outside), the door's TriggerEvent is fired (test aid
status +0xF8 = event + 1), the stand-in turns open (log + shape flag 0x10 + screenshot) and the same approach goes through,
then the second trigger closes it (flag cleared). EVENT=chain MISSION=20: the real objectives by poses (T1, Tanner at the
switch T2 opens the door, a car driven through the doorway onto T6, Tanner at T7 closes it -> complete).
Needs the probe-45 package env (CHI_HAVANA_DAY / VEGAS / RIO levels) in the shell, CHI_TEST_BUILD = the build."""
import importlib.util, math, os, struct, time
from pathlib import Path

_E = os.environ
EVENT = _E.get("EVENT", "door")
os.environ.setdefault("MISSION", "20")
MISSION = int(_E["MISSION"])
_spec = importlib.util.spec_from_file_location("u2m89", str(Path(__file__).with_name("u2_mission.py")))
U = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(U)
ENV = dict(U.ENV); ENV.update({"CHI_U2_EVENTS2": _E.get("E2", "1"), "CHI_U2E2_LOG": "1", "CHI_U2_TEST": "1"})
SESSION = dict(day="var_m45_chi_day.lev", night="var_m45_chi_night.lev", s4=True, env=ENV)
OFF = {1: (14729, 119026), 2: (97955, -502145), 3: (27808, 82294)}           # worldscale offsets (D1 = D2 x 1.32 + off)
MODEL_TABLE = 0x80115600
# mission -> doors: (event, D2 x, z, inside direction (D2 axes), model, city)
DOORS = {
    11: [(2, -183296, -41720, (0, -1), 1485, 1)], 13: [(2, -183296, -41720, (0, -1), 1485, 1)],
    20: [(2, -183296, -41720, (0, -1), 1485, 1)],
    21: [(5, -106242, -216960, (1, 0), 883, 2)],
    25: [(6, 63058, 501184, (-1, 0), 881, 2), (5, -106242, -216960, (-1, 0), 883, 2)],
    30: [(4, -11851, 844163, (0, -1), 929, 2)],
    32: [(6, -125248, -256208, (0, 1), 1231, 3), (5, -123328, -254720, (-1, 0), 1243, 3)],
}
STATUS_F8, STATUS_F4 = 0xF8, 0xF4
BACK = int(_E.get("BACK", "1300"))                     # pose distance in front of the door (D1)


def d1(city, x, z):
    ox, oz = OFF[city]
    return int(round(x * 1.32)) + ox, int(round(z * 1.32)) + oz


def e2_log(s):
    """the U2 + U2E2 lines of the running copy's log"""
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return [l.strip() for l in open(src, encoding="latin1") if "driver.chicago: U2" in l]
    except OSError:
        return []


def player(s):
    x, y, z = struct.unpack("<3i", s.ram(U.CAR0 + 0x18, 12))
    return x, y, z


def flag10(s, model):
    """#89 r2: True = the model does NOT collide (its collision block word +0x20 is 0); round 1 used shape flag 0x10"""
    m = s.word(MODEL_TABLE + 4 * model)
    if (m & 0x1FFFFFFF) < 0x10000:
        return None
    return s.word(m + 0x20) == 0


def approach(s, door, secs, tag):
    """pose 2200 in front, face the door, go for secs; returns the distance past the door plane (D1, + = inside)"""
    ev, x2, z2, (dx, dz), model, city = door
    cx, cz = d1(city, x2, z2)
    sx, sz = int(cx - BACK * dx), int(cz - BACK * dz)
    hd = math.atan2(dx, dz)
    s.pose(sx, sz, hd)
    time.sleep(1.0)
    st = U.status(s)
    foot = st["ptype"] == 2
    best = [-1e9]

    def tick(_s):
        x, y, z = player(s)
        best[0] = max(best[0], (x - cx) * dx + (z - cz) * dz)
        return False
    s.screenshot("approach_%s_%d" % (tag.replace(" ", "_"), ev))
    if foot:
        s.hold("cross"); t = time.time()
        while time.time() - t < secs:
            tick(s); time.sleep(0.2)
        s.release()
    else:
        s.drive(secs, want=hd, on_tick=tick)
    time.sleep(0.8)
    x, y, z = player(s)
    p = best[0]
    s.record("approach", detail="%s %s: start %d %d -> %d %d, past the door plane %d (D1)" % (tag, "on foot" if foot else "car", sx, sz, x, z, p))
    return p, foot


def door_test(s, door):
    ev, x2, z2, dirv, model, city = door
    p0, foot = approach(s, door, 4.0 if foot_guess(s) else 3.5, "closed")
    s.screenshot("door%d_closed_after" % ev)
    s.check("door %d closed: blocks (stays outside)" % ev, p0 < 150, "past the plane %d" % p0)
    s.check("door %d closed: collides (collision block)" % ev, flag10(s, model) is False, str(flag10(s, model)))
    n0 = len(e2_log(s))
    U.poke(s, U.status(s)["base"] + STATUS_F8, ev + 1)
    s.wait_for(lambda: any(("TriggerEvent %d" % ev) in l and "opens" in l for l in e2_log(s)[n0:]), 10, "door %d opens (log)" % ev)
    time.sleep(3.0)
    s.check("door %d open: no collision (collision block 0)" % ev, flag10(s, model) is True, str(flag10(s, model)))
    cx, cz = d1(city, x2, z2)
    s.pose(int(cx - BACK * dirv[0]), int(cz - BACK * dirv[1]), math.atan2(dirv[0], dirv[1]))
    time.sleep(1.0)
    s.screenshot("door%d_open" % ev)
    p1, _ = approach(s, door, 4.0 if foot else 3.5, "open")
    s.check("door %d open: passes (inside)" % ev, p1 > 400, "past the plane %d" % p1)
    s.screenshot("door%d_through" % ev)
    n1 = len(e2_log(s))
    U.poke(s, U.status(s)["base"] + STATUS_F8, ev + 1)
    s.wait_for(lambda: any(("TriggerEvent %d" % ev) in l and "closes" in l for l in e2_log(s)[n1:]), 10, "door %d closes (log)" % ev)
    time.sleep(3.0)
    s.check("door %d closed again: collides" % ev, flag10(s, model) is False, str(flag10(s, model)))
    rot = [l for l in e2_log(s) if "U2E2 f" in l and " doors " in l][-1:]
    s.record("door state", detail=rot[0] if rot else "-")


def foot_guess(s):
    st = U.status(s)
    return st and st["ptype"] == 2


def chain_m20(s):
    """M20 by poses: T1 (r7000) -> get out -> Tanner at T2 (action, 1 s) opens the door -> a car into T6 inside -> Tanner
    at T7 closes it -> mission complete"""
    st = U.status(s)
    c = 1
    t1 = U.target(s, st, 1); t2 = U.target(s, st, 2); t6 = U.target(s, st, 6); t7 = U.target(s, st, 7)
    x, z = d1(c, t1[3], t1[4] + 3000)
    s.pose(x, z, math.pi)
    U.wait_state(s, lambda st: st["done"] & 2, 30, "T1 done")
    U.tap2(s, ("up", "triangle"), 4); time.sleep(2.5)
    U.wait_state(s, lambda st: st["ptype"] == 2, 10, "on foot")
    x, z = d1(c, t2[3], t2[4]); s.pose(x, z, 0)
    U.wait_state(s, lambda st: st["done"] & 4, 20, "T2 (switch) done")
    s.wait_for(lambda: any("TriggerEvent 2" in l and "opens" in l for l in e2_log(s)), 10, "door opens (real trigger)")
    time.sleep(3.0)
    s.screenshot("m20_door_open")
    k = U.getin_target(s, 3)                                   # T3 = a car at the garage (the mission's own)
    door = DOORS[20][0]
    p, _ = approach(s, door, 4.0, "m20 car through the doorway")
    s.check("M20: car drove through the open doorway", p > 400, "past %d" % p)
    U.wait_state(s, lambda st: st["done"] & (1 << 6), 20, "T6 (inside, in a car) done")
    U.tap2(s, ("up", "triangle"), 4); time.sleep(2.5)
    x, z = d1(c, t7[3], t7[4]); s.pose(x, z, 0)
    U.wait_state(s, lambda st: st["state"] in (3, 5), 30, "mission complete")
    s.check("M20 complete", U.status(s)["state"] in (3, 5), str(U.status(s)))
    s.screenshot("m20_complete")


def run_mode(s):
    """pad only: hold CROSS (Tanner runs / the car drives) for SECS with TURN=left|right taps first; screenshots every
    SHOT s; records the path and the door states (the mission's own triggers)"""
    secs, shot = float(_E.get("SECS", "8")), float(_E.get("SHOT", "1.0"))
    door = DOORS[MISSION][int(_E.get("DOOR", "0"))]
    ev, x2, z2, (dx, dz), model, city = door
    cx, cz = d1(city, x2, z2)
    time.sleep(float(_E.get("WAIT", "1")))
    for _ in range(int(_E.get("TURNS", "0"))):
        s.hold(_E.get("TURN", "left")); time.sleep(0.15); s.release(); time.sleep(0.2)
    s.hold("cross"); t = time.time(); k = 0; best = -1e9
    while time.time() - t < secs:
        x, y, z = player(s)
        p = (x - cx) * dx + (z - cz) * dz
        best = max(best, p)
        if time.time() - t >= k * shot:
            s.screenshot("run_%02d" % k); k += 1
            s.record("run", detail="t %.1f pos %d %d past the door plane %d, flag10 %s" % (time.time() - t, x, z, p, flag10(s, model)))
        time.sleep(0.1)
    s.release()
    if _E.get("POST"):
        time.sleep(float(_E["POST"])); s.screenshot("run_post")
    s.record("run end", detail="max past the door plane %d" % best)
    s.check("door %d run: %s" % (ev, "through" if _E.get("EXPECT", "through") == "through" else "blocked"),
            (best > 400) if _E.get("EXPECT", "through") == "through" else (best < 150), "max past %d" % best)
    rot = [l for l in e2_log(s) if "TriggerEvent" in l]
    s.record("events", detail=" | ".join(rot[-6:]))


def tanner_at(s, k, look, world=True):
    n0 = len(e2_log(s))
    if U.status(s)["ptype"] == 1:                       # in a car: drive (pose: world + area loaded) there, get out
        t = U.target(s, U.status(s), k)
        city = U.hdr(s)[2]
        x, z = d1(city, t[3], t[4])
        s.pose(x, z, look * 2 * math.pi / 4096)
        U.tap2(s, ("up", "triangle"), 4); time.sleep(2.5)
        U.wait_state(s, lambda st: st["ptype"] == 2, 10, "on foot")
    U.poke(s, U.status(s)["base"] + STATUS_F8, 0xA5000000 | (look & 4095) << 8 | 0xF0 | k)
    s.wait_for(lambda: any("Tanner at target %d" % k in l for l in e2_log(s)[n0:]), 10, "Tanner at target %d" % k)
    time.sleep(0.5)
    if world:
        s.wait_world(what="world at target %d" % k)
        s.ensure_area()


def wait_log(s, *words, timeout=15, since=0):
    return s.wait_for(lambda: any(all(w in l for w in words) for l in e2_log(s)[since:]), timeout, "log: %s" % " / ".join(words))


def run_through(s, door, secs, tag, sign=1):
    """hold CROSS (on foot) or drive (car) for secs; max distance past the door plane along sign x the inside direction"""
    ev, x2, z2, (dx, dz), model, city = door
    dx, dz = dx * sign, dz * sign
    cx, cz = d1(city, x2, z2)
    best = [-1e9]

    def tick(_s):
        x, y, z = player(s)
        best[0] = max(best[0], (x - cx) * dx + (z - cz) * dz)
        return False
    if U.status(s)["ptype"] == 2:
        s.hold("cross"); t = time.time()
        while time.time() - t < secs:
            tick(s); time.sleep(0.1)
        s.release()
    else:
        s.drive(secs, want=math.atan2(dx, dz), on_tick=tick)
    s.record("through", detail="%s: max past the door plane %d" % (tag, best[0]))
    return best[0]


def chain_m30(s):
    """M30: Tanner at the yard door's switch T11 -> TriggerEvent 4 (vegasDoor[0] opens) -> run into the yard -> plant the
    detonators T12..T14 (TriggerEvent 1..3, BombTimer 15 s) -> DET=3: the timer runs out = DetonatorTimer's big bang, complete
    3 s later; DET<3: out of time = failed"""
    det = int(_E.get("DET", "3"))
    for _try in range(3):                                 # #198 r3: set again when the intro's end swallowed the first set
        tanner_at(s, 11, 2048)
        if s.wait_for(lambda: U.status(s)["done"] & (1 << 11), 15, "T11 (yard door switch) done, try %d" % _try, fail=False):
            break
    U.wait_state(s, lambda st: st["done"] & (1 << 11), 5, "T11 (yard door switch) done")
    if _E.get("CHI_U2E2_NODOORS") == "1":
        time.sleep(4.0)
        p = run_through(s, DOORS[30][0], 2.5, "M30 Tanner at the closed yard door (switch off)")
        s.check("M30 switch off: the yard door blocks", p < 150, "past %d" % p)
        return
    wait_log(s, "TriggerEvent 4", "opens")
    time.sleep(4.0)                                     # Tanner's switch animation (C204 action 5) ignores the pad
    s.screenshot("m30_door_open")
    p = run_through(s, DOORS[30][0], 2.5, "M30 Tanner into the yard")
    s.check("M30: through the yard door", p > 300, "past %d" % p)
    s.screenshot("m30_in_yard")
    for k in range(det):
        tanner_at(s, 12 + k, 0, world=False)
        U.wait_state(s, lambda st, k=k: st["done"] & (1 << (12 + k)), 20, "T%d (detonator %d) done" % (12 + k, k + 1))
        wait_log(s, "TriggerEvent %d" % (k + 1), "detonator")
    s.screenshot("m30_planted")
    s.record("timer", detail="%s" % U.status(s)["timer"])
    if det >= 3 and _E.get("DETSHOTS") == "2":            # #198 r3 (C614): Tanner clear of the blast but short of the escape point
        st = U.status(s)                                  # T15 -> the BombTimer runs out = DetonatorTimer's sequence (camera, bang),
        t15 = U.target(s, st, 15)                          # complete 3 s later (D2 HandleTimer 0x28) = the cutscene the user missed
        qx, qz = -13482, 841184                           # detonator 2 (HEY_MOMMA's centre, mc_snd.c Q[1])
        f = float(_E.get("CLEARF", "0.6"))
        cx2, cz2 = int(qx + f * (t15[3] - qx)), int(qz + f * (t15[4] - qz))
        cx, cz = d1(2, cx2, cz2)
        path = _E["CHI_C347_TEST"]
        open(path + ".t", "w").write("tanner %d %d %d" % (cx, cz, 0)); os.replace(path + ".t", path)
        s.wait_for(lambda: not os.path.exists(path), 30, "Tanner set clear (C347 aid)", fail=False)
        s.record("clear spot", detail="D2 (%d, %d), %d from detonator 2, T15 (%d, %d)" % (cx2, cz2, max(abs(cx2 - qx), abs(cz2 - qz)), t15[3], t15[4]))
        time.sleep(1.0)
        s.screenshot("m30_clear")
        wait_log(s, "bomb timer out", "big explosion", timeout=90)
        t0 = time.time()
        for k in range(16):
            s.screenshot("m30ok_det_%02d" % k); time.sleep(0.45)
        st_ = s.d.cmd("audio_stats"); fr = int(st_["taps"][0]["frames"]); n = int((time.time() - t0 + 1.0) * 44100)
        wav = s.dir / "m30ok_blast.wav"
        s.d.cmd("audio_wav", path=str(wav), tap=3, start=str(max(0, fr - n)), count=str(n))
        from runner.session import wav_metrics
        s.record("blast wav", detail="%s %s (audio_stats %s)" % (wav.name, wav_metrics(wav) if wav.exists() else {}, str(st_)[:300]))
        import json as _json
        (s.dir / "m30ok_spu_events.json").write_text(_json.dumps(s.d.cmd("spu_events", count=4096)))
        U.wait_state(s, lambda st: st["state"] in (3, 5), 40, "complete after the detonation")
        for k in range(3):
            s.screenshot("m30ok_end_%d" % k); time.sleep(1.0)
        s.check("M30 3 detonators, clear of the blast: detonation sequence, then complete", U.status(s)["state"] in (3, 5), str(U.status(s)))
        return
    if det >= 3 and _E.get("STAY") != "1":                # #89 r3: get clear (T15 = the escape point) -> complete
        tanner_at(s, 15, 0, world=False)
        if _E.get("DETSHOTS") == "1":                     # #198 r3 (C614): the success path's detonation as frames + WAV
            s.screenshot("m30_clear")
            wait_log(s, "bomb timer out", "big explosion", timeout=90)
            t0 = time.time()
            for k in range(14):
                s.screenshot("m30ok_det_%02d" % k); time.sleep(0.45)
            st_ = s.d.cmd("audio_stats"); fr = int(st_["taps"][0]["frames"]); n = int((time.time() - t0 + 1.0) * 44100)
            wav = s.dir / "m30ok_blast.wav"
            s.d.cmd("audio_wav", path=str(wav), tap=3, start=str(max(0, fr - n)), count=str(n))
            from runner.session import wav_metrics
            s.record("blast wav", detail="%s %s" % (wav.name, wav_metrics(wav) if wav.exists() else {}))
        U.wait_state(s, lambda st: st["state"] in (3, 5), 30, "complete at T15")
        if _E.get("DETSHOTS") == "1":
            for k in range(3):
                s.screenshot("m30ok_end_%d" % k); time.sleep(1.0)
        s.check("M30 3 detonators + escape: complete", U.status(s)["state"] in (3, 5), str(U.status(s)))
        return
    if det >= 3:                                          # STAY=1: Tanner stays by the bombs: HEY_MOMMA kills him (D2)
        wait_log(s, "bomb timer out", "big explosion", timeout=90)
        for k in range(6):
            s.screenshot("m30_boom_%d" % k); time.sleep(0.25)
        wait_log(s, "HEY_MOMMA", "killed", timeout=30)
        U.wait_state(s, lambda st: st["state"] in (2, 4), 20, "mission failed (killed by the blast)")
        s.check("M30 stayed by the bombs: killed by the HEY_MOMMA", U.status(s)["state"] in (2, 4), str(U.status(s)))
    else:
        U.wait_state(s, lambda st: st["state"] in (2, 4), 90, "mission failed (out of time)")
        s.check("M30 %d detonators: failed out of time" % det, U.status(s)["state"] in (2, 4) and U.status(s)["reason"] == 1, str(U.status(s)))
    s.screenshot("m30_end")


def chain_m32(s):
    """M32: Tanner at the switch T2 -> TriggerEvent 6 (rioDoor[1] DOOR2 opens) -> run in -> into the car T3 -> TriggerEvent 5
    (rioDoor[0] DOOR1 opens) -> drive out through it"""
    tanner_at(s, 2, 0)
    U.wait_state(s, lambda st: st["done"] & (1 << 2), 20, "T2 (switch) done")
    if _E.get("CHI_U2E2_NODOORS") == "1":                               # the switch off: the door stays shut
        time.sleep(4.0)
        p = run_through(s, DOORS[32][0], 2.0, "M32 Tanner at the closed DOOR2 (switch off)")
        s.check("M32 switch off: DOOR2 blocks", p < 150, "past %d" % p)
        return
    wait_log(s, "TriggerEvent 6", "opens")
    time.sleep(1.5)
    s.screenshot("m32_door2_open")
    p = run_through(s, DOORS[32][0], 1.2, "M32 Tanner through DOOR2")
    s.check("M32: through DOOR2", p > 200, "past %d" % p)
    s.screenshot("m32_inside")
    U.getin_target(s, 3)
    wait_log(s, "TriggerEvent 5", "opens")
    time.sleep(2.0)
    s.screenshot("m32_door1_open")
    x, y, z = player(s)
    d = DOORS[32][1]
    cx, cz = d1(d[5], d[1], d[2])
    s.pose(cx - 1300, cz, math.pi / 2)                     # inside, facing the door (+x)
    p = run_through(s, d, 3.0, "M32 car out through DOOR1", sign=-1)
    s.check("M32: drove out through DOOR1", p > 400, "past %d" % p)
    s.screenshot("m32_out")


def heli_m40(s):
    """M40: Lenny's helicopter (PATH40.0, StepHelicopter) = event target 7 (lose check > 30000). HELI=fail: the player stands
    -> 'lost him' fail; HELI=follow: the player car is held (test pose file) 3000 behind the helicopter every 0.25 s until
    T2 (r 20000) -> TriggerEvent 7 again = the crash at (-241619, -212638) -> T3 (r 5000) -> complete"""
    st = U.status(s)
    city = 3
    base = st["base"]
    xs = []
    def heli():
        return U.s32(s.word(base + 0xFC)), U.s32(s.word(base + 0xF4))
    if _E.get("HELI", "fail") == "fail":
        t = time.time()
        while time.time() - t < 120 and U.status(s)["state"] == 1:
            hx, hz = heli(); xs.append((round(time.time() - t, 1), hx, hz)); time.sleep(1.0)
        st = U.status(s)
        s.record("heli path", detail=str(xs[:12]))
        s.check("M40 standing: failed (lost the helicopter)", st["state"] in (2, 4) and st["reason"] == 4, str(st))
        s.record("messages", detail=" | ".join(l.split(" message ", 1)[1] for l in e2_log(s) if " message " in l))
        moved = len(xs) > 2 and math.hypot(xs[-1][1] - xs[0][1], xs[-1][2] - xs[0][2]) > 5000
        s.check("M40: the helicopter flies its path", moved, str(xs[-3:]))
        return
    t = time.time(); k = 0                               # CHI_U2E2_FOLLOW=1: the plugin keeps the car 3000 south of it
    while time.time() - t < 300 and U.status(s)["state"] == 1:
        xs.append((round(time.time() - t), heli(), U.status(s)["done"]))
        if k < 4: s.screenshot("m40_heli_%d" % k); k += 1
        time.sleep(3.0)
    s.record("heli follow", detail=str(xs))
    crashed = any("helicopter crashed" in l for l in e2_log(s))
    s.check("M40 follow: the helicopter crash (TriggerEvent 7 stage 1)", crashed, "")
    st = U.status(s)
    s._release_pose()
    s.check("M40 follow: complete", st["state"] in (3, 5), str(st))


def boat_trace(s, secs, tag, every=1.0, shot=2.0):
    """player pos (D1) + the boat's D2 z (status +0xFC) + drown words every `every` s for secs"""
    base = U.status(s)["base"]; out = []; t = time.time(); k = 0
    while time.time() - t < secs:
        x, y, z = player(s); st = U.status(s)
        out.append((round(time.time() - t, 1), x, y, z, U.s32(s.word(base + 0xFC)), st["state"], st["done"]))
        if time.time() - t >= k * shot:
            s.screenshot("%s_%02d" % (tag, k)); k += 1
        time.sleep(every)
    s.record("trace " + tag, detail=str(out))
    return out


def boat_m16(s):
    """M16: the player starts on ferry 2 (CutsceneEvent 1 = TriggerEvent 1: the ferry crosses 130740 -> 135960 at 25 a frame);
    the car rides it (carsOnBoat) on the deck (EventSurface) and drives off at the far end onto land"""
    # C888 (#369 17.12.): 22 s = through the docking (the eased end; 14 s ended ~700 D2 short of 135960); M16_SHOT = frame interval
    tr = boat_trace(s, float(_E.get("M16_SECS", "22")), "m16", shot=float(_E.get("M16_SHOT", "2.0")))
    h = U.hdr(s)
    z0, z1 = d1(1, h[5], h[6])[1], tr[-1][3]                  # from the mission's start (the ride may be half over already)
    s.check("M16: the car rode the ferry (+%d D1)" % (z1 - z0), z1 - z0 > 5000, str(tr[:2] + tr[-2:]))
    base = U.status(s)["base"]; t1 = time.time(); k = 0; bz = U.s32(s.word(base + 0xFC))
    while bz != 135960 and time.time() - t1 < float(_E.get("M16_DOCK", "40")):   # C888: wait for the docking (eased end)
        if time.time() - t1 >= k * 2.0:
            s.screenshot("m16_d%02d" % k); k += 1
        time.sleep(0.5); bz = U.s32(s.word(base + 0xFC))
    s.record("docking wait", detail="%.1f s, boat z %d, player %s" % (time.time() - t1, bz, str(player(s))))
    s.check("M16: the ferry docked (D2 z 135960)", bz == 135960, "boat z %d, trace end %s" % (bz, str(tr[-1])))
    s.check("M16: no drowning on board", s.word(0x80097004) in (0, 25) and U.status(s)["state"] == 1, "drown %d state %d" % (s.word(0x80097004), U.status(s)["state"]))
    x, y, z = player(s)
    s.screenshot("m16_docked")
    s.drive(3.0, want=0.0)
    time.sleep(2.0)
    x2, y2, z2 = player(s)
    st = U.status(s)
    s.record("off the ferry", detail="%d %d %d -> %d %d %d, drown word %d state %d" % (x, y, z, x2, y2, z2, s.word(0x80097004), st["state"]))
    s.check("M16: drove off onto land, mission running", st["state"] == 1 and z2 - z > 1500, "dz %d state %d" % (z2 - z, st["state"]))
    s.screenshot("m16_off")


def boat_m15(s):
    """M15 (deterministic): the car on ferry 1's idle deck, TriggerEvent 0 (= what T5 / T7 fire: the ferry leaves -452 ->
    20000 at 40 a frame, eased) by the test aid; the car must ride the whole crossing on the deck (EventSurface + carsOnBoat,
    no drowning); then the script's own chain by poses: T5 (r 7500) -> T9 (r 10000 at the far end) -> complete"""
    U.sabotage(s)                                         # (#407: only with U2_SABOTAGE=1 = the negative control)
    dx, dz = d1(1, 425555, -452)
    s.pose(dx, dz, 0.0)
    x0, y0, z0 = player(s)
    U.poke(s, U.status(s)["base"] + STATUS_F8, 0 + 1)
    tr = boat_trace(s, float(_E.get("RIDE", "16")), "m15")
    base = U.status(s)["base"]; t1 = time.time()          # #407: the eased ferry (C789) needs ~23 s: wait for the docking (as M16)
    while U.s32(s.word(base + 0xFC)) != 20000 and U.status(s)["state"] == 1 and time.time() - t1 < 40:
        tr += boat_trace(s, 1.0, "m15_dock", shot=99)
    tr += boat_trace(s, 0.5, "m15_dock", shot=99)
    x1, y1, z1 = player(s)
    st = U.status(s)
    s.check("M15: the car rode ferry 1 across (+%d D1, ferry D2 z %d)" % (z1 - z0, tr[-1][4]), z1 - z0 > 20000 and tr[-1][4] == 20000, str(tr[:2] + tr[-2:]))
    s.check("M15: on the deck the whole way (y %d -> %d, no drowning, mission running)" % (y0, y1),
            abs(y1 - y0) < 400 and s.word(0x80097004) in (0, 25) and st["state"] == 1, str(st))
    st = U.status(s); t5 = U.target(s, st, 5); t9 = U.target(s, st, 9)
    x, z = d1(1, t5[3], t5[4]); s.pose(x, z, 0.0)
    U.wait_state(s, lambda st: st["done"] & (1 << 5), 20, "T5 done")
    x, z = d1(1, t9[3], t9[4] - 3000); s.pose(x, z, 0.0)
    U.wait_state(s, lambda st: st["state"] in (3, 5), 30, "mission complete")
    s.check("M15 complete", U.status(s)["state"] in (3, 5), str(U.status(s)))


def boat_m35(s):
    """M35: the player car posed on Rio's boat stern (T0, r 2000 -> TriggerEvent 0: the boat leaves at 6 a frame); Tanner
    plants the 3 detonators on the moving boat (boat points T4..T6 move with it: OffsetTarget) -> BombTimer 25 s with 3
    detonators -> DetonatorTimer: complete 3 s after the timer"""
    st = U.status(s)
    t0 = U.target(s, st, 0)
    U.getin_target(s, 1)                                  # the mission's car (T1) at the start
    x, z = d1(3, 200384, 386424)                          # on the idle boat's deck, inside T0 (r 2000): the boat leaves
    s.pose(x, z, 0.0)
    U.wait_state(s, lambda st: st["done"] & 1, 20, "T0 (on the boat) reached")
    tr = boat_trace(s, float(_E.get("M35T", "6")), "m35a", every=float(_E.get("M35E", "1.0")))
    s.check("M35: the boat left, the car rides it", tr[-1][4] > 387424 and tr[-1][3] - tr[0][3] > 300, str(tr[:2] + tr[-2:]))
    s.check("M35: the car stays on the deck (y)", min(t[2] for t in tr[len(tr) // 2:]) > -300, str([t[2] for t in tr]))
    U.tap2(s, ("up", "triangle"), 4); time.sleep(2.5)
    for k in (4, 5, 6):
        tanner_at(s, k, 0, world=(k == 4))
        U.wait_state(s, lambda st, k=k: st["done"] & (1 << k), 25, "T%d (detonator on the boat) done" % k)
    s.screenshot("m35_planted")
    if _E.get("ESCAPE") == "1":                            # #89 r3: off the boat to T7 before the blast -> complete
        tanner_at(s, 7, 0, world=False)
        U.wait_state(s, lambda st: st["state"] in (3, 5), 40, "complete at T7")
        s.check("M35 escaped: complete", U.status(s)["state"] in (3, 5), str(U.status(s)))
        return
    tr = boat_trace(s, 4, "m35b")
    s.check("M35: Tanner carried on the deck", U.status(s)["ptype"] == 2 and s.word(0x80097004) in (0, 25), str(tr[-1]))
    wait_log(s, "bomb timer out", "big explosion", timeout=120)
    for k in range(5):
        s.screenshot("m35_boom_%d" % k); time.sleep(0.3)
    U.wait_state(s, lambda st: st["state"] in (2, 3, 4, 5), 25, "mission over")
    st = U.status(s)
    s.check("M35 Tanner stayed on the boat: killed by the HEY_MOMMA (D2)", st["state"] in (2, 4), str(st))


def train_m22(s):
    """M22: TriggerEvent 0 at the start = the Vegas train (9 carriages from D2 z 982000 toward 762717 at 123 a frame).
    VIEW=1 (CHI_U2E2_VTVIEW=1 aid): screenshots from beside the track ahead of it; else Tanner on the track ahead of the
    train: touching a carriage = dead (objcoll.c pad) -> failed"""
    wait_log(s, "Vegas train starts")
    if _E.get("CHI_U2E2_VTVIEW") == "1":
        s.pose(*d1(2, -66655, 940000), 0.0)
        for k in range(6):
            s.screenshot("m22_train_%d" % k); time.sleep(0.5)
        return
    s.pose(*d1(2, -64000, 815000 if _E.get("WORST") == "1" else 900000), 0.0)   # open desert beside the track (WORST: near T0)
    U.tap2(s, ("up", "triangle"), 4); time.sleep(2.5)
    U.wait_state(s, lambda st: st["ptype"] == 2, 10, "on foot")
    if _E.get("WORST") == "1":                              # #89 r3 worst case: + a taken car (C273T reflections block)
        k = U.getin_target(s, 0)
        s.record("worst", detail="taken mission car %d (on the track)" % k)
        time.sleep(2.0)
        s.screenshot("m22_taken")
        U.tap2(s, ("up", "triangle"), 4); time.sleep(2.5)
        try:
            U.wait_state(s, lambda st: st["ptype"] == 2, 10, "on foot again")
        except Exception as ex:                             # #89 r4: M22's script locks the doors in a mission car (SetDoorsLocked)
            s.record("worst", detail="no exit from the taken car (%s): M22 locked the doors; the pool figure is taken" % ex)
            return
    import re as _re
    tl = [l for l in e2_log(s) if " train: on 1 " in l]
    lz = int(_re.search(r"z (-?[0-9]+) [.][.]", tl[-1]).group(1)) if tl else 960000
    t0 = U.target(s, U.status(s), 0)
    U.poke(s, U.status(s)["base"] + STATUS_F8, 0xA5000000 | 0 << 8 | 0xF0 | 0)   # Tanner at target 0 (on the track, ahead)
    s.record("train", detail="train lead D2 z %d, Tanner at T0 z %d" % (lz, t0[4]))
    U.wait_state(s, lambda st: st["state"] in (2, 4), 120, "mission over")
    st = U.status(s)
    msgs = [l.split(" message ", 1)[1] for l in e2_log(s) if " message " in l]
    s.record("messages", detail=" | ".join(msgs))
    dead = any("U2 f" in l and "message" in l for l in e2_log(s)) and st["reason"] != 1
    s.check("M22: Tanner on the track killed by the train (not the timer)", st["state"] in (2, 4) and st["reason"] != 1, str(st))
    s.screenshot("m22_end")

def run(s):
    U.start(s)
    if MISSION == 40:
        heli_m40(s); return
    if MISSION == 22:
        train_m22(s); return
    if EVENT == "boat":
        {16: boat_m16, 15: boat_m15, 35: boat_m35}[MISSION](s); return
    if EVENT == "chain" and MISSION == 30:
        chain_m30(s); return
    if EVENT == "chain" and MISSION == 32:
        chain_m32(s); return
    if EVENT == "run":
        run_mode(s)
        return
    if EVENT == "chain":
        if MISSION == 15:                                  # #407: M15 has no switch chain (its T1 is a car, never 'done'): the ferry
            boat_m15(s); return
        if MISSION != 20:
            raise RuntimeError("u2_events2: no EVENT=chain script for mission %d (20, 30, 32)" % MISSION)
        chain_m20(s)
        return
    doors = DOORS[MISSION]
    if _E.get("DOOR"):
        doors = [doors[int(_E["DOOR"])]]
    for d in doors:
        door_test(s, d)

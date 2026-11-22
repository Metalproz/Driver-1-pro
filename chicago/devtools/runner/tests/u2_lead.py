"""C268 #90: Driver 2's lead AI (leadai.c FreeRoamer via chicago/c129/d2lead.cpp, CHI_U2_LEADAI=1) in M14 / M28 / M34 (env
MISSION=14|28|34). Driver 2: MRCreateCar makes the lead car at once (any distance), FakeMotion moves it along the roads while
it is > 15900 from the player, near it drives (random exits by the mission's junction weights, obstacle map, rubber-band
thrust: faster the closer the player); the target completes when its damage reaches maxDamage (M14 / M28: then steal it);
no distance fail (mission.c only fails a lead target that is gone), only the timer / the player's wreck.
Steps (MODE=logic, default): 1. the AI starts, FakeMotion far away, the car moves along the road, the mission keeps running;
2. the player's car posed 2500 behind it -> it leaves FakeMotion and drives off (> 2500 D1 in 6 s, on Driver 2 roads);
3. a pad bot follows (steer at it, full throttle) FOLLOW_S s: distances / the lead's damage only from contacts;
4. wreck: the bot rams it (RAM_S s; then test aid: its damage set just below maxDamage, one more ram) -> 'wrecked: confused',
   it stops; M34 completes, M14 / M28 steal it (Tanner at its door, test aid) -> the target is done.
MODE=timer: CHI_U2_TIMESCALE=0.25, the player stands -> 'Out of time' (Driver 2's only fail besides the wreck)."""
import math, os, re, struct, time
import importlib.util
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "34"); _E.setdefault("MENU", "1")
LMODE = _E.get("LEAD_MODE", "logic")
_sp = importlib.util.spec_from_file_location("u2_mission_ld", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
ENV.update({k: _E[k] for k in ("CHI_U2_LEADAI",) if k in _E}); ENV["CHI_U2_LEADLOG"] = _E.get("CHI_U2_LEADLOG", "30")   # (default ON inside CHI_U2)
if LMODE == "timer":
    ENV["CHI_U2_TIMESCALE"] = "0.25"
else:
    ENV["CHI_U2_TIMESCALE"] = _E.get("CHI_U2_TIMESCALE", "4")   # (the fast copy runs ~3x: room for the test steps)
SESSION = dict(day=_E.get("U2_DAY", "var_m45_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m45_chi_night.lev"), s4=True, env=ENV)
CAR0, SZ = 0x8009B0A4, 0x18C
FOLLOW_S, RAM_S = float(_E.get("FOLLOW_S", "20")), float(_E.get("RAM_S", "30"))
LEAD_TI = {14: 1, 28: 2, 34: 1}


def s32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def carp(s, k):
    b = CAR0 + SZ * k
    return s32(s.word(b + 0x18)), s32(s.word(b + 0x20)), s.word(b + 0xF8) & 4095


def lead_words(s):
    st = UM.status(s)
    w = struct.unpack("<4i", s.ram(st["base"] + 0x80, 16))
    return dict(on=w[0] & 0xFF, dstate=(w[0] >> 8) & 0xFF, fake=(w[0] >> 16) & 1, car=w[1], dmg=w[2], speed=w[3])


def lead_lines(s, key):
    return [l for l in UM.u2_log(s) if key in l]


def follow(s, k, secs, ram=False, stop_pred=None):
    """pad-only follower: steer at the lead car (pure pursuit on its position, 600 ahead of it when ramming), full throttle
    (SQUARE to brake when far off-angle at speed); returns (min, max, mean distance D1)"""
    t0 = time.time(); ds = []
    try:
        while time.time() - t0 < secs:
            px, pz, ph = carp(s, 0); lx, lz, lh = carp(s, k)
            if ram:                                    # aim a bit ahead of it (it moves)
                a = 2 * math.pi * lh / 4096.0
                lx, lz = lx + 600 * math.sin(a), lz + 600 * math.cos(a)
            d = math.hypot(lx - px, lz - pz); ds.append(d)
            want = math.atan2(lx - px, lz - pz)
            err = (want - 2 * math.pi * ph / 4096.0 + math.pi) % (2 * math.pi) - math.pi
            btn = ["cross"]
            if err > 0.06: btn.append("right")
            elif err < -0.06: btn.append("left")
            if abs(err) > 1.6 and d > 1500: btn = ["square"] + btn[1:]
            s.hold(*btn)
            if stop_pred and stop_pred():
                break
            time.sleep(0.04)
    finally:
        s.release()
    return (min(ds), max(ds), sum(ds) / len(ds)) if ds else (0, 0, 0)


def run(s):
    m = UM.MISSION
    UM.start(s)
    UM.wait_state(s, lambda st: st["frame"] >= 5, 15, "core frame 5")
    if LMODE == "chain":
        return chain(s)
    if LMODE == "timer":
        s.wait_for(lambda: (UM.status(s) or {}).get("state", 1) >= 2, 150, "mission over")
        st = UM.status(s)
        s.check("M%d timer: Driver 2's out-of-time fail (U2_FAIL_TIME 1)" % m, st["state"] in (2, 4) and st["reason"] == 1, str(st))
        s.check("no lead 'got away' fail while it was far", not [x for x in UM.messages(s) if "get away" in x or "got away" in x],
                str(UM.messages(s)))
        return
    s.wait_for(lambda: lead_lines(s, "lead AI: target"), 20, "the lead AI starts")
    line = lead_lines(s, "lead AI: target")[0]
    s.record("lead start", detail=line)
    k = int(re.search(r"car (\d+)", line).group(1))
    ti = int(re.search(r"target (\d+)", line).group(1))
    s.check("the lead is the mission's lead target", ti == LEAD_TI[m], line)
    # 1. far away: FakeMotion, moving along the roads
    s.wait_for(lambda: lead_words(s)["fake"] == 1, 10, "FakeMotion while far")
    p0 = carp(s, k); time.sleep(3.0); p1 = carp(s, k)
    moved = math.hypot(p1[0] - p0[0], p1[1] - p0[1])
    s.check("far: the lead moves along the roads (FakeMotion)", moved > 1500, "car %d moved %.0f D1 in 3 s, words %s" % (k, moved, lead_words(s)))
    s.check("far: the mission keeps running (no distance fail)", UM.status(s)["state"] == 1, str(UM.status(s)))
    # 2. the player (into the mission's own car, target 0: M14 / M28 / M34 start on foot) posed behind it: it drives off
    if UM.status(s)["ptype"] != 1:
        UM.getin_target(s, 0)
    UM.poke(s, 0x8009681C, 1)                        # INVINCIBILITY (test aid: the bot's crashes do not end the run)
    def behind(dist=2500):
        x, z, h = carp(s, k); a = 2 * math.pi * h / 4096.0
        s.pose(x - dist * math.sin(a), z - dist * math.cos(a), a, settle=0.3)
    def hop(v=1):                                    # test aid: the lead hops 3000 ahead of the player (status +0x90; 2 = facing him)
        UM.poke(s, UM.status(s)["base"] + 0x90, v)
        s.wait_for(lambda: s.word(UM.status(s)["base"] + 0x90) == 0, 5, "lead hop")
    hop()
    ok = s.wait_for(lambda: lead_words(s)["fake"] == 0, 8, "near: the lead drives", fail=False)
    s.record("near", detail=str(lead_lines(s, "near: drives")[-1:]))
    q0 = carp(s, k); spd = []; t1 = time.time()
    while time.time() - t1 < 6.0:
        w = lead_words(s)
        if not w["fake"]: spd.append(w["speed"])
        time.sleep(0.3)
    q1 = carp(s, k)
    moved = math.hypot(q1[0] - q0[0], q1[1] - q0[1])
    s.check("near: the lead car drives off (accelerates on the road, not standing)", ok and spd and max(spd) > 60,
            "max speed %s D2/frame over %d samples, moved %.0f D1" % (max(spd) if spd else None, len(spd), moved))
    drv = [l for l in lead_lines(s, " lead car %d D2 " % k) if " st 3 " in l or " st 0 " in l or " st 5 " in l]
    s.record("drive log", detail=" | ".join(x.split("U2 ")[1][:120] for x in drv[-6:]))
    s.screenshot("lead_drives")
    # 3. follow (a pad bot; it escapes a standing / slow player within ~10 s on its rubber band: hop it in front again)
    hop()
    d0 = lead_words(s)["dmg"]
    mn, mx, mean = follow(s, k, FOLLOW_S)
    lw = lead_words(s)
    s.record("follow", detail="dist min %.0f max %.0f mean %.0f D1, lead damage %d -> %d, dstate %d fake %d" % (mn, mx, mean, d0, lw["dmg"], lw["dstate"], lw["fake"]))
    s.check("follow: the lead's damage only from contacts (none without the player's car)", lw["dmg"] == d0 or mn < 1500, "%d -> %d, min dist %.0f" % (d0, lw["dmg"], mn))
    s.screenshot("follow")
    # 4. wreck
    done = lambda: lead_words(s)["on"] == 2 or UM.status(s)["state"] in (3, 5)
    t_ram = time.time()
    if lead_words(s)["fake"]:
        hop()
    follow(s, k, RAM_S, ram=True, stop_pred=done)
    by_bot = done()
    if not by_bot:
        st = UM.status(s); t = UM.target(s, st, ti)
        UM.poke(s, st["base"] + 0x98, 0xA5000000 | int(t[13] * 0.9))  # test aid: the lead's damage 90 % of maxDamage (baseline)
        s.wait_for(lambda: s.word(UM.status(s)["base"] + 0x98) == 0, 5, "lead damage set")
        for _ in range(4):
            if done(): break
            hop(2)
            follow(s, k, 8, ram=True, stop_pred=done)
    lw = lead_words(s)
    wl = lead_lines(s, "wrecked (damage")
    s.check("wreck: the lead car is wrecked -> confused (stops)", lw["on"] == 2 or bool(wl),
            "%s %s, by the bot alone: %s (%.0f s), player hits %s" % (lw, wl[:1], by_bot, time.time() - t_ram, len(lead_lines(s, "(window 50)"))))
    time.sleep(2.0)
    a0 = carp(s, k); time.sleep(1.5); a1 = carp(s, k)
    s.check("wrecked: it stands", math.hypot(a1[0] - a0[0], a1[1] - a0[1]) < 300, "moved %.0f" % math.hypot(a1[0] - a0[0], a1[1] - a0[1]))
    if m == 34:
        UM.wait_state(s, lambda st: st["state"] in (3, 5), 15, "M34 complete")
        s.check("M34: complete ('Well done you stopped the hitman.')", UM.status(s)["state"] in (3, 5), str(UM.status(s)))
    else:
        time.sleep(1.0)
        if UM.status(s)["ptype"] == 1:                 # out of the player's own car first (the door aid wants Tanner on foot)
            for _ in range(3):
                UM.tap2(s, ["up", "triangle"], 3, gap=2.0)
                if s.wait_for(lambda: UM.status(s)["ptype"] == 2, 6, "out of the car", fail=False): break
        UM.to_door(s, k)
        ok = s.wait_for(lambda: UM.target(s, UM.status(s), ti)[1] & 2, 10, "lead target done (stolen)", fail=False)
        s.check("M%d: wrecked lead stolen -> target %d done" % (m, ti), ok, str(UM.status(s)))
    s.screenshot("end")


def chain(s):
    """LEAD_MODE=chain (M14: 4 lead cars, each wrecked -> 'Check the car.' -> stolen -> the next one): per lead car the damage
    baseline 90 % (test aid +0x98), facing hops (+0x90 = 2) and rams; after 3 missed rams the baseline is set to 101 % (a
    damage write, test aid); then out of the current car, into the wrecked lead (door aid) -> its target done -> next"""
    m = UM.MISSION
    leads = [i for i in range(16) if (lambda t: t[0] == 2 and t[9] == 3 and not (t[10] & 1))(UM.target(s, UM.status(s), i))]
    s.record("leads", detail="targets %s" % leads)
    UM.poke(s, 0x8009681C, 1)                        # INVINCIBILITY (the bot's crashes)
    if UM.status(s)["ptype"] != 1:
        UM.getin_target(s, 0)
    done_n = 0
    for n, ti in enumerate(leads):
        s.wait_for(lambda: any(("target %d car" % ti) in l for l in lead_lines(s, "lead AI: target")), 40, "lead %d (target %d) starts" % (n + 1, ti))
        line = [l for l in lead_lines(s, "lead AI: target") if ("target %d car" % ti) in l][-1]
        k = int(re.search(r"car (\d+)", line).group(1))
        if UM.status(s)["ptype"] != 1:               # (back into a car: the one just stolen is ours already)
            UM.getin_target(s, 0)
        st = UM.status(s); t = UM.target(s, st, ti)
        nw = len(lead_lines(s, "wrecked (damage"))
        wrecked = lambda: len(lead_lines(s, "wrecked (damage")) > nw
        UM.poke(s, st["base"] + 0x98, 0xA5000000 | int(t[13] * 0.9))
        s.wait_for(lambda: s.word(UM.status(s)["base"] + 0x98) == 0, 5, "lead damage baseline")
        how = "ram"
        for _ in range(3):
            if wrecked(): break
            UM.poke(s, UM.status(s)["base"] + 0x90, 2)
            s.wait_for(lambda: s.word(UM.status(s)["base"] + 0x90) == 0, 5, "facing hop")
            follow(s, k, 8, ram=True, stop_pred=wrecked)
        if not wrecked():
            how = "damage write"
            UM.poke(s, UM.status(s)["base"] + 0x98, 0xA5000000 | int(t[13] * 1.01))
            s.wait_for(wrecked, 10, "wrecked by the damage write")
        wl = [l for l in lead_lines(s, "wrecked (damage")][-1]
        s.check("lead %d (target %d, car %d) wrecked -> confused (%s)" % (n + 1, ti, k, how), True, wl.split("U2 ")[1])
        time.sleep(1.0)
        for _ in range(3):                           # out of the current car, into the wrecked lead
            if UM.status(s)["ptype"] == 2: break
            UM.tap2(s, ["up", "triangle"], 3, gap=2.0)
            s.wait_for(lambda: UM.status(s)["ptype"] == 2, 6, "out of the car", fail=False)
        ok = False
        for _ in range(3):
            UM.to_door(s, k)
            if s.wait_for(lambda: UM.target(s, UM.status(s), ti)[1] & 2, 8, "target %d done (stolen)" % ti, fail=False):
                ok = True; break
        s.check("lead %d stolen -> target %d done" % (n + 1, ti), ok, "%s msgs %s" % (UM.status(s), UM.messages(s)[-3:]))
        if not ok:
            return
        done_n += 1
    UM.wait_state(s, lambda st: st["state"] in (3, 5), 30, "M%d complete" % m)
    s.check("M%d: all %d lead cars wrecked + stolen -> complete" % (m, done_n), UM.status(s)["state"] in (3, 5) and done_n == len(leads),
            "%s msgs %s" % (UM.status(s), UM.messages(s)[-4:]))
    s.screenshot("chain_end")

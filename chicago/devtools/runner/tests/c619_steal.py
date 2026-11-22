"""C619 (Infrastructure #198, user probe 56 F33): M28 'Steal the keys' - the wrecked lead car must stop so Tanner can get in.
Bug (user log, M28): 'Get in and take the key.' while the lead AI kept driving: the core read the lead's RAW damage (Driver 1's
traffic scenery test FUN_80014F28 adds wall hits after the post-physics lead-damage filter), the lead frame filtered it away.
Driver 2: bcollide.c's lead damage rules at the hit + mission.c SetConfusedCar together with SetCarToBeStolen.
Steps (MISSION=28, CHI_C619=1 unless C619=0):
 A. raw damage: the lead car's Driver 1 damage word written to 110 % of maxDamage with no player contact (= a wall hit outside
    the 50-frame window, as the scenery test does after our filter) -> Driver 2: it does not count -> no steal message, damage
    back, the lead drives on. (C619=0 = the probe-56 behaviour: the message may come while the car keeps driving.)
 B. the player rams it (test aids: damage baseline 90 %, facing hops) -> 'Get in and take the key.' + SetConfusedCar in the same
    core frame; the car stops and stays (speed < 1 per frame, < 150 D1 moved over 3 s).
 C. Tanner out of the player's car, at the lead's door (aid), TRIANGLE = C204's TannerCanEnterCar -> target done -> mission
    complete ('You have the keys, well done.')."""
import math, os, re, struct, time
import importlib.util
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "28"); _E.setdefault("MENU", "1")
_sp = importlib.util.spec_from_file_location("u2_lead_c619", Path(__file__).with_name("u2_lead.py"))
UL = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UL)
UM = UL.UM
ENV = dict(UL.ENV)
ENV["CHI_C619"] = _E.get("C619", "1")
ENV["CHI_U2_LEADLOG"] = "0"
FULLDMG = _E.get("FULLDMG") == "1"                   # C611: the stolen car at full damage (M19's case)
if "C611" in _E: ENV["CHI_C611"] = _E["C611"]
for _k in ("CHI_C619E", "CHI_C613D2"):
    if _k in _E: ENV[_k] = _E[_k]
SESSION = dict(UL.SESSION, env=ENV)


def dmg_raw(s, k):
    return s.word(UL.CAR0 + UL.SZ * k + 0x17C) & 0xFFFF


def set_raw(s, k, v):
    a = UL.CAR0 + UL.SZ * k + 0x17C
    w = s.word(a)
    s.poke32(a, (w & 0xFFFF0000) | (v & 0xFFFF))


def run(s):
    m = UM.MISSION
    UM.start(s)
    UM.wait_state(s, lambda st: st["frame"] >= 5, 15, "core frame 5")
    s.wait_for(lambda: UL.lead_lines(s, "lead AI: target"), 20, "the lead AI starts")
    line = UL.lead_lines(s, "lead AI: target")[0]
    k = int(re.search(r"car (\d+)", line).group(1)); ti = int(re.search(r"target (\d+)", line).group(1))
    s.record("lead", detail=line)
    if UM.status(s)["ptype"] != 1:
        UM.getin_target(s, 0)
    UM.poke(s, 0x8009681C, 1)                        # INVINCIBILITY (the rams)
    base = UM.status(s)["base"]
    def hop(v=1):
        UM.poke(s, UM.status(s)["base"] + 0x90, v)
        s.wait_for(lambda: s.word(UM.status(s)["base"] + 0x90) == 0, 5, "lead hop")
    hop()
    s.wait_for(lambda: UL.lead_words(s)["fake"] == 0, 8, "near: the lead drives", fail=False)
    t = UM.target(s, UM.status(s), ti); maxd = t[13]
    mx = s.word(0x80096E7C) & 0xFFFF or 1           # (U2_MAXDMG: Driver 1's damage scale; D2 = raw x maxDamage(mission) / mx)
    # A. raw damage (no contact): the player keeps 6000+ away (the lead drives off; the player stands)
    time.sleep(2.0)
    nmsg = len(UM.messages(s))
    d_before = dmg_raw(s, k)
    st = UM.status(s)
    maxp = struct.unpack("<i", s.ram(st["base"] + 256 + 132, 4))[0] or 20000   # U2State.max_damage
    raw = min(0xFFFF, int(maxd * 1.10 * mx / maxp) + 1)
    for _ in range(6):                                # a few frames of 'wall hits' (as the stuck car at the dumpster)
        set_raw(s, k, raw); time.sleep(0.05)
    time.sleep(2.0)
    lw = UL.lead_words(s); msgs = UM.messages(s)[nmsg:]
    s.record("A raw", detail="maxDamage %d, D1 scale %d / %d: raw %d -> now %d (before %d), words %s, msgs %s" % (maxd, mx, maxp, raw, dmg_raw(s, k), d_before, lw, msgs))
    steal_a = any("Get in" in x for x in msgs)
    s.check("A: a wall hit without the player (raw damage past maxDamage) does not wreck / steal it (bcollide.c lead rule)",
            not steal_a and lw["on"] == 1, "steal msg %s, lead on %d, damage %d" % (steal_a, lw["on"], lw["dmg"]))
    if steal_a:                                       # (the probe-56 bug: does the car keep driving?)
        p0 = UL.carp(s, k); time.sleep(3.0); p1 = UL.carp(s, k)
        s.record("A bug", detail="after the steal message the lead moved %.0f D1 in 3 s, words %s" % (math.hypot(p1[0] - p0[0], p1[1] - p0[1]), UL.lead_words(s)))
        s.screenshot("A_bug")
        return
    # B. rams
    UM.poke(s, base + 0x98, 0xA5000000 | int(maxd * 0.9))
    s.wait_for(lambda: s.word(UM.status(s)["base"] + 0x98) == 0, 5, "lead damage baseline 90 %")
    nmsg = len(UM.messages(s)); nconf = len(UL.lead_lines(s, "C619 f"))
    done = lambda: UL.lead_words(s)["on"] == 2 or any("Get in" in x for x in UM.messages(s)[nmsg:])
    for _ in range(8):
        if done(): break
        hop(2)
        UL.follow(s, k, 8, ram=True, stop_pred=done)
    msgs = UM.messages(s)[nmsg:]
    conf = UL.lead_lines(s, "C619 f")[nconf:]
    mline = [l for l in UL.lead_lines(s, " message 'Get in")][-1:]
    fm = int(re.search(r"U2 f(\d+)", mline[0]).group(1)) if mline else -1
    fc = int(re.search(r"C619 f(\d+)", conf[0]).group(1)) if conf else -2
    s.check("B: rammed to maxDamage -> 'Get in and take the key.' + SetConfusedCar in the same core frame",
            bool(mline) and (fm == fc or ENV["CHI_C619"] != "1"), "message f%d, SetConfusedCar f%d, words %s" % (fm, fc, UL.lead_words(s)))
    s.hold("square"); time.sleep(2.0); s.release()  # the player's car brakes (its ram must not push the stopped car on)
    time.sleep(0.5)
    p0 = UL.carp(s, 0); a0 = UL.carp(s, k); spd = []
    t0 = time.time()
    while time.time() - t0 < 3.0:
        spd.append(abs(UL.s32(s.word(UL.CAR0 + UL.SZ * k + 0x108)))); time.sleep(0.2)
    a1 = UL.carp(s, k); p1 = UL.carp(s, 0)
    mv = math.hypot(a1[0] - a0[0], a1[1] - a0[1])
    s.check("B: the wrecked lead stops and stays (D2 SetConfusedCar: THRUST_STOP)", mv < 150 and max(spd) < 30,
            "moved %.0f D1 in 3 s, speed max %d, player moved %.0f, gap %.0f, thrust %d hb %d" % (
                mv, max(spd), math.hypot(p1[0] - p0[0], p1[1] - p0[1]), math.hypot(a1[0] - p1[0], a1[1] - p1[1]),
                UL.s32(s.word(UL.CAR0 + UL.SZ * k + 0xF0)), s.word(UL.CAR0 + UL.SZ * k + 0xFC)))
    s.screenshot("B_stopped")
    # C. Tanner gets in
    for _ in range(3):
        if UM.status(s)["ptype"] == 2: break
        UM.tap2(s, ["up", "triangle"], 3, gap=2.0)
        s.wait_for(lambda: UM.status(s)["ptype"] == 2, 6, "out of the car", fail=False)
    s.screenshot("C_on_foot")
    if FULLDMG:                                       # C611 (M19 case): the rammed car at full damage (Jericho's car after the rams)
        set_raw(s, k, s.word(0x80096E7C) & 0xFFFF)
        s.record("C611", detail="lead car %d damage set to Driver 1's maximum before Tanner gets in" % k)
    ok = False
    for _ in range(3):
        UM.to_door(s, k)
        if s.wait_for(lambda: UM.target(s, UM.status(s), ti)[1] & 2, 8, "target %d done (stolen)" % ti, fail=False):
            ok = True; break
    if FULLDMG:
        for n in range(3):
            time.sleep(0.25); s.screenshot("C611_msg_%d" % n)
        tab = [s.word(0x8008BD5C + 16 * 0x15), s.word(0x8008BD5C + 16 * 0x15 + 4)]
        d1m = [s.word(0x800C7008), s.word(0x800C7018), s.word(0x800C7028)]
        s.check("C611: one message (Driver 1's own 'You`ve wrecked your car!' off in a Driver 2 mission)",
                (tab == [0, 0]) == (ENV.get("CHI_C611") == "1"), "D1 table 0x15 %s, D1 block +0x104 / +0x114 / +0x124 %s, core msgs %s" % (
                    [hex(x) for x in tab], [hex(x) for x in d1m], UM.messages(s)[-2:]))
    s.check("C: Tanner gets into the stopped lead car (C204 TannerCanEnterCar) -> target done", ok, "%s" % UM.status(s))
    UM.wait_state(s, lambda st: st["state"] in (3, 5), 30, "M%d complete" % m)
    s.check("C: M%d complete ('You have the keys, well done.')" % m, UM.status(s)["state"] in (3, 5),
            "%s msgs %s" % (UM.status(s), UM.messages(s)[-3:]))
    time.sleep(3.0)
    s.screenshot("C_end")
    s.record("end menu", detail=str([l for l in UM.u2_log(s) if "C619E" in l][-1:]))

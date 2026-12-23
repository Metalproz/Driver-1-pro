"""U2-A (C268 finish round, 10.11.): FUNCTIONAL finishes of the Chicago story missions (M1-M7, M9, M10 = Havana map but
Chicago's chapter). FIN = {mission: fn(s, F)}; F = devtools/u2/finish.py, F.U = runner u2_mission. Aids per mission in
the docstrings; every aid goes through F.aid -> status.json. Run: MISSION=n MODE=functional (see finish.py)."""


def _chase_slot(F, s):
    def slot(st):
        cs = F.U.chase_status(s, st)
        return cs["slot"] if cs["cs"] in (1, 2) and cs["slot"] > 0 else None
    return slot


def m2(s, F):
    """Chase the witness: T1 = chase stream car (fails > 15900 D2), T0 = its station point (r 10000) -> complete.
    Aids: follow (player held on the sedan's trail ~3000 D1 behind it from core frame 1)."""
    st = F.start(s, 2, early=lambda st: F.follow(s, _chase_slot(F, s), gap=3000))
    return F.finish_check(s, "followed the sedan to the station")


FIN = {2: m2}


def m4(s, F):
    """Tailing the drop: T1 = tail car (proximity: < 4000 D2 'He saw you', > 15900 D2 lost), T0 = the drop point.
    Aids: INFINITE MASS (Cheats screen), follow on the car's trail ~8300 D2 behind it."""
    F.select_cheats(s, ["INFINITE MASS"])
    slot = _chase_slot(F, s)
    rel = lambda st: st["state"] != 1 or F.U.chase_status(s, st)["cs"] == 2
    st = F.start(s, 4, early=lambda st: F.follow(s, slot, gap=11000, min_gap=5600, stop=rel, keep=True))
    F.check_cheats(s, ["INFINITE MASS"])
    st = F.U.status(s)
    cs = F.U.chase_status(s, st)
    t0 = F.U.target(s, st, 0)
    x, y, z, r = F.car_xyz(s, cs["slot"]) if cs["slot"] > 0 else (0, 0, 0, 0)
    s.record("stream end", detail="state %d cs %s car D1 %d %d, T0 D2 %d %d -> D1 %s, player %s, msg %r" % (
        st["state"], cs, x, z, t0[3], t0[4], F.conv(s)(t0[3], t0[4]), s.pos(), st["msg"]))
    F.release(s)
    return F.finish_check(s, "tailed to the drop")


FIN[4] = m4


def m6(s, F):
    """Chase the intruder: on-foot start (Tanner's own car kept beside him, CHI_U2_CUTCARS), T1 = chase stream car
    (> 15900 D2 lost), T2 = its end point (r 10000). Aids: follow (Tanner / his car held on the car's trail)."""
    def early(st):
        # #120: with CHI_U2_CUTPLAY the intro is PLAYED (core frame 1 for its 311 frames); T3 = the kept car only at its release
        s.wait_for(lambda: F.U.target(s, F.U.status(s), 3)[6] > 0 or F.U.status(s)["state"] != 1, 60, "T3 (Tanner's car) set",
                   poll=0.03, fail=False)
        st = F.U.status(s)
        k = F.U.target(s, st, 3)[6]                  # T3 = Tanner's own car (the skipped / played intro's kept car)
        s.check("into Tanner's car (T3 car %d)" % k, k > 0 and F.getin(s, k), str(F.U.status(s)))
        F.follow(s, _chase_slot(F, s), gap=3000, log_every=2.0)
    st = F.start(s, 6, early=early)
    return F.finish_check(s, "followed the intruder")


FIN[6] = m6


def m10(s, F):
    """Follow the tattooed Brazilian (Havana): T0 = tail car (proximity: < 4000 D2 'he saw you', > 15900 D2 lost),
    T1 = the point (r 2033). Doors locked. Aids: follow on the car's trail ~8300 D2 behind it (as M4)."""
    slot = _chase_slot(F, s)
    rel = lambda st: st["state"] != 1 or F.U.chase_status(s, st)["cs"] == 2
    st = F.start(s, 10, early=lambda st: F.follow(s, slot, gap=11000, min_gap=5600, stop=rel, keep=True))
    st = F.U.status(s)
    s.record("stream end", detail="state %d chase %s msg %r player %s" % (st["state"], F.U.chase_status(s, st), st["msg"], s.pos()))
    F.release(s)
    return F.finish_check(s, "tailed the Brazilian")



FIN[10] = m10
LOSE = ["IMMUNITY", "INVINCIBILITY"]                 # IMMUNITY: no pursuit -> 'Lose the tail' points complete (U2-C)


def _bit(F, s, i, what, timeout=30):
    return F.U.wait_state(s, lambda st: st["done"] & (1 << i) or st["state"] != 1, timeout, what)


def _pose_t(F, s, i, why):
    t = F.U.target(s, F.U.status(s), i)
    F.pose_d2(s, t[3], t[4], 0, why)


def m5(s, F):
    """Escape to the safe house: IMMUNITY + INVINCIBILITY (Cheats screen), car posed on the apartment T3 (inside the
    75000 zone T2): T2 then T3 complete by the script."""
    F.select_cheats(s, LOSE)
    F.start(s, 5)
    F.check_cheats(s, LOSE)
    _pose_t(F, s, 3, "car posed on the apartment point T3")
    return F.finish_check(s, "posed at the apartment")


def m9(s, F):
    """Leaving Chicago: IMMUNITY + INVINCIBILITY, car posed on the train point T1 (inside the zone T0)."""
    F.select_cheats(s, LOSE)
    F.start(s, 9)
    F.check_cheats(s, LOSE)
    _pose_t(F, s, 1, "car posed on the train point T1")
    return F.finish_check(s, "posed at the train")


def m7(s, F):
    """Caine's compound: on foot -> door aid into T8 (doors lock) -> car posed on T15 (the yard's way out) -> T14."""
    F.select_cheats(s, LOSE)
    F.start(s, 7)
    F.check_cheats(s, LOSE)
    F.wait_released(s)                               # #407: after the played intro (slots read before it are the intro's own cars)
    F.U.wait_state(s, lambda st: F.U.target(s, st, 8)[6] >= 0, 30, "car target 8 created")
    k = F.U.target(s, F.U.status(s), 8)[6]
    if k in (0, 24) and F.U.in_target_already(s, 8): # #407: another car picked on the car list: he is in it (C561R)
        s.check("into car target 8 (the picked car)", True, str(F.U.status(s)))
    else:
        s.check("into car target 8 (car %d)" % k, F.getin(s, k), str(F.U.status(s)))
    _pose_t(F, s, 15, "car posed on T15")
    _bit(F, s, 15, "T15 done")
    _pose_t(F, s, 14, "car posed on T14")
    return F.finish_check(s, "posed out of the compound")


def m1(s, F):
    """Surveillance tip off: door aid into T0, car posed at Jones (T3 zone), out (pad UP + TRIANGLE), door aid into
    Jones' car T2."""
    F.select_cheats(s, LOSE)
    F.start(s, 1)
    F.check_cheats(s, LOSE)
    F.U.wait_state(s, lambda st: F.U.target(s, st, 0)[6] > 0, 30, "car target 0 created")
    k = F.U.target(s, F.U.status(s), 0)[6]
    s.check("into car target 0 (car %d)" % k, F.getin(s, k), str(F.U.status(s)))
    _pose_t(F, s, 3, "car posed at Jones (T3)")
    _bit(F, s, 3, "at Jones (T3)")
    F.wait_end(s, 10)                                # the script completes the mission at Jones (T4 + CompleteAll...)
    if (F.U.status(s) or {}).get("state", 1) != 1:
        return F.finish_check(s, "at Jones")
    for _ in range(4):
        F.U.tap2(s, ("up", "triangle"), 4)
        if s.wait_for(lambda: (F.U.status(s) or {}).get("ptype") == 2, 6, "on foot", fail=False):
            break
    F.U.wait_state(s, lambda st: F.U.target(s, st, 2)[6] > 0, 30, "Jones' car (T2) created")
    k2 = F.U.target(s, F.U.status(s), 2)[6]
    s.check("into Jones' car (car %d)" % k2, F.getin(s, k2), str(F.U.status(s)))
    return F.finish_check(s, "Jones' car")


HEAD3 = 288                                          # M3's intro cutscene frames (log 'CutsceneEvent 1 (cutscene 288 frames)')


def m3(s, F):
    """Train pursuit: the mission train (lost beyond 30000 D2 of its engine) runs Driver 2's El path (u2_mission EL3,
    ~140 D2 / frame, held at its next station). Aids: the player car held on the El path at 140 x core frame - 3000
    (the train's own pace; 30000 slack = ~200 frames), then posed on the station zone T2 and the platform T3 (2D)."""
    import math, time
    EL = F.U.EL3
    cum = [0.0]
    for a, b in zip(EL, EL[1:]):
        cum.append(cum[-1] + math.dist(a, b))

    def at(d):
        d = max(0.0, min(d, cum[-1]))
        for q in range(len(EL) - 1):
            if d <= cum[q + 1]:
                f = (d - cum[q]) / (cum[q + 1] - cum[q])
                a, b = EL[q], EL[q + 1]
                rot = int(round(math.atan2(b[0] - a[0], b[1] - a[1]) * 4096 / (2 * math.pi))) & 4095
                return a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, rot
        return EL[-1][0], EL[-1][1], 0

    def early(st):
        y = s.pos()[1]
        c = F.conv(s)
        F.aid(s, "follow", "player car held on the El path at the train's pace")
        s.record("el train records", detail="%s; player D1 %s status D2 %s %s" % (F.eltrain_debug(s), s.pos(), st["px"], st["pz"]))
        t0, tl = time.time(), 0
        try:
            while time.time() - t0 < 600:
                st = F.U.status(s)
                if not st or st["state"] != 1:
                    break
                d = 140.0 * (st["frame"] + HEAD3) - 3000.0   # CHI_U2_CUTSTART: the train's head start = the skipped intro
                x, z, rot = at(d)
                x1, z1 = c(x, z)
                F.hold(s, x1, y + 60, z1, rot)
                if time.time() - tl > 4:
                    tl = time.time()
                    s.record("el follow", detail="core f%d path %.0f / %.0f, held D2 %d %d, train D1 %s, msg %r"
                             % (st["frame"], d, cum[-1], x, z, F.eltrain(s), st["msg"]))
                if d >= cum[-1] + 3000:
                    break
                time.sleep(0.1)
        finally:
            F.release(s)
    F.start(s, 3, early=early)
    st = F.U.status(s)
    s.record("station", detail="state %d done %#x msg %r" % (st["state"], st["done"], st["msg"]))
    if st["state"] == 1:                             # T3 lies inside T2's zone (3944 < 6634 D2): one pose does both
        _pose_t(F, s, 3, "car posed on the platform point T3 (2D, inside the station zone T2)")
        st = F.U.status(s); t3 = F.U.target(s, st, 3)
        s.record("at T3", detail="player D2 %d %d, T3 %d %d r %d, dist %.0f, done %#x, core f%d timer %d" % (
            st["px"], st["pz"], t3[3], t3[4], t3[5], math.hypot(st["px"] - t3[3], st["pz"] - t3[4]), st["done"], st["frame"], st["timer"]))
    return F.finish_check(s, "El path, station, platform")


FIN.update({1: m1, 3: m3, 5: m5, 7: m7, 9: m9})

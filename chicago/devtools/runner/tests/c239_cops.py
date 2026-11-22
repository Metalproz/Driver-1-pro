"""C239 (Infrastructure #91 10.11.): Driver 2's police rules in the Driver 2 cities (sight loss + search, roadblocks).

MODE=probe  (default): Take a Ride CITY, felony held at FEL, the player drives (DRIVE=1, heading WANT deg) or stands for
            WAIT s; every 0.5 s: CopsCanSeePlayer 0x80097704, player_position_known 0x8009770C, OutOfSightCount
            0x80097744, Driver 1's roadblock struct 0x80099120 (+0x28 status, +0x26 cars, +0x1E timer, +0x1A junction),
            records in state 9 (roadblock cars) / 4 (pursuit). Records only (no verdict beyond 'level ran').
MODE=sight: pursuit started by felony (FEL), then the felony is no longer held and the player hides (POSE=x,z,h D1 far
            from the cops, or DRIVE away); PASS = Driver 1's detection loses the player (player_position_known <= 0) and
            the C237 cop map's search target stays at the last seen point while unseen (plugin log 'C239 sight'), cops
            leave the pursuit afterwards.
MODE=rb:    felony held at FEL (> 1318 = Driver 2's FELONY_ROADBLOCK_MIN_VALUE), the player drives straight (WANT); PASS = a
            roadblock appears (records in state 9, plugin log 'C239 rb made') ahead on a Driver 2 road, and (RAM=1) the
            player rams it: a roadblock car wakes (state 9 -> 2 / 4 = Driver 1's FUN_80018550 on damage).
"""
import math, os, struct, time
from runner import session as _session

_E = os.environ
MODE = _E.get("MODE", "probe")
CITY = _E.get("CITY", "chicago")
WAIT = float(_E.get("WAIT", "60"))
FEL = int(_E.get("FEL", "0x1000"), 0)
DRIVE = _E.get("DRIVE", "1") == "1"
WANT = _E.get("WANT")
ENV = _session.probe_env()
SESSION = dict(day=_E.get("DAY", "var_m45_chi_day.lev"), night=_E.get("NIGHTLEV", "var_m45_chi_night.lev"), s4=True,
               dev_mode=True, env=ENV)
REC, FELW = 0x80098950, 0x80097708
SEEN, PPK, OOS, RB = 0x80097704, 0x8009770C, 0x80097744, 0x80099120


def s32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def fel(s, v):
    if s.word(FELW) & 0xFFFF != v:
        for k in range(2):
            s.d.cmd("write_ram", addr="0x%08X" % (FELW + k), val=(v >> (8 * k)) & 0xFF)


def state(s):
    raw = s.ram(REC, 0x50 * 22)
    recs = [(i, raw[i * 0x50 + 1], raw[i * 0x50 + 5]) for i in range(22)]
    rb = s.ram(RB, 0x40)
    return dict(seen=s32(s.word(SEEN)), ppk=s32(s.word(PPK)), oos=s32(s.word(OOS)), fel=s.word(FELW) & 0xFFFF,
                rb_status=rb[0x28], rb_cars=rb[0x26], rb_timer=struct.unpack_from("<h", rb, 0x1E)[0],
                rb_junc=struct.unpack_from("<h", rb, 0x1A)[0], rb_xz=struct.unpack_from("<i", rb, 0)[0:1] + struct.unpack_from("<i", rb, 8),
                st9=[i for i, st, _ in recs if st == 9], st4=[i for i, st, sl in recs if st == 4 and sl],
                used=s.word(0x80096FC4), sight=struct.unpack("<3H", s.ram(0x80097758, 6)))


def line(st, s):
    px, _, pz = s.pos()
    out = "seen %d ppk %d oos %d fel %d sight %s | rb st %d cars %d tmr %d j %d | st9 %s st4 %s used %d | p %d %d" % (
        st["seen"], st["ppk"], st["oos"], st["fel"], "/".join(map(str, st["sight"])), st["rb_status"], st["rb_cars"], st["rb_timer"], st["rb_junc"],
        st["st9"], st["st4"], st["used"], px, pz)
    for i in st["st9"][:4]:
        cx, _, cz, _, _ = s.car(i + 1)
        out += " | rb%d d%d" % (i, int(math.hypot(cx - px, cz - pz)))
    return out


def ram_at(s, recs):
    """RAM=1: the roadblock's cars (record + 1 = car) -> row centre and across-axis; the player is posed RAMD (default 3500)
    off the row on the road axis (the side the player came from), facing the centre, shots, then drives into it."""
    px, _, pz = s.pos()
    pts = [s.car(i + 1)[:3] for i in recs]
    cx = sum(p[0] for p in pts) / len(pts); cz = sum(p[2] for p in pts) / len(pts)
    ax, az = pts[-1][0] - pts[0][0], pts[-1][2] - pts[0][2]
    if len(pts) > 1:                                  # the two cars farthest apart = the row axis
        best = 0
        for a in pts:
            for b in pts:
                d = (a[0] - b[0]) ** 2 + (a[2] - b[2]) ** 2
                if d > best: best, ax, az = d, b[0] - a[0], b[2] - a[2]
    n = math.hypot(ax, az) or 1.0
    nx, nz = -az / n, ax / n                          # road axis
    if (px - cx) * nx + (pz - cz) * nz < 0: nx, nz = -nx, -nz
    d = float(_E.get("RAMD", "2500"))
    # aim at the row-0 car nearest the centre (a gap between two cars would let the player through)
    near = min(pts, key=lambda p: (p[0] - cx) ** 2 + (p[2] - cz) ** 2 + 4 * ((p[0] - cx) * nx + (p[2] - cz) * nz) ** 2)
    cx, cz = near[0], near[2]
    tx, tz = cx + nx * d, cz + nz * d
    head = math.atan2(cx - tx, cz - tz)
    s.record("roadblock", detail="cars %s centre (%d, %d) row axis (%.2f, %.2f), pose (%d, %d) heading %.0f deg" % (
        recs, cx, cz, ax / n, az / n, tx, tz, math.degrees(head)))
    s.pose(int(tx), int(tz), head)
    s.screenshot("roadblock_ahead")
    s.poke32(0x8009681C, 1)                          # invincible (a wreck's Game Over would stop the game clock)
    f0 = s.word(0x800970D8); dmg0 = [struct.unpack("<h", s.ram(0x8009B0A4 + 0x18C * (i + 1) + 0x17C, 2))[0] for i in recs]
    def hit(s_):                                     # stop once a roadblock car took damage (the contact)
        return any(struct.unpack("<h", s_.ram(0x8009B0A4 + 0x18C * (i + 1) + 0x17C, 2))[0] for i in recs)
    s.drive(float(_E.get("RAMS", "5")), want=head, on_tick=hit)
    s.release()
    s.screenshot("after_ram")
    dmg1 = [struct.unpack("<h", s.ram(0x8009B0A4 + 0x18C * (i + 1) + 0x17C, 2))[0] for i in recs]
    raw = s.ram(REC, 0x50 * 22)
    s.record("ram", detail="frames %d, roadblock car damage %s -> %s, states %s" % (
        s.word(0x800970D8) - f0, dmg0, dmg1, [raw[i * 0x50 + 1] for i in recs]))
    return [i for i in recs if raw[i * 0x50 + 1] in (2, 4)]   # #105: woke by the ram itself (the loop may end right after it)


def run_front(s):
    """MODE=front: C237's c237_cops check with CHI_C239_FRONT + exe c239f (private exe: CHI_C239F_EXE=1 + CHI_PATCHED_EXE):
    Take a Ride CITY (default vegas: its start is off Driver 1's roads), Nightmare chasers, the player waits WAIT s; every
    0.5 s the pursuers' distances and their FCL flags (0x80093950 + slot). PASS = >= MIN distinct pursuers within NEAR
    (C237's result: Vegas 9) and FCL flags written (valid bit) for pursuing slots."""
    near, mn = int(_E.get("NEAR", "3000")), int(_E.get("MIN", "2"))
    s.menu("take_a_ride/%s" % CITY); s.wait_world(what="start %s" % CITY); time.sleep(1)
    s.check_city(CITY, "level")
    s.poke32(0x800933C8, 1)
    f0 = s.word(0x800970D8); t0 = time.time(); reached = set(); flags = {}; blocked = 0; n = 0
    while s.word(0x800970D8) - f0 < WAIT * 30 and time.time() - t0 < WAIT * 12:
        s.poke32(0x800933C8, 1)
        px, _, pz = s.pos()
        raw = s.ram(REC, 0x50 * 22); fcl = s.ram(0x80093950, 25)
        line = []
        for i in range(22):
            st, sl = raw[i * 0x50 + 1], raw[i * 0x50 + 5]
            if st != 4 or not sl: continue
            cx, _, cz, _, _ = s.car(i + 1)
            d = int(math.hypot(cx - px, cz - pz)); f = fcl[sl] if sl < 25 else 0
            flags[sl] = f
            if f & 0x80 and (f & 3) != 3: blocked += 1
            if d < near: reached.add(i)
            line.append("r%d s%d d%d fcl %02x" % (i, sl, d, f))
        n += 1
        s.record("t", detail="%.1f %s" % ((s.word(0x800970D8) - f0) / 30.0, " | ".join(line) or "no pursuers"))
        if n % 20 == 10: s.screenshot("t%d" % n)
        time.sleep(0.5)
    s.screenshot("end")
    s.check("pursuers reach the player (>= MIN distinct within NEAR)", len(reached) >= mn, "%d distinct, NEAR %d" % (len(reached), near))
    s.check("FCL flags written for pursuers (valid bit)", any(v & 0x80 for v in flags.values()),
            "flags %s, %d blocked-side samples" % ({k: "%02x" % v for k, v in sorted(flags.items())}, blocked))


def run(s):
    if MODE == "front":
        return run_front(s)
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what="start %s" % CITY); time.sleep(1)
    s.check_city(CITY, "level")
    s.record("cop data", detail="roadblock trigger [0x800C4C90] %d, autoP %d autoS %d diff %d" % (
        s32(s.word(0x800C4C90)), s32(s.word(0x800C4C7C)), s32(s.word(0x800C4C80)), s32(s.word(0x80096870))))
    if _E.get("POSE0"):
        p = [float(v) for v in _E["POSE0"].split(",")]
        s.pose(int(p[0]), int(p[1]), p[2] if len(p) > 2 else 0.0)
    want = math.radians(float(WANT)) if WANT else None
    t0 = time.time(); seen9 = set(); woke = set(); lost = 0; pursuit = 0; last9 = set(); n = 0
    hide_at = float(_E.get("HIDE_AT", "20"))
    hidden = False
    rammed = False
    f0 = s.word(0x800970D8)
    while s.word(0x800970D8) - f0 < WAIT * 30 and time.time() - t0 < WAIT * 12:   # game time (the machine may be slow)
        el = (s.word(0x800970D8) - f0) / 30.0
        if MODE == "sight" and el > hide_at and not hidden:
            hidden = True
            if _E.get("POSE"):
                p = [float(v) for v in _E["POSE"].split(",")]
                s.release()
                s.pose(int(p[0]), int(p[1]), p[2] if len(p) > 2 else 0.0)
        if not (MODE == "sight" and hidden):
            fel(s, FEL)
        st = state(s)
        if st["st4"]: pursuit += 1
        if MODE == "sight" and hidden and st["ppk"] <= 0: lost += 1
        cur9 = set(st["st9"])
        seen9 |= cur9
        for i in last9 - cur9:
            raw = s.ram(REC + 0x50 * i, 2)
            if raw[1] in (2, 4): woke.add(i)
        last9 = cur9
        s.record("t", detail="%.1f %s" % (el, line(st, s)))
        n += 1
        if n % 20 == 5: s.screenshot("t%d" % n)
        if MODE == "rb" and _E.get("RAM") == "1" and cur9 and not rammed:
            rammed = True
            woke |= set(ram_at(s, sorted(cur9)))
            continue
        if DRIVE and not (MODE == "sight" and hidden):
            s.drive(2.5, want=want)                      # >= 2 s per call: drive()'s stuck / reverse rule needs 8 samples
        else:
            time.sleep(0.5)
    s.release()
    s.screenshot("end")
    s.record("summary", detail="pursuit samples %d, roadblock cars seen %s, woke %s, lost samples %d" % (pursuit, sorted(seen9), sorted(woke), lost))
    if MODE == "rb":
        s.check("roadblock appears", bool(seen9), "state-9 records %s" % sorted(seen9))
        if _E.get("RAM") == "1":
            s.check("a roadblock car wakes on contact", bool(woke), "woke %s" % sorted(woke))
    elif MODE == "sight":
        s.check("pursuit before hiding", pursuit > 0, "%d samples" % pursuit)
        s.check("cops lose the player (player_position_known <= 0)", lost > 0, "%d samples" % lost)
    else:
        s.check("level ran", n > 0, "%d samples" % n)

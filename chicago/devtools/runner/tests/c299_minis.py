"""C299 MINIS effects (Infrastructure #95 10.11., user: 'with MINIS the exhaust smoke is at the wrong spot, the brake / reverse /
indicator lights and the siren lights are wrongly placed / sized, the burnout smoke is far too big'). Take a Ride CITY (NIGHT=1
for the D2 cities' night level) with MINIS poked (MINIS=0: off), then: idle (exhaust), reverse (reverse lights), forward +
brake (brake lights), slow turn (indicator), burnout (cross + square: wheelspin smoke + tyre tracks), NM=1 + felony (cop siren
bars). Shots after each step; the smoke slots near the player (0x800B92A0, 80 x 0x50: x, y, z, start / end width, flags) are
recorded as y above the car's drawn origin and widths (exhaust 20 -> 100 / 200, burnout 100 -> 500 for the full car).
Package = PROBE's env when PROBE is set (gates: PROBE='d2 cities 45')."""
import os, time, struct

from runner import session as _session

_E = os.environ
_PENV = _session.probe_env(default_newest=False) if _E.get("PROBE") else {}
SESSION = dict(day=_E.get("DAY", "var_m45_chi_day.lev"), night=_E.get("NIGHTLEV", "var_m45_chi_night.lev"), s4=True,
               dev_mode=True, env=_PENV)
MINIS, P0 = 0x8009D8E0, 0x8009B0A4
SMOKE, NSLOT = 0x800B92A0, 80


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def smoke(s, tag):
    car = struct.unpack_from("<3i", s.ram(P0 + 0xC8, 12))       # world x, y (up), z
    oy = -car[1] + (120 if s.word(MINIS) else 0)                 # the drawn origin (GTE y down)
    blk = s.ram(SMOKE, NSLOT * 0x50)
    rows = []
    for k in range(NSLOT):
        b = blk[0x50 * k: 0x50 * (k + 1)]
        x, y, z = struct.unpack_from("<3i", b, 0)
        flags = struct.unpack_from("<I", b, 0x48)[0]
        sw, ew = struct.unpack_from("<2h", b, 0x38)
        life = b[0x44]
        if not flags or abs(x - car[0]) > 2500 or abs(z - car[2]) > 2500:
            continue
        rows.append((y - oy, sw, ew, life, flags & 0xFFFF))
    rows.sort()
    s.record("smoke " + tag, detail="%d near: dy / start / end / life / flags %s" % (len(rows), rows[:12]))
    return rows


def run(s):
    city = _E.get("CITY", "chicago")
    if _E.get("MINIS", "1") == "1":
        s.poke32(MINIS, 1)
    car = "/car=%s" % _E["CAR"] if _E.get("CAR") else ""         # CAR=n: car list entry n (police pack: R1 light bar)
    s.menu("take_a_ride/%s%s%s" % (city, "/night" if _E.get("NIGHT") == "1" and city in ("chicago", "havana", "vegas", "rio") else "", car))
    s.wait_world(what="start")
    time.sleep(2)
    s.record("minis", detail="MINIS %d" % s.word(MINIS))
    if _E.get("CAR"):                                         # the player's light bar (FUN_80046000(0), C157b): siren on
        s.press("r1", gap=0.6); time.sleep(1.0)
        for k in range(3):
            s.screenshot("siren%d" % k); time.sleep(0.4)
        s.press("r1", gap=0.6)
    smoke(s, "idle")
    s.screenshot("idle")
    s.hold("square"); time.sleep(1.2)                       # from standing: reverse
    s.screenshot("reverse")
    s.release(); time.sleep(0.5)
    s.hold("cross"); time.sleep(2.0)
    s.hold("square"); time.sleep(0.5)                        # braking
    s.screenshot("brake")
    s.release(); time.sleep(1.5)
    s.hold("cross", "left"); time.sleep(0.5); s.hold("left"); time.sleep(0.6)   # slow turn: indicator
    s.screenshot("indicator")
    s.release(); time.sleep(1.5)
    s.hold("square"); time.sleep(1.5); s.release(); time.sleep(1.0)   # stand still
    s.hold("cross", "square"); time.sleep(2.0)               # burnout (C149's recipe: cross + square, then a hard turn)
    smoke(s, "burnout")
    s.screenshot("burnout1")
    time.sleep(1.0)
    s.screenshot("burnout2")
    s.hold("cross", "left"); time.sleep(1.2)
    smoke(s, "turn")
    s.screenshot("skid")
    ws = []                                                    # tyre-track strips: width = |corner +4 - corner +0x10|
    for t in range(2):
        blk = s.ram(0x800A295C + 0xD00 * t, 64 * 0x34)
        for i in range(64):
            a = struct.unpack_from("<12i", blk, 0x34 * i + 4)
            if a[3] or a[5]:
                ws.append(round(((a[0] - a[3]) ** 2 + (a[2] - a[5]) ** 2) ** 0.5))
    s.record("track widths", detail="%d strips: %s" % (len(ws), sorted(set(ws))[:12]))
    s.release(); time.sleep(0.5)
    if _E.get("COPS", "1") == "1":
        s.poke32(0x800933C8, 1)                              # Nightmare: chasers
        s.poke32(0x80097708, 0x1000)                         # felony
        best = []
        for k in range(int(_E.get("COPSHOTS", "10"))):        # stand still: the chasers come to the player
            time.sleep(1.2)
            me = s.car(0)
            near = []
            for j in range(1, 25):
                if s.ram(0x80098950 + 0x50 * (j - 1) + 1, 1)[0] == 0:
                    continue
                c = s.car(j)
                d = ((c[0] - me[0]) ** 2 + (c[2] - me[2]) ** 2) ** 0.5
                near.append(int(d))
            p = s.screenshot("cops%d" % k)
            best.append((min(near) if near else 99999, k))
        s.record("cops", detail="nearest car per shot (dist, shot) %s" % sorted(best)[:5])
    s.check("alive", s.alive())

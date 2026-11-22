"""C252 MINIS (Infrastructure #64 08.11., user: 'scale the hitboxes, lights, etc. with the car, like C210'): Driver 1's MINIS
(0x8009D8E0) draws every car at 1/4 (FUN_8003A698: the body matrix >> 2, y + 120) and puts the physics corners at 1/4
(FUN_8001D3EC: the corner table 0x80086698 >> 2, so the corner shadow follows). This test pokes MINIS (MINIS=0: off) before
Take a Ride CITY (miami, chicago, ...), NIGHT=1 for the lights, and records every size word the C210 audit lists: player box
PBX / PBZ / PBS, CBXT rows, glow sizes LSZ, SKC row, shadow quad (corners + SHD), camera words, the physics corners; shots
behind the car (standing, after a short drive) and the corner quad size. DRIVE=secs (default 6)."""
import os, time, struct

_E = os.environ
SESSION = dict(day=_E.get("DAY44", "var_infra59_chi16_day.lev"), night=_E.get("NIGHT44", "var_infra59_chi16_night.lev"), s4=True)
MINIS = 0x8009D8E0
P0 = 0x8009B0A4


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def snap(s, tag):
    car = P0
    pts = [struct.unpack_from("<3i", s.ram(car + 0x88 + 0x10 * k, 12)) for k in range(4)]
    pos = struct.unpack_from("<3i", s.ram(car + 0x18, 12))
    xs = [p[0] for p in pts]; zs = [p[2] for p in pts]
    a = ((pts[0][0] + pts[1][0]) / 2 - sum(xs) / 4, (pts[0][2] + pts[1][2]) / 2 - sum(zs) / 4)
    b = ((pts[0][0] + pts[2][0]) / 2 - sum(xs) / 4, (pts[0][2] + pts[2][2]) / 2 - sum(zs) / 4)
    la, lb = (a[0] ** 2 + a[1] ** 2) ** 0.5, (b[0] ** 2 + b[1] ** 2) ** 0.5
    shd = [s16(s.word(0x80093480 + 4 * k) & 0xFFFF) for k in range(4)] + [s16(s.word(0x80093480 + 4 * k) >> 16) for k in range(4)]
    w = s.ram(0x80093380, 16)
    pbx = struct.unpack_from("<4i", w)
    cbxt = [struct.unpack_from("<4h", s.ram(0x80093770 + 8 * k, 8)) for k in range(6)]
    lsz = [s.word(0x80093750 + 4 * k) for k in range(2)]
    cam = (s16(s.word(0x8008A1E0) & 0xFFFF), s.word(0x80096A64), s.word(0x80096A84))
    s.record("sizes " + tag, detail="minis %d pos y %d corners half %.0f x %.0f (y %s) SHD %s | PDMG/PBX/PBZ/PBS %s | CBXT %s | LSZ %s | cam %s | WDY %d"
             % (s.word(MINIS), pos[1], la, lb, [p[1] for p in pts], shd, pbx, cbxt[:5], ["%08X" % v for v in lsz], cam,
                s16(s.word(0x80093748) & 0xFFFF)))


def run(s):
    city = _E.get("CITY", "miami")
    if _E.get("MINIS", "1") == "1":
        s.poke32(MINIS, 1)
    s.menu("take_a_ride/%s%s" % (city, "/night" if _E.get("NIGHT") == "1" and city in ("chicago", "havana", "vegas", "rio") else ""))
    s.wait_world(what="start")
    time.sleep(2)
    snap(s, "standing")
    s.screenshot("stand")
    s.drive(float(_E.get("DRIVE", "6")), s.car(0)[3])
    snap(s, "driving")
    s.screenshot("drive")
    s.hold("square"); time.sleep(1.5); s.release()        # brake: brake lights
    s.screenshot("brake")
    s.check("alive", s.alive())

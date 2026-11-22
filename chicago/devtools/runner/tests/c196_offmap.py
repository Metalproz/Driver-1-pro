"""C196 (Infrastructure #17 03.11.): off the map must not crash. Driver 1's ControlMap (0x80039D94) turns the player's
cell into a region index with no bounds check; off the map that index runs past the spool-info table and the area / region
spool loads garbage over the top of RAM (FAIL-FAST 0xB0, ra 0x80077AC8; #16's Miami Noclip run at z 594349, C135's flung
wreck). Take a Ride CITY with Noclip (NOCL=0 to drive without it), then:
  MODE=jump  (default) the player is held (plugin test pose) at points beyond the map edge DIR (n / s / e / w), STEPS =
             distances past the edge in units (default up to the 594k of the crash), HOLD s each;
  MODE=drive the player is posed EDGE_IN units inside the edge, released, and drives outward DRIVE s (CHEATS=spd2 for speed).
Every 0.25 s: the region index 0x8009732C must stay in 0..regions-1 (the fix clamps the cell to the map), the game alive,
no psx_crash.txt. Records the map size, region table and the spool-info bounding box (which regions hold data)."""
import math, os, struct, time

CITY = os.environ.get("CITY", "miami")
MODE = os.environ.get("MODE", "jump")
DIR = os.environ.get("DIR", "n")
NOCL = int(os.environ.get("NOCL", "1"))
HOLD = float(os.environ.get("HOLD", "3"))
DRIVE = float(os.environ.get("DRIVE", "40"))
EDGE_IN = int(os.environ.get("EDGE_IN", "20000"))
STEPS = [int(x) for x in os.environ.get("STEPS", "3000,45000,120000,300000,600000").split(",")]
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
NOCL_W = 0x800937D8
CHEATW = {"spd2": (0x800933CC, 1), "nm": (0x800933C8, 1), "pp": (0x800937F8, 16), "feather": (0x800933C4, 0x100),
          "lowg": (0x8009D8E8, 1), "inv": (0x8009681C, 1)}
REGION, OLDREG, AREA = 0x8009732C, 0x80097324, 0x800972C0
DIRS = {"n": (0, 1), "s": (0, -1), "e": (1, 0), "w": (-1, 0)}


def map_info(s):
    ca, cd, cs = s.word(0x80096A24), s.word(0x80096A28), s.word(0x80096A2C)
    nreg, rs, racr = s.word(0x80097304), s.word(0x8009733C), s.word(0x8009737C)
    offs = s.word(0x800972AC)
    tab = struct.unpack("<%dH" % (nreg + 8), s.ram(offs, 2 * (nreg + 8)))
    used = [r for r in range(nreg) if tab[r] != 0xFFFF]
    bx = (min(r % racr for r in used), max(r % racr for r in used)) if used else None
    bz = (min(r // racr for r in used), max(r // racr for r in used)) if used else None
    s.record("map", detail="cells %dx%d size %d, regions %d (%d across, size %d cells), data regions x %s z %s; "
             "past the table: %s" % (ca, cd, cs, nreg, racr, rs, bx, bz, " ".join("%04x" % v for v in tab[nreg:])))
    return dict(ca=ca, cd=cd, cs=cs, nreg=nreg, hx=ca // 2 * cs, hz=cd // 2 * cs)


def sample(s, m, bad, tag):
    reg = s.word(REGION)
    if reg >= m["nreg"]:           # unsigned: negatives too
        bad.append("%s region %d" % (tag, reg if reg < 0x80000000 else reg - (1 << 32)))
    return reg


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what="start"); time.sleep(1.0)
    m = map_info(s)
    for item in [x for x in os.environ.get("CHEATS", "").split(",") if x]:
        a, v = CHEATW[item]; s.poke32(a, s.word(a) | v)
    if NOCL:
        s.poke32(NOCL_W, 1)
    dx, dz = DIRS[DIR]
    x0, y0, z0, _, _ = s.car(0)
    edge = lambda d: ((m["hx"] + d) * dx if dx else x0, (m["hz"] + d) * dz if dz else z0)
    heading = math.atan2(dx, dz)
    bad, regs = [], set()
    if MODE == "jump":
        for d in STEPS:
            x, z = edge(d)
            s._write_pose(x, y0, z, heading)
            t = time.time()
            while time.time() - t < HOLD:
                regs.add(sample(s, m, bad, "pose +%d" % d))
                if s.p.poll() is not None:
                    break
                time.sleep(0.25)
            if s.p.poll() is not None:
                s.record("exited", ok=False, detail="game exited at pose +%d past the %s edge" % (d, DIR)); break
            p = s.pos()
            s.record("pose", detail="+%d past the %s edge: pos %d %d %d region %d area %d" %
                     (d, DIR, p[0], p[1], p[2], s.word(REGION), s.word(AREA)))
        s._release_pose()
    else:
        x, z = edge(-EDGE_IN)
        s._write_pose(x, y0, z, heading); time.sleep(1.0)
        s.wait_world(what="near the %s edge" % DIR)
        s._release_pose(); time.sleep(0.5)
        far = [0]

        def tick(_s):
            regs.add(sample(s, m, bad, "drive"))
            p = s.pos()
            far[0] = max(far[0], (p[0] - m["hx"] * dx) * dx if dx else (p[2] - m["hz"] * dz) * dz)
            return s.p.poll() is not None
        s.drive(DRIVE, heading, on_tick=tick)
        s.record("drive", detail="furthest past the %s edge: %d" % (DIR, far[0]))
    ok = s.p.poll() is None
    s.screenshot("offmap") if ok else None
    s.record("regions seen", detail=" ".join(str(r if r < 0x80000000 else r - (1 << 32)) for r in sorted(regs)[:40]))
    s.check("region index stays on the map", not bad, "; ".join(bad[:6]) or "all in 0..%d" % (m["nreg"] - 1))
    s.check("alive", ok and s.alive())

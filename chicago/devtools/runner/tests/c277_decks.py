"""C277 Miami overpass decks drivable (Infrastructure #88 10.11.): Pro Take a Ride Miami with the C277 package (CHI_C277_LEV +
deck table), runtime CHI_C277=1 and an exe with group c277 (generated, or CHI_PATCHED_EXE). Steps on the south freeway deck
(models 315, x -72960..77022 at z -131375..-127374, top 1500 up):
 (0) gate DECK 0x800939EC != 0 and level table entry 0 = the package's Pro Miami entry;
 (1) the car posed 1700 up on the deck stays on it (y > 1300);
 (2) drives along the deck (+x) DRIVE s and stays on it;
 (3) pushed sideways into the north parapet: stays inside the parapet line and on the deck;
 (4) drives west off the open end (x < -72960): falls to the street (y < 600), alive;
 (5) posed on the street under the deck: stays on the street; traffic cars whose x / z lie under the deck are sampled for
     SAMPLE s: none is lifted (y < 900).
Env: DRIVE (6), SAMPLE (12), SHOTS=0 (no screenshots), STEPS (default 0123456; C311 adds 7 / 8).
C311 (#100 10.11., user probe 46 snapshot 215747, site B): (7) on site B's deck drive along it across the street's KERB3 wall
line (x 69621..70209): passes (max x > 70400 while y > 1300); (8) street under site B into that wall: still stops (x < 69700)."""
import math, os, struct, time
from runner import session as _session

SESSION = dict(day="var_m45_chi_day.lev", night="var_m45_chi_night.lev", s4=True, env=_session.probe_env())
DRIVE = float(os.environ.get("DRIVE", "6"))
SAMPLE = float(os.environ.get("SAMPLE", "12"))
SHOTS = os.environ.get("SHOTS", "1") != "0"
STEPS = os.environ.get("STEPS", "0123456")
WAIT6 = float(os.environ.get("WAIT6", "40"))
DECK, LEVEL_LOC = 0x800939EC, 0x800BE0A4
CARS, CAR_SIZE = 0x8009B0A4, 0x18C
X0, X1, Z0, Z1, ZC = -72960, 77022, -131375, -127374, -129375


def cars(s):
    out = []
    for i in range(1, 20):
        raw = s.ram(CARS + i * CAR_SIZE, 0x24)
        x, y, z = struct.unpack_from("<3i", raw, 0x18)
        if (x, z) != (0, 0):
            out.append((i, x, y, z))
    return out


def pose(s, x, z, h, y, settle=1.5):
    """Hold the car along the line in 15000 hops 2500 up (each hop's regions / areas load the way driving loads them: a
    direct teleport left area 5 = the south freeway's models unloaded), then pose at (x, y, z) and release."""
    p = s.pos()
    n = int(max(abs(x - p[0]), abs(z - p[2])) // 15000)
    for j in range(1, n + 1):
        s._write_pose(p[0] + (x - p[0]) * j // (n + 1), 2500, p[2] + (z - p[2]) * j // (n + 1), h)
        time.sleep(1.0)
        s.wait_world(stable_s=1.5, what="hop %d/%d" % (j, n))
    s._write_pose(x, y, z, h)
    time.sleep(1.0); s.wait_world(what="pose %d %d" % (x, z))
    reg, areas, loaded = s.region_areas()
    s.record("pose", detail="%d %d y %d region %d areas %s loaded %d" % (x, z, y, reg, areas, loaded))
    time.sleep(settle)
    s._release_pose()
    s.poke32(0x8009B220, 0)                               # repair (DAMAGE)


def shot(s, name):
    if SHOTS:
        s.screenshot(name)


def run(s):
    s.menu("take_a_ride/miami" + ("/night" if os.environ.get("NIGHT") == "1" else "")); s.wait_world(what="miami")   # C311: NIGHT=1
    s.poke32(0x8009681C, 1)                               # invincibility: the falls must not wreck the car
    time.sleep(2)
    a = s.copy_dir / "mods" / "packages" / "driver.chicago" / "0.1.0" / "assets" / "c277_miami.bin"
    want0 = struct.unpack_from("<I", a.read_bytes(), 8)[0] if a.exists() else None
    s.check("(0) package has c277_miami.bin", want0 is not None)
    s.check("(0) level entry 0 = Pro Miami", s.word(LEVEL_LOC) == want0, "%08x vs %s" % (s.word(LEVEL_LOC), want0))
    s.check("(0) DECK gate set", s.word(DECK) != 0, "%08x" % s.word(DECK))

    if "1" in STEPS:
        # (1) on the deck
        pose(s, 20000, ZC, math.pi / 2, 1700)
        time.sleep(3)
        y1 = s.pos()[1]
        s.check("(1) posed car stays on the deck", y1 > 1300, "y %d" % y1)
        shot(s, "1_on_deck")

    if "2" in STEPS:
        # (2) along the deck (+x)
        ys = []
        p0 = s.pos()
        path = []
        # C377 (#110): stop 5000 before the east open end (a fast host ran the car off it into the sea -> Game Over -> every
        # later step dead)
        s.drive(DRIVE, want=math.pi / 2, on_tick=lambda q: (ys.append(q.pos()[1]), path.append(q.pos())) and False or path[-1][0] > X1 - 5000)
        p1 = s.pos()
        s.record("path", detail=" ".join("%d,%d,%d" % tuple(q) for q in path[::2]))
        s.check("(2) drives on the deck (stays up; a parapet may stop it)", p1[0] - p0[0] > 1500 and min(ys + [p1[1]]) > 1300,
                "dx %d, min y %d, end y %d" % (p1[0] - p0[0], min(ys + [p1[1]]), p1[1]))
        shot(s, "2_along")

    if "3" in STEPS:
        # (3) into a parapet: site C piece 12 (model 79 = in memory, its boxes always there; obj (-73992, 399467) yang 13: along
        # the deck = model x = world (c, -s), across = model z = world (s, c), inner parapet lines at model z = +-2000)
        ang = 13 * 2 * math.pi / 64
        c_, s_ = math.cos(ang), math.sin(ang)
        cx, cz, across = -73992, 399467, (s_, c_)
        pose(s, cx, cz, math.atan2(across[0], across[1]), 1700)
        time.sleep(2)
        lat, ys = [], []
        def tick(q):
            p = q.pos(); lat.append((p[0] - cx) * across[0] + (p[2] - cz) * across[1]); ys.append(p[1])
        s.drive(5, want=math.atan2(across[0], across[1]), on_tick=lambda q: tick(q) and False)
        tick(s)
        s.check("(3) parapet holds (site C)", max(lat) < 2000 + 150 and min(ys) > 1300,
                "max lateral %d (inner line 2000), min y %d" % (max(lat), min(ys)))
        shot(s, "3_parapet")

    if "4" in STEPS:
        # (4) off the west open end
        pose(s, X0 + 4000, ZC, -math.pi / 2, 1700)
        time.sleep(2)
        y_on = s.pos()[1]
        s.drive(DRIVE, want=-math.pi / 2)
        time.sleep(2)
        p = s.pos()
        s.check("(4) falls off the open end", y_on > 1300 and p[0] < X0 and p[1] < 600 and s.alive(),
                "on %d -> x %d y %d" % (y_on, p[0], p[1]))
        shot(s, "4_off_end")

    if "5" in STEPS:
        # (5) street under the deck + traffic
        pose(s, 20000, ZC, math.pi / 2, 150)
        time.sleep(3)
        y5 = s.pos()[1]
        s.check("(5) street under the deck: car stays on the street", y5 < 600, "y %d" % y5)
        shot(s, "5_under")
        t, under, top = time.time(), 0, -99999
        while time.time() - t < SAMPLE:
            for i, x, y, z in cars(s):
                if X0 <= x <= X1 and Z0 <= z <= Z1:
                    under += 1; top = max(top, y)
            time.sleep(0.25)
        s.record("traffic", detail="%d samples of traffic under the deck, max y %d" % (under, top))
        s.check("(5) traffic under the deck not lifted", under == 0 or top < 900, "%d samples, max y %d" % (under, top))

    if "6" in STEPS:
        # (6) #88 round 2: CreateCar's MapHeight query has no y (stack garbage): with the deck query a civilian could be created ON
        # a deck. The player waits on the south freeway deck WAIT6 s (spawns happen around the player); count traffic cars whose
        # x / z lie on the deck strip and whose y is at deck height (> 1000 up).
        pose(s, 0, ZC, math.pi / 2, 1700)
        t, ups, seen = time.time(), 0, set()
        while time.time() - t < WAIT6:
            for i, x, y, z in cars(s):
                if X0 <= x <= X1 and Z0 - 300 <= z <= Z1 + 300 and y > 1000:
                    ups += 1; seen.add(i)
            time.sleep(0.25)
        s.record("deck_traffic", detail="%d samples of traffic at deck height on the strip, cars %s" % (ups, sorted(seen)))
        shot(s, "6_deck_wait")
        s.check("(6) no traffic created on the deck", ups == 0, "%d samples, cars %s" % (ups, sorted(seen)))


    if "7" in STEPS:
        # (7) C311: site B deck, along +x +z (quads 84 -> 82, heading ~62 deg), across the KERB3 wall line under it
        hd = math.atan2(2230, 1178)
        pose(s, 67043, 254942, hd, 1700)
        time.sleep(2)
        xs = []
        def tick7(q):
            p = q.pos()
            if p[1] > 1300:
                xs.append(p[0])
        s.drive(DRIVE, want=hd, on_tick=lambda q: tick7(q) and False)
        tick7(s)
        shot(s, "7_siteB_deck")
        s.check("(7) site B deck: passes the street's wall line (C311)", bool(xs) and max(xs) > 70400,
                "max x on the deck %s (wall 69621..70209)" % (max(xs) if xs else None))

    if "8" in STEPS:
        # (8) C311: street under site B into the same KERB3 wall: unchanged (still stops the car)
        pose(s, 68400, 255000, math.pi / 2, 150)
        time.sleep(2)
        mx = [-10 ** 9, -10 ** 9]
        def tick8(q):
            p = q.pos(); mx[0] = max(mx[0], p[0]); mx[1] = max(mx[1], p[1])
        s.drive(4, want=math.pi / 2, on_tick=lambda q: tick8(q) and False)
        tick8(s)
        shot(s, "8_siteB_street")
        s.check("(8) street under site B: the kerb wall still stops the car", mx[0] < 69700 and mx[1] < 600,
                "max x %d (wall face 69621), max y %d" % tuple(mx))

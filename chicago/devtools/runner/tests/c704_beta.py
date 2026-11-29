"""C704 DRIVER 1 BETA CARS (Infrastructure #253, 27.11.): Take a Ride CITY (default miami), car list entry CAR (index row + 1 of a
beta row, game 1 city 7; package built with CHI_C704=1). EXPECT=present (default): the pick loads the pack as the player's car
(resident 0 = the pack's vertex / polygon counts), 4 views at rest (chase = rear + roof, L2 = left, R2 = right, L2+R2 = front),
a short straight drive, then full throttle until a hit (car damage word +0x17C rises), 4 views of the damaged car.
EXPECT=missing: the row is greyed ('<car>: <disc> missing!'), cross starts nothing, no pack loaded. MENU=1: screenshots of the
groups screen and the beta group only (no pick)."""
import glob, math, os, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from runner.session import CARS, CAR_SIZE

CITY = os.environ.get("CITY", "miami")
CAR = int(os.environ.get("CAR", "0"))
EXPECT = os.environ.get("EXPECT", "present")


def views(s, tag):
    s.screenshot("%s_rear" % tag)
    for name, btns in (("left", ("l2",)), ("right", ("r2",)), ("front", ("l2", "r2"))):
        s.hold(*btns); time.sleep(0.9); s.screenshot("%s_%s" % (tag, name)); s.release(); time.sleep(0.5)


def row_of(s, car):
    idx = glob.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / "cars" / "index.bin"))[0]
    b = open(idx, "rb").read()
    row = b[8 + 84 * (car - 1): 8 + 84 * car]
    return os.path.dirname(idx), row[:32].split(b"\0")[0].decode(), row[32:80].split(b"\0")[0].decode(), row[80:84]


def run(s):
    from c166_pack_sweep import chunks
    if os.environ.get("MENU") == "1":              # the groups screen, then every group's first page (cursor walk down)
        def walk(car, city=None):
            time.sleep(1.5)
            s.screenshot("groups")
            s.record("groups", detail="%s" % [(g, c, len(l)) for g, c, l in s.car_groups(city)])
            for k in range(int(os.environ.get("GROUPS", "12"))):
                s.record("group cursor", detail="%d" % s.word(0x801D2DC0))
                if k == int(os.environ.get("OPEN", "-1")):
                    s.fe_press("cross", gap=1.0); s.screenshot("group_%d" % k)
                    raise RuntimeError("menu walk done")
                s.fe_press("down", gap=0.5)
        s._car_pick = walk
        try:
            s.menu("take_a_ride/%s" % CITY)
        except RuntimeError as e:
            s.record("stop", detail=str(e))
        return
    global CAR
    if os.environ.get("STEM"):                     # entry by pack stem (index row + 1)
        idx = glob.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / "cars" / "index.bin"))[0]
        b = open(idx, "rb").read()
        CAR = next(i + 1 for i in range(struct.unpack_from("<I", b, 4)[0])
                   if b[8 + 84 * i: 8 + 84 * i + 32].split(b"\0")[0].decode() == os.environ["STEM"] + ".cpk")
    d, f, nm, (game, city, model, flags) = row_of(s, CAR)
    present = os.path.isfile(os.path.join(d, f))
    s.record("row", detail="%s '%s' game %d city %d model %d flags %02X file %s" % (f, nm, game, city, model, flags,
                                                                                    "present" if present else "absent"))
    s.check("beta row (game 1 city 7, flags 0x40)", game == 1 and city == 7 and flags & 0x40, "%d %d %02X" % (game, city, flags))
    s.check("pack file as expected", present == (EXPECT == "present"), "present %s" % present)
    if EXPECT != "present":
        try:
            s.menu("take_a_ride/%s/car=%d" % (CITY, CAR))
            s.check("cross on the greyed row does not start a level", False, "a level started")
        except Exception as e:
            s.record("menu stayed", detail=str(e)[:120])
        s.screenshot("greyed_row")
        s.check("still in the menu", s.word(0x801CDE5C) == 6, "screen %d" % s.word(0x801CDE5C))
        return
    s.menu("take_a_ride/%s/car=%d" % (CITY, CAR)); s.wait_world(what="beta car"); time.sleep(2.0)
    m = chunks(open(os.path.join(d, f), "rb").read())["MCLN"]
    nv, npl = struct.unpack_from("<HH", m, 4 + 0xC)
    c0 = s.word(0x800A1AB0)
    rv, rp = struct.unpack_from("<HH", s.ram(c0, 0x10), 0xC) if c0 else (-1, -1)
    s.check("beta pack is the player's car", (rv, rp) == (nv, npl), "%08X %d/%d vs %d/%d" % (c0, rv, rp, nv, npl))
    raw = s.ram(CARS, CAR_SIZE)
    s.record("rest", detail="y %d susp %s" % (struct.unpack_from("<i", raw, 0x1C)[0], [raw[0x78 + 4 * k] for k in range(4)]))
    views(s, "rest")
    if os.environ.get("POSE"):                     # A/B: the same spot and heading for every car ("x,z,deg"), views, stop
        x, z, dg = (float(v) for v in os.environ["POSE"].split(","))
        s.pose(int(x), int(z), math.radians(dg))
        time.sleep(2.0)
        views(s, "pose")
        s.check("alive", s.alive())
        return
    p0 = s.pos()
    s.drive(3.0)
    p1 = s.pos()
    s.check("drives (moved > 2000 in 3 s)", abs(p1[0] - p0[0]) + abs(p1[2] - p0[2]) > 2000, "%s -> %s" % (p0, p1))
    s.screenshot("driving")
    dmg0 = struct.unpack_from("<i", s.ram(CARS, CAR_SIZE), 0x17C)[0]
    t = time.time()
    hit = False
    while time.time() - t < 25 and not hit:
        s.hold("cross"); time.sleep(0.5)
        hit = struct.unpack_from("<i", s.ram(CARS, CAR_SIZE), 0x17C)[0] > dmg0 + 1500
    s.release(); time.sleep(2.5)
    dmg1 = struct.unpack_from("<i", s.ram(CARS, CAR_SIZE), 0x17C)[0]
    c = s.car(0)
    s.record("crash", detail="damage %d -> %d at %s heading %.1f deg" % (dmg0, dmg1, s.pos(), math.degrees(c[3])))
    s.check("crashed (damage rose)", dmg1 > dmg0, "%d -> %d" % (dmg0, dmg1))
    views(s, "crash")
    s.check("alive", s.alive())

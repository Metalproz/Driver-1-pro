"""C289 (Infrastructure #84 09.11., user probe 45 snapshot Chicago 171111: 'the fire truck touches cones without knocking them
over; use each car's real size'). Cones per car class: Chicago's row of CONE1_TASTIC (C249's spot: the level STARTS beside it,
the car is posed west of it heading east and drives through it at full throttle). CARS = comma list of car-select entries by
Driver 2 Chicago model ('own' = the city's own car, 'm8' = the pack of D2 model 8 (fire engine), 'm10' bus, 'm9', 'm12', 'm0'..);
CAR = one of them per session (run the test once per car: the level starts beside the cones). Per car: the smashed-object ring (0x800B7F3C, 8 x 0x18: active cell object)
and Driver 1's smash counter 0x8009745C before / after, the car's C232 rest height YH[0] (0x80993980) and its scenery box
(PBS / PBZ), screenshots while passing. Checks: every car class smashes at least MIN (default 3) cones. Env: CARS, MIN, SECS,
LANES (lateral offsets list, default 0)."""
import os, struct, time
from runner import session as _session

ENV = _session.probe_env()
CITY = os.environ.get("CITY", "chicago")             # 'la' = LA by day (the user's snapshot 171111: fire engine twin x 1.11)
SESSION = dict(day="var_m45_chi_day.lev", night="var_m45_chi_night.lev", s4=True, env=ENV)
if CITY == "chicago":
    SESSION["start"] = (-23500, -227869)
CARS = [os.environ.get("CAR", "m8")]
MIN = int(os.environ.get("MIN", "3"))
SECS = float(os.environ.get("SECS", "3"))
SPOT = tuple(float(v) for v in os.environ.get("SPOT", "127300,-387886,1.5708" if CITY == "chicago" else "331140,-261880,-1.6174").split(","))
LANES = [int(v) for v in os.environ.get("LANES", "0").split(",")]


def entry_of(s, tag):
    """car-select entry (index row + 1) of Chicago's pack with Driver 2 model N ('mN'), 0 = own car"""
    if tag == "own":
        return 0
    import glob
    idx = glob.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / "cars" / "index.bin"))
    b = open(idx[0], "rb").read()
    n = struct.unpack_from("<I", b, 4)[0]
    for i in range(n):
        game, cty, model, flags = b[8 + 84 * i + 80: 8 + 84 * i + 84]
        if game == 2 and cty == 0 and model == int(tag[1:]):
            return i + 1
    return None


def ring(s):
    out = []
    for k in range(8):
        ob = s.word(0x800B7F3C + 0x18 * k)
        if ob:
            out.append((k, ob))
    return out


def drive_through(s, tag, lane):
    s.pose(int(SPOT[0]), int(SPOT[1] + lane), SPOT[2])
    time.sleep(0.5)
    h0 = s.word(0x8009745C); seen = set()
    m = 0xFFFF & ~(1 << 14)
    t0 = time.time(); n = 0
    while time.time() - t0 < SECS:
        s.d.cmd("set_input", buttons="0x%04X" % m)
        r = ring(s)
        seen |= {ob for _k, ob in r}
        if r and n < 4:
            s.screenshot("%s_l%d_fly%d" % (tag, lane, n)); n += 1
        time.sleep(0.05)
    s.release(); time.sleep(0.8)
    x, y, z, h, d = s.car(0)
    s.record("after drive", detail="%s lane %d: car at (%d, %d, %d), damage %d" % (tag, lane, x, y, z, d))
    h1 = s.word(0x8009745C)
    return len(seen), (h1 - h0) & 0xFFFFFFFF


def run(s):
    res = {}
    for tag in CARS:
        e = entry_of(s, tag)
        if e is None:
            s.record("car", ok=False, detail="%s: no pack row" % tag); continue
        s.menu("take_a_ride/%s/car=%d" % (CITY, e))
        s.wait_world(what="start %s %s" % (CITY, tag)); time.sleep(1)
        yh = struct.unpack("<h", s.ram(0x80093980, 2))[0]
        pbs = s.word(0x8009338C) & 0xFFFF; pbz = s.word(0x80093388)
        tot = 0
        for lane in LANES:
            k, h = drive_through(s, tag, lane)
            s.record("pass", detail="%s (entry %d) lane %d: %d objects smashed, counter +%d, YH0 %d, scenery box %d x %d"
                     % (tag, e, lane, k, h, yh, pbs, pbz))
            tot += k
        res[tag] = tot
        s.screenshot("%s_after" % tag)
    s.record("summary", detail=str(res))
    for tag, k in res.items():
        s.check("%s smashes cones (>= %d)" % (tag, MIN), k >= MIN, str(k))
    s.check("alive", s.alive())

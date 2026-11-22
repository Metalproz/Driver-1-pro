"""C595 (Infrastructure #199 21.11., user probe 56 F4: 'a car Tanner got out of loses wall / object collision, car-car still
works'). Take a Ride CITY (default chicago; miami = a Driver 1 city): drive straight on until the car stops at a wall /
object (its own scenery test), get out (UP + TRIANGLE like c204_getin), then shove the empty car SHOVES times into that wall
(linear velocity +0x40 / +0x48 = SHOVE along the last driving direction, every 12 frames) and track how far it gets past
the exit spot along that direction. Driver 1's scenery test pushes it back (CHI_C595=1); without it the car slides into
the building (C595 off). MODE=taken: first get into the nearest standing civilian car (c204_getin goto_door), drive THAT one
into a wall and shove it (a left taken car = records 0..21). Check: max penetration < LIMIT (default 120) and the car's
record +2 == 1 after the exit (CHI_C595=1). Package = PROBE / newest probes.json env + run_env (session.probe_env)."""
import importlib.util, math, os, struct, time
from pathlib import Path
from runner import session as _session

os.environ.setdefault("CHI_C204_LOG", "1")
os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_TAKE", "1")
if os.environ.get("MODE") == "taken":
    os.environ.setdefault("CHI_C204_TEST_BRING", "1")   # test aid: TRIANGLE on foot sets the nearest traffic car down, parked
SHOVEF = os.environ.get("C595_SHOVEF", r"D:/recomps/Apps/Driver-DriverRecompiled/devtest/infra199/c595_shove.txt")
os.environ.setdefault("CHI_C595_SHOVE", SHOVEF)
VIEWF = r"D:/recomps/Apps/Driver-DriverRecompiled/devtest/infra199/c347_cmd.txt"
os.environ.setdefault("CHI_C347_TEST", VIEWF)      # C347 test aid 'tanner x z dir': Tanner set down to look at the car     # plugin test aid: atomic velocity writes for N frames
ENV = _session.probe_env()
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "chicago")
MODE = os.environ.get("MODE", "own")
SHOVES = int(os.environ.get("SHOVES", "8"))
SHOVE = int(os.environ.get("SHOVE", "300000"))
LIMIT = int(os.environ.get("LIMIT", "120"))
TURN = float(os.environ.get("TURN", "90"))          # drive off at start heading + TURN degrees (a street side = buildings)
_spec = importlib.util.spec_from_file_location("c204_getin_mod", Path(__file__).with_name("c204_getin.py"))
gi = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(gi)
CAR0, CSZ, REC = 0x8009B0A4, 0x18C, 0x80098950


def poke(s, a, v):
    for k, b in enumerate(struct.pack("<i", int(v))):
        s.d.cmd("write_ram", addr="0x%08X" % (a + k), val=b)


def to_wall(s, label, secs=30.0):
    """throttle straight on (start heading held by steering) until the car stalls after moving; returns the unit
    direction of the last motion"""
    h = s.car(0)[3] + math.radians(TURN); t = time.time(); last = s.pos(); moved = 0.0; stall = 0; d = (0.0, 0.0)
    while time.time() - t < secs:
        p = s.pos(); mx, mz = p[0] - last[0], p[2] - last[2]; spd = math.hypot(mx, mz); last = p
        moved += spd
        if spd > 40:
            d = (mx / spd, mz / spd)
        stall = stall + 1 if (spd < 15 and moved > 300) else 0
        if stall >= 3:
            break
        m = 0xFFFF & ~(1 << _session.BTN["cross"])
        if spd > 10:
            err = (math.atan2(mx, mz) - h + math.pi) % (2 * math.pi) - math.pi
            if abs(err) > math.radians(6):
                m &= ~(1 << _session.BTN["left" if err > 0 else "right"])
        s.d.cmd("set_input", buttons="0x%04X" % m)
        time.sleep(0.25)
    s.release()
    s.record("drove to a wall (%s)" % label, detail="moved %d, stalled %d, dir %.2f %.2f at %s" % (moved, stall, d[0], d[1], s.pos()))
    s.check("car stopped at a wall (%s)" % label, stall >= 3, "moved %d" % moved)
    return d


def shove(s, k, d, label):
    c0 = gi.car(s, k); a = CAR0 + k * CSZ; worst = -1e9; trace = []
    s.screenshot("shove_0")
    rec = (k - 1) if k != 24 else 23
    detail = []
    for i in range(SHOVES):
        open(SHOVEF + ".t", "w").write("%d %d %d 6" % (k, int(d[0] * SHOVE), int(d[1] * SHOVE)))
        os.replace(SHOVEF + ".t", SHOVEF)               # (byte pokes were not atomic: 4000-unit jumps on a sign change)
        for _ in range(4):
            gi.frames(s, 3)
            c = gi.car(s, k)
            pen = (c["x"] - c0["x"]) * d[0] + (c["z"] - c0["z"]) * d[1]
            worst = max(worst, pen)
        trace.append(int(pen))
        r3 = s.ram(REC + rec * 0x50, 3)
        detail.append("%d:(%d,%d,%d) st%d id%d +2=%d" % (i, c["x"], c["y"], c["z"], r3[1], r3[0], r3[2]))
        if os.environ.get("SHOTS") == "all" or i in (SHOVES // 2, SHOVES - 1):
            s.screenshot("shove_%d" % (i + 1))
    s.record("shove detail", detail=" | ".join(detail))
    if os.environ.get("VIEW", "1") == "1":            # Tanner 1700 back along the push line, looking at the car: 3 frames
        c = gi.car(s, k)
        tx, tz = int(c["x"] - d[0] * 1700 - d[1] * 400), int(c["z"] - d[1] * 1700 + d[0] * 400)
        dirv = int(round(math.atan2(d[0], d[1]) * 4096 / (2 * math.pi))) & 4095
        open(VIEWF + ".t", "w").write("tanner %d %d %d" % (tx, tz, dirv)); os.replace(VIEWF + ".t", VIEWF)
        time.sleep(1.5)
        for n in range(3):
            if n == 1:                                 # one more push while watched
                open(SHOVEF + ".t", "w").write("%d %d %d 20" % (k, int(d[0] * SHOVE), int(d[1] * SHOVE))); os.replace(SHOVEF + ".t", SHOVEF)
            s.screenshot("view_%d" % n); time.sleep(0.4)
        c2 = gi.car(s, k)
        s.record("view", detail="car %d at %s after the watched push (moved %d)" % (k, (c2["x"], c2["z"]), math.hypot(c2["x"] - c["x"], c2["z"] - c["z"])))
    p2 = s.ram(REC + rec * 0x50, 3)
    s.record("shoves (%s)" % label, detail="car %d along-wall offsets %s, max %d; record %d state %d +2 %d" %
             (k, trace, worst, rec, p2[1], p2[2]))
    if os.environ.get("SIDE"):                         # pushed on: the car must come to rest at the building line
        tail = trace[-8:]
        s.check("left car %d stopped at the building line (last 8 shoves moved %d < 60)" % (k, max(tail) - min(tail)),
                max(tail) - min(tail) < 60, str(trace))
    else:
        s.check("left car %d stays out of the wall (%s): max %d < %d" % (k, label, worst, LIMIT), worst < LIMIT, str(trace))
    if os.environ.get("CHI_C595") == "1":
        s.check("record %d +2 == 1 (scenery test on)" % rec, p2[2] == 1, str(list(p2)))


def run(s):
    d2 = CITY in ("chicago", "havana", "vegas", "rio")
    s.menu("take_a_ride/%s" % CITY); s.wait_world(what=CITY); time.sleep(2)
    if MODE == "taken":
        gi.get_out(s, "own car"); gi.frames(s, 30)
        s.hold("cross"); gi.frames(s, 40); s.release(); gi.frames(s, 10)
        gi.tap(s, "triangle", n=3, after=60)
        for _ in range(3):
            if not gi.foot(s):
                break
            gi.tap(s, "triangle", n=3, after=60)
        s.check("in the taken car", not gi.foot(s), str(gi.car(s, 0)))
        if os.environ.get("SIDE"):                     # no drive: the car is shoved sideways into the street's building line
            d = None
        else:
            d = to_wall(s, "taken car")
        if os.environ.get("CONTROL") == "1":           # the same shoves on the DRIVEN car first (car 0: Driver 1's player scenery test)
            p0 = gi.car(s, 0); ctr = []
            for i in range(SHOVES):
                poke(s, CAR0 + 0x40, d[0] * SHOVE); poke(s, CAR0 + 0x48, d[1] * SHOVE)
                gi.frames(s, 12); c = gi.car(s, 0)
                ctr.append(int((c["x"] - p0["x"]) * d[0] + (c["z"] - p0["z"]) * d[1]))
            s.record("control: driven car 0 shoved", detail="offsets %s (%s -> %s)" % (ctr, (p0["x"], p0["z"]), (c["x"], c["z"])))
            s.screenshot("control_end")
            d = to_wall(s, "taken car (again)")
        if os.environ.get("BACKOFF"):                   # back off the wall (the exit needs a free door side), shove it back in
            s.hold("square"); time.sleep(float(os.environ["BACKOFF"])); s.release(); gi.stop(s)
        gi.get_out(s, "taken car"); gi.frames(s, 20)
        # the left taken car: the record nearest to the exit spot in state 1 with no road
        me = gi.car(s, 0); best = None
        raw = s.ram(REC, 22 * 0x50)
        for r in range(22):
            if raw[r * 0x50 + 1] != 1 or struct.unpack_from("<I", raw, r * 0x50 + 0x28)[0] != 0xFFFFFFFF:
                continue
            c = gi.car(s, r + 1); dd = math.hypot(c["x"] - me["x"], c["z"] - me["z"])
            if best is None or dd < best[0]:
                best = (dd, r + 1)
        s.check("left taken car found", best is not None and best[0] < 1500, str(best))
        if best:
            if d is None:
                s.hold("down"); gi.frames(s, 25); s.release(); gi.frames(s, 15)   # Tanner steps back: out of the car's path, camera on it
                h = gi.car(s, best[1])["h"] * 2 * math.pi / 4096
                sg = 1 if os.environ.get("SIDE") == "right" else -1
                d = (sg * math.cos(h), -sg * math.sin(h))
            shove(s, best[1], d, "taken car %d" % best[1])
        return
    d = to_wall(s, "own car")
    if os.environ.get("BACKOFF"):
        s.hold("square"); time.sleep(float(os.environ["BACKOFF"])); s.release(); gi.stop(s)
    gi.get_out(s, "own car"); gi.frames(s, 20)
    shove(s, 24, d, "own car (car 24)")

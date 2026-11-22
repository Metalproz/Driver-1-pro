"""C606 debris (Infrastructure #199 22.11., user probe 56 snaps 21-23: huge blue shards on a cop hit). Take a Ride CITY (default
havana, a city with Driver 2 PARKED cars) NIGHT=0|1: wait for a Driver 2 parked car (C284 stand log 'ctrl 5'), set it DIST
(default 2200) ahead of the player's car across the lane (C507 test aid CHI_C507_TEST), then full throttle into it: SHOTS
screenshots every GAP game frames from the impact (car 0 speed drop) = the car-car debris burst (Driver 1 GlobalTimeStep ->
Setup_Debris 3 / 6 / 2 shards). Records the debris shape table entry 0 (0x8008A75C -> shape 0, rotation 0: Driver 1 (-30, 30, 0),
C606D x 0.66) and the colour table 0x8008A770 entries 0..6."""
import glob, math, os, re, struct, time
from runner import session as _session

TESTF = os.environ.get("C507_TESTF", r"D:/recomps/Apps/Driver-DriverRecompiled/devtest/infra199/c507test.txt")
os.environ.setdefault("CHI_C507_TEST", TESTF)
os.environ.setdefault("CHI_C284_LOG", "1")
ENV = _session.probe_env()
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "havana")
NIGHT = os.environ.get("NIGHT", "0") == "1"
DIST = int(os.environ.get("DIST", "2200"))
SHOTS = int(os.environ.get("SHOTS", "8"))
GAP = int(os.environ.get("GAP", "2"))
FC, CAR0 = 0x800970D8, 0x8009B0A4


def log_text(s):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    return open(logs[-1] if logs else str(s.copy_dir / "run.log"), encoding="utf-8", errors="replace").read()


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 10:
        time.sleep(0.003)


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY); time.sleep(2)
    s.wait_for(lambda: " ctrl 5 " in log_text(s)[-300000:], 120, "a parked Driver 2 car", fail=False)
    x, y, z, h, _ = s.car(0)
    tx, tz = int(x + DIST * math.sin(h)), int(z + DIST * math.cos(h))
    dirv = (int(round(h * 4096 / (2 * math.pi))) + 1024) & 4095          # across the lane: a broadside target
    n1 = len(log_text(s))
    open(TESTF + ".t", "w").write("%d %d %d 400" % (tx, tz, dirv)); os.replace(TESTF + ".t", TESTF)
    t0 = time.time(); got = None
    while time.time() - t0 < 20 and not got:
        time.sleep(0.3)
        m = re.findall(r"C507 test: parked car (\d+) set", log_text(s)[n1:])
        got = int(m[-1]) if m else None
    s.check("a parked car set ahead", got is not None, str(got))
    t0 = s.ram(0x8008A75C, 4); tab = struct.unpack("<I", t0)[0]
    tab = 0x80000000 | (tab & 0x1FFFFF)
    shape0 = struct.unpack("<3b", s.ram(tab, 3))
    cols = [s.ram(0x8008A770 + 4 * i, 3).hex() for i in range(7)]
    s.record("debris tables", detail="shape 0 rot 0 %s | colours %s" % (shape0, cols))
    s.hold("cross"); last = None; t1 = time.time(); hit = False
    while time.time() - t1 < 6:
        p = s.pos()
        if last is not None:
            v = math.hypot(p[0] - last[0], p[2] - last[2])
            if v < 8 and time.time() - t1 > 1.0:
                hit = True; break
        last = p; frames(s, 2)
    for k in range(SHOTS):
        s.screenshot("hit_%d" % k); frames(s, GAP)
    s.release()
    open(TESTF + ".t", "w").write("release"); os.replace(TESTF + ".t", TESTF)
    s.check("hit the parked car", hit, str(s.pos()))

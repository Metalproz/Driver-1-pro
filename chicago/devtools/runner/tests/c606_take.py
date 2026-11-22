"""C606 (Infrastructure #199 21.11., user probe 56 F18: 'car lights don't fit the car'). Take a Ride CITY (default havana: the
own car is the small Mini, so a taken bigger car shows the mismatch), NIGHT=1 for night: get out, get into the nearest
standing civilian car (c204_getin), then hold the brake (SQUARE) while standing -> brake + reverse glows; FRAMES screenshots
(default 3) 'brake_N'; then a short burnout (CROSS + SQUARE) -> 'burn_N' (tyre smoke / tracks). Records the taken model, its
cosmetics row (0x800A0E20 + 100 m) brake point vs row 0's, and the k_take words (CHI_C606: 0x800438B4 / 0x80043AE4 /
0x80043D54 = 0x1000000x) and SKC 0x800937A4. Check: with CHI_C606=1 the three words are taken and SKC = row m."""
import importlib.util, os, struct, time
from pathlib import Path
from runner import session as _session

os.environ.setdefault("CHI_C204_LOG", "1")
os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_TAKE", "1")
os.environ.setdefault("CHI_C204_TEST_BRING", "1")      # test aid: TRIANGLE on foot sets the nearest traffic car down, parked
ENV = _session.probe_env()
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "havana")
NIGHT = os.environ.get("NIGHT", "1") == "1"
FRAMES = int(os.environ.get("FRAMES", "3"))
_spec = importlib.util.spec_from_file_location("c204_getin_mod", Path(__file__).with_name("c204_getin.py"))
gi = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(gi)
WORDS = (0x800438B4, 0x80043AE4, 0x80043D54)


def row(s, m):
    v = struct.unpack("<50h", s.ram(0x800A0E20 + 100 * m, 100))
    return dict(brake=v[12:15], rev=v[16:19], wheel0=v[32:35])


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY); time.sleep(2)
    gi.get_out(s, "own car")
    s.hold("cross"); gi.frames(s, 30); s.release(); gi.frames(s, 10)
    gi.tap(s, "triangle", n=3, after=60)
    for _ in range(3):
        if not gi.foot(s):
            break
        gi.tap(s, "triangle", n=3, after=60)
    s.check("in the taken car", not gi.foot(s), str(gi.car(s, 0)))
    gi.frames(s, 60)
    m = s.ram(0x8009B0A4 + 2, 1)[0]
    words = [s.word(a) for a in WORDS]
    skc = s.word(0x800937A4)
    s.record("taken model %d" % m, detail="row %d %s | row 0 %s | words %s | SKC %08x" %
             (m, row(s, m), row(s, 0), ["%08x" % w for w in words], skc))
    if os.environ.get("CHI_C606") == "1":
        s.check("C606 light words take the model's row", all((w >> 16) == 0x1000 for w in words), str(["%08x" % w for w in words]))
        s.check("C606 tyre-track row = row %d" % m, skc == 0x800A0E20 + 100 * m, "%08x" % skc)
    s.hold("square"); gi.frames(s, 20)
    for i in range(FRAMES):
        s.screenshot("brake_%d" % i); gi.frames(s, 4)
    s.release(); gi.frames(s, 20)
    s.hold("cross", "square"); gi.frames(s, 45)
    for i in range(FRAMES):
        s.screenshot("burn_%d" % i); gi.frames(s, 6)
    s.release()
    s.check("alive", s.alive())

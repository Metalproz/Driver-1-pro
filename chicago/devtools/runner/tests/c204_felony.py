"""C204 (m) (Infrastructure #37, CHI_C204_CARFELONY=1): felony per car (Driver 2 car_data[].felonyRating) + damage bar 0
on foot + the 'spawned as police' flag. Take a Ride CITY (default miami): felony set to 500 in the own car (below Driver 2's 658: no exit above it while cops know him); get out
(felony 0, damage word of car 0 = 0); back into the own car (500 again); get out, take the nearest standing civilian car
(fresh car: 0); felony set to 300 in it; get out; back into that same car (300); log lines 'spawned as police' list the
flagged cop slots (the own car is never one)."""
import importlib.util, os, struct, time
from pathlib import Path

os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_LOG", "1")
os.environ.setdefault("CHI_C204_TAKE", "1")
os.environ.setdefault("CHI_C204_CARFELONY", "1")
CITY = os.environ.get("CITY", "miami")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FEL, CAR0 = 0x80097708, 0x8009B0A4
_sp = importlib.util.spec_from_file_location("c204_getin_mod2", str(Path(__file__).with_name("c204_getin.py")))
gi = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(gi)
os.environ["CHI_C204_TEST_BRING"] = "-1-"   # test aid only for the civilian car (2nd TRIANGLE press on foot): a parked one set down beside him


def fel(s):
    return s.word(FEL)


def dmg(s):
    return struct.unpack("<h", s.ram(CAR0 + 0x17C, 2))[0]


def log_lines(s, key):
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    return [l.split("C204 ", 1)[1] for l in open(logs[-1], errors="replace").read().splitlines() if key in l] if logs else []


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(1.5)
    s.check("own car starts at felony 0", fel(s) == 0, str(fel(s)))
    s.poke32(FEL, 500); gi.frames(s, 4)
    gi.get_out(s, "own car, felony 500")
    gi.frames(s, 6)
    s.check("on foot: felony 0, damage bar 0", fel(s) == 0 and dmg(s) == 0, "felony %d damage %d" % (fel(s), dmg(s)))
    gi.frames(s, 10); gi.tap(s, "triangle", n=4, after=50); ok = not gi.foot(s)      # he stands at the door
    gi.frames(s, 6)
    s.check("back in the own car: felony 500 again (+ the game's own small rises)", ok and 480 <= fel(s) < 540, str(fel(s)))
    gi.get_out(s, "own car again")
    s.hold("cross"); gi.frames(s, 20); s.release(); gi.frames(s, 6)
    gi.tap(s, "triangle", n=4, after=50)
    ok = not gi.foot(s); k = gi.car(s, 0)["model"]
    gi.frames(s, 6)
    s.check("fresh civilian car (model %d): felony 0" % k, ok and not gi.foot(s) and fel(s) < 20, str(fel(s)))
    s.poke32(FEL, 300); gi.frames(s, 4)
    gi.get_out(s, "taken car, felony 300")
    left = [l for l in log_lines(s, "getting out at")]
    lk = int(left[-1].split("left car ")[1].split()[0]) if left else -1
    s.record("left car slot", detail=str(lk))
    gi.frames(s, 10); gi.tap(s, "triangle", n=4, after=50); ok = not gi.foot(s)
    gi.frames(s, 6)
    s.check("back in the left car: felony 300 again", ok and not gi.foot(s) and 280 <= fel(s) < 340, str(fel(s)))
    cops = log_lines(s, "spawned as police")
    s.record("police flags", detail="%d: %s" % (len(cops), cops[:6]))
    s.check("own car never flagged as police", not any(" car 24 " in c or " car 0 " in c for c in cops))
    s.check("alive", s.alive())

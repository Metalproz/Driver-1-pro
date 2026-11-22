"""Q83 Driver 1 car engine in a Driver 2 city (Infrastructure #7 01.11.): Take a Ride CITY with car list row CAR (default 2 =
a Driver 1 Miami car). Records the plugin's SPU room line (music tail / mission block / special reserve) and where the player
engine went (bank 201 = Driver 1's own 22050 Hz pair, 200 = 11 kHz); checks slot 1 holds the pack's engine and channel 0
plays it; audio capture standing (idle) + revving (engine). WANT=201|200 = the expected bank (default 201)."""
import glob, os, re, time

CITY = os.environ.get("CITY", "chicago")
CAR = int(os.environ.get("CAR", "2"))
WANT = os.environ.get("WANT", "201")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def log_text(s):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    return open(logs[-1], errors="replace").read() if logs else ""


def run(s):
    s.menu("take_a_ride/%s/car=%d" % (CITY, CAR)); s.wait_world(what=CITY); time.sleep(4)
    lg = log_text(s)
    room = re.findall(r"Q83 SPU free[^\n]*", lg)
    where = re.findall(r"R36 player car sound: bank (\d+)[^\n]*", lg)
    full = re.findall(r"R36 player car sound: bank \d+[^\n]*", lg)
    s.record("room", detail=room[-1] if room else "none")
    s.record("placed", detail=full[-1] if full else "none")
    s.check("player engine bank %s" % WANT, bool(where) and where[-1] == WANT, str(where))
    _p, idle = s.audio("idle", 4.0)
    s.hold("cross"); _p, rev = s.audio("rev", 4.0); s.release()
    s.check("engine audible", rev.get("rms", 0) > 50 and idle.get("rms", 0) > 20, "idle %s / rev %s" % (idle.get("rms"), rev.get("rms")))
    s.check("alive", s.alive())

"""C301 (#97): D2 city night look at one spot vs Driver 2. CITY (vegas|havana|rio|chicago), SPOT="name:x,z,dir" (Driver 2
units + D2 direction 0..4095; the level STARTS there: CHI_START_<CITY>), NIGHT=1 (0 = day). Package = PROBE env (default
'd2 cities 45') + shell CHI_*. Screenshot <name>.png after the world is drawn; night-look words recorded.
Reference: devtest/infra97_r2 (REDRIVER2 private build, tools/r2shots.py, same spot / direction)."""
import os, time
from runner import session as _session

KEY = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}
CITY = os.environ.get("CITY", "vegas").lower()
NAME, _v = os.environ.get("SPOT", "start:142533,621049,2050").split(":")
X, Z, DIR = (int(t) for t in _v.split(","))
os.environ.setdefault("PROBE", "d2 cities 46")
if CITY != "chicago":
    os.environ["CHI_START_" + KEY[CITY]] = "%d,%d,%d" % (X, Z, DIR)
ENV = _session.probe_env()
ENV.update({k: v for k, v in os.environ.items() if k.startswith("CHI_START")})
SESSION = dict(day=os.environ.get("DAY", "var_m46_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m46_chi_night.lev"),
               s4=True, dev_mode=False, env=ENV, start=(X, Z) if CITY == "chicago" else None)


def run(s):
    night = os.environ.get("NIGHT", "1") == "1"
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if night else ""))
    s.wait_world(what="%s start" % CITY)
    time.sleep(float(os.environ.get("SETTLE", "3")))
    s.screenshot(NAME)
    s.record("words", detail="facing %08X car %08X carcol %06X sky %d pool %08X sprite %08X %08X" % (
        s.word(0x8002D46C), s.word(0x8003A6D0), s.word(0x800971A0) & 0xFFFFFF, s.word(0x800974EC), s.word(0x8004120C),
        s.word(0x8002DA10), s.word(0x8002DA18)))
    if os.environ.get("CHI_C301") == "1" and night:      # C301 runtime words (D2 night)
        s.check("C301 pool sll 3", s.word(0x8004120C) == 0x000210C0, "%08X" % s.word(0x8004120C))
        want = 0x3C022C80 if CITY == "chicago" else 0x3C022C4E
        s.check("C301 sprite colour", s.word(0x8002DA10) == want, "%08X" % s.word(0x8002DA10))

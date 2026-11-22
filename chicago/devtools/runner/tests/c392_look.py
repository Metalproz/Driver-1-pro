"""C392 (Infrastructure #113): look at the El station stairs from given spots. Take a Ride CITY (probe env), per POSES
"x,z,deg;..." (D1, car heading) pose the car there, wait for the world, screenshot. Writes look_<i>.png."""
import importlib.util, math, os, time
from pathlib import Path
from runner import session as _session
_h = importlib.util.spec_from_file_location("c348h", str(Path(__file__).with_name("c348_tanner.py")))
H = importlib.util.module_from_spec(_h); _h.loader.exec_module(H)

ENV = _session.probe_env(os.environ.get("PROBE", "d2 cities 49"))
SESSION = dict(day="var_m49_chi_day.lev", night="var_m49_chi_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "chicago")


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(1.0)
    for i, p in enumerate(os.environ["POSES"].split(";")):
        x, z, d = (float(v) for v in p.split(","))
        H.hop(s, x, z)
        s.pose(int(x), int(z), math.radians(d))
        time.sleep(1.5)
        s.screenshot("look_%d" % i)
    s.check("alive", s.alive())

"""C382 (Infrastructure #121): what stands at M2's end-cutscene station (Chicago El, the stairs the contact climbs in Driver 2).
Take a Ride Chicago (probe-49 env + var_m49 levels), then the car is posed at POSES = "x,z,heading;..." (Driver 2 units,
heading 0..4095 Driver 1) with a screenshot each (world loaded first: Session.pose waits for it)."""
import os, time
import importlib.util
from pathlib import Path
from runner import session as _session

_E = os.environ
ENV = dict(_session.probe_env(_E.get("PROBE", "d2 cities 49")))
for k in [k for k in _E if k.startswith("CHI_")]:
    ENV[k] = _E[k]
SESSION = dict(day=_E.get("U2_DAY", "var_m49_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m49_chi_night.lev"), s4=True, env=ENV)
SC, OFFX, OFFZ = 1.32, 157722, -87098                 # (Chicago D1 = D2 x 1.32 + offset; c357_cmp's map for M2 / M3)


def run(s):
    s.menu("take_a_ride/chicago")
    s.wait_for(s.in_level, 120, "in level")
    time.sleep(3)
    for i, p in enumerate(_E.get("POSES", "-202300,281800,0").split(";")):
        x, z, h = (int(v) for v in p.split(","))
        s.pose(int(x * SC + OFFX), int(z * SC + OFFZ), h * 6.283185307 / 4096.0)
        time.sleep(2.0)
        s.screenshot("pose_%d_%d_%d" % (i, x, z))

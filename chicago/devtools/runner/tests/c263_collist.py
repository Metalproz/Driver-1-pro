"""C263 (Infrastructure #93 10.11.): Driver 1's scenery collision list limits (exe group c263, CHI_C263_EXE=1 + a private
patched exe via CHI_PATCHED_EXE, or the generated disc exe). The level STARTS at POS (Driver 1 units; default the Rio raised
deck window of the C258 audit: raw 196, unique 112 -> Driver 1's final list 103 = 299 - raw), the car stands still, then
CheckScenaryCollisions' counters are read after the physics (player only in 1-player: GlobalTimeStep 0x8001C188 a0 = 0):
raw count 0x800BC7A8, final (merged) count 0x800BC794. EXPECT=full (default): final > 299 - raw (nothing cut);
EXPECT=cut: final == 299 - raw (Driver 1's truncation). UNIQUE=n: the offline unique count (c263_windows / c258_audit)."""
import os, sys, time
from runner import session as _session
dt = _session.dt
sys.path.insert(0, str(dt.CHI))
import cityprofile                                             # noqa: E402

KEY = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}
CITY = os.environ.get("CITY", "rio")
X, Z = (int(v) for v in os.environ.get("POS", "-260750,276750").split(","))
_c = cityprofile.PROFILES[KEY[CITY]].centre_d2
_ox, _oz = -round(_c[0] * 1.32), -round(_c[1] * 1.32)
os.environ["CHI_START_" + KEY[CITY]] = "%d,%d,0" % (round((X - _ox) / 1.32), round((Z - _oz) / 1.32))
ENV = _session.probe_env()
ENV.update({k: v for k, v in os.environ.items() if k.startswith("CHI_")})
SESSION = dict(day="var_m45_chi_day.lev", night="var_m45_chi_night.lev", s4=True, dev_mode=True, env=ENV)
EXPECT = os.environ.get("EXPECT", "full")
UNIQUE = int(os.environ.get("UNIQUE", "112"))


def run(s):
    s.menu("take_a_ride/%s/car=0" % CITY)
    s.wait_world(what="start %s" % CITY); time.sleep(2.0)
    s.check_city(CITY, "level")
    x, y, z, h, _ = s.car(0)
    rows = []
    for k in range(5):
        raw, fin = s.word(0x800BC7A8), s.word(0x800BC794)
        rows.append((raw, fin)); time.sleep(0.4)
    s.record("counts", detail="car D1 (%d, %d, %d); (raw, final) %s" % (x, y, z, rows))
    raw, fin = max(rows)
    if EXPECT == "cut":
        s.check("retail limits: final list cut at 299 - raw", raw + fin == 299, "raw %d final %d" % (raw, fin))
    else:
        s.check("C263 limits: nothing cut (final = unique %d, raw + final > 299)" % UNIQUE, fin == UNIQUE and raw + fin > 299,
                "raw %d final %d" % (raw, fin))
    s.screenshot("spot")
    s.check("alive", s.alive(), "")

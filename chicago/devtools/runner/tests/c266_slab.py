"""C266 (Infrastructure #93 10.11.): the water-textured slab under a raised Chicago bridge leaf. Chicago Take a Ride starts at
bridge 1's west approach (D2 (-192973, -162304)), the leaves are held fully raised (CHI_C235_HOLD=HOLD, default 1300 = 70
deg), the car is posed in the gap (GAP=x,z D1, default between the leaves) facing HEAD (rad; default west = leaf 0) and
dropped into the river: screenshots while it lands / sinks (camera at water level, below the deck). DAY= Chicago level."""
import os, time
from runner import session as _session
os.environ["CHI_C235_HOLD"] = os.environ.get("HOLD", "1300")
os.environ.setdefault("CHI_C235_LOG", "1")
ENV = _session.probe_env()
ENV.update({k: v for k, v in os.environ.items() if k.startswith("CHI_")})
SESSION = dict(day=os.environ.get("DAY", "var_m45_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m45_chi_night.lev"),
               s4=True, dev_mode=True, env=ENV, start=(-192973, -162304))
GX, GZ = (int(v) for v in os.environ.get("GAP", "-76000,-301340").split(","))
HEAD = float(os.environ.get("HEAD", "-1.5708"))


def sgn(v): return v - (1 << 32) if v >> 31 else v


def run(s):
    s.menu("take_a_ride/chicago/car=0")
    s.wait_world(what="start chicago"); time.sleep(1)
    s.check_city("chicago", "level")
    x0, y0, z0, _, _ = s.car(0)
    s.record("start", detail="(%d, %d, %d)" % (x0, y0, z0))
    for mid in [int(v) for v in os.environ.get("HIDE", "").split(",") if v]:   # test aid: shape flag 0x10 = the cell loop skips it
        mp = s.word(0x80115600 + 4 * mid)          # MODEL_TABLE_ADDR (S4a)
        if mp:
            s.poke32(mp, s.word(mp) | 0x10)
        s.record("hide", detail="model %d at %08x" % (mid, mp))
    s.pose(GX, GZ, HEAD, y=int(os.environ.get("DROPY", "3000")), ground=False, settle=0.1)   # #65 c236_water: dropped from 3000
    for k, dt_ in enumerate((0.05, 0.4, 0.6, 0.8)):
        time.sleep(dt_)
        x, y, z, h, _ = s.car(0)
        s.record("t%d" % k, detail="pos (%d, %d, %d) drown %d/%d" % (x, y, z, sgn(s.word(0x80097004)), sgn(s.word(0x800970DC))))
        s.screenshot("t%d" % k)
    s.check("alive", s.alive(), "")

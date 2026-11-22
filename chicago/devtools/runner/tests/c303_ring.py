"""C303 (#96): Take a Ride CITY (default la), read XCAR / XRING and Driver 1's spawn ring table 0x80099B08 (120 road-map cells):
radius min / max in cells; checks 120 entries with no (0, 0) cell and the radius RING (env, default 19 = Driver 1)."""
import json, math, os, struct, time
from runner import session as _session
CITY = os.environ.get("CITY", "la")
RING = int(os.environ.get("RING", "19"))
SESSION = dict(day="var_m46_chi_day.lev", night="var_m46_chi_night.lev", s4=True, env=_session.probe_env())


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what="start")
    time.sleep(2)
    t = s.ram(0x80099B08, 480)
    pts = [struct.unpack_from("<hh", t, 4 * i) for i in range(120)]
    r = [math.hypot(a, b) for a, b in pts]
    (s.dir / "ring.json").write_text(json.dumps(pts))
    s.record("words", detail="XCAR %08X XRING %08X ring r %.1f..%.1f cells, after-table word %08X" % (
        s.word(0x800939C8), s.word(0x800939CC), min(r), max(r), s.word(0x80099CE8)))
    s.check("ring: 120 points, no (0, 0), radius %d" % RING, (0, 0) not in pts and RING - 1 <= min(r) and max(r) <= RING + 1,
            "r %.1f..%.1f" % (min(r), max(r)))

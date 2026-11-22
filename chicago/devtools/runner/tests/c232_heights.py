"""C232 sweep: per Take a Ride city (CITY, NIGHT=1) the six cosmetics rows' rest height (wheel y, 0x800A0E20 + 100 x model
+ 66: 0 = player, 1-4 traffic / cop, 5 = special) and the exe's car-car box half height table YH 0x80093980 (C232); pairs
whose rest heights differ by more than 180 cannot collide with Driver 1's fixed half height 90. Also every car on the
road: model byte and origin y. Results in heights.json."""
import json, os, struct, time
from runner import session as _session

CITY = os.environ.get("CITY", "rio")
CAR = int(os.environ.get("CAR", "0"))
_PENV = _session.probe_env(default_newest=False) if os.environ.get("PROBE") else {}
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, dev_mode=True, env=_PENV)


def run(s):
    d2 = CITY in ("chicago", "havana", "vegas", "rio")
    s.menu("take_a_ride/%s%s%s" % (CITY, "/car=%d" % CAR if d2 else "", "/night" if os.environ.get("NIGHT") == "1" else ""))
    s.wait_world(what=CITY)
    time.sleep(8)
    rows = [-struct.unpack("<h", s.ram(0x800A0E20 + 100 * m + 66, 2))[0] for m in range(6)]
    yh = list(struct.unpack("<8h", s.ram(0x80093980, 16)))
    cars = []
    for i in range(20):
        raw = s.ram(0x8009B0A4 + i * 0x18C, 0x24)
        x, y, z = struct.unpack_from("<3i", raw, 0x18)
        if x or z:
            cars.append((i, raw[2], y))
    bad = [(a, b) for a in range(6) for b in range(a, 6) if rows[a] > 0 and rows[b] > 0 and abs(rows[a] - rows[b]) >= 180]
    r = {"city": CITY, "rest": rows, "yh": yh, "cars": cars, "pairs_over_180": bad}
    (s.dir / "heights.json").write_text(json.dumps(r), encoding="utf-8")
    s.record("heights", detail=json.dumps(r))

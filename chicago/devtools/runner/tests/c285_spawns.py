"""C285 (Infrastructure #82, 09.11., user probe 45): do Driver 2-city traffic spawns sit exactly on their lane (upper / lower
road levels, hills, ramps): no drop, no clipping into the road, never stuck? CITY Take a Ride, the level starts at START (D2
x,z[,rot]; default a spot whose PingIn ring (8 x 2048 round the player, Driver 2's cookies) crosses the most multi-level road
cells, offline from the D2 surface); the player stays parked SECS (default 75) while traffic pings in round the ring. The
plugin's test aid CHI_C285_LOG=1 logs every placement (car y vs Driver 2's rest y on the lane's level = 'dy', every level's
ground there) and the car 30 / 150 frames later (dy, drop, moved, state). CHI_C285=1 in the shell = the fix.
PASS: every placement |dy| <= DYMAX (default 40, D1 units), 30 frames later |dy| <= SETTLE (default 80: the suspension sags 20-60), no drop > DROP (300)
and no driving car that moved < 300 in 150 frames (stuck). Results: spawns.csv + summary."""
import csv, glob, os, re, time

CITY = os.environ.get("CITY", "chicago")
SECS = float(os.environ.get("SECS", "75"))
DYMAX = int(os.environ.get("DYMAX", "40"))
SETTLE = int(os.environ.get("SETTLE", "80"))
DROP = int(os.environ.get("DROP", "300"))
BEST = {"chicago": "62464,150016", "havana": "385793,-145889", "vegas": "-123904,200704", "rio": "-99328,-80384"}
START = os.environ.get("START", BEST.get(CITY, ""))
os.environ["CHI_C285_LOG"] = "1"
if START:
    os.environ["CHI_START_%s" % CITY.upper()] = START
from runner import session as _session
os.environ.setdefault("PROBE", "d2 cities 45")
ENV = _session.probe_env()
SESSION = dict(day=os.path.basename(ENV.get("CHI_DAY_LEV", "var_m45_chi_day.lev")), night="var_m45_chi_night.lev",
               s4=True, dev_mode=True, env=ENV)
PLACE = re.compile(r"C285 place f(\d+) car (\d+) (\w+) model (\d+) D2 (-?\d+) (-?\d+) d1y old (-?\d+) new (-?\d+) want (-?\d+) dy (-?\d+) levels(.*)")
CHECK = re.compile(r"C285 check f(\d+) car (\d+) \+(\d+) st (\d+) ctrl (-?\d+) thr (-?\d+) y (-?\d+) dy (-?\d+) drop (-?\d+) moved (-?\d+) ws (-?\d+)")


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what="start %s" % CITY)
    s.check_city(CITY, "level")
    t0 = time.time()
    while time.time() - t0 < SECS:
        time.sleep(1.0)
    s.screenshot("end")
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    log = open(logs[-1], encoding="utf-8", errors="replace").read() if logs else ""
    pl, ck = {}, {}
    rows = []
    for line in log.splitlines():
        m = PLACE.search(line)
        if m:
            f, car = int(m.group(1)), int(m.group(2))
            lv = [tuple(int(v) for v in t.split("/")) for t in m.group(11).split()]
            hs = sorted(set(h for h, _ in lv))
            ml = len(hs) > 1 and hs[-1] - hs[0] > 600
            pl[(car, f)] = dict(f=f, car=car, kind=m.group(3), model=int(m.group(4)), x=int(m.group(5)), z=int(m.group(6)),
                                old=int(m.group(7)), new=int(m.group(8)), want=int(m.group(9)), dy=int(m.group(10)), ml=ml, levels=lv)
            continue
        m = CHECK.search(line)
        if m:
            f, car, d = int(m.group(1)), int(m.group(2)), int(m.group(3))
            ck[(car, f - d, d)] = dict(st=int(m.group(4)), ctrl=int(m.group(5)), thr=int(m.group(6)), dy=int(m.group(8)),
                                       drop=int(m.group(9)), moved=int(m.group(10)))
    bad_place, bad_settle, drops, stuck = [], [], [], []
    for (car, f), p in sorted(pl.items(), key=lambda kv: kv[0][1]):
        c30, c150 = ck.get((car, f, 30)), ck.get((car, f, 150))
        if abs(p["dy"]) > DYMAX:
            bad_place.append((car, f, p["x"], p["z"], p["dy"], p["ml"]))
        if c30 and abs(c30["dy"]) > SETTLE:
            bad_settle.append((car, f, p["x"], p["z"], c30["dy"], p["ml"]))
        if c30 and c30["drop"] > DROP:
            drops.append((car, f, p["x"], p["z"], c30["drop"], p["ml"]))
        if c150 and c150["st"] == 10 and c150["ctrl"] == 0 and c150["thr"] == 0 and c150["moved"] < 300:   # DRIVE + ACCELERATE
            stuck.append((car, f, p["x"], p["z"], c150["moved"], p["ml"]))
        rows.append([f, car, p["kind"], p["model"], p["x"], p["z"], int(p["ml"]), p["old"], p["new"], p["want"], p["dy"],
                     c30 and c30["dy"], c30 and c30["drop"], c150 and c150["moved"], c150 and c150["ctrl"],
                     " ".join("%d/%d" % t for t in p["levels"])])
    with open(s.dir / "spawns.csv", "w", newline="") as fh:
        w = csv.writer(fh)
        w.writerow(["f", "car", "kind", "model", "d2x", "d2z", "multilevel", "y_d1spawn", "y_set", "y_want", "dy", "dy30",
                    "drop30", "moved150", "ctrl150", "levels(ground/surface)"])
        w.writerows(rows)
    nml = sum(1 for p in pl.values() if p["ml"])
    s.record("summary", detail="%s placements %d (multi-level %d), dy>%d %d, settle>%d %d, drops %d, stuck %d; C285=%s" % (
        CITY, len(pl), nml, DYMAX, len(bad_place), SETTLE, len(bad_settle), len(drops), len(stuck), os.environ.get("CHI_C285", "0")))
    s.check("placements seen", len(pl) > 0, "%d" % len(pl))
    s.check("every spawn on its lane's level (|dy| <= %d)" % DYMAX, not bad_place, "%d: %s" % (len(bad_place), bad_place[:6]))
    s.check("settled on the lane 30 frames later (|dy| <= %d)" % SETTLE, not bad_settle, "%d: %s" % (len(bad_settle), bad_settle[:6]))
    s.check("no drop > %d" % DROP, not drops, "%d: %s" % (len(drops), drops[:6]))
    s.check("no stuck driving spawn", not stuck, "%d: %s" % (len(stuck), stuck[:6]))
    s.check("alive", s.alive())

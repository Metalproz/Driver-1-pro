"""C274 (Infrastructure #82, 09.11., user probe 45): do the pedestrians in a Driver 2 city walk Driver 2's pavements (no walls,
no water, not out of the map)? CITY Take a Ride (optional START = D2 x,z[,rot]); PARK s parked, then DRIVE s of the runner's
drive (throttle, reverse when stuck); every ~0.25 s every live Driver 1 ped slot (0x800BFA7C, 20 x 0x58, flags +0x3C & 0x10)
-> peds.csv. Each sample is classed offline on Driver 2's own surface (d2surface levels at the point): 'pave' (a level of
surface 12 = GetSurfaceIndex -20, Driver 2's IsPavement), 'road' (a road plane), 'water' (6 / 9 / sea), 'other' (buildings,
grass, kerb planes, no surface). CHI_C274=1 in the shell = the fix (CHI_C274_LOG=1 is set: the plugin's own counters).
PASS: >= PAVEMIN % (default 90) of the samples on pavement, water = 0, peds seen."""
import csv, glob, os, struct, sys, time
from collections import Counter

CITY = os.environ.get("CITY", "chicago")
PARK = float(os.environ.get("PARK", "40"))
DRIVE = float(os.environ.get("DRIVE", "50"))
PAVEMIN = float(os.environ.get("PAVEMIN", "90"))
os.environ["CHI_C274_LOG"] = "1"
if os.environ.get("START"):
    os.environ["CHI_START_%s" % CITY.upper()] = os.environ["START"]
from runner import session as _session
os.environ.setdefault("PROBE", "d2 cities 45")
ENV = _session.probe_env()
SESSION = dict(day=os.path.basename(ENV.get("CHI_DAY_LEV", "var_m45_chi_day.lev")), night="var_m45_chi_night.lev",
               s4=True, dev_mode=True, env=ENV)
sys.path.insert(0, str(_session.dt.CHI / "devtools"))
PEDS = 0x800BFA7C


def run(s):
    import c261_lanes
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what="start %s" % CITY)
    s.check_city(CITY, "level")
    rows, t0 = [], time.time()

    def sample(_s=None):
        raw = s.ram(PEDS, 20 * 0x58)
        t = round(time.time() - t0, 2)
        for k in range(20):
            o = 0x58 * k
            if not struct.unpack_from("<I", raw, o + 0x3C)[0] & 0x10:
                continue
            x, y, z = struct.unpack_from("<3i", raw, o)
            rows.append((t, k, raw[o + 0x56], x, y, z))
        return False

    while time.time() - t0 < PARK:
        sample(); time.sleep(0.25)
    s.screenshot("parked")
    if DRIVE > 0:
        s.drive(DRIVE, on_tick=sample)
    s.screenshot("end")
    R = c261_lanes.D2Lanes(CITY)
    cls = Counter(); out = []
    for t, k, ty, x, y, z in rows:
        x2, z2 = R.d1_to_d2(x, z)
        lv = R.S.levels(int(x2), int(z2))
        kinds = set()
        for h, typ in lv:
            if typ == 12:
                kinds.add("pave")
            elif typ >= 32:
                kinds.add("road")
            elif typ in (6, 9):
                kinds.add("water")
        c = "pave" if "pave" in kinds else "road" if "road" in kinds else "water" if "water" in kinds else "other"
        cls[c] += 1
        out.append((t, k, ty, x, y, z, int(x2), int(z2), c, " ".join("%d/%d" % l for l in lv)))
    with open(s.dir / "peds.csv", "w", newline="") as fh:
        w = csv.writer(fh); w.writerow(["t", "slot", "type", "x", "y", "z", "d2x", "d2z", "class", "levels"]); w.writerows(out)
    n = sum(cls.values())
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    log = open(logs[-1], encoding="utf-8", errors="replace").read() if logs else ""
    last = [l.split("driver.chicago: ")[-1] for l in log.splitlines() if "C274 f" in l][-1:]
    s.record("summary", detail="%s ped samples %d: %s; C274=%s %s" % (CITY, n, dict(cls), os.environ.get("CHI_C274", "0"), last))
    s.check("peds seen", n > 0, "%d samples" % n)
    s.check("on Driver 2's pavement >= %g %%" % PAVEMIN, n and 100.0 * cls["pave"] / n >= PAVEMIN, "%.1f %%" % (100.0 * cls["pave"] / max(1, n)))
    s.check("no ped in water", cls["water"] == 0, "%d" % cls["water"])
    s.check("alive", s.alive())

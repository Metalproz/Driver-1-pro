"""C786 (Infrastructure #304, 03.12., user probe 70 snapshot 20261203-230706: 'npcs walking on water'): pedestrian census at
seafront spots of a Driver 2 city. CITY, TOD (day | night) Take a Ride (START = D2 x,z of the level start, optional); POSES
'x,z,heading_deg;...' (Driver 1) = the census spots (teleports; empty = the start only): at each spot PARK s parked (camera
held: screenshot after 2 s and at the end), then DRIVE s of the runner's drive. Every ~0.25 s every live Driver 1 ped slot
(0x800BFA7C, 20 x 0x58, flags +0x3C & 0x10) -> peds.csv, classed offline on Driver 2's data:
  'water'   = no pavement / road level and a water surface or no surface (c274_peds' class: in the sea),
  'nofloor' = Driver 2 pavement next to real water WITHOUT a drawn floor polygon (chicago/c786_floor.py: the Malecon strip
              behind the sea wall = 'on the sea' in the picture; 'nofloor_open' = no polygon above either),
  'pave' (other surface-12 points), 'road', 'other'.
CHI_C786=1 in the shell = the fix (needs the package asset: CHI_C786=1 at package time too). CHI_C274_LOG=1 is set.
PASS: peds seen, water + nofloor = 0, pavement share >= PAVEMIN % (default 90)."""
import csv, glob, math, os, struct, sys, time
from collections import Counter

CITY = os.environ.get("CITY", "havana")
TOD = os.environ.get("TOD", "day")
PARK = float(os.environ.get("PARK", "40"))
DRIVE = float(os.environ.get("DRIVE", "0"))
PAVEMIN = float(os.environ.get("PAVEMIN", "90"))
SHOTEVERY = float(os.environ.get("SHOTEVERY", "0"))   # > 0: a screenshot every SHOTEVERY s while parked (visual proof)
POSES = [p for p in os.environ.get("POSES", "").split(";") if p.strip()]
os.environ["CHI_C274_LOG"] = "1"
if os.environ.get("START"):
    os.environ["CHI_START_%s" % CITY.upper()] = os.environ["START"]
from runner import session as _session
os.environ.setdefault("PROBE", "d2 cities 70")
ENV = _session.probe_env()
SESSION = dict(day=os.path.basename(ENV.get("CHI_DAY_LEV", "var_p70_chi_day.lev")), night="var_p70_chi_night.lev",
               s4=True, dev_mode=True, env=ENV)
sys.path.insert(0, str(_session.dt.CHI / "devtools"))
sys.path.insert(0, str(_session.dt.CHI))
PEDS = 0x800BFA7C


def run(s):
    import c261_lanes
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if TOD == "night" else ""))
    s.wait_world(what="start %s" % CITY)
    s.check_city(CITY, "level")
    time.sleep(2)
    rows, t0 = [], time.time()
    live = []

    def sample(_s=None, spot=0):
        raw = s.ram(PEDS, 20 * 0x58)
        t = round(time.time() - t0, 2)
        n = 0
        for k in range(20):
            o = 0x58 * k
            if not struct.unpack_from("<I", raw, o + 0x3C)[0] & 0x10:
                continue
            n += 1
            x, y, z = struct.unpack_from("<3i", raw, o)
            rows.append((t, spot, k, raw[o + 0x56], x, y, z))
        live.append(n)
        return False

    spots = POSES or [""]
    for i, p in enumerate(spots):
        if p:
            v = [float(a) for a in p.split(",")]
            try:
                s.unsink()
                s.pose(int(v[0]), int(v[1]), math.radians(v[2]))
            except Exception as e:
                s.record("pose_fail", ok=False, detail="%d: %s" % (i, e))
                continue
        t1 = time.time()
        shot = False
        nshot = 0
        while time.time() - t1 < PARK:
            sample(spot=i)
            if not shot and time.time() - t1 > 2.0:
                s.screenshot("s%d_a" % i); shot = True
                rows.append((round(time.time() - t0, 2), i, -1, 255, 0, 0, 0))      # marker: shot s%d_a taken here
            if SHOTEVERY > 0 and time.time() - t1 >= SHOTEVERY * (nshot + 1):
                nshot += 1
                sample(spot=i)
                s.screenshot("s%d_t%02d" % (i, nshot))
                rows.append((round(time.time() - t0, 2), i, -1, 254, nshot, 0, 0))  # marker: shot s%d_t<n> after the sample above
            time.sleep(0.25)
        s.screenshot("s%d_b" % i)
        if DRIVE > 0:
            s.drive(DRIVE, on_tick=lambda _s=None, i=i: sample(spot=i))
    R = c261_lanes.D2Lanes(CITY)
    import c786_floor
    import cityprofile
    import inputs
    F = c786_floor.Floors(inputs.path(cityprofile.P.lev_day))
    nf_cache, cv_cache = {}, {}

    def nofloor(x2, z2):
        gx, gz = x2 >> 10, z2 >> 10
        if (gx, gz) not in nf_cache:
            nf_cache[(gx, gz)] = F.nofloor_cell(gx, gz)[0] if F.near_water(gx, gz) else None
        b = nf_cache[(gx, gz)]
        if b is None:
            return 0
        i = ((z2 & 1023) >> 6) * 16 + ((x2 & 1023) >> 6)
        if not b[i >> 3] >> (i & 7) & 1:
            return 0
        if (gx, gz) not in cv_cache:
            cv_cache[(gx, gz)] = F.covered_cell(gx, gz)
        return 1 if cv_cache[(gx, gz)][i >> 3] >> (i & 7) & 1 else 2      # 2 = open (nothing drawn above either)

    cls = Counter(); out = []
    for t, spot, k, ty, x, y, z in rows:
        if k < 0:
            out.append((t, spot, k, ty, x, y, z, 0, 0, "shot", ""))
            continue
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
        if c == "pave" and ty not in (6, 7):
            nf = nofloor(int(x2), int(z2))
            if nf:
                c = "nofloor_open" if nf == 2 else "nofloor"
        cls[c] += 1
        out.append((t, spot, k, ty, x, y, z, int(x2), int(z2), c, " ".join("%d/%d" % l for l in lv)))
    with open(s.dir / "peds.csv", "w", newline="") as fh:
        w = csv.writer(fh)
        w.writerow(["t", "spot", "slot", "type", "x", "y", "z", "d2x", "d2z", "class", "levels"])
        w.writerows(out)
    n = sum(cls.values())
    bad = cls["water"] + cls["nofloor"] + cls["nofloor_open"]
    pave = cls["pave"] + cls["nofloor"] + cls["nofloor_open"]
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    log = open(logs[-1], encoding="utf-8", errors="replace").read() if logs else ""
    last = [l.split("driver.chicago: ")[-1] for l in log.splitlines() if "C274 f" in l][-1:]
    c786 = [l.split("driver.chicago: ")[-1] for l in log.splitlines() if "C786" in l]
    s.record("summary", detail="%s %s ped samples %d (avg live %.1f): %s; on water %d; D2 pavement %.1f %% (floored %.1f %%); C786=%s %s %s" % (
        CITY, TOD, n, sum(live) / max(1, len(live)), dict(cls), bad, 100.0 * pave / max(1, n), 100.0 * cls["pave"] / max(1, n),
        os.environ.get("CHI_C786", "0"), last, c786[:1] + c786[-1:]))
    s.check("peds seen", n > 0, "%d samples" % n)
    s.check("on Driver 2's pavement >= %g %%" % PAVEMIN, n and 100.0 * pave / n >= PAVEMIN, "%.1f %%" % (100.0 * pave / max(1, n)))
    s.check("no ped on water", bad == 0, "water %d, no floor by the water %d (open %d)" % (cls["water"], cls["nofloor"] + cls["nofloor_open"], cls["nofloor_open"]))
    s.check("alive", s.alive())

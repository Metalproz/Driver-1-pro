"""C343 (Infrastructure #110 11.11., user probe 48 155503: "the one that leads from the water up does not [drive]: the player needs
to drive up the bridge smoothly"): Pro Take a Ride Miami with the C277 package (CHI_C277_LEV = the v5 level, CHI_C277_BIN = a deck
table with the ramp quads, c343_ramps.py) and an exe with c277 v3 (CHI_C277_V3=1 + CHI_PATCHED_EXE, or generated). Per ramp
(model 78 placements, RAMPS = indices, default all 6):
 (u) up: the car posed on the street UPST before the ramp foot, facing uphill, drives DRIVE s: it must reach the deck (y > 1300),
     follow the ramp surface (car y - surface height within TOL of the street offset 164 while over a ramp quad) and never jump
     (max rise / drop per 0.25 s sample);
 (d) down: posed on the deck DOWNST beyond the ramp top, facing downhill, drives DRIVE s: must reach the street (y < 400) via the
     ramp (samples over the ramp quads follow the surface);
 (s) side (SIDE=1, first ramp only): posed mid-ramp facing across, drives into the parapet: stays on the ramp (|lateral| < 1500
     + 150, y follows the surface).
Writes ramp.json (every sample: pos, surface height, quad), profile plots per run (PNG); checks per ramp."""
import importlib.util, json, math, os, struct, time
from pathlib import Path
from runner import session as _session
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 49")
_spec = importlib.util.spec_from_file_location("c234_sweep_mod", str(Path(__file__).with_name("c234_sweep.py")))
sw = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(sw)
SESSION = dict(day="var_m49_chi_day.lev", night="var_m49_chi_night.lev", s4=True, dev_mode=True, env=_session.probe_env())
DRIVE = float(os.environ.get("DRIVE", "9"))
TOL = int(os.environ.get("TOL", "120"))
UPST, DOWNST = int(os.environ.get("UPST", "2500")), int(os.environ.get("DOWNST", "3000"))
TABLE = os.environ.get("C343_JSON", str(dt.CHI / "work" / "c343_decks_v2.json"))


def quads():
    d = json.load(open(TABLE))
    out = []
    for q in d["quads"]:
        cs = [tuple(c) for c in q["corners"]]
        out.append(dict(obj=tuple(q["obj"]), cs=cs, K=q["K"], top=q["h"][0]))
    return out


def surface(Q, x, z):
    """(height, quad index) of the ramp quad under (x, z) with the exe's arithmetic, else (None, None)."""
    x, z = int(x), int(z)
    for i, q in enumerate(Q):
        cs, cr, ok = q["cs"], 0, True
        for k in range(4):
            (x0, z0), (x1, z1) = cs[k], cs[(k + 1) % 4]
            cr = (x1 - x0) * (z - z0) - (z1 - z0) * (x - x0)
            if cr < 0:
                ok = False; break
        if ok:
            return q["top"] + ((cr * q["K"]) >> 32), i
    return None, None


def run(s):
    from PIL import Image, ImageDraw
    s.menu("take_a_ride/miami"); s.wait_world(what="miami")
    s.poke32(0x8009681C, 1)                               # invincibility
    Q = quads()
    ramps = sorted({q["obj"] for q in Q}, key=lambda o: [q["obj"] for q in Q].index(o))
    pick = [int(v) for v in os.environ.get("RAMPS", ",".join(str(i) for i in range(len(ramps)))).split(",")]
    allres = {}
    for ri in pick:
        ox, oz, yang = ramps[ri]
        a = (yang & 63) * 2 * math.pi / 64
        ux, uz = math.cos(a), -math.sin(a)                # model +x (uphill) in world
        hd_up, hd_dn = math.atan2(ux, uz), math.atan2(-ux, -uz)
        for mode in os.environ.get("MODES", "ud").replace("s", "s" if ri == pick[0] else ""):
            if mode == "u":
                px, pz, hd, y0 = ox + ux * (-7500 - UPST), oz + uz * (-7500 - UPST), hd_up, 400
            elif mode == "d":
                px, pz, hd, y0 = ox + ux * (7500 + DOWNST), oz + uz * (7500 + DOWNST), hd_dn, 1700
            else:
                px, pz, hd, y0 = ox, oz, math.atan2(-uz, ux), 1200   # across (model +z side)
            px, pz = int(px), int(pz)
            try:                                          # c277_decks' pose: hops 2500 up, hold, release (no area forcing)
                sw.walk_to(s, px, pz)
                s._write_pose(px, y0, pz, hd)
                time.sleep(1.0); s.wait_world(what="pose %d %d" % (px, pz))
                time.sleep(1.0); s._release_pose()
                s.poke32(0x8009B220, 0)                   # repair
            except _session.StepFailed as e:
                s.check("ramp %d %s: pose" % (ri, mode), False, str(e)[:100]); continue
            sw.unsink(s)
            time.sleep(1.0)
            smp = []
            def tick(q):
                p = q.pos(); h, qi = surface(Q, p[0], p[2])
                along = (p[0] - ox) * ux + (p[2] - oz) * uz; lat = (p[0] - ox) * (-uz) + (p[2] - oz) * ux
                smp.append(dict(t=round(time.time() - t0, 2), pos=p, h=h, q=qi, along=round(along), lat=round(lat)))
                sw.unsink(q)
            t0 = time.time()
            if mode == "s":
                s.drive(4, want=hd, on_tick=lambda q: tick(q) and False)
            else:
                # stop once past the ramp (a long run left the map / drowned -> Game Over, every later step dead)
                done = (lambda q: smp and smp[-1]["along"] > 7500 + 3000 and smp[-1]["pos"][1] > 1300) if mode == "u" else                        (lambda q: smp and smp[-1]["along"] < -7500 - 3000)
                s.drive(DRIVE, want=hd, on_tick=lambda q: (tick(q) and False) or bool(done(q)))
            tick(s)
            on = [q for q in smp if q["h"] is not None]
            dev = [q["pos"][1] - (q["h"] + 164) for q in on]
            jumps = [abs(b["pos"][1] - a["pos"][1]) for a, b in zip(smp, smp[1:])]
            ys = [q["pos"][1] for q in smp]
            key = "%d%s" % (ri, mode)
            allres[key] = dict(obj=(ox, oz, yang), samples=smp)
            (s.dir / "ramp.json").write_text(json.dumps(allres))
            s.record("ramp", detail="%s: %d samples, %d over a ramp quad, dev %s..%s, max step %s, y %d..%d, end %s along %d" % (
                key, len(smp), len(on), min(dev) if dev else None, max(dev) if dev else None, max(jumps) if jumps else None,
                min(ys), max(ys), smp[-1]["pos"], smp[-1]["along"]))
            if mode == "u":
                s.check("ramp %d up: reaches the deck" % ri, max(ys) > 1300 and len(on) >= 2, "max y %d, %d ramp samples" % (max(ys), len(on)))
            elif mode == "d":
                s.check("ramp %d down: reaches the street" % ri, min(ys) < 400 and len(on) >= 2, "min y %d, %d ramp samples" % (min(ys), len(on)))
            else:
                s.check("ramp %d side: parapet holds" % ri, max(abs(q["lat"]) for q in smp) < 1650 and min(ys) > 300,
                        "max |lat| %d, min y %d" % (max(abs(q["lat"]) for q in smp), min(ys)))
            if dev:
                s.check("ramp %d %s: follows the surface (|dev| <= %d)" % (ri, mode, TOL), max(abs(v) for v in dev) <= TOL,
                        "dev %d..%d" % (min(dev), max(dev)))
            # profile plot: along (x) vs y (car) and surface + 164
            W, H = 600, 200
            im = Image.new("RGB", (W, H), (255, 255, 255)); dr = ImageDraw.Draw(im)
            X = lambda v: int((v + 11000) / 22000 * W); Y = lambda v: int(H - 10 - (v + 100) / 2000 * (H - 20))
            for xx in range(-11000, 11000, 100):
                hh, _ = surface(Q, ox + ux * xx, oz + uz * xx)
                if hh is not None:
                    dr.point((X(xx), Y(hh + 164)), fill=(0, 160, 0))
            for q in smp:
                dr.ellipse([X(q["along"]) - 2, Y(q["pos"][1]) - 2, X(q["along"]) + 2, Y(q["pos"][1]) + 2], outline=(200, 0, 0))
            im.save(s.dir / ("profile_%s.png" % key))
            s.screenshot("end_%s" % key)
    (s.dir / "ramp.json").write_text(json.dumps(allres))
    if os.environ.get("TRAFFIC"):                         # (t) traffic: the player parked WAIT s beside each ramp, every AI car sampled
        wait = float(os.environ["TRAFFIC"])
        lifted, total, stuck = 0, 0, {}
        for ri in pick:
            ox, oz, yang = ramps[ri]
            a = (yang & 63) * 2 * math.pi / 64
            px, pz = int(ox + math.sin(a) * 6000), int(oz + math.cos(a) * 6000)   # 6000 to the side of the ramp's middle
            try:
                sw.walk_to(s, px, pz); s._write_pose(px, 400, pz, 0.0); time.sleep(1.0)
                s.wait_world(what="park %d" % ri); time.sleep(1.0); s._release_pose()
            except _session.StepFailed as e:
                s.record("traffic", ok=False, detail="ramp %d park: %s" % (ri, e)); continue
            t0 = time.time()
            while time.time() - t0 < wait:
                raw = s.ram(_session.CARS, _session.CAR_SIZE * 20)
                for i in range(1, 20):
                    x, y, z = struct.unpack_from("<3i", raw, i * _session.CAR_SIZE + 0x18)
                    if (x, z) == (0, 0):
                        continue
                    total += 1
                    if y > 400:
                        lifted += 1
                        st = stuck.setdefault(i, [x, z, 0]); moved = abs(st[0] - x) + abs(st[1] - z)
                        st[2] = st[2] + 1 if moved < 50 else 0; st[0], st[1] = x, z
                time.sleep(0.25)
        s.record("traffic", detail="%d car samples, %d above y 400 (ramps / decks), longest standstill up there %d samples" % (
            total, lifted, max([v[2] for v in stuck.values()] or [0])))

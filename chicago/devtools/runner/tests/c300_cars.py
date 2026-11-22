"""C300 (Infrastructure #96, user 10.11. probe 45 Las Vegas night + Extra draw: "the cars weirdly render in and follow the POV
when driving closer ... gaps in the distance where holes show up"): level STARTS at a spot (package CHI_START_<CITY>, as
c234_spots), the car posed to HDG degrees, then PHASES (default "stop:6,drive:8,stop:6,drive:8"): per 0.5 s one screenshot
+ every car's position in the camera frame (fwd / side / up from the camera position 0x8009D768 and the player's heading),
magenta px (holes; NOMAGENTA=1 = the normal frame). Writes c300.json; thumbs.png = contact sheet of SHEET shots.
Env: CITY (vegas), SPOT=x,z (Driver 1 units, default the user's snapshot), HDG (deg, 44), NIGHT=1, PHASES, SHEET (12),
RUNNER_XDRAW=1 (Extra draw), PROBE (default 'd2 cities 45'); A/B via shell CHI_* switches."""
import importlib.util, json, math, os, struct, sys, time
from pathlib import Path
from runner import session as _session
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 45")
_spec = importlib.util.spec_from_file_location("c234_sweep_mod", str(Path(__file__).with_name("c234_sweep.py")))
sw = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(sw)
sys.path.insert(0, str(dt.CHI))
import cityprofile                                             # noqa: E402

KEY = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}
CITY = os.environ.get("CITY", "vegas").lower()
_SPOT = os.environ.get("SPOT", "299355,309608" if os.environ.get("CITY", "vegas").lower() == "vegas" else "")
SX, SZ = (int(v) for v in _SPOT.split(",")) if _SPOT else (None, None)
HDG = float(os.environ.get("HDG", "44"))
NIGHT = os.environ.get("NIGHT", "1") == "1"
PHASES = [(p.split(":")[0], float(p.split(":")[1])) for p in os.environ.get("PHASES", "" if os.environ.get("HEADS") else "stop:6,drive:8,stop:6,drive:8").split(",") if p]
_start = None
if CITY in KEY and SX is not None:
    c = cityprofile.PROFILES[KEY[CITY]].centre_d2
    ox, oz = -round(c[0] * 1.32), -round(c[1] * 1.32)
    d2 = (round((SX - ox) / 1.32), round((SZ - oz) / 1.32))
    os.environ["CHI_START_" + KEY[CITY]] = "%d,%d,0" % d2
    if CITY == "chicago":
        _start = d2
ENV = _session.probe_env()
ENV.update({k: v for k, v in os.environ.items() if k.startswith("CHI_START")})
SESSION = dict(day=os.environ.get("DAY", "var_m45_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m45_chi_night.lev"),
               s4=True, dev_mode=True, env=ENV, start=_start)
CAM = 0x8009D768


def cars(s, hd):
    raw = s.ram(_session.CARS, _session.CAR_SIZE * 25)
    cx, cy, cz = struct.unpack("<3i", s.ram(CAM, 12))
    m02, m22 = struct.unpack_from("<h", raw, 8)[0], struct.unpack_from("<h", raw, 0x14)[0]   # the player car's forward (live)
    n = math.hypot(m02, m22)
    fx, fz = (m02 / n, m22 / n) if n > 1000 else (math.sin(hd), math.cos(hd))
    out = []
    for i in range(25):
        x, y, z = struct.unpack_from("<3i", raw, i * _session.CAR_SIZE + 0x18)
        if (x, y, z) == (0, 0, 0) or abs(x) > 4000000:
            continue
        dx, dz = x - cx, z - cz
        out.append(dict(i=i, fwd=round(dx * fx + dz * fz), side=round(dx * fz - dz * fx), up=cy - y, x=x, z=z, man=abs(dx) + abs(dz), ax=max(abs(dx), abs(dz))))
    return dict(cam=(cx, cy, cz), cars=out)


def run(s):
    from PIL import Image
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what="start")
    s.poke32(0x8009681C, 1)
    if os.environ.get("NOMAGENTA") != "1":
        sw.set_magenta(s)
    p = s.pos()
    hd = math.radians(HDG)
    s.pose(p[0], p[2], hd, settle=1.0)
    res, shots, k = [], [], 0
    for aw in [q for q in os.environ.get("DATA", "").split("+") if ":" in q]:   # RAM words after the start (test aid)
        s.poke32(int(aw.split(":")[0], 16), int(aw.split(":")[1], 16))
    if os.environ.get("HEADS"):                       # standing heading turn (holes): HEADS shots, no driving
        p = s.pos()
        for h in range(int(os.environ["HEADS"])):
            a = hd + 2 * math.pi * h / int(os.environ["HEADS"])
            s._write_pose(p[0], p[1], p[2], a)
            time.sleep(float(os.environ.get("SETTLE", "3")))
            sw.unsink(s)
            if os.environ.get("NOMAGENTA") != "1":
                sw.ensure_magenta(s)
            time.sleep(0.3)
            path = s.dir / ("h%02d.png" % h)
            s.d.shot(str(path))
            lo, hi, _ = sw.magenta(path)
            res.append(dict(k=h, phase="head", lo=lo, hi=hi, **cars(s, a)))
            s.record("shot", detail="%s heading %.0f magenta %d/%d" % (path.name, math.degrees(a) % 360, lo, hi))
            shots.append(path)
        s._write_pose(p[0], p[1], p[2], hd)                 # back to HDG for the phases
        time.sleep(1.0)
        s._release_pose()
    # phases: stop / drive = a screenshot per sample; watch / cruise = car samples only, a shot every SHOT_EVERY samples.
    # Pop-in = a car slot that appears (or jumps > 3000) at a point in the view cone (|side| < fwd * 0.8) closer than VIEW.
    VIEW = int(os.environ.get("VIEW", "39000"))
    prev, pops, far_cars, nsamp = {}, [], 0, 0
    every = int(os.environ.get("SHOT_EVERY", "8"))
    for name, secs in PHASES:
        t0 = time.time()
        while time.time() - t0 < secs:
            m = 0xFFFF & ~(1 << _session.BTN["cross"]) if name in ("drive", "cruise") else 0xFFFF
            s.d.cmd("set_input", buttons="0x%04X" % m)
            sw.unsink(s)
            c = cars(s, hd)
            nsamp += 1
            cur = {q["i"]: q for q in c["cars"] if q["i"]}
            for i, q in cur.items():
                inview = q["fwd"] > 500 and abs(q["side"]) < q["fwd"] * 0.8
                if inview and 27000 <= q["man"] and q["fwd"] < VIEW:
                    far_cars += 1
                o = prev.get(i)
                jumped = o is None or abs(o["x"] - q["x"]) + abs(o["z"] - q["z"]) > 3000
                if prev and jumped and inview and math.hypot(q["fwd"], q["side"]) < VIEW:
                    pops.append(dict(k=k, i=i, fwd=q["fwd"], side=q["side"], new=o is None))
            prev = cur
            shot = name in ("stop", "drive") or nsamp % every == 0
            lo = hi = -1
            path = None
            if shot:
                if os.environ.get("NOMAGENTA") != "1":
                    sw.ensure_magenta(s)
                path = s.dir / ("s%03d_%s.png" % (k, name))
                s.d.shot(str(path))
                lo, hi, _ = sw.magenta(path)
                shots.append(path)
            res.append(dict(k=k, phase=name, t=round(time.time() - t0, 2), pos=s.pos(), lo=lo, hi=hi, drawn=s.word(0x800973B4), **c))
            if shot:
                near = [q for q in c["cars"] if q["i"] and -800 < q["fwd"] < 900 and abs(q["side"]) < 700]
                s.record("shot", detail="%s %s pos %s magenta %d/%d near-camera cars %s" % (
                    path.name, name, s.pos()[::2], lo, hi, [(q["i"], q["fwd"], q["side"]) for q in near]))
            k += 1
            time.sleep(0.4 if shot else 0.15)
        s.release()
    s.record("cars", detail="%d samples: %d car-samples in view beyond Manhattan 27000 (< %d ahead); %d pop-ins in view: %s" % (
        nsamp, far_cars, VIEW, len(pops), [(q["i"], q["fwd"], q["side"]) for q in pops[:12]]))
    (s.dir / "c300.json").write_text(json.dumps(res))
    n = min(len(shots), int(os.environ.get("SHEET", "12")))
    pick = [shots[int(j * (len(shots) - 1) / max(1, n - 1))] for j in range(n)] if shots else []
    if pick:
        W, H = 320, 240
        sheet = Image.new("RGB", (W * 4, H * ((len(pick) + 3) // 4)))
        for j, q in enumerate(pick):
            sheet.paste(Image.open(q).convert("RGB").resize((W, H)), ((j % 4) * W, (j // 4) * H))
        sheet.save(s.dir / "thumbs.png")

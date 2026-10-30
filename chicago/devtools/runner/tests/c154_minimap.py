"""C154 corner minimap calibration: where the minimap shows the player against the road-fitted map position.

CITY (default havana; chicago / vegas / rio), NIGHT=1 for night. At the start and after SPOTS-1 short drives (car
stopped) it reads the map words (car stopped) (player x / z, heading, map pixel 0x80096D24 / 28, CITY 3 frame, ring
0x800BEEAC, slot table 0x8008B140), takes a native + a supersampled (screenshot_hires) screenshot and the newest GPU frame's minimap prims (tile quads tpage 12 near
the window + prims inside x 380..530, y 140..240), and writes them to minimap_<k>.json. The analysis (devtools/mapcal.py) fits the map-texel ->
screen transform from the FT4 tiles and reports the player marker's offset from the road-fitted position in map pixels.
Check: the marker sits within MAXERR (default 1.1: whole texels +-0.5 + GTE vertex truncation ~0.5 + fit) map px per axis of the road-fitted position (chicago/minimap_cal.py CAL; FIT="dx,dy"
= a plain offset instead) at every spot with minimap tiles in the capture."""
import json, math, os, struct, sys, time
from pathlib import Path

SESSION = dict(day="var_polish_chi8_day.lev", night="var_polish_chi8_night.lev", s4=True)
CITY = os.environ.get("CITY", "havana")
NIGHT = os.environ.get("NIGHT") == "1"
SPOTS = int(os.environ.get("SPOTS", "3"))
CAR = 0x8009B0A4
TOOLS = Path(__file__).resolve().parents[5] / "psxrecomp" / "tools"


def s32(v):
    return v - (1 << 32) if v >> 31 else v


def measure(s, k):
    sys.path.insert(0, str(TOOLS))
    import psx_gpu_frame as g
    # the runtime has no pause (debug 'pause' was removed): the car stands still for these reads
    car = s.ram(CAR, 0x18C)
    w = {"x": struct.unpack_from("<i", car, 0xC8)[0], "z": struct.unpack_from("<i", car, 0xD0)[0],
         "head": struct.unpack_from("<i", car, 0xF8)[0],
         "col": s32(s.word(0x80096D24)), "row": s32(s.word(0x80096D28)),
         "frame": [s32(v) for v in struct.unpack("<6I", s.ram(0x8008B080 + 72, 24))],
         "ring": list(s.ram(0x800BEEAC, 16)), "slots": list(struct.unpack("<32H", s.ram(0x8008B140, 64))),
         "night": s.word(0x80096850), "var": s.word(0x80093620) & 0xFF, "mapd2": s.word(0x80093628),
         "cal": [s32(s.word(0x80093760 + 4 * i)) for i in range(4)]}
    with g.DebugConn(port=s.port) as c:
        dump = g.capture(c)
    prims = []
    for p in dump["prims"]:
        if p["kind"] != "poly" or not p["verts"]:
            continue
        xs = [v[0] for v in p["verts"]]; ys = [v[1] for v in p["verts"]]
        # the minimap's own prims: the tile quads (tpage 12, rotated: vertices up to ~100 px outside the 400..496 x
        # 160..220 window, clipped by the draw area) and the small sprites / blips inside the window
        tile = p.get("tpage") == 12 and min(xs) >= 300 and max(xs) <= 600 and min(ys) >= 60 and max(ys) <= 320
        if tile or (min(xs) >= 380 and max(xs) <= 530 and min(ys) >= 140 and max(ys) <= 240):
            prims.append({k2: p[k2] for k2 in ("op_name", "verts", "uvs", "clut", "tpage", "colors", "func", "src", "textured")})
    w["prims"] = prims
    w["gpu_frame"] = dump["frame"]
    s.record("measure", detail="spot %d: x %d z %d head %d map %d,%d, %d prims in the minimap box" % (
        k, w["x"], w["z"], w["head"], w["col"], w["row"], len(prims)))
    s.screenshot("spot%d" % k)
    hi = s.dir / ("spot%d_hires.png" % k)          # user: verify at a higher resolution
    r = s.d.cmd("screenshot_hires", path=str(hi))   # the supersampled surface (Vulkan path; GL answers scale 1)
    w["hires"] = {"path": str(hi), "scale": r.get("scale")}
    if (r.get("scale") or 1) <= 1 and os.environ.get("DT_WINDOWED") == "1":
        try:                                         # GL window: the composed present surface (what the player sees)
            seq0 = int(s.d.cmd("present_shot_seq").get("seq", 0))
            s.d.cmd("present_shot", path=str(hi))
            t0 = time.time()
            while time.time() - t0 < 5 and int(s.d.cmd("present_shot_seq").get("seq", 0)) == seq0:
                time.sleep(0.1)
            w["hires"]["scale"] = "present"
        except Exception as e:
            w["hires"]["error"] = str(e)
    (s.dir / ("minimap_%d.json" % k)).write_text(json.dumps(w))
    return w


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    time.sleep(5.0)                                    # the HUD (minimap) appears after the start intro
    out = [measure(s, 0)]
    h0 = s.car(0)[3]
    for k in range(1, SPOTS):
        s.drive(5.0, (h0 + k * math.pi / 2 + math.pi) % (2 * math.pi) - math.pi)   # a new heading per spot (reverses when stuck)
        s.hold("square"); time.sleep(0.6); s.release()          # brake to a stop
        def still(s):
            a = s.pos(); time.sleep(0.3); b = s.pos()
            return abs(a[0] - b[0]) + abs(a[2] - b[2]) < 4
        s.wait_for(lambda: still(s), 10, "car stopped", fail=False)
        time.sleep(2.0)
        out.append(measure(s, k))
    fit = os.environ.get("FIT")                                   # "dx,dy" = a plain offset instead of minimap_cal.CAL
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
    import mapcal
    city = {"VEGAS": "VEGAS", "LASVEGAS": "VEGAS"}.get(CITY.upper(), CITY.upper())
    for k, w in enumerate(out):
        if w["prims"]:
            r = mapcal.analyse(w, city, tuple(float(v) for v in fit.split(",")) if fit else None)
            s.record("calib", detail="spot %d: %s" % (k, r["text"]))
            s.check("spot %d marker on the fitted position" % k, r["err"] <= float(os.environ.get("MAXERR", "1.1")), r["text"])

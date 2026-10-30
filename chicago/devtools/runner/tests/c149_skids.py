"""C149 skid / burnout tyre marks per car: Take a Ride in CITY (default havana; the mini = choice 0), a burnout (cross +
square held BURN s) then a hard turn, then the newest GPU frame: every primitive's issuing function (summary per function
-> skids.json, the prims of the functions named in SKIDFN with their vertices), the player's wheel positions (car +0x88..
corners, the wheel table) and a screenshot. Used to find Driver 1's skid-mark writer and to check the marks' track width
against the car's wheels (after the fix: marks within the car's track +-TOL)."""
import json, math, os, struct, sys, time
from pathlib import Path

SESSION = dict(day="var_polish_chi8_day.lev", night="var_polish_chi8_night.lev", s4=True)
CITY = os.environ.get("CITY", "havana")
NIGHT = os.environ.get("NIGHT") == "1"
BURN = float(os.environ.get("BURN", "3"))
TOOLS = Path(__file__).resolve().parents[5] / "psxrecomp" / "tools"
CAR = 0x8009B0A4


def run(s):
    sys.path.insert(0, str(TOOLS))
    import psx_gpu_frame as g
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    time.sleep(3.0)
    s.hold("cross", "square"); time.sleep(BURN)
    s.hold("cross", "left"); time.sleep(1.2)
    s.hold("square"); time.sleep(1.0)
    s.release(); time.sleep(1.5)
    car = s.ram(CAR, 0x18C)
    with g.DebugConn(port=s.port) as c:
        dump = g.capture(c)
    (s.dir / "ram.bin").write_bytes(s.d.ram_all())       # 2 MB: find the tyre-track buffer (world x / z near the car)
    funcs = {}
    for p in dump["prims"]:
        if p["kind"] != "poly":
            continue
        f = funcs.setdefault(p["func"], {"n": 0, "ops": {}, "semi": 0})
        f["n"] += 1; f["ops"][p["op_name"]] = f["ops"].get(p["op_name"], 0) + 1; f["semi"] += 1 if p.get("semi") else 0
    want = [w.lower() for w in os.environ.get("SKIDFN", "").split(",") if w]
    prims = [{k: p.get(k) for k in ("op_name", "verts", "uvs", "func", "src", "colors", "semi", "stp", "tpage", "clut", "ot")}
             for p in dump["prims"] if p["kind"] == "poly" and (p["func"].lower() in want or p.get("semi"))]
    x, z = struct.unpack_from("<i", car, 0xC8)[0], struct.unpack_from("<i", car, 0xD0)[0]
    out = {"funcs": funcs, "prims": prims, "x": x, "z": z, "head": struct.unpack_from("<i", car, 0xF8)[0],
           "car": list(struct.unpack("<99i", car[:396])), "frame": dump["frame"]}
    (s.dir / "skids.json").write_text(json.dumps(out))
    top = sorted(funcs.items(), key=lambda kv: -kv[1]["n"])[:25]
    s.record("funcs", detail=" ".join("%s:%d%s" % (k, v["n"], "s%d" % v["semi"] if v["semi"] else "") for k, v in top))
    s.screenshot("skids")

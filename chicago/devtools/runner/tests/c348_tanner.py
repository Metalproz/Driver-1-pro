"""C348 (Infrastructure #113 11.11., user probe 48): Tanner's sprites striped / wrong after getting out. Take a Ride CITY
(NIGHT=1 night; RUNNER_XDRAW=1 Extra draw), probe env (PROBE, default 'd2 cities 49'); the level starts at the first C322
spot of the city (devtest/c322/spots.json; NAMES=a,b subset), then per spot: hop + pose there (area loads / switches),
get out, stand ~50 frames, read Tanner's texture VRAM (the strip y 240..253 x 64..223, the CLUT rows 240 / 241 x 0..15, the
city spot) + a screenshot, get back in. Checks: the texture / CLUT words equal the first exit's at every exit; no
'overwritten' / 'flat colours' log line. VK=1: also a present_shot (run with DT_HIDDENVK=1 DT_RENDERER=vulkan).
Helpers (spots, hop, pose) are shared with c347_exit."""
import importlib.util, json, math, os, struct, sys, time
from pathlib import Path
import numpy as np
from runner import session as _session
dt = _session.dt
sys.path.insert(0, str(dt.CHI))
import cityprofile                                             # noqa: E402

CITY = os.environ.get("CITY", "chicago").lower()
NIGHT = os.environ.get("NIGHT") == "1"
KEY = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}
ALL = json.load(open(dt.TEST / "c322" / "spots.json"))[CITY] if CITY in KEY else []
_want = [n for n in os.environ.get("NAMES", "").split(",") if n]
SPOTS = [s for n in _want for s in ALL if s["name"] == n] if _want else ALL
if CITY in KEY:
    _c = cityprofile.PROFILES[KEY[CITY]].centre_d2
    OX, OZ = -round(_c[0] * 1.32), -round(_c[1] * 1.32)
    if CITY != "chicago" and SPOTS:
        os.environ["CHI_START_" + KEY[CITY]] = "%d,%d,%d" % (SPOTS[0]["x"], SPOTS[0]["z"], SPOTS[0]["dir"])
ENV = _session.probe_env(os.environ.get("PROBE", "d2 cities 49"))
ENV.update({k: v for k, v in os.environ.items() if k.startswith("CHI_START")})
ENV.setdefault("CHI_C204", "1")
ENV["CHI_C204_LOG"] = "1"
SESSION = dict(day=os.environ.get("DAY", "var_m49_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m49_chi_night.lev"),
               s4=True, env=ENV, start=(SPOTS[0]["x"], SPOTS[0]["z"]) if CITY == "chicago" and SPOTS else None)
VK = os.environ.get("VK") == "1"
FC, CAR0, CSZ = 0x800970D8, 0x8009B0A4, 0x18C
W_JOIN, J_FOOT = 0x80023244, 0x08008C9E
DAMAGE, PAUSE = 0x8009B220, 0x800967E8
TEXSPOT = {"chicago": (896, 192), "havana": (832, 188), "vegas": (640, 348), "rio": (576, 356)}


def s32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def frames(s, n, cap=20):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < cap:
        time.sleep(0.005)


def d1(x, z):
    return round(x * 1.32) + OX, round(z * 1.32) + OZ


def unsink(s):
    for a, v in ((0x80097004, 25), (0x800970DC, 100)):
        if s.word(a) != v:
            s.poke32(a, v)


def zero_vel(s):
    for off in range(0x40, 0x58, 4):
        for k in range(4):
            s.d.cmd("write_ram", addr="0x%08X" % (CAR0 + off + k), val=0)


def hop(s, x, z, step=40000):
    p = s.pos()
    n = int(max(abs(x - p[0]), abs(z - p[2])) // step)
    hy = max(p[1], 2500)
    for j in range(1, n + 1):
        s._write_pose(p[0] + (x - p[0]) * j // (n + 1), hy, p[2] + (z - p[2]) * j // (n + 1), 0.0)
        time.sleep(0.8)
        s.wait_world(stable_s=1.0, what="hop %d/%d" % (j, n))
        unsink(s)


def go_spot(s, sp, first=False):
    """pose the car at the C322 spot (D2 units), at rest; returns (x, y, z, dir 0..4095)"""
    import re as _re
    x, z = d1(sp["x"], sp["z"])
    head = sp["dir"] * 2 * math.pi / 4096
    if not first:
        hop(s, x, z)
    m = _re.search(r"y (-?\d+)", sp.get("surface", ""))
    gy = round(int(m.group(1)) * 1.32) + 150 if m else 300
    zero_vel(s)
    s.pose(x, z, head, y=gy, settle=1.0)
    zero_vel(s); unsink(s)
    hy = s.pos()[1]
    s._write_pose(x, hy if abs(hy - gy) < 300 else gy, z, head)
    time.sleep(0.8)
    zero_vel(s)
    s._release_pose()
    frames(s, 30)
    raw = s.ram(CAR0, 0x100)
    cx, cy, cz = struct.unpack_from("<3i", raw, 0x18)
    return cx, cy, cz, struct.unpack_from("<i", raw, 0xF8)[0] & 4095


def resume(s):
    if s.word(PAUSE):
        s.press("start", gap=1.0)
    return not s.word(PAUSE)


def log_lines(s):
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    return open(logs[-1], errors="replace").read().splitlines() if logs else []


def vram(s, x, y, w, h):
    return np.frombuffer(bytes.fromhex(s.d.cmd("vram_peek", x=x, y=y, w=w, h=h)["hex"]), dtype="<u2").reshape(h, w)


def tex(s):
    sx, sy = TEXSPOT.get(CITY, (992, 320))
    return {"strip": np.hstack([vram(s, 64, 240, 80, 14), vram(s, 144, 240, 80, 14)]), "clut": vram(s, 0, 240, 16, 2),
            "spot": vram(s, sx, sy, 32, 64)}


def tap(s, *b, n=4):
    """press until the game's recorded pad (0x8009705C) has the buttons, then n game frames (c204_onfoot's rule)"""
    bits = {"up": 0x1000, "triangle": 0x10, "cross": 0x40, "square": 0x80}
    want = sum(bits.get(x, 0) for x in b)
    s.hold(*b)
    t = time.time()
    while (s.word(0x8009705C) & want) != want and time.time() - t < 3.0:
        time.sleep(0.005)
    frames(s, n)
    s.release()


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what=CITY); time.sleep(1.5)
    s.poke32(0x8009681C, 1)                                   # invincibility (test aid)
    vk = None
    if VK:
        spec = importlib.util.spec_from_file_location("vk", str(Path(__file__).with_name("c198_vk_smoke.py")))
        vk = importlib.util.module_from_spec(spec); spec.loader.exec_module(vk)
    ref, bad, outs = None, [], 0
    spots = SPOTS or [{"name": "d1_%d" % j, "d1drive": j} for j in range(int(os.environ.get("LOOPS", "3")))]
    for i, sp in enumerate(spots):
        if not resume(s):
            s.record("menu up", ok=False, detail="before %s" % sp["name"]); break
        try:
            if "d1drive" in sp:                               # a Driver 1 city (no C322 spots): drive on a few seconds
                if i:
                    s.drive(4.0, s.car(0)[3]); s.hold("square"); frames(s, 40); s.release(); frames(s, 30)
            else:
                go_spot(s, sp, first=(i == 0))
        except Exception as e:
            s.record("spot %s" % sp["name"], ok=False, detail="%s: %s" % (type(e).__name__, str(e)[:150]))
            s.release(); s._release_pose(); continue
        tap(s, "up", "triangle")
        frames(s, 50)
        foot = s.word(W_JOIN) == J_FOOT
        t = tex(s)
        tag = "%s_%s_%s" % (CITY, sp["name"], "night" if NIGHT else "day")
        s.screenshot(tag)
        if vk:
            vk.present_shot(s, tag)
        if foot:
            outs += 1
            if ref is None:
                ref = t; np.savez(str(s.dir / "tex_ref.npz"), **t)
            else:
                d = {k: int((t[k] != ref[k]).sum()) for k in ("strip", "clut")}
                if any(d.values()):
                    bad.append(sp["name"]); np.savez(str(s.dir / ("tex_%s.npz" % sp["name"])), **t)
                s.record("tex " + sp["name"], ok=not any(d.values()), detail="differing words %s" % d)
        s.record("exit " + sp["name"], ok=foot, detail="on foot %s at %s region %d" % (foot, s.pos(), s.word(_session.REGION)))
        if foot:
            tap(s, "triangle"); frames(s, 70)
    ev = [l.split("personal: ", 1)[-1] for l in log_lines(s) if "C204 Tanner" in l and ("VRAM" in l or "CLUT" in l or "uploaded" in l)]
    s.record("texture events", detail=" | ".join(ev[-8:]))
    s.check("got out at most spots", outs >= max(1, len(spots) * 2 // 3), "%d of %d" % (outs, len(spots)))
    s.check("Tanner texture equal at every exit", not bad, "spots with other words: %s" % bad)
    s.check("no overwrite / flat colours", not any("overwritten" in e or "flat colours" in e for e in ev), str(ev[-4:]))
    s.check("alive", s.alive())

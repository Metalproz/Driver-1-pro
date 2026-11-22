"""C273 / C279-C282 car visuals probe (Infrastructure #83, user probe 45 review 09.11.). Take a Ride CITY (NIGHT=1, WX=n
weather row), car list entry CAR or the pack file CARFILE (e.g. d2_havana_m09; empty = the city's own car), probe-45
package env (PROBE, default 'd2 cities 45'; shell CHI_* win). Per run: a chase shot ('car'), the reflection words
(first pair page 0x800974B4, its tpage / CLUT 0, car colour 0x800971A0, night flag), one GPU frame: the reflection
prims (FUN_8003DF94 semi FT3 = the env pass) and body prims of car 0 (count, colour, tpage, clut, uv box), the env
texture (pair page texture 0, u/v 0..127 with its CLUT) decoded to env.png; ROT=n: n camera-side shots while turning.
ONFOOT=1: get out (UP + TRIANGLE) and shoot Tanner (C279 shadow), DUSK etc. via WX. Read-only (no game state written)."""
import glob, json, os, struct, sys, time

import importlib.util
from pathlib import Path

HERE = Path(__file__).resolve().parent
CITY = os.environ.get("CITY", "miami")
NIGHT = os.environ.get("NIGHT") == "1"
TOOLS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "..", "..", "psxrecomp", "tools")
sys.path.insert(0, str(HERE.parent.parent))
from runner import session as _session  # noqa: E402

_pr = json.load(open(HERE.parents[3] / "probes.json", encoding="utf-8"))
_pe = _pr[os.environ.get("PROBE", "d2 cities 45")]
ENV = _session.probe_env(os.environ.get("PROBE", "d2 cities 45"))
SESSION = dict(day=os.path.basename(_pe["lev"]), night=os.path.basename(_pe["night"]), s4=True, env=ENV)
if os.environ.get("START"):                         # the level STARTS at this Driver 2 point (package start, x,z)
    SESSION["start"] = tuple(int(v) for v in os.environ["START"].split(","))
FC = 0x800970D8


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 10:
        time.sleep(0.005)


def car_entry(s, name):
    idx = glob.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / "cars" / "index.bin"))
    b = open(idx[0], "rb").read()
    n = struct.unpack_from("<I", b, 4)[0]
    for i in range(n):
        f = b[8 + 84 * i: 40 + 84 * i].split(b"\0")[0].decode("latin-1")
        if f.startswith(name):
            return i + 1, b[40 + 84 * i: 88 + 84 * i].split(b"\0")[0].decode("latin-1")
    raise RuntimeError("no pack %s" % name)


def vram(s, x, y, w, h):
    out = bytearray()
    for yy in range(y, y + h, 128):
        hh = min(128, y + h - yy)
        rows = [bytearray() for _ in range(hh)]
        for xx in range(x, x + w, 128):
            ww = min(128, x + w - xx)
            b = bytes.fromhex(s.d.cmd("vram_peek", x=xx, y=yy, w=ww, h=hh)["hex"])
            for r in range(hh):
                rows[r] += b[r * 2 * ww:(r + 1) * 2 * ww]
        for r in rows:
            out += r
    return bytes(out)


def c15(v):
    return ((v & 31) << 3, ((v >> 5) & 31) << 3, ((v >> 10) & 31) << 3)


def env_png(s, tpage, clut, path):
    """pair page texture 0 (u, v 0..127) with CLUT `clut` -> PNG (plus mean colour)"""
    from PIL import Image
    tx, ty, depth = (tpage & 15) * 64, ((tpage >> 4) & 1) * 256, (tpage >> 7) & 3
    cx, cy = (clut & 63) * 16, clut >> 6
    ncl = 16 if depth == 0 else 256
    cl = struct.unpack("<%dH" % ncl, vram(s, cx, cy, ncl, 1))
    wv = 32 if depth == 0 else 64 if depth == 1 else 128
    raw = vram(s, tx, ty, wv, 128)
    im = Image.new("RGB", (128, 128)); px = im.load(); acc = [0, 0, 0]; n = 0; stp = 0
    for v in range(128):
        for u in range(128):
            if depth == 0:
                w = struct.unpack_from("<H", raw, 2 * (v * wv + u // 4))[0]; c = cl[(w >> (4 * (u & 3))) & 15]
            elif depth == 1:
                w = struct.unpack_from("<H", raw, 2 * (v * wv + u // 2))[0]; c = cl[(w >> (8 * (u & 1))) & 255]
            else:
                c = struct.unpack_from("<H", raw, 2 * (v * wv + u))[0]
            px[u, v] = c15(c)
            if c:
                rgb = c15(c); acc = [a + b for a, b in zip(acc, rgb)]; n += 1
            stp += c >> 15
    im.resize((256, 256), Image.NEAREST).save(path)
    return [round(a / max(n, 1), 1) for a in acc], n, stp


def frame_stats(s, label):
    sys.path.insert(0, os.path.abspath(TOOLS))
    import psx_gpu_frame as g
    conn = g.DebugConn(port=s.port)
    dump = g.capture(conn, label=label)
    g.save_dump(dump, str(s.dir / ("frame_%s.json" % label)))
    out = {}
    for p in dump["prims"]:
        f = p.get("func")
        fn = f if isinstance(f, str) else ("0x%08X" % f if f is not None else "?")
        key = "%s %s%s" % (str(fn).upper().replace("0X", "0x"), p.get("op_name", ""), "+s" if p.get("semi") else "")
        d = out.setdefault(key, {"n": 0, "col": {}, "clut": {}, "tpage": {}})
        d["n"] += 1
        c = p["colors"][0] if p.get("colors") else None
        d["col"][str(c)] = d["col"].get(str(c), 0) + 1
        if p.get("clut") is not None:
            d["clut"][str(p.get("clut"))] = d["clut"].get(str(p.get("clut")), 0) + 1
        if p.get("tpage") is not None:
            d["tpage"][str(p.get("tpage"))] = d["tpage"].get(str(p.get("tpage")), 0) + 1
    for k, d in out.items():
        for kk in ("col", "clut", "tpage"):
            d[kk] = dict(sorted(d[kk].items(), key=lambda kv: -kv[1])[:4])
    return out


def run(s):
    carfile = os.environ.get("CARFILE", "")
    car, cname = (car_entry(s, carfile) if carfile else (int(os.environ.get("CAR", "0")), "own"))
    path = "take_a_ride/%s%s/car=%d" % (CITY, "/night" if NIGHT else "", car)
    wx = int(os.environ.get("WX", "0"))
    if wx:
        path = "take_a_ride/%s%s/wx=%d/car=%d" % (CITY, "/night" if NIGHT else "", wx, car)
    s.menu(path)
    s.wait_world(what=CITY); time.sleep(2.0)
    pg = s.word(0x800974B4)
    tp = s.word(0x80086F30 + 2 * pg) & 0xFFFF
    cl = s.word(0x80087030 + 64 * pg) & 0xFFFF
    s.record("words", detail="car %d (%s) page %d tpage %04X clut0 %04X carcol %06X nightflag %d look %d model0 %08X polys %d" % (
        car, cname, pg, tp, cl, s.word(0x800971A0) & 0xFFFFFF, s.word(0x80096850), s.word(0x8009789C), s.word(0x800A1AB0),
        struct.unpack("<H", s.ram(s.word(0x800A1AB0) + 0xE, 2))[0] if s.word(0x800A1AB0) else -1))
    s.record("C273 env pass word", detail="K147 s0 word 0x8008A67C = %08X (24100001 = Driver 1's pass, 24100000 = off)" % s.word(0x8008A67C))
    s.record("C273R sky env", detail="page-index word 0x8003A474 = %08X (2404007E = sky page 126), UV words %08X %08X %08X, tpage[126] %04X clut[126] %04X, sky tpage %04X clut[4] %04X" % (
        s.word(0x8003A474), s.word(0x8003BADC), s.word(0x8003BAF8), s.word(0x8003BB70), s.word(0x80086F30 + 252) & 0xFFFF,
        s.word(0x80087030 + 126 * 64) & 0xFFFF, s.word(0x800974F8) & 0xFFFF, s.word(0x800BDD28) & 0xFFFF))
    if os.environ.get("MODELGROUPS") == "1":             # C273 r3: each resident model's group lists + its normals
        for m in range(6):
            g = struct.unpack("<15I", s.ram(0x800A1078 + 0x3C * m, 60))
            cm = s.word(0x800A1AB0 + 4 * m)
            nn = struct.unpack("<H", s.ram(cm + 0xA, 2))[0] if cm else -1
            nv = struct.unpack("<H", s.ram(cm + 0xC, 2))[0] if cm else -1
            s.record("group %d" % m, detail="counts %s ptrs %s verts %08X | clean %08X normals %d verts %d nptr %08X" % (
                [g[k] for k in (0, 2, 4, 6, 8, 10, 12)], ["%08X" % g[k] for k in (1, 3, 5, 7, 9, 11, 13)], g[14], cm, nn, nv,
                s.word(cm + 0x1C) if cm else 0))
    s.screenshot("car")
    try:
        mean, n, stp = env_png(s, tp, cl, str(s.dir / "env.png"))
        s.record("env texture", detail="mean %s over %d texels, stp %d" % (mean, n, stp))
    except Exception as e:
        s.record("env texture", ok=False, detail=str(e))
    if os.environ.get("FRAME", "1") == "1":
        st = frame_stats(s, "chase")
        keep = {k: v for k, v in st.items() if any(f in k.upper() for f in ("3DF94", "3E244", "2B9BC", "2B560", "4449C", "2ADEC", "3B748"))}
        s.record("prims", detail=json.dumps(keep)[:1500])
    if os.environ.get("NOREFL") == "1":            # A/B: the env pass' intensity table 0 (no reflection), then restored
        tab = s.ram(0x800BC7AC, 256)
        for k in range(64):
            s.poke32(0x800BC7AC + 4 * k, 0)
        frames(s, 4); s.screenshot("car_norefl")
        for k in range(64):
            s.poke32(0x800BC7AC + 4 * k, struct.unpack_from("<I", tab, 4 * k)[0])
        frames(s, 2)
    if float(os.environ.get("DRIVE", "0")) > 0:     # drive up behind traffic (C281: the own beam under the car ahead)
        s.hold("cross"); time.sleep(float(os.environ["DRIVE"])); s.release()
    ab = os.environ.get("CHI_C281_ABFILE")
    if os.environ.get("PAUSE") == "1":             # a frozen scene for A/B pairs (Driver 1 keeps drawing it under the menu)
        time.sleep(float(os.environ.get("PAUSE_AFTER", "0.5"))); s.press("start", gap=1.0)
    for k in range(int(os.environ.get("SHOTS", "0"))):   # standing / coasting: traffic in a beam (C281)
        time.sleep(float(os.environ.get("SHOTGAP", "1.0")))
        if ab:                                       # A/B pair a few frames apart (the plugin reads the file every 8 vblanks)
            if os.path.exists(ab): os.remove(ab)
            frames(s, 10); s.screenshot("wait%02d_off" % k)
            open(ab, "w").close(); frames(s, 10); s.screenshot("wait%02d_on" % k)
        else:
            s.screenshot("wait%02d" % k)
    for k in range(int(os.environ.get("ROT", "0"))):
        s.hold("left", "cross"); frames(s, 18); s.release(); frames(s, 20)
        s.screenshot("rot%d" % (k + 1))
    if os.environ.get("ONFOOT") == "1":
        s.hold("up", "triangle"); frames(s, 3); s.release(); frames(s, 60)
        s.screenshot("onfoot")
        ab = os.environ.get("CHI_C281_ABFILE")
        if ab:                                       # C281 A/B in the same scene: the plugin reads the file every 8 vblanks
            for k in range(3):
                if os.path.exists(ab): os.remove(ab)
                frames(s, 12); s.screenshot("ab%d_off" % k)
                open(ab, "w").close(); frames(s, 12); s.screenshot("ab%d_on" % k)
        s.hold("cross"); frames(s, 25); s.release(); frames(s, 10)
        s.screenshot("onfoot2")
    s.check("alive", s.alive())

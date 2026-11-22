"""C343 (Infrastructure #110) test aid: at SPOT (x,z,hdg) in Pro Take a Ride Miami, read Extra draw's object list of a frame
(XLIST 0x8009340C, entries -> cell objects {x, y, z, stamp, yang, type}) and the model table (0x9F000000, 2048 entries):
per drawn type its count, nearest distance and whether the table entry is a placeholder (size word 0) / an instance.
Writes objlist.json. Env: SPOT, PROBE, RUNNER_XDRAW=1, CHI_* for A/B."""
import importlib.util, json, math, os, struct, time, collections
from pathlib import Path
from runner import session as _session
os.environ.setdefault("PROBE", "d2 cities 49")
_spec = importlib.util.spec_from_file_location("c234_sweep_mod", str(Path(__file__).with_name("c234_sweep.py")))
sw = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(sw)
SESSION = dict(day="var_m49_chi_day.lev", night="var_m49_chi_night.lev", s4=True, dev_mode=True, env=_session.probe_env())
SPOT = tuple(float(v) for v in os.environ.get("SPOT", "-58508,421164,-107").split(","))


def run(s):
    s.menu("take_a_ride/miami"); s.wait_world(what="start")
    s.poke32(0x8009681C, 1)
    x, z, h = int(SPOT[0]), int(SPOT[1]), math.radians(SPOT[2])
    sw.walk_to(s, x, z)
    s.pose(x, z, h, y=2500, settle=1.5)
    time.sleep(3)
    s.screenshot("spot")
    tab = struct.unpack("<2048I", s.ram(0x9F000000, 8192))
    lst = s.word(0x8009340C)
    stamp = s.ram(0x8009707C, 1)[0]
    raw = s.ram(lst, 4096 * 4)
    seen = collections.defaultdict(lambda: [0, 1e18])
    cam = struct.unpack("<3i", s.ram(0x8008A8F0, 12))
    n = 0
    for i in range(4096):
        p = struct.unpack_from("<I", raw, 4 * i)[0]
        if not p:
            break
        rec = s.ram(0x80000000 | (p & 0x1FFFFF), 16)
        ox, oy, oz, st, yang, typ = struct.unpack("<iiiBBH", rec)
        n += 1
        d = math.hypot(ox - cam[0], oz - cam[2])
        e = seen[typ]; e[0] += 1; e[1] = min(e[1], d)
    out = []
    for typ, (c, d) in sorted(seen.items()):
        mp = tab[typ] if typ < 2048 else 0
        size = struct.unpack("<i", s.ram(mp - 4, 4))[0] if mp else None
        hdr = s.ram(mp, 16) if mp else b""
        inst = struct.unpack_from("<h", hdr, 4)[0] if hdr else None
        nv = struct.unpack_from("<H", hdr, 0xC)[0] if hdr else None
        out.append(dict(type=typ, count=c, near=round(d), ptr="%08x" % mp, size=size, inst=inst, nv=nv))
    (s.dir / "objlist.json").write_text(json.dumps(dict(n=n, stamp=stamp, cam=cam, types=out,
        table_653_661=["%08x" % tab[i] for i in range(645, 662)]), indent=0))
    sus = [o for o in out if o["size"] == 0 or o["type"] >= 653]
    s.record("objlist", detail="%d objects, %d types; placeholder / new types: %s" % (n, len(out), sus))

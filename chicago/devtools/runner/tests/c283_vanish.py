"""C283 (Infrastructure #85, user 09.11. probe 45: "buildings disappear at certain angles in the Driver 2 cities while inside
render distance"): heading-rotation vanish check. Take a Ride CITY, walk (c234_sweep hops) to each point (POINTS "x,z;x,z" or
N random road tiles, SEED), then turn the camera in HEADS steps (default 32) and per heading: screenshot (magenta clear: holes),
the GP0 stream of one finished frame (psxrecomp tools/psx_gpu_frame: every polygon the GPU rejects for size = a triangle
wider than 1023 or taller than 511 px, the PS1 rule the runtime applies; counted per issuing function), primitive-buffer peak.
Optional A/B per heading: VARIANTS="name=addr:word+addr:word;..." code / data pokes (restored after the shot), 'base' = none.
Writes vanish.json + thumbnails (sheet per point). Env: CITY, NIGHT, POINTS, N (6), SEED (1), HEADS (32), VARIANTS, KEEPGP0=1
(keep the per-heading frame dumps), RUNNER_XDRAW=1 (Extra draw; then the _xd levels via the probe env)."""
import importlib.util, json, math, os, sys, time
from pathlib import Path
from runner import session as _session
os.environ.setdefault("PROBE", "d2 cities 45")
_spec = importlib.util.spec_from_file_location("c234_sweep_mod", str(Path(__file__).with_name("c234_sweep.py")))
sw = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(sw)
_spec2 = importlib.util.spec_from_file_location("c255_sweep_mod", str(Path(__file__).with_name("c255_sweep.py")))
s255 = importlib.util.module_from_spec(_spec2); _spec2.loader.exec_module(s255)
CITY = sw.CITY
SESSION = sw.SESSION
HEADS = int(os.environ.get("HEADS", "32"))
TOOLS = Path(__file__).resolve().parents[5] / "psxrecomp" / "tools"


def parse_variants(spec):
    out = []
    for part in [p for p in (spec or "").split(";") if p]:
        name, _, words = part.partition("=")
        out.append((name, [(int(a, 16), int(w, 16)) for a, w in (q.split(":") for q in words.split("+") if ":" in q)]))
    return out


def tri_big(v, a, b, c):
    xs, ys = (v[a][0], v[b][0], v[c][0]), (v[a][1], v[b][1], v[c][1])
    return max(xs) - min(xs) > 1023 or max(ys) - min(ys) > 511


def gp0_stats(port, keep=None):
    sys.path.insert(0, str(TOOLS))
    import psx_gpu_frame as pg
    with pg.DebugConn("127.0.0.1", port, 20) as conn:
        span = conn.ring_span()
        dump = None
        for f in range(span["newest"] - 1, span["newest"] - 6, -1):     # 30 fps: every other vblank frame draws nothing
            d = pg.capture(conn, frame=f, count=65536, verify_ring=False)
            if dump is None or sum(p["kind"] == "poly" for p in d["prims"]) > sum(p["kind"] == "poly" for p in dump["prims"]):
                dump = d
    rej, polys, byfunc, big = 0, 0, {}, []
    for p in dump["prims"]:
        if p["kind"] != "poly" or len(p["verts"]) < 3:
            continue
        polys += 1
        v = p["verts"]
        n = sum(tri_big(v, *t) for t in ([(0, 1, 2)] if len(v) == 3 else [(0, 1, 2), (2, 1, 3)]))
        if n:
            rej += n
            byfunc[p["func"]] = byfunc.get(p["func"], 0) + n
            if len(big) < 12:
                big.append(dict(func=p["func"], ra=p["ra"], ot=p["ot"], v=v))
    if keep:
        pg.save_dump(dump, str(keep))
    return dict(polys=polys, rej=rej, byfunc=byfunc, ex=big, packets=dump["raw_count"])


def run(s):
    from PIL import Image
    if os.environ.get("PATCH"):                          # code pokes once the city list shows (no 3D drawn; c255_sweep #72)
        wl = s.wait_city_list
        def wait_then_patch(*a, **k):
            r = wl(*a, **k)
            s255.pokes(s, os.environ.get("PATCH")); s.record("patch", detail="(city list) %d words" % os.environ["PATCH"].count(":"))
            s.wait_city_list = wl
            return r
        s.wait_city_list = wait_then_patch
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if sw.NIGHT else ""))
    s.wait_world(what="start")
    s255.pokes(s, os.environ.get("DATA"))
    if os.environ.get("PATCH"):                          # read the hooks back
        bad = [aw for aw in os.environ["PATCH"].split("+") if ":" in aw and s.word(int(aw.split(":")[0], 16)) != int(aw.split(":")[1], 16)]
        s.record("patch check", ok=not bad, detail="%d words differ: %s" % (len(bad), bad[:4]))
    sw.set_magenta(s)
    s.poke32(0x8009681C, 1)
    if os.environ.get("POINTS"):
        pts = [tuple(int(v) for v in q.split(",")) for q in os.environ["POINTS"].split(";") if q]
    else:
        s255.N = int(os.environ.get("N", "6"))
        pts = s255.order(s.pos()[::2], s255.pick(s255.road_tiles(sw.level_path())))
    variants = [("base", [])] + parse_variants(os.environ.get("VARIANTS"))
    addrs = sorted({a for _n, ws in variants for a, _w in ws})
    thumbs = s.dir / "thumbs"; thumbs.mkdir(exist_ok=True)
    res = []
    for i, (x, z) in enumerate(pts):
        try:
            sw.walk_to(s, x, z)
            s.pose(x, z, 0.0, settle=0.5)
            sw.unsink(s)
        except _session.StepFailed as e:
            res.append(dict(i=i, x=x, z=z, fail=str(e)[:120]))
            if s.p.poll() is not None:
                break
            continue
        pos = s.pos()
        orig = {a: s.word(a) for a in addrs}
        shots = []
        for h in range(HEADS):
            for name, ws in variants:
                for a in addrs:
                    s.poke32(a, orig[a])
                for a, w in ws:
                    s.poke32(a, w)
                s._write_pose(pos[0], pos[1], pos[2], 2 * math.pi * h / HEADS)
                time.sleep(0.7)
                s._release_pose()
                sw.unsink(s); sw.ensure_magenta(s); time.sleep(0.3)
                tag = "p%02d_h%02d_%s" % (i, h, name)
                path = s.dir / (tag + ".png")
                s.d.shot(str(path))
                lo, hi, _ = sw.magenta(path)
                import numpy as np
                arr = np.asarray(Image.open(path).convert("RGB")).astype(int)
                if name == "base":
                    base_arr = arr
                    diff = 0
                else:                                        # pixels that differ from the base shot (HUD strip excluded)
                    dd = (np.abs(arr - base_arr).sum(axis=2) > 60)
                    dd[int(dd.shape[0] * 0.88):, :] = False
                    diff = int(dd.sum())
                try:
                    g = gp0_stats(s.port, s.dir / (tag + ".gp0.json") if os.environ.get("KEEPGP0") == "1" else None)
                except Exception as e:                       # noqa: BLE001
                    g = dict(error=str(e)[:100])
                prim = s255.prim_peak(s, 0.2)
                if os.environ.get("VRAM") == "1":            # VRAM + main RAM at the shot (texture / CLUT checks, c256_vram's reader)
                    import numpy as _np
                    _sp = importlib.util.spec_from_file_location("c256_vram_mod", str(Path(__file__).with_name("c256_vram.py")))
                    _vm = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(_vm)
                    _np.save(str(s.dir / (tag + ".vram.npy")), _vm.vram(s))
                    (s.dir / (tag + ".ram")).write_bytes(s.ram(0x80000000, 0x200000))
                Image.open(path).convert("RGB").resize((256, 120)).save(thumbs / (tag + ".png"))
                if lo <= 150 and hi <= 600 and not g.get("rej") and diff < 3000 and len(variants) == 1:
                    os.remove(path)
                shots.append(dict(h=h, v=name, lo=lo, hi=hi, prim=prim, diff=diff, **g))
        for a in addrs:
            s.poke32(a, orig[a])
        res.append(dict(i=i, x=pos[0], y=pos[1], z=pos[2], shots=shots))
        (s.dir / "vanish.json").write_text(json.dumps(dict(city=CITY, night=sw.NIGHT, res=res)))
        if s.p.poll() is not None:
            break
    (s.dir / "vanish.json").write_text(json.dumps(dict(city=CITY, night=sw.NIGHT, res=res)))
    done = [r for r in res if "shots" in r]
    nrej = sum(1 for r in done for q in r["shots"] if q.get("rej"))
    s.record("summary", detail="%d points, %d searched, %d of %d shots with GPU size rejects"
             % (len(pts), len(done), nrej, sum(len(r["shots"]) for r in done)))

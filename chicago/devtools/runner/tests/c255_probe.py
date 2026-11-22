"""C255 (Infrastructure #71 08.11.): A/B code-poke probe at one spot. Take a Ride CITY, walk (c234_sweep hops) to POINT "x,z",
magenta background clear, then for each heading in HEADS ("0,1,2,3" = quarter turns) and each variant in VARIANTS
("name=addr:word+addr:word;name2=...", 'base' = no pokes): restore the original words, write the variant's words (code words run
in the interpreter at once), re-pose, screenshot, magenta px below / above the middle. Reads every poked word back. probe.json."""
import importlib.util, json, math, os, time
from pathlib import Path
from runner import session as _session
os.environ.setdefault("PROBE", "d2 cities 44")
_spec = importlib.util.spec_from_file_location("c234_sweep_mod", str(Path(__file__).with_name("c234_sweep.py")))
sw = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(sw)
CITY = sw.CITY
SESSION = sw.SESSION


def parse(spec):
    out = []
    for part in [p for p in (spec or "").split(";") if p]:
        name, _, words = part.partition("=")
        out.append((name, [(int(a, 16), int(w, 16)) for a, w in (q.split(":") for q in words.split("+") if ":" in q)]))
    return out


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if sw.NIGHT else ""))
    s.wait_world(what="start")
    for aw in [q for q in os.environ.get("DATA", "").split("+") if ":" in q]:
        a_, w_ = aw.split(":"); s.poke32(int(a_, 16), int(w_, 16))
    sw.set_magenta(s)
    s.poke32(0x8009681C, 1)
    x, z = (int(v) for v in os.environ["POINT"].split(","))
    sw.walk_to(s, x, z)
    s.pose(x, z, 0.0, settle=0.5)
    sw.unsink(s)
    pos = s.pos()
    variants = [("base", [])] + parse(os.environ.get("VARIANTS"))
    addrs = sorted({a for _n, ws in variants for a, _w in ws})
    orig = {a: s.word(a) for a in addrs}
    res = []
    for h in [int(v) for v in os.environ.get("HEADS", "0,1,2,3").split(",")]:
        for name, ws in variants:
            for a in addrs:
                s.poke32(a, orig[a])
            for a, w in ws:
                s.poke32(a, w)
            back = {"%08X" % a: "%08X" % s.word(a) for a, _w in ws}
            s._write_pose(pos[0], pos[1], pos[2], 2 * math.pi * h / 4)
            time.sleep(0.9)
            s._release_pose()
            sw.unsink(s); sw.ensure_magenta(s); time.sleep(0.4)
            path = s.dir / ("h%d_%s.png" % (h, name))
            s.d.shot(str(path))
            lo, hi, _ = sw.magenta(path)
            res.append(dict(h=h, v=name, lo=lo, hi=hi, back=back))
            if os.environ.get("RAMDUMP") == "1":          # #72: main RAM right after the shot (offline near-tile replay)
                (s.dir / ("h%d_%s.ram" % (h, name))).write_bytes(s.ram(0x80000000, 0x200000))
            if os.environ.get("CAPTURE") == "1":          # GP0 stream of this frame (psxrecomp tools/gpu_frame_capture.py)
                import subprocess, sys as _sys
                tools = Path(__file__).resolve().parents[5] / "psxrecomp" / "tools"
                subprocess.run([_sys.executable, str(tools / "gpu_frame_capture.py"), "--port", str(s.port), "--tag",
                                "h%d_%s" % (h, name), "--out", str(s.dir / "frames"), "--no-shot", "--frames", "4"], timeout=300)
            s.record("shot", detail="h%d %s: %d / %d %s" % (h, name, lo, hi, back))
    for a in addrs:
        s.poke32(a, orig[a])
    (s.dir / "probe.json").write_text(json.dumps(dict(city=CITY, point=[x, z], pos=list(pos), res=res)))
    s.check("alive", s.alive())

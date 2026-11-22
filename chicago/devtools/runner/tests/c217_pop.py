"""C217 (user 07.11., probe 42: "with the far distance mod sometimes there are sprites popping into the picture while
driving around, regardless of the map ... something just pops in front of the camera"): Take a Ride CITY (default ny),
Invincibility on, drive SECS s in a pattern that sweeps every heading (straight STRAIGHT s, then a hard turn TURN s, ...),
and every ~GAP s pull the newest NF GP0-ring frames and scan the primitives (own light decode: raw vertex words =
screen coordinates relative to the draw offset):
  sat  = a drawable polygon (each triangle within the GPU's 1023 x 511 limit) on the screen with a vertex at the GTE's
         saturation edge (|x| or |y| >= 1000): geometry projected from at / behind the camera plane;
  big  = a drawable polygon whose on-screen box covers >= BIG px.
Writes pop.json (per-frame counts, examples with words, OT slot, prim address) and keeps the raw ring entries of up to
KEEP flagged frames (frames/*.json, for gpu_frame_layers). NIGHT=1: night. RUNNER_XDRAW=1: Extra draw on.
The counts compare Extra draw on / off and CHI_C217 on / off; they do not prove a user-visible pop by themselves."""
import json, math, os, time
from pathlib import Path
from runner import session as _session
dt = _session.dt

CITY = os.environ.get("CITY", "ny")
SECS = float(os.environ.get("SECS", "90"))
GAP = float(os.environ.get("GAP", "1.0"))
NF = int(os.environ.get("NF", "4"))
BIG = int(os.environ.get("BIG", "6000"))
KEEP = int(os.environ.get("KEEP", "12"))
# #50: PROBE's env + run_env (RUN_ENV="K=V,.." replaces the run_env, "" = none); shell CHI_* win (session.probe_env)
_PENV = _session.probe_env(default_newest=False) if os.environ.get("PROBE") else {}
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, dev_mode=True, env=_PENV)
INV = 0x8009681C
SW, SH = 320, 256


def sx11(v):
    v &= 0x7FF
    return v - 0x800 if v & 0x400 else v


def tri_ok(p):
    xs = [v[0] for v in p]; ys = [v[1] for v in p]
    return max(xs) - min(xs) <= 1023 and max(ys) - min(ys) <= 511


def scan(entries):
    """-> list of (kind, info) for flagged polygons of one ring frame"""
    out = []
    for e in entries:
        op = int(e["op"], 16)
        if not 0x20 <= op <= 0x3F:
            continue
        w = [int(x, 16) for x in e.get("w", [])]
        quad, tex, gour = bool(op & 8), bool(op & 4), bool(op & 0x10)
        n = 4 if quad else 3
        step = 1 + (1 if tex else 0) + (1 if gour else 0)
        vs = []
        i = 1
        for k in range(n):
            if gour and k > 0:
                i += 1
            if i >= len(w):
                break
            vs.append((sx11(w[i]), sx11(w[i] >> 16)))
            i += 1 + (1 if tex else 0)
        if len(vs) < n:
            continue
        tris = [vs[:3]] + ([vs[1:4]] if quad else [])
        ok = [t for t in tris if tri_ok(t)]
        if not ok:
            continue
        xs = [v[0] for t in ok for v in t]; ys = [v[1] for t in ok for v in t]
        bx0, by0, bx1, by1 = max(0, min(xs)), max(0, min(ys)), min(SW, max(xs)), min(SH, max(ys))
        if bx1 <= bx0 or by1 <= by0:
            continue
        area = (bx1 - bx0) * (by1 - by0)
        sat = any(abs(v[0]) >= 1000 or abs(v[1]) >= 1000 for t in ok for v in t)
        if sat or area >= BIG:
            out.append(("sat" if sat else "big", {"op": "%02X" % op, "verts": vs, "area": area, "ot": e.get("ot"),
                                                  "src": e.get("src"), "tpage": (w[4] >> 16) if tex and len(w) > 4 else None,
                                                  "w": e.get("w")}))
    return out


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if os.environ.get("NIGHT") == "1" else "")); s.wait_world(what="start")
    s.poke32(INV, 1)
    time.sleep(1.0)
    if os.environ.get("START_SHOT") == "1":            # the start view (A/B of the far ring)
        time.sleep(3.0); s.screenshot("start_%s" % CITY)
    fdir = s.dir / "frames"; fdir.mkdir(exist_ok=True)
    seen, frames, kept = set(), [], 0
    t0 = time.time(); seg = 0
    straight, turn = float(os.environ.get("STRAIGHT", "3")), float(os.environ.get("TURN", "1.2"))
    live = None
    if os.environ.get("WATCH") == "1":                  # C217 test aid words (CHI_C217_LOG=1): shoot when wrapped objects land near the camera
        import glob, re
        for _ in range(20):
            for lg in sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)[-1:] + [str(s.copy_dir / "run.log")]:
                try:
                    m = re.search(r"C217 live words at 0x([0-9A-F]{8})", open(lg, encoding="utf-8", errors="replace").read())
                except OSError:
                    m = None
                if m:
                    live = int(m.group(1), 16)
            if live:
                break
            time.sleep(1)
        s.record("live", detail=hex(live) if live else "none")
    shots = []

    def watch(_s=None):
        if not live or len(shots) >= KEEP:
            return False
        try:
            mg, fc, near, wr = (s.word(live + 4 * k) for k in range(4))
        except Exception:
            return False
        if mg == 0x37313243 and near > 0 and (not shots or fc - shots[-1]["fc"] > 90):
            p = s.screenshot("near_%02d" % len(shots))
            try:
                sp = s.d.cmd("gpu_ring_stats"); nf_ = int(sp.get("newest_frame", 0))
                for f in (nf_ - 1, nf_):
                    r = s.d.cmd("gpu_frame_dump", frame=f, count=65536)
                    ents = r.get("entries", [])
                    fl = scan(ents)
                    (fdir / ("near%02d_f%d.json" % (len(shots), f))).write_text(json.dumps({"frame": f, "entries": ents}), encoding="utf-8")
            except Exception:
                fl = []
            px, py, pz = s.pos()
            shots.append({"fc": fc, "near": near, "wrapped": wr, "shot": str(p), "pos": [px, pz],
                          "heading": round(math.degrees(s.car(0)[3]) % 360), "sat": sum(1 for k, _ in fl if k == "sat")})
            s.record("near", detail=str(shots[-1]))
        return False

    while time.time() - t0 < SECS:
        # drive pattern: straight, then hard right (sweeps the heading), reverse when stuck (drive's own rule)
        if seg % 2 == 0:
            s.drive(straight, on_tick=watch)
        else:
            s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << dt.BTN["cross"]) & ~(1 << dt.BTN["right"])))
            t1 = time.time()
            while time.time() - t1 < turn:
                watch(); time.sleep(0.1)
            s.release()
        seg += 1
        if live:
            continue
        try:
            sp = s.d.cmd("gpu_ring_stats")
            newest = int(sp.get("newest_frame", 0))
        except Exception:
            continue
        for f in range(newest - NF + 1, newest + 1):
            if f in seen:
                continue
            seen.add(f)
            try:
                r = s.d.cmd("gpu_frame_dump", frame=f, count=65536)
            except Exception:
                continue
            ents = r.get("entries", [])
            npoly = sum(1 for e in ents if 0x20 <= int(e["op"], 16) <= 0x3F)
            if npoly < 50:
                continue                                  # an idle vblank (the game draws every 2nd)
            fl = scan(ents)
            px, py, pz = s.pos()
            rec = {"frame": f, "t": round(time.time() - t0, 1), "polys": npoly, "pos": [px, pz],
                   "heading": round(math.degrees(s.car(0)[3]) % 360),
                   "sat": sum(1 for k, _ in fl if k == "sat"), "big": sum(1 for k, _ in fl if k == "big"),
                   "ex": [x for _, x in fl][:6]}
            frames.append(rec)
            if rec["sat"] and kept < KEEP:
                kept += 1
                (fdir / ("f%d.json" % f)).write_text(json.dumps({"frame": f, "entries": ents}), encoding="utf-8")
    s.release()
    tot = len(frames)
    nsat = sum(1 for x in frames if x["sat"]); nbig = sum(1 for x in frames if x["big"])
    res = {"city": CITY, "night": os.environ.get("NIGHT", ""), "xdraw": os.environ.get("RUNNER_XDRAW", ""),
           "c217": os.environ.get("CHI_C217", ""), "frames": tot, "frames_sat": nsat, "frames_big": nbig,
           "sat_prims": sum(x["sat"] for x in frames), "near_shots": shots, "per_frame": frames}
    (s.dir / "pop.json").write_text(json.dumps(res, indent=0), encoding="utf-8")
    s.record("c217", detail="frames %d, with saturated drawable polygons %d (%d prims), with big polygons %d"
             % (tot, nsat, res["sat_prims"], nbig))
    s.check("alive", s.alive())

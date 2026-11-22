"""C350 (Infrastructure #135): Driver 2's mission-start black bars MEASURED IN SCREENSHOTS (not logs).

REDRIVER2 cutscene.c HandleInGameCutscene / DrawInGameCutscene: two black TILEs, 28 of 240 lines top and bottom from the
intro's frame 0, shrinking one line per frame over the last 28 frames, gone at the hand-over. The plugin's border at shown
frame f of an intro of length L: 28 for f <= L - 27, else L + 1 - f (last shown frame L - 1: 2), then released (0).

MISSION=n (default 1), FRAMES="f,f,.." (cutscene frames to hold; 'L-k' = k before the end; default
"1,100,L-30,L-20,L-10,L-3"). Each held frame: the native shot (`screenshot`, VRAM) AND the presented / supersampled shot
(`screenshot_hires`: what the Vulkan renderer shows the player) + the frame's GPU stream (black TILEs that reach the GPU).
Run it on the user's renderer: DT_HIDDENVK=1 DT_RENDERER=vulkan RUNNER_SETTINGS="renderer=\"vulkan\";geometry_correction=true;
perspective_texturing=true". Checks per frame: bar height in both shots within TOL (default 1) lines of the expected
value (rows scaled to 240), and after the hand-over no bars."""
import os, re, time, json, sys
import importlib.util
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "1"); _E.setdefault("MENU", "1")
_sp = importlib.util.spec_from_file_location("u2_mission_c350", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
ENV["CHI_U2_CUTPLAY"] = _E.get("CHI_U2_CUTPLAY", "1")
ENV["CHI_U2_CUTDIAG"] = "1"                            # (the intro length from 'U2 C350 bars frame f of n')
ENV["CHI_U2_CUTHOLD"] = _E.get("CHI_U2_CUTHOLD", "" if _E.get("FREE") == "1" else "1")   # (held from the intro's start: the first poke comes too late)
for k in [k for k in _E if k.startswith("CHI_")]:
    ENV[k] = _E[k]
SESSION = dict(day=_E.get("U2_DAY", "var_m49_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m49_chi_night.lev"), s4=True, env=ENV)
TOL = int(_E.get("TOL", "1"))
TOOLS = Path(__file__).resolve().parents[5] / "psxrecomp" / "tools"


def bars(path):
    """black rows from the top / bottom, scaled to 240 lines (sum of RGB <= 24 on every 4th pixel of the left 70 %: the
    dev-mode FPS / position box sits top right, from ~78 % of the width since the D2 / HDG / AREA lines (#162); the present surface's outermost row / column samples past the display
    area, so the edge row is judged by its neighbour)"""
    from PIL import Image
    im = Image.open(path).convert("RGB"); w, h = im.size; px = im.load()
    xs = range(4 if w > 512 else 0, int(w * 0.7), 4)
    def black(y):
        return all(sum(px[x, y]) <= 24 for x in xs)
    e = 1 if h > 240 else 0                           # (present: the edge row is not judged; it counts with its neighbour)
    def run_len(ys):
        n = 0
        for y in ys:
            if not black(y): break
            n += 1
        return n + e if n else 0
    t = run_len(range(e, h // 2))
    b = run_len(range(h - 1 - e, h // 2, -1))
    return round(t * 240 / h), round(b * 240 / h), (w, h)


def cut(s):
    st = UM.status(s)
    if not st:
        return None
    w = s.word(st["base"] + 0xA8)
    return dict(state=w & 0xFF, sub=(w >> 8) & 0xFF, frame=w >> 16, st=st)


def hold(s, f):
    UM.poke(s, UM.status(s)["base"] + 0xAC, (f + 1) & 0xFFFFFFFF)


def tiles(s):
    """the newest GPU frame's black full-width TILE / rect prims (did the bars reach the GPU)"""
    sys.path.insert(0, str(TOOLS))
    try:
        import psx_gpu_frame as g
        with g.DebugConn(port=s.port) as c:
            dump = g.capture(c)
        out = []
        for p in dump["prims"]:
            if p.get("kind") not in ("rect", "fill"):
                continue
            if (p.get("size") or [0])[0] >= 300:
                out.append({k: p.get(k) for k in ("op_name", "verts", "size", "colors", "func", "ot", "semi")})
        return out, len(dump["prims"])
    except Exception as e:
        return [{"error": str(e)}], 0


def shoot(s, name):
    """native VRAM shot + the composed present surface (what the window shows; GL / Vulkan, not headless) or, failing
    that, the supersampled surface"""
    nat = s.screenshot(name)
    hi = s.dir / ("%s_present.png" % name)
    sc = None
    if _E.get("DT_HIDDENVK") == "1" or _E.get("DT_WINDOWED") == "1":
        try:
            seq0 = int(s.d.cmd("present_shot_seq").get("seq", 0))
            s.d.cmd("present_shot", path=str(hi))
            t0 = time.time()
            while time.time() - t0 < 5 and int(s.d.cmd("present_shot_seq").get("seq", 0)) == seq0:
                time.sleep(0.05)
            sc = "present"
        except Exception as e:
            s.record("present_shot", ok=False, detail=str(e)[:160])
    if not hi.exists():
        hi = s.dir / ("%s_hires.png" % name)
        sc = s.d.cmd("screenshot_hires", path=str(hi)).get("scale")
    return nat, (hi if hi.exists() else None), sc


def free_run(s, L):
    """FREE=1: the intro plays on unheld (as the player sees it); native shots as fast as the TCP link allows, each
    with the cutscene frame read right before and after it"""
    rows = []
    t0 = time.time()
    while time.time() - t0 < 60:
        a = cut(s)
        if not a or a["state"] != 2:
            if rows: break
            time.sleep(0.02); continue
        p = s.dir / ("free_%04d.png" % a["frame"])
        s.d.shot(str(p))
        b = cut(s)
        t, bt, _ = bars(p)
        rows.append(dict(f0=a["frame"], f1=b["frame"] if b else -1, top=t, bottom=bt))
    return rows


def run(s):
    UM.menu_mission(s, UM.MISSION)
    s.wait_for(lambda: UM.status(s) is not None and UM.status(s)["mission"] == UM.MISSION, 120, "mission status block")
    nrel = sum("released" in l for l in UM.u2_log(s))
    s.wait_for(lambda: any("C350 bars frame" in l for l in UM.u2_log(s)), 60, "the intro starts")
    m = [re.search(r"bars frame \d+ of (\d+)", l) for l in UM.u2_log(s)]
    L = int([x for x in m if x][-1].group(1))
    spec = [x.strip() for x in _E.get("FRAMES", "1,100,L-30,L-20,L-10,L-3").split(",") if x.strip()]
    frames = [L - int(x[2:]) if x.startswith("L-") else int(x) for x in spec]
    s.record("intro", detail="mission %d length %d frames %s" % (UM.MISSION, L, frames))
    res = []
    if _E.get("FREE") == "1":
        rows = free_run(s, L)
        bad = [r for r in rows if r["f0"] == r["f1"] and not (min(r["top"], r["bottom"]) >= (28 if r["f0"] <= L - 27 else L + 1 - r["f0"]) - TOL)]
        s.record("free run", detail="%d shots, frames %s" % (len(rows), [(r["f0"], r["top"], r["bottom"]) for r in rows][:12]))
        s.check("bars in every unheld shot (frame stable across the shot)", rows and not bad, str(bad[:6]))
        (s.dir / "free.json").write_text(json.dumps(rows, indent=0), encoding="utf-8")
        frames = []
    for f in frames:
        hold(s, f)
        s.wait_for(lambda: (cut(s) or {}).get("frame") == f or (cut(s) or {}).get("state") == 0, 90, "cutscene frame %d" % f)
        c = cut(s)
        if c["state"] != 2:
            s.check("intro still playing at frame %d" % f, False, str({k: c[k] for k in ("state", "frame")}))
            break
        time.sleep(0.8)
        exp = 28 if f <= L - 27 else max(0, L + 1 - f)
        nat, hi, sc = shoot(s, "m%d_f%04d" % (UM.MISSION, f))
        tn, bn, _ = bars(nat)
        th, bh, wh = bars(hi) if hi else (-1, -1, None)
        tl, nprim = tiles(s)
        row = dict(frame=f, state=c["state"], expect=exp, native=(tn, bn), hires=(th, bh), hires_size=wh, scale=sc,
                   gpu_tiles=len([t for t in tl if "error" not in t]), gpu_prims=nprim, tiles=tl[:4])
        res.append(row)
        s.record("bars f%d" % f, detail="expect %d native %d/%d hires %d/%d (%s scale %s) gpu wide rects %d of %d prims" % (
            exp, tn, bn, th, bh, wh, sc, row["gpu_tiles"], nprim))
        ok_n = abs(tn - exp) <= TOL and abs(bn - exp) <= TOL
        ok_h = hi is None or (abs(th - exp) <= TOL and abs(bh - exp) <= TOL)
        # #144 C431 (CHI_C431=1): Driver 2 shows nothing before its fade (display masked to frame 5, loadview.c fade from black):
        # an intro's first frames are black from edge to edge - the bar finder then sees the whole height (D2-correct)
        if (ENV.get("CHI_C431") == "1" or _E.get("CHI_C431") == "1") and f <= 6:
            exp = "dark (C431)"
            ok_n = min(tn, bn) >= 110
            ok_h = hi is None or min(th, bh) >= 110
        s.check("bars f%d native %s" % (f, exp), c["state"] == 2 and ok_n, "native %d/%d" % (tn, bn))
        s.check("bars f%d presented %s" % (f, exp), c["state"] == 2 and ok_h, "hires %d/%d %s" % (th, bh, wh))
    hold(s, -1)
    s.wait_for(lambda: sum("released" in l for l in UM.u2_log(s)) > nrel, 120, "the intro ends (hand-over)")
    time.sleep(1.5)
    nat, hi, sc = shoot(s, "m%d_after" % UM.MISSION)
    tn, bn, _ = bars(nat); th, bh, wh = bars(hi) if hi else (-1, -1, None)
    res.append(dict(frame="after", expect=0, native=(tn, bn), hires=(th, bh)))
    s.check("no bars after the hand-over", tn <= TOL and bn <= TOL and (hi is None or (th <= TOL and bh <= TOL)),
            "native %d/%d hires %d/%d" % (tn, bn, th, bh))
    (s.dir / "bars.json").write_text(json.dumps(dict(mission=UM.MISSION, length=L, rows=res), indent=1), encoding="utf-8")

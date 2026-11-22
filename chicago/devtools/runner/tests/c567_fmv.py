"""C567 / C568 (Infrastructure #190, 20.11.): Driver 2's story FMVs - picture placement + a button press during a batch.
c351_end MODE=ladder (POS=p ladder step, RECAP=1 = as a loaded game) -> the batch starts -> every SHOTGAP s a screenshot + the
GPU's CRTC state (gpu_state: display area, h / v display range, hres) and the picture's black side bars (left / right / top /
bottom columns that stay black), up to SHOTS shots; PRESS="s,s,.." presses START at those seconds after the batch start (C568:
does one press skip the whole batch or one render?). Records the plugin's 'the batch ran N vblanks' and the next ladder answer.
No mission state written (test aid ladder start)."""
import os, time, json
import importlib.util
from pathlib import Path

_E = os.environ
_E["MODE"] = "ladder"
_sp = importlib.util.spec_from_file_location("c351_c567", Path(__file__).with_name("c351_end.py"))
C = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(C)
ENV, SESSION = C.ENV, C.SESSION


def bars(p):
    """black margins of the picture (columns / rows whose max luma stays <= 12), in screenshot pixels"""
    from PIL import Image
    im = Image.open(p).convert("L")
    w, h = im.size
    px = im.load()
    col = [max(px[x, y] for y in range(0, h, 4)) for x in range(w)]
    row = [max(px[x, y] for x in range(0, w, 4)) for y in range(h)]
    l = next((i for i, v in enumerate(col) if v > 12), w)
    r = next((i for i, v in enumerate(reversed(col)) if v > 12), w)
    t = next((i for i, v in enumerate(row) if v > 12), h)
    b = next((i for i, v in enumerate(reversed(row)) if v > 12), h)
    return dict(size=[w, h], left=l, right=r, top=t, bottom=b)


def run(s):
    C.start_story(s)
    s.wait_for(lambda: any("C355 FMV batch" in l for l in C.all_log(s)), 180, "the FMV batch starts")
    t0 = time.time()
    batch = [l for l in C.all_log(s) if "C355 FMV batch" in l][-1]
    s.record("batch", detail=batch[batch.find("C355"):][:160])
    presses = [float(x) for x in _E.get("PRESS", "").split(",") if x.strip()]
    gap, nshots = float(_E.get("SHOTGAP", "4")), int(_E.get("SHOTS", "4"))
    shots, t_next, ended = 0, 2.0, False
    while time.time() - t0 < float(_E.get("FMVSECS", "400")):
        log = C.all_log(s)
        if any("Driver 1's disc mounted again" in l for l in log):
            ended = True
            break
        el = time.time() - t0
        if presses and el >= presses[0]:
            presses.pop(0)
            s.press("start", gap=0.3)
            s.record("press", detail="START at %.1f s (vb %d)" % (el, s.d.frame()))
        if shots < nshots and el >= t_next:
            t_next += gap
            p = s.screenshot("fmv_%02d" % shots); shots += 1
            try:
                g = s.d.cmd("gpu_state")
                gs = {k: g.get(k) for k in ("display_x", "display_y", "width", "height", "h_display", "v_display", "hres1", "hres2",
                                            "depth24", "screen_offset_y")}
            except Exception as e:
                gs = {"err": str(e)}
            pb = None
            if _E.get("PRESENT") == "1":             # the composed window frame (DT_HIDDENVK=1 + DT_RENDERER=vulkan)
                hi = s.dir / ("present_%02d.png" % shots)
                try:
                    seq0 = int(s.d.cmd("present_shot_seq").get("seq", 0))
                    s.d.cmd("present_shot", path=str(hi))
                    tp = time.time()
                    while time.time() - tp < 5 and int(s.d.cmd("present_shot_seq").get("seq", 0)) == seq0:
                        time.sleep(0.05)
                    pb = bars(hi) if hi.exists() else "no file"
                except Exception as e:
                    pb = "err %s" % e
            s.record("shot %d" % shots, detail="%.1f s gpu %s bars %s present %s" % (el, json.dumps(gs), json.dumps(bars(p)), json.dumps(pb)))
        time.sleep(0.25)
    log = [l for l in C.all_log(s) if "C351" in l or "C355" in l]
    for l in log[-6:]:
        s.record("log", detail=l[-170:])
    s.check("batch ended (Driver 1's disc again)", ended, "%.0f s" % (time.time() - t0))

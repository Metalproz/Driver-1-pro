"""C327 (#103) research: the DRIVER logo's prims (GP0 ring) + its texture / CLUT VRAM on the main menu -> logo.json in the run dir."""
import json, os, struct, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import c308_stamp as C
SESSION = C.SESSION


def peek(s, x, y, w, h):
    out = []
    for yy in range(y, y + h, 128):
        hh = min(128, y + h - yy)
        row = []
        for xx in range(x, x + w, 128):
            ww = min(128, x + w - xx)
            hx = s.d.cmd("vram_peek", x=xx, y=yy, w=ww, h=hh)["hex"]
            row.append((xx, ww, struct.unpack(">%dH" % (ww * hh), bytes.fromhex(hx))))
        for r in range(hh):
            line = []
            for xx, ww, px in row:
                line += px[r * ww:(r + 1) * ww]
            out.append(line)
    return out


def run(s):
    C.wait_menu_loop(s); time.sleep(1.0); C.no_demo(s)
    f = (s.d.frame() or 0) - 2
    r = s.d.cmd("gpu_frame_dump", frame=f, count=8192)
    prims = []
    for e in r.get("entries", []):
        op, w = C._ints(e)
        if 0x2C <= op <= 0x2F and len(w) >= 9 and (w[2] >> 16) in (0x403C, 0x407C, 0x477C):
            prims.append(dict(op=op, w=w, src=e["src"]))
        if op == 0x64 and len(w) >= 4 and (w[2] >> 16) == C.STAMP_CLUT:
            prims.append(dict(op=op, w=w, src=e["src"], stamp=1))
    info = dict(prims=prims)
    for c in (0x403C, 0x407C, 0x477C):
        cx, cy = (c & 0x3F) * 16, c >> 6
        info["clut_%04X" % c] = peek(s, cx, cy, 16, 1)[0]
    for tp in (5, 6, 7):
        info["page_%d" % tp] = peek(s, (tp & 15) * 64, 0, 64, 256)
    json.dump(info, open(s.dir / "logo.json", "w"))
    s.record("logo", detail="%d prims: %s" % (len(prims), [(p["op"], [hex(x) for x in p["w"]]) for p in prims])[:2500])
    s.screenshot("menu")

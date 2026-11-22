"""C622 (#197): which menu primitives cover a screen point (default snapshot 52's block 171..217 x 283..347): GP0 ring of a
main-menu frame, every textured quad / sprite whose screen box overlaps -> tpage, CLUT, uv box, screen box."""
import os, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from c622_menu import menu_loop, SESSION  # noqa: E402,F401
BOX = [int(v) for v in os.environ.get("BOX", "171,283,217,347").split(",")]


def s16(v):
    v &= 0xFFFF
    return v - 65536 if v & 0x8000 else v


def run(s):
    menu_loop(s, 120)
    for _ in range(4):
        s.d.cmd("write_ram", addr="0x801CDE68", val=0); s.d.cmd("write_ram", addr="0x801CDE69", val=0); time.sleep(1.5)
    f = (s.d.frame() or 0) - 2
    es = s.d.cmd("gpu_frame_dump", frame=f, count=65536).get("entries") or []
    out = []
    for e in es:
        op = int(e["op"], 16); w = [int(x, 16) for x in e.get("w", [])]
        if 0x2C <= op <= 0x2F and len(w) >= 9:      # POLY_FT4: col, xy0 uv0clut, xy1 uv1tpage, xy2 uv2, xy3 uv3
            xy = [(s16(w[i]), s16(w[i] >> 16)) for i in (1, 3, 5, 7)]; uv = [(w[i] & 255, (w[i] >> 8) & 255) for i in (2, 4, 6, 8)]
            clut, tp = w[2] >> 16, w[4] >> 16
        elif 0x64 <= op <= 0x67 and len(w) >= 4:    # SPRT
            x, y = s16(w[1]), s16(w[1] >> 16); u, v = w[2] & 255, (w[2] >> 8) & 255; clut = w[2] >> 16; ww, hh = w[3] & 0xFFFF, w[3] >> 16
            xy = [(x, y), (x + ww, y + hh)]; uv = [(u, v), (u + ww, v + hh)]; tp = -1
        else:
            continue
        xs = [p[0] for p in xy]; ys = [p[1] for p in xy]
        if max(xs) < BOX[0] or min(xs) > BOX[2] or max(ys) < BOX[1] or min(ys) > BOX[3]:
            continue
        out.append("op%02X scr %s uv %s clut %04X tpage %04X pc %s" % (op, xy, uv, clut, tp & 0xFFFF, e.get("pc")))
    s.record("prims over the box", detail="frame %d, %d entries: %s" % (f, len(es), " | ".join(out)[:3000]))
    s.screenshot("menu")

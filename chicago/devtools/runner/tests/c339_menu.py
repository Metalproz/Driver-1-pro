"""C339 + C341 (Infrastructure #109, user 11.11. probe 48): the PRO stamp lower in the menu picture; stray VRAM writes into the
menu picture are not adopted by C327's rebuild (the 'glitched line' of snapshot 163234).

C339 (CHI_C339=1): the stamp's ink rows in the picture texture (VRAM pages (320, 0) + (448, 0), the patched CLUT's three reds)
  start exactly C339_DY rows lower than C327's (first ink row of c287_stamp_tex.h + 16) and end inside the picture (row < 256);
  main-menu screenshot + crop of the DRIVER / PRO corner (A/B: CHI_C339=0 run).
C341 (CHI_C341=1 + test aid CHI_C341_TEST=1: one stray 16 x 3 block at (336, 245) 90 menu frames after the first patch):
  the block must be gone from VRAM (neither the aid's values nor their remap by the C327 merge), the log names the restore;
  CHI_C341=0 (A/B): the block stays in the picture, remapped = the user's line (screen y 293..295, x 64..127).
Then Take a Ride's Driver 2 page (the snapshot's screen): screenshot + crop of the line area.
Package = probe 49's env. Run (devtools): python -m runner run c339_menu --build build-infra109 --copy infra109 --port 4410"""
import os, re, struct, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import c308_stamp as C  # noqa: E402
import c327_logo as L  # noqa: E402
from runner.session import probe_env, PAGE_TITLE  # noqa: E402

ENV = probe_env("d2 cities 49")
ENV.setdefault("CHI_C339", "1"); ENV.setdefault("CHI_C341", "1"); ENV.setdefault("CHI_C341_TEST", "1")
SESSION = dict(day="var_m49_chi_day.lev", night="var_m49_chi_night.lev", s4=True, env=ENV)
DY = 16
REDS = (0x0C72, 0x0C97, 0x14DA)
HDR = Path(__file__).resolve().parents[3] / "c287" / "c287_stamp_tex.h"


def stamp_rows():
    t = HDR.read_text()
    tex = [int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", t.split("c287_tex[")[1])]
    rows = [y for y in range(107) if any(tex[y * 52 + i] for i in range(52))]
    return rows[0], rows[-1]


def red_rows(s):
    cl0 = L.peek(s, 960, 256, 16, 1)[0]; cl1 = L.peek(s, 960, 257, 16, 1)[0]
    r0 = {i for i in range(16) if cl0[i] in REDS}; r1 = {i for i in range(16) if cl1[i] in REDS}
    p5 = L.peek(s, 320, 0, 64, 256); p7 = L.peek(s, 448, 0, 16, 256)
    rows = []
    for y in range(256):
        n = sum(1 for h in p5[y][54:] for k in range(4) if ((h >> (4 * k)) & 15) in r0)
        n += sum(1 for h in p7[y] for k in range(4) if ((h >> (4 * k)) & 15) in r1)
        if n:
            rows.append(y)
    return rows, cl0


def aid_block():
    return [(0x9DB8 ^ ((i * 0x1357) & 0xFFFF)) & 0xFFFF for i in range(48)]


def remap(block, merges):
    out = []
    for h in block:
        o = 0
        for k in range(4):
            v = (h >> (4 * k)) & 15
            o |= merges.get(v, v) << (4 * k)
        out.append(o)
    return out


def crop(src, dst, box, scale=3):
    from PIL import Image
    Image.open(src).convert("RGB").crop(box).resize(((box[2] - box[0]) * scale, (box[3] - box[1]) * scale), Image.NEAREST).save(dst)


def run(s):
    C.wait_menu_loop(s); time.sleep(2.0); C.no_demo(s)
    on39 = os.environ.get("CHI_C339", ENV.get("CHI_C339")) == "1"
    on41 = os.environ.get("CHI_C341", ENV.get("CHI_C341")) == "1"
    f0, f1 = stamp_rows()
    rows, _ = red_rows(s)
    want = (f0 + (DY if on39 else 0), f1 + (DY if on39 else 0))
    s.check("C339 stamp ink rows %d..%d in the picture (%s)" % (want + ("C339 on" if on39 else "C339 off",)),
            rows and abs(rows[0] - want[0]) <= 1 and abs(rows[-1] - want[1]) <= 1 and rows[-1] < 256,
            "red rows %s..%s (stamp tex rows %d..%d)" % (rows[0] if rows else None, rows[-1] if rows else None, f0, f1))
    p = s.screenshot("main_menu")
    crop(p, s.dir / "crop_driver_pro.png", (180, 40, 320, 190))
    # C341: the test aid fires 90 menu frames after the first patch (already past by now on a headless copy)
    time.sleep(2.0)
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    log = logs[-1].read_text(errors="replace") if logs else (s.copy_dir / "run.log").read_text(errors="replace")
    ms = re.findall(r"C327 PRO into the menu picture, page 0: merged (\d+)->(\d+) (\d+)->(\d+) (\d+)->(\d+)", log)
    m = ms[-1] if ms else None                             # the rebuild after the stray write (C341 off) merges again
    merges = {int(m[0]): int(m[1]), int(m[2]): int(m[3]), int(m[4]): int(m[5])} if m else {}
    aid = "C341 test aid: stray" in log
    blk = [h for r in L.peek(s, 336, 245, 16, 3) for h in r]
    raw, adopted = aid_block(), remap(aid_block(), merges)
    s.record("c341", detail="aid fired %s, merges %s, restore lines %d, block raw %s adopted %s" % (
        aid, merges, log.count("C341 stray VRAM write"), blk == raw, blk == adopted))
    if os.environ.get("CHI_C341_TEST", ENV.get("CHI_C341_TEST")) == "1":
        s.check("C341 test aid fired", aid, "")
        if on41:
            s.check("C341 stray block not adopted (VRAM = our clean patched picture)", blk != raw and blk != adopted
                    and "C341 stray VRAM write in the menu picture page 0" in log, "restore lines %d" % log.count("C341 stray VRAM write"))
        else:
            s.check("C341 off (A/B): the stray block is adopted by C327's rebuild (the user's line)", blk == adopted,
                    "page-0 rebuilds %d (each merges 3 more greys)" % len(ms))
    # the snapshot's screen: Take a Ride, Driver 2 page, Chicago highlighted
    s.main_to(5); s.fe_press("cross"); time.sleep(1.5); s.wait_city_list()
    s.cursor_to(7, "Driver 2 cities"); time.sleep(0.8)
    t = s.word(PAGE_TITLE); s.fe_press("cross", gap=1.0)
    s.wait_for(lambda: s.word(PAGE_TITLE) != t, 10, "page turn")
    time.sleep(1.5)
    p = s.screenshot("d2_cities")
    crop(p, s.dir / "crop_line_area.png", (40, 270, 180, 320), 4)
    blk2 = [h for r in L.peek(s, 336, 245, 16, 3) for h in r]
    if on41:
        s.check("C341 Driver 2 page: picture rows 245..247 clean", blk2 != raw and blk2 != adopted, "")

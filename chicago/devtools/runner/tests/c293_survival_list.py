"""C293 (Infrastructure #84 09.11., user probe 45: 'Survival city list: the greyed-out cities are drawn in a smaller font; same
size, still grey'). Driving Games -> Survival -> the city list (page 1, then page 2 'Driver 2 cities'). Per page: the drawn
list's row words (MENU_LIST + 16 (r + 1): +4 = font byte / flags, +12 = tint), a screenshot, and a Take a Ride list screenshot
for comparison (normal rows). DUMP=1 also saves the FRONTEND overlay (0x801C0000..0x801D8000) as frontend.bin. Checks: the
grey rows (Newtown? / Interview / Desert on page 1) use the normal rows' font (same size) and a grey style (C293 on:
font byte 0 / 1 like a normal row + the grey flag), so the rows are as tall / wide as the others in the screenshot."""
import os, struct, time
from runner import session as _session

ENV = _session.probe_env()
SESSION = dict(day="var_m45_chi_day.lev", night="var_m45_chi_night.lev", s4=True, env=ENV)
LST = 0x9F082110 + 0xC0                                    # MENU_LIST (build_package)


def rows(s, n=9):
    out = []
    for r in range(n):
        w = s.ram(LST + 16 * (r + 1), 16)
        yx, st, lab, tint = struct.unpack("<4I", w)
        if yx == 0xFFFFFFFF:
            break
        out.append((r, yx >> 16, st, tint))
    return out


def run(s):
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 4 + ["cross"]:                    # Driving Games
        s.press(b)
    time.sleep(1.5)
    for _ in range(4):                                      # Pursuit, Getaway, CTC, Trail Blazer, Survival
        s.press("down", gap=0.5)
    s.press("cross"); time.sleep(2.5)
    r1 = rows(s)
    s.record("page1", detail="type %#x rows (r, y, style, tint) %s" % (s.word(0x800967F4), [(r, y, "%X" % st, "%X" % t) for r, y, st, t in r1]))
    s.screenshot("survival_page1")
    if os.environ.get("DUMP") == "1":
        open(os.path.join(str(s.dir), "frontend.bin"), "wb").write(s.ram(0x801C0000, 0x18000))
        open(os.path.join(str(s.dir), "ovl_e.bin"), "wb").write(s.ram(0x800E0000, 0x18000))
        s.record("dump", detail="frontend.bin 0x801C0000..0x801D8000, ovl_e.bin 0x800E0000..0x800F8000")
    c293 = os.environ.get("CHI_C293", "1") != "0"                 # default ON since #84 10.11.
    grey = [x for x in r1 if (x[3] != 0xFFFFFFFF) if c293] if c293 else [x for x in r1 if x[2] & 0xFF not in (0, 1)]
    norm = [x for x in r1 if x not in grey]
    s.check("page 1 has grey rows (Interview / Desert)", len(grey) >= 2, str(grey))
    if c293:
        s.check("C293: grey rows use the rows' font 0 (same size) + a dim colour", all((st & 0xFFFF) == 0 and t != 0xFFFFFFFF
                for _r, _y, st, t in grey), str([(r, "%X" % st, "%X" % t) for r, _y, st, t in grey]))
    for k in os.environ.get("TRY", "").split(","):          # test aid: write a style word into the grey rows, screenshot
        if not k:
            continue
        v = int(k, 0)
        for r, _y, _st, _t in grey:
            s.poke32(LST + 16 * (r + 1) + 4, v)
        time.sleep(0.3)
        s.screenshot("try_%X" % v)
        s.record("try", detail="style %X -> rows now %s" % (v, [("%X" % st) for _r, _y, st, _t in rows(s)]))
    s.press("up", gap=0.6); s.press("cross"); time.sleep(2.0)   # page 2 'Driver 2 cities'
    r2 = rows(s)
    s.record("page2", detail="rows %s" % [(r, y, "%X" % st, "%X" % t) for r, y, st, t in r2])
    s.screenshot("survival_page2")
    s.check("alive", s.alive())

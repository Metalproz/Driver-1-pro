"""C206 selector pictures (Infrastructure #26 06.11.): hover all 11 Take a Ride rows (page 1: Miami, SF, LA, NY, Newtown,
Interview, Desert; page 2: Chicago, Havana, Las Vegas, Rio) and read LA2's VRAM slot (512, 0) + CLUT (960, 273): the
row's own C206 picture or LA2 (Miami / SF / NY use their own slots: LA2 restored there). Then starts a level from each
picture row (quit + reopen between them): in game the slot never holds a C206 picture (C73), and back in the list the
first row's picture is put back (repair). Package = the newest probe's env + CHI_C206=1 (all four D2 cities live).
NT=0: package without Newtown's source image (CHI_C206_NO_NEWTOWN=1: Newtown keeps LA2). GAMES=0: hover part only.
CITY=name (newtown|interview|desert|chicago|havana|vegas|rio, with --reuse after a hover run): one level start from the
title (s.menu), in-game slot checks, quit, the reopened list's first row (the chained quits of the full run stall after
Interview, whose pause menu differs).
C206 v6 (Infrastructure #29): the page rows show their covers ("Driver 2 cities" = D2CITIES, "Driver 1 cities" = D1CITIES)
with LA's quad, arriving from above, by the page turn and by wrapping round from the first row; leaving restores LA2."""
import glob, json, os, struct, sys, time
from pathlib import Path
# #353 (C842): with CHI_353_MP=1 + packaged MP sets the D2 page has "Driver 2 MP maps" before "Driver 1 cities"
D1ROW = 5 if os.environ.get("CHI_353_MP") == "1" and any(os.environ.get("CHI_%sMP_DAY" % k) for k in ("CHI", "HAV", "VEG", "RIO")) else 4

_DP = Path(__file__).resolve().parents[4]                     # driver_personal
_PR = json.load(open(_DP / "probes.json", encoding="utf-8"))
_ENV = dict([v for k, v in _PR.items() if isinstance(v, dict) and v.get("env")][-1]["env"])   # the newest probe's package env
_ENV["CHI_C206"] = "1"
_ENV["CHI_C206_BPP"] = os.environ.get("BPP", "8")              # C206 8-bit (Infrastructure #38); BPP=4: the 16-colour pictures
if os.environ.get("NT") == "0":
    _ENV["CHI_C206_NO_NEWTOWN"] = "1"
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=_ENV)
NAMES = ("CHICAGO", "HAVANA", "VEGAS", "RIO", "NEWTOWN", "DESERT", "INTERVIEW", "D1CITIES", "D2CITIES")   # C206 v6: + page rows
SY = 60                                                       # sampled rows SY..SY+7 of the 228


def pics(s):
    """name -> (rows SY..SY+7 of the slot, CLUT); C206 8-bit (Infrastructure #38): a 29696-B file = 64 halfwords x 228 + a
    256-entry CLUT at (768, 255), shown by LA's quad in 8-bit mode"""
    out = {}
    for n in NAMES:
        f = glob.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / "c206" / (n + ".bin")))
        if f:
            b = open(f[0], "rb").read()
            w = 64 if len(b) == 29696 else 32
            px = struct.unpack("<%dH" % (w * 228), b[:w * 456])
            out[n] = (tuple(px[w * SY:w * (SY + 8)]), struct.unpack("<%dH" % ((len(b) - w * 456) // 2), b[w * 456:]))
    return out


def _hx(h):
    return tuple(int(h[i:i + 4], 16) for i in range(0, len(h), 4))


def slot(s, w=32):
    if w == 64:                                               # an 8-bit picture: both halves + the CLUT row (768, 255)
        hx = _hx(s.d.cmd("vram_peek", x=512, y=SY, w=64, h=8)["hex"])
        cl = _hx(s.d.cmd("vram_peek", x=768, y=255, w=128, h=1)["hex"]) + _hx(s.d.cmd("vram_peek", x=896, y=255, w=128, h=1)["hex"])
        return hx, cl
    hx = s.d.cmd("vram_peek", x=512, y=SY, w=32, h=8)["hex"]
    cl = s.d.cmd("vram_peek", x=960, y=273, w=16, h=1)["hex"]
    return (_hx(hx), _hx(cl))


def classify(s, P, la2):
    px, cl = slot(s)
    if any(len(p) == 512 for p, c in P.values()):
        px8, cl8 = slot(s, 64)
        q8 = ((s.word(0x801D2D74) >> 23) & 3) == 1          # LA's quad in 8-bit mode
        for n, (p, c) in P.items():
            if len(p) == 512 and px8 == p:
                return n + ("" if cl8 == c and q8 else "(clut?)" if q8 else "(4-bit quad?)")
    for n, (p, c) in P.items():
        if len(p) == 512:
            continue
        if px == p:
            q = (s.word(0x801D2D74) >> 23) & 3
            return n + ("" if cl == c else "(clut?)") + ("" if q == 0 else "(8-bit quad?)")
    if la2 and px == la2[0]:
        q = (s.word(0x801D2D74) >> 23) & 3                    # LA2 is 4-bit: LA's quad must be back in 4-bit mode
        return "LA2" + ("" if cl == la2[1] else "(clut?)") + ("" if q == 0 else "(8-bit quad?)")
    return "other"


def pick(s, prev, city, D1ROWS, D2ROWS, VARIANT):
    """city_switch.menu_again's steps from the reopened list (cursor on the first row of prev's page)"""
    on2 = prev in D2ROWS
    if (city in D2ROWS) != on2:
        for _ in range(D1ROW if on2 else 7):
            s.press("down", gap=0.6)
        s.press("cross", gap=1.5)
    for _ in range((D2ROWS if city in D2ROWS else D1ROWS)[city]):
        s.press("down", gap=0.6)
    s.press("cross"); time.sleep(3)
    if city in D2ROWS:
        s.press("cross")                                      # Day / Night screen: Day
    s.car_list_pick(d2=city in D2ROWS or city in ("newtown", "interview"), city=city)
    s.wait_for(s.in_level, 120, "in level (%s, after %s)" % (city, prev))
    time.sleep(3)
    if city in D2ROWS:
        v = s.word(0x80093620)
        s.check("%s really loaded (variant %d)" % (city, v & 15), (v >> 24) == 0x56 and (v & 15) in VARIANT[city], hex(v))


def one_city(s, P, city, quit_to_menu, D2ROWS):
    l = json.loads((s.copy_dir / "c206_la2.json").read_text())
    la2 = (tuple(l[0]), tuple(l[1]))
    s.menu("take_a_ride/" + city)
    time.sleep(2)
    got = [classify(s, P, la2) for _ in range(4) if time.sleep(1.0) is None]
    s.screenshot("game_%s" % city)
    s.check("in game %s: slot not a C206 picture" % city, all(g in ("other", "LA2") for g in got), " ".join(got))
    quit_to_menu(s)
    s.press("triangle"); time.sleep(2); s.press("cross"); time.sleep(2)
    back = classify(s, P, la2)
    s.screenshot("back_%s" % city)
    exp = "CHICAGO" if city in D2ROWS else "LA2"
    q, cw = s.word(0x801D2DB0), s.word(0x80096834)
    s.check("list after %s shows %s" % (city, exp), back == exp and (q & 0x7FFFFF00) == 0x001D2D00, "%s quad %08X" % (back, q))
    if city in D2ROWS:                                         # page 2 reopens on Chicago: its own quad + city, not Miami's
        s.check("reopened Chicago row: LA quad + city 3", (q & 0x7FFFFFFF) == 0x001D2D60 and cw == 3, "quad %08X city %d" % (q, cw))


def page_row(s, P, la2, want, what):
    """the cursor is on a page row: its cover in LA2's slot, LA's quad drawn"""
    time.sleep(0.8)
    got, q = classify(s, P, la2), s.word(0x801D2DB0)
    s.screenshot("page_%s_%d" % (want.lower(), int(time.time() * 10) % 10000))
    s.check(what, got == want and (q & 0x7FFFFFFF) == 0x001D2D60, "%s quad %08X" % (got, q))


def run(s):
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from city_switch import quit_to_menu, D1ROWS, D2ROWS, VARIANT
    P = pics(s)
    if os.environ.get("CITY"):
        return one_city(s, P, os.environ["CITY"], quit_to_menu, D2ROWS)
    s.record("package", detail="c206 pictures: %s" % " ".join(P))
    want_nt = os.environ.get("NT") != "0"
    s.check("package pictures", set(P) == set(NAMES) - (set() if want_nt else {"NEWTOWN"}), " ".join(P))
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 5 + ["cross"]:
        s.press(b)
    time.sleep(1.5)
    s.record("screen", detail="CH_SCREEN %d list %08X" % (s.word(0x801CDE5C), s.word(0x801CDC8C)))
    page1 = ["miami", "frisco", "la", "ny", "newtown", "interview", "desert"]
    exp1 = {"newtown": "NEWTOWN" if want_nt else "LA2", "interview": "INTERVIEW", "desert": "DESERT"}
    la2 = None
    seen = {}
    for r, name in enumerate(page1):
        time.sleep(0.6)
        if name == "la":
            la2 = slot(s)
        got = classify(s, P, la2)
        seen[name] = got
        s.screenshot("hover_%d_%s" % (r, name))
        if name in exp1:
            s.check("hover %s" % name, got == exp1[name], got)
        s.press("down", gap=0.6)
    s.check("LA2 captured on LA's row", la2 is not None)
    (s.copy_dir / "c206_la2.json").write_text(json.dumps([list(la2[0]), list(la2[1])]))
    page_row(s, P, la2, "D2CITIES", "page 1 row 'Driver 2 cities' (from Desert)")
    s.press("cross", gap=1.5); time.sleep(1)                  # page row -> Driver 2 cities
    for r, (name, n) in enumerate([("chicago", "CHICAGO"), ("havana", "HAVANA"), ("vegas", "VEGAS"), ("rio", "RIO")]):
        time.sleep(0.6)
        got = classify(s, P, la2)
        s.screenshot("hover_%d_%s" % (7 + r, name))
        s.check("hover %s" % name, got == n, got)
        s.press("down", gap=0.6)
    for _ in range(D1ROW - 4):                                 # #353: over "Driver 2 MP maps"
        s.press("down", gap=0.6)
    page_row(s, P, la2, "D1CITIES", "page 2 row 'Driver 1 cities' (from Rio)")
    s.press("cross", gap=1.5); time.sleep(1)                  # "Driver 1 cities" -> page 1, Miami
    s.check("LA2 restored on Miami", classify(s, P, la2) == "LA2", classify(s, P, la2))
    # wrap round: up from Miami = page 1's last row, down again = Miami; the same on page 2 from Chicago
    s.press("up", gap=0.6)
    page_row(s, P, la2, "D2CITIES", "page 1 row 'Driver 2 cities' (wrapped up from Miami)")
    s.press("down", gap=0.6); time.sleep(0.6)
    s.check("LA2 restored on Miami (wrapped down)", classify(s, P, la2) == "LA2", classify(s, P, la2))
    s.press("up", gap=0.6); s.press("cross", gap=1.5); time.sleep(1)    # page 2, Chicago
    s.check("page 2 Chicago after the turn", classify(s, P, la2) == "CHICAGO", classify(s, P, la2))
    s.press("up", gap=0.6)
    page_row(s, P, la2, "D1CITIES", "page 2 row 'Driver 1 cities' (wrapped up from Chicago)")
    s.press("down", gap=0.6); time.sleep(0.6)
    s.check("CHICAGO on Chicago (wrapped down)", classify(s, P, la2) == "CHICAGO", classify(s, P, la2))
    s.press("up", gap=0.6); s.press("cross", gap=1.5); time.sleep(1)    # back to page 1, Miami
    s.press("down", gap=0.6); s.press("down", gap=0.6)
    s.check("LA2 on LA's row", classify(s, P, la2) == "LA2", classify(s, P, la2))
    s.screenshot("hover_la_again")
    if os.environ.get("GAMES") == "0":
        return
    # start from each picture row: Newtown first (two downs from LA), then quit + reopen for the others
    order = ["newtown", "interview", "desert", "chicago", "havana", "vegas", "rio"]
    s.press("down", gap=0.6); s.press("down", gap=0.6)
    s.press("cross"); time.sleep(3)
    if os.environ.get("CHI_CARPACKS"):
        s._car_pick(0, "newtown")
    s.wait_for(s.in_level, 120, "in level (newtown)")
    prev = None
    for k, city in enumerate(order):
        if k:
            quit_to_menu(s)
            s.press("triangle"); time.sleep(2); s.press("cross"); time.sleep(2)   # the list reopens: first row of the last page
            back = classify(s, P, la2)
            exp = "CHICAGO" if prev in ("chicago", "havana", "vegas", "rio") else "LA2"
            s.check("list after %s shows %s" % (prev, exp), back == exp, back)
            pick(s, prev, city, D1ROWS, D2ROWS, VARIANT)
        time.sleep(2)
        got = [classify(s, P, la2) for _ in range(4) if time.sleep(1.0) is None]
        s.screenshot("game_%s" % city)
        s.check("in game %s: slot not a C206 picture" % city, all(g in ("other", "LA2") for g in got), " ".join(got))
        prev = city

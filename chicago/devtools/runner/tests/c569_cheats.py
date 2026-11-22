"""C569-C573 cheats menu (Infrastructure #191 20.11., user probe-55 feedback): with CHI_C569 / C570 / C571 / C572 / C573 = 1 the
cheat pages 2-4 are (pairs never split over two pages):
  page 2 = LOW GRAVITY, HIGH GRAVITY, INFINITE MASS, FEATHER, SUPER SPEED, ULTRA SPEED, HANDLING, PAGE 3 (rows 0-7)
  page 3 = NIGHTMARE, HELL, LOW POLY, NOCLIP, PING PONG, PING PONG ULTRA, CHAOS, PAGE 4 (rows 0-7)
  page 4 = TANK, ONE HIT, DENSE TRAFFIC, PAGE 1 (rows 1-4)
Every cheat row of pages 2-4: toggle -> leave -> exactly its own word / bit (the plugin's 'C252 left:' line), off again
(user rule: a moved cheat keeps its own function). New bits: SPD2 0x800933CC 0x04 HIGH GRAVITY, 0x08 HANDLING, 0x10 CHAOS,
0x20 DENSE TRAFFIC. Either-or pairs in the menu and in the words: INFINITE MASS / FEATHER (C570), LOW GRAVITY / HIGH GRAVITY
(C571), plus the old ones. Navigation helpers = c252_cheats. ONLY=order|rows|pairs; SHOTS=0 no sheet."""
import importlib.util, os, time
from pathlib import Path
from PIL import Image

_spec = importlib.util.spec_from_file_location("c252_cheats_base", str(Path(__file__).with_name("c252_cheats.py")))
B = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(B)
_E = os.environ
ENV = {"CHI_C252": "1", "CHI_C252_LOG": "1", "CHI_C569": "1", "CHI_C570": "1", "CHI_C571": "1", "CHI_C572": "1", "CHI_C573": "1"}
SESSION = dict(B.SESSION, env=dict(B.SESSION.get("env", {}), **ENV))
B.WORDS.update({"HIGH GRAVITY": (0x800933CC, 4), "HANDLING": (0x800933CC, 8), "CHAOS": (0x800933CC, 0x10),
                "DENSE TRAFFIC": (0x800933CC, 0x20)})
B.ALLW[:] = sorted({w for w, _v in B.WORDS.values()})
PAGES = {2: ["LOW GRAVITY", "HIGH GRAVITY", "INFINITE MASS", "FEATHER", "SUPER SPEED", "ULTRA SPEED", "HANDLING", "PAGE 3"],
         3: ["NIGHTMARE", "HELL", "LOW POLY", "NOCLIP", "PING PONG", "PING PONG ULTRA", "CHAOS", "PAGE 4"],
         4: ["TANK", "ONE HIT", "DENSE TRAFFIC", "PAGE 1"]}


def order(lab, names):
    k0 = 0 if len(names) == 8 else 1
    return [lab.get(k0 + i) for i in range(len(names))]


def pair(s, page, a, b):
    """a on, then b: b wins (a Off); then a again: a wins; then a off. Checked in the menu and in the words."""
    B.enter(s); B.to_page(s, page)
    r = {v: k for k, v in B.labels(s).items()}
    B.toggle(s, r[a]); B.toggle(s, r[b])
    sh = (B.on_off(s, r[a]), B.on_off(s, r[b]))
    n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
    s.check("%s -> %s: %s only" % (a, b, b), sh == (0, 1) and got == B.expect([b]), "%s %s" % (sh, B.fmt(got)))
    B.enter(s); B.to_page(s, page); B.toggle(s, r[a])
    sh = (B.on_off(s, r[a]), B.on_off(s, r[b]))
    n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
    s.check("%s -> %s: %s only" % (b, a, a), sh == (1, 0) and got == B.expect([a]), "%s %s" % (sh, B.fmt(got)))
    B.enter(s); B.to_page(s, page); B.toggle(s, r[a])
    n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
    s.check("%s / %s: all off" % (a, b), got == B.expect([]), B.fmt(got))


def run(s):
    only = _E.get("ONLY", "")
    B.enter(s, first=True)
    s.check("no cheat on at the start", B.words(s) == B.expect([]), B.fmt(B.words(s)))
    shots = []
    for p in (2, 3, 4):
        B.to_page(s, 2)                                   # the page row of the current page
        lab = B.labels(s)
        s.check("page %d order" % p, order(lab, PAGES[p]) == PAGES[p], "%s" % lab)
        shots.append(s.screenshot("page%d" % p))
    B.to_page(s, 2)                                       # PAGE 1 -> back on page 1
    s.check("page 4's last row leads to page 1", B.labels(s).get(7) not in PAGES[2], "%s" % B.labels(s))
    B.leave(s)
    if only in ("", "rows"):
        for p in (2, 3, 4):
            for name in PAGES[p][:-1]:
                B.toggle_check(s, p, name)
    if only in ("", "pairs"):
        pair(s, 2, "INFINITE MASS", "FEATHER")
        pair(s, 2, "LOW GRAVITY", "HIGH GRAVITY")
        pair(s, 2, "SUPER SPEED", "ULTRA SPEED")
        pair(s, 3, "NIGHTMARE", "HELL")
        pair(s, 3, "PING PONG", "PING PONG ULTRA")
        pair(s, 4, "TANK", "ONE HIT")
        # not pairs: HIGH GRAVITY + FEATHER + HANDLING + CHAOS + DENSE TRAFFIC together
        B.enter(s); B.to_page(s, 2)
        r = {v: k for k, v in B.labels(s).items()}
        for n in ("HIGH GRAVITY", "FEATHER", "HANDLING"):
            B.toggle(s, r[n])
        B.to_page(s, 2); r = {v: k for k, v in B.labels(s).items()}; B.toggle(s, r["CHAOS"])
        B.to_page(s, 2); r = {v: k for k, v in B.labels(s).items()}; B.toggle(s, r["DENSE TRAFFIC"])
        n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
        want = ["HIGH GRAVITY", "FEATHER", "HANDLING", "CHAOS", "DENSE TRAFFIC"]
        s.check("5 independent cheats together", got == B.expect(want), B.fmt(got))
        s.record("replay header", detail="0x80097644 = %08X (bits 21-24 = %X)" % (s.word(0x80097644), (s.word(0x80097644) >> 21) & 0xF))
        s.check("replay header bits 21-24 follow the words", (s.word(0x80097644) >> 21) & 0xF == 0xF, "%08X" % s.word(0x80097644))
    if _E.get("SHOTS", "1") != "0" and shots:
        ims = [Image.open(p) for p in shots]
        sh = Image.new("RGB", (sum(i.width for i in ims), ims[0].height))
        for k, i in enumerate(ims): sh.paste(i, (k * ims[0].width, 0))
        sh.save(str(s.dir / "pages.png"))

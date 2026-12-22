"""C627-C631 cheats menu (Infrastructure #204 22.11., user cheats after probe 57): with the probe-57 switches (C569-C572 rows) and
CHI_C627..C631 = 1 the cheat pages 2-4 are (pairs never split over two pages; new rows next to their kin):
  page 2 = LOW GRAVITY, HIGH GRAVITY, HORN JUMP, INFINITE MASS, FEATHER, SUPER SPEED, ULTRA SPEED, PAGE 3
  page 3 = HANDLING, NIGHTMARE, HELL, LOW POLY, GIANT, NOCLIP, GHOST, PAGE 4
  page 4 = PING PONG, PING PONG ULTRA, CHAOS, TANK, ONE HIT, ALL BUSES, FREEZE TIMER, PAGE 1
(CHI_C573 DENSE TRAFFIC off, as in probe 57.) Every round-3 row: toggle -> leave -> exactly its own SPD2 bit (0x40 GIANT, 0x80 ALL
BUSES, 0x100 GHOST, 0x200 HORN JUMP, 0x400 FREEZE TIMER), off again; every moved old row keeps its own word (ONLY=rows checks all
rows of pages 2-4). Either-or MINIS (page 1) / GIANT (page 3) in the words, both ways. The 4 non-paired round-3 cheats together
+ replay header bits 25-29. Navigation helpers = c252_cheats. ONLY=order|new|rows|pairs; SHOTS=0 no sheet.
#207 (C639 / C641, SHARED GATE TEST EDIT, additive): C641=1 (sets CHI_C639 + CHI_C641) = the C641 layout: page 1 CREDITS only,
pages 2-5 by kind (PAGES641), LEFT / RIGHT turn pages with wrap (no PAGE rows); ONLY=order|rows|pairs|hdr as above (rows:
ROWPAGES=2,3,4,5); pairs adds HORN JUMP / SUPER HORN JUMP; header bit 30 = SUPER HORN JUMP (SPD2 0x800)."""
import importlib.util, os, time
from pathlib import Path
from PIL import Image

_spec = importlib.util.spec_from_file_location("c252_cheats_base", str(Path(__file__).with_name("c252_cheats.py")))
B = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(B)
_E = os.environ
ENV = {"CHI_C252": "1", "CHI_C252_LOG": "1", "CHI_C569": "1", "CHI_C570": "1", "CHI_C571": "1", "CHI_C572": "1",
       "CHI_C627": "1", "CHI_C628": "1", "CHI_C629": "1", "CHI_C630": "1", "CHI_C631": "1"}
if _E.get("ONLY") == "hdr":                               # DENSE TRAFFIC's row / bit only for the two-group header case
    ENV["CHI_C573"] = "1"
C641 = _E.get("C641") == "1"                              # #207: the C641 layout (+ C639's SUPER HORN JUMP row)
if C641:
    ENV.update({"CHI_C639": "1", "CHI_C641": "1"})
SESSION = dict(B.SESSION, env=dict(B.SESSION.get("env", {}), **ENV))
B.WORDS.update({"HIGH GRAVITY": (0x800933CC, 4), "HANDLING": (0x800933CC, 8), "CHAOS": (0x800933CC, 0x10),
                "GIANT": (0x800933CC, 0x40), "ALL BUSES": (0x800933CC, 0x80), "GHOST": (0x800933CC, 0x100),
                "HORN JUMP": (0x800933CC, 0x200), "FREEZE TIMER": (0x800933CC, 0x400)})
B.WORDS["SUPER HORN JUMP"] = (0x800933CC, 0x800)           # #207 C639
C642 = _E.get("CHI_C642") == "1"                          # #215 C642 MIRROR (SHARED GATE TEST EDIT): row next to ANTIPODEAN
if C642:
    B.WORDS["MIRROR"] = (0x8009D8F0, 1)
B.ALLW[:] = sorted({w for w, _v in B.WORDS.values()})
PAGES = {2: ["LOW GRAVITY", "HIGH GRAVITY", "HORN JUMP", "INFINITE MASS", "FEATHER", "SUPER SPEED", "ULTRA SPEED", "PAGE 3"],
         3: ["HANDLING", "NIGHTMARE", "HELL", "LOW POLY", "GIANT", "NOCLIP", "GHOST", "PAGE 4"],
         4: ["PING PONG", "PING PONG ULTRA", "CHAOS", "TANK", "ONE HIT", "ALL BUSES", "FREEZE TIMER", "PAGE 1"]}
NEW = [("HORN JUMP", 2), ("GIANT", 3), ("GHOST", 3), ("ALL BUSES", 4), ("FREEZE TIMER", 4)]
if _E.get("NAMES"):                                       # NAMES=GHOST,ALL BUSES: only these rows (a long session meets Driver 1's demo)
    NEW = [n for n in NEW if n[0] in _E["NAMES"].split(",")]


# #207 C641: page 1 = CREDITS (Driver 1's row 0, its own label), pages 2-5 by kind; Driver 1's page-1 cheats keep their own
# labels (read from Driver 1's name table: P1 maps them by Driver 1's row order 1-5 / 7)
PAGES641 = {2: ["INVINCIBILITY", "IMMUNITY", "TANK", "ONE HIT", "NIGHTMARE", "HELL", "FREEZE TIMER"],
            3: ["MINIS", "GIANT", "STILTS", "REAR WHEEL", "LOW POLY", "INFINITE MASS", "FEATHER", "GHOST"],
            4: ["LOW GRAVITY", "HIGH GRAVITY", "HORN JUMP", "SUPER HORN JUMP", "SUPER SPEED", "ULTRA SPEED", "HANDLING", "NOCLIP"],
            5: ["ANTIPODEAN", "PING PONG", "PING PONG ULTRA", "CHAOS", "ALL BUSES"]}
if C642:
    PAGES641[5].insert(1, "MIRROR")

# #225 C662 (SHARED GATE TEST EDIT, additive): C662=1 (sets CHI_C639 / C641 / C642 / C662 / C662_MEGA) = the C662 layout: page 1 =
# CREDITS + cheats, every page full + the 'PAGE n' selector at the bottom (cross = next page, label = that page), LEFT / RIGHT with
# wrap, MEGA HORN JUMP (SPD2 0x200 | 0x800 together) in one either-or group with HORN / SUPER HORN JUMP. Expected = the probe-60
# switches + MIRROR + MEGA (DENSE TRAFFIC off). ONLY=order|rows|pairs|multi|hdr (rows: ROWPAGES=1,2,3,4,5).
C662 = _E.get("C662") == "1"
if C662:
    ENV.update({"CHI_C639": "1", "CHI_C641": "1", "CHI_C662": "1", "CHI_C662_MEGA": "1", "CHI_C642": "1"})
    SESSION["env"].update(ENV)
    B.WORDS["MEGA HORN JUMP"] = (0x800933CC, 0xA00)
    B.WORDS["MIRROR"] = (0x8009D8F0, 1)
    B.ALLW[:] = sorted({w for w, _v in B.WORDS.values()})
PAGES662 = {1: ["CREDITS", "INVINCIBILITY", "IMMUNITY", "TANK", "ONE HIT", "NIGHTMARE", "HELL", "PAGE 2"],
            2: ["MINIS", "GIANT", "STILTS", "REAR WHEEL", "LOW POLY", "INFINITE MASS", "FEATHER", "PAGE 3"],
            3: ["LOW GRAVITY", "HIGH GRAVITY", "HORN JUMP", "SUPER HORN JUMP", "MEGA HORN JUMP", "SUPER SPEED", "ULTRA SPEED", "PAGE 4"],
            4: ["HANDLING", "NOCLIP", "GHOST", "ANTIPODEAN", "MIRROR", "PING PONG", "PING PONG ULTRA", "PAGE 5"],
            5: ["CHAOS", "ALL BUSES", "FREEZE TIMER", "PAGE 1"]}
# #238 C685 (SHARED GATE TEST EDIT, additive): C685=1 (with C662=1) = the WIDE VIEW row (SPD2 0x1000) at the top of page 5 (page 4
# is full; no other row moves)
if C662 and _E.get("C685") == "1":
    ENV["CHI_C685"] = "1"
    SESSION["env"].update(ENV)
    B.WORDS["WIDE VIEW"] = (0x800933CC, 0x1000)
    PAGES662[5].insert(0, "WIDE VIEW")
# #238 C691 (SHARED GATE TEST EDIT, additive): C691=1 (with C662=1 C685=1) = the GTA VIEW row (SPD2 0x2000) next to WIDE VIEW
# (one either-or unit); ONLY=pairs adds the WIDE VIEW / GTA VIEW pair both ways
C691 = C662 and _E.get("C685") == "1" and _E.get("C691") == "1"
if C691:
    ENV["CHI_C691"] = "1"
    SESSION["env"].update(ENV)
    B.WORDS["GTA VIEW"] = (0x800933CC, 0x2000)
    PAGES662[5].insert(1, "GTA VIEW")
# #370 C861 (SHARED GATE TEST EDIT, additive): C861=1 (with C662=1) = the NO DROWNING row (SPD2 0x4000) right after GHOST on page 4;
# the PING PONG / PING PONG ULTRA unit no longer fits there and opens page 5
if C662 and _E.get("C861") == "1":
    ENV["CHI_C861"] = "1"
    SESSION["env"].update(ENV)
    B.WORDS["NO DROWNING"] = (0x800933CC, 0x4000)
    B.ALLW[:] = sorted({w for w, _v in B.WORDS.values()})
    PAGES662[4].insert(PAGES662[4].index("GHOST") + 1, "NO DROWNING")
    for _n in ("PING PONG ULTRA", "PING PONG"):
        PAGES662[4].remove(_n)
        PAGES662[5].insert(0, _n)
# #360 C881 (SHARED GATE TEST EDIT, additive): C876=1 = the RETURN TO FAULTS row (SPD2 0x8000): with C662=1 (and C861=1) right after
# NO DROWNING on page 4; with C641=1 the fullest older layout (C642 + DENSE TRAFFIC + NO DROWNING + RETURN TO FAULTS, CHI_C662=0):
# page 5 would hold 9 rows, so RETURN TO FAULTS is the 8th row of page 2
if _E.get("C876") == "1":
    ENV["CHI_C876"] = "1"
    B.WORDS["RETURN TO FAULTS"] = (0x800933CC, 0x8000)
    if C662:
        PAGES662[4].insert(PAGES662[4].index("NO DROWNING") + 1, "RETURN TO FAULTS")
    elif C641:
        ENV.update({"CHI_C662": "0", "CHI_C861": "1", "CHI_C573": "1", "CHI_C642": "1"})
        B.WORDS.update({"NO DROWNING": (0x800933CC, 0x4000), "DENSE TRAFFIC": (0x800933CC, 0x20), "MIRROR": (0x8009D8F0, 1)})
        PAGES641[2].append("RETURN TO FAULTS")
        PAGES641[5][:] = ["ANTIPODEAN", "MIRROR", "PING PONG", "PING PONG ULTRA", "CHAOS", "DENSE TRAFFIC", "ALL BUSES", "NO DROWNING"]
    SESSION["env"].update(ENV)
    B.ALLW[:] = sorted({w for w, _v in B.WORDS.values()})

# #369 C886 (SHARED GATE TEST EDIT, additive): C886=1 (with C662=1) = the LEAVE CAR row (SPD2 0x10000) after the last row: on the
# last page if it has room, else a new last page (probe-80 switches: page 6 = LEAVE CAR + PAGE 1, page 5's selector = PAGE 6)
if C662 and _E.get("C886") == "1":
    ENV["CHI_C886"] = "1"
    SESSION["env"].update(ENV)
    B.WORDS["LEAVE CAR"] = (0x800933CC, 0x10000)
    B.ALLW[:] = sorted({w for w, _v in B.WORDS.values()})
    _l = max(PAGES662)
    if len(PAGES662[_l]) < 8:
        PAGES662[_l].insert(len(PAGES662[_l]) - 1, "LEAVE CAR")
    else:
        PAGES662[_l][-1] = "PAGE %d" % (_l + 1)
        PAGES662[_l + 1] = ["LEAVE CAR", "PAGE 1"]


def page662(s):
    """the C662 page shown now (1..5) from its selector label (PAGE n+1); 0 = unknown"""
    lab = list(B.labels(s).values())
    for p, names in PAGES662.items():
        if lab and lab[-1] == names[-1]:
            return p
    return 0


def to_page662(s, n, way="right"):
    for _ in range(12):
        if page662(s) == n:
            return True
        lab = B.labels(s)
        for _try in range(4):
            s.fe_press(way, gap=0.35); B.settle(s, 8)
            if B.labels(s) != lab:
                break
    return page662(s) == n


def where662(name):
    return next(p for p, names in PAGES662.items() if name in names)


def toggle_check662(s, name):
    p = where662(name)
    B.enter(s); to_page662(s, p)
    r = rowmap641(s)
    if name not in r:
        s.check("row %s on page %d" % (name, p), False, "%s" % B.labels(s)); B.leave(s); return
    k = r[name]
    B.toggle(s, k)
    shown = B.on_off(s, k)
    n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
    s.check("%s (page %d row %d): On shown, only its word" % (name, p, k), shown == 1 and got == B.expect([name]),
            "row %d shown %d, words: %s" % (k, shown, B.fmt(got)))
    B.enter(s); to_page662(s, p)
    if B.on_off(s, k) == 1: B.toggle(s, k)
    n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
    s.check("%s: off again, no cheat word" % name, got == B.expect([]), B.fmt(got))


def group662(s, names):
    """either-or group on one page: each one on in turn (it wins: the others Off in the menu and in the words), then all off"""
    p = where662(names[0])
    seq = list(names) + [names[0]]
    for i, a in enumerate(seq):
        B.enter(s); to_page662(s, p); r = rowmap641(s)
        if i == 0:
            for b in names:
                if B.on_off(s, r[b]) == 1: B.toggle(s, r[b])
        B.toggle(s, r[a])
        sh = tuple(B.on_off(s, r[b]) for b in names)
        n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
        want = tuple(1 if b == a else 0 for b in names)
        s.check("%s on%s: %s only (menu + words)" % (a, " after %s" % seq[i - 1] if i else "", a), sh == want and got == B.expect([a]),
                "%s %s" % (sh, B.fmt(got)))
    B.enter(s); to_page662(s, p); r = rowmap641(s); B.toggle(s, r[names[0]])
    n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
    s.check("%s: all off" % " / ".join(names), got == B.expect([]), B.fmt(got))


def turn662(s, how):
    """one page turn: 'sel' = cross on the selector row, 'left' / 'right' = the d-pad; returns the labels before"""
    lab0 = B.labels(s); k = max(lab0)
    for _try in range(4):
        if how == "sel":
            B.goto(s, k); s.fe_press("cross", gap=0.4)
        else:
            s.fe_press(how, gap=0.35)
        B.settle(s, 8)
        if B.labels(s) != lab0: break
    return lab0


def run662(s):
    only = _E.get("ONLY", "")
    if only == "hdr":
        return run_hdr(s)
    B.enter(s, first=True)
    s.check("no cheat on at the start", B.words(s) == B.expect([]), B.fmt(B.words(s)))
    shots = []
    if only in ("", "order"):
        lab = B.labels(s)
        s.check("C662 page 1 = CREDITS + cheats + PAGE 2 (rows 0-7)", norm641(lab.values()) == PAGES662[1] and list(lab.keys()) == list(range(8)),
                "%s cursor %d" % (lab, s.word(B.CUR)))
        shots.append(s.screenshot("p662_1"))
        for p in range(2, max(PAGES662) + 1):             # the selector row: cross -> the page it names, cursor stays on it (#369 C886: N pages)
            lab0 = turn662(s, "sel")
            lab = B.labels(s)
            k0 = 0 if len(PAGES662[p]) == 8 else 1
            s.check("C662 page %d via selector '%s': order" % (p, lab0[max(lab0)]), norm641(lab.values()) == PAGES662[p]
                    and list(lab.keys()) == list(range(k0, k0 + len(PAGES662[p]))) and lab0[max(lab0)] == "PAGE %d" % p, "%s" % lab)
            s.check("C662 page %d: cursor on the selector row" % p, s.word(B.CUR) == max(lab), "cursor %d" % s.word(B.CUR))
            shots.append(s.screenshot("p662_%d" % p))
        turn662(s, "sel")
        NP = max(PAGES662)                                # #369 C886: the last page (5, or 6 with LEAVE CAR on a full page 5)
        s.check("C662 page %d selector 'PAGE 1' -> page 1" % NP, page662(s) == 1, "%s" % B.labels(s))
        for way, want, what in (("left", NP, "page 1 LEFT -> page %d (wrap)" % NP), ("right", 1, "page %d RIGHT -> page 1 (wrap)" % NP),
                                ("right", 2, "page 1 RIGHT -> page 2"), ("right", 3, "page 2 RIGHT -> page 3"),
                                ("left", 2, "page 3 LEFT -> page 2"), ("left", 1, "page 2 LEFT -> page 1")):
            turn662(s, way)
            s.check("C662 %s" % what, page662(s) == want, "%s" % B.labels(s))
            k0 = min(B.labels(s)) if want != 1 else 0
            s.check("C662 %s: cursor on the first row" % what, s.word(B.CUR) == k0, "cursor %d" % s.word(B.CUR))
        s.check("C662: still on the Cheats screen after the page turns", B.screen_up(s), "screen %d" % s.word(0x801CDE5C))
    n0_886 = len(B.left_lines(s))
    B.leave(s)
    if only in ("", "order") and _E.get("C886") == "1":     # #369 C886 r2: the selector rows (page 6's on row 2 too) toggle nothing
        got = B.left_words(s, n0_886)
        s.check("C662: selector presses + page turns left no cheat on", got == B.expect([]), B.fmt(got))
    if only in ("", "rows"):
        for p in [int(x) for x in _E.get("ROWPAGES", "1,2,3,4,5").split(",") if x]:
            for name in PAGES662[p]:
                if name == "CREDITS" or name.startswith("PAGE "): continue
                if _E.get("ROWNAMES") and name not in _E["ROWNAMES"].split(","): continue
                toggle_check662(s, name)
    if only in ("", "pairs"):
        group662(s, ["MINIS", "GIANT"])
        group662(s, ["HORN JUMP", "SUPER HORN JUMP", "MEGA HORN JUMP"])
        group662(s, ["MEGA HORN JUMP", "SUPER HORN JUMP", "HORN JUMP"])
        group662(s, ["NIGHTMARE", "HELL"])
        if C691:                                          # #238 C691
            group662(s, ["WIDE VIEW", "GTA VIEW"])
            group662(s, ["GTA VIEW", "WIDE VIEW"])
    if only in ("", "pairs", "multi"):
        multi = ["MEGA HORN JUMP", "GHOST", "ALL BUSES", "FREEZE TIMER", "INVINCIBILITY"]
        for on in (1, 0):
            B.enter(s)
            for name in multi:
                to_page662(s, where662(name)); r = rowmap641(s)
                if B.on_off(s, r[name]) != on: B.toggle(s, r[name])
            n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
            s.check("5 cheats from 4 pages %s" % ("together" if on else "all off again"), got == B.expect(multi if on else []), B.fmt(got))
            if on:
                h = s.word(0x80097644)
                s.check("replay header bits 25-30 (ALL BUSES, GHOST, MEGA = HORN + SUPER bits, FREEZE TIMER)",
                        (h >> 25) & 0x3F == 0x3E, "%08X (bits 25-30 = %X)" % (h, (h >> 25) & 0x3F))
    if _E.get("SHOTS", "1") != "0" and shots:
        ims = [Image.open(p) for p in shots]
        sh = Image.new("RGB", (sum(i.width for i in ims), ims[0].height))
        for k, i in enumerate(ims): sh.paste(i, (k * ims[0].width, 0))
        sh.save(str(s.dir / "pages662.png"))


def d1_names(s):
    """Driver 1's own row labels (the name table as Driver 1 left it): read on page 1 before any page turn = row 0 only; so the
    test learns them from the C641 pages themselves: the label strings of rows whose cheat is one of Driver 1's"""
    return {}


def page641(s):
    """the C641 page shown now (1..5), from its labels; 0 = unknown"""
    lab = list(B.labels(s).values())
    if len(lab) == 1:
        return 1
    for p, names in PAGES641.items():
        if lab and lab[-1] == names[-1] or (lab and lab[0] == names[0]):
            return p
    return 0


def norm641(lab):
    """labels with Driver 1's own strings mapped to the test names (Driver 1's table may use other spellings)"""
    out = []
    for v in lab:
        u = v.upper().replace("-", " ").strip()
        for n in ("INVINCIBILITY", "IMMUNITY", "MINIS", "STILTS", "REAR WHEEL", "ANTIPODEAN"):
            if u.replace(" ", "") == n.replace(" ", "") or (n == "REAR WHEEL" and "REAR" in u) or (n == "ANTIPODEAN" and "ANTIPOD" in u):
                u = n
        out.append(u)
    return out


def to_page641(s, n, way="right"):
    """d-pad RIGHT (or LEFT) until page n is up (each press turns one page; a dropped press is retried)"""
    for _ in range(12):
        if page641(s) == n:
            return True
        cur = page641(s); lab = B.labels(s)
        for _try in range(4):
            s.fe_press(way, gap=0.35); B.settle(s, 8)
            if B.labels(s) != lab:
                break
    return page641(s) == n


def rowmap641(s):
    return {v: k for k, v in zip(B.labels(s).keys(), norm641(B.labels(s).values()))}


def toggle_check641(s, page, name):
    B.enter(s); to_page641(s, page)
    r = rowmap641(s)
    if name not in r:
        s.check("row %s on page %d" % (name, page), False, "%s" % B.labels(s)); B.leave(s); return
    k = r[name]
    B.toggle(s, k)
    shown = B.on_off(s, k)
    n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
    s.check("%s: On shown, only its word" % name, shown == 1 and got == B.expect([name]), "row %d shown %d, words: %s" % (k, shown, B.fmt(got)))
    B.enter(s); to_page641(s, page)
    if B.on_off(s, k) == 1: B.toggle(s, k)
    n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
    s.check("%s: off again, no cheat word" % name, got == B.expect([]), B.fmt(got))


def pair641(s, page, a, b):
    """a on, then b (same page): b wins (shown + words); then a again: a wins; then a off"""
    B.enter(s); to_page641(s, page); r = rowmap641(s)
    B.toggle(s, r[a]); B.toggle(s, r[b])
    sh = (B.on_off(s, r[a]), B.on_off(s, r[b]))
    n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
    s.check("%s -> %s: %s only" % (a, b, b), sh == (0, 1) and got == B.expect([b]), "%s %s" % (sh, B.fmt(got)))
    B.enter(s); to_page641(s, page); B.toggle(s, r[a])
    sh = (B.on_off(s, r[a]), B.on_off(s, r[b]))
    n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
    s.check("%s -> %s: %s only" % (b, a, a), sh == (1, 0) and got == B.expect([a]), "%s %s" % (sh, B.fmt(got)))
    B.enter(s); to_page641(s, page); B.toggle(s, r[a])
    n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
    s.check("%s / %s: all off" % (a, b), got == B.expect([]), B.fmt(got))


def run641(s):
    only = _E.get("ONLY", "")
    if only == "hdr":
        return run_hdr(s)
    B.enter(s, first=True)
    s.check("no cheat on at the start", B.words(s) == B.expect([]), B.fmt(B.words(s)))
    lab = B.labels(s)
    s.check("C641 page 1 = CREDITS only (row 0)", list(lab.keys()) == [0] and s.word(B.CUR) == 0, "%s cursor %d" % (lab, s.word(B.CUR)))
    shots = [s.screenshot("p641_1")]
    seen = {}
    for p in (2, 3, 4, 5):                                # RIGHT one page at a time
        lab0 = B.labels(s)
        for _try in range(4):
            s.fe_press("right", gap=0.35); B.settle(s, 8)
            if B.labels(s) != lab0: break
        lab = B.labels(s)
        names = norm641(lab.values())
        k0 = 0 if len(PAGES641[p]) == 8 else 1
        s.check("C641 page %d order" % p, names == PAGES641[p] and list(lab.keys()) == list(range(k0, k0 + len(PAGES641[p]))),
                "%s" % lab)
        s.check("C641 page %d: cursor on its first row" % p, s.word(B.CUR) == k0, "cursor %d" % s.word(B.CUR))
        seen[p] = lab
        shots.append(s.screenshot("p641_%d" % p))
    for way, want, what in (("right", 1, "page 5 RIGHT -> page 1 (wrap)"), ("left", 5, "page 1 LEFT -> page 5 (wrap)"),
                            ("left", 4, "page 5 LEFT -> page 4"), ("right", 5, "page 4 RIGHT -> page 5")):
        lab0 = B.labels(s)
        for _try in range(4):
            s.fe_press(way, gap=0.35); B.settle(s, 8)
            if B.labels(s) != lab0: break
        s.check("C641 %s" % what, page641(s) == want, "%s" % B.labels(s))
    to_page641(s, 2, "left")
    lab0 = B.labels(s)
    for _try in range(4):
        s.fe_press("left", gap=0.35); B.settle(s, 8)
        if B.labels(s) != lab0: break
    s.check("C641 page 2 LEFT -> page 1", page641(s) == 1, "%s" % B.labels(s))
    s.check("C641: still on the Cheats screen after the page turns", B.screen_up(s), "screen %d" % s.word(0x801CDE5C))
    B.leave(s)
    if only in ("", "rows"):
        for p in [int(x) for x in _E.get("ROWPAGES", "2,3,4,5").split(",") if x]:
            for name in PAGES641[p]:
                if _E.get("ROWNAMES") and name not in _E["ROWNAMES"].split(","): continue
                toggle_check641(s, p, name)
    if only in ("", "pairs"):
        pair641(s, 3, "MINIS", "GIANT")
        pair641(s, 4, "HORN JUMP", "SUPER HORN JUMP")
    if only in ("", "pairs", "multi"):                    # ONLY=multi: this part alone (the c252 enter() flake after ~6 visits)
        B.enter(s); to_page641(s, 4); r = rowmap641(s); B.toggle(s, r["SUPER HORN JUMP"])
        to_page641(s, 3); r = rowmap641(s); B.toggle(s, r["GHOST"])
        to_page641(s, 2); r = rowmap641(s); B.toggle(s, r["FREEZE TIMER"])
        to_page641(s, 5); r = rowmap641(s); B.toggle(s, r["ALL BUSES"])
        n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
        want = ["SUPER HORN JUMP", "GHOST", "ALL BUSES", "FREEZE TIMER"]
        s.check("4 round-3 / #207 cheats from 4 pages together", got == B.expect(want), B.fmt(got))
        h = s.word(0x80097644)
        s.check("replay header bits 25-30 follow the words (GHOST, ALL BUSES, FREEZE TIMER, SUPER HORN JUMP)",
                (h >> 25) & 0x3F == 0x36, "%08X (bits 25-30 = %X)" % (h, (h >> 25) & 0x3F))
        B.enter(s); to_page641(s, 4); r = rowmap641(s); B.toggle(s, r["SUPER HORN JUMP"])
        to_page641(s, 3); r = rowmap641(s); B.toggle(s, r["GHOST"])
        to_page641(s, 2); r = rowmap641(s); B.toggle(s, r["FREEZE TIMER"])
        to_page641(s, 5); r = rowmap641(s); B.toggle(s, r["ALL BUSES"])
        n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
        s.check("all off again", got == B.expect([]), B.fmt(got))
    if _E.get("SHOTS", "1") != "0" and shots:
        ims = [Image.open(p) for p in shots]
        sh = Image.new("RGB", (sum(i.width for i in ims), ims[0].height))
        for k, i in enumerate(ims): sh.paste(i, (k * ims[0].width, 0))
        sh.save(str(s.dir / "pages641.png"))


def order(lab, names):
    k0 = 0 if len(names) == 8 else 1
    return [lab.get(k0 + i) for i in range(len(names))]


def rowmap(s):
    return {v: k for k, v in B.labels(s).items()}


def minis_giant(s):
    """MINIS (page 1 row 4) on, then GIANT (page 3): GIANT wins; then MINIS again: MINIS wins; then MINIS off. Words checked."""
    B.enter(s); B.toggle(s, 4); B.to_page(s, 3); B.toggle(s, rowmap(s)["GIANT"])
    n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
    s.check("MINIS -> GIANT: GIANT only", got == B.expect(["GIANT"]), B.fmt(got))
    B.enter(s); B.toggle(s, 4)
    n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
    s.check("GIANT -> MINIS: MINIS only", got == B.expect(["MINIS"]), B.fmt(got))
    B.enter(s); B.toggle(s, 4)
    n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
    s.check("MINIS / GIANT: all off", got == B.expect([]), B.fmt(got))


def run_hdr(s):
    """Strategy 23.11. (#205's finding): a #191 bit (DENSE TRAFFIC 0x20, header bit 24) and a round-3 bit (ALL BUSES 0x80, bit 26)
    set in ONE write (the menu writes every word when it is left) must both stay and both reach the header; then both off at once"""
    s.press("triangle"); time.sleep(2)
    for k, (v, want_h) in enumerate(((0xA0, (1 << 24) | (1 << 26)), (0x0, 0), (0x40 | 0x20 | 0x400, (1 << 24) | (1 << 25) | (1 << 29)), (0x0, 0))):
        w0 = s.word(0x800933CC) & ~0x7FC
        s.poke32(0x800933CC, w0 | v)
        B.settle(s, 30)
        w, h = s.word(0x800933CC), s.word(0x80097644)
        s.check("step %d: SPD2 %X kept, header bits %X" % (k, v, want_h), (w & 0x7FC) == v and (h & (0x1F << 25 | 0xF << 21)) == want_h,
                "SPD2 %08X header %08X" % (w, h))


def run(s):
    if C662:                                              # #225
        return run662(s)
    if C641:                                              # #207
        return run641(s)
    only = _E.get("ONLY", "")
    if only == "hdr":
        return run_hdr(s)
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
    if only in ("", "new"):
        for name, p in NEW:
            B.toggle_check(s, p, name)
    if only == "rows":
        for p in [int(x) for x in _E.get("ROWPAGES", "2,3,4").split(",") if x]:   # #206: ROWPAGES=3 = one page per session (enter() flake)
            for name in PAGES[p][:-1]:
                if _E.get("ROWNAMES") and name not in _E["ROWNAMES"].split(","): continue   # #206: ROWNAMES=NOCLIP (enter() flake)
                B.toggle_check(s, p, name)
    if only in ("", "pairs"):
        minis_giant(s)
        B.enter(s); B.to_page(s, 2); B.toggle(s, rowmap(s)["HORN JUMP"])
        B.to_page(s, 2); r = rowmap(s); B.toggle(s, r["GHOST"])
        B.to_page(s, 2); r = rowmap(s); B.toggle(s, r["ALL BUSES"]); B.toggle(s, r["FREEZE TIMER"])
        n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
        want = ["HORN JUMP", "GHOST", "ALL BUSES", "FREEZE TIMER"]
        s.check("4 independent round-3 cheats together", got == B.expect(want), B.fmt(got))
        h = s.word(0x80097644)
        s.record("replay header", detail="0x80097644 = %08X (bits 25-29 = %X)" % (h, (h >> 25) & 0x1F))
        s.check("replay header bits 25-29 follow the words", (h >> 25) & 0x1F == 0x1E, "%08X" % h)
        B.enter(s); B.to_page(s, 2); B.toggle(s, rowmap(s)["HORN JUMP"])
        B.to_page(s, 2); r = rowmap(s); B.toggle(s, r["GHOST"])
        B.to_page(s, 2); r = rowmap(s); B.toggle(s, r["ALL BUSES"]); B.toggle(s, r["FREEZE TIMER"])
        n0 = len(B.left_lines(s)); B.leave(s); got = B.left_words(s, n0)
        s.check("all off again", got == B.expect([]), B.fmt(got))
    if _E.get("SHOTS", "1") != "0" and shots:
        ims = [Image.open(p) for p in shots]
        sh = Image.new("RGB", (sum(i.width for i in ims), ims[0].height))
        for k, i in enumerate(ims): sh.paste(i, (k * ims[0].width, 0))
        sh.save(str(s.dir / "pages.png"))

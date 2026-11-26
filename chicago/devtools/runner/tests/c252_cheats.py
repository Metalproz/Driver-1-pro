"""C252 cheats round (Infrastructure #64 08.11., user probe 44): every cheat row of every page does exactly its own cheat.
Page 2 = LOW GRAVITY, INFINITE MASS, SUPER SPEED, ULTRA SPEED, FEATHER, NIGHTMARE, HELL, PAGE 3 (rows 0-7);
page 3 = LOW POLY, NOCLIP, PING PONG, PING PONG ULTRA, PAGE 1. For each cheat row: menu -> page -> row -> cross ->
triangle, then EVERY cheat word in RAM must be exactly 'only this cheat on' (the word / mask the row stands for), then the
row is toggled off again (all words 0). Exclusive pairs (in the menu's On / Off and in the words after leaving): PING PONG /
ULTRA, SUPER / ULTRA SPEED, NIGHTMARE / HELL (user 08.11.; ULTRA SPEED with NIGHTMARE / HELL allowed). Labels are read from the name pointers (row order = the user's).
The words are taken from the plugin's 'C252 left:' log line (CHI_C252_LOG=1: every cheat word right after the screen is
left): Driver 1's attract demo can start right after a long visit to the Cheats screen and its reset clears every cheat
(Driver 1's own behaviour, also for its own cheats), which made RAM reads after leaving flaky; navigation recovers from it.
ONLY=page1|page2|page3|pairs runs one part; SHOTS=0 no contact sheet."""
import os, time
from PIL import Image

_E = os.environ
SESSION = dict(day=_E.get("DAY44", "var_infra59_chi16_day.lev"), night=_E.get("NIGHT44", "var_infra59_chi16_night.lev"),
               s4=True, env={"CHI_C252": "1", "CHI_C252_LOG": "1"})
CUR, ROWS, UNL, NAMES = 0x801D2E48, 0x800967D8, 0x8008671C, 0x801CEA40
WORDS = {  # cheat -> (word, value when on); words shared by two cheats carry both masks
    "INVINCIBILITY": (0x8009681C, 1), "IMMUNITY": (0x80096820, 1), "REAR WHEEL": (0x8009D8DC, 1), "MINIS": (0x8009D8E0, 1),
    "STILTS": (0x8009D8E4, 1), "LOW GRAVITY": (0x8009D8E8, 1), "ANTIPODEAN": (0x8009D8EC, 1),
    "INFINITE MASS": (0x800933C4, 0x20), "FEATHER": (0x800933C4, 0x100), "SUPER SPEED": (0x800933CC, 1),
    "ULTRA SPEED": (0x800933CC, 2), "NIGHTMARE": (0x800933C8, 1), "HELL": (0x8009342C, 1), "LOW POLY": (0x800937D4, 1),
    "NOCLIP": (0x800937D8, 1), "PING PONG": (0x800937F8, 0x10), "PING PONG ULTRA": (0x800937F8, 0x30)}
if _E.get("CHI_C286", "1") != "0":                     # C286 (#84, default ON since 10.11.): TANK / ONE HIT under PING PONG ULTRA (DMGX bits 0 / 1)
    WORDS.update({"TANK": (0x80093990, 1), "ONE HIT": (0x80093990, 2)})
ALLW = sorted({w for w, _v in WORDS.values()})
PAGE2 = ["LOW GRAVITY", "INFINITE MASS", "SUPER SPEED", "ULTRA SPEED", "FEATHER", "NIGHTMARE", "HELL", "PAGE 3"]
PAGE3 = ["LOW POLY", "NOCLIP", "PING PONG", "PING PONG ULTRA"] + (["TANK", "ONE HIT"] if _E.get("CHI_C286", "1") != "0" else []) + ["PAGE 1"]


def cstr(s, p):
    if not p:
        return ""
    if p < 0x80000000:
        p |= 0x80000000
    b = s.ram(p, 24)
    return b.split(b"\0")[0].decode("latin-1")


def labels(s):
    out = {}
    for k in range(s.word(ROWS)):
        if s.word(UNL + 0x38 * k) == 0xFFFFFFFE:
            out[k] = cstr(s, s.word(NAMES + 4 * k))
    return out


def on_off(s, k):
    return s.word(UNL + 0x38 * k + 4)


def goto(s, row):
    for _ in range(12):
        c = s.word(CUR)
        if c == row:
            return True
        s.fe_press("down" if c < row else "up", gap=0.35)
    return s.word(CUR) == row


def screen_up(s):
    return s.word(0x801CDE5C) == 6 and s.word(0x801CDC8C) == 0x001C0020


def enter(s, first=False):
    if first:
        s.fe_press("triangle"); time.sleep(2)
        for b in ["right"] * 3:
            s.fe_press(b)
    for _try in range(3):
        # main menu (screen 1): the hovered item's menu definition 0x801CDC8C; CHEATS = 0x1C0020 (C213 can move the cursor
        # when a screen is left): right until it is CHEATS, then cross
        for _r in range(7):
            if s.word(0x801CDE5C) != 1 or s.word(0x801CDC8C) == 0x001C0020:
                break
            s.fe_press("right", gap=0.3)
        s.fe_press("cross", gap=0.3)
        if s.wait_for(lambda: screen_up(s), 8, "cheats screen", poll=0.2, fail=False):
            break
    for _try in range(2):                             # attract demo / another screen: back to the main menu, CHEATS = 4th
        if screen_up(s):
            break
        s.record("recover", detail="screen %d: triangle, right x 3, cross" % s.word(0x801CDE5C))
        s.fe_press("triangle"); time.sleep(2)
        for b in ["right"] * 3:
            s.fe_press(b)
        s.fe_press("cross", gap=0.3)
        s.wait_for(lambda: screen_up(s), 8, "cheats screen", poll=0.2, fail=False)
    settle(s)
    if not screen_up(s):
        from runner.session import StepFailed
        raise StepFailed("cheats screen not reached")
    s.record("state after enter", detail="cur %d +4 %s proxies %s words %s" % (s.word(CUR), [on_off(s, r) for r in range(8)],
             [s.word(w) for w in (0x8009681C, 0x80096820, 0x8009D8DC, 0x8009D8E0, 0x8009D8E4, 0x8009D8E8, 0x8009D8EC)], fmt(words(s))))


def to_page(s, n):
    for _ in range(n - 1):
        lab = labels(s)
        k = max(k for k, v in lab.items() if v.startswith("PAGE"))
        for _try in range(4):                         # a loaded PC can drop a short press: retry until the page turned
            goto(s, k); s.fe_press("cross", gap=0.4); settle(s)
            if labels(s) != lab:
                break


def toggle(s, k):
    """cross on row k until its On / Off (+4) flips (a short press can fall between two slow frames)"""
    before = on_off(s, k)
    for _try in range(4):
        goto(s, k); s.fe_press("cross", gap=0.3); settle(s)
        if on_off(s, k) != before:
            return True
    return False


def settle(s, n=20):
    """wait n vblanks (the plugin writes the true words on the vblank after the screen is left; loaded PCs run slowly)"""
    v0 = s.word(0x80095250)
    s.wait_for(lambda: (s.word(0x80095250) - v0) & 0xFFFFFFFF >= n, 20, "%d vblanks" % n, poll=0.05)
    time.sleep(0.25)


def leave(s):
    for _try in range(4):
        s.fe_press("triangle", gap=0.5)
        if s.wait_for(lambda: not screen_up(s), 5, "cheats screen left", poll=0.1, fail=False):
            break
    settle(s)


def words(s):
    return {w: s.word(w) for w in ALLW}


LOGW = [0x8009681C, 0x80096820, 0x8009D8DC, 0x8009D8E0, 0x8009D8E4, 0x8009D8E8, 0x8009D8EC, 0x800933C4, 0x800933C8, 0x800933CC,
        0x8009342C, 0x800937D4, 0x800937D8, 0x800937F8, 0x80093990,   # + C286 DMGX (the plugin's 15th word)
        0x8009D8F0]                                                   # #215 C642 MIRROR (16th, only with CHI_C642)


def left_lines(s):
    import glob
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    if not logs:
        return []
    return [l for l in open(logs[-1], errors="replace") if "C252 left:" in l]


def left_words(s, n0):
    """the cheat words the plugin wrote when the screen was left (its log line after the n0-th one); RAM if no line"""
    t = time.time()
    while time.time() - t < 6:
        ls = left_lines(s)
        if len(ls) > n0:
            v = [int(x, 16) for x in ls[-1].split("words", 1)[1].split()]
            return {w: x for w, x in zip(LOGW, v) if w in ALLW}
        time.sleep(0.3)
    s.record("no 'C252 left:' log line", ok=False)
    return words(s)


def expect(cheats):
    want = {w: 0 for w in ALLW}
    for c in cheats:
        w, v = WORDS[c]
        want[w] |= v
    return want


def fmt(d):
    return " ".join("%X=%X" % (w & 0xFFFF, v) for w, v in d.items() if v)


def toggle_check(s, page, name):
    enter(s); to_page(s, page)
    lab = labels(s)
    p1 = {"INVINCIBILITY": 1, "IMMUNITY": 2, "REAR WHEEL": 3, "MINIS": 4, "STILTS": 5}   # Driver 1's own labels on page 1
    k = [p1[name]] if page == 1 else [r for r, v in lab.items() if v == name]
    if not k:
        s.check("row %s on page %d" % (name, page), False, "%s" % lab); leave(s); return
    k = k[0]
    toggle(s, k)
    shown = on_off(s, k)
    s.record("state before leave", detail="cur %d +4 %s proxies %s" % (s.word(CUR), [on_off(s, r) for r in range(8)],
             [s.word(w) for w in (0x8009681C, 0x80096820, 0x8009D8DC, 0x8009D8E0, 0x8009D8E4, 0x8009D8E8, 0x8009D8EC)]))
    n0 = len(left_lines(s))
    leave(s)
    got = left_words(s, n0)
    s.check("%s: On shown, only its word" % name, shown == 1 and got == expect([name]),
            "row %d shown %d, words: %s" % (k, shown, fmt(got)))
    enter(s); to_page(s, page)
    if on_off(s, k) != 1:                             # Driver 1's attract-demo reset cleared it meanwhile: nothing to turn off
        s.record("cheat already off at entry (attract-demo reset)", detail=name)
    else:
        toggle(s, k)
    n0 = len(left_lines(s))
    leave(s)
    got = left_words(s, n0)
    s.check("%s: off again, no cheat word" % name, got == expect([]), fmt(got))


def run(s):
    only = _E.get("ONLY", "")
    enter(s, first=True)
    s.check("no cheat on at the start", words(s) == expect([]), fmt(words(s)))
    to_page(s, 2)
    lab2 = labels(s)
    s.check("page 2 order (rows 0-7)", [lab2.get(k) for k in range(8)] == PAGE2 and s.word(CUR) == 0,
            "%s cursor %d" % (lab2, s.word(CUR)))
    p2 = s.screenshot("page2")
    to_page(s, 2)   # PAGE 3 row
    lab3 = labels(s)
    s.check("page 3 order (rows 1-%d)" % len(PAGE3), [lab3.get(k) for k in range(1, 1 + len(PAGE3))] == PAGE3, "%s" % lab3)
    p3 = s.screenshot("page3")
    leave(s)
    if only in ("", "page2"):
        for name in PAGE2[:-1]:
            toggle_check(s, 2, name)
    if only in ("", "page3"):
        for name in PAGE3[:-1]:
            toggle_check(s, 3, name)
    if only in ("", "page1"):
        for name in ["INVINCIBILITY", "IMMUNITY", "REAR WHEEL", "MINIS", "STILTS"]:
            toggle_check(s, 1, name)
    if only in ("", "pairs"):
        # PING PONG then ULTRA: ULTRA wins, PING PONG shows Off; then PING PONG again: it wins
        enter(s); to_page(s, 3)
        rp = {v: k for k, v in labels(s).items()}
        toggle(s, rp["PING PONG"])
        toggle(s, rp["PING PONG ULTRA"])
        sh = (on_off(s, rp["PING PONG"]), on_off(s, rp["PING PONG ULTRA"]))
        n0 = len(left_lines(s)); leave(s); got = left_words(s, n0)
        s.check("PING PONG -> ULTRA: ULTRA only", sh == (0, 1) and got == expect(["PING PONG ULTRA"]), "%s %s" % (sh, fmt(got)))
        enter(s); to_page(s, 3); toggle(s, rp["PING PONG"])
        sh = (on_off(s, rp["PING PONG"]), on_off(s, rp["PING PONG ULTRA"]))
        n0 = len(left_lines(s)); leave(s); got = left_words(s, n0)
        s.check("ULTRA -> PING PONG: PING PONG only", sh == (1, 0) and got == expect(["PING PONG"]), "%s %s" % (sh, fmt(got)))
        enter(s); to_page(s, 3); toggle(s, rp["PING PONG"]); leave(s)
        if "TANK" in WORDS:                               # C286: TANK / ONE HIT either-or (the new one wins)
            enter(s); to_page(s, 3)
            toggle(s, rp["TANK"]); toggle(s, rp["ONE HIT"])
            sh = (on_off(s, rp["TANK"]), on_off(s, rp["ONE HIT"]))
            n0 = len(left_lines(s)); leave(s); got = left_words(s, n0)
            s.check("TANK -> ONE HIT: ONE HIT only", sh == (0, 1) and got == expect(["ONE HIT"]), "%s %s" % (sh, fmt(got)))
            enter(s); to_page(s, 3); toggle(s, rp["TANK"])
            sh = (on_off(s, rp["TANK"]), on_off(s, rp["ONE HIT"]))
            n0 = len(left_lines(s)); leave(s); got = left_words(s, n0)
            s.check("ONE HIT -> TANK: TANK only", sh == (1, 0) and got == expect(["TANK"]), "%s %s" % (sh, fmt(got)))
            enter(s); to_page(s, 3); toggle(s, rp["TANK"]); leave(s)
        # user 08.11. (Q107 + correction): either-or SUPER / ULTRA SPEED and NIGHTMARE / HELL; ULTRA SPEED with NIGHTMARE or
        # HELL allowed. SUPER -> ULTRA -> NIGHTMARE -> HELL -> NIGHTMARE -> SUPER
        enter(s); to_page(s, 2)
        r2 = {v: k for k, v in labels(s).items()}
        steps = [("SUPER SPEED", ["SUPER SPEED"]), ("ULTRA SPEED", ["ULTRA SPEED"]),
                 ("NIGHTMARE", ["ULTRA SPEED", "NIGHTMARE"]), ("HELL", ["ULTRA SPEED", "HELL"]),
                 ("NIGHTMARE", ["ULTRA SPEED", "NIGHTMARE"]), ("SUPER SPEED", ["SUPER SPEED", "NIGHTMARE"])]
        for name, want in steps:
            toggle(s, r2[name])
            shown = sorted(n for n, k in r2.items() if n in WORDS and on_off(s, k) == 1)
            s.check("press %s: shown %s" % (name, "+".join(want)), shown == sorted(want), "%s" % shown)
        n0 = len(left_lines(s)); leave(s); got = left_words(s, n0)
        s.check("pairs: words after leaving = SUPER SPEED + NIGHTMARE", got == expect(["SUPER SPEED", "NIGHTMARE"]), fmt(got))
        enter(s); to_page(s, 2)
        for name in ("SUPER SPEED", "NIGHTMARE"):
            toggle(s, r2[name])
        n0 = len(left_lines(s)); leave(s); got = left_words(s, n0)
        s.check("all off at the end", got == expect([]), fmt(got))
    if _E.get("SHOTS", "1") != "0":
        ims = [Image.open(p) for p in (p2, p3)]
        sh = Image.new("RGB", (sum(i.width for i in ims), ims[0].height))
        for k, i in enumerate(ims): sh.paste(i, (k * ims[0].width, 0))
        sh.save(str(s.dir / "pages.png"))

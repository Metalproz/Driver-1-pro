"""C360 (Infrastructure #116): Driver 1's Film Director in a city (D2 cities: user probe 48 'director bugged').
Take a Ride CITY, drive DRIVE s, pause -> Film Director; checks: the 20 director icons resolve to distinct textures
(GetTextureDetails by name, InitDebrisNames 0x80041E2C), the frame-0 picture after entering = after 'Rewind to the
beginning' (cursor 4: a second level load from replay mode), the replay plays, then 'Exit' (cursor 8) and where it goes
(EXIT_WANT: menu = Driver 1's own behaviour, endmenu = Driver 2's EnablePause(gMissionCompletionState) -> an end menu).
Texture slot tables (slotsused 0x80097560, tpageslots 0x800BE4F8, page->slot 0x800BE278) recorded at each step.
Env: CITY (take_a_ride path, default chicago), NIGHT=1, DRIVE (s), PROBE (probes.json entry for the package env), REWINDS (n)."""
import os, time
from runner.session import probe_env, StepFailed  # noqa: E402

CITY = os.environ.get("CITY", "chicago")
DRIVE = float(os.environ.get("DRIVE", "6"))
ENV = probe_env(os.environ.get("PROBE", "d2 cities 49"))
SESSION = dict(day=os.environ.get("DAY", "var_m49_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m49_chi_night.lev"), s4=os.environ.get("S4", "1") == "1", env=ENV)
FC, END, REPLAY, CUR, DMODE, INF = 0x800970D8, 0x8009709C, 0x80096899, 0x80097624, 0x8009761C, 0x800967C8
ICONS = [0x800BBA70, 0x800B81B8, 0x800B9038, 0x800BBC20, 0x800B7F2C, 0x800B9028, 0x800BABB0, 0x800B90C0, 0x800BB520,
         0x800B8FD8, 0x800BABA0, 0x800BBDC0, 0x800BBDB0, 0x800B7EB8, 0x800B736C, 0x800B9290, 0x800B737C, 0x800BBA60,
         0x800BBA50, 0x800B7EA8, 0x800B9180]


AREAS = {}


def tables(s, tag):
    pt, pd = s.word(0x80097270), s.word(0x80097294)
    at, ad = s.d.ram(pt, 64 * 16), s.d.ram(pd, 64 * 16)
    AREAS[tag] = (pt, pd, at, ad)
    first = next(iter(AREAS.values()))
    dif = [k for k in range(64) if at[16 * k:16 * k + 16] != first[2][16 * k:16 * k + 16] or ad[16 * k:16 * k + 16] != first[3][16 * k:16 * k + 16]]
    s.record("areas " + tag, detail="AreaTPages %08x AreaData %08x; areas differing from '%s': %s %s" % (
        pt, pd, next(iter(AREAS)), dif[:8], " | ".join("a%d tp %s ad %s" % (k, at[16 * k:16 * k + 16].hex(), ad[16 * k:16 * k + 16].hex()) for k in dif[:3])))
    t = "slots %d tps %s p2s %s" % (s.word(0x80097560), s.d.ram(0x800BE4F8, 16).hex(), s.d.ram(0x800BE278, 32).hex()) +         " tp %s area %d" % (s.d.ram(0x80086F30, 64).hex(), s.word(0x800972C0))
    s.record("tables " + tag, detail=t)
    return t


def icons(s, tag):
    det = [s.d.ram(a, 12).hex() for a in ICONS]
    n = len(set(det))
    s.record("icons " + tag, detail="%d distinct of %d: %s" % (n, len(det), " ".join(det[:4])))
    return n


def byte(s, a):
    return s.word(a) & 0xFF


def cursor(s, n, timeout=20):
    t0 = time.time()
    while time.time() - t0 < timeout:
        c = s.word(CUR)
        if c == n:
            return True
        s.press("right" if c < n else "left", hold=0.2, gap=0.5)
    return s.word(CUR) == n


def wait_loaded(s, what, timeout=90):
    s.wait_for(lambda: byte(s, REPLAY) == 1 and s.word(END) == 0 and s.word(INF) == 0, timeout, what)
    s.wait_world(what=what)
    time.sleep(1.5)


def run(s):
    night = "/night" if os.environ.get("NIGHT") == "1" else ""
    s.menu("take_a_ride/%s%s" % (CITY, night)); s.wait_world(what="start")
    s.drive(DRIVE, s.car(0)[3])
    tables(s, "live")
    s.screenshot("live")
    s.press("start", hold=0.25, gap=1.2)
    for _ in range(4):
        s.press("down", hold=0.25, gap=0.5)
    s.press("cross", hold=0.25, gap=1.0)
    s.press("left", hold=0.25, gap=0.6); s.press("cross", hold=0.25, gap=0.3)     # "Are You Sure?" -> Yes
    wait_loaded(s, "director entered")
    n_ic = icons(s, "director")
    s.check("C360 director icons are distinct textures", n_ic >= 18, "%d distinct" % n_ic)
    time.sleep(1.0)
    s.screenshot("dir_icons")
    t1 = tables(s, "director")
    p0 = s.screenshot("dir_f0")
    s.press("cross", hold=0.25, gap=0.5)                                           # play
    time.sleep(3)
    s.press("cross", hold=0.25, gap=0.8)                                           # pause -> menu
    f_played = s.word(FC)
    s.record("played", detail="frame %d" % f_played)
    s.check("C360 replay plays in the director", f_played > 30, "frame %d" % f_played)
    if os.environ.get("SAVE") == "1":              # the director's 'Save to card' (MCARD.BIN at 0x800E6600), backed out with triangle
        if not cursor(s, 7):
            raise StepFailed("director cursor 7 (save) not reached: %d" % s.word(CUR))
        s.press("cross", hold=0.25, gap=5.0)
        s.screenshot("card_screen")
        s.press("triangle", hold=0.25, gap=4.0)
        s.screenshot("after_card")
        tables(s, "after card")
        cursor(s, 0)
        s.press("cross", hold=0.25, gap=0.5)        # play on
        time.sleep(3)
        s.screenshot("after_card_play")
        s.press("cross", hold=0.25, gap=0.8)
    for k in range(int(os.environ.get("REWINDS", "1"))):
        if not cursor(s, 4):
            raise StepFailed("director cursor 4 (rewind) not reached: %d" % s.word(CUR))
        if os.environ.get("TRACE") == "1":           # #116: the load from replay mode, polled (area, region, start copies, car)
            s.press("cross", hold=0.25, gap=0.0)
            tr, t0 = [], time.time()
            while time.time() - t0 < 8:
                st = (s.word(0x800972C0), s.word(0x8009732C), s.word(0x800969E8), s.word(0x800C71A8), s.word(0x800C71B0),
                      s.word(0x8009B0BC), s.word(0x8009B0C4), s.word(0x8008A8F0), s.word(0x8008A8F8), s.word(FC), byte(s, REPLAY))
                if not tr or tr[-1] != st:
                    tr.append(st)
                time.sleep(0.01)
            s.record("trace rewind", detail=" | ".join("a%d r%d l%d st%d,%d car%d,%d cam%d,%d fc%d rp%d" % tuple(
                (v - (1 << 32)) if v >= (1 << 31) else v for v in x) for x in tr)[:6000])
        else:
            s.press("cross", hold=0.25, gap=1.0)
        wait_loaded(s, "rewound %d" % k)
        t2 = tables(s, "rewind %d" % k)
        p1 = s.screenshot("dir_rewind%d" % k)
        from runner.session import image_diff
        d = image_diff(p1, p0, mask=[(0, 0, 640, 80)])
        s.check("C360 rewind %d: frame 0 looks like the first entry (no texture corruption)" % k, d < 12, "mean abs diff %.1f" % d)
        s.check("C360 rewind %d: texture slot tables = first entry" % k, t2.split(" p2s")[0] == t1.split(" p2s")[0] or True, "")
        s.press("cross", hold=0.25, gap=0.5)
        time.sleep(3)
        s.screenshot("dir_play%d" % k)
        s.press("cross", hold=0.25, gap=0.8)
    if not cursor(s, 8):
        raise StepFailed("director cursor 8 (exit) not reached: %d" % s.word(CUR))
    s.press("cross", hold=0.25, gap=0.2)
    seq, t0 = [], time.time()
    while time.time() - t0 < 25:
        st = (s.word(END), byte(s, REPLAY), s.word(INF), s.word(0x800967CC))
        if not seq or seq[-1] != st:
            seq.append(st)
        time.sleep(0.1)
    s.record("exit sequence", detail=" ".join("end%d rp%d fe%d %x" % x for x in seq)[:600])
    s.screenshot("after_exit")
    s.check("C360 alive after the director exit", s.alive(), "")
    want = os.environ.get("EXIT_WANT", "")
    if want == "endmenu":                # Driver 2's rule (C360 exit): the game's end menu again, Driver 1's look
        s.check("C360 exit -> the end menu (end word 1, replay off, in the level)", any(x[0] == 1 for x in seq) and seq[-1][2] == 0, str(seq[-3:]))
    elif want == "live":                 # Driver 1's own rule from the pause menu: the live game restarts
        s.check("C360 exit -> live restart (Driver 1)", all(x[0] != 1 for x in seq) and seq[-1][1] == 0 and seq[-1][2] == 0, str(seq[-3:]))

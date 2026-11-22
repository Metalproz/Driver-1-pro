"""C466 (Infrastructure #167, 17.11.): slot states across sessions. Mod-memory blocks are handed out in event order, so a state
saved after another city order restores another layout under the same guest addresses. CHI_C466=1: states carry the layout,
a load compares it first: the state's blocks must be this session's first blocks, else refused with a clear message (nothing
restored).
Test copy states only (the copy's cards/ dir), slot SLOT (default 7).
  MODE=save   Take a Ride SAVECITY (chicago), drive a bit, save slot SLOT.
  MODE=other  Take a Ride OTHER (havana) first = another layout, load slot SLOT: with CHI_C466=1 it must be refused (log
              'C466: slot state refused') and the game keep running in OTHER; without it the load goes through.
              EXPECT=accept with OTHER=SAVECITY (the same city first): the load must go through and the game run on.
  MODE=fresh  at the title (no city yet), load slot SLOT: with CHI_C466=1 refused (the state's host blocks do not exist
              yet); without it the load went through and the game died (FAIL-FAST 0x01000000, 17.11.)."""
import glob, os, time

MODE = os.environ.get("MODE", "save")
SLOT = int(os.environ.get("SLOT", "7"))
SAVECITY = os.environ.get("SAVECITY", "chicago")
OTHER = os.environ.get("OTHER", "havana")
SESSION = dict(day=os.environ.get("DAY", "var_polish_chi13_day.lev"), night=os.environ.get("NIGHTLEV", "var_polish_chi13_night.lev"), s4=True)
VSYNC, FRAME = 0x80095250, 0x800970D8


def log_lines(s, pat):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    return [l.strip() for l in open(logs[-1], errors="replace").read().splitlines() if pat in l] if logs else []


def alive(s, secs=4.0):
    v, f = s.word(VSYNC), s.word(FRAME)
    time.sleep(secs)
    return s.word(VSYNC) != v, s.word(FRAME) != f


def run(s):
    if MODE == "save":
        s.menu("take_a_ride/%s" % SAVECITY)
        s.wait_world(what="start"); s.drive(4)
        r = s.d.cmd("savestate", op="save", slot=SLOT); time.sleep(1.5)
        s.record("save", detail=str(r)[:200])
        s.check("saved", "error" not in str(r).lower() and "fail" not in str(r).lower(), str(r)[:160])
        st = glob.glob(str(s.copy_dir / "cards" / "**" / ("*slot%02d.pst" % SLOT)), recursive=True)
        s.check("state file", bool(st), str(st))
        s.screenshot("saved")
        return
    if MODE == "other":
        s.menu("take_a_ride/%s" % OTHER)
        s.wait_world(what="start"); s.drive(3)
        city0 = s.level_city()
        r = s.d.cmd("savestate", op="load", slot=SLOT); time.sleep(3.0)
        s.record("load", detail=str(r)[:240])
        ref = log_lines(s, "C466: slot state refused")
        s.record("C466 log", detail=" | ".join(ref[:2]))
        a = alive(s)
        s.check("alive after the load", all(a), str(a))
        if os.environ.get("CHI_C466") == "1" and os.environ.get("EXPECT", "refuse") == "refuse":
            s.check("refused with a message", bool(ref), str(ref[:1]))
            s.check("still in %s" % OTHER, s.level_city() == city0, "%s -> %s" % (city0, s.level_city()))
        elif os.environ.get("CHI_C466") == "1":    # EXPECT=accept: OTHER = the state's city entered first
            s.check("accepted", not ref and bool(log_lines(s, "LOADED slot")), str(log_lines(s, "C466")[:2]))
            s.drive(4)
            s.check("alive after driving", all(alive(s)), "")
        s.screenshot("after_load")
        return
    # fresh: at the title
    time.sleep(3.0)
    r = s.d.cmd("savestate", op="load", slot=SLOT); time.sleep(4.0)
    s.record("load", detail=str(r)[:240])
    fol = log_lines(s, "C466 state layout")
    s.record("C466 log", detail=" | ".join(fol[:2] + log_lines(s, "C466 block")[:2]))
    a = alive(s, 6.0)
    s.check("alive after the load", all(a), str(a))
    if os.environ.get("CHI_C466") == "1":   # round 2: a state with blocks this session has not made is refused
        s.check("refused (no city set up yet)", bool(log_lines(s, "C466: slot state refused")), str(log_lines(s, "C466")[:2]))
        return
    s.drive(4)
    s.screenshot("after_load")
    s.check("alive after driving", all(alive(s)), "")

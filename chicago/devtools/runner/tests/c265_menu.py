"""C265 (Infrastructure #64 08.11.): cheats cleared between leaving and re-entering the Cheats screen (3 of ~45 c252_cheats
round trips, Driver 1's STILTS too). Turns REAR WHEEL + STILTS (page 1, Driver 1's own words) and SUPER SPEED (page 2) on,
then runs ROUNDS of menu paths while a RAM-write trace (wtrace) covers the cheat words: idle on the main menu IDLE s
(an attract demo may start), Cheats round trip, Take a Ride city list and back. Every guest write to a cheat word is
recorded with its pc / ra; a check fails when a chosen cheat is off after a path (CLEAR_OK=1: only report).
ONLY_IDLE=1: idle paths only."""
import importlib.util, os, time

_E = os.environ
_spec = importlib.util.spec_from_file_location("c252c", os.path.join(os.path.dirname(os.path.abspath(__file__)), "c252_cheats.py"))
c = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(c)
SESSION = dict(c.SESSION)
ROUNDS = int(_E.get("ROUNDS", "4"))
IDLE = float(_E.get("IDLE", "45"))
WANT = {0x8009D8DC: 1, 0x8009D8E4: 1, 0x800933CC: 1}           # REAR WHEEL, STILTS, SUPER SPEED
RANGES = [(0x8009681C, 0x80096824), (0x8009D8DC, 0x8009D8F0), (0x800933C4, 0x800933D0), (0x80093420, 0x80093430),
          (0x800937D4, 0x800937FC)]


def H(v):
    return int(v, 16) if isinstance(v, str) else v


def trace_arm(s):
    s.d.cmd("wtrace_clear")
    s.d.cmd("wtrace_arm", lo="0x%08X" % 0x8009D8D0, hi="0x%08X" % 0x8009D8F8)


def trace_dump(s, tag):
    ents = s.d.cmd("wtrace_dump", count=4000, addr_lo="0x%08X" % 0x8009D8D0, addr_hi="0x%08X" % 0x8009D8F8).get("entries", [])
    hits = []
    for e in ents:
        a = H(e["addr"]) | 0x80000000
        if any(lo <= a < hi for lo, hi in RANGES):
            hits.append("%08X %s->%s pc %s ra %s f %s" % (a, e.get("old"), e.get("new"), e.get("pc"), e.get("ra"), e.get("frame")))
    s.record("writes " + tag, detail="%d: %s" % (len(hits), hits[:24]))
    s.d.cmd("wtrace_clear")
    return hits


def state(s):
    return {a: s.word(a) for a in WANT}


def main_menu(s):
    return s.word(0x801CDE5C) == 1


def run(s):
    c.enter(s, first=True)
    lab1 = c.labels(s)
    c662 = lab1.get(0) == "CREDITS" and len(lab1) > 1 and not any("REAR" in v.upper() for v in lab1.values())   # #225 C662 (additive)
    if list(lab1.values()) == ["CREDITS"] or c662:                  # #207 C641 layout: RIGHT through the pages, by label
        todo = {"REAR WHEEL", "STILTS", "SUPER SPEED"}
        for _p in range(6):
            lab0 = c.labels(s)
            for _try in range(4):
                s.fe_press("right", gap=0.35); c.settle(s, 8)
                if c.labels(s) != lab0: break
            for k, v in c.labels(s).items():
                if v in todo: c.toggle(s, k); todo.discard(v)
            if not todo: break
    else:
        c.toggle(s, 3); c.toggle(s, 5)                              # REAR WHEEL, STILTS (page 1)
        c.to_page(s, 2)
        r2 = {v: k for k, v in c.labels(s).items()}
        c.toggle(s, r2["SUPER SPEED"])
    c.leave(s)
    s.check("chosen cheats on after leaving", state(s) == WANT, "%s" % state(s))
    trace_arm(s)
    lost = 0
    for r in range(ROUNDS):
        # (a) idle on the main menu (no input): Driver 1's attract demo starts after ~12 s (demo word 0x80096844 = 1) and
        # clears every cheat for the demo; C265: they must be back once the demo is left
        t0 = time.time(); demo = False
        while time.time() - t0 < IDLE:
            demo |= s.word(0x80096844) == 1
            if demo and time.time() - t0 > 8 + 12:
                break
            time.sleep(0.5)
        during = state(s)
        if s.word(0x80096844) == 1:
            s.fe_press("start", gap=1.0)                      # leave the demo (back to the menu)
            s.wait_for(lambda: s.word(0x80096844) == 0 and main_menu(s), 30, "demo left", fail=False)
            time.sleep(1.0)
        st = state(s)
        hits = trace_dump(s, "idle %d" % r)
        s.record("idle %d" % r, detail="%.0f s, demo %s, words in the demo %s, after %s" % (time.time() - t0, demo, during, st))
        s.check("cheats kept / back after idling (round %d, demo %s)" % (r, demo), st == WANT, "%s writes %s" % (st, hits[:6]))
        if st != WANT:
            s.screenshot("lost_idle_%d" % r)
            return
        if _E.get("ONLY_IDLE") == "1":
            continue
        # (b) Cheats round trip
        c.enter(s); c.leave(s)
        st = state(s); hits = trace_dump(s, "cheats trip %d" % r)
        s.check("cheats kept after a Cheats round trip (round %d)" % r, st == WANT, "%s writes %s" % (st, hits[:6]))
        if st != WANT:
            return
        # (c) Take a Ride city list and back (main menu item def 0x1C0038)
        for _k in range(7):
            if s.word(0x801CDC8C) == 0x001C0038:
                break
            s.fe_press("right", gap=0.3)
        s.fe_press("cross", gap=1.0); time.sleep(1.5)
        s.fe_press("triangle", gap=1.0); time.sleep(1.5)
        if not main_menu(s):
            s.fe_press("triangle", gap=1.0); time.sleep(1.0)
        st = state(s); hits = trace_dump(s, "take a ride back %d" % r)
        s.check("cheats kept after Take a Ride and back (round %d)" % r, st == WANT, "%s writes %s" % (st, hits[:6]))
        if st != WANT:
            return
    s.check("alive", s.alive())

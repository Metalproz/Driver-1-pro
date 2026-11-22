"""C84 / C80: Undercover > New Game plays the intro and starts the interview WITH its timer (selector patches off)."""
import os, time

# U2-D: DAY / NIGHTLEV as c190 (opt2d no longer packages). #105: without them the levels of the probe the env comes from
# (PROBE, else the newest probes.json entry): the probe env's CHI_XD_LEVELS=1 needs their _xd pair, which opt2d never had.
def _probe_levels():
    import json
    pr = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "..", "probes.json"), encoding="utf-8"))
    p = pr.get(os.environ.get("PROBE", "")) or [v for v in pr.values() if isinstance(v, dict) and v.get("lev")][-1]
    return os.path.basename(p["lev"]), os.path.basename(p.get("night") or p["lev"].replace("_day.lev", "_night.lev"))


_DAY, _NIGHT = (os.environ.get("DAY"), os.environ.get("NIGHTLEV")) if os.environ.get("DAY") else _probe_levels()
SESSION = dict(day=_DAY, night=os.environ.get("NIGHTLEV", _NIGHT), s4=True)
TIMER, STORE, CLOCK, HITS = 0x801E4278, 0x801E0738, 0x801E0424, 0x801E0D7C


def run(s):
    s.menu("undercover/new_game")
    s.wait_for(lambda: s.word(0x80096834) == 2 and s.word(0x80096808) == 0xAE, 30, "interview level (CITY 2, mission 0xAE)")
    time.sleep(5)
    a = s.word(TIMER); time.sleep(3); b = s.word(TIMER)
    if a == b:                                      # a late start press may have paused the game
        s.press("start", gap=1.0); a = s.word(TIMER); time.sleep(3); b = s.word(TIMER)
    s.check("timer runs", b > a, "timer %#x -> %#x" % (a, b))
    s.check("overlay unpatched", (s.word(STORE), s.word(CLOCK), s.word(HITS)) == (0xAC824278, 0x0C078492, 0xAC8235B8),
            "%08x %08x %08x" % (s.word(STORE), s.word(CLOCK), s.word(HITS)))
    s.screenshot("interview")
    s.hold("cross")
    path, m = s.audio("interview_audio", secs=5.0)
    s.release()
    s.check("audio present", m.get("rms", 0) > 50, str(m))

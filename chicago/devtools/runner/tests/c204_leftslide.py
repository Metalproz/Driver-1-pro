"""C204 (h) (Infrastructure #51 07.11.): the own car Tanner leaves must stay where he left it. Take a Ride CITY (default havana:
its start street slopes and the car still creeps at the exit): get out at once (UP + TRIANGLE, like c204_getin), then sample
car 24 (the parked own car) every 2 s for SECS (default 20): position, heading +0xF8, wheel speed. Check: it moved < 300 and
turned < 128 from car 0 just before the exit (LEFTCAR=0 Havana: 143 / 78, the exit itself). Package = PROBE / newest probes.json entry env + run_env (session.probe_env;
CHI_C204_LEFTCAR=0 from the shell = the static parked car). Found by #51: with LEFTCAR=1 Havana's left car slid ~3900 down
the hill within ~2 s (ws -124591), Chicago's start street turns it ~12 degrees in 11 s; LEFTCAR=0 still."""
import importlib.util, math, os, struct, time
from pathlib import Path
from runner import session as _session
ENV = _session.probe_env()
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "havana")
SECS = float(os.environ.get("SECS", "20"))
_spec = importlib.util.spec_from_file_location("c204_getin_mod", Path(__file__).with_name("c204_getin.py"))
gi = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(gi)


def run(s):
    s.menu("take_a_ride/%s" % CITY); s.wait_world(what=CITY); time.sleep(2)
    gi.stop(s); c0 = gi.car(s, 0); s.record("car before the exit", detail=str(c0))   # the slide happens within the exit
    gi.get_out(s, "own car")
    # #52: the baseline is the car right after the exit (Havana's start rolls back for seconds while the exit is refused:
    # 'car before the exit' can be 600 away from where Tanner actually left it)
    c0 = gi.car(s, 24); s.record("car 24 at the exit", detail=str(c0))
    worst_d = worst_h = 0; t = time.time()
    cs = None; drift_d = drift_h = 0                    # #52 (C220): after the exit has settled (4 s), it must not creep
    while time.time() - t < SECS:
        c = gi.car(s, 24)
        d = math.hypot(c["x"] - c0["x"], c["z"] - c0["z"]); h = abs(((c["h"] - c0["h"] + 2048) % 4096) - 2048)
        worst_d, worst_h = max(worst_d, d), max(worst_h, h)
        if cs is None and time.time() - t >= 4: cs = c
        if cs is not None:
            drift_d = max(drift_d, math.hypot(c["x"] - cs["x"], c["z"] - cs["z"]))
            drift_h = max(drift_h, abs(((c["h"] - cs["h"] + 2048) % 4096) - 2048))
        s.record("car 24", detail="moved %d turned %d ws %d %s" % (d, h, c["ws"], c))
        gi.frames(s, 60)
    s.check("left car stays (moved < 300 after the exit)", worst_d < 300, "max moved %d" % worst_d)
    s.check("left car keeps its heading (< 128)", worst_h < 128, "max turned %d" % worst_h)
    s.check("no creep after it settled (4 s on: moved < 20, turned < 6)", drift_d < 20 and drift_h < 6,
            "drift %d / %d" % (drift_d, drift_h))

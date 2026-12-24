"""gates C446: one Driver 2 chase (MISSION, the variant by CHI_U2_CHASE) with i408's c446 driver, then #403's summary of the log as checks: the right variant,
no set-back, no rescue, never further than LATMAX from the route, the route followed to where the mission ends. GTURBO=0 = the chase at normal speed."""
import contextlib, glob, io, os, re, runpy, sys
E = os.environ; E["TURBO"] = E.get("GTURBO", "1"); E.setdefault("RUNS", "0:3000:1"); E.setdefault("CHEATS", "")
import c446 as C
SESSION = C.SESSION
def run(s):
    C.run(s); l = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)[-1]; b = io.StringIO(); a = sys.argv; sys.argv = ["summ", l]
    try:
        with contextlib.redirect_stdout(b): runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), "c446_summ.py"))
    finally: sys.argv = a
    o = [x for x in b.getvalue().splitlines() if x.startswith("M")]; s.record("chase summary", detail=" || ".join(o)[:900])
    m = re.search(r"M(\d+) sub (\d+): route (\d+) frames, reached (-?\d+) in (\d+) frames.*?lat avg (-?\d+) max (\d+).*?SET-BACKS (\d+) \| rescues (\d+)", o[-1]) if o else None
    if not m: s.check("a chase ran", False, b.getvalue()[:300]); return
    v = list(map(int, m.groups())); s.check("the chase asked for", v[0] == int(E["MISSION"]) and v[1] == int(E["CHI_U2_CHASE"]), str(v[:2])); s.check("no set-back, no rescue", v[7] == 0 and v[8] == 0, "%d / %d" % (v[7], v[8]))
    s.check("stays on Driver 2's route", v[6] <= int(E.get("LATMAX", "600")), "max %d off" % v[6]); s.check("keeps up to the mission's end", v[3] >= int(E.get("REACH", "2400")) and v[4] - v[3] < 100, "route %d after %d frames" % (v[3], v[4]))

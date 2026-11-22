"""C350 (Infrastructure #135): Driver 1 classic stays bit-exact. Undercover > new game (Driver 1's first mission, its
start with no input) with the probe env + CHI_C190_FLOG=1 (one line per game frame: player + a hash of every car struct),
SECS seconds (default 50), native screenshots at a few points. Writes flog.txt (the C190F lines) for a cross-build diff:
python -c "..." compares two runs' flog.txt frame by frame (devtest/infra135/d1cmp.py A B). Check: the mission runs
(>= 100 game frames logged); no U2 cutscene / bars line in the log."""
import os, time
from runner import session as _session

ENV = dict(_session.probe_env(), CHI_C190_FLOG="1")
SESSION = dict(day=os.environ.get("U2_DAY", "var_m49_chi_day.lev"), night=os.environ.get("U2_NIGHT", "var_m49_chi_night.lev"),
               s4=True, env=ENV)
SECS = float(os.environ.get("SECS", "50"))


def run(s):
    s.menu("undercover/new_game")
    t0 = time.time()
    k = 0
    while time.time() - t0 < SECS:
        time.sleep(SECS / 4)
        s.screenshot("d1_%d" % k); k += 1
    import glob
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    log = open(src, encoding="latin1").read()
    fl = [l.split("C190F ", 1)[1] for l in log.splitlines() if "C190F " in l]
    (s.dir / "flog.txt").write_text("\n".join(fl), encoding="utf-8")
    s.record("flog", detail="%d frame lines, first %s last %s; mission %02X CITY %d" % (
        len(fl), fl[0][:40] if fl else "-", fl[-1][:40] if fl else "-", s.word(0x80096808), s.word(0x80096834)))
    s.check("Driver 1 mission runs (>= 100 game frames logged)", len(fl) >= 100, str(len(fl)))
    u2 = [l for l in log.splitlines() if "U2 cutscene" in l or "C350 bars" in l]
    s.check("no U2 cutscene / bars in a Driver 1 mission", not u2, str(u2[:2]))

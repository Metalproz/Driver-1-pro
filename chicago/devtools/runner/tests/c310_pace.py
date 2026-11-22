"""C310 (Infrastructure #104, user 10.11.: 'FPS stays consistent but the game speeds up / slows down, the frames try to catch
up'): game step vs wall time per frame, headless but PACED like a window (runtime test aid PSX_C310_HEADLESS_PACE=1), one CSV
row per pacer call (PSX_C310_LOG) -> devtools/c310_pace.py summary in c310.json.
Env: CITY (default chicago; miami / any take_a_ride name), NIGHT=1, WARM (s, default 10), SECS (default 60), STAND=1 (no
input), LOAD=0.xx + CORE (default 11): laptop sim from the level start (game pinned to CORE + a duty-cycle hog spinning LOAD of
each 100 ms = periodic host stalls, c189_coldstart method), PACE=<max %> -> PSX_C310_PACE (smooth catch-up; unset = old pacer),
PROBE (default 'd2 cities 46': its package env + levels), RUNNER_UNCAP / RUNNER_XDRAW / RUNNER_REWIND as the user plays.
Perf rows: no user game running (memory 'no-tests-while-user-plays')."""
import json, os, shutil, sys, time
from pathlib import Path
from runner import session as _session

HERE = Path(__file__).resolve()
sys.path.insert(0, str(HERE.parents[2]))
import c310_pace  # noqa: E402  (devtools/c310_pace.py)

CITY = os.environ.get("CITY", "chicago")
WARM = float(os.environ.get("WARM", "10"))
SECS = float(os.environ.get("SECS", "60"))
_PROBE = os.environ.get("PROBE", "d2 cities 46")
_PR = json.load(open(HERE.parents[4] / "probes.json", encoding="utf-8"))[_PROBE]
_ENV = _session.probe_env(_PROBE)
_ENV.update({"PSX_C310_HEADLESS_PACE": "1", "PSX_C310_LOG": "c310.csv", "PSX_DISPLAY_RING": "0", "PSX_RECORDERS_OFF": "1"})
if os.environ.get("PACE"):
    _ENV["PSX_C310_PACE"] = os.environ["PACE"]
else:
    os.environ.pop("PSX_C310_PACE", None)
SESSION = dict(day=str(HERE.parents[3] / _PR["lev"]), night=str(HERE.parents[3] / _PR["night"]), s4=True,
               dev_mode=os.environ.get("DEV", "0") == "1", env=_ENV)


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if os.environ.get("NIGHT") == "1" else "")); s.wait_world(what="start")
    hog = None
    if float(os.environ.get("LOAD", "0")) > 0:
        from runner.tests_c189_hog import pin_and_hog
        hog = pin_and_hog(s.p.pid, int(os.environ.get("CORE", "11")), float(os.environ["LOAD"]))
    heading = s.car(0)[3]
    t_meas = None
    try:
        drive = (lambda t: time.sleep(t)) if os.environ.get("STAND") == "1" else (lambda t: s.drive(t, heading))
        drive(WARM)
        t_meas = time.time()
        drive(SECS)
    finally:
        if hog:
            hog.kill()
    try:
        hp = s.d.cmd("host_prof").get("host_prof")
    except Exception as e:
        hp = {"error": str(e)[:100]}
    src = s.copy_dir / "c310.csv" if hasattr(s, "copy_dir") else None
    time.sleep(1.5)                                # the game flushes its log about once a second
    s.check("alive", s.alive())
    src = src or (_session.dt.TEST / s.copy / "c310.csv")
    dst = s.dir / "c310.csv"
    if src.exists():
        shutil.copy(src, dst)
    rows = c310_pace.load(dst) if dst.exists() else []
    skip = 0.0
    if rows and t_meas:                            # measure only the SECS window (rows carry wall microseconds)
        total = (rows[-1]["t_us"] - rows[0]["t_us"]) / 1e6
        skip = max(0.0, total - SECS - 1.5)
    res = {"city": CITY, "load": os.environ.get("LOAD", "0"), "pace": os.environ.get("PACE", ""),
           "uncap": os.environ.get("RUNNER_UNCAP", ""), "xdraw": os.environ.get("RUNNER_XDRAW", ""),
           "summary": c310_pace.summarize(rows, skip, SECS) if rows else {"error": "no log"}, "host_prof": hp}
    (s.dir / "c310.json").write_text(json.dumps(res, indent=1), encoding="utf-8")
    sm = res["summary"]
    s.record("c310", detail=json.dumps({k: sm.get(k) for k in ("game_speed_pct", "frame_ms", "speed_0p5s", "pacer", "busy_pct")}))
    s.check("pace log written", bool(rows), str(dst))

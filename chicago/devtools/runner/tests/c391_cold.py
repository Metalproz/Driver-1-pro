"""C391 (Infrastructure #148): cold first file opens (OneDrive / AV) must not block the emulation thread. Boot -> Take a Ride
CITY (default chicago) -> drive SECS (default 15) with a paced headless window (PSX_C310_HEADLESS_PACE) and the per-vblank
pace log (PSX_C310_LOG) = the frame-time trace. Env passes through: CHI_C391_SIMSLOW=<ms> (test aid: the first open of every
game / disc file sleeps <ms>), CHI_C391_PREFETCH=1 (the fix), CHI_C391_LOG=1 (default here). Result c391.json: the plugin's
'C391 ... game-thread cold opens N (max M ms)' summary, C412 host-gap lines, the longest wall time per pacer call over the
whole run and inside the level, hold on / off. A blocking open shows as a multi-second pacer call + 'C412 main thread away'
+ a '-hoststall' snapshot (runner: dumps fail the run). PROBE (default 'd2 cities 52'): package env + levels.
Silent + invisible (runner defaults: headless, dummy audio)."""
import json, os, re, shutil, sys, time
from pathlib import Path
from runner import session as _session
os.environ["RUNNER_PKGCACHE"] = "0"                     # #406: this test is about cold package files: always build them

HERE = Path(__file__).resolve()
sys.path.insert(0, str(HERE.parents[2]))
import c310_pace  # noqa: E402

CITY = os.environ.get("CITY", "chicago")
SECS = float(os.environ.get("SECS", "15"))
_PROBE = os.environ.get("PROBE", "d2 cities 52")
_PR = json.load(open(HERE.parents[4] / "probes.json", encoding="utf-8"))[_PROBE]
_ENV = _session.probe_env(_PROBE)
_ENV.update({"PSX_C310_HEADLESS_PACE": "1", "PSX_C310_LOG": "c310.csv", "CHI_C391_LOG": os.environ.get("CHI_C391_LOG", "1")})
for k in ("CHI_C391_SIMSLOW", "CHI_C391_PREFETCH", "CHI_C391_THREADS", "CHI_C391_GATE_MAX_S"):
    if os.environ.get(k):
        _ENV[k] = os.environ[k]
SESSION = dict(day=str(HERE.parents[3] / _PR["lev"]), night=str(HERE.parents[3] / _PR["night"]), s4=True,
               dev_mode=os.environ.get("DEV", "1") == "1", env=_ENV)


def run(s):
    t_menu = time.time()
    s.menu("take_a_ride/%s" % CITY); s.wait_world(what="start")
    t_level = time.time()
    s.drive(SECS, s.car(0)[3])
    time.sleep(1.5)
    s.check("alive", s.alive())
    src = s.copy_dir / "c310.csv"
    dst = s.dir / "c310.csv"
    if src.exists():
        shutil.copy(src, dst)
    rows = c310_pace.load(dst) if dst.exists() else []
    log = ""
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime) + [str(s.copy_dir / "run.log")]
    for cand in [Path(x) for x in logs[-2:]]:
        if cand.exists() and cand.stat().st_mtime > s.t0:
            log = cand.read_text(encoding="utf-8", errors="replace"); break
    c391 = [l.strip() for l in log.splitlines() if "C391" in l]
    c412 = [l.strip() for l in log.splitlines() if "C412" in l or "starvation" in l or "host stall" in l]
    walls = []
    if rows:
        keys = [k for k in rows[0] if "wall" in k or k.endswith("_us")]
        t0 = rows[0]["t_us"]
        prev = t0
        for r in rows:
            walls.append(((r["t_us"] - t0) / 1e6, (r["t_us"] - prev) / 1e3)); prev = r["t_us"]
    total = (rows[-1]["t_us"] - rows[0]["t_us"]) / 1e6 if rows else 0
    lvl_from = max(0.0, total - (time.time() - t_level))         # rows in the level (time since wait_world started)
    lv = [w for t, w in walls if t >= lvl_from]
    res = {"city": CITY, "secs": SECS, "env": {k: v for k, v in _ENV.items() if k.startswith("CHI_C391")},
           "max_gap_ms_all": round(max((w for _, w in walls), default=0), 1),
           "max_gap_ms_level": round(max(lv, default=0), 1),
           "gaps_over_250ms": [(round(t, 1), round(w)) for t, w in walls if w > 250][:40],
           "level_rows": len(lv), "menu_to_level_s": round(t_level - t_menu, 1),
           "c391": c391[-12:], "c412": c412[:12], "dumps": getattr(s, "new_dumps", [])}
    (s.dir / "c391.json").write_text(json.dumps(res, indent=1), encoding="utf-8")
    s.record("c391", detail=json.dumps({k: res[k] for k in ("max_gap_ms_all", "max_gap_ms_level", "menu_to_level_s")})
             + " | " + (c391[-1][:220] if c391 else "no C391 summary"))
    s.check("pace log written", bool(rows), str(dst))

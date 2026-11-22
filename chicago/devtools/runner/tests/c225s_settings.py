"""C225 / Q101 (Infrastructure #56): renderer + PGXP from Settings. MODE=fresh: the copy has NO settings.toml (fresh
install) -> expect Vulkan + PGXP on. MODE=copy SETTINGS_FROM=<settings.toml> [STATE_FROM=<mods/state.toml>]: the copy
gets that settings.toml (+ state) -> EXPECT_RENDERER (vulkan|opengl|software) / EXPECT_PGXP (1|0). Checks the run log's
renderer / PGXP lines, host_prof's renderer, the GPU worker line, then Take a Ride CITY (default miami) drives 4 s
(frames advance) and takes a present_shot. Windowed (DT_WINDOWED=1)."""
import os, re, shutil, time
from pathlib import Path
from runner import session as _session
dt = _session.dt

SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def _log(s):
    # the game's stdout (renderer / PGXP lines): dev/logs/<newest>.log with dev mode on, else run.log
    logs = [x for x in (s.copy_dir / "dev" / "logs").glob("*.log") if os.path.getmtime(x) > s.t0 - 5]
    src = max(logs, key=os.path.getmtime) if logs else s.copy_dir / "run.log"
    txt = src.read_text(errors="replace") if src.exists() else ""
    rl = s.copy_dir / "run.log"
    return txt + (rl.read_text(errors="replace") if rl.exists() and rl != src else "")


def run(s):
    mode = os.environ.get("MODE", "fresh")
    exp_r = os.environ.get("EXPECT_RENDERER", "vulkan")
    exp_p = os.environ.get("EXPECT_PGXP", "1") == "1"
    lg = _log(s)
    m = re.search(r"renderer backend requested: (\w+)", lg)
    s.check("renderer requested %s" % exp_r, bool(m) and m.group(1) == exp_r, m.group(0) if m else "no line")
    hp = s.d.cmd("host_prof", reset=1)
    time.sleep(1.0)
    hp = s.d.cmd("host_prof").get("host_prof") or {}
    s.record("host_prof", detail="renderer %s gpu %s" % (hp.get("renderer"), hp.get("gpu")))
    want = {"vulkan": "vulkan", "opengl": "opengl", "software": "software"}[exp_r]
    s.check("active renderer %s" % want, str(hp.get("renderer", "")).startswith(want), str(hp.get("renderer")))
    pg = re.search(r"geometry correction (on|off).*?perspective[^ ]* (on|off)", lg)
    pg_on = bool(re.search(r"(?i)geometry[_ ]correction[^\n]*\bon\b", lg))
    s.record("pgxp line", detail=(re.search(r"(?m)^.*(?:geometry correction|PGXP).*$", lg) or [""])[0][:200])
    s.check("PGXP %s" % ("on" if exp_p else "off"), pg_on == exp_p, "log says %s" % ("on" if pg_on else "off"))
    wk = re.search(r"C205 gpu worker: [^\n]*", lg)
    s.record("worker", detail=wk.group(0) if wk else "none")
    s.menu("take_a_ride/%s" % os.environ.get("CITY", "miami"))
    s.wait_world(what="start")
    time.sleep(2)
    s.screenshot("native")
    try:
        s.d.cmd("present_shot", path=str(s.dir / "present.png")); time.sleep(1.0)
    except Exception:
        pass
    f0 = s.word(0x800970D8)
    s.drive(4.0, s.car(0)[3])
    f1 = s.word(0x800970D8)
    s.check("frames advance", (f1 - f0) & 0xFFFFFFFF > 30, str((f1 - f0) & 0xFFFFFFFF))
    s.check("alive", s.alive())

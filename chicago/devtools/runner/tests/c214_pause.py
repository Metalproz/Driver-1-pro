"""C214 (user 07.11., probe 42: "in the pause screen (or when a gameover happens), the FPS is really low"): Take a Ride
CITY (default chicago), Invincibility on, drive WARM s, then pause (START) for SECS s, resume, drive 3 s, then wreck the
car (damage = max, Invincibility off) and stay on the game-over screen SECS s. Per second (own debug connection): the
overlay's drawn FPS (display buffer changes, = what the user sees), game frames, in-level menu frames (FUN_80025C04's
counter 0x80097534), EMU %, process cores. Per phase host_prof (guest / GPU / present / pacer ms per vblank).
NOEXE=1 = end-user layout (game.toml exe -> a missing file: the text guard is armed from the disc's exe, C209T blesses).
Perf rows: DT_WINDOWED=1 DT_NORMAL_PRIORITY=1, renderer via CHI_FEATURES_ON, RUNNER_XDRAW=1 (Extra draw), RUNNER_UNCAP=200
(Uncap on, adaptive), PROBE="d2 cities 42" (its package env), no user game running."""
import ctypes, glob, json, os, re, threading, time
from pathlib import Path
from runner import session as _session
dt = _session.dt

CITY = os.environ.get("CITY", "chicago")
WARM = float(os.environ.get("WARM", "15"))
SECS = float(os.environ.get("SECS", "12"))
# #50: PROBE's env + run_env (RUN_ENV="K=V,.." replaces the run_env, "" = none); shell CHI_* win (session.probe_env)
_PENV = _session.probe_env(default_newest=False) if os.environ.get("PROBE") else {}
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True,
               dev_mode=os.environ.get("DEV", "1") == "1", env={**_PENV, "CHI_UA_LOG": "1"})
FC, VB, MENUF, INV, DMG, MAXD = 0x800970D8, 0x80095250, 0x80097534, 0x8009681C, 0x8009B220, 0x80096E7C
K = ctypes.WinDLL("kernel32"); K.OpenProcess.restype = ctypes.c_void_p
ST = {"stop": False, "ph": "level", "series": [], "stats": None}

_orig_launch = dt.launch


def _launch(name, port, timeout=90):
    if os.environ.get("NOEXE") == "1":                  # end-user layout (C209): no loose exe next to the game
        gt = dt.TEST / name / "game.toml"
        txt = gt.read_text(encoding="utf-8")
        txt = re.sub(r'(?m)^exe = ".*"$', 'exe = "D:/nonexistent_c214/SLUS_008.42"', txt)
        gt.write_text(txt, encoding="utf-8")
    return _orig_launch(name, port, timeout)


dt.launch = _launch


def _cpu(h):
    c, e, k, u = (ctypes.c_ulonglong() for _ in range(4))
    K.GetProcessTimes(h, ctypes.byref(c), ctypes.byref(e), ctypes.byref(k), ctypes.byref(u))
    return (k.value + u.value) / 1e7


def _stats_addr(copy_dir, t0):
    for _ in range(30):
        logs = sorted(glob.glob(str(copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
        cands = ([logs[-1]] if logs and os.path.getmtime(logs[-1]) > t0 - 300 else []) + [str(copy_dir / "run.log")]
        for lg in cands:
            try:
                m = re.search(r"FPS stats at 0x([0-9A-Fa-f]{8})", open(lg, encoding="utf-8", errors="replace").read())
                if m:
                    return int(m.group(1), 16)
            except OSError:
                pass
        time.sleep(1)
    return None


def _sampler(port, pid, sa):
    d = dt.Dbg(port=port)
    h = ctypes.c_void_p(K.OpenProcess(0x0400 | 0x1000, False, pid))
    last = None
    while not ST["stop"]:
        time.sleep(1.0)
        try:
            v, f, m = d.word(VB), d.word(FC), d.word(MENUF)
            drawn = d.word(sa + 12) if sa else 0
        except Exception:
            continue
        now, cpu = time.time(), _cpu(h)
        if last:
            w = now - last[0]
            ST["series"].append({"t": round(now, 1), "ph": ST["ph"], "emu": round(((v - last[1]) & 0xFFFFFFFF) / w / 59.94 * 100),
                                 "drawn_fps": round(((drawn - last[4]) & 0xFFFFFFFF) / w, 1),
                                 "game_fps": round(((f - last[2]) & 0xFFFFFFFF) / w, 1),
                                 "menu_fps": round(((m - last[3]) & 0xFFFFFFFF) / w, 1),
                                 "cpu": round((cpu - last[5]) / w, 2)})
        last = (now, v, f, m, drawn, cpu)


def _stats(xs):
    if not xs:
        return {}
    a = lambda k: round(sum(x[k] for x in xs) / len(xs), 1)
    return {"n": len(xs), "drawn_fps": a("drawn_fps"), "drawn_min": min(x["drawn_fps"] for x in xs), "game_fps": a("game_fps"),
            "menu_fps": a("menu_fps"), "emu": a("emu"), "cores": a("cpu")}


def _hp(s, reset=False):
    try:
        hp = s.d.cmd("host_prof", **({"reset": 1} if reset else {})).get("host_prof")
    except Exception as e:
        return {"error": str(e)[:100]}
    if reset or not isinstance(hp, dict) or not hp.get("vblanks"):
        return hp
    vb = hp["vblanks"]
    return {k: round(hp.get(k, 0) / vb, 2) for k in ("guest_ms", "gpu_cmd_ms", "present_ms", "pace_ms", "spu_ms", "rewind_ms")} | \
           {"vblanks": vb, "thread_busy_pct": round(100 * hp.get("thread_cpu_ms", 0) / max(1, hp.get("wall_ms", 1)))}


def _phase(s, name, secs, act=None):
    ST["ph"] = name
    _hp(s, reset=True)
    if act:
        act(secs)
    else:
        time.sleep(secs)
    hp = _hp(s)
    ST["ph"] = name + "_end"
    return hp


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if os.environ.get("NIGHT") == "1" else "")); s.wait_world(what="start")
    s.poke32(INV, 1)
    sa = _stats_addr(s.copy_dir, s.t0)
    s.record("stats", detail="FPS stats at %s" % (hex(sa) if sa else None))
    threading.Thread(target=_sampler, args=(s.port, s.p.pid, sa), daemon=True).start()
    heading = s.car(0)[3]
    res = {"city": CITY, "features": os.environ.get("CHI_FEATURES_ON", ""), "xdraw": os.environ.get("RUNNER_XDRAW", ""),
           "uncap": os.environ.get("RUNNER_UNCAP", ""), "noexe": os.environ.get("NOEXE", ""), "phases": {}}
    res["phases"]["drive"] = {"hp": _phase(s, "drive", WARM, lambda t: s.drive(t, heading))}
    s.d.cmd("clear_input")
    s.press("start", gap=1.0)
    res["phases"]["pause"] = {"hp": _phase(s, "pause", SECS)}
    if os.environ.get("SHOT") == "1":
        s.screenshot("pause_%s" % CITY)
    s.press("start", gap=1.0)                           # resume
    res["phases"]["drive2"] = {"hp": _phase(s, "drive2", 4, lambda t: s.drive(t, heading))}
    if os.environ.get("GAMEOVER", "1") == "1":
        s.poke32(INV, 0)
        mx = s.word(MAXD) & 0xFFFF
        for b in range(2):
            s.d.cmd("write_ram", addr="0x%08X" % (DMG + b), val=(mx >> (8 * b)) & 0xFF)
        t0 = time.time()                                 # wait for the game-over menu: menu frames run, game frames stop
        m0 = s.word(MENUF)
        while time.time() - t0 < 25 and ((s.word(MENUF) - m0) & 0xFFFFFFFF) < 10:
            time.sleep(0.5)
        s.record("gameover", detail="menu frames after %.1f s" % (time.time() - t0))
        time.sleep(1.0)
        res["phases"]["gameover"] = {"hp": _phase(s, "gameover", SECS)}
        if os.environ.get("SHOT") == "1":
            s.screenshot("gameover_%s" % CITY)
    ST["stop"] = True; time.sleep(1.2)
    for ph in res["phases"]:
        res["phases"][ph]["sec"] = _stats([x for x in ST["series"] if x["ph"] == ph][1:])   # first second = transition
    (s.dir / "c214.json").write_text(json.dumps(res, indent=1), encoding="utf-8")
    (s.dir / "series.json").write_text(json.dumps(ST["series"]), encoding="utf-8")
    s.record("c214", detail=json.dumps({p: {**v["sec"], **{k: v["hp"].get(k) for k in ("guest_ms", "pace_ms", "thread_busy_pct")}}
                                         for p, v in res["phases"].items() if isinstance(v.get("hp"), dict)})[:1500])
    s.check("alive", s.alive())

"""#211 C647 (copy of c202_nm): probe-58 env (env + run_env, I211_ENV="K=V,.." wins), var_m57 levels, per-vblank pace log
(PSX_C310_LOG -> pace.csv in the run dir), hostprof over ALL threads (PROF=1). Was: C202 (Infrastructure #23, user 05.11.: Nightmare drops to 15 FPS on the desktop with Beetle 4x + Uncap CPU): Take a Ride
CITY (default miami), Invincibility on, NIGHTMARE on (NM=0: off), drive WARM + SECS s. Per second (own debug connection):
wall FPS (game frames / wall s), EMU % (vblanks / 59.94), process cores, Uncap log lines (CHI_UA_LOG=1 is set). Over the
SECS window: host_prof (main-thread split guest / GPU commands / SPU / present / pacer / mods), PROF=1 = hostprof thread
samples with symbols (PROBE = probes.json name: its package env; SYMS = llvm-nm -n file of the exe) into the run dir. Pursuer count at the end.
Perf rows: DT_WINDOWED=1 DT_NORMAL_PRIORITY=1 PSX_DISPLAY_RING=0 PSX_RECORDERS_OFF=1 DEV=0, no user game running.
Renderer from CHI_FEATURES_ON (e.g. psx.enhancement.gpu-renderer:gpu-renderer:scale=4|variant=beetle); Uncap from
RUNNER_UNCAP (any value > 100 = on, adaptive) or CHI_UNCAP_FIXED=N (fixed N %). STAND=1 = no input (headless
without DT_WINDOWED runs unpaced: EMU % = throughput, the cost benchmark).
C209: POSE="x,z,heading" teleports there after the start (dense-spot rows); the per-second series carries the player
position; LOAD=0.62 (CORE=3) pins the game to one core with a hog after the start (laptop sim); c202.json gains work_ms_per_frame = (wall - pacer idle) / game frames over the SECS window."""
import ctypes, glob, json, os, subprocess, sys, threading, time
from pathlib import Path
from runner import session as _session
dt = _session.dt

CITY = os.environ.get("CITY", "miami")
NM = os.environ.get("NM", "1") == "1"
WARM = float(os.environ.get("WARM", "15"))
SECS = float(os.environ.get("SECS", "40"))
_PENV = _session.probe_env(os.environ.get("PROBE", "d2 cities 58"))
for kv in os.environ.get("I211_ENV", "").split(","):
    if "=" in kv:
        k, v = kv.split("=", 1); _PENV[k] = v
_SPOTS = json.load(open(Path(__file__).resolve().parents[2] / "spots.json"))
SESSION = dict(day="var_m57_chi_day.lev", night="var_m57_chi_night.lev", s4=True,
               dev_mode=os.environ.get("DEV", "1") == "1", env={**_PENV, "CHI_UA_LOG": "1"},
               copy=os.environ.get("I211_COPY", "infra211a"), port=4465, build="build-test",
               start=tuple(_SPOTS[os.environ["SPOT"]]["d2"]) if os.environ.get("SPOT") else None)
FC, VB, NGHT, INV, REC = 0x800970D8, 0x80095250, 0x800933C8, 0x8009681C, 0x80098950
K = ctypes.WinDLL("kernel32"); K.OpenProcess.restype = ctypes.c_void_p
ST = {"stop": False, "ph": "level", "series": []}


def _cpu(h):
    c, e, k, u = (ctypes.c_ulonglong() for _ in range(4))
    K.GetProcessTimes(h, ctypes.byref(c), ctypes.byref(e), ctypes.byref(k), ctypes.byref(u))
    return (k.value + u.value) / 1e7


def _logfile(copy_dir, t0):
    logs = sorted(glob.glob(str(copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    if logs and os.path.getmtime(logs[-1]) > t0 - 5:
        return logs[-1]
    p = copy_dir / "run.log"
    return str(p) if p.exists() else None


def _sampler(port, pid, copy_dir, t0):
    d = dt.Dbg(port=port)
    h = ctypes.c_void_p(K.OpenProcess(0x0400 | 0x1000, False, pid))
    log, pos, last = None, 0, None
    while not ST["stop"]:
        time.sleep(1.0)
        try:
            v, f = d.word(VB), d.word(FC)
        except Exception:
            continue
        now, cpu = time.time(), _cpu(h)
        lines = []
        log = log or _logfile(copy_dir, t0)
        if log:
            try:
                with open(log, encoding="utf-8", errors="replace") as fh:
                    fh.seek(pos); txt = fh.read(); pos = fh.tell()
                lines = [l.strip().replace("driver.personal: ", "")[:120] for l in txt.splitlines()
                         if "Uncap" in l or "C195" in l or "C189" in l or "CPU ceiling" in l or "emulation" in l]
            except OSError:
                pass
        try:
            xyz = d.pos()
        except Exception:
            xyz = None
        if last:
            w = now - last[0]
            dv, df = (v - last[1]) & 0xFFFFFFFF, (f - last[2]) & 0xFFFFFFFF
            ST["series"].append({"t": round(now - t0, 1), "ph": ST["ph"], "emu": round(dv / w / 59.94 * 100),
                                 "fps": round(df / w, 1), "cpu": round((cpu - last[3]) / w, 2),
                                 **({"xz": [xyz[0], xyz[2]]} if xyz else {}),
                                 **({"log": lines} if lines else {})})
        last = (now, v, f, cpu)


_orig_launch = dt.launch


def oc_host_name():
    """The game's Uncap memory file name (driver_gameplay.c c189_init / C632 c632_path): the PC name (CHI_C189_HOST,
    COMPUTERNAME, HOSTNAME, else 'host') sanitised to [A-Za-z0-9-] (others '_', max 47 bytes); C632 (default on):
    oc_host_<FNV-1a 32-bit of it, 8 lowercase hex>.txt, CHI_C632=0: oc_host_<name>.txt."""
    m = os.environ.get("CHI_C189_HOST") or os.environ.get("COMPUTERNAME") or os.environ.get("HOSTNAME") or "host"
    raw = m.encode("mbcs" if os.name == "nt" else "utf-8", "replace")[:47]
    nm = bytes(c if (65 <= c <= 90 or 97 <= c <= 122 or 48 <= c <= 57 or c == 45) else 95 for c in raw).decode() or "host"
    if os.environ.get("CHI_C632", "") == "0":
        return "oc_host_%s.txt" % nm
    h = 2166136261
    for c in nm.encode():
        h = ((h ^ c) * 16777619) & 0xFFFFFFFF
    return "oc_host_%08x.txt" % h


def _launch(name, port, timeout=90):
    """OCFILE=path: copy that Uncap memory file into the copy under the game's name for it (oc_host_name(), C632) before
    the launch (C202: the user's desktop file 'ok=150 fail=175' = the state the new candidate meets)."""
    if os.environ.get("OCFILE"):
        (dt.TEST / name / oc_host_name()).write_bytes(Path(os.environ["OCFILE"]).read_bytes())
    return _orig_launch(name, port, timeout)


dt.launch = _launch


def pursuers(s):
    raw = s.ram(REC, 0x50 * 24)
    return sum(1 for i in range(24) if raw[i * 0x50 + 1] == 4 and raw[i * 0x50 + 5])


def stats(xs):
    if not xs:
        return {}
    f = [x["fps"] for x in xs]
    return {"n": len(xs), "fps_avg": round(sum(f) / len(f), 1), "fps_min": min(f),
            "fps_lt25_pct": round(100 * sum(1 for v in f if v < 25) / len(f)),
            "emu_avg": round(sum(x["emu"] for x in xs) / len(xs)), "cores_avg": round(sum(x["cpu"] for x in xs) / len(xs), 2)}


def _pace_env():
    pass


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if os.environ.get("NIGHT") == "1" else "")); s.wait_world(what="start")
    s.poke32(INV, 1)
    if NM:
        s.poke32(NGHT, 1)
    hog = None
    if float(os.environ.get("LOAD", "0")) > 0:          # C209: short host (laptop sim, c189_coldstart method) from here on
        from runner.tests_c189_hog import pin_and_hog
        hog = pin_and_hog(s.p.pid, int(os.environ.get("CORE", "3")), float(os.environ["LOAD"]))
    if os.environ.get("POSE"):                          # C209: a dense spot (x, z, heading rad)
        x, z, hd = (float(v) for v in os.environ["POSE"].split(","))
        s.pose(int(x), int(z), hd)
    threading.Thread(target=_sampler, args=(s.port, s.p.pid, s.copy_dir, time.time()), daemon=True).start()
    heading = s.car(0)[3]
    ST["ph"] = "warm"
    drive = (lambda t: time.sleep(t)) if os.environ.get("STAND") == "1" else (lambda t: s.drive(t, heading))   # STAND=1: no input
    drive(WARM)
    if os.environ.get("NOPACE") == "1":                 # #211: unpaced throughput window (every vblank still presented)
        s.d.cmd("c225_bench", nopace=1)
    ST["ph"] = "meas"
    try:
        s.d.cmd("host_prof", reset=1)
    except Exception:
        pass
    try:                                                # #211: interpreted (dirty-RAM) guest code over the window
        dr0 = s.d.cmd("dirty_ram_stats"); fdr0 = s.word(FC)
    except Exception:
        dr0 = None
    prof = None
    if os.environ.get("PROF") == "1":
        prof = subprocess.Popen([sys.executable, str(Path(__file__).resolve().parents[2] / "hostprof.py"), str(s.p.pid),
                                 "--secs", str(int(SECS)), "--interval", os.environ.get("PROF_MS", "1"),
                                 "--top", "60"] + ([] if os.environ.get("PROF_ALL", "1") == "1" else ["--main"]) + ["--map", os.environ.get("SYMS", "")],
                                stdout=open(s.dir / "hostprof.txt", "w"), stderr=subprocess.STDOUT)
    drive(SECS)
    ST["ph"] = "end"
    if os.environ.get("NOPACE") == "1":
        s.d.cmd("c225_bench", nopace=0)
    if hog:
        hog.kill()
    try:
        hp = s.d.cmd("host_prof").get("host_prof")
    except Exception as e:
        hp = {"error": str(e)[:100]}
    if prof:
        prof.wait(180)
    dr = None
    if dr0:
        try:
            dr1 = s.d.cmd("dirty_ram_stats"); fr_ = max(1, (s.word(FC) - fdr0) & 0xFFFFFFFF)
            pa = {e["pc"]: e.get("insns", 0) for e in dr0.get("per_pc", [])}
            top = sorted(((e.get("insns", 0) - pa.get(e["pc"], 0), e["pc"]) for e in dr1.get("per_pc", [])), reverse=True)[:15]
            dr = {"frames": fr_, "insns_pf": round((dr1["insns_run"] - dr0["insns_run"]) / fr_),
                  "blocks_pf": round((dr1["blocks_run"] - dr0["blocks_run"]) / fr_),
                  "handoffs_pf": round((dr1["native_handoffs"] - dr0["native_handoffs"]) / fr_),
                  "top": [[pc, round(n / fr_)] for n, pc in top if n > 0]}
        except Exception as e:
            dr = {"error": str(e)[:100]}
    np_ = pursuers(s)
    ST["stop"] = True; time.sleep(1.2)
    meas = [x for x in ST["series"] if x["ph"] == "meas"]
    fr = 0.0
    if isinstance(hp, dict) and meas:                   # C209: host work per game frame over the window
        fr = sum(x["fps"] for x in meas)
    work_pf = round((hp.get("wall_ms", 0) - hp.get("pace_ms", 0)) / fr, 2) if fr and isinstance(hp, dict) else None
    res = {"work_ms_per_frame": work_pf, "pose": os.environ.get("POSE", ""),"city": CITY, "nightmare": NM, "features": os.environ.get("CHI_FEATURES_ON", ""),
           "uncap": os.environ.get("RUNNER_UNCAP", ""), "fixed": os.environ.get("CHI_UNCAP_FIXED", ""),
           "pursuers_end": np_, "meas": stats(meas), "warm": stats([x for x in ST["series"] if x["ph"] == "warm"]),
           "host_prof": hp, "dirty_ram": dr}
    (s.dir / "c202.json").write_text(json.dumps(res, indent=1), encoding="utf-8")
    (s.dir / "series.json").write_text(json.dumps(ST["series"]), encoding="utf-8")
    s.record("c202", detail=json.dumps({k: res[k] for k in ("city", "nightmare", "pursuers_end", "meas", "warm", "work_ms_per_frame")}))
    if os.environ.get("SHOT") == "1":
        s.screenshot("c202_end_%s" % CITY)
    stall = [x["t"] for x in meas if x["fps"] == 0]
    s.check("game frames advance every second", not stall, "no game frame in %d s from t=%s" % (len(stall), stall[:1]))
    s.check("alive", s.alive())

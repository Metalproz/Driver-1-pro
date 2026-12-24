"""gates.py - the standard probe gates with one command (workers only, never shipped).

  python gates.py --build DIR --entry ENTRY.json [--quick] [--only a,b] [--skip a,b] [--extra FILE] [--set K=V ...] [--lanes N] [--again] [--list]

  --build   the probe build (relative to the app or absolute); --entry  its probes.json entry file ({name: {env, run_env, lev, night, ..}})
  --quick   the 4 shortest jobs that catch a broken build, about 2 minutes; --only / --skip  job names or gate names (c190, c904 ..., see --list)
  --extra   the probe's own tests, one per line as in #408's lists:  LABEL TEST [K=V ...]   (TEST = a runner test or a .py path; needs a verdict line)
  --wait-free  start no job while the user plays (needed for times and for the normal-speed run). Play mode otherwise: 1 lane (slot.py), timeouts x3,
            LOAD = all checks passed but the PC was too busy: not a PASS, run it again
  --once    no second run after a FAIL (while writing a test)
  --set     changes the entry's environment for every job (strictness checks: --set CHI_C904=0); --again  ignores earlier results; --normal  no turbo at all
Uses as many copies at once as slot.py allows right now (every job takes its own slot). A PASS with the same exe, build files, environment and test files is not
run again. A FAIL runs a second time and both results are shown; only a first-time PASS counts as PASS (exit code 0; 2 = passed only the second time; 1 = FAIL).
Every run's game.log is searched for FATAL, PRIM OVER, C117, unknown command, dev dumps; a hit fails the job. Results: DATA/results.json, DATA/out/.
"""
import argparse, hashlib, json, os, re, shlex, shutil, socket, subprocess, sys, threading, time
from pathlib import Path
HERE = Path(__file__).resolve().parent
APP = next(p for p in HERE.parents if (p / "driver_personal").is_dir() and (p / "devtest").is_dir()); TEST = APP / "devtest"; DEV = Path(os.environ.get("GATES_DEV") or APP / "driver_personal/chicago/devtools")
DATA = Path(os.environ.get("GATES_DATA") or (HERE if "devtest" in HERE.parts else TEST / "infra411")); TESTS = HERE / ("tests" if (HERE / "tests").is_dir() else "gate_tests"); OUT, TMP = DATA / "out", DATA / "tmp"
SLOT = TEST / "_strategy/slot.py"; NOWIN = 0x08000000; PORTS = [4511, 4711, 4811]; PY = sys.executable
sys.path.insert(0, str(SLOT.parent)); import slot  # noqa: E402
BAD = {"FATAL": r"FATAL", "PRIM OVER": r"PRIM OVER", "C117": r"C117 OT DMA ended", "unknown command": r"unknown command", "dev dump": r"dev dump written"}
c190 = lambda city, **k: ("c190_replay", dict({"CITY": city, "CHI_C634": "1"}, **k))
NOXD = {"RUNNER_STATE_FILE": "@CORPUS@/st_noxd.toml"}
# name -> (gate, expected seconds, test, env). Order = start order: first the quick set, then the longest first.
JOBS = {
 "c190_rio": ("c190", 50) + c190("rio", DRIVE="6"),
 "c901_chi": ("c901", 65, "i408_c901", dict(NOXD, MODE="state", CITY="chicago")),
 "c904_quick": ("c904", 110, "gate_c904", {"CITIES": "chicago,rio", "NS": "4", "GAPC": "chicago,rio", "GAP": "7", "AHEADC": "chicago,rio", "AHEADL": "6"}),
 "m7func": ("c906", 65, "u2_mission", {"MISSION": "7", "MODE": "functional", "C561_CAR": "50"}),
 "c904_pairs": ("c904", 460, "gate_c904", {"CITIES": "chicago,havana,vegas,rio,miami,la,arena", "NS": "5", "PAIRS": "44", "SEED": "7"}),
 "c904_ahead": ("c904", 220, "gate_c904", {"CITIES": "chicago,rio", "NS": "6", "GAPC": "chicago,rio", "GAP": "7", "AHEADC": "chicago,rio", "AHEADL": "12", "SAMEC": "rio", "SAMEL": "10"}),
 "c190_miami": ("c190", 176) + c190("miami", RUNNER_FAST="0"),                     # the one run at normal speed from the start to the end
 "chicago": ("c616", 170, "gate_group", {"GROUP": [["rewind", "c616_rewind", {"CITY": "chicago", "MODE": "rewind"}], ["car", "i408_car", {}], ["slots", "i381_save", {"CITY": "chicago"}]]}),
 "c901_rio": ("c901", 170, "gate_c901", dict(NOXD, SECS="240")),
 "m38_5": ("c446", 170, "gate_c446", {"MISSION": "38", "CHI_U2_CHASE": "5", "REACH": "4000"}),
 "m38_3": ("c446", 140, "gate_c446", {"MISSION": "38", "CHI_U2_CHASE": "3"}),
 "m11_9": ("c446", 130, "gate_c446", {"MISSION": "11", "CHI_U2_CHASE": "9"}),
 "old_vegas": ("old", 110, "i408_c907", {"CORP": "p83", "MODE": "load", "CITY": "vegas"}),
 "old_miami": ("old", 110, "i408_c907", {"CORP": "p83", "MODE": "load", "CITY": "miami"}),
 "c190_havana": ("c190", 95) + c190("havana"), "c190_chicago": ("c190", 92) + c190("chicago"),
 "ferry_rew": ("c616", 100, "gate_ferry", {}),
 "vegas_rew": ("c616", 95, "i408_c326", {"MODE": "rewind"}),
 "c906_list": ("c906", 80, "i408_menu", {"GO": "1", "PIC": "7,38", "TRI": "0"}),
 "havana_slot": ("c616", 80, "c616_rewind", {"CITY": "havana"}),
 "c190_vegas": ("c190", 60) + c190("vegas", DRIVE="10"),
 "lock_toml": ("lock", 25, "gate_lock", {}),
}
QUICK = ["c190_rio", "c901_chi", "c904_quick", "m7func"]
md5 = lambda b: hashlib.md5(b).hexdigest()
def tree_kill(p): subprocess.run(["taskkill", "/F", "/T", "/PID", str(p.pid)], stdout=-3, stderr=-3, creationflags=NOWIN)
def build_sig(b):
    h = hashlib.md5()
    for f in sorted(b.rglob("*")):
        if f.is_file() and "cards" not in f.parts:
            st = f.stat(); h.update(("%s %d " % (f.relative_to(b), st.st_size)).encode()); h.update(f.read_bytes() if st.st_size < 4 << 20 or f.suffix == ".exe" else str(st.st_mtime_ns).encode())
    return h.hexdigest()
def test_files(name, seen=None):
    """the test and every module of ours it can reach"""
    seen = {} if seen is None else seen; c = [Path(name)] if name.endswith(".py") else [TESTS / (name + ".py"), DEV / "runner/tests" / (name + ".py"), DEV / "u2" / (name + ".py")]
    f = next((x for x in c if x.exists()), None)
    if f and f.name not in seen:
        t = f.read_bytes(); seen[f.name] = md5(t); src = t.decode("utf-8", "replace")
        for q in set(re.findall(r"[\w]+", " ".join(re.findall(r"^\s*(?:import|from)\s+(.+)$", src, re.M)) + " " + " ".join(re.findall(r"[;:]\s*import\s+([\w, ]+)", src)) + " " + " ".join(re.findall(r"[\"'](\w+)(?:\.py)?[\"']", src)))): test_files(q, seen)
    return seen
def base_env(a, entry):
    e = {k: v for k, v in os.environ.items() if not k.startswith(("CHI_", "RUNNER_", "DT_", "PSX_", "GATES_"))}
    x = dict(entry["env"]); x.update(entry.get("run_env", {})); x.update(kv.split("=", 1) for kv in a.set); e.update({k: str(v) for k, v in x.items()}); N = "0x054C/0x0CE6"
    e.update(PYTHONDONTWRITEBYTECODE="1", SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS="0", SDL_GAMECONTROLLER_IGNORE_DEVICES=N, SDL_GAMEPAD_IGNORE_DEVICES=N, SDL_AUDIODRIVER="dummy", SDL_AUDIO_DRIVER="dummy",
             DT_HIDDENVK="1", DT_RENDERER="vulkan", RUNNER_REWIND="1", RUNNER_SETTINGS='renderer="vulkan";geometry_correction=true;perspective_texturing=true;supersampling=2;rewind=true',
             DT_LAUNCH_TIMEOUT="600", RUNNER_CURSOR_TIMEOUT="60", PSX_STARVATION_TIMEOUT_US="60000000", RUNNER_FAST="0" if a.normal else "1", RUNNER_STATES="0",
             DAY=Path(entry["lev"]).name, NIGHTLEV=Path(entry["night"]).name, BUILD=a.build, SYMEXE=str(APP / a.build / "Driver_Recompiled.exe").replace("\\", "/"),
             GATES_CORPUS=str(DATA / "corpus").replace("\\", "/"), GATES_TMP=str(TMP).replace("\\", "/"), GATES_LIVE=str(DEV / "runner/tests"), GATES_DEVTOOLS=str(DEV), PYTHONPATH=str(TESTS))
    if os.environ.get("GATES_DEV"): e["DT_HOME"] = str(APP / "driver_personal/chicago/devtools")        # a private copy of the runner on the shared tree
    if a.drop: e["RUNNER_DROP"] = "1"                                                       # test aid of infra411/dev only: a lost menu press
    return e, x
def jobs_of(a, x):
    J = {k: list(v) for k, v in JOBS.items()}
    for n in ("old_vegas", "old_miami"): J[n][3] = dict(J[n][3], EXPECT="ok" if x.get("CHI_C907") == "1" else "any")     # before C907 old slots may be refused; the game must run on
    if a.extra:
        for l in open(a.extra, encoding="utf-8"):
            w = shlex.split(l, comments=True)
            if w: J[w[0]] = ["extra", 120, w[1], dict(q.split("=", 1) for q in w[2:])]
    pick = lambda s: [n for n in J if n in s.split(",") or J[n][0] in s.split(",")]
    names = pick(a.only) if a.only else [n for n in J if n in QUICK or J[n][0] == "extra"] if a.quick else [n for n in J if n != "c904_quick"]
    if a.skip: names = [n for n in names if n not in pick(a.skip)]
    return {n: J[n] for n in names}
def port_busy(p):
    with socket.socket() as s: s.settimeout(0.5); return s.connect_ex(("127.0.0.1", p)) == 0
# --- inside the slot ---------------------------------------------------------------------------------------------------
def do_job(f):
    j = json.load(open(f, encoding="utf-8")); t0 = time.time(); e = j["env"]; o = open(j["out"], "w", encoding="utf-8", errors="replace")
    for _ in range(12):
        if not port_busy(j["port"]): break
        time.sleep(2.5)
    if slot.user_playing(): e.setdefault("RUNNER_WAIT_X", "3"); e.update(RUNNER_BOOT_S="400", RUNNER_CURSOR_TIMEOUT="180", RUNNER_MAIN_TIMEOUT="120")
    ini = TEST / j["copy"] / "input.ini"
    if ini.exists():
        t = ini.read_text(encoding="utf-8"); t2 = re.sub(r"(?ms)^(\[controller\][^\[]*?^enabled\s*=\s*)true", r"\1false", t)
        if t2 != t: ini.write_text(t2, encoding="utf-8")
    c = [PY, j["test"], j["copy"], str(j["port"]), e["DAY"]] if Path(j["test"]).stem == "gate_lock" else [PY, "-m", "runner", "run", j["test"], "--port", str(j["port"]), "--copy", j["copy"], "--build", e["BUILD"], "--day", e["DAY"], "--night", e["NIGHTLEV"]]
    p = subprocess.Popen(c, cwd=DEV, env=e, stdin=-3, stdout=o, stderr=o, creationflags=NOWIN); to = False
    used, busy = 0.0, False
    while p.poll() is None:
        t = time.time(); play = slot.user_playing(); busy |= play
        try: p.wait(3)
        except subprocess.TimeoutExpired: pass
        used += (time.time() - t) / (3 if play else 1)
        if used > j["limit"]: to = True; tree_kill(p); break
    o.close(); json.dump({"start": t0, "secs": round(time.time() - t0, 1), "timeout": to, "playing": busy}, open(f + ".done", "w"))
def check(tests):
    """load the test files without a game: a broken one never takes a slot"""
    sys.path.insert(0, str(DEV)); from runner.__main__ import load
    for t in tests:
        if t != "gate_lock": q = TESTS / (t + ".py"); m = load(str(q) if q.exists() else t); assert callable(m.run)
    print("LOADS")
def prep(copy, day, build):
    """bring the copy + package up to date before a game slot is taken; exit 7 = the package has to be built (then again inside a build slot)"""
    sys.path.insert(0, str(DEV)); import dt, pkgcache; dt.BUILD = os.environ["CHI_TEST_BUILD"] = build; os.environ.update(CHI_SLOT="1", CHI_MENU_PAGES="1", CHI_NIGHT=str(dt.CHI / "work" / os.environ["NIGHTLEV"]))
    if os.environ.get("GATES_PEEK"):
        real = pkgcache._find
        def find(*q):
            n, d = real(*q)
            if not n: raise SystemExit(7)
            return n, d
        pkgcache._find = find
    d = dt.prepare(copy, None, str(dt.CHI / "work" / day)); print("PKG", (d / "mods/pkg_id.txt").read_text().strip())
def host_only(run, why):
    """every complaint is a snapshot of a host stall (the emulation thread got no CPU) and the game went on after each of them"""
    if not (run / "game.log").exists(): return False
    L = (run / "game.log").read_text(encoding="latin1"); D = set(re.findall(r"dev dump written to \S*?([\w-]+)\s*$", L, re.M)); back = set(re.findall(r"moving again \(snapshot kept as .*?([\w-]+)\)", L))
    return bool(D) and all(x.endswith("-hoststall") for x in D) and D <= back and all(w.startswith("dumps: ") or w == "log: {'dev dump': %d}" % len(D) for w in why)
# --- the table ----------------------------------------------------------------------------------------------------------
def judge(j, d):
    t = Path(j["out"]).read_text(encoding="utf-8", errors="replace") if os.path.exists(j["out"]) else ""; r = dict(d, out=j["out"], start=d.get("start", 0))
    m = re.findall(r"^(PASS|FAIL|ERROR) (?:\S+\s+\d+s\s+)?checks (\d+)/(\d+)\s*(.*)$", t, re.M); m = m[-1] if m else None
    run = re.findall(r"(\S*[\\/]_out[\\/]runner[\\/][\w-]+)\s*$", t, re.M); r["run"] = run[-1] if run else ""; why = []
    if d.get("timeout"): why.append("TIMEOUT after %d s" % j["limit"])
    if not m: why.append("no verdict: " + (t.strip().splitlines() or ["no output"])[-1][:160])
    if r["run"] and os.path.exists(r["run"] + "/steps.jsonl"):
        S = [json.loads(l) for l in open(r["run"] + "/steps.jsonl", encoding="utf-8")]; why += [("%s: %s" % (q["step"], q["detail"]))[:230] for q in S if not q["ok"] and (q["step"].startswith("check:") or q["step"] in ("error", "crash", "dumps"))]
        r["boot"] = any(q["step"] == "hooks" for q in S)
        g = Path(r["run"]) / "game.log"
        if g.exists():
            L = g.read_text(encoding="latin1"); hit = {k: len(re.findall(v, L)) for k, v in BAD.items()}; r["scan"] = {k: v for k, v in hit.items() if v}; why += ["log: %s" % r["scan"]] if r["scan"] else []
        else: why.append("no game.log to scan")
    else: r["boot"] = "frames" in t; why += [l[5:] for l in t.splitlines() if l.startswith("FAIL check")]
    if d.get("playing") and m and m[0] == "FAIL" and m[1] == m[2] != "0" and r["run"] and host_only(Path(r["run"]), why): r.update(checks="%s/%s" % (m[1], m[2]), verdict="LOAD", why=["only host stalls while the user played (all checks passed): " + why[0][:80]]); return r
    r["checks"] = "%s/%s" % (m[1], m[2]) if m else "-"; ok = bool(m) and m[0] == "PASS" and int(m[2]) > 0 and not why; r["verdict"] = "PASS" if ok else "FAIL"; r["why"] = why or ([] if ok else [m[3][:160]]); return r
def main():
    if sys.argv[1:2] == ["_job"]: return do_job(sys.argv[2])
    if sys.argv[1:2] == ["_prep"]: return prep(*sys.argv[2:5])
    if sys.argv[1:2] == ["_check"]: return check(sys.argv[2:])
    p = argparse.ArgumentParser(usage=__doc__); A = p.add_argument
    for k in ("--build", "--entry", "--only", "--skip", "--extra"): A(k, default="")
    for k in ("--quick", "--again", "--list", "--normal", "--once", "--wait-free", "--drop"): A(k, action="store_true")
    A("--checkonly", action="store_true"); A("--set", nargs="*", default=[]); A("--lanes", type=int, default=3); a = p.parse_args()
    if a.list:
        for n, v in JOBS.items(): print("%-13s %-5s %4d s  %-12s %s" % (n, v[0], v[1], v[2], "quick" if n in QUICK else ""))
        return 0
    b = Path(a.build) if os.path.isabs(a.build) else APP / a.build; a.build = b.resolve().relative_to(APP.resolve()).as_posix(); entry = list(json.load(open(a.entry, encoding="utf-8")).values())[0]
    if a.checkonly:
        env, x = base_env(a, entry)
        for n, (g, sec, t, v) in jobs_of(a, x).items():
            e = dict(env); e.update({q: (json.dumps(w) if not isinstance(w, str) else w).replace("@CORPUS@", env["GATES_CORPUS"]) for q, w in v.items()}); c = subprocess.run([PY, str(HERE / "gates.py"), "_check", t] + [q[1] for q in v.get("GROUP", [])], env=e, cwd=DEV, stdin=-3, capture_output=True, text=True, creationflags=NOWIN); print(n, "ok" if "LOADS" in c.stdout else c.stderr[-400:])
        return 0
    for d in (OUT, TMP): d.mkdir(parents=True, exist_ok=True)
    exe = md5((b / "Driver_Recompiled.exe").read_bytes()); t0 = time.time(); env, x = base_env(a, entry); J = jobs_of(a, x)
    if entry.get("exe_md5") and entry["exe_md5"] != exe: print("NOTE: the entry names exe %s, the build has %s" % (entry["exe_md5"], exe))
    lock, RES, free = threading.Lock(), DATA / "results.json", list(range(min(a.lanes, 3))); say = lambda *q: print(time.strftime("%H:%M:%S"), *q, flush=True)
    # one gates.py per copy: a lane whose lock file belongs to a living process is left out
    for i in list(free):
        lk = TMP / ("lane%d" % i); pid = int(lk.read_text() or 0) if lk.exists() else 0
        if pid and slot.alive(pid): free.remove(i)
        else: lk.write_text(str(os.getpid()))
    if not free: print("all copies are in use by another gates.py"); return 1
    mine, copies = list(free), {i: "infra411/run%d" % i for i in range(3)}
    def prepare(i):
        e = dict(env, GATES_PEEK="1"); c = [PY, str(HERE / "gates.py"), "_prep", copies[i], env["DAY"], a.build]; r = subprocess.run(c, env=e, cwd=DEV, stdin=-3, capture_output=True, text=True, timeout=600, creationflags=NOWIN)
        if r.returncode == 7: say("package not in the cache: one build"); e.pop("GATES_PEEK"); r = subprocess.run([PY, str(SLOT), "run", "build", "--"] + c, env=e, cwd=DEV, stdin=-3, capture_output=True, text=True, timeout=7200, creationflags=NOWIN)
        m = re.search(r"^PKG (\S+)", r.stdout, re.M)
        if not m: raise SystemExit("prepare %s failed: %s" % (copies[i], (r.stdout + r.stderr)[-600:]))
        return m[1]
    pkg = prepare(free[0]); common = [a.drop, exe, build_sig(b), pkg, sorted(x.items()), a.normal, md5((DEV / "runner/session.py").read_bytes() + (DEV / "runner/fast.py").read_bytes() + (DEV / "dt.py").read_bytes())]
    def key(n):
        g, _, t, v = J[n]; ts = [t] + [q[1] for q in v.get("GROUP", [])]; T = {}
        for q in ts: test_files(q, T)
        return md5(json.dumps([common, t, v, sorted(T.items())], sort_keys=True).encode())[:16]
    K = {n: key(n) for n in J}; old = json.loads(RES.read_text()) if RES.exists() else {}; done = {n: old[K[n]]["runs"] for n in J if not a.again and K[n] in old and old[K[n]]["runs"][-1]["verdict"] == "PASS"}
    say("exe %s, package %s, %d jobs (%d known PASS)%s" % (exe[:8], pkg, len(J), len(done), " SET " + " ".join(a.set) if a.set else "")); R = {n: list(v) for n, v in done.items()}; todo = [n for n in J if n not in done]; run, stop, waits = {}, [], []
    def lane(n, i):
        try:
            for k in (1,) if a.once else (1, 2):
                if stop: return
                g, sec, t, v = J[n]; tag = "%s_%s_%d" % (time.strftime("%m%d_%H%M%S"), n, k); e = dict(env); e.update({q: (json.dumps(w) if not isinstance(w, str) else w).replace("@CORPUS@", env["GATES_CORPUS"]) for q, w in v.items()})
                f = TESTS / (t + ".py"); f = str(f) if f.exists() else t; j = dict(env=e, out=str(OUT / (tag + ".txt")), port=PORTS[i], copy=copies[i], test=f, limit=int(e.get("ROWT", max(420, sec * 4 + 240)))); jf = str(TMP / (tag + ".json")); json.dump(j, open(jf, "w", encoding="utf-8")); q0 = time.time()
                if k == 1:
                    c = subprocess.run([PY, str(HERE / "gates.py"), "_check", t] + [q[1] for q in v.get("GROUP", [])], env=e, cwd=DEV, stdin=-3, capture_output=True, text=True, timeout=120, creationflags=NOWIN)
                    if "LOADS" not in c.stdout:
                        w = "the test does not load: " + (c.stderr.strip().splitlines() or ["?"])[-1][:200]; say(n, "FAIL", w); R.setdefault(n, []).append(dict(verdict="FAIL", secs=0, wait=0, checks="-", why=[w], run="", boot=True)); return
                w = subprocess.Popen([PY, str(SLOT), "run", "game", "--", PY, str(HERE / "gates.py"), "_job", jf], cwd=DEV, stdin=-3, stdout=-3, stderr=-3, creationflags=NOWIN); run[n] = w; w.wait(); d = json.load(open(jf + ".done")) if os.path.exists(jf + ".done") else None
                if d is None: say(n, "NOT RUN (its process was ended from outside)"); return                    # no result: nothing is kept
                r = judge(j, d); r["wait"] = round(max(0, d.get("start", q0) - q0), 1); r["at"] = time.strftime("%Y-%m-%d %H:%M"); r["copy"] = i; os.path.exists(jf) and os.remove(jf); os.path.exists(jf + ".done") and os.remove(jf + ".done")
                with lock:
                    R.setdefault(n, []).append(r); a_ = json.loads(RES.read_text()) if RES.exists() else {}; a_[K[n]] = dict(job=n, exe=exe, set=a.set, build=a.build, runs=R[n]); s = RES.with_suffix(".tmp%d" % os.getpid()); s.write_text(json.dumps(a_, indent=1)); os.replace(s, RES)
                    say("%-13s %s%s %4.0f s (waited %.0f)  checks %s  %s" % (n, r["verdict"], " again" if k == 2 else "", r["secs"], r["wait"], r["checks"], (r["why"] or [""])[0][:200]))
                if r["verdict"] in ("PASS", "LOAD"): break
            else:
                if not any(q.get("boot") for v in R.values() for q in v): stop.append("the game does not start (%s twice): the rest is skipped" % n)
        except Exception as x_:
            say(n, "gates.py error", repr(x_)); R.setdefault(n, []).append(dict(verdict="FAIL", secs=0, wait=0, checks="-", why=[repr(x_)[:200]], run=""))
        finally: free.append(i); run.pop(n, None)
    try:
        T = []; ready = {free[0]}
        while (todo and not stop) or any(t.is_alive() for t in T):
            if todo and a.wait_free and slot.user_playing(): time.sleep(20); continue
            if todo and free and not stop and sum(t.is_alive() for t in T) < min(a.lanes, max(1, slot.game_limit())):
                i = free.pop(0)
                if i not in ready: prepare(i); ready.add(i)
                n = todo.pop(0); t = threading.Thread(target=lane, args=(n, i), daemon=True); T.append(t); t.start()
            time.sleep(2)
    finally:
        for w in list(run.values()): tree_kill(w)                     # Ctrl-C: only what this run started
        for i in mine: (TMP / ("lane%d" % i)).unlink(missing_ok=True)
    print("\n%-13s %-5s %-11s %-8s %5s %5s  %s" % ("job", "gate", "result", "checks", "secs", "wait", "what failed / run")); worst = 0
    for n in J:
        v = R.get(n) or []; res = "NOT RUN" if not v else ", ".join(q["verdict"] for q in v); w = 1 if not v or v[-1]["verdict"] not in ("PASS", "LOAD") else 3 if v[-1]["verdict"] == "LOAD" else 2 if any(q["verdict"] != "PASS" for q in v) else 0; worst = 1 if 1 in (w, worst) else max(w, worst)     # 3 = open: must run again
        print("%-13s %-5s %-11s %-8s %5.0f %5.0f  %s" % (n, J[n][0], res + ("*" if n in done else "") + ("~" if any(q.get("playing") for q in v) else ""), v[-1]["checks"] if v else "-", sum(q["secs"] for q in v), sum(q["wait"] for q in v), " || ".join("; ".join(q["why"])[:300] for q in v if q["why"]) or (os.path.basename(v[-1]["run"]) if v else "")))
    G = {}
    for n in J: G.setdefault(J[n][0], []).append(bool(R.get(n)) and all(q["verdict"] == "PASS" for q in R[n]))
    print("gates: " + ", ".join("%s %s" % (g, "PASS" if all(v) else "FAIL") for g, v in G.items()) + "   (* = known from an earlier run, ~ = ran while the user played: the time does not count)"); [print("STOPPED:", q) for q in stop]
    print("%s   exe %s   %.1f min, %.1f min of runs%s" % (["PASS", "FAIL", "CHECK: passed only the second time", "OPEN: LOAD jobs must run again when the PC is free"][worst], exe, (time.time() - t0) / 60, sum(q["secs"] for n in J if n not in done for q in R.get(n, [])) / 60, "" if len(J) == len(JOBS) - 1 else "   (NOT the full set)")); return worst
if __name__ == "__main__": sys.exit(main())

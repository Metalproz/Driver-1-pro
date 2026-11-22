"""C359 (Infrastructure #116): every attract demo from Driver 1's idle main menu, several idle cycles.
The idle pool (C309 default: Driver 1's demo, Driver 2's next, Driver 1's next, ...) is left to run by itself; the idle counter
is only pushed near its end (1488 of 1500) so a cycle takes the demos' own time. Per demo: which one (Driver 1 mission
0xB4..0xB7 / Driver 2 ATTRACT.400..403), game frames played, how it ended (C309 log / demo word), the player's path
(plugin test aid CHI_C190_FLOG=1: per game frame player x / y / z / heading + a hash of every car's physics state), stuck
stretches (player moved < 40 units in 90 game frames while the demo kept running) and a screenshot at the middle + at each
stuck stretch. The same demo seen twice is compared frame by frame (player + every car hash): identical = scripted traffic.
Env: CYCLES (pool laps of 8 demos, default 2), PROBE (package env), C309_TRACKS (default chicago/work/c309), RUNNER_XDRAW=1."""
import os, time, json
from pathlib import Path
from runner.session import probe_env, StepFailed  # noqa: E402

HERE = Path(__file__).resolve()
TRK = os.environ.get("C309_TRACKS") or str(HERE.parents[3] / "work" / "c309")
ENV = probe_env(os.environ.get("PROBE", "d2 cities 49"))
ENV.update({"CHI_C309_TRACKS": TRK, "CHI_C309_LOG": "1", "CHI_C190_FLOG": "1"})
SESSION = dict(day=os.environ.get("DAY", "var_m49_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m49_chi_night.lev"), s4=True, env=ENV)
IN_FRONTEND, CH_SCREEN, IDLE, DEMOW, MISSION, FC = 0x800967C8, 0x801CDE5C, 0x801CDE68, 0x80096844, 0x80096808, 0x800970D8
D1_NAMES = {0xB4: "D1 #1 Miami day", 0xB5: "D1 #2 Miami night rain", 0xB6: "D1 #3 San Francisco day", 0xB7: "D1 #4 San Francisco night"}
D2_NAMES = {400: "D2 400 Chicago day", 401: "D2 401 Chicago night rain", 402: "D2 402 Havana day", 403: "D2 403 Havana night"}


def logf(s):
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    return logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")


def log_lines(s, start=0):
    try:
        with open(logf(s), encoding="latin1") as f:
            f.seek(start)
            data = f.read()
            return data, start + len(data.encode("latin1"))
    except OSError:
        return "", start


def menu_loop(s, timeout=120):
    t0 = time.time()
    while time.time() - t0 < timeout:
        a = s.word(IDLE); time.sleep(0.3)
        if s.word(IDLE) != a and s.word(CH_SCREEN) == 1 and s.word(IN_FRONTEND) == 1 and s.word(DEMOW) == 0:
            return True
    return False


def one_demo(s, k, pos):
    s.d.cmd("write_ram", addr="0x801CDE68", val=0xD0); s.d.cmd("write_ram", addr="0x801CDE69", val=0x05)   # idle 1488
    s.wait_for(lambda: s.word(DEMOW) == 1, 60, "demo %d started" % k)
    t0 = time.time()
    s.wait_for(lambda: s.word(IN_FRONTEND) == 0 and 5 < s.word(FC) < 200, 90, "demo %d level running" % k, fail=False)
    mission = s.word(MISSION)
    shots, last_fc, mid = [], -1, False
    trace = []                                        # (wall, fc, x, z) samples from the debug socket
    felmax = 0                                        # Driver 1's felony word (0x1000 = full: the cops arrest)
    while s.word(DEMOW) == 1 and time.time() - t0 < 900:
        fc = s.word(FC)
        p = s.pos()
        trace.append((round(time.time() - t0, 2), fc, p[0], p[2]))
        felmax = max(felmax, s.word(0x80097708))
        if not mid and fc > 700:
            mid = True; shots.append(str(s.screenshot("demo%02d_mid" % k)))
        time.sleep(0.5)
    data, pos = log_lines(s, pos)
    st = [l for l in data.splitlines() if "C309 demo start" in l]
    en = [l for l in data.splitlines() if "C309 demo" in l and "ended at track frame" in l]
    fl = []
    for l in data.splitlines():
        if "C190F f" in l:
            q = l.split("C190F f", 1)[1].split()
            try:
                fl.append((int(q[0]), int(q[2]), int(q[3]), int(q[4]), int(q[5]), q[7:27]))
            except (ValueError, IndexError):
                pass
    runs_ = [[]]
    for f in fl:
        if runs_[-1] and f[0] < runs_[-1][-1][0]:
            runs_.append([])
        runs_[-1].append(f)
    fl = max(runs_, key=len)
    name = ("%s" % D2_NAMES.get(int(st[0].split("attract demo ")[1].split()[0]), "D2 ?")) if st else D1_NAMES.get(mission, "mission %#x" % mission)
    # stuck: player moved < 40 in 90 game frames (FLOG, game time)
    stuck = []
    byf = {f[0]: f for f in fl}
    fr = sorted(byf)
    for i, f in enumerate(fr):
        g = f + 90
        if g in byf:
            a, b = byf[f], byf[g]
            if abs(a[1] - b[1]) + abs(a[3] - b[3]) < 40 and f > 60:
                if not stuck or f > stuck[-1][1] + 1:
                    stuck.append([f, g])
                else:
                    stuck[-1][1] = g
    fmax = max((t[1] for t in trace if t[1] < 100000), default=0)
    rec = {"k": k, "name": name, "mission": mission, "frames": fr[-1] if fr else fmax, "felony_max": felmax, "secs": round(time.time() - t0, 1),
           "end": en[-1].split("driver.chicago: ")[-1] if en else "", "stuck": stuck[:8], "shots": shots}
    s.record("demo %d" % k, detail=json.dumps({x: rec[x] for x in ("name", "frames", "felony_max", "secs", "end", "stuck")})[:900])
    return rec, fl, pos


def run(s):
    if not menu_loop(s, 150):
        raise StepFailed("main menu not reached")
    _, pos = log_lines(s, 0)
    cycles = int(os.environ.get("CYCLES", "2"))
    runs = {}
    out = []
    for k in range(8 * cycles):
        rec, fl, pos = one_demo(s, k, pos)
        out.append(rec)
        runs.setdefault(rec["name"], []).append(fl)
        if not menu_loop(s, 120):
            s.check("menu back after demo %d (%s)" % (k, rec["name"]), False, "screen %d" % s.word(CH_SCREEN))
            break
    (s.dir / "demos.json").write_text(json.dumps(out, indent=1))
    for name, rs in sorted(runs.items()):
        if len(rs) < 2:
            continue
        a, b = {f[0]: f for f in rs[0]}, {f[0]: f for f in rs[1]}
        common = sorted(set(a) & set(b))
        dp = [f for f in common if a[f][1:5] != b[f][1:5]]
        dc = [f for f in common if a[f][5] != b[f][5]]
        cars = sorted({i for f in dc[:1] for i in range(min(len(a[f][5]), len(b[f][5]))) if a[f][5][i] != b[f][5][i]})
        s.record("same demo twice: " + name, ok=not dp and not dc,
                 detail="%d common frames, player differs from f%s (%d frames), car hashes differ from f%s (%d frames, cars %s)" % (
                     len(common), dp[0] if dp else "-", len(dp), dc[0] if dc else "-", len(dc), cars))
    bad = [r["name"] for r in out if r["stuck"]]
    s.record("stuck stretches", detail="; ".join("%s: %s" % (r["name"], r["stuck"][:4]) for r in out if r["stuck"])[:1500] or "none")
    s.check("every demo started and returned to the menu", len(out) == 8 * cycles, "%d of %d" % (len(out), 8 * cycles))

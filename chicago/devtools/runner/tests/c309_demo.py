"""C309 (Infrastructure #103): a Driver 2 attract demo from Driver 1's idle main menu, end to end.

Package = probe 49's env (C309_PROBE); runtime CHI_C309=1, CHI_C309_FORCE=DEMO (0..3 = ATTRACT.400..403), CHI_C309_DIR = the track folder
(default chicago/work/c309, built by chicago/c309/make_tracks.py from the REDRIVER2 recording), CHI_C309_HOLD = the
screenshot frames (the playback stands there for 90 game frames; frame n here = REDRIVER2's drawn frame CameraCnt n).
Steps: main menu -> idle counter near 1500 -> the demo starts (log 'C309 demo start'), level = the demo's Driver 2 city,
a screenshot at every hold frame (shot_<n>.png, compare with REDRIVER2's r2_<n>.png of tools/r2demo.py), the demo ends at
its last frame by Driver 1's own demo end, the main menu comes back (loop running, screen 1) and a second idle demo
(Driver 1's own, CHI_C309_FORCE off -> MODE=pool) is not touched.
MODE: one (default) = DEMO only; pool = no FORCE, CHI_C309_POOL default: demo 1 = Driver 1's, demo 2 = Driver 2's 400.
Run (devtools): DEMO=0 python -m runner run c309_demo --build build-infra103 --copy infra103 --port 4450"""
import os, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from runner.session import probe_env, StepFailed  # noqa: E402

HERE = Path(__file__).resolve()
TRK = HERE.parents[3] / "work" / "c309"
DEMO = int(os.environ.get("DEMO", "0"))
MODE = os.environ.get("MODE", "one")
NFR = {0: 1378, 1: 2289, 2: 2193, 3: 2352}
HOLDS = os.environ.get("HOLDS") or ",".join(str(x) for x in (30, 200, 450, 800, 1100, NFR[DEMO] - 40))
if os.environ.get("HOLDS") == "none": HOLDS = str(NFR[DEMO] + 100)   # no hold (unreached frame)
ENV = probe_env(os.environ.get("C309_PROBE", "d2 cities 49"))   # #103 C328 round 3 (probe 47's van special CHI_C316_VAN; probe 49 has it too)
ENV.update({"CHI_C309": "1", "CHI_C309_LOG": "1", "CHI_C309_DIR": str(TRK), "CHI_C309_HOLD": HOLDS, "CHI_C309_CAMLOG": "1",
            "CHI_C309_HOLDF": os.environ.get("HOLDF", "90")})
if MODE == "one":
    ENV["CHI_C309_FORCE"] = str(DEMO)
SESSION = dict(day=os.environ.get("DAY", "var_m49_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m49_chi_night.lev"), s4=True, env=ENV)
IN_FRONTEND, CH_SCREEN, IDLE, DEMOW = 0x800967C8, 0x801CDE5C, 0x801CDE68, 0x80096844


def clog(s):
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return [l.strip() for l in open(src, encoding="latin1") if "driver.chicago: C309 " in l]
    except OSError:
        return []


def menu_loop(s, timeout=90):
    t0 = time.time()
    while time.time() - t0 < timeout:
        a = s.word(IDLE); time.sleep(0.3)
        if s.word(IDLE) != a and s.word(CH_SCREEN) == 1 and s.word(IN_FRONTEND) == 1 and s.word(DEMOW) == 0:
            return True
    return False


def idle_demo(s):
    s.d.cmd("write_ram", addr="0x801CDE68", val=0xD0); s.d.cmd("write_ram", addr="0x801CDE69", val=0x05)   # idle 1488
    s.wait_for(lambda: s.word(DEMOW) == 1, 30, "attract demo started")


def run_demo(s, expect_d2=True):
    n0 = len(clog(s))
    idle_demo(s)
    time.sleep(2.0)
    new = clog(s)[n0:]
    started = [l for l in new if "demo start" in l]
    s.record("C309 log", detail=" | ".join(new)[:1500])
    if expect_d2 is None:                # pool mode: whichever comes; let it end
        s.wait_for(lambda: s.word(DEMOW) == 0, 300, "demo ended", poll=1.0, fail=False)
        return
    if not expect_d2:
        s.check("C309 Driver 1's own demo untouched", not started, "%d C309 start lines" % len(started))
        s.wait_for(lambda: s.word(DEMOW) == 0, 240, "Driver 1 demo ended", poll=1.0, fail=False)
        if s.word(DEMOW) == 1:
            s.press("start", gap=1.0)
        return
    s.check("C309 Driver 2 demo started", bool(started), started[0] if started else "no start line")
    holds = [int(x) for x in HOLDS.split(",")]
    got = set()
    t0 = time.time()
    while time.time() - t0 < 600 and s.word(DEMOW) == 1:
        for l in clog(s):
            if "HOLD f" in l and "done" not in l:
                n = int(l.split("HOLD f")[1].split()[0])
                if n not in got:
                    got.add(n)
                    time.sleep(0.5)
                    s.screenshot("shot_%04d" % n)
                    if os.environ.get("C363_SUSP") == "1":   # #117 C363: every puppet's model + suspension bytes (car +0x78; rest 21)
                        from runner.session import AI_REC, CARS, CAR_SIZE
                        rec = s.ram(AI_REC, 0x50 * 23); raw = s.ram(CARS, CAR_SIZE * 24)
                        pz = ["c%d m%d %s" % (k, rec[0x50 * (k - 1) + 0x10], list(raw[CAR_SIZE * k + 0x78: CAR_SIZE * k + 0x88: 4]))
                              for k in range(1, 24) if rec[0x50 * (k - 1) + 1] in (1, 10)]
                        s.record("susp f%d" % n, detail=" | ".join(pz))
        if len(got) == len(holds):
            break
        time.sleep(0.1)
    holds = [h for h in holds if h <= NFR[DEMO]]
    s.check("C309 every hold frame reached", got >= set(holds), "got %s of %s" % (sorted(got), holds))
    s.wait_for(lambda: s.word(DEMOW) == 0, 300, "demo ended by itself", poll=0.5)
    ends = [l for l in clog(s) if "ended at track frame" in l]
    s.record("C309 end", detail=ends[-1] if ends else "-")
    cams = [l for l in clog(s) if "C309CAM demo" in l]
    s.record("C328 camera score", detail=cams[-1] if cams else "-")
    mism = [l for l in clog(s) if "C309CAM f" in l]
    if mism: s.record("C328 camera mismatches", detail=" | ".join(mism[:12])[:3000])
    ok = menu_loop(s, 90)
    s.check("C309 main menu back (loop running, screen 1)", ok, "screen %d inf %d" % (s.word(CH_SCREEN), s.word(IN_FRONTEND)))
    s.screenshot("menu_after")
    s.check("C309 alive after the demo", s.alive(), "")


def run(s):
    if not menu_loop(s, 120):
        raise StepFailed("main menu not reached")
    if MODE == "pool":                   # the headless copy idles into demos by itself: judge the starts in the log
        for _ in range(2):
            run_demo(s, expect_d2=None)
            menu_loop(s, 60)
        ks = [int(l.split("demo start ")[1].split()[0]) for l in clog(s) if "demo start" in l]
        s.check("C309 pool: only every 2nd demo start is a Driver 2 demo (Driver 1's own in between)", ks and all(k % 2 == 1 for k in ks),
                "Driver 2 starts at %s" % ks)
    else:
        run_demo(s, expect_d2=True)

"""C189 cold start (Infrastructure #15 02.11.): per-second EMU % / FPS / host CPU / file reads / overclock-guard log lines
from launch through the menus into CITY1 (drive T1 s), quit, CITY2 (drive T2 s). Laptop simulation LOAD > 0 (default 0):
the game is pinned to CORE from launch and a hog on that core spins LOAD of each 100 ms (oc_guard method). Run windowed +
paced: DT_WINDOWED=1 DT_NORMAL_PRIORITY=1; RUNNER_UNCAP = CPU %. Series -> <run dir>/series.json."""
import ctypes, glob, json, os, subprocess, sys, threading, time
from pathlib import Path
from runner import session as _session
dt = _session.dt
CITY1 = os.environ.get("CITY1", "chicago")
CITY2 = os.environ.get("CITY2", "miami")
T1 = float(os.environ.get("T1", "150"))
T2 = float(os.environ.get("T2", "60"))
CORE = int(os.environ.get("CORE", "3"))
LOAD = float(os.environ.get("LOAD", "0"))
STAND = os.environ.get("STAND") == "1"     # C195: stand at the start instead of driving
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
HOG = r"""
import ctypes, sys, time
k = ctypes.WinDLL("kernel32"); k.GetCurrentProcess.restype = ctypes.c_void_p; h = ctypes.c_void_p(k.GetCurrentProcess())
k.SetProcessAffinityMask(h, ctypes.c_size_t(1 << int(sys.argv[1]))); k.SetPriorityClass(h, 0x8000)
on = float(sys.argv[2]) * 0.100
while True:
    t = time.perf_counter()
    while time.perf_counter() - t < on: pass
    time.sleep(max(0.0, 0.100 - on))
"""
K = ctypes.WinDLL("kernel32")
K.OpenProcess.restype = ctypes.c_void_p


class IO(ctypes.Structure):
    _fields_ = [(n, ctypes.c_ulonglong) for n in ("ro", "wo", "oo", "rb", "wb", "ob")]


def _handle(pid):
    return ctypes.c_void_p(K.OpenProcess(0x0200 | 0x0400, False, pid))


def _cpu_io(h):
    c, e, k, u = (ctypes.c_ulonglong() for _ in range(4))
    K.GetProcessTimes(h, ctypes.byref(c), ctypes.byref(e), ctypes.byref(k), ctypes.byref(u))
    io = IO(); K.GetProcessIoCounters(h, ctypes.byref(io))
    return (k.value + u.value) / 1e7, io.rb


STATE = {"phase": "boot", "series": [], "stop": False, "hog": None, "t0": None}


def _sampler(port, pid, copy_dir):
    d = dt.Dbg(port=port)
    h = _handle(pid)
    log, pos = None, 0
    last = None
    while not STATE["stop"]:
        time.sleep(1.0)
        try:
            v, f, ld = d.word(0x80095250), d.word(0x800970D8), d.word(0x800969E8)
        except Exception:
            continue
        now = time.time(); cpu, rb = _cpu_io(h)
        lines = []
        if log is None:
            logs = sorted(glob.glob(str(copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
            if logs and os.path.getmtime(logs[-1]) > STATE["t0"] - 5:
                log = logs[-1]
        if log:
            try:
                with open(log, encoding="utf-8", errors="replace") as fh:
                    fh.seek(pos); txt = fh.read(); pos = fh.tell()
                lines = [l.strip().replace("driver.personal: ", "") for l in txt.splitlines()
                         if "emulation" in l or "CPU ceiling" in l or "Extra draw CPU" in l or "C189" in l or "C195" in l or "Uncap CPU" in l]
            except OSError:
                pass
        if last:
            dtw = now - last[0]
            dv = (v - last[1]) & 0xFFFFFFFF; df = (f - last[2]) & 0xFFFFFFFF
            STATE["series"].append({"t": round(now - STATE["t0"], 1), "ph": STATE["phase"],
                                    "emu": round(dv / dtw / 59.94 * 100), "fps": round(df / max(dv, 1) * 59.94, 1) if dv else 0,
                                    "cpu": round((cpu - last[3]) / dtw, 2), "rdMB": round((rb - last[4]) / dtw / 1e6, 2),
                                    "ld": ld, **({"log": lines} if lines else {})})
        last = (now, v, f, cpu, rb)


_orig_launch = dt.launch


def _launch(name, port, timeout=90):
    STATE["t0"] = time.time()
    p, d = _orig_launch(name, port, timeout)
    STATE["boot_dbg_s"] = round(time.time() - STATE["t0"], 1)
    if LOAD > 0:
        h = _handle(p.pid); K.SetProcessAffinityMask(h, ctypes.c_size_t(1 << CORE)); K.CloseHandle(h)
        STATE["hog"] = subprocess.Popen([sys.executable, "-c", HOG, str(CORE), str(LOAD)])
    threading.Thread(target=_sampler, args=(port, p.pid, dt.TEST / name), daemon=True).start()
    return p, d


dt.launch = _launch


def quit_to_menu(s):
    s.press("start", gap=1.5)
    for _ in range(7): s.press("down", gap=0.4)
    s.press("cross", gap=1.0); s.press("left", gap=0.4); s.press("cross", gap=1.0)
    time.sleep(6)


def menu_again(s, city):
    d2 = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}
    d1 = {"miami": 0, "frisco": 1, "la": 2, "ny": 3}
    s.press("triangle"); time.sleep(2)
    s.press("cross"); time.sleep(1.5)
    if (city in d2) != (CITY1 in d2):
        for _ in range(4 if CITY1 in d2 else 7):
            s.press("down", gap=0.6)
        s.press("cross", gap=1.5)
    for _ in range((d2 if city in d2 else d1)[city]):
        s.press("down", gap=0.6)
    s.press("cross"); time.sleep(3)
    s.press("cross")
    s.car_list_pick(d2=city in d2, city=city)
    s.wait_for(s.in_level, 120, "in level (%s)" % city)


def summary(ser, ph):
    xs = [e for e in ser if e["ph"] == ph]
    out = []
    for a in range(0, len(xs), 10):
        b = xs[a:a + 10]
        out.append("%d:%d/%.0f/%.2f" % (b[0]["t"], sum(e["emu"] for e in b) / len(b), sum(e["fps"] for e in b) / len(b),
                                        sum(e["cpu"] for e in b) / len(b)))
    return " ".join(out)


def run(s):
    try:
        STATE["phase"] = "menu1"
        t = time.time()
        s.menu("take_a_ride/" + CITY1)
        s.record("load1", detail="menu -> in level %.1f s" % (time.time() - t))
        STATE["phase"] = "lvl1"
        (time.sleep(T1) if STAND else s.drive(T1, s.car(0)[3]))
        s.screenshot("end_lvl1")
        if T2 <= 0:
            return
        STATE["phase"] = "menu2"
        quit_to_menu(s)
        t = time.time()
        menu_again(s, CITY2)
        s.record("load2", detail="menu -> in level %.1f s" % (time.time() - t))
        STATE["phase"] = "lvl2"
        (time.sleep(T2) if STAND else s.drive(T2, s.car(0)[3]))
        s.screenshot("end_lvl2")
    finally:
        STATE["stop"] = True
        if STATE["hog"]:
            STATE["hog"].kill()
        time.sleep(1.2)
        ser = STATE["series"]
        (s.dir / "series.json").write_text(json.dumps(ser))
        s.record("boot", detail="debug server after %s s" % STATE.get("boot_dbg_s"))
        for ph in ("boot", "menu1", "lvl1", "menu2", "lvl2"):
            s.record(ph, detail="t:EMU/FPS/cores per 10 s " + summary(ser, ph)[:600])
        logs = [(e["t"], l) for e in ser for l in e.get("log", [])]
        s.record("guard", detail="%d lines: %s" % (len(logs), " | ".join("%.0f %s" % x for x in logs)[:1500]))
        rd = [(e["t"], e["rdMB"]) for e in ser if e["rdMB"] >= 1.0]
        s.record("reads", detail="secs reading >= 1 MB/s: %s" % rd[:40])

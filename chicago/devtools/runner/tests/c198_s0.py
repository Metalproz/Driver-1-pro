"""C198 S0: renderer cost per backend. Take a Ride CITY (default miami; NIGHT=1 = night), standing WARM s, then over SECS s:
process CPU seconds per wall second (1.0 = one core), EMU % (guest vblanks / 59.94 per s), guest FPS; per backend GL frame_perf
(total / emu CPU / present wall / scene GPU ms per frame) + full VRAM readbacks per frame (gl_coh_ring ENSURE events), VK
vk_perf (wait / acquire / present us, syncs, submits, pack flushes per frame); geom_correction (PGXP engagement, C199).
Renderer / scale come from RUNNER_SETTINGS (e.g. renderer="vulkan";supersampling=2), Extra draw from RUNNER_XDRAW=1.
Paced windowed numbers: DT_WINDOWED=1 DT_NORMAL_PRIORITY=1 (no other game run, no user game). PROF=1 = hostprof thread
samples into the run dir. SHOT=1 = a native screenshot at the end (Vulkan smoke).
C201 (Infrastructure #22): host_prof (main-thread split guest / GPU commands / SPU / present / pacer, thread CPU, foreground,
P-core share, GPU names, power) over the window; LOAD > 0 = laptop simulation from the level start (game pinned to CORE,
default 3, + a duty-cycle hog spinning LOAD of each 100 ms on that core, as c189_coldstart). Perf rows should run with
PSX_DISPLAY_RING=0 PSX_RECORDERS_OFF=1 (the debug port's display / VRAM ring reads VRAM back every frame on GL / ours)."""
import ctypes, ctypes.wintypes as W, json, os, subprocess, sys, time
from pathlib import Path

CITY = os.environ.get("CITY", "miami")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True,
               dev_mode=os.environ.get("DEV", "1") == "1")
FC, VB = 0x800970D8, 0x80095250


def cpu_seconds(pid):
    k32 = ctypes.WinDLL("kernel32")
    h = k32.OpenProcess(0x1000, False, pid)
    ft = [W.FILETIME() for _ in range(4)]
    k32.GetProcessTimes(h, *[ctypes.byref(f) for f in ft])
    k32.CloseHandle(h)
    v = lambda f: (f.dwHighDateTime << 32 | f.dwLowDateTime) / 1e7
    return v(ft[2]) + v(ft[3])


def safe(s, name, **kw):
    try:
        return s.d.cmd(name, **kw)
    except Exception as e:                       # a backend without that probe answers an error
        return {"error": str(e)[:160]}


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


def laptop_sim(pid):
    load, core = float(os.environ.get("LOAD", "0")), int(os.environ.get("CORE", "3"))
    if load <= 0:
        return None
    k = ctypes.WinDLL("kernel32"); k.OpenProcess.restype = ctypes.c_void_p
    h = ctypes.c_void_p(k.OpenProcess(0x0200 | 0x0400, False, pid))
    k.SetProcessAffinityMask(h, ctypes.c_size_t(1 << core)); k.CloseHandle(h)
    return subprocess.Popen([sys.executable, "-c", HOG, str(core), str(load)])


def run(s):
    _run(s, lambda: laptop_sim(s.p.pid))


def _run(s, start_sim):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if os.environ.get("NIGHT") == "1" else "")); s.wait_world(what="start")
    hog = start_sim()
    try:
        _measure(s)
    finally:
        if hog:
            hog.kill()


def _measure(s):
    time.sleep(float(os.environ.get("WARM", "6")))
    secs = float(os.environ.get("SECS", "30"))
    pid = s.p.pid
    coh0 = safe(s, "gl_coh_ring", n=1).get("total")
    safe(s, "host_prof", reset=1)
    c0, t0, v0, f0 = cpu_seconds(pid), time.time(), s.word(VB), s.word(FC)
    prof = None
    if os.environ.get("PROF") == "1":
        prof = subprocess.Popen([sys.executable, str(Path(__file__).resolve().parents[2] / "hostprof.py"), str(pid), "--secs",
                                 str(int(secs)), "--map", os.environ.get("SYMS", "")],
                                stdout=open(s.dir / "hostprof.txt", "w"), stderr=subprocess.STDOUT)
    time.sleep(secs)
    c1, t1, v1, f1 = cpu_seconds(pid), time.time(), s.word(VB), s.word(FC)
    hp = safe(s, "host_prof").get("host_prof")
    if prof: prof.wait(120)
    wall = t1 - t0
    vb = (v1 - v0) & 0xFFFFFFFF
    frames = (f1 - f0) & 0xFFFFFFFF
    res = {"city": CITY, "night": os.environ.get("NIGHT") == "1", "xdraw": bool(os.environ.get("RUNNER_XDRAW")),
           "settings": os.environ.get("RUNNER_SETTINGS", ""), "windowed": os.environ.get("DT_WINDOWED") == "1",
           "cpu_cores": round((c1 - c0) / wall, 3), "emu_pct": round(vb / wall / 59.94 * 100, 1),
           "fps": round(frames / wall, 2), "vblanks": vb, "frames": frames}
    if hp:
        res["host_prof"] = hp
        res["load"] = float(os.environ.get("LOAD", "0"))
    fp = safe(s, "frame_perf")
    if "all" in fp:
        res["gl"] = fp["all"]
    coh1 = safe(s, "gl_coh_ring", n=8192)
    if "events" in coh1 and coh0 is not None:
        ev = [e for e in coh1["events"] if e[0] >= coh0]
        kinds = {}
        for e in ev: kinds[e[2]] = kinds.get(e[2], 0) + 1
        fr = sorted({e[1] for e in ev})
        nf = max(1, (fr[-1] - fr[0] + 1)) if fr else 1
        res["gl_coh_per_frame"] = {k: round(v / nf, 2) for k, v in sorted(kinds.items())}
        res["gl_coh_window"] = {"events": len(ev), "frames": nf, "ring_total": coh1.get("total"), "start": coh0}
    vk = safe(s, "vk_perf", count=600)
    rows = vk.get("vk_perf") if isinstance(vk.get("vk_perf"), list) else []
    if rows:
        keys = ["wait_us", "acquire_us", "present_us", "submit", "sync", "pack", "blit", "upload", "copy", "geo", "tex", "alloc", "oneshot"]
        res["vk_per_frame"] = {k: round(sum(r.get(k, 0) for r in rows) / len(rows), 2) for k in keys}
        res["vk_per_frame"]["n"] = len(rows)
    gc = safe(s, "geom_correction")
    res["geom_correction"] = {k: v for k, v in gc.items() if k != "id"}
    (s.dir / "s0.json").write_text(json.dumps(res, indent=1), encoding="utf-8")
    s.record("s0", detail=json.dumps(res)[:1500])
    if os.environ.get("SHOT") == "1":
        s.screenshot("s0_%s" % CITY)
    s.check("alive", s.alive())
    s.check("game frames advance", frames > 0, "%d frames in %.0f s" % (frames, wall))

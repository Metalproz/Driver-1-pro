"""C205 (Infrastructure #27): GPU worker parity. Take a Ride CITY (NIGHT=1: night) with Invincibility + NIGHTMARE (NM=0
off), drive DRIVE s, save a state (slot SLOT), then for each mode in MODES (default 0,0,1,1 = GPU worker off, off, on,
on): switch the worker (debug c205_worker), load the state, log N per-vblank digests with no input (debug c205_digest:
guest VSync counter, CPU / clock+IRQ / timers / 2 MB RAM, GPU registers + the whole VRAM, SPU, CD). Lines are keyed by
the guest VSync counter; every mode must equal mode 0 on every common frame (off/off = the test's own determinism, off/on
= the worker). Headless = software renderer; DT_WINDOWED=1 + CHI_FEATURES_ON = Vulkan (Beetle) etc. Uncap stays off
(its adaptive speed depends on host time). WORKER_ENV=1: the worker comes from PSX_C205_GPU_WORKER at start-up instead.
START=fmv: no level; the state is saved while the intro movie plays (needs CHI_FEATURES_OFF=driver.personal:skip-intro).
START=menu: the state is saved in the main menu."""
import os, time
from runner import session as _session
dt = _session.dt

CITY = os.environ.get("CITY", "miami")
NM = os.environ.get("NM", "1") == "1"
DRIVE = float(os.environ.get("DRIVE", "8"))
SLOT = int(os.environ.get("SLOT", "7"))
N = int(os.environ.get("N", "600"))
MODES = [int(x) for x in os.environ.get("MODES", "0,0,1,1").split(",")]
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
VB, INV, NGHT = 0x80095250, 0x8009681C, 0x800933C8


def _read(path):
    out = {}
    try:
        for line in open(path):
            p = line.split()
            if len(p) >= 9:
                out[int(p[1], 16)] = tuple(p[2:])
    except OSError:
        pass
    return out


def run(s):
    start = os.environ.get("START", "level")
    if start == "fmv":
        t0, c0 = time.time(), s.d.cmd("fmv_state").get("mdec_decode_count", 0)
        while time.time() - t0 < 90:
            time.sleep(0.5)
            c = s.d.cmd("fmv_state").get("mdec_decode_count", 0)
            if c > c0 + 20:
                break
        s.record("fmv playing", ok=c > c0 + 20, detail="mdec decodes %d -> %d" % (c0, c))
        time.sleep(2.0)
    elif start == "menu":
        time.sleep(3.0)
    else:
        s.menu("take_a_ride/%s%s" % (CITY, "/night" if os.environ.get("NIGHT") == "1" else "")); s.wait_world(what="start")
        s.poke32(INV, 1)
        if NM:
            s.poke32(NGHT, 1)
        s.drive(DRIVE, s.car(0)[3])
    s.d.cmd("clear_input"); s.d.cmd("set_input", buttons="0xFFFF")
    time.sleep(0.5)
    r = s.d.cmd("savestate", op="save", slot=SLOT)
    s.record("save", ok=bool(r.get("ok")), detail=str(r)[:120])
    time.sleep(3.0)
    runs = []
    s.d.cmd("host_prof", reset=1)
    for i, mode in enumerate(MODES):
        if os.environ.get("WORKER_ENV") != "1":
            w = s.d.cmd("c205_worker", on=mode)
        else:
            w = s.d.cmd("c205_worker")
        path = s.dir / ("digest_%d_w%d.txt" % (i, mode))
        r = s.d.cmd("savestate", op="load", slot=SLOT)
        time.sleep(1.0)
        s.d.cmd("c205_digest", n=N, path=str(path))
        t0 = time.time()
        while time.time() - t0 < 30 + N / 20.0:
            time.sleep(1.0)
            try:
                if sum(1 for _ in open(path)) >= N:
                    break
            except OSError:
                pass
        s.d.cmd("c205_digest", n=0)
        d = _read(path)
        runs.append((mode, d))
        s.record("mode %d" % i, ok=bool(r.get("ok")) and len(d) > N // 2,
                 detail="worker %s, %d digests, vsync %s..%s" % (w.get("on"), len(d), min(d) if d else "-", max(d) if d else "-"))
    base = runs[0][1]
    for i, (mode, d) in enumerate(runs[1:], 1):
        common = sorted(set(base) & set(d))
        diff = [k for k in common if base[k] != d[k]]
        parts = ["cpu", "clk", "tim", "ram", "av", "spu", "cd"]
        first = ""
        if diff:
            k = diff[0]
            first = " first vsync %d: %s" % (k, ",".join(parts[j] for j in range(7) if base[k][j] != d[k][j]))
        s.check("run %d (worker %d) equals run 0 (worker %d)" % (i, mode, runs[0][0]),
                len(common) >= N // 2 and not diff,
                "%d common frames, %d differ%s" % (len(common), len(diff), first))
    hp = s.d.cmd("host_prof")
    s.record("gpu_worker", detail=str((hp.get("host_prof") or {}).get("gpu_worker"))[:300])
    s.check("alive", s.alive())

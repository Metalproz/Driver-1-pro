"""C205 (Infrastructure #27): deterministic host-cost benchmark. Loads a savestate (STATE = a .pst file, copied into
the copy's slot SLOT; without STATE: Take a Ride CITY + Invincibility + NIGHTMARE, drive DRIVE s, save it to OUT_STATE
if given) and measures host_prof over SECS seconds with no input after WARM s. The same state + the same guest speed
(CHI_UNCAP_FIXED + RUNNER_UNCAP) = the same guest work in every run, so the emulation thread's busy share / per-vblank
buckets compare configurations (env switches) far better than driving with chasers (c202_nm). Result: bench.json."""
import json, os, shutil, subprocess, sys, time
from pathlib import Path
from runner import session as _session
dt = _session.dt

CITY = os.environ.get("CITY", "ny")
SLOT = int(os.environ.get("SLOT", "7"))
WARM = float(os.environ.get("WARM", "4"))
SECS = float(os.environ.get("SECS", "20"))
DRIVE = float(os.environ.get("DRIVE", "10"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True,
               dev_mode=os.environ.get("DEV", "0") == "1")
INV, NGHT = 0x8009681C, 0x800933C8


def run(s):
    cards = s.copy_dir / "cards" / "scph1001"
    if os.environ.get("STATE"):
        cards.mkdir(parents=True, exist_ok=True)
        src = Path(os.environ["STATE"])
        dst = cards / (src.name.rsplit("_slot", 1)[0] + "_slot%02d.pst" % SLOT)
        shutil.copy2(src, dst)
        s.record("state", detail=str(dst.name))
    else:
        s.menu("take_a_ride/%s%s" % (CITY, "/night" if os.environ.get("NIGHT") == "1" else "")); s.wait_world(what="start")
        s.poke32(INV, 1)
        if os.environ.get("NM", "1") == "1":
            s.poke32(NGHT, 1)
        s.drive(DRIVE, s.car(0)[3])
    s.d.cmd("clear_input"); s.d.cmd("set_input", buttons="0xFFFF")
    if not os.environ.get("STATE"):
        s.d.cmd("savestate", op="save", slot=SLOT); time.sleep(3.0)
        if os.environ.get("OUT_STATE"):
            got = sorted(cards.glob("*_slot%02d.pst" % SLOT), key=os.path.getmtime)
            if got:
                shutil.copy2(got[-1], os.environ["OUT_STATE"])
                s.record("saved", detail=os.environ["OUT_STATE"])
    r = s.d.cmd("savestate", op="load", slot=SLOT)
    s.record("load", ok=bool(r.get("ok")), detail=str(r)[:100])
    time.sleep(WARM)
    s.d.cmd("host_prof", reset=1)
    prof = None
    if os.environ.get("PROF") == "1":   # hostprof --main samples with symbols (SYMS = llvm-nm -n of the exe)
        prof = subprocess.Popen([sys.executable, str(Path(__file__).resolve().parents[2] / "hostprof.py"), str(s.p.pid),
                                 "--secs", str(int(SECS)), "--interval", "1", "--top", "80", "--main",
                                 "--map", os.environ.get("SYMS", "")],
                                stdout=open(s.dir / "hostprof.txt", "w"), stderr=subprocess.STDOUT)
    time.sleep(SECS)
    if prof:
        prof.wait(180)
    hp = s.d.cmd("host_prof").get("host_prof") or {}
    (s.dir / "bench.json").write_text(json.dumps(hp, indent=1), encoding="utf-8")
    vb = hp.get("vblanks") or 1
    s.record("bench", detail="busy %.1f %% | per vblank guest %.2f gpu %.2f present %.2f ring %.2f rewind %.2f pace %.2f | worker %s" % (
        100.0 * hp.get("thread_cpu_ms", 0) / max(1.0, hp.get("wall_ms", 1)), hp.get("guest_ms", 0) / vb,
        hp.get("gpu_cmd_ms", 0) / vb, hp.get("present_ms", 0) / vb, hp.get("disp_ring_ms", 0) / vb,
        hp.get("rewind_ms", 0) / vb, hp.get("pace_ms", 0) / vb, (hp.get("gpu_worker") or {}).get("busy_ms")))
    s.check("alive", s.alive())

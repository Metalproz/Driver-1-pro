"""C717 (Infrastructure #262 28.11., user probe 62 snapshots 154952 / 154953: small dark particles on the ground around Tanner
after he got out at Star Island, Miami; the car he left (slot 17 there) was invisible = C712). Take a Ride miami, pose the
car at the snapshot's car (D1 34224, 221666, heading 1028), drive 2 s, stop, get out, then 5 shots ~10 frames apart and the
overlay FPS / EMU % (FPS stats block) for SECS s after the exit."""
import importlib.util, math, os, re, struct, time, glob
from pathlib import Path
from runner import session as _session
ENV = {} if os.environ.get("RUNNER_NO_PROBE_ENV") == "1" else _session.probe_env()
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
SECS = float(os.environ.get("SECS", "5"))
_spec = importlib.util.spec_from_file_location("c204_getin_mod", Path(__file__).with_name("c204_getin.py"))
gi = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(gi)


def fps_block(s):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    for l in open(logs[-1], encoding="latin1") if logs else ():
        m = re.search(r"FPS stats at 0x([0-9A-F]{8})", l)
        if m:
            return int(m.group(1), 16)
    return None


def run(s):
    s.menu("take_a_ride/miami"); s.wait_world(what="miami"); time.sleep(2)
    try:
        s.pose(34224, 221666, 1028 * 2 * math.pi / 4096)
    except _session.StepFailed as e:     # Star Island = area 2: a teleport cannot load it (textures may be area 1's)
        s.record("pose", ok=True, detail="area not loaded, continuing: %s" % e)
    time.sleep(1)
    s.drive(1.0); gi.stop(s)
    gi.get_out(s, "own car")
    fb = fps_block(s)
    for i in range(5):
        s.screenshot("exit_%d" % (i + 1)); gi.frames(s, 10)
    fps = []; emu = []
    t = time.time()
    while time.time() - t < SECS and fb:
        w = struct.unpack("<5I", s.ram(fb, 20))
        if w[0] == 0x31535046:
            fps.append(w[1]); emu.append(w[2])
        time.sleep(1.0)
    s.record("perf after exit", detail="FPS %s EMU %% %s (overlay, 1 s samples)" % (fps, emu))
    s.check("car 24 drawn after the exit", any(s.ram(0x800AF6A0 + 32 * 24, 18)), "")

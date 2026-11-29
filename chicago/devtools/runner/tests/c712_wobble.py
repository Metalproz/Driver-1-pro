"""C712 b (Infrastructure #262 28.11., user probe 62 snapshot 153456: Miami, diagonal camera, the yellow centre line
zig-zags = PS1 affine / integer-vertex wobble; probe 62's folder had geometry_correction / perspective_texturing off).
Take a Ride miami, pose at the snapshot spot (D1 41356, 432980, Driver heading 1933 = HDG 170; pose takes radians), settle, then 3 shots while turning
(steer left + light throttle), and the overlay's FPS / EMU % (FPS stats block, log 'FPS stats at') averaged over SECS s
parked. Run once with the copy's settings.toml PGXP keys false and once true (--reuse of a prepared copy)."""
import math, os, re, struct, time, glob
from pathlib import Path
from runner import session as _session
ENV = {} if os.environ.get("RUNNER_NO_PROBE_ENV") == "1" else _session.probe_env()
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
SECS = float(os.environ.get("SECS", "8"))
TAG = os.environ.get("TAG", "x")


def fps_block(s):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    for l in open(logs[-1], encoding="latin1") if logs else ():
        m = re.search(r"FPS stats at 0x([0-9A-F]{8})", l)
        if m:
            return int(m.group(1), 16)
    return None


def run(s):
    s.menu("take_a_ride/miami"); s.wait_world(what="miami"); time.sleep(2)
    s.pose(41356, 432980, 1933 * 2 * math.pi / 4096); time.sleep(2)
    fb = fps_block(s)
    fps = []; emu = []
    t = time.time()
    while time.time() - t < SECS:
        if fb:
            w = struct.unpack("<5I", s.ram(fb, 20))
            if w[0] == 0x31535046:
                fps.append(w[1]); emu.append(w[2])
        time.sleep(1.0)
    s.record("perf %s" % TAG, detail="FPS %s EMU %% %s (overlay, 1 s samples, parked)" % (fps, emu))
    s.screenshot("%s_still" % TAG)
    if os.environ.get("PRESENT") == "1":          # host frame at internal resolution (OpenGL only; Vulkan has no readback)
        q0 = int(s.d.cmd("present_shot_seq").get("seq", 0))
        s.d.cmd("present_shot", path=str(s.dir / ("%s_present.png" % TAG)))
        t1 = time.time()
        while int(s.d.cmd("present_shot_seq").get("seq", 0)) == q0 and time.time() - t1 < 10:
            time.sleep(0.2)
    m = 0xFFFF & ~(1 << _session.BTN["left"])
    for i in range(3):
        s.d.cmd("set_input", buttons="0x%04X" % (m & ~(1 << _session.BTN["cross"])) if i == 0 else "0x%04X" % m)
        time.sleep(0.35)
        s.screenshot("%s_turn_%d" % (TAG, i + 1))
    s.release()

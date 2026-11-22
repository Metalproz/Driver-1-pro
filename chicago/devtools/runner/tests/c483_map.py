"""C483 / C511 (Infrastructure #172, 18.11.): pause-menu 'Show Map' in CITY: speed + look + d-pad panning.
Take a Ride CITY (default rio), optional POSE='x,z,dir' (D1 units, car dir 0..4095), drive-free perf of the play view (PERF s),
pause, open the map (pause row MAPDOWN, default 6, then cross), perf with the map open (FPS = game frames / VBlank, EMU = VBlanks
per wall second / 59.94, GP0 packets per frame), screenshots; PAN='left:20,up:20,..' holds each direction for N VBlanks
(by the VSync word) and takes SHOTS frames along the way (frame series 'pan_<dir>_<k>'); closes the map with cross.
Records the map words (open flag 0x800967E8, MAPD2, pan words) and the guest hot functions while the map is open (HOT=1)."""
import os, time

CITY = os.environ.get("CITY", "rio")
MAPDOWN = int(os.environ.get("MAPDOWN", "6"))
PERF = float(os.environ.get("PERF", "4"))
PAN = os.environ.get("PAN", "left:30,right:60,up:30,down:60")
SHOTS = int(os.environ.get("SHOTS", "3"))
POSE = os.environ.get("POSE", "")
SESSION = dict(day="var_polish_cheats6_day.lev", night="var_polish_cheats6_night.lev", s4=True)
FLAG, VSYNC = 0x800967E8, 0x80095250
BITS = {"up": 4, "right": 5, "down": 6, "left": 7}


def sg(v):
    return v - (1 << 32) if v >> 31 else v


def words(s):
    return dict(open=s.word(FLAG), mapd2=s.word(0x80093628), sx=sg(s.word(0x8009362C)), sy=sg(s.word(0x80093630)))


FPS1 = int(os.environ.get("FPS1", "0x9F0825F0"), 0)   # driver_personal.c FPS block: +12 frames drawn, +16 VBlanks (sums)


def perf(s, tag, secs):
    """the dev overlay's own numbers: FPS = drawn frames (draw-buffer swaps) per wall second, EMU = VBlanks per wall second
    / 59.94; FPS(guest) = drawn frames per emulated second (the guest's own cost)"""
    global FPS1
    if s.word(FPS1) != 0x31535046:                      # the block address is logged (it moves with the plugins' allocations)
        import re as _re
        try:
            m = _re.findall(r"FPS stats at 0x([0-9A-Fa-f]+)", (s.dir / "game.log").read_text(errors="replace"))
            if m: FPS1 = int(m[-1], 16)
        except Exception:
            pass
    ok = s.word(FPS1) == 0x31535046
    f0, v0, t0 = s.word(FPS1 + 12), s.word(FPS1 + 16), time.time()
    g0 = int(s.d.cmd("gpu_ring_stats").get("total", 0))
    time.sleep(secs)
    f1, v1, t1 = s.word(FPS1 + 12), s.word(FPS1 + 16), time.time()
    g1 = int(s.d.cmd("gpu_ring_stats").get("total", 0))
    fr, vb, dt = (f1 - f0) & 0xFFFFFFFF, (v1 - v0) & 0xFFFFFFFF, t1 - t0
    fps, emu = round(fr / dt, 1), round(vb / dt / 59.94 * 100, 1)
    fpsg = round(fr / vb * 59.94, 1) if vb else 0.0
    gp = round((g1 - g0) / fr) if fr else 0
    s.record("perf " + tag, ok=ok, detail="FPS %.1f  EMU %.1f%%  FPS(guest) %.1f  GP0/frame %d  (frames %d, vblanks %d, %.1f s)" % (
        fps, emu, fpsg, gp, fr, vb, dt), fps=fps, emu=emu, fps_guest=fpsg, gp0=gp)
    return fps, emu, fpsg


def hold_vbl(s, d, n, shots, tag):
    s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << BITS[d])))
    v0 = s.word(VSYNC)
    marks = [n * (k + 1) // shots for k in range(shots)]
    k = 0
    t0 = time.time()
    while k < len(marks) and time.time() - t0 < 30:
        if ((s.word(VSYNC) - v0) & 0xFFFFFFFF) >= marks[k]:
            s.d.cmd("clear_input") if k == len(marks) - 1 else None
            s.screenshot("%s_%d" % (tag, k))
            s.record("%s_%d" % (tag, k), detail=str(words(s)))
            k += 1
        time.sleep(0.01)
    s.d.cmd("clear_input")
    time.sleep(0.3)


def open_map(s):
    """pause, cursor to MAPROW by reading Driver 1's pause cursor 0x80096F08 (every press held >= 4 vblanks), cross"""
    s.vpress("start", 0.25, 1.2)
    row, tries = int(os.environ.get("MAPROW", "9")), 0
    cur = s.word(s.PAUSE_CURSOR)
    while cur != row and tries < 16 and 0 <= cur <= 15:
        tries += 1
        s.vpress("down" if cur < row else "up", 0.25, 0.5)
        t0 = time.time()
        while s.word(s.PAUSE_CURSOR) == cur and time.time() - t0 < 1.0:
            time.sleep(0.05)
        cur = s.word(s.PAUSE_CURSOR)
    s.screenshot("pause_row")
    s.record("pause cursor", detail="%d after %d presses" % (cur, tries))
    s.vpress("cross", 0.25, 2.0)


def run(s):
    s.menu("take_a_ride/" + CITY); s.wait_world(what=CITY)
    time.sleep(2)
    if POSE:
        x, z, dr = [int(v) for v in POSE.split(",")]
        s.pose(x, z, dr * 6.283185307 / 4096)
        time.sleep(2)
    x, y, z, h, _ = s.car(0)
    s.record("player", detail="x %d z %d" % (x, z))
    s.screenshot("play")
    perf(s, "play", PERF)
    if os.environ.get("VKP") == "1":
        import json as _j
        open(s.dir / "vk_perf_play.json", "w").write(_j.dumps(s.d.cmd("vk_perf", count=30)))
    open_map(s)
    if os.environ.get("TRACE") == "1":            # #172 debug: the C511 words while the map stands
        rows = []
        for k in range(int(os.environ.get("TRACE_N", "30"))):
            rows.append("%d:%x clc=%x k1=%x k2=%x fp=%d l50=%d fr=%d" % (k, s.word(0x80097534) & 1, s.word(0x8008A5E0), s.word(0x80093618),
                        s.word(0x8009361C), sg(s.word(0x8009362C)), sg(s.word(0x80093630)), s.word(FPS1 + 12)))
            if k % 10 == 0:
                s.screenshot("trace_%02d" % k)
            time.sleep(0.05)
        s.record("trace", detail=" | ".join(rows))
    s.screenshot("map")
    s.record("map_open", detail=str(words(s)))
    s.check("map open", s.word(FLAG) == 1, str(words(s)))
    perf(s, "map", PERF)
    if os.environ.get("VKP") == "1":
        import json as _j
        r = s.d.cmd("vk_perf", count=30)
        open(s.dir / "vk_perf_map.json", "w").write(_j.dumps(r))
    if os.environ.get("HOT") == "1":
        r = s.d.cmd("phase_hot", top=12, set="static")
        s.record("hot", detail=" ".join("%s:%s" % (e["addr"], e["samples"]) for e in r.get("top", [])))
    for item in filter(None, PAN.split(",")):
        d, n = item.split(":")
        hold_vbl(s, d, int(n), SHOTS, "pan_" + d)
        if s.word(FLAG) != 1:
            break
    s.check("%s: map still open after the d-pad" % CITY, s.word(FLAG) == 1, str(words(s)))
    perf(s, "map_after_pan", PERF / 2)
    s.vpress("cross", 0.25, 1.5)
    s.record("after_cross", detail=str(words(s)))
    s.vpress("start", 0.25, 1.5)        # (cross returns to the pause menu; start resumes)
    time.sleep(1.0)
    s.screenshot("resumed")
    perf(s, "resumed", PERF / 2)

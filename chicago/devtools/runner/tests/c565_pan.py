"""C565 (Infrastructure #190, 20.11., user probe 55: 'map menu scrolling in Las Vegas drops FPS a lot'): the pause map's cost
WHILE PANNING. Take a Ride CITY (default vegas), pause -> Show Map (c483_map.open_map), then PANS rounds of: hold PANDIR1 for
PANVBL vblanks, hold PANDIR2 for PANVBL vblanks (back and forth, so the map never reaches its clamp and stands), with the dev
overlay's FPS block read over the whole pan time: FPS (drawn frames / wall s), EMU (vblanks / wall s / 59.94, uncapped headless),
FPS(guest) (drawn frames per emulated s = the guest's own cost), GP0 packets per frame; VKP=1 also the Vulkan backend's vk_perf
(DT_HIDDENVK=1 DT_RENDERER=vulkan) for the pan window. A static perf (map standing) before, for reference. Screenshots: map, pan."""
import os, time, json
import importlib.util
from pathlib import Path

_sp = importlib.util.spec_from_file_location("c483_c565", Path(__file__).with_name("c483_map.py"))
M = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(M)
CITY = os.environ.get("CITY", "vegas")
SESSION = M.SESSION
BITS = M.BITS


def run(s):
    s.menu("take_a_ride/" + CITY); s.wait_world(what=CITY)
    time.sleep(2)
    M.open_map(s)
    time.sleep(1.0)
    s.screenshot("map")
    c = s.word(0x80093618)                               # C565 diagnostics: the C511 cache + its plan header, the hook words
    if c:
        s.record("c565 header", detail="cache %08X | %s | hook %08X %08X mapc %08X" % (c, " ".join("%08X" % s.word(c - 0x100 + 4 * k) for k in range(16)),
                 s.word(0x80057D34), s.word(0x80057D38), s.word(0x8008A528)))
    s.check("map open", s.word(M.FLAG) == 1, str(M.words(s)))
    M.perf(s, "map_static", float(os.environ.get("PERF", "4")))
    for pk in filter(None, os.environ.get("POKES", "").split(",")):   # #190 experiment: addr=word (4 byte writes)
        a, v = (int(x, 0) for x in pk.split("="))
        s.poke32(a, v)
        s.record("poke", detail="%08X = %08X (read %08X)" % (a, v, s.word(a)))
    if os.environ.get("STEPS"):                          # #190 A/B: single pan steps (one drawn map frame each), settled shots
        k = 0
        for item in os.environ["STEPS"].split(","):
            d, cnt = item.split(":")
            for _ in range(int(cnt)):
                f0, l0 = s.word(0x8009362C), s.word(0x80093630)
                s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << BITS[d])))
                tt = time.time()
                while s.word(0x8009362C) == f0 and s.word(0x80093630) == l0 and time.time() - tt < 2.0:
                    time.sleep(0.002)
                s.d.cmd("clear_input")
                time.sleep(0.6)
                k += 1
                p = s.screenshot("step_%02d" % k)
                s.record("step %d" % k, detail="%s fp %d l50 %d" % (d, M.sg(s.word(0x8009362C)), M.sg(s.word(0x80093630))))
        return
    d1, d2 = os.environ.get("PANDIR1", "left"), os.environ.get("PANDIR2", "right")
    n, rounds = int(os.environ.get("PANVBL", "40")), int(os.environ.get("PANS", "4"))
    # first move off the clamp towards d2 a little, then alternate
    FPS1 = M.FPS1
    if s.word(FPS1) != 0x31535046:
        M.perf(s, "probe", 0.2); FPS1 = M.FPS1
    f0, v0, t0 = s.word(FPS1 + 12), s.word(FPS1 + 16), time.time()
    g0 = int(s.d.cmd("gpu_ring_stats").get("total", 0))
    if os.environ.get("VKP") == "1":
        try: s.d.cmd("vk_perf", count=1)
        except Exception: pass
    for r in range(rounds):
        for d in (d1, d2):
            s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << BITS[d])))
            vs = s.word(M.VSYNC); tt = time.time()
            while ((s.word(M.VSYNC) - vs) & 0xFFFFFFFF) < n and time.time() - tt < 30:
                time.sleep(0.01)
            if r == 0 and d == d1:
                s.screenshot("pan_mid")
            if os.environ.get("PANSHOTS") == "1":         # #190 A/B: a frame while the d-pad is still held + the DISPLAYED frame's key
                b0 = s.word(0x80097534) & 1                # (C565 header DONE[b ^ 1] = the key of the last finished frame; checked
                h = s.word(0x80093618) - 0x100             #  unchanged around the shot)
                k0 = s.word(h + 0x20 + 16 * (b0 ^ 1))
                s.screenshot("pan_%d%s" % (r, d[0]))
                b1 = s.word(0x80097534) & 1
                k1 = s.word(h + 0x20 + 16 * (b1 ^ 1))
                s.record("panshot %d%s" % (r, d[0]), detail=("key %08X" % k0) if (b0 == b1 and k0 == k1) else "key unsure")
    s.d.cmd("clear_input")
    f1, v1, t1 = s.word(FPS1 + 12), s.word(FPS1 + 16), time.time()
    g1 = int(s.d.cmd("gpu_ring_stats").get("total", 0))
    fr, vb, dt = (f1 - f0) & 0xFFFFFFFF, (v1 - v0) & 0xFFFFFFFF, t1 - t0
    fps, emu = round(fr / dt, 1), round(vb / dt / 59.94 * 100, 1)
    fpsg = round(fr / vb * 59.94, 1) if vb else 0.0
    gp = round((g1 - g0) / fr) if fr else 0
    s.record("perf pan", detail="FPS %.1f  EMU %.1f%%  FPS(guest) %.1f  GP0/frame %d  (frames %d, vblanks %d, %.1f s)" % (
        fps, emu, fpsg, gp, fr, vb, dt), fps=fps, emu=emu, fps_guest=fpsg, gp0=gp)
    if os.environ.get("VKP") == "1":
        try:
            open(s.dir / "vk_perf_pan.json", "w").write(json.dumps(s.d.cmd("vk_perf", count=30)))
        except Exception as e:
            s.record("vk_perf", ok=False, detail=str(e))
    if os.environ.get("HOT") == "1":
        s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << BITS[d1])))
        r = s.d.cmd("phase_hot", top=14, set="static")
        s.d.cmd("clear_input")
        s.record("hot", detail=" ".join("%s:%s" % (e["addr"], e["samples"]) for e in r.get("top", [])))
    s.check("%s: map still open after the pan" % CITY, s.word(M.FLAG) == 1, str(M.words(s)))
    s.screenshot("after_pan")

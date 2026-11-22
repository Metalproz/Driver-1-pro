"""C348 (Infrastructure #113): Tanner after getting out near the end of Driver 2 mission 1 (the user's case). Probe env
(PROBE, default 'd2 cities 49', incl. run_env CHI_U2_CUTPLAY=1) + the U2 test aid; u2_mission's logic tier for M1 (on-foot
start, into the target car, posed near Jones, out again) with Tanner's texture VRAM (strip / CLUT) read + screenshots at the
on-foot start and every ~0.5 s for HOLD s after getting out near Jones; VK=1 adds present_shots (DT_HIDDENVK=1
DT_RENDERER=vulkan). Checks: texture words equal the start's; no 'overwritten' / 'flat colours'."""
import importlib.util, math, os, time
from pathlib import Path
import numpy as np
from runner import session as _session

_s = importlib.util.spec_from_file_location("u2m", str(Path(__file__).with_name("u2_mission.py")))
U = importlib.util.module_from_spec(_s); _s.loader.exec_module(U)
_s2 = importlib.util.spec_from_file_location("c348", str(Path(__file__).with_name("c348_tanner.py")))
T = importlib.util.module_from_spec(_s2); _s2.loader.exec_module(T)
ENV = _session.probe_env(os.environ.get("PROBE", "d2 cities 49"))
ENV.update({"CHI_U2": "1", "CHI_U2_LOG": "1", "CHI_U2_TEST": "1", "CHI_C204": "1", "CHI_C204_LOG": "1", "CHI_C288": "1"})
os.environ.setdefault("RUNNER_SELECT_MISSION", "1")
SESSION = dict(day="var_m49_chi_day.lev", night="var_m49_chi_night.lev", s4=True, env=ENV)
HOLD = float(os.environ.get("HOLD", "6"))
VK = os.environ.get("VK") == "1"


def run(s):
    vk = None
    if VK:
        spec = importlib.util.spec_from_file_location("vk", str(Path(__file__).with_name("c198_vk_smoke.py")))
        vk = importlib.util.module_from_spec(spec); spec.loader.exec_module(vk)
    T.CITY = "chicago"
    U.start(s)
    U.wait_state(s, lambda st: st["frame"] >= 5, 150, "core frame 5 (after the intro cutscene)")
    time.sleep(2.0)
    ref = T.tex(s)
    s.screenshot("m1_start")
    if vk:
        vk.present_shot(s, "m1_start")
    U.wait_state(s, lambda st: U.target(s, st, 0)[6] > 0, 15, "car target 0 created")
    k = U.target(s, U.status(s), 0)[6]
    U.to_door(s, k)
    U.wait_state(s, lambda st: st["done"] & 1, 15, "got into car 0")
    s.wait_for(lambda: "Get to Jones." in U.messages(s), 10, "message 'Get to Jones.'")
    t2 = U.target(s, U.status(s), 2)
    d, a = -1500, 2 * math.pi * (t2[5] & 4095) / 4096.0
    x, z = U.d2_to_d1(s, int(t2[3] + d * math.sin(a)), int(t2[4] + d * math.cos(a)))
    s.pose(x, z, t2[5] & 4095)
    s.wait_for(lambda: "Get into Jones' car." in U.messages(s), 20, "message 'Get into Jones' car.'")
    time.sleep(1.0)
    for _ in range(4):
        U.tap2(s, ("up", "triangle"), 4)
        if s.wait_for(lambda: (U.status(s) or {}).get("ptype") == 2, 4, "on foot again", fail=False):
            break
    bad = []
    t0 = time.time(); i = 0
    while time.time() - t0 < HOLD:
        t = T.tex(s)
        dd = {kk: int((t[kk] != ref[kk]).sum()) for kk in ("strip", "clut")}
        s.screenshot("m1_jones_%02d" % i)
        if vk and i % 3 == 0:
            vk.present_shot(s, "m1_jones_%02d" % i)
        s.record("tex %d" % i, ok=not any(dd.values()), detail="differing %s" % dd)
        if any(dd.values()):
            bad.append(i); np.savez(str(s.dir / ("tex_%02d.npz" % i)), **t)
        i += 1
        time.sleep(0.4)
    np.savez(str(s.dir / "tex_ref.npz"), **ref)
    ev = [l.split("personal: ", 1)[-1] for l in T.log_lines(s) if "C204 Tanner" in l and ("VRAM" in l or "CLUT" in l or "uploaded" in l)]
    cut = [l.split(": ", 1)[-1][:120] for l in T.log_lines(s) if "U2 cutscene" in l][:6]
    s.record("texture events", detail=" | ".join(ev[-8:]))
    s.record("cutscene lines", detail=" | ".join(cut))
    s.check("Tanner texture equal after getting out near Jones", not bad, "samples with other words: %s" % bad)
    s.check("no overwrite / flat colours", not any("overwritten" in e or "flat colours" in e for e in ev), str(ev[-4:]))
    s.check("alive", s.alive())

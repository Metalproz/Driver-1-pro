"""C348 (Infrastructure #113): Tanner's texture through Driver 2 missions. MISSION=n (CITY = its city for the spot list:
chicago / havana / vegas / rio), probe env (PROBE, default 'd2 cities 49', CUTPLAY incl.) + the U2 test aid. After the intro
(core frame 5): on foot -> sample + into car target 0 (test aid door pose); then exit / sample / back in at the start and
after pose hops to HOPS of the city's C322 spots (area switches). A sample = Tanner's strip / CLUT / city-spot VRAM 2 and
40 frames after getting out + a screenshot (VK=1: present_shot). Checks: every sample's placed texture = the first sample's;
no 'used by the game' / 'overwritten' / 'written by the game' / 'flat colours' line after the first exit."""
import importlib.util, os, time
from pathlib import Path
import numpy as np
from runner import session as _session

_s = importlib.util.spec_from_file_location("u2m", str(Path(__file__).with_name("u2_mission.py")))
U = importlib.util.module_from_spec(_s); _s.loader.exec_module(U)
_s2 = importlib.util.spec_from_file_location("c348", str(Path(__file__).with_name("c348_tanner.py")))
T = importlib.util.module_from_spec(_s2); _s2.loader.exec_module(T)
ENV = _session.probe_env(os.environ.get("PROBE", "d2 cities 49"))
ENV.update({"CHI_U2": "1", "CHI_U2_LOG": "1", "CHI_U2_TEST": "1", "CHI_C204": "1", "CHI_C204_LOG": "1", "CHI_C288": "1"})
ENV.update({k: v for k, v in os.environ.items() if k.startswith("CHI_")})
os.environ.setdefault("RUNNER_SELECT_MISSION", "1")
SESSION = dict(day="var_m49_chi_day.lev", night="var_m49_chi_night.lev", s4=True, env=ENV)
HOPS = int(os.environ.get("HOPS", "3"))
VK = os.environ.get("VK") == "1"
BAD = ("used by the game", "overwritten", "written by the game", "flat colours", "in use")


def placed(s):
    """the texels Tanner draws from now: the strip (both textures) or the city spot + the strip's second texture"""
    t = T.tex(s)
    return t


def run(s):
    vk = None
    if VK:
        spec = importlib.util.spec_from_file_location("vk", str(Path(__file__).with_name("c198_vk_smoke.py")))
        vk = importlib.util.module_from_spec(spec); spec.loader.exec_module(vk)
    U.start(s)
    U.wait_state(s, lambda st: st["frame"] >= 5, 150, "core frame 5 (after the intro)")
    time.sleep(1.0)
    st = U.status(s)
    samples, n_log0 = [], None

    def shot(tag):
        s.screenshot(tag)
        if vk:
            vk.present_shot(s, tag)

    def sample(tag):
        T.frames(s, 2)
        a = placed(s)
        shot(tag + "_f2")
        T.frames(s, 38)
        b = placed(s)
        samples.append((tag, a, b))

    if st["ptype"] == 2:
        sample("start_on_foot")
        n_log0 = len(T.log_lines(s))
        k = None
        if s.wait_for(lambda: U.target(s, U.status(s), 0)[6] > 0, 6, "car target 0", fail=False):
            k = U.target(s, U.status(s), 0)[6]
        else:                                            # no mission car: the nearest traffic car set down beside him
            for r in range(20):
                rec = s.ram(U.REC + 0x50 * r, 4)
                if rec[1] and 0 < rec[0] + 1 < 23:
                    k = rec[0] + 1; break
            if k is not None:
                U.bring_car(s, k)
        try:
            if k is None:
                raise RuntimeError("no car")
            U.to_door(s, k)
            U.wait_state(s, lambda st: st["ptype"] == 1, 10, "in a car")
        except Exception as e:
            s.record("into a car", ok=False, detail=str(e)[:150])
    places = [None] + [sp for sp in T.SPOTS[:HOPS + 2]][:HOPS]
    outs = 0
    for i, sp in enumerate(places):
        if (U.status(s) or {}).get("ptype") != 1:
            s.record("not in a car", ok=False, detail=str(U.status(s))); break
        if sp is not None:
            try:
                T.go_spot(s, sp)
            except Exception as e:
                s.record("hop %s" % sp["name"], ok=False, detail=str(e)[:150]); s.release(); s._release_pose(); continue
        else:
            time.sleep(0.5)
        got = False
        for _ in range(3):
            U.tap2(s, ("up", "triangle"), 4)
            if s.wait_for(lambda: (U.status(s) or {}).get("ptype") == 2, 3, "on foot", fail=False):
                got = True; break
        name = sp["name"] if sp else "mission_start"
        s.record("exit " + name, ok=got, detail="ptype %s" % (U.status(s) or {}).get("ptype"))
        if not got:
            continue
        outs += 1
        if n_log0 is None:
            n_log0 = len(T.log_lines(s))
        sample(name)
        T.frames(s, 30)
        U.tap2(s, ("triangle",), 4)
        if not s.wait_for(lambda: (U.status(s) or {}).get("ptype") == 1, 4, "back in", fail=False):
            left = [l for l in T.log_lines(s) if "getting out at" in l]
            k = int(left[-1].rsplit("left car ", 1)[1].split()[0]) if left else -1
            if k >= 0:
                try:
                    U.to_door(s, k)                       # test aid: Tanner at the left car's door + TRIANGLE
                    s.wait_for(lambda: (U.status(s) or {}).get("ptype") == 1, 5, "back in (door aid)", fail=False)
                except Exception as e:
                    s.record("back in", ok=False, detail=str(e)[:120])
    ref = samples[0][2] if samples else None
    bad = []
    for tag, a, b in samples:
        keys = [k for k in ("strip", "clut") if k in a]
        d = {k: (int((a[k] != ref[k]).sum()), int((b[k] != ref[k]).sum())) for k in keys}
        s.record("tex " + tag, ok=not any(x for v in d.values() for x in v), detail="differing (f2, f40) %s" % d)
        if any(x for v in d.values() for x in v):
            bad.append(tag); np.savez(str(s.dir / ("tex_%s.npz" % tag)), **a)
    if ref is not None:
        np.savez(str(s.dir / "tex_ref.npz"), **ref)
    ev = [l.split("personal: ", 1)[-1] for l in T.log_lines(s)[(n_log0 or 0):] if ("C204 Tanner" in l or "C348" in l)]
    s.record("texture events after the first sample", detail=" | ".join(ev[-8:]))
    s.check("got out", outs >= 1, "%d exits" % outs)
    s.check("Tanner's texture words equal in every sample (2 / 40 frames after getting out)", not bad, str(bad))
    s.check("no foreign texels / flat colours after the first sample", not any(b in e for e in ev for b in BAD), str(ev[-4:]))
    s.check("alive", s.alive())

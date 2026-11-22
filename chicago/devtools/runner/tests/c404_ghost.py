"""C404 / C405 gate (Infrastructure #134, 13.11.; from devtest/infra134/i134_ghost.py). C404: mission cars drawn ON the moving player (probe 50: M7 vans through the player's car, cars on Tanner while walking)
and Tanner's run in the intro cutscene (animation check). Per MISSIONS (real menu, CHI_U2_TEST door aid):
  intro: shots every ~0.3 s while the intro cutscene plays (INTRO_SHOTS, default 10) -> Tanner's limbs;
  walk:  on foot, UP held WALK s (default 4): car table sampled every ~0.25 s, 3 shots;
  car:   (on-foot missions: into the nearest live mission car / target CAR_T) CROSS (gas) held DRIVE s: same sampling, 3 shots;
  out:   (in a car, doors not locked) TRIANGLE -> on foot, UP WALK s again.
GHOST = a live record whose draw x / z (+0xC8 / +0xD0, what DrawCar FUN_8003A698 draws) lies within 1500 of the player
(car 0 +0x18 / +0x20) while the car itself stands > 400 from that draw point. check: 0 ghosts in every phase.
C405: the intro's on-foot Tanner (C378 cutscene pose) is drawn animated: C204 test-aid lines 'C405 fN cutscene Tanner drawn:
action a frame f' (CHI_C204_LOG) must show >= 4 distinct action / frame pairs.
Default = M7 (Caine's compound: probe-50 user report): intro, walk, into car target 8, drive.
Env: MISSIONS=7 CAR_T=8 PHASES=intro,walk,car,out DRIVE=6 GAS=cross XENV=K=V,...  (M3 / M16: PHASES=car,out = drive, get out, walk)"""
import importlib.util, os, sys, time, struct, math, json
from pathlib import Path
T = Path(r"D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago/devtools/runner/tests")
sys.path.insert(0, str(T))
_spec = importlib.util.spec_from_file_location("u2m", str(T / "u2_mission.py"))
U = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(U)
from city_switch import quit_to_menu  # noqa: E402
sys.path.insert(0, r"D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago/devtools/u2")
sys.path.insert(0, r"D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago/devtools")

_E = os.environ
ENV = {"CHI_U2": "1", "CHI_U2_LOG": "1", "CHI_C204": "1", "CHI_C288": "1", "CHI_U2_TEST": "1", "CHI_C204_LOG": "1"}
for kv in filter(None, _E.get("XENV", "").split(",")):
    k, v = kv.split("="); ENV[k] = v
SESSION = dict(day=_E.get("U2_DAY", "var_m49_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m49_chi_night.lev"), s4=True, env=ENV,
               reuse=_E.get("REUSE") == "1")
CAR0, CSZ, REC = 0x8009B0A4, 0x18C, 0x80098950


def ghosts(s):
    raw = s.ram(CAR0, CSZ * 23)
    recs = s.ram(REC, 0x50 * 22)
    x0, z0 = struct.unpack_from("<i", raw, 0x18)[0], struct.unpack_from("<i", raw, 0x20)[0]
    g, near = [], []
    for k in range(1, 23):
        r = recs[0x50 * (k - 1): 0x50 * k]
        if not (r[1] != 0 and r[0] + 1 == k):
            continue
        x, z = struct.unpack_from("<i", raw, CSZ * k + 0x18)[0], struct.unpack_from("<i", raw, CSZ * k + 0x20)[0]
        mx, mz = struct.unpack_from("<i", raw, CSZ * k + 0xC8)[0], struct.unpack_from("<i", raw, CSZ * k + 0xD0)[0]
        dm, dr = math.hypot(mx - x0, mz - z0), math.hypot(x - mx, z - mz)
        if dm < 1500 and dr > 400:
            g.append("car%d st%d draw %.0f from player, really %.0f away" % (k, r[1], dm, math.hypot(x - x0, z - z0)))
        if math.hypot(x - x0, z - z0) < 3000:
            near.append(k)
    return g, near


def all_log(s, key):
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return [l.strip() for l in open(src, encoding="latin1") if key in l]
    except OSError:
        return []


def rec_poses(s, n):
    """distinct (action, frame1) of the on-foot player's stream in the intro's REDRIVER2 recording (C378 asset u2_cutped_<n>_0.bin)"""
    import glob as _g
    g = _g.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / "**" / ("u2_cutped_%d_0.bin" % n)), recursive=True)
    if not g:
        return None
    b = open(g[0], "rb").read(); nf = struct.unpack_from("<I", b, 16)[0]; q = 20; ps = set()
    for _ in range(nf):
        c = b[q]
        for i in range(c):
            r = b[q + 1 + 24 * i: q + 25 + 24 * i]
            if r[0] == 0 and struct.unpack("b", r[4:5])[0] != 0:
                ps.add((r[1], r[2]))
        q += 1 + 24 * c
    return len(ps)


def c404_val(lines):
    v = None
    for l in lines:
        if "U2 C404 f" in l:
            import re
            m = re.search(r"U2 C404 f-?\d+: (\d+) car", l)
            if m:
                v = int(m.group(1))
    return v


def sample(s, secs, tag, res, shots=3):
    """RAM samples (probe words: informative only, the mission frame rewrites them after the draw) + the draw-time count
    (plugin log 'U2 C404 fN: n car(s) drawn on the player', CHI_U2_LOG, builds with the C404 test aid) = the check"""
    L0 = U.u2_log(s); k0 = len(L0); v0 = c404_val(L0)
    t0 = time.time(); k = 0; nshot = 0; worst = []
    while time.time() - t0 < secs:
        g, _ = ghosts(s)
        k += 1
        if g:
            worst.append(g)
        if nshot < shots and time.time() - t0 >= nshot * secs / shots:
            s.screenshot("%s_%d" % (tag, nshot)); nshot += 1
        time.sleep(0.2)
    L = U.u2_log(s)[k0:]
    vals = ([v0] if v0 is not None else []) + [c404_val([l]) for l in L if "U2 C404 f" in l]
    res[tag] = dict(samples=k, probe_samples=len(worst), probe_first=worst[:2], drawtime_counts=vals[:40])
    if vals:
        s.check("%s: no mission car drawn on the player at draw time (C404 counts %s)" % (tag, vals[:12]), max(vals) == 0, "")
    else:
        s.record("%s: no draw-time log (exe without the C404 aid); RAM probe samples with a car at the player %d / %d" % (tag, len(worst), k))


def one(s, n, res):
    import finish
    finish.bind(U)
    phases = _E.get("PHASES", "intro,walk,car,out" if _E.get("MISSIONS") else "intro,walk,car").split(",")
    k0 = len(U.u2_log(s)); c0 = len(all_log(s, "C405 f"))
    r = res.setdefault("M%d" % n, {})
    import threading
    shots = []
    def introwatch():                                  # shots while the intro (status +0xA8: state 2, sub 0) plays
        t0 = time.time(); b = None
        while time.time() - t0 < 300 and len(shots) < int(_E.get("INTRO_SHOTS", "40")):
            try:
                st = U.status(s)
                if st and st["mission"] == n:
                    w = s.word(st["base"] + 0xA8)
                    if (w & 0xFF) == 2 and ((w >> 8) & 0xFF) == 0:
                        s.screenshot("m%d_intro_%02d_f%04d" % (n, len(shots), w >> 16)); shots.append(w >> 16); continue
                    if st["state"] == 1 and any("released" in l for l in U.u2_log(s)[k0:]):
                        break
            except Exception:
                pass
            time.sleep(0.005)
    th = threading.Thread(target=introwatch, daemon=True)
    if "intro" in phases:
        th.start()
    U.menu_mission(s, n)
    s.wait_for(lambda: (U.status(s) or {}).get("mission") == n and (U.status(s) or {}).get("state") == 1, 120, "M%d running" % n)
    if "intro" in phases:
        th.join(120)
        r["intro_frames"] = shots
        lines = all_log(s, "C405 f")[c0:]
        poses = sorted(set((l.split("action ")[1].split()[0], l.split("frame ")[1].split()[0]) for l in lines))
        r["c405_lines"] = len(lines); r["c405_poses"] = poses[:40]
        rec = rec_poses(s, n)
        need = min(4, rec) if rec else 4
        if lines:
            s.check("M%d intro: the cutscene Tanner's drawn pose changes (%d lines, %d distinct action/frame; the recording has %s)" % (n, len(lines), len(poses), rec),
                    len(poses) >= need, str(poses[:12]))
    s.wait_for(lambda: any("released" in l for l in U.u2_log(s)[k0:]), 90, "M%d intro released" % n, fail=False)
    time.sleep(0.5)
    st = U.status(s)
    if "walk" in phases and st.get("ptype") == 2:
        s.hold("up"); sample(s, float(_E.get("WALK", "4")), "m%d_walk" % n, r); s.release()
    if "car" in phases:
        st = U.status(s)
        if st.get("ptype") == 2:
            ti = int(_E.get("CAR_T", "8" if n == 7 else "-1"))
            k = -1
            if ti >= 0:
                U.wait_state(s, lambda st: U.target(s, st, ti)[6] > 0, 30, "car target %d created" % ti)
                k = U.target(s, U.status(s), ti)[6]
            else:
                _, near = ghosts(s)
                k = near[0] if near else -1
            s.check("M%d into car %d" % (n, k), k > 0 and finish.getin(s, k), str(U.status(s)))
            time.sleep(0.5)
        s.hold(*_E.get("GAS", "cross").split("+")); sample(s, float(_E.get("DRIVE", "6")), "m%d_car" % n, r); s.release()
    if "out" in phases and (U.status(s) or {}).get("ptype") == 1:
        s.hold("square"); time.sleep(2.5); s.release(); time.sleep(0.5)
        for _ in range(3):                             # C204_PAD_LEAVECAR = UP + TRIANGLE, held until the game frame's pad has it
            s.hold("up", "triangle"); t = time.time()
            while (s.word(0x8009705C) & 0x1010) != 0x1010 and time.time() - t < 3.0:
                time.sleep(0.005)
            time.sleep(0.15); s.release()
            if s.wait_for(lambda: (U.status(s) or {}).get("ptype") == 2, 5, "M%d out of the car" % n, fail=False):
                break
            time.sleep(1.0)
        time.sleep(2.5)
        if (U.status(s) or {}).get("ptype") == 2:
            s.hold("up"); sample(s, float(_E.get("WALK", "4")), "m%d_out" % n, r); s.release()
        else:
            r["out"] = "could not get out (doors locked?)"
    r["log"] = [l[-160:] for l in U.u2_log(s)[k0:] if "C401" in l or "C404" in l][:20]
    (s.dir / ("res_%s.json" % _E.get("TAG", "c404"))).write_text(json.dumps(res, indent=1))
    if s.word(U.EXIT) != 0:
        time.sleep(2)
        for _ in range(4):
            s.press("down", gap=0.5)
        s.press("cross", gap=1.0); s.press("left", gap=0.4); s.press("cross", gap=1.0); time.sleep(5)
    else:
        quit_to_menu(s)
    s.wait_for(s.in_frontend, 40, "back in the menus after M%d" % n, fail=False)


def run(s):
    s.press("start", gap=1.5)
    s.press("triangle"); time.sleep(2)
    res = {}
    for n in [int(v) for v in _E.get("MISSIONS", "7").split(",")]:
        one(s, n, res)

"""C424 / C426 / C430 (Infrastructure #146, 15.11., user probe 52 minimap reports): one Driver 2 mission from the real menu
(default M7 'Caine's compound', on foot -> into car target CAR_T with the CHI_U2_TEST door aid), then the player is posed at
the user's snapshot spots (POSE='x,z,dir;...' Driver 1 units, dir 0..4095 = car +0xF8) and held there; per pose: a screenshot
and a GP0 frame capture (GPUCAP=1, psxrecomp/tools/gpu_frame_capture.py) of the newest frame -> pose<i>.json / .png in the run
dir (CAPN vblanks back, default 4). FLASH=1 (C430): after the last pose, Driver 1's 'lost the cops' minimap flash is armed as
the game arms it (felony 0x80097708 > 658, flash timer 0x80096D54 = 48 = what FUN_8005474C sets when ppk 0x8009770C == -1) and
FLASHN shots are taken while it runs. DMG=z0,..,z5 sets the player car's damage zones after each pose; DRIVE_S=s drives on
(throttle) with a shot every SHOTDT s, then one capture. FREE=1: Chicago Take a Ride instead of a mission (same poses)."""
import importlib.util, json, os, struct, subprocess, sys, time
from pathlib import Path

_E = os.environ
_E.setdefault("PROBE", "d2 cities 52")
_E.setdefault("MENU", "1")
_E.setdefault("MISSION", "7")
_sp = importlib.util.spec_from_file_location("u2_mission_c424", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session

FREE = _E.get("FREE", "0") == "1"
ENV = dict(_session.probe_env(), **({} if FREE else UM.ENV))
for k, v in _E.items():
    if k.startswith(("CHI_", "PSX_")):
        ENV[k] = v
SESSION = dict(day=_E.get("U2_DAY", "var_m52_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m52_chi_night.lev"), s4=True, env=ENV)
TOOL = r"D:/recomps/Apps/Driver-DriverRecompiled/psxrecomp/tools/gpu_frame_capture.py"
CAR0 = 0x8009B0A4


def cap(s, tag):
    if _E.get("GPUCAP", "1") != "1":
        return
    r = subprocess.run([sys.executable, TOOL, "--port", _E.get("PORT", "4463"), "--tag", tag, "--out", str(s.dir), "--no-shot", "--frames", _E.get("CAPN", "4")],
                       capture_output=True, text=True, timeout=180, creationflags=0x08000000)
    s.record("gpu capture %s" % tag, detail="rc %d %s" % (r.returncode, (r.stdout + r.stderr).strip().splitlines()[-1:]))


def run(s):
    if FREE:
        s.menu("take_a_ride/chicago")
        s.wait_for(s.in_level, 120, "in level")
    else:
        UM.start(s)
        t0 = time.time()
        while time.time() - t0 < 90:                      # the intro: status +0xA8 = cutscene state
            st = UM.status(s)
            if st and (s.word(st["base"] + 0xA8) & 0xFF) == 0 and st["frame"] > 2:
                break
            time.sleep(0.25)
        s.record("control", detail=str(UM.status(s)))
        if _E.get("CAR_T", "8"):
            k = UM.getin_target(s, int(_E.get("CAR_T", "8")))
            s.record("into car target", detail="car %d" % k)
            time.sleep(1.0)
    poses = [p for p in _E.get("POSE", "").split(";") if p]
    for i, p in enumerate(poses):
        x, z, d = (int(v) for v in p.split(","))
        s.pose(x, z, d * 6.283185307 / 4096)
        if _E.get("DMG"):                                 # C424: the snapshot's damage zones (car +0x114, 6 ints)
            for k, v in enumerate(int(v) for v in _E["DMG"].split(",")):
                s.poke32(CAR0 + 0x114 + 4 * k, v)
        time.sleep(float(_E.get("SETTLE", "1.5")))
        s.record("pose%d" % i, detail="car0 %s dir %d map %d,%d" % (s.car(0)[:3], s.word(CAR0 + 0xF8) & 0xFFF, s.word(0x80096D24),
                                                                     s.word(0x80096D28)))
        s.screenshot("pose%d" % i)
        cap(s, "pose%d" % i)
    if _E.get("POSE_TGT"):                                # #172 (C489): stand POSE_TGT D1 units from the current target, facing it
        import math as _m
        time.sleep(float(_E.get("TGT_WAIT", "3")))
        st = UM.status(s)
        tx, tz = st["tx"] * 1.32 + 157724, st["tz"] * 1.32 - 87108          # Chicago D2 -> D1 (snap-17 overlay pairs)
        x0, _y, z0, _h, _ = s.car(0)
        dx, dz = tx - x0, tz - z0
        L = max(1.0, _m.hypot(dx, dz)); dd = float(_E["POSE_TGT"])
        px, pz = tx - dx / L * dd, tz - dz / L * dd
        s.record("pose to target", detail="status %s -> target D1 (%d, %d), pose (%d, %d)" % ({k: st[k] for k in ("tgt", "tx", "tz", "msg")}, tx, tz, px, pz))
        for hd in (_m.atan2(dx, dz), _m.atan2(-dx, -dz)):
            s.pose(int(px), int(pz), hd)
            time.sleep(1.5)
            s.screenshot("tgt_%d" % int(_m.degrees(hd)))
    for k in range(int(_E.get("SHOTS", "0"))):           # #172 (C489 / C491): shots where the mission put the player
        s.screenshot("shot%02d" % k)
        s.record("markers shot%02d" % k, detail="flags %s" % ["%x" % s.word(0x800C7034 + 0x2C * e + 0xC) for e in range(6)])   # (C489: 0x80 = no shadow)
        time.sleep(float(_E.get("SHOTDT", "0.3")))
    if _E.get("DRIVE_S"):                                 # C424: full throttle, shots every SHOTDT s
        m = 0xFFFF & ~(1 << _session.BTN["cross"])
        t0 = time.time(); k = 0
        while time.time() - t0 < float(_E["DRIVE_S"]):
            s.d.cmd("set_input", buttons="0x%04X" % m)
            s.screenshot("drive%02d" % k); k += 1
            time.sleep(float(_E.get("SHOTDT", "0.3")))
        s.release()
        cap(s, "drive")
    if _E.get("FLASH") == "1":
        s.poke32(0x80097708, int(_E.get("FEL", "669")))
        s.poke32(0x8009770C, 0xFFFFFFFF)                  # (the cop code rewrites it at once: the flash timer itself below)
        s.poke32(0x80096D54, 48)                           # = what FUN_8005474C sets when ppk == -1 and felony > 658
        ft = []
        for k in range(int(_E.get("FLASHN", "8"))):
            ft.append(s.word(0x80096D54) & 0xFFFF)
            s.screenshot("flash%02d" % k)
            time.sleep(float(_E.get("FLASHDT", "0.12")))
        s.record("flashtimer per shot", detail=str(ft))
        s.check("C430: the lost-cops flash ran (flashtimer counted down from 48)", any(0 < v <= 48 for v in ft), str(ft))
    s.release()

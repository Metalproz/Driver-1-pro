"""C417 / C418 / C424 / C427 (Infrastructure #142, 14.11., user probe 50 / 52 Undercover reports): one Driver 2 mission from
the real menu (Undercover > Select Mission), optionally after a Driver 1 city first (PRE=miami: Take a Ride PRE, drive PRE_S s,
quit to the menu), then watched while the player drives (DRIVE=1 throttle, steering by a heading hold) for SECS s.
Every 0.5 s: all 22 AI records (state, cop slot, model, palette, position) -> samples.jsonl in the run dir; a shot every
SHOT s. Checks: no record with a cop slot (rec +5) drives a model other than the police model 1 unless it is a Driver 2
mission car target (C417: 'a bus chases the player'), no model change of a slotted record while it keeps its slot.
POSE=x,z,heading (D1) optional teleport after control (e.g. the user's spot). Package = probe env (PROBE) + run_env."""
import importlib.util, json, math, os, struct, time
from pathlib import Path

_E = os.environ
_E.setdefault("PROBE", "d2 cities 52")
_E.setdefault("MENU", "1")
_E.setdefault("MISSION", "5")
_sp = importlib.util.spec_from_file_location("u2_mission_c417", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
_sp2 = importlib.util.spec_from_file_location("city_switch_c417", Path(__file__).with_name("city_switch.py"))
CS = importlib.util.module_from_spec(_sp2); _sp2.loader.exec_module(CS)
from runner import session as _session

MISSION = int(_E["MISSION"])
SECS = float(_E.get("SECS", "60"))
SHOT = float(_E.get("SHOT", "6"))
PRE = _E.get("PRE", "")
PRE_S = float(_E.get("PRE_S", "20"))
DRIVE = _E.get("DRIVE", "1") == "1"
ENV = dict(_session.probe_env(), **UM.ENV)
ENV.pop("CHI_U2_TEST", None) if _E.get("U2TEST", "0") != "1" else None
for k, v in _E.items():
    if k.startswith("CHI_"):
        ENV[k] = v
SESSION = dict(day=_E.get("U2_DAY", "var_m52_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m52_chi_night.lev"), s4=True, env=ENV)

REC, CAR0, CARSZ, FC = 0x80098950, 0x8009B0A4, 0x18C, 0x800970D8


def s32(v):
    return v - (1 << 32) if v & 0x80000000 else v


def records(s):
    raw = s.ram(REC, 0x50 * 22)
    cars = s.ram(CAR0, CARSZ * 23)
    out = []
    for i in range(22):
        r = raw[0x50 * i:0x50 * i + 0x50]
        c = cars[CARSZ * (i + 1):CARSZ * (i + 2)]
        x, y, z = struct.unpack_from("<3i", c, 0x18)
        out.append(dict(i=i, id=r[0], st=r[1], slot=r[5], model=r[0x10], pal=r[0x11], cm=c[2], x=x, y=y, z=z))
    return out


def targets(s):
    """car ids of the running mission's car targets (status block +0xD0 = mission data; u2_mission.target)"""
    st = UM.status(s)
    ks = set()
    if not st:
        return ks
    for i in range(16):
        try:
            t = UM.target(s, st, i)
        except Exception:
            break
        if t and t[0] == 2 and t[6] >= 1:
            ks.add(t[6])
    return ks


def run(s):
    if PRE:
        s.menu("take_a_ride/" + PRE)
        s.wait_for(s.in_level, 120, "in level (%s)" % PRE)
        s.drive(PRE_S)
        s.screenshot("pre_%s" % PRE)
        CS.quit_to_menu(s)
        s.wait_for(s.in_frontend, 60, "back in the menu after %s" % PRE)
        time.sleep(2)
    st = UM.start(s)
    t0 = time.time()
    while time.time() - t0 < 90:                          # the intro: status +0xA8 = cutscene state
        stt = UM.status(s)
        if stt and (s.word(stt["base"] + 0xA8) & 0xFF) == 0 and stt["frame"] > 2:
            break
        time.sleep(0.25)
    s.record("control", detail="core frame %d fc %d" % (UM.status(s)["frame"], s.word(FC)))
    if _E.get("CAR_T"):                                   # on-foot start (M7): into car target CAR_T (CHI_U2_TEST door aid: U2TEST=1)
        k = UM.getin_target(s, int(_E["CAR_T"]))
        s.record("into car target %s" % _E["CAR_T"], detail="car %d" % k)
        time.sleep(1.0)
    poses = [p for p in _E.get("POSE", "").split(";") if p]
    for i, p in enumerate(poses):                         # D1 x, z, heading (rad, Session.pose); several: a shot after each
        x, z, h = (float(v) for v in p.split(","))
        s.pose(int(x), int(z), h)
        if len(poses) > 1:
            time.sleep(1.0); s.screenshot("pose%d" % i)
    if _E.get("GPUCAP") == "1":                           # C424 / C427: one frame's GP0 stream attributed to the drawing functions
        import subprocess, sys
        time.sleep(1.0)
        tool = r"D:/recomps/Apps/Driver-DriverRecompiled/psxrecomp/tools/gpu_frame_capture.py"
        r = subprocess.run([sys.executable, tool, "--port", _E.get("PORT", "4463"), "--tag", "cap", "--out", str(s.dir), "--summary",
                            "--top", "40"], capture_output=True, text=True, timeout=120, creationflags=0x08000000)
        (s.dir / "gpucap.txt").write_text(r.stdout + r.stderr)
        s.record("gpu frame capture", detail="rc %d, %d lines" % (r.returncode, len(r.stdout.splitlines())))
    samples, last, bad, swaps = [], {}, [], []
    tl = time.time(); nshot = 0; tnext = 0.0
    while time.time() - tl < SECS:
        el = time.time() - tl
        tg = targets(s)
        rs = records(s)
        st = UM.status(s) or {}
        p = s.car(0)
        row = dict(t=round(el, 1), fc=s.word(FC), core=st.get("frame", -1), state=st.get("state", -1), timer=st.get("timer", -1),
                   fel=s32(s.word(0x80097708)), p=(p[0], p[2]), tg=sorted(tg),
                   recs=[r for r in rs if r["st"]])
        samples.append(row)
        for r in rs:
            k = r["i"] + 1
            if r["st"] and r["slot"] and r["model"] != 1 and k not in tg:
                bad.append((row["t"], k, r["st"], r["slot"], r["model"]))
            o = last.get(k)
            if o and o["slot"] and r["slot"] == o["slot"] and r["model"] != o["model"] and r["st"]:
                swaps.append((row["t"], k, o["model"], r["model"], o["st"], r["st"]))
            last[k] = r
        if el >= tnext:
            s.screenshot("t%03d" % int(el)); tnext += SHOT
            cs_ = s.ram(CAR0, CARSZ * 23)
            pr = []
            for k in range(23):
                c = cs_[CARSZ * k:CARSZ * (k + 1)]
                x, y, z = struct.unpack_from("<3i", c, 0x18); qx, qy, qz = struct.unpack_from("<3i", c, 0xC8)
                st_ = rs[k - 1]["st"] if k else 9
                if st_ and (x | z):
                    pr.append((k, st_, c[2], x, z, qx - x, qz - z))
            s.record("probe at shot t%03d (car, st, model, x, z, probe-x, probe-z)" % int(el), detail=str(pr))
        if DRIVE:
            m = 0xFFFF & ~(1 << _session.BTN["cross"])
            s.d.cmd("set_input", buttons="0x%04X" % m)
        if st.get("state", 1) >= 4:
            break
        time.sleep(0.5)
    s.release()
    s.screenshot("end")
    (s.dir / "samples.jsonl").write_text("\n".join(json.dumps(r) for r in samples))
    s.record("final status", detail=str(UM.status(s)))
    s.record("non-police slotted cars (t, car, state, slot, model)", detail=str(bad[:20]))
    s.record("model changes under a cop slot (t, car, from, to, st0, st1)", detail=str(swaps[:20]))
    s.check("C417: every car with a cop slot that is not a mission target is the police model 1", not bad, "%d samples" % len(bad))
    s.check("C417: no slotted car changes its model", not swaps, str(swaps[:5]))

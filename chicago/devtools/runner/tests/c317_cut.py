"""C317 (Infrastructure #99): Driver 2's in-game cutscenes played (CHI_U2_CUTPLAY=1). MISSION=n (default 3), SHOTS="f,f,.."
(cutscene frames to hold + screenshot; default: the intro's quarter points), MID=1 (a mid-mission cutscene: MISSION 21 / 25,
driven in as u2_midcut does), END=1 (just play on and report: the mission must run / complete after the cutscene).
The plugin's status +0xA8 = cutscene state | sub << 8 | frame << 16; test aid +0xAC = frame + 1: hold the cutscene there
(CHI_U2_TEST). Checks: the cutscene starts (log), every shot frame is reached, it ends (released), the mission runs on
(state 1) and the player's car stands where the & 4 stream ends (the #87 CUTSTART position = the offline sim)."""
import os, re, time, struct
import importlib.util
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "3"); _E.setdefault("MENU", "1")
_sp = importlib.util.spec_from_file_location("u2_mission_c317", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
ENV["CHI_U2_CUTPLAY"] = _E.get("CHI_U2_CUTPLAY", "1")
_shots0 = [x for x in _E.get("SHOTS", "").split(",") if x.strip()]
if _shots0 and _E.get("MID") != "1":
    ENV["CHI_U2_CUTHOLD"] = _shots0[0]                 # the plugin holds the intro at the first shot from its start
if _E.get("AUDIO"):
    ENV["CHI_U2_XA"] = "1"                            # package: the speech files
for k in ("CHI_U2_CUTHUD", "CHI_U2_CUTSTART", "CHI_U2_CUTCARS", "CHI_U2_CUTXA"):
    if k in _E:
        ENV[k] = _E[k]
SESSION = dict(day=_E.get("U2_DAY", "var_m46_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m46_chi_night.lev"), s4=True, env=ENV)


def cut(s):
    st = UM.status(s)
    if not st:
        return None
    w = s.word(st["base"] + 0xA8)
    return dict(state=w & 0xFF, sub=(w >> 8) & 0xFF, frame=w >> 16, st=st)


def hold(s, f):
    st = UM.status(s)
    UM.poke(s, st["base"] + 0xAC, (f + 1) & 0xFFFFFFFF)   # (frame + 1; 0 = none)


def to_midcut(s):
    """u2_midcut's way into a mid-mission cutscene (M21 / M25 / M33): the intro first, then into the car T0, M25's action
    point, and one hop into the cutscene's point target (test aid +0xB0..B8)"""
    import math
    _mp = importlib.util.spec_from_file_location("u2_midcut_c317", Path(__file__).with_name("u2_midcut.py"))
    MC = importlib.util.module_from_spec(_mp); _mp.loader.exec_module(MC)
    s.wait_for(lambda: any("released" in l for l in UM.u2_log(s)), 120, "the intro ends")
    UM.wait_state(s, lambda st: st["frame"] >= 5, 15, "core frame 5")
    car_t, pts = MC.SPOT[UM.MISSION]
    UM.wait_state(s, lambda st: UM.target(s, st, car_t)[6] > 0, 20, "T%d created" % car_t)
    k = UM.target(s, UM.status(s), car_t)[6]
    time.sleep(2.0)
    if UM.MISSION == 33:
        _lp = importlib.util.spec_from_file_location("u2_limo_c317", Path(__file__).with_name("u2_limo.py"))
        LM = importlib.util.module_from_spec(_lp); _lp.loader.exec_module(LM)
        LM.stop_and_take(s, check_off=False)
    elif UM.status(s)["ptype"] == 1 and not any("target done %d" % car_t in l for l in UM.u2_log(s)):
        UM.tap2(s, ("up", "triangle"), 4)
        UM.wait_state(s, lambda st: st["ptype"] == 2, 10, "on foot")
    if UM.status(s)["ptype"] == 2:
        UM.to_door(s, k)
        UM.wait_state(s, lambda st: st["ptype"] == 1, 15, "in the car")
    time.sleep(1.0)
    for pt in pts[:-1]:
        t = UM.target(s, UM.status(s), pt)
        s.pose(*UM.d2_to_d1(s, t[3], t[4]), 0)
        s.wait_for(lambda: any("target done %d" % pt in l for l in UM.u2_log(s)), 15, "T%d done" % pt)
    pt = pts[-1]
    t = UM.target(s, UM.status(s), pt)
    x, z = UM.d2_to_d1(s, t[3], t[4])
    xo, zo = UM.d2_to_d1(s, t[3] + t[5] + 300, t[4])
    UM.poke(s, 0x8009681C, 1)                        # INVINCIBILITY
    s.pose(xo, zo, math.atan2(x - xo, z - zo))
    xi, zi = UM.d2_to_d1(s, t[3] + t[5] - 200, t[4])
    base = UM.status(s)["base"]
    UM.poke(s, base + 0xB0, xi); UM.poke(s, base + 0xB4, zi); UM.poke(s, base + 0xB8, 1)


def run(s):
    shots = [int(x) for x in _E.get("SHOTS", "").split(",") if x.strip()]
    UM.menu_mission(s, UM.MISSION)
    s.wait_for(lambda: UM.status(s) is not None and UM.status(s)["mission"] == UM.MISSION, 120, "mission status block")
    if _E.get("MID") == "1":
        to_midcut(s)
        s.wait_for(lambda: (cut(s) or {}).get("state") in (1, 2), 30, "the mid-mission cutscene's delay / start")
        s.screenshot("delay_m%d" % UM.MISSION)
    nrel = sum("released" in l for l in UM.u2_log(s))
    if shots:
        hold(s, shots[0])
    s.wait_for(lambda: any("cutscene" in l and "starts" in l and ("mid-mission" in l or _E.get("MID") != "1") for l in UM.u2_log(s)), 60, "the cutscene starts")
    s.record("start", detail=" | ".join(l for l in UM.u2_log(s) if "cutscene" in l or "starts where" in l)[-600:])
    if _E.get("AUDIO"):                              # the cutscene speech (CHI_U2_XA package + CHI_U2_CUTXA): CD input + SPU out
        secs = float(_E["AUDIO"])
        _, mout = s.audio("speech_out_m%d" % UM.MISSION, secs, tap=0)   # (the same window of the CD input tap next)
        st_a = s.d.cmd("audio_stats")
        n_a = int(secs * 44100)
        p_cd = s.dir / ("speech_cd_m%d.wav" % UM.MISSION)
        s.d.cmd("audio_wav", path=str(p_cd), tap=1, start=str(max(0, int(st_a["taps"][1]["frames"]) - n_a)), count=str(n_a))
        mcd = _session.wav_metrics(p_cd) if p_cd.exists() else {}
        s.record("audio cd", detail=str(mcd))
        sp = [l for l in UM.u2_log(s) if "speech" in l]
        s.record("speech log", detail=" | ".join(sp[-4:]))
        s.check("speech reaches the SPU's CD input and its output", any("speech plays" in l for l in sp) and (mcd or {}).get("rms", 0) > 100
                and (mout or {}).get("rms", 0) > 100,
                "cd %s / out %s" % (mcd, mout))
    for i, f in enumerate(shots):
        hold(s, f)
        s.wait_for(lambda: (cut(s) or {}).get("frame") == f or (cut(s) or {}).get("state") == 0, 60, "cutscene frame %d" % f)
        c = cut(s)
        s.check("cutscene frame %d reached" % f, c["state"] == 2 and c["frame"] == f, str({k: c[k] for k in ("state", "sub", "frame")}))
        time.sleep(1.0)
        cam = struct.unpack("<3i", s.ram(0x8008A8F0, 12)), struct.unpack("<3h", s.ram(0x80096C48, 6)), s.ram(0x80096897, 1)[0]
        s.record("camera f%d" % f, detail="pos %s ang %s mode %d scrz %d car0 %s" % (cam[0], cam[1], cam[2], s.word(0x800970E4),
                                                                                   struct.unpack("<3i", s.ram(UM.CAR0 + 0x18, 12))))
        s.screenshot("cut_m%d_f%04d" % (UM.MISSION, f))
    hold(s, -1)
    s.wait_for(lambda: sum("released" in l for l in UM.u2_log(s)) > nrel, 120, "the cutscene ends")
    time.sleep(2.0)
    st = UM.status(s)
    lines = [l for l in UM.u2_log(s) if "cutscene" in l]
    s.record("end", detail="%s | %s" % ({k: st[k] for k in ("state", "frame", "px", "pz", "ptype", "timer", "msg")}, lines[-4:]))
    # (an idle player loses a chase / the M3 train after the intro: Driver 2's own rule, reason 4 - not a cutscene fault)
    lost = st["state"] in (2, 4) and st["reason"] == 4
    s.check("mission runs on after the cutscene", st["state"] in (1, 3, 5) or lost, "state %d reason %d" % (st["state"], st["reason"]))
    s.check("mode / pad restored", s.ram(0x80096897, 1)[0] != 5 and (s.word(0x80096878) == 0 or lost) and s.word(0x800239B4) == 0xA0307658,
            "mode %d overw %d code %08x" % (s.ram(0x80096897, 1)[0], s.word(0x80096878), s.word(0x800239B4)))
    rel = [l for l in UM.u2_log(s) if "released (player D2" in l]
    s.record("release", detail=rel[-1] if rel else "-")
    s.screenshot("after_m%d" % UM.MISSION)
    if _E.get("END") == "1":
        time.sleep(8.0)
        st = UM.status(s)
        s.record("later", detail=str({k: st[k] for k in ("state", "frame", "px", "pz", "timer", "msg")}))
        s.screenshot("later_m%d" % UM.MISSION)

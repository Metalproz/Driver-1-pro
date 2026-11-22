"""C383 / C385 / C388 (Infrastructure #126, 12.11., user batch 12.11. probe 48 missions 3 / 5): one Driver 2 mission played
from the real menu (Undercover > Select Mission, probe package PROBE default 'd2 cities 49' + its run_env), then sampled.

MISSION=n (default 3). MODE:
  observe  (default) after the intro: every 0.5 s for SECS (8) the game frame rate, Driver 1's target-marker entries
           (0x800C7034: flags, vector x / y / z), copmusic / song position / felony / player_position_known, the AI records
           near the player (state, cop slot, model) and the SPU voices of the El rumble channel + the sirens (5 / 6);
           screenshots at the start / middle / end, WAV (tap 0) of WAV secs (default 4, 0 = none).
  music    C385: the mission's music state at control, then Tanner gets out (CHI_C204 exit aid: the door press) and stays out
           OUT s (default 6): the song position must stay where the mission put it (chase cue) unless the cops are lost
           (Driver 2: only cop_ai.c ControlCopDetection's FunkUpDaBGMTunez(0) after a pursuit ends it).
Checks per MODE (M3: El rumble voice keyed while a carriage is near, arrow entry y set (not MapHeight) for the train
target, D2's sawtooth phase; M5: the 2 cop targets turn into pursuers (record state 4 + cop slot) within WAKE s (default
6) of control, sirens (voices 5 / 6) keyed, copmusic 1 at the chase cue)."""
import importlib.util, os, struct, time
from pathlib import Path

_E = os.environ
_E.setdefault("PROBE", "d2 cities 49")
_E.setdefault("MENU", "1")
_E.setdefault("MISSION", "3")
_sp = importlib.util.spec_from_file_location("u2_mission_c383", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session

MISSION = int(_E["MISSION"])
MODE = _E.get("MODE", "observe")
SECS = float(_E.get("SECS", "8"))
WAVS = float(_E.get("WAV", "4"))
ENV = dict(_session.probe_env(), **UM.ENV)
for k, v in _E.items():
    if k.startswith("CHI_"):
        ENV[k] = v
SESSION = dict(day=_E.get("U2_DAY", "var_m49_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m49_chi_night.lev"), s4=True, env=ENV)
if MODE == "ride":                                     # free roam (Take a Ride Chicago), level START at START=x,z (D2)
    ENV.pop("CHI_U2_TEST", None)
    if _E.get("START"):
        SESSION["start"] = tuple(int(v) for v in _E["START"].split(","))

FC, TGT, COPMUSIC, SONG, FELONY, PPK, OOS = 0x800970D8, 0x800C7034, 0x80096C70, 0x80097298, 0x80097708, 0x8009770C, 0x80097744
REC, CAR0, CARSZ = 0x80098950, 0x8009B0A4, 0x18C
CH = 0x800BD498


def s32(v):
    return v - (1 << 32) if v & 0x80000000 else v


def song_pos(s):
    sid = s.word(0x80096C88)
    song = s.word(0x800C7888 + 4 * sid) if sid < 32 else 0
    song = song | 0x80000000 if 0 < song < 0x200000 else song
    tab = s.word(0x8004CF84) & 0xFFFF, s.word(0x8004CF88) & 0xFFFF
    base = ((tab[0] << 16) + (tab[1] - 0x10000 if tab[1] & 0x8000 else tab[1])) & 0xFFFFFFFF
    idx = s.word(SONG)
    cue = s.word(base + 4 * idx) & 0xFFFF if idx < 64 else -1
    pos = s.word(song + 0x1C) & 0xFFFF if song >> 24 == 0x80 else -1
    return dict(pos=pos, cue=cue, copmusic=s.word(COPMUSIC), song=idx)


def markers(s):
    out = []
    for k in range(6):
        e = TGT + 0x2C * k
        fl, vp = s.word(e + 0xC), s.word(e + 0x10)
        if not fl or not vp:
            continue
        if vp < 0x200000:
            vp |= 0x80000000
        x, y, z = (s32(s.word(vp + o)) for o in (0, 4, 8))
        out.append(dict(k=k, fl=fl, x=x, y=y, z=z, oy=s32(s.word(e + 0x24))))
    return out


def recs(s, near=20000):
    px, pz = s32(s.word(CAR0 + 0x18)), s32(s.word(CAR0 + 0x20))
    raw = s.ram(REC, 0x50 * 22)
    out = []
    for i in range(22):
        st = raw[0x50 * i + 1]
        if not st:
            continue
        car = CAR0 + CARSZ * (i + 1)
        x, z = s32(s.word(car + 0x18)), s32(s.word(car + 0x20))
        d = int(((x - px) ** 2 + (z - pz) ** 2) ** 0.5)
        if d <= near:
            out.append(dict(i=i, st=st, slot=raw[0x50 * i + 5], model=raw[0x50 * i + 0x10], d=d))
    return out


def voices(s, want=(5, 6)):
    r = s.d.cmd("spu_voices")
    return {v["v"]: (int(v["pitch"], 16), max(abs(int(v.get("vol_cur_l", 0))), abs(int(v.get("vol_cur_r", 0)))),
                     v.get("addr", v.get("start", "")))
            for v in r.get("voices", []) if v.get("active") and v["v"] in want}


def logl(s, key):
    """plugin log lines containing key (dev mode: dev/logs/*.log, else run.log)"""
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return [l.strip() for l in open(src, encoding="latin1") if key in l]
    except OSError:
        return []


def el_channel(s):
    """C383: the El rumble channel the plugin locked (its last 'El rumble on' line) and that voice's SPU state"""
    on = [l for l in logl(s, "C383 f") if " El rumble on: " in l or " El rumble off " in l]
    last = on[-1] if on else ""
    if " El rumble on: channel " not in last:
        return None
    v = int(last.split(" voice ")[1].split(",")[0])
    r = s.d.cmd("spu_voices")
    for x in r.get("voices", []):
        if x["v"] == v:
            return dict(v=v, active=bool(x.get("active")), pitch=int(x["pitch"], 16),
                        vol=max(abs(int(x.get("vol_cur_l", 0))), abs(int(x.get("vol_cur_r", 0)))))
    return dict(v=v, active=False)


def wait_control(s):
    st = UM.start(s)
    t0 = time.time()
    while time.time() - t0 < 60:                       # the intro (CHI_U2_CUTPLAY): status +0xA8 = cutscene state
        stt = UM.status(s)
        if stt and (s.word(stt["base"] + 0xA8) & 0xFF) == 0 and stt["frame"] > 2:
            break
        time.sleep(0.25)
    s.record("control", detail="core frame %d fc %d" % (UM.status(s)["frame"], s.word(FC)))
    return st


def observe(s):
    f0, t0 = s.word(FC), time.time()
    s.screenshot("start")
    if WAVS > 0:                                       # the first WAV s after control (the mission may be lost later)
        s.record("voices at control", detail=str(el_channel(s)))
        s.audio("mission_%d" % MISSION, secs=WAVS, tap=0)
    for k in range(int(_E.get("BURST", "0"))):         # consecutive shots (the arrow's motion)
        s.record("burst fc", detail="%d %s" % (s.word(FC), markers(s)))
        s.screenshot("burst_%02d" % k)
    rows, keyed, rumble = [], 0, 0
    n = int(SECS / 0.5)
    for i in range(n):
        st = UM.status(s)
        row = dict(t=round(time.time() - t0, 2), fc=s.word(FC), core=st["frame"] if st else -1, mk=markers(s), mus=song_pos(s),
                   fel=s32(s.word(FELONY)), ppk=s32(s.word(PPK)), recs=recs(s), sir=voices(s), el=el_channel(s))
        rows.append(row)
        if any(v[1] > 0 for v in row["sir"].values()):
            keyed += 1
        if row["el"] and row["el"].get("active"):
            rumble += 1
        s.record("sample", detail=str(row))
        if i == n // 2:
            s.screenshot("middle")
        time.sleep(0.5)
    fps = (s.word(FC) - f0) / max(0.01, time.time() - t0)
    s.record("game frames per second", detail="%.1f" % fps)
    if _E.get("PAUSE") == "1":                         # the El voice while the game is paused (Driver 1's pause menu)
        s.press("start", gap=1.0); time.sleep(1.0)
        s.record("paused", detail=str(el_channel(s)))
        s.audio("paused_%d" % MISSION, secs=2.0, tap=0)
        s.press("start", gap=1.0)
    s.screenshot("end")
    return rows, keyed, rumble, fps


def ride(s):
    s.menu("take_a_ride/" + _E.get("CITY", "chicago"))
    s.wait_for(s.in_level, 120, "in level")
    time.sleep(2)
    s.hold("circle", "square")
    seen, t0 = [], time.time()
    while time.time() - t0 < SECS:
        e = el_channel(s)
        seen.append(e)
        s.record("voices", detail="el %s, others %s" % (e, voices(s, want=tuple(range(16)))))
        time.sleep(0.5)
    s.screenshot("ride")
    if WAVS > 0:
        s.audio("ride", secs=WAVS, tap=0)
    s.release()
    lines = logl(s, "C383 ")
    s.record("C383 log", detail=" | ".join(l.split("driver.chicago: ")[-1] for l in lines[:6]))
    on = sum(1 for e in seen if e and e.get("active"))
    if _E.get("EXPECT", "on") == "on":
        s.check("C383: El rumble plays in free roam near the El (Driver 2: es_mobile in every Chicago game)", on > 0, "%d of %d" % (on, len(seen)))
    else:
        s.check("C383: no El rumble here", on == 0 and not any(" El rumble on" in l for l in lines), "%d samples, %d lines" % (on, len(lines)))


def intro(s):
    """C388: M5's intro (CHI_U2_CUTPLAY): DoCutsceneSound's forced sirens on the two cop streams after frames 140 / 150"""
    UM.menu_mission(s, MISSION)
    t0, seen, shot = time.time(), [], 0
    while time.time() - t0 < 60:
        st = UM.status(s)
        if not st:
            time.sleep(0.05); continue
        w = s.word(st["base"] + 0xA8); state, fr = w & 0xFF, w >> 16
        if state == 2:
            sir = voices(s)
            seen.append((fr, {k: v[1] for k, v in sir.items()}))
            if fr > 160 and shot < 2:
                s.screenshot("intro_sirens_%d" % shot); shot += 1
        elif seen:
            break
        time.sleep(0.1)
    s.record("intro siren voices (frame, {voice: vol})", detail=str(seen[::3]))
    lines = logl(s, "C388 U2 cut frame") + logl(s, "C490 U2 cut frame")   # C490 (#176): the C422-proof variant logs its own lines
    s.record("C388 cut log", detail=" | ".join(l.split("driver.chicago: ")[-1] for l in lines[:4]))
    s.check("C388: the intro's two cop streams get their sirens (D2 frames 140 / 150)", len(lines) >= 2, "%d lines" % len(lines))
    s.check("C388: siren voices audible after frame 150", any(f > 150 and any(v > 0 for v in d.values()) for f, d in seen),
            str([x for x in seen if x[0] > 150][:3]))


# C388 smoke (#126, 13.11.): every ISCOP car target (MISSIONS.BLK, D2 x / z; M33 left out: C394)
COPS = {7: [(-269356, 193574)], 11: [(35135, -29517)], 21: [(-53814, 263822), (-68385, 248698)],
        24: [(-21860, 259343), (-20607, 259302)], 25: [(155048, 38964), (154839, 38474), (153485, 37797)],
        26: [(137679, 2310)], 30: [(167307, 724222), (157019, 726955)], 5: [(-217279, -350007), (-216176, -350502)]}


def copwake(s):
    """C388 smoke: after control the player is posed ~2500 (D2) beside each cop target (U2-B pose +0xB8 = 2), then the felony
    is set to 2000 (as M5's script does): the target must be made a cop with a slot ('cop slot') while it is a live target and
    woken by PassiveCopTasks' rule ('woken') once a cop sees him; the mission keeps running (or ends by its own rules)."""
    log0 = 0                                           # (a session = one mission: every line counts, also before control)
    for i, (x, z) in enumerate(COPS.get(MISSION, [])):
        st = UM.status(s)
        if not st or st["state"] != 1:
            break
        b = st["base"]; x1, z1 = UM.d2_to_d1(s, x + 2500, z)
        for o, v in ((0xB0, x1), (0xB4, z1), (0xBC, 3072)):
            UM.poke(s, b + o, v & 0xFFFFFFFF)
        UM.poke(s, b + 0xB8, 2)
        s.wait_for(lambda: s.word(b + 0xB8) == 0, 5, "posed beside cop target %d" % i, fail=False)
        time.sleep(2.5)
        UM.poke(s, FELONY, 2000)
        time.sleep(4.0)
        s.record("target %d" % i, detail="recs %s felony %d ppk %d state %s" % (recs(s, 8000), s32(s.word(FELONY)), s32(s.word(PPK)),
                                                                              (UM.status(s) or {}).get("state")))
        s.screenshot("cop_target_%d" % i)
    lines = logl(s, "C388 U2 f")[log0:]
    s.record("C388 log", detail=" | ".join(l.split("driver.chicago: ")[-1] for l in lines[:10]))
    made = sum(" cop slot " in l and "parked until" in l for l in lines)
    woke = sum(" woken" in l for l in lines)
    st = UM.status(s) or {}
    s.check("C388 M%d: cop targets made as cops (slot)" % MISSION, made >= 1, "%d made, %d woken" % (made, woke))
    s.check("C388 M%d: woken by the felony + sight rule" % MISSION, woke >= 1, "%d woken" % woke)
    s.check("C388 M%d: game alive, mission state %s" % (MISSION, st.get("state")), st.get("state") is not None, str(st.get("msg")))


def run(s):
    if MODE == "ride":
        return ride(s)
    if MODE == "intro":
        return intro(s)
    wait_control(s)
    if MODE == "lift":                                 # C395: Havana M15 / M16, D2's es_mobile at the LIFT (CHI_C395_LIFT)
        st = UM.status(s); b = st["base"]; x1, z1 = UM.d2_to_d1(s, -455167 + 3000, -125439)
        for o, v in ((0xB0, x1), (0xB4, z1), (0xBC, 3072)):
            UM.poke(s, b + o, v & 0xFFFFFFFF)
        UM.poke(s, b + 0xB8, 2)
        s.wait_for(lambda: s.word(b + 0xB8) == 0, 5, "posed 3000 beside the lift", fail=False)
        time.sleep(3.0)
        e = el_channel(s); lines = logl(s, "C383 ")
        s.record("lift", detail="%s | %s" % (e, " | ".join(l.split("driver.chicago: ")[-1] for l in lines[-4:])))
        s.check("C395: the ferry sample plays at the Havana lift (D2 DrawEvents)", bool(e and e.get("active")) and any("sample 2" in l for l in lines), str(e))
        return
    if MODE == "copwake":
        return copwake(s)
    if MODE == "observe":
        rows, keyed, rumble, fps = observe(s)
        if MISSION == 3:
            s.check("C383: El rumble channel held while the train is near", rumble > 0, "%d of %d samples" % (rumble, len(rows)))
        if MISSION == 5:
            woke = [r for r in rows if any(x["st"] == 4 and x["slot"] for x in r["recs"])]
            s.check("C388: a pursuing cop near the player", bool(woke), "%d of %d samples" % (len(woke), len(rows)))
            s.check("C388: sirens keyed (voices 5 / 6)", keyed > 0, "%d of %d samples" % (keyed, len(rows)))
            s.check("C388: chase music (copmusic 1)", any(r["mus"]["copmusic"] == 1 for r in rows), str(rows[-1]["mus"]))
            woke = logl(s, "C388 U2 f")
            s.record("C388 log", detail=" | ".join(l.split("driver.chicago: ")[-1] for l in woke[:8]))
            s.check("C388: the mission's cop targets woken by Driver 2's rule", sum(" woken" in l for l in woke) >= 2, "%d lines" % len(woke))
    elif MODE == "arrow":                              # C383: the train target's arrows (CHI_C240_FREEZE holds the train near)
        s.hold("circle", "square")                     # handbrake + brake: the car stays where the intro left it
        time.sleep(1.0)
        for k in range(int(_E.get("SHOTS", "10"))):
            px, pz = s32(s.word(CAR0 + 0x18)), s32(s.word(CAR0 + 0x20))
            cam = [s32(s.word(0x800BDCD8 + o)) for o in (0, 4, 8)]
            s.record("arrow", detail="fc %d player %d %d cam %s %s" % (s.word(FC), px, pz, cam, markers(s)))
            s.screenshot("arrow_%02d" % k)
            time.sleep(0.05)
        s.release()
    elif MODE == "music":
        out_s = float(_E.get("OUT", "6"))
        m0 = song_pos(s)
        s.record("music at control", detail=str(m0))
        s.hold("circle", "square"); time.sleep(2.5); s.release()   # stop (handbrake + brake): Tanner gets out of a standing car
        m1 = song_pos(s)
        s.record("music before getting out", detail=str(m1))
        for _ in range(3):
            UM.tap2(s, ["up", "triangle"], 3)          # Tanner gets out (Driver 1 Pro: up + triangle)
            time.sleep(1.0)
            if UM.status(s)["ptype"] != 1:
                break
        s.record("player type after the exit", detail=str(UM.status(s)["ptype"]))
        t0 = time.time(); seen = []
        while time.time() - t0 < out_s:
            m = song_pos(s); m["foot"] = s.word(0x800939FC) and UM.status(s)["ptype"]; m["ppk"] = s32(s.word(PPK)); m["oos"] = s32(s.word(OOS))
            seen.append(m); time.sleep(0.5)
        s.record("music on foot", detail=str(seen))
        ex = logl(s, "got out"); rs = [l for l in logl(s, "C319 f") if " pursuit: " in l or " cops lost" in l]
        s.record("exit / music log", detail=" | ".join(l.split(": ", 1)[-1] for l in (ex + rs)[-8:]))
        if ex:
            s.check("C385: the exit keeps the music state (no C246 reset, no chase restart at the cue)",
                    "C385" in ex[-1] and len(rs) <= 1, "exit %r, C319 pursuit / lost lines %d" % (ex[-1][-90:], len(rs)))
        s.screenshot("on_foot")
        chase0 = m1["copmusic"] == 1
        if chase0:
            ok = all(m["copmusic"] == 1 and m["pos"] >= m1["cue"] for m in seen)   # (none pursued: no cops-lost reset)
            s.check("C385: the chase music stays after getting out (Driver 2: no exit rule)", ok, "first %s last %s" % (seen[0], seen[-1]))
        else:
            s.record("no chase music at control", detail=str(m1))
        if WAVS > 0:
            s.audio("on_foot_%d" % MISSION, secs=WAVS, tap=0)

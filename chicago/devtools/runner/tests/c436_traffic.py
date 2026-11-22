"""C436 (Infrastructure #142, 14.11., user probe 52: 'M2 and similar missions: ~10 cars in a 2-minute drive'): traffic density
of a Driver 2 mission (MISSION=n from the real menu; MISSION=0 = Take a Ride CITY free ride as the reference) while the player
drives (throttle, heading hold) for SECS s. Every 0.5 s all 22 AI records: live civilians near the player (state != 0, no cop
slot, not a mission car target, within NEAR D1 units), spawns (a record that was free / another model / jumped > 8000 since the
last sample), concurrent counts. Result: spawns per minute, concurrent mean / min / max, cars ever within NEAR (distinct
occupants), the plugin's C353 / C129 log counts (ping-outs, path-guard outs / holds). Package = probe env (PROBE) + run_env."""
import importlib.util, json, math, os, struct, time
from pathlib import Path

_E = os.environ
_E.setdefault("PROBE", "d2 cities 52")
_E.setdefault("MENU", "1")
_E.setdefault("MISSION", "2")
_sp = importlib.util.spec_from_file_location("u2_mission_c436", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session

MISSION = int(_E["MISSION"])
SECS = float(_E.get("SECS", "120"))
NEAR = int(_E.get("NEAR", "20000"))
CITY = _E.get("CITY", "chicago")
WAITCHASE = _E.get("WAITCHASE", "0") == "1"   # #146: sample only while the chase stream runs (status +0xD4 cs_state 1)
SHOTDT = float(_E.get("SHOTDT", "0"))         # #146: > 0 = a screenshot every SHOTDT s while sampling (pop-in sweep)
DRIVE = _E.get("DRIVE", "1") == "1"           # #146: DRIVE=0 = no pad input (the follow aid moves the player: frame-exact runs)
ENV = dict(_session.probe_env(), **UM.ENV)
ENV.pop("CHI_U2_TEST", None)
for k, v in _E.items():
    if k.startswith("CHI_"):
        ENV[k] = v
SESSION = dict(day=_E.get("U2_DAY", "var_m52_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m52_chi_night.lev"), s4=True, env=ENV)
REC, CAR0, CARSZ, FC = 0x80098950, 0x8009B0A4, 0x18C, 0x800970D8


def logc(s, key):
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return sum(1 for l in open(src, encoding="latin1") if key in l)
    except OSError:
        return -1


def run(s):
    if MISSION and (_E.get("GETIN_T") or _E.get("CHEATS")):  # #146: on-foot starts (M6: T3 = Tanner's car: finish.py's fast door
                                                             # aid) / CHEATS=A,B (finish.py select_cheats, e.g. INVINCIBILITY)
        import sys as _sys, types as _types
        _sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "u2"))
        import finish as F
        F.bind(UM)
        ti = int(_E.get("GETIN_T", "-1"))
        if _E.get("CHEATS"):
            F.select_cheats(s, _E["CHEATS"].split(","))
        def early(st):
            if ti < 0:
                return
            s.wait_for(lambda: UM.target(s, UM.status(s), ti)[6] > 0 or UM.status(s)["state"] != 1, 60, "T%d's car set" % ti,
                       poll=0.03, fail=False)
            k = UM.target(s, UM.status(s), ti)[6]
            s.record("into T%d car %d" % (ti, k), detail=str(k > 0 and F.getin(s, k)))
        F.start(s, MISSION, early=early)
    elif MISSION:
        UM.start(s)
        t0 = time.time()
        while time.time() - t0 < 90:
            st = UM.status(s)
            if st and (s.word(st["base"] + 0xA8) & 0xFF) == 0 and st["frame"] > 2:
                break
            time.sleep(0.25)
    else:
        s.menu("take_a_ride/" + CITY)
        s.wait_for(s.in_level, 120, "in level")
        time.sleep(2)
    if MISSION and WAITCHASE:
        t1 = time.time()
        while time.time() - t1 < 120:
            st = UM.status(s)
            if st and (s.word(st["base"] + 0xD4) & 0xFF) == 1:
                break
            if st and st.get("state", 1) >= 4:
                break
            time.sleep(0.2)
        st = UM.status(s)
        s.record("chase stream", detail="cs %s core frame %s" % (hex(s.word(st["base"] + 0xD4)) if st else None, st and st["frame"]))
    last, spawns, conc, seen, rows = {}, 0, [], set(), []
    t0 = time.time(); fc0 = s.word(FC)
    while time.time() - t0 < SECS:
        st = UM.status(s) if MISSION else None
        tg = set()
        if st:
            for i in range(16):
                t = UM.target(s, st, i)
                if t[0] == 2 and t[6] >= 1:
                    tg.add(t[6])
        raw = s.ram(REC, 0x50 * 22); cars = s.ram(CAR0, CARSZ * 23)
        px, pz = struct.unpack_from("<i", cars, 0x18)[0], struct.unpack_from("<i", cars, 0x20)[0]
        n = 0
        for i in range(22):
            r = raw[0x50 * i:0x50 * i + 0x50]; k = i + 1
            x, z = struct.unpack_from("<i", cars, CARSZ * k + 0x18)[0], struct.unpack_from("<i", cars, CARSZ * k + 0x20)[0]
            live = r[1] != 0 and r[5] == 0 and k not in tg
            o = last.get(k)
            if live and (o is None or not o[0] or o[1] != r[0x10] or abs(o[2] - x) + abs(o[3] - z) > 8000):
                spawns += 1
            last[k] = (live, r[0x10], x, z)
            if live and math.hypot(x - px, z - pz) <= NEAR:
                n += 1
        conc.append(n)
        rows.append(dict(t=round(time.time() - t0, 1), n=n, sp=spawns, st=(st or {}).get("state", -1)))
        if DRIVE:
            s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << _session.BTN["cross"])))
        if st and (st.get("state", 1) >= 4 or (WAITCHASE and st.get("state", 1) != 1)):   # #146: a failed / ending mission
            if WAITCHASE:
                conc.pop(); rows.pop()
            break
        if MISSION and WAITCHASE and st and ((s.word(st["base"] + 0xD4) & 0xFF) != 1 or (s.word(st["base"] + 0xA8) & 0xFF) != 0):
            conc.pop(); rows.pop()                            # the chase is over / a mid or end cutscene plays: stop sampling
            break
        if SHOTDT > 0:                                       # #146 pop-in sweep: a frame series (shot name = game frame)
            tn = time.time()
            while time.time() - tn < 0.5:
                s.screenshot("f%06d" % s.word(FC)); time.sleep(SHOTDT)
        else:
            if int(time.time() - t0) % 20 == 0 and len(rows) % 40 == 1:
                s.screenshot("t%03d" % int(time.time() - t0))
            time.sleep(0.5)
    s.release()
    el = max(1.0, time.time() - t0)
    (s.dir / "traffic.json").write_text(json.dumps(rows))
    res = dict(secs=round(el), game_frames=s.word(FC) - fc0, spawns=spawns, per_min=round(spawns * 60 / el, 1),
               conc_mean=round(sum(conc) / max(1, len(conc)), 2), conc_min=min(conc or [0]), conc_max=max(conc or [0]),
               c353_out=logc(s, "pinged out (chase path"), c353_hold=logc(s, " holds (chase path"),
               c353_refused=logc(s, "refused: the chase path"), c353_start=logc(s, "stored pings"), c129_pingout=logc(s, "C129 ping-out"), c353_contact=logc(s, "touched the chase car"),
               c436_extra=logc(s, "C436 extra PingIn"), c436_repl=logc(s, "C436 refused chase ping replaced"))
    try:                                                     # #146: the extra pings (frame, D2 position) for run-to-run compares
        import glob as _g
        logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
        src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
        ex = [l.split("driver.chicago: ")[-1].strip() for l in open(src, encoding="latin1") if "C436 " in l or "C437" in l]
        (s.dir / "c436_pings.txt").write_text(chr(10).join(ex))
        pop = [l for l in ex if "C436 POP" in l]
        bad = [l for l in pop if " extra 1 " in l and l.endswith("inview 1")]
        if pop:
            s.record("pop-in", detail="%d cars appeared during the chase, %d C436 extras, %d of them in view within 20000: %s" % (
                len(pop), sum(" extra 1 " in l for l in pop), len(bad), bad[:5]))
            s.check("C436: no extra car appears inside the camera view within 20000", not bad, str(bad[:5]))
    except OSError:
        pass
    s.record("traffic", detail=json.dumps(res))
    (s.dir / "c436.json").write_text(json.dumps(res))
    s.check("traffic measured", len(conc) > 10, str(res))

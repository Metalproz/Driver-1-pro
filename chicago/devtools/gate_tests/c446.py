"""#403 C446: several Driver 2 chase variants in ONE launch. MISSION, RUNS="sub:follow:mode[,..]" (mode 1 follow, 2 ram; follow = D2 units).
A savestate is taken while the intro runs (before TriggerChase); per run it is loaded, gRandomChase (U2State.c437_chase) is set to the
sub, the follow aid armed, turbo until the stream ends (or the mission / a cap). CHEATS = INVINCIBILITY + FREEZE TIMER (whole stream
measured). Marker lines are not possible in game.log: the summary script splits at 'route built'. SHOTS="sub:frame,.." = screenshots."""
import importlib.util, os, struct, sys, time
from pathlib import Path
_E = os.environ
_E.setdefault("MISSION", "38"); _E.setdefault("MENU", "1")
_T = Path(r"D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago/devtools/runner/tests")
_sp = importlib.util.spec_from_file_location("u2_mission_c446", _T / "u2_mission.py")
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
ENV = dict(UM.ENV); ENV["CHI_U2_CUTPLAY"] = "1"; ENV["CHI_C386_LOG"] = _E.get("CHI_C386_LOG", "1"); ENV["CHI_C443_LOG"] = _E.get("CHI_C443_LOG", "1")
ENV["CHI_U2_BRIDGES"] = "1"
SESSION = dict(day=_E.get("DAY"), night=_E.get("NIGHTLEV"), s4=True, env=ENV)
CAR0, CARSZ, REC = 0x8009B0A4, 0x18C, 0x80098950
CS_STATE, CS_SLOT, CS_LEN, CHASE = 7612, 7620, 7624, 10428
SLOT = 6
RUNS = [tuple(int(v) for v in r.split(":")) for r in _E["RUNS"].split(",")]
SHOTS = [tuple(int(v) for v in r.split(":")) for r in _E.get("SHOTS", "").split(",") if r]
TURBO = _E.get("TURBO", "1") == "1"
def i32(b): return struct.unpack("<i", b[:4])[0]
def fc(s):
    return s.word(0x800970D8)
def into_car(s, st):
    slot = i32(s.ram(st["base"] + 256 + CS_SLOT, 4))
    px, pz = i32(s.ram(CAR0 + 0x18, 4)), i32(s.ram(CAR0 + 0x20, 4))
    raw = s.ram(CAR0, CARSZ * 23); recs = s.ram(REC, 0x50 * 22); near = []
    for k in range(1, 23):
        x, _, z = struct.unpack_from("<3i", raw, CARSZ * k + 0x18)
        if k != slot and recs[0x50 * (k - 1) + 1] in (1, 2, 10) and 2 <= recs[0x50 * (k - 1) + 0x10] <= 4:
            near.append((abs(x - px) + abs(z - pz), k))
    if not near: return False
    near.sort()
    UM.poke(s, st["base"] + 0xE4, 260); UM.poke(s, st["base"] + 0xE0, near[0][1])
    s.wait_for(lambda: s.word(st["base"] + 0xE0) == 0, 5, "Tanner at the door", fail=False)
    s.hold("triangle")
    ok = s.wait_for(lambda: UM.status(s)["ptype"] == 1, 8, "in the car", poll=0.03, fail=False)
    s.release()
    return ok
def one(s, n, sub, follow, mode, lslot=SLOT, save=None, until=None):
    r = s.d.cmd("savestate", op="load", slot=lslot); time.sleep(0.6)
    st = UM.status(s); b = st["base"] + 256
    if lslot != SLOT: UM.poke(s, st["base"] + 0xA4, 0)
    cs = i32(s.ram(b + CS_STATE, 4))
    if lslot == SLOT and sub > 0: UM.poke(s, b + CHASE, sub)   # #408: gRandomChase before TriggerChase; sub 0 = the game's own random pick
    s.record("run %d: M%d sub %d follow %d mode %d" % (n, UM.MISSION, sub, follow, mode), ok=cs == 0 or lslot != SLOT,
             detail="load %s cs %d frame %d chase %d" % (bool(r.get("ok")), cs, st["frame"], i32(s.ram(b + CHASE, 4))))
    t0 = time.time()
    while time.time() - t0 < 150:
        cs = i32(s.ram(b + CS_STATE, 4))
        if cs in (1, 2): break
        time.sleep(0.03)
    st = UM.status(s)
    if st["ptype"] == 2: s.record("door", detail=str(into_car(s, st)))
    if follow: UM.poke(s, st["base"] + 0xA4, (0xA5 << 24) | (mode << 16) | follow)
    time.sleep(0.3)
    ln = i32(s.ram(b + CS_LEN, 4))
    if TURBO: s.d.cmd("turbo", enabled=1)
    shots = sorted(f for (q, f) in SHOTS if q == sub)
    t1 = time.time(); last = -1; tl = t1; end = "cap"; cap = float(_E.get("CAP", "420"))
    while time.time() - t1 < cap:
        st = UM.status(s)
        if not st: end = "no status"; break
        f = st["frame"]
        if f != last: last = f; tl = time.time()
        elif time.time() - tl > 40: end = "frame stands"; break
        if shots and f >= shots[0] - 60:
            if TURBO: s.d.cmd("turbo", enabled=0)
            while UM.status(s)["frame"] < shots[0]: time.sleep(0.01)
            s.record("shot", detail="sub %d f%d %s" % (sub, UM.status(s)["frame"], s.screenshot("s%02d_f%05d" % (sub, shots.pop(0)))))
            if TURBO: s.d.cmd("turbo", enabled=1)
        if save and f >= save[0][0] - 60:
            s.d.cmd("turbo", enabled=0)
            while UM.status(s)["frame"] < save[0][0]: time.sleep(0.01)
            q = save.pop(0); s.d.cmd("savestate", op="save", slot=q[1]); time.sleep(1.2)
            s.record("saved", detail="slot %d f%d" % (q[1], UM.status(s)["frame"]))
            if TURBO: s.d.cmd("turbo", enabled=1)
        if until and f >= until: end = "until"; break
        cs = i32(s.ram(b + CS_STATE, 4))
        if cs != 1: end = "stream end cs %d" % cs; break
        if st["state"] != 1: end = "mission state %d reason %d %r" % (st["state"], st["reason"], st["msg"]); break
        time.sleep(0.05)
    s.d.cmd("turbo", enabled=0)
    s.record("end %d" % n, detail="M%d sub %d len %d: %s at frame %d timer %d, %.0f s" % (UM.MISSION, sub, ln, end, last, st["timer"] if st else -9, time.time() - t1))
    time.sleep(0.5)
def serve(s):
    import glob
    Q = _E.get("Q")
    if not Q: return
    ed = _E["CHI_C446_EDITF"]; tq = time.time(); n = 1000
    while time.time() - tq < float(_E.get("QIDLE", "420")):
        if os.path.exists(Q + "/quit"): os.remove(Q + "/quit"); break
        cs = sorted(glob.glob(Q + "/c_*.txt"))
        if not cs: time.sleep(0.2); continue
        time.sleep(0.1); L = open(cs[0]).read().splitlines(); o = dict(l.split(None, 1) for l in L if l[:1].isalpha())
        rows = [l for l in L if l[:1].isdigit()]; n += 1
        open(ed + ".tmp", "w").write("gen %d\n%s\n" % (n, "\n".join(rows))); 
        for _ in range(200):
            try: os.replace(ed + ".tmp", ed); break
            except OSError: time.sleep(0.01)
        logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime); off = os.path.getsize(logs[-1])
        sub, fo, mo = (int(v) for v in o["run"].split(":"))
        for f in [int(v) for v in o.get("shots", "").split()]: SHOTS.append((sub, f))
        one(s, n, sub, fo, mo, int(o.get("load", SLOT)), [tuple(map(int, v.split(":"))) for v in o["save"].split()] if "save" in o else None, int(o["until"]) if "until" in o else None)
        del SHOTS[:]
        with open(logs[-1], "rb") as f: f.seek(off); data = f.read()
        nm = os.path.basename(cs[0])[2:]
        open(Q + "/r_" + nm + ".tmp", "wb").write(data); os.replace(Q + "/r_" + nm + ".tmp", Q + "/r_" + nm); os.replace(cs[0], Q + "/d_" + nm)
        tq = time.time()
def run(s):
    sys.path.insert(0, str(UM.STATUS_JSON.parent))
    import finish
    finish.bind(UM)
    ch = [c for c in _E.get("CHEATS", "INVINCIBILITY,FREEZE_TIMER").split(",") if c]
    if ch: finish.select_cheats(s, [c.replace("_", " ") for c in ch])
    UM.menu_mission(s, UM.MISSION, confirm=False)
    for _ in range(3):
        s.fe_press("cross", gap=0.2)
        if s.wait_for(lambda: s.word(0x801CDE5C) != 2 or s.in_level(), 8, "mission row confirmed", poll=0.05, fail=False): break
    if s.wait_for(lambda: s.word(0x801CDE5C) == 6 or s.in_level(), 10, "C561 car list", poll=0.1, fail=False) and not s.in_level():
        time.sleep(1.5); s.fe_press("cross", gap=1.0); s.fe_press("cross")   # the mission's own car (as finish.start)
    t0 = time.time(); st = None
    while time.time() - t0 < 120:
        try: st = UM.status(s)
        except Exception: st = None
        if st and st["mission"] == UM.MISSION and s.in_level() and i32(s.ram(st["base"] + 256 + 9468, 4)) != 0: break
        time.sleep(0.03)
    s.check("mission running", bool(st), "")
    if not st: return
    b = st["base"] + 256
    r = s.d.cmd("savestate", op="save", slot=SLOT); time.sleep(1.0)
    cs = i32(s.ram(b + CS_STATE, 4)); st = UM.status(s)
    s.check("savestate before the chase", bool(r.get("ok")) and cs == 0, "%s cs %d frame %d kp %d" % (str(r)[:80], cs, st["frame"], i32(s.ram(b + 9468, 4))))
    for n, (sub, follow, mode) in enumerate(RUNS): one(s, n, sub, follow, mode)
    serve(s)
    s.check("alive", s.alive())

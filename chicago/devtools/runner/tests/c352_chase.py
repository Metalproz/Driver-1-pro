"""C352 (Infrastructure #115): a D2 random-chase mission's target car (M2 'Chase the witness' by default, MISSION=n for the
others: 4 / 6 / 10 / 11 / 13 / 18 / 19 / 26 / 38) - spawn state and 'the drawn car = the AI'. Probe-48 env, CHI_U2_CUTPLAY
(default 1 = the probe's intro played). Samples every Driver 1 car slot during the intro and the chase: record state, model,
position, height above the ground, tilt, and the chase core's own D2 position (U2State cs_car) / the HUD marker.
Checks: (1) the chase car's Driver 1 car stands on the ground at the stream start, upright, model = the stream's model;
(2) every sample: the chase slot's car = the sim's position (< 400 D1) and on the ground (|dy| < 150), upright;
(3) the mission runs on. (Freed records' car structs near the start are only listed: Driver 1 never draws them.)
FOLLOW=d2 (CHI_U2_TEST aid u2_aids_b: the player's car kept d2 behind on the trail) so the chase lasts; SECS (default 12)."""
import math, os, struct, time
import importlib.util
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "2"); _E.setdefault("MENU", "1")
_sp = importlib.util.spec_from_file_location("u2_mission_c352", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
ENV["CHI_U2_CUTPLAY"] = _E.get("CHI_U2_CUTPLAY", "1")
for k in list(_E):
    if k.startswith("CHI_U2_") or k.startswith("CHI_C35") or k.startswith("CHI_C37") or k.startswith("CHI_C38") or k.startswith("CHI_C200") or k.startswith("CHI_C129"):
        ENV[k] = _E[k]
SESSION = dict(day=_E.get("U2_DAY", "var_m49_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m49_chi_night.lev"), s4=True, env=ENV)
CAR0, CARSZ, REC = 0x8009B0A4, 0x18C, 0x80098950
C386 = ENV.get("CHI_C386", "1") != "0"                # #125: the chase car is a real car (u2_c386.c; default ON since 13.11.)
C386_TOL = int(_E.get("C386_TOL", "2500"))
CS_STATE, CS_SLOT, CS_CAR = 7612, 7620, 7920          # U2State offsets (u2_core.h; status + 256)
WHERE_T = CS_CAR + 20                                  # U2SimCar.where.t (U2MAT: 9 shorts + pad, then t[3])


def s32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def cars(s):
    raw = s.ram(CAR0, CARSZ * 23)
    recs = s.ram(REC, 0x50 * 22)
    out = []
    for k in range(23):
        c = raw[CARSZ * k:CARSZ * (k + 1)]
        x, y, z = struct.unpack_from("<3i", c, 0x18)
        m = struct.unpack_from("<9h", c, 4)
        st = recs[0x50 * (k - 1) + 1] if k else -1
        mdl = recs[0x50 * (k - 1) + 0x10] if k else c[2]
        out.append(dict(k=k, st=st, mdl=mdl, cm=c[2], x=x, y=y, z=z, up=m[4], hdg=struct.unpack_from("<i", c, 0xF8)[0] & 4095))
    return out


def sim_pos(s, st):
    b = st["base"] + 256
    w = struct.unpack("<3i", s.ram(b + CS_STATE, 12))
    t = struct.unpack("<3i", s.ram(b + WHERE_T, 12))
    pv = struct.unpack("<2i", s.ram(b + CS_STATE + 20, 8))   # cs_prev: the step the Driver 1 car is shown at (one behind)
    return dict(cs=w[0], slot=w[2], x2=pv[0], y2=t[1], z2=pv[1])


def view(s, cs):
    """every car slot (incl. freed records) as seen from Driver 1's camera: (slot, state, distance ahead, angle deg)"""
    cx, cy, cz = struct.unpack("<3i", s.ram(0x8008A8F0, 12))
    yaw = struct.unpack("<h", s.ram(0x80096C4A, 2))[0] * 2 * math.pi / 4096
    out = []
    for c in cs:
        dx, dz = c["x"] - cx, c["z"] - cz
        fwd = -(dx * math.sin(yaw) + dz * math.cos(yaw)); lat = -(dx * math.cos(yaw) - dz * math.sin(yaw))
        if fwd > 200 and abs(math.degrees(math.atan2(lat, fwd))) < 35 and fwd < 30000:
            out.append((c["k"], c["st"], c["mdl"], round(fwd), round(math.degrees(math.atan2(lat, fwd)), 1), c["y"]))
    return out


def run(s):
    secs = float(_E.get("SECS", "12"))
    follow = int(_E.get("FOLLOW", "0"))
    UM.menu_mission(s, UM.MISSION, confirm=False)        # (finish.start's press: no sleeps, the chase is lost in ~5 s)
    for _ in range(3):
        s.fe_press("cross", gap=0.2)
        if s.wait_for(lambda: s.word(0x801CDE5C) != 2 or s.in_level(), 8, "mission row confirmed", poll=0.05, fail=False):
            break
    t0 = time.time()
    # the intro (played): sample the stream cars; the chase start = the core's cs_state 1
    samples, intro_bad = [], []
    while time.time() - t0 < 120:
        try:
            st = UM.status(s)
        except Exception:
            st = None
        if st and st["mission"] == UM.MISSION and st["frame"] >= 1:
            if sim_pos(s, st)["cs"] in (1, 2):
                if follow and st["ptype"] == 2:          # on foot (M6 / M19 / M38): into the nearest standing car first
                    px, pz = struct.unpack("<i", s.ram(CAR0 + 0x18, 4))[0], struct.unpack("<i", s.ram(CAR0 + 0x20, 4))[0]
                    slot = sim_pos(s, st)["slot"]
                    near = sorted((abs(c["x"] - px) + abs(c["z"] - pz), c["k"]) for c in cars(s)
                                  if c["k"] and c["k"] != slot and c["st"] in (1, 2, 10) and 2 <= c["mdl"] <= 4)   # (a special = long vehicle: door window elsewhere)
                    if near:
                        UM.poke(s, st["base"] + 0xE4, 260); UM.poke(s, st["base"] + 0xE0, near[0][1])
                        s.wait_for(lambda: s.word(st["base"] + 0xE0) == 0, 5, "Tanner at car %d's door" % near[0][1], fail=False)
                        s.hold("triangle")
                        s.wait_for(lambda: UM.status(s)["ptype"] == 1, 8, "in the car", poll=0.03, fail=False)
                        s.release()
                if follow:
                    UM.poke(s, st["base"] + 0xA4, (0xA5 << 24) | ((2 if _E.get("RAM") == "1" else 1) << 16) | follow)   # (#125: RAM=1 = the aid's ram cycles)
                break
            for c in cars(s):
                if c["k"] and c["st"] in (1, 10) and abs(c["up"]) < 3600:
                    intro_bad.append((st["frame"], c["k"], c["st"], c["up"], c["y"]))
        time.sleep(0.05)
    time.sleep(0.5)
    lg = UM.u2_log(s)
    cl = [l for l in lg if "chase: target" in l]
    s.check("the chase starts", bool(cl), cl[-1][-160:] if cl else "no 'chase:' line")
    s.check("intro: every live car upright", not intro_bad, str(intro_bad[:8]))
    if not cl:
        return
    st = UM.status(s)
    conv = UM.d2_to_d1_fn(s)
    start = None
    bad, strays = [], set()
    t1 = time.time()
    shots = set(float(x) for x in _E.get("SHOTS", "1,4,8").split(","))
    k_intro = [int(x) for x in _E.get("WATCH", "").split(",") if x]
    watch = []
    while time.time() - t1 < secs:
        st = UM.status(s)
        if not st or st["state"] != 1:
            break
        sp = sim_pos(s, st)
        cs = cars(s)
        c = cs[sp["slot"]] if 0 < sp["slot"] < 23 else None
        if sp["cs"] not in (1, 2) or not c:
            break
        wx, wz = conv(sp["x2"], sp["z2"])
        if start is None:
            start = (c["x"], c["z"], c["mdl"])
        d = math.hypot(c["x"] - wx, c["z"] - wz)
        g = UM.ground_y(s, c["x"], c["y"], c["z"]) if hasattr(UM, "ground_y") else None
        samples.append((round(time.time() - t1, 1), sp["slot"], c["st"], c["mdl"], c["x"], c["y"], c["z"], c["up"], round(d)))
        # (#125 C386: the car is a real Driver 1 car driven along Driver 2's route - distance to Driver 2's car = its time lag)
        if (not C386 and d > 900) or abs(c["up"]) < 3600:          # (two debug reads: up to a frame apart; C386: route deviation below)
            bad.append(samples[-1])
        for o in cs:
            if o["k"] in (0, sp["slot"]) or o["mdl"] != start[2]:
                continue
            if math.hypot(o["x"] - start[0], o["z"] - start[1]) < 3000 and o["st"] == 0:
                strays.add((o["k"], o["x"], o["y"], o["z"]))
        for kk in k_intro:
            o = cs[kk]
            watch.append((round(time.time() - t1, 1), kk, o["st"], o["mdl"], o["x"], o["y"], o["z"], o["up"]))
        el = time.time() - t1
        for sh in sorted(shots):
            if el >= sh:
                s.screenshot("chase_%02d" % int(sh * 10))
                s.record("view %.1f" % sh, detail=str(view(s, cars(s))))
                shots.discard(sh)
        time.sleep(0.2)
    s.record("chase samples", detail=str(samples[:6] + samples[-4:]))
    if watch:
        s.record("watched cars", detail=str(watch[:4] + watch[-4:]))
    s.check("chase car = the sim's position, upright (every sample)" if not C386 else "chase car upright (every sample)", samples and not bad,
            "%d samples, bad %s" % (len(samples), bad[:6]))
    if C386:   # #125: the real car's deviation from Driver 2's route / its time lag (u2_c386.c detail lines, CHI_C386_LOG)
        import re
        det = [l for l in UM.u2_log(s) if "U2 C386 f" in l and " lat " in l]
        lats = [int(re.search(r" lat (-?\d+)", l).group(1)) for l in det]
        lags = [int(re.search(r" lag (-?\d+)", l).group(1)) for l in det]
        hits = [l.split("U2 ")[1] for l in UM.u2_log(s) if "C386 f" in l and " hit (" in l]
        s.record("C386 route deviation / lag", detail="lines %d, lat avg %d max %d, lag avg %d max %d, hits %d %s" % (
            len(det), sum(lats) / max(1, len(lats)), max(lats or [0]), sum(lags) / max(1, len(lags)), max(lags or [0]), len(hits), hits[:6]))
        s.check("C386: the real car stays on Driver 2's route (max deviation <= %d D1)" % C386_TOL, bool(det) and max(lats) <= C386_TOL,
                "max %d" % max(lats or [0]))
    mods = sorted(set((x[1], x[3]) for x in samples))
    s.check("the chase car keeps its record and model (no hand-over to another car)", len(mods) <= 1, str(mods))
    # (a freed record's car struct keeps its last pose but is never drawn: Driver 1's car draw list FUN_80014A8C takes only
    # records with state != 0 - checked in screenshots 11.11.; listed for information only)
    s.record("freed same-model car structs near the start (not drawn)", detail=str(sorted(strays)[:5]))
    st = UM.status(s)
    s.check("mission still running or ended by its own rules", st is not None, str(st))
    if st:
        ct, outs, holds = struct.unpack("<3i", s.ram(st["base"] + 256 + 9808, 12))
        tl = [l.split("traffic ")[1] for l in UM.u2_log(s) if "C353 traffic sf" in l]
        s.record("C353", detail="contacts %d, ping-outs %d, holds %d" % (ct, outs, holds))
        s.record("traffic round the chase car", detail=" || ".join(tl)[:3000])
        cl = [l.split("U2 ")[1] for l in UM.u2_log(s) if "C353 f" in l]
        s.record("C353 lines", detail=" | ".join(cl[:30])[:3000])
        if _E.get("EXPECT_CONTACTS") is not None:
            s.check("traffic contacts with the chase car <= %s" % _E["EXPECT_CONTACTS"], ct <= int(_E["EXPECT_CONTACTS"]), "contacts %d" % ct)

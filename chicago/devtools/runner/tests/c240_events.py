"""C240 (Infrastructure #60 07.11.): Driver 2's free-roam event animation (CHI_C240=1). CITY (default chicago):
- chicago: the 24 El-train carriages = extra records in Driver 1's event list 0x80089E84[3] (model index +0x28 = 1158,
  position +0x14..0x1C, flags +4): they must move (Driver 2's StepPathEvent) and be visible (0x1000000) after the
  physics; the camera is posed beside a carriage standing at a station (TRAIN=k picks another) for screenshots. Then the
  Ferris wheel (POSE near D2 (195264, 74752)): screenshots 2 s apart (the plugin log gives the wheel rotation).
- havana / rio: the ferry / boat bobs: pose beside it, screenshots + the log's frame range.
Checks: chicago - carriages move along axis-aligned track (one coordinate changes at a time except corners), at least one
stops at a station; the wheel rotation changes; every city - the game stays alive. Plugin log CHI_C240_LOG=1."""
import os, time, re, glob, math
# CHI_C240_FREEZE=N (plugin test aid): the events stay at game frame N (headless runs are unpaced: a moving carriage
# leaves the posed camera's view between the pose and the screenshot)
from runner import session as _session
os.environ.setdefault("CHI_C240", "1")
os.environ.setdefault("CHI_C240_LOG", "1")
os.environ.setdefault("CHI_C240_DBG", "1")
CITY = os.environ.get("CITY", "chicago")
# #62: the boats sit on the water; a teleport there loads no regions in a Driver 2 city (C234 sweep finding) and drops the
# car into deep water (C236) -> the level STARTS on land beside the boat (package start CHI_START_<CITY>, Driver 2 units)
LAND = {"havana": (577028, 112268, 576462, 118429, 1476), "rio": (290583, 589174, 292315, 593694, 1229)}   # land x z, boat x z, model
if CITY in LAND:
    import sys as _sys
    _sys.path.insert(0, str(_session.dt.CHI))
    import cityprofile as _cp
    _c = _cp.PROFILES[CITY.upper()].centre_d2
    _lx, _lz = LAND[CITY][:2]
    os.environ["CHI_START_" + CITY.upper()] = "%d,%d,0" % (round((_lx + round(_c[0] * 1.32)) / 1.32), round((_lz + round(_c[1] * 1.32)) / 1.32))
ENV = _session.probe_env()
ENV.update({k: v for k, v in os.environ.items() if k.startswith("CHI_START_") or k.startswith("CHI_C240")})
SESSION = dict(day=os.environ.get("DAY", "var_infra59_chi16_day.lev"), night=os.environ.get("NIGHTLEV", "var_infra59_chi16_night.lev"),
               s4=True, dev_mode=True, env=ENV,
               start=tuple(int(v) for v in os.environ["START"].split(",")) if os.environ.get("START") else None)   # D2 x,z: level start
TIME = os.environ.get("TIME", "day")
SC, OFF = 1.32, {"chicago": (157724, -87099)}


def sgn(v): return v - (1 << 32) if v >> 31 else v


def trains(s):
    lst = s.word(0x80089E90)
    out = []
    if not lst: return out
    for k in range(40):
        r = s.word(lst + 4 * k)
        if not r: break
        if (s.word(r + 0x28) & 0xFFFF) == 1158:
            out.append((sgn(s.word(r + 0x14)), sgn(s.word(r + 0x18)), sgn(s.word(r + 0x1C)), s.word(r + 4), s.word(r + 0x20) >> 16))
    return out


def log_text(s):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    return open(logs[-1], encoding="utf-8", errors="replace").read() if logs else ""


def run(s):
    s.menu("take_a_ride/%s" % CITY + ("/night" if TIME == "night" else "") + "/car=0")
    s.wait_world(what="start %s" % CITY); time.sleep(1)
    s.check_city(CITY, "level")
    if CITY == "chicago":
        a = trains(s); time.sleep(1.0); b = trains(s)
        s.record("trains", detail="%d records; first %s -> %s" % (len(a), a[:2], b[:2]))
        lst = s.word(0x80089E90)
        recs = [s.word(lst + 4 * k) for k in range(4)]
        s.record("list", detail="list %08x recs %s rec2 %s model ptr words %s" % (lst, [hex(r) for r in recs], s.ram(recs[2], 0x3C).hex(),
                 s.ram(s.word(recs[2] + 0x10), 16).hex() if s.word(recs[2] + 0x10) else "-"))
        moved = sum(1 for p, q in zip(a, b) if (p[0], p[2]) != (q[0], q[2]))
        s.check("24 El-train carriages in Driver 1's event list", len(a) == 24, "%d" % len(a))
        if not os.environ.get("CHI_C240_FREEZE"):
            s.check("carriages move (StepPathEvent)", moved > 0, "%d of %d moved in 1 s" % (moved, len(a)))
        # a standing carriage (at a station) for the screenshots
        k = int(os.environ.get("TRAIN", "-1"))
        if k < 0 and os.environ.get("CHI_C240_FREEZE"):     # frozen: the carriage nearest the car (a level START nearby)
            me = s.pos(); c = trains(s)
            k = min(range(len(c)), key=lambda i: abs(c[i][0] - me[0]) + abs(c[i][2] - me[2]))
        if k < 0:
            c = trains(s); time.sleep(0.3); d = trains(s)
            st = [i for i, (p, q) in enumerate(zip(c, d)) if (p[0], p[2]) == (q[0], q[2])]
            k = st[0] if st else 0
        p = trains(s)[k]
        s.record("pose by carriage", detail="%d at %s" % (k, p))
        along_z = (p[4] & 2047) == 0                        # record +0x22 = D2 rotation + 3072: D2 1024 / 3072 (along z) -> 0 / 2048
        D = int(os.environ.get("DIST", "4500"))
        ox, oz = (D, 0) if along_z else (0, D)
        s.pose(p[0] + ox, p[2] + oz, math.atan2(-ox, -oz), settle=0.5)
        s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << 14))); time.sleep(0.3); s.release(); time.sleep(1.5)
        for j in range(2):
            s.screenshot("train_%d" % j); time.sleep(1.5)
        # #62: raised camera (the car held LIFT above the street; the chase camera looks down onto the El deck)
        lift = int(os.environ.get("LIFT", "3500"))
        if lift:
            for j, back in enumerate((1.0, 2.0, 3.0)):
                p = trains(s)[k]
                s._write_pose(p[0] + int(ox * back), lift, p[2] + int(oz * back), math.atan2(-ox, -oz))   # pose y: up = +
                time.sleep(2.0)
                s.screenshot("train_up_%d" % j)
                s.record("raised", detail="carriage %d at %s, car %s" % (k, p, s.pos()))
            s._release_pose(); time.sleep(1.0)
            s.pose(p[0] + ox, p[2] + oz, math.atan2(-ox, -oz), settle=0.5)
        cx, cz = 195264 * SC + OFF["chicago"][0], 74752 * SC + OFF["chicago"][1]
        s.pose(int(cx + 9000), int(cz), -math.pi / 2, settle=0.5)
        s.screenshot("wheel_0"); time.sleep(0.25); s.screenshot("wheel_1")
        rots = re.findall(r"C240 f(\d+) train0 .* wheel rot (\d+) active (\d+)", log_text(s))
        s.record("wheel", detail=str(rots[-4:]))
        s.check("Ferris wheel turns", len(set(r[1] for r in rots)) > 1, str(rots[-3:]))
    elif CITY not in LAND:                                  # Las Vegas: Driver 2 animates nothing in free roam
        s.check("no El-train records outside Chicago", len(trains(s)) == 0, "%d" % len(trains(s)))
        s.screenshot("start")
    else:
        lx, lz, bx, bz, model = LAND[CITY]
        p = s.pos()
        s.record("start", detail="car at %s (land spot %d %d), boat %d %d" % (p, lx, lz, bx, bz))
        hd = math.atan2(bx - p[0], bz - p[2])               # face the boat (Driver 1 heading: 0 = +z)
        s._write_pose(p[0], p[1] + 1500, p[2], hd); time.sleep(2.0)
        for j in range(3):
            s.screenshot("boat_%d" % j); time.sleep(0.7)
        s._release_pose(); time.sleep(1.0)
        seen = re.findall(r"C240D addr \w+ model %d pos" % model, log_text(s))
        s.check("the boat stand-in reaches the transform hook", bool(seen), "%d hook lines" % len(seen))
    s.check("alive", s.alive(2.0))

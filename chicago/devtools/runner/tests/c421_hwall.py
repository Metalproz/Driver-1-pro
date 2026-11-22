"""C421 (Infrastructure #143 14.11., user probe 50 snaps 210741 / 210826: "touching the highway walls teleports the car UP,
along the whole highway incl. the slow turning / exit lanes"): drive into Driver 2 surface walls (up-steps next to road)
at several speeds / angles and watch the car's height.
POSEFILE = JSON list of {"tag", "x", "z" (D2 point on the LOW side, at the wall), "h" (D2 level there, up-positive as
d2surface.levels), "nx", "nz" (unit vector toward the wall), "step" (D2 step height)} (devtest/infra143/mkposes.py);
POSES = "tag:x,z,h,nx,nz;..." instead. CITY (chicago), SPEEDS ("0,5000,9000": start speed kick, D1 units / s along the
heading), ANGLES ("15,45": degrees between the wall and the heading), SIDE (+1 / -1: which way along the wall), BACK
(D2 distance of the start from the wall, 700), SECS (2.5: full throttle after the kick), STEER (1: steer toward the wall
while driving). LEVSET / DAY: levels as c408_ramps.
Per run (pose on the low level, kick, throttle): samples (frame, x, y, z) as fast as the debug server answers; 'jump' =
the largest rise of the car between two samples per game frame elapsed (D1 units); 'lift' = the car above its own level (followed along ramps) > LIFT (600); 'top' = the car centre over a point
WITHOUT the run's level (beyond the wall) and > 600 above the run's level; 'fall' = > 500 under every Driver 2 level.
A run fails on jump > JUMP (300) or top or fall. Writes c421.json (per run: tag, speed, angle, jump, rise, top, fall)."""
import json, math, os, sys, time
from pathlib import Path
from runner import session as _session
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 52")
sys.path.insert(0, str(dt.CHI))
import cityprofile, inputs                      # noqa: E402
from d2surface import Surface                   # noqa: E402

KEY = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}
LEVS = {"chicago": "d2_CHICAGO.LEV", "havana": "d2_HAVANA.LEV", "vegas": "d2_VEGAS.LEV", "rio": "d2_RIO.LEV"}
SHORT = {"chicago": "chi", "havana": "hav", "vegas": "vegas", "rio": "rio"}
CITY = os.environ.get("CITY", "chicago").lower()
if os.environ.get("POSEFILE"):
    POSES = json.load(open(os.environ["POSEFILE"]))
else:
    POSES = []
    for q in os.environ.get("POSES", "snap210826:-232750,-276750,-1024,1,0").split(";"):
        if q:
            t, v = q.split(":"); x, z, h, nx, nz = (float(a) for a in v.split(","))
            POSES.append(dict(tag=t, x=x, z=z, h=h, nx=nx, nz=nz))
if os.environ.get("ONLY"):
    keep = set(os.environ["ONLY"].split(","))
    POSES = [p for p in POSES if p["tag"] in keep]
SPEEDS = [float(v) for v in os.environ.get("SPEEDS", "0,5000,9000").split(",")]
ANGLES = [float(v) for v in os.environ.get("ANGLES", "15,45").split(",")]
SIDE = os.environ.get("SIDE", "1")              # +1 / -1 / alt (alternating per pose)
RUNS = [tuple(float(v) for v in q.split("@")) for q in os.environ.get("RUNSET", "").split(",") if q]   # "15@4000,45@1500" = (angle, speed) pairs instead of ANGLES x SPEEDS
BACK = float(os.environ.get("BACK", "700"))
SECS = float(os.environ.get("SECS", "2.5"))
STEER = os.environ.get("STEER", "1") == "1"
JUMP = int(os.environ.get("JUMP", "300"))
LIFT = int(os.environ.get("LIFT", "600"))   # car above its own (followed) level
_c = cityprofile.PROFILES[KEY[CITY]].centre_d2
OX, OZ = -round(_c[0] * 1.32), -round(_c[1] * 1.32)


def to_d1(x2, z2):
    return round(x2 * 1.32 + OX), round(z2 * 1.32 + OZ)


def to_d2(x1, z1):
    return round((x1 - OX) / 1.32), round((z1 - OZ) / 1.32)


_st = to_d2(*to_d1(POSES[0]["x"], POSES[0]["z"])) if POSES else (0, 0)
if CITY != "chicago":
    os.environ["CHI_START_" + KEY[CITY]] = "%d,%d,0" % (_st[0] - POSES[0]["nx"] * 2000, _st[1] - POSES[0]["nz"] * 2000)
ENV = _session.probe_env()
ENV.update({k: v for k, v in os.environ.items() if k.startswith("CHI_START") or k.startswith("CHI_C421")})
_day = os.environ.get("DAY", "var_m52_chi_day.lev"); _night = os.environ.get("NIGHTLEV", "var_m52_chi_night.lev")
if os.environ.get("LEVSET"):
    _w = dt.CHI / "work"
    _dl = str(_w / ("%s%s_day.lev" % (os.environ["LEVSET"], SHORT[CITY])))
    _nl = str(_w / ("%s%s_night.lev" % (os.environ["LEVSET"], SHORT[CITY])))
    if CITY == "chicago":
        _day, _night = _dl, _nl
    else:
        ENV["CHI_%s_DAY" % KEY[CITY]], ENV["CHI_%s_NIGHT" % KEY[CITY]] = _dl, _nl
SESSION = dict(day=_day, night=_night, s4=True, dev_mode=True, env=ENV,
               start=(int(_st[0] - POSES[0]["nx"] * 2000), int(_st[1] - POSES[0]["nz"] * 2000)) if CITY == "chicago" and POSES else None)
CAR = 0x8009B0A4


def run(s):
    surf = Surface(inputs.path(LEVS[CITY]))
    s.menu("take_a_ride/%s" % CITY); s.wait_world(what="start")
    s.poke32(0x8009681C, 1)                       # invincibility: no wrecks
    res, fails = [], 0
    for pi, p in enumerate(POSES):
        nx, nz = p["nx"], p["nz"]
        side = (1 if pi % 2 == 0 else -1) if SIDE == "alt" else int(SIDE)
        tx, tz = -nz * side, nx * side             # along the wall
        for ang in (sorted({a for a, _ in RUNS}) if RUNS else ANGLES):
            a = math.radians(ang)
            hx, hz = tx * math.cos(a) + nx * math.sin(a), tz * math.cos(a) + nz * math.sin(a)
            back = BACK
            # start: back from the wall point, and up-track so the car reaches the wall point's line after back / sin(a)
            run_len = back / max(math.sin(a), 0.05)
            sx2, sz2 = p["x"] - hx * run_len, p["z"] - hz * run_len
            lv0 = surf.levels(int(sx2), int(sz2)) or []
            if not any(abs(h - p["h"]) < 150 for h, _ in lv0):
                res.append(dict(tag=p["tag"], angle=ang, skip="start not on the level (%s)" % lv0[:3])); continue
            for v0 in ([v for a_, v in RUNS if a_ == ang] if RUNS else SPEEDS):
                x1, z1 = to_d1(sx2, sz2)
                hd = math.atan2(hx, hz)
                yl = round(p["h"] * 1.32)
                try:
                    s.pose(int(x1), int(z1), hd, y=yl + 450, settle=0.5)
                except _session.StepFailed as e:
                    res.append(dict(tag=p["tag"], angle=ang, v0=v0, skip="pose: %s" % str(e)[:60])); continue
                y_start = s.pos()[1]
                if abs(y_start - (yl + 164)) > 400:
                    res.append(dict(tag=p["tag"], angle=ang, v0=v0, skip="landed at %d, level %d" % (y_start, yl))); continue
                s.poke32(0x80097708, 0)
                if v0:
                    s.poke32(CAR + 0x40, int(v0 * 4096 / 30 * hx) & 0xFFFFFFFF)
                    s.poke32(CAR + 0x48, int(v0 * 4096 / 30 * hz) & 0xFFFFFFFF)
                # steer toward the wall: wall on the right of the heading when cross(h, n) < 0 (x right, z forward)
                right = (hz * nx - hx * nz) > 0
                mask = 0xFFFF & ~(1 << _session.BTN["cross"])
                if STEER:
                    mask &= ~(1 << _session.BTN["right" if right else "left"])
                rows, t0 = [], time.time()
                while time.time() - t0 < SECS:
                    s.d.cmd("set_input", buttons="0x%04X" % mask)
                    f = s.d.frame() or 0
                    x, y, z = s.pos()
                    if len(rows) % 4 == 0:                # no drowning end during a run (a car pushed into a river)
                        for a_, v_ in ((0x80097004, 25), (0x800970DC, 100)):
                            for k_ in range(4):
                                s.d.cmd("write_ram", addr="0x%08X" % (a_ + k_), val=(v_ >> (8 * k_)) & 255)
                    rows.append((f, x, y, z))
                s.release()
                jump, rise, top, fall, lift = 0, 0, 0, 0, 0
                for (f0, _x0, y0, _z0), (f1, x1_, y1, z1_) in zip(rows, rows[1:]):
                    df = max(1, f1 - f0)
                    if f1 > f0:
                        jump = max(jump, (y1 - y0) / df)
                floor = p["h"]                         # the run's own level, followed along ramps (nearest within 300)
                for f, x, y, z in rows:
                    rise = max(rise, y - y_start)
                    d2x, d2z = to_d2(x, z)
                    L = [h for h, _ in (surf.levels(d2x, d2z) or [])]
                    near = [h for h in L if abs(h - floor) < 300]
                    if near:
                        floor = min(near, key=lambda h: abs(h - floor))
                        lift = max(lift, y - (floor * 1.32 + 164))
                    if L and not near and y > floor * 1.32 + 164 + 600:
                        top += 1
                    if L and y < min(L) * 1.32 + 164 - 500:
                        fall += 1
                ok = jump <= JUMP and lift <= LIFT and not top and not fall
                fails += not ok
                r = dict(tag=p["tag"], cls=p.get("cls", ""), step=p.get("step"), side=side, start=rows[0][1:] if rows else None, angle=ang, v0=v0, jump=round(jump), lift=lift, rise=rise, top=top, fall=fall, n=len(rows),
                         frames=rows[-1][0] - rows[0][0] if rows else 0, ok=ok)
                if not ok:
                    r["rows"] = rows
                res.append(r)
                (s.dir / "c421.json").write_text(json.dumps(res))
                s.record("run", ok=ok, detail="%s a%d v%d: jump %d/frame lift %d rise %d top %d fall %d (%d samples, %d frames)" % (
                    p["tag"], ang, v0, jump, lift, rise, top, fall, len(rows), r["frames"]))
                if not ok and os.environ.get("SHOTS", "1") == "1":
                    s.screenshot("fail_%s_a%d_v%d" % (p["tag"], ang, v0))
                if s.word(0x8009709C):
                    raise _session.StepFailed("game over at %s" % p["tag"])
    (s.dir / "c421.json").write_text(json.dumps(res))
    done = [r for r in res if "skip" not in r]
    s.check("runs", len(done) >= max(1, len(res) // 2), "%d of %d runs done (%d skipped)" % (len(done), len(res), len(res) - len(done)))
    s.check("no lift / fall at the walls", fails == 0, "%d of %d runs failed; max jump %d, max lift %d" % (
        fails, len(done), max([r["jump"] for r in done] or [0]), max([r["lift"] for r in done] or [0])))
    s.check("alive", s.alive())

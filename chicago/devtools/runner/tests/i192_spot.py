"""#192 copy (C578 / C580, 20.11.): copy / port / build = infra192a / 4420 / devtest/infra192/stable, probe-55 env from the shell (run.sh).
#180 (C481 / C520-C525, 19.11.; copy of #177's i177_spot + GPU frames with the primitive-pointer write trace (GPU=1: frames/<tag>.json keeps c344_trace for c344_cover attribution: tile near / mid / far, objects, shadows, cars).
#177 (C480 / C481 / C484 / C495 / C508 / C512, 18.11.): world-visual spots in a Driver 2 city. Take a Ride CITY
(rio | chicago | havana | vegas, TOD day | night), then for each POSES entry "d2x,d2z,hdg1/hdg2/..[,y][,secs]" (Driver 2
coordinates of the city, headings in degrees, ';'-separated): for every heading pose there (held until the world is drawn),
FRAMES screenshots DT s apart (motion / flashing series), a log of the car's position + body angles, then throttle for secs
(default 0 = still shots only) with 3 screenshots and a position log every 0.25 s (stops = blocked). Checks only record;
the verdict is read from the log + shots (sheet177)."""
import os, time, math, struct
from runner import session as _session
ENV = _session.probe_env()
for kv in os.environ.get("I177_ENV", "").split(","):     # extra runtime switches (K=V,...) for the game
    if "=" in kv:
        k, v = kv.split("=", 1); ENV[k] = v
SESSION = dict(day="var_m55_chi_day.lev", night="var_m55_chi_night.lev", s4=True, dev_mode=True, env=ENV)
CITY = os.environ.get("CITY", "rio")
if os.environ.get("START"):           # D2 "x,z,rot": the level STARTS there (package start, cityprofile CHI_START_<CITY>)
    os.environ["CHI_START_%s" % CITY.upper()] = os.environ["START"]
    if CITY == "chicago":             # Chicago's package start reads CHI_START (build_package CHICAGO_START_D2)
        os.environ["CHI_START"] = ",".join(os.environ["START"].split(",")[:2])
TOD = os.environ.get("TOD", "day")
POSES = [p for p in os.environ.get("POSES", "").split(";") if p.strip()]
FRAMES = int(os.environ.get("FRAMES", "1"))
DT = float(os.environ.get("DT", "0.5"))
CENTRE = {"chicago": (-119488, 65984), "havana": (-11158, -90171), "vegas": (-74208, 380413), "rio": (-21067, -62344)}
CAR = 0x8009B0A4


def d1(x, z):
    c = CENTRE[CITY]
    return int(round(x * 1.32)) - int(round(c[0] * 1.32)), int(round(z * 1.32)) - int(round(c[1] * 1.32))


def body(s):
    b = s.ram(CAR, 0x40)
    m = struct.unpack_from("<9h", b, 4)
    # car matrix columns (4096 = 1): 0 = right, 1 = up, 2 = forward (heading = atan2(m2, m8)); row 1 = the y parts:
    # roll = the right axis' y part, pitch = the forward axis' y part
    roll = math.degrees(math.asin(max(-1, min(1, m[3] / 4096.0))))
    pitch = math.degrees(math.asin(max(-1, min(1, m[5] / 4096.0))))
    return roll, pitch


_STRUCTS = []


def grab_traced(s, tag):
    import sys, json as _json
    from pathlib import Path
    sys.path.insert(0, r"D:/recomps/Apps/Driver-DriverRecompiled/psxrecomp/tools")
    import psx_gpu_frame as g
    if not _STRUCTS:
        st = set()
        for _ in range(6):                    # the two primitive-buffer structs (*0x80097530 alternates per frame)
            st.add(s.word(0x80097530) & 0x1FFFFFFF)
            f0 = s.word(0x800970D8); t = time.time()
            while s.word(0x800970D8) < f0 + 1 and time.time() - t < 5:
                time.sleep(0.005)
        _STRUCTS.extend(sorted(st))
        s.d.cmd("wtrace_range", lo="0x%08X" % _STRUCTS[0], hi="0x%08X" % (_STRUCTS[0] + 4))
        for a in _STRUCTS[1:]:
            s.d.cmd("wtrace_add", lo="0x%08X" % a, hi="0x%08X" % (a + 4))
        time.sleep(0.3)
    try:
        with g.DebugConn(port=s.port) as cn:
            sp = cn.ring_span()                   # the newest frame can still be in progress: the fullest of the 4 before
            dump = None
            for fr_ in range(sp["newest"] - 1, sp["newest"] - 5, -1):
                d_ = g.capture(cn, frame=fr_, verify_ring=False)
                if dump is None or len(d_.get("prims") or []) > len(dump.get("prims") or []):
                    dump = d_
    except Exception as ex:
        s.record("gpu", ok=False, detail=str(ex)[:160]); return
    f1 = int(dump.get("frame") or 0)
    try:
        dump["c344_trace"] = s.d.cmd("wtrace_dump", count=4096, frame_lo=f1 - 16, frame_hi=f1, newest=1,
                                     addr_lo="0x%08X" % _STRUCTS[0], addr_hi="0x%08X" % (_STRUCTS[-1] + 4)).get("entries", [])
    except Exception as ex:
        s.record("trace", ok=False, detail=str(ex)[:120])
    import struct as _st
    dump["cam180"] = dict(m=list(_st.unpack("<9h", s.ram(0x800BBE84, 18))), t=list(_st.unpack("<3i", s.ram(0x800BBE84 + 20, 12))),
                          pos=list(_st.unpack("<3i", s.ram(0x8008A8F0, 12))), car=list(_st.unpack("<3i", s.ram(0x8009B0BC, 12))))
    fr = Path(s.dir) / "frames"; fr.mkdir(exist_ok=True)
    (fr / (tag + ".json")).write_text(_json.dumps(dump))
    s.record("gpu", detail="%s prims %d trace %d" % (tag, len(dump.get("prims") or []), len(dump.get("c344_trace") or [])))


def run(s):
    if os.environ.get("WX"):                  # #180: weather row (0 day, 1 night, 2 rain, 3 dawn, 4 dusk)
        s.menu("take_a_ride/%s/wx=%s/car=%s" % (CITY, os.environ["WX"], os.environ.get("CARN", "0")))
    else:
        s.menu("take_a_ride/%s%s/car=%s" % (CITY, "/night" if TOD == "night" else "", os.environ.get("CARN", "0")))
    s.wait_world(what="start %s" % CITY); time.sleep(2)
    s.check_city(CITY, "level")
    if os.environ.get("INV") == "1":          # invincibility: no wreck / game over while posed (c344_tiles' word)
        s.poke32(0x8009681C, 1)
    for k, p in enumerate(POSES):
        v = p.split(",")
        here = v[0] == "here"                  # #180: no pose (the level start; Driver 1 cities)
        x, z = d1(int(v[0]), int(v[1])) if not here else (0, 0)
        hds = [float(h) for h in v[2].split("/")]
        y = int(v[3]) if len(v) > 3 and v[3] not in ("", "0") else None
        secs = float(v[4]) if len(v) > 4 else 0.0
        for j, hd in enumerate(hds):
            if not here:
                s.unsink()
                try:
                    s.pose(x, z, math.radians(hd), y=y, ground=y is None)
                except Exception as e:
                    s.record("pose_fail", ok=False, detail="%d/%d: %s" % (k, j, e)); continue
            time.sleep(1.0)
            if os.environ.get("DMG"):          # #180 C522: front damage zones (car +0x114 / +0x118) -> Driver 1's damage smoke
                for _ in range(int(os.environ.get("DMGSECS", "4")) * 10):
                    s.poke32(CAR + 0x114, int(os.environ["DMG"])); s.poke32(CAR + 0x118, int(os.environ["DMG"])); time.sleep(0.1)
            for f in range(FRAMES):
                if os.environ.get("DMG"):
                    s.poke32(CAR + 0x114, int(os.environ["DMG"])); s.poke32(CAR + 0x118, int(os.environ["DMG"]))
                x1, y1, z1, h1, _ = s.car(0)
                r, pt = body(s)
                s.record("spot%d_%d_f%d" % (k, j, f), detail="pos (%d, %d, %d) hdg %.0f roll %.1f pitch %.1f" % (
                    x1, y1, z1, math.degrees(h1), r, pt))
                s.screenshot("p%d_h%d_f%d" % (k, j, f))
                if os.environ.get("GPU") == "1" and f == 0:   # one GPU frame + the primitive-pointer trace of its build
                    grab_traced(s, "g%d_h%d" % (k, j))
                if f + 1 < FRAMES:
                    time.sleep(DT)
            if os.environ.get("PERF") == "1":       # #180 C521: EMU % / guest FPS / interpreted insns per frame (c178_split's way)
                time.sleep(3.0)
                win = float(os.environ.get("WIN", "8"))
                d0 = s.d.cmd("dirty_ram_stats"); p0, v0, t0 = s.word(0x800970D8), s.word(0x80095250), time.time()
                time.sleep(win)
                d1_ = s.d.cmd("dirty_ram_stats"); p1, v1, t1 = s.word(0x800970D8), s.word(0x80095250), time.time()
                vb = (v1 - v0) & 0xFFFFFFFF; fr = (p1 - p0) & 0xFFFFFFFF
                s.record("perf%d_%d" % (k, j), detail="EMU %.0f %%, guest FPS %.1f, real FPS %.1f, interpreted %d insns/frame" % (
                    vb / (t1 - t0) / 59.94 * 100, fr / max(vb, 1) * 59.94, fr / (t1 - t0),
                    (d1_.get("insns_run", 0) - d0.get("insns_run", 0)) / max(fr, 1)))
            if secs > 0:
                m = 0xFFFF & ~(1 << 14)
                t0 = time.time(); n = 0; shots = 0
                while time.time() - t0 < secs:
                    s.d.cmd("set_input", buttons="0x%04X" % m)
                    x2, y2, z2, h2, _ = s.car(0)
                    r, pt = body(s)
                    s.record("t%d_%d" % (k, j), detail="%.2f pos (%d, %d, %d) roll %.1f pitch %.1f dmg %d" % (
                        time.time() - t0, x2, y2, z2, r, pt, s.word(CAR + 0x17C) & 0xFFFF))
                    n += 1
                    if n % max(1, int(secs * 4 / 3)) == 0 and shots < 3:
                        shots += 1; s.screenshot("p%d_h%d_d%d" % (k, j, shots))
                    time.sleep(0.25)
                s.release()
                s.screenshot("p%d_h%d_end" % (k, j))

"""#177 (C480 / C481 / C484 / C495 / C508 / C512, 18.11.): world-visual spots in a Driver 2 city. Take a Ride CITY
(rio | chicago | havana | vegas, TOD day | night), then for each POSES entry "d2x,d2z,hdg1/hdg2/..[,y][,secs]" (Driver 2
coordinates of the city, headings in degrees, ';'-separated): for every heading pose there (held until the world is drawn),
FRAMES screenshots DT s apart (motion / flashing series), a log of the car's position + body angles, then throttle for secs
(default 0 = still shots only) with 3 screenshots and a position log every 0.25 s (stops = blocked). Checks only record;
the verdict is read from the log + shots (sheet177)."""
import os, time, math, struct
from runner import session as _session
ENV = _session.probe_env("d2 cities 54")
for kv in os.environ.get("I177_ENV", "").split(","):     # extra runtime switches (K=V,...) for the game
    if "=" in kv:
        k, v = kv.split("=", 1); ENV[k] = v
SESSION = dict(day="var_m53b_chi_day.lev", night="var_m53b_chi_night.lev", s4=True, dev_mode=True, env=ENV,
               copy="infra177a", port=4468, build="devtest/infra177/build")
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


def run(s):
    s.menu("take_a_ride/%s%s/car=0" % (CITY, "/night" if TOD == "night" else ""))
    s.wait_world(what="start %s" % CITY); time.sleep(2)
    s.check_city(CITY, "level")
    for k, p in enumerate(POSES):
        v = p.split(",")
        x, z = d1(int(v[0]), int(v[1]))
        hds = [float(h) for h in v[2].split("/")]
        y = int(v[3]) if len(v) > 3 and v[3] not in ("", "0") else None
        secs = float(v[4]) if len(v) > 4 else 0.0
        for j, hd in enumerate(hds):
            s.unsink()
            try:
                s.pose(x, z, math.radians(hd), y=y, ground=y is None)
            except Exception as e:
                s.record("pose_fail", ok=False, detail="%d/%d: %s" % (k, j, e)); continue
            time.sleep(1.0)
            for f in range(FRAMES):
                x1, y1, z1, h1, _ = s.car(0)
                r, pt = body(s)
                s.record("spot%d_%d_f%d" % (k, j, f), detail="pos (%d, %d, %d) hdg %.0f roll %.1f pitch %.1f" % (
                    x1, y1, z1, math.degrees(h1), r, pt))
                s.screenshot("p%d_h%d_f%d" % (k, j, f))
                if os.environ.get("GPU") == "1" and f == 0:   # the frame's GP0 stream by guest function (gpu_frame_layers)
                    import subprocess, sys
                    subprocess.run([sys.executable, r"D:/recomps/Apps/Driver-DriverRecompiled/psxrecomp/tools/gpu_frame_capture.py",
                                    "--port", str(SESSION["port"]), "--tag", "g%d_h%d" % (k, j), "--out", str(s.dir), "--no-shot"],
                                   capture_output=True, creationflags=0x08000000, timeout=120)
                if f + 1 < FRAMES:
                    time.sleep(DT)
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

"""C364-C366 (Infrastructure #118): Driver 2 look ports, A/B in one scene. One city + time of day per session; per spot of
devtest/c322/spots.json (NAMES=a,b; Driver 2 units + D2 direction) the car is posed and held: still shot <tag>_A with the
ports off, then the A/B file CHI_C364_ABFILE (= <run dir>/ab.on, the plugin polls it every 8 vblanks) is created and
<tag>_B is shot; then a straight throttle drive (DRIVEF vblanks) with the ports ON (end shot <tag>_Bend) and the same
pose / drive again with them OFF (<tag>_Aend). Env: CITY, NIGHT=1, NAMES, PROBE (default 'd2 cities 49'), DAY / NIGHTLEV,
DRIVEF (default 240), plus the switches under test (CHI_C364 / CHI_C365 / CHI_C366 = 1: active only while ab.on exists).
Reference: devtest/c322/r2/<city>_<name>_<tod>_{still,end}.png (REDRIVER2)."""
import importlib.util, json, math, os, time
from pathlib import Path
os.environ.setdefault("PROBE", "d2 cities 49")
os.environ.setdefault("DAY", "var_m49_chi_day.lev")
os.environ.setdefault("NIGHTLEV", "var_m49_chi_night.lev")
os.environ.setdefault("MAGENTA", "0")
_spec = importlib.util.spec_from_file_location("c322_audit_mod", str(Path(__file__).with_name("c322_audit.py")))
au = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(au)
import tempfile
AB = os.path.join(tempfile.gettempdir(), "c364_ab_%d.on" % os.getpid())
au.ENV["CHI_C364_ABFILE"] = AB
SESSION = au.SESSION
SESSION["env"] = au.ENV


def ab(on):
    if on:
        open(AB, "w").close()
    elif os.path.exists(AB):
        os.remove(AB)
    time.sleep(0.6)


def run(s):
    ab(False)
    s.menu("take_a_ride/%s%s" % (au.CITY, "/night" if au.NIGHT else ""))
    s.wait_world(what="%s start" % au.CITY)
    s.poke32(0x8009681C, 1)                                   # invincibility (test aid)
    os.environ.setdefault("DRIVEF", "240")
    res = []
    for k, sp in enumerate(au.SPOTS):
        x, z = au.d1(sp["x"], sp["z"])
        head = sp["dir"] * 2 * math.pi / 4096
        tag = "%s_%s_%s" % (au.CITY, sp["name"], au.TOD)
        r = dict(name=sp["name"])
        try:
            if k:
                au.hop(s, x, z)
            import re as _re
            _m = _re.search(r"y (-?\d+)", sp.get("surface", ""))
            gy = round(int(_m.group(1)) * 1.32) + 150 if _m else 300

            def pose():
                au.zero_vel(s)
                s.pose(x, z, head, y=gy, settle=1.5)
                au.zero_vel(s)
                au.sw.unsink(s)
                s.d.cmd("set_input", buttons="0xFFFF")
                hy = s.pos()[1]
                s._write_pose(x, hy if abs(hy - gy) < 300 else gy, z, head)
                time.sleep(float(os.environ.get("SETTLE", "2.0")))
            pose()
            if os.environ.get("CAM"):                         # test aid: Driver 1 camera mode byte (2 = in-car)
                s.d.cmd("write_ram", addr="0x80096897", val=int(os.environ["CAM"]))
                time.sleep(0.8)
            ab(False); s.screenshot(tag + "_A")
            ab(True); s.screenshot(tag + "_B")
            au.zero_vel(s); s._release_pose()
            au.drive_straight(s, 6); s.screenshot(tag + "_Bend")
            ab(False)
            pose()
            au.zero_vel(s); s._release_pose()
            au.drive_straight(s, 6); s.screenshot(tag + "_Aend")
            au.sw.unsink(s)
            s.poke32(au.DAMAGE, 0)
        except Exception as e:
            r["error"] = "%s: %s" % (type(e).__name__, str(e)[:200])
            s.release()
            try:
                s._release_pose()
            except Exception:
                pass
        ab(False)
        s.record("spot", ok="error" not in r, detail="%s %s" % (tag, r.get("error", "ok")))
        res.append(r)
    (s.dir / "ab.json").write_text(json.dumps(res))

"""#222 (C658, 25.11.): Chicago M7 'Caine's compound' screen-corner models (bridges?). Copy of i201_m7 on the probe-60 env.
M7 through the menu (IMMUNITY + INVINCIBILITY), into car target 8, then posed at SPOTS222 ('name:d2x,d2z,rot1/rot2/..'
';'-separated, rot = Driver 2 4096 units; several rots = a pan sweep at that spot): FRAMES screenshots per rot, GPU=1: one
traced GPU frame per rot (i201_spot.grab_traced) + the camera matrix / position in the record. Default = the user's probe-60
snapshots 193711 / 193722 / 193903 (camera headings 88 / 65 / 20 deg) with +-40 deg sweeps."""
import importlib.util, math, os, sys, time, struct
from pathlib import Path
from runner import session as _session

_E = os.environ
_spec = importlib.util.spec_from_file_location("u2m", str(Path(__file__).with_name("u2_mission.py")))
U = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(U)
_spec2 = importlib.util.spec_from_file_location("i201s", str(Path(__file__).with_name("i201_spot.py")))
S = importlib.util.module_from_spec(_spec2); _spec2.loader.exec_module(S)
os.environ.setdefault("RUNNER_SELECT_MISSION", "1")
ENV = dict(_session.probe_env("d2 cities 60"))
ENV.update({"CHI_U2": "1", "CHI_U2_LOG": "1", "CHI_U2_TEST": "1", "CHI_C204": "1", "CHI_C288": "1", "CHI_U2_BRIDGES": "1",
            "CHI_C530": "0"})
for kv in _E.get("I177_ENV", "").split(","):
    if "=" in kv:
        k, v = kv.split("=", 1); ENV[k] = v
SESSION = dict(day=_E.get("U2_DAY", "var_m60_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m60_chi_night.lev"), s4=True, env=ENV)
DEF = ("u2:-294489,246473,773/1001/1228;u3:-281464,236939,512/740/967;u4:-280710,234864,0/228/455")
SPOTS = []
for p in _E.get("SPOTS222", DEF).split(";"):
    if p.strip():
        n, v = p.split(":"); v = v.split(",")
        SPOTS.append((n, int(v[0]), int(v[1]), [int(r) for r in v[2].split("/")]))
FRAMES = int(_E.get("FRAMES", "1"))


def cam(s):
    m = struct.unpack("<9h", s.ram(0x800BBE84, 18)); p = struct.unpack("<3i", s.ram(0x8008A8F0, 12))
    return "cam %d %d %d fwd %.3f %.3f %.3f hdg %.0f" % (p + tuple(v / 4096 for v in m[6:9]) + (math.degrees(math.atan2(m[6], m[8])) % 360,))


def run(s):
    sys.path.insert(0, str(U.STATUS_JSON.parent))
    import finish as F, types
    F.bind(types.SimpleNamespace(**{k: getattr(U, k) for k in dir(U) if not k.startswith("__")}))
    F.select_cheats(s, ["IMMUNITY", "INVINCIBILITY"])
    F.start(s, 7)
    U.wait_state(s, lambda st: U.target(s, st, 8)[6] > 0, 30, "car target 8 created")
    k = U.target(s, U.status(s), 8)[6]
    s.check("into car target 8 (car %d)" % k, F.getin(s, k), str(U.status(s)))
    time.sleep(float(_E.get("WAIT0", "0")))
    for name, x, z, rots in SPOTS:
        for rot in rots:
            tag = "%s_r%d" % (name, rot)
            try:
                F.pose_d2(s, x, z, rot, tag)
                time.sleep(float(_E.get("SETTLE", "2.0")))
                s.record("cam_" + tag, detail=cam(s))
                for f in range(FRAMES):
                    s.screenshot("m7_%s_f%d" % (tag, f))
                    if _E.get("HIRES") == "1":
                        try:
                            s.d.cmd("present_shot", path=str(s.dir / ("m7_%s_f%d_hi.png" % (tag, f))))
                            time.sleep(0.4)
                        except Exception as ex:
                            s.record("hires", ok=False, detail=str(ex)[:120])
                    if _E.get("GPU") == "1" and f == 0:
                        S.grab_traced(s, "g_" + tag)
                    time.sleep(float(_E.get("DT", "0.4")))
            except Exception as e:
                s.record(tag, ok=False, detail="%s: %s" % (type(e).__name__, e))

"""#201 (P2 22.11.): Chicago M7 'Caine's compound' views (C592 building interiors, C593 LORRY 'corner textures').
M7 through the menu (IMMUNITY + INVINCIBILITY), into car target 8 (c316_m7's way), then posed at SPOTS201 (Driver 2 x,z,rot;
';'-separated 'name:x,z,rot', default = the user's probe-56 snapshots 2 / 3 / 4 + c316's truck spots): FRAMES screenshots
(HIRES=1: + the renderer's present shot), GPU=1: one traced GPU frame per spot (i201_spot.grab_traced). Probe-56 env + U2."""
import importlib.util, math, os, sys, time
from pathlib import Path
from runner import session as _session

_E = os.environ
_spec = importlib.util.spec_from_file_location("u2m", str(Path(__file__).with_name("u2_mission.py")))
U = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(U)
_spec2 = importlib.util.spec_from_file_location("i201s", str(Path(__file__).with_name("i201_spot.py")))
S = importlib.util.module_from_spec(_spec2); _spec2.loader.exec_module(S)
os.environ.setdefault("RUNNER_SELECT_MISSION", "1")
ENV = dict(_session.probe_env("d2 cities 56"))
ENV.update({"CHI_U2": "1", "CHI_U2_LOG": "1", "CHI_U2_TEST": "1", "CHI_C204": "1", "CHI_C288": "1", "CHI_U2_BRIDGES": "1"})
for kv in _E.get("I177_ENV", "").split(","):
    if "=" in kv:
        k, v = kv.split("=", 1); ENV[k] = v
SESSION = dict(day=_E.get("U2_DAY", "var_m56c_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m56c_chi_night.lev"), s4=True, env=ENV)
DEF = ("s2:-281645,293404,1305;s3:-293573,245018,869;s4:-285681,235822,932;t11_east_trio:-263000,247000,3072;"
       "t11_west_pair:-281500,247200,1024;t10_from_south:-271400,187500,0;t10_from_north:-271400,197500,2048")
SPOTS = [(p.split(":")[0],) + tuple(int(v) for v in p.split(":")[1].split(",")) for p in _E.get("SPOTS201", DEF).split(";") if p.strip()]
FRAMES = int(_E.get("FRAMES", "1"))


def run(s):
    sys.path.insert(0, str(U.STATUS_JSON.parent))
    import finish as F, types
    F.bind(types.SimpleNamespace(**{k: getattr(U, k) for k in dir(U) if not k.startswith("__")}))
    F.select_cheats(s, ["IMMUNITY", "INVINCIBILITY"])
    F.start(s, 7)
    U.wait_state(s, lambda st: U.target(s, st, 8)[6] > 0, 30, "car target 8 created")
    k = U.target(s, U.status(s), 8)[6]
    s.check("into car target 8 (car %d)" % k, F.getin(s, k), str(U.status(s)))
    for name, x, z, rot in SPOTS:
        try:
            F.pose_d2(s, x, z, rot, name)
            time.sleep(float(_E.get("SETTLE", "2.0")))
            for f in range(FRAMES):
                s.screenshot("m7_%s_f%d" % (name, f))
                if _E.get("HIRES") == "1":
                    try:
                        s.d.cmd("present_shot", path=str(s.dir / ("m7_%s_f%d_hi.png" % (name, f))))
                        time.sleep(0.4)
                    except Exception as ex:
                        s.record("hires", ok=False, detail=str(ex)[:120])
                if _E.get("GPU") == "1" and f == 0:
                    S.grab_traced(s, "g_" + name)
                time.sleep(float(_E.get("DT", "0.4")))
        except Exception as e:
            s.record(name, ok=False, detail="%s: %s" % (type(e).__name__, e))

"""C316 (Infrastructure #98): Chicago M7 'Caine's compound' - trucks (MultiCarEvent 10 / 11) facing Driver 2's way, Driver 2's
hidden LORRY placement gone, the compound vans drive a bit then stop (CreateCivCarWotDrivesABitThenStops).

MODE=m7 (default): M7 through the menu (IMMUNITY + INVINCIBILITY), door aid into T8, then the car posed at the spots below
(Driver 2 coordinates, the same spots as the REDRIVER2 reference shots devtest/infra98/r2_m7): screenshots + the van cars'
positions (a van must move ~5000 D2 along its heading and stop; CHI_U2_VANS=1). MODE=free: Take a Ride Chicago, posed at the
LORRY placement: it must not be found in its cell any more (log 'C316 LORRY placement ... moved'), screenshot.
Env as c315_hud (probe-46 package env, XDRAW=1)."""
import importlib.util, math, os, sys, time
from pathlib import Path

_E = os.environ
_spec = importlib.util.spec_from_file_location("u2m", str(Path(__file__).with_name("u2_mission.py")))
U = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(U)
MODE = _E.get("MODE", "m7")
if _E.get("XDRAW", "1") == "1":
    os.environ["RUNNER_XDRAW"] = "1"
os.environ.setdefault("RUNNER_SELECT_MISSION", "1")
ENV = {"CHI_U2": "1", "CHI_U2_LOG": "1", "CHI_U2_TEST": "1", "CHI_C204": "1", "CHI_C288": "1", "CHI_U2_BRIDGES": "1",
       "CHI_U2_VANS": _E.get("CHI_U2_VANS", "1")}
for k in ("CHI_C316_ROT", "CHI_C316_DUMMY", "CHI_C315", "CHI_C316_SPC", "CHI_MODMEM_LOG", "CHI_MODMEM_KB", "CHI_C386", "CHI_C386_LOG"):
    if _E.get(k):
        ENV[k] = _E[k]
SESSION = dict(day=_E.get("U2_DAY", "var_m46_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m46_chi_night.lev"), s4=True, env=ENV)
if MODE == "free":                                    # the level STARTS east of the placement (a pose far into free ride left areas unloaded)
    SESSION["start"] = (-263000, 247000)
SPOTS = [("t11_east_trio", -263000, 247000, 3072), ("t11_west_pair", -281500, 247200, 1024), ("t10_from_south", -271400, 187500, 0),
         ("t10_from_north", -271400, 197500, 2048)]
VANS = [int(v) for v in _E.get("VANS", "1,2").split(",")]   # T1 (-285195, 311559) rot 1024, T2 (-283052, 290983) rot 1024 (near the start)


def log_tail(s, pat):
    import glob
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    try:
        return [l.strip() for l in Path(logs[-1]).read_text(errors="replace").splitlines() if pat in l] if logs else []
    except OSError:
        return []


def car_d1(s, k):
    return tuple(U.s32(s.word(U.CAR0 + k * U.CARSZ + o)) for o in (0x18, 0x20))


def run(s):
    sys.path.insert(0, str(U.STATUS_JSON.parent))
    import finish as F, types
    F.bind(types.SimpleNamespace(**{k: getattr(U, k) for k in dir(U) if not k.startswith("__")}))
    if MODE == "free":
        s.menu("take_a_ride/chicago")
        s.wait_world()
        time.sleep(2)
        s.screenshot("free_lorry_spot")
        moved = log_tail(s, "C316 LORRY placement")
        s.check("the hidden LORRY placement moved off the map (free ride)", bool(moved) == (_E.get("CHI_C316_DUMMY") != "0"), str(moved[:2]))
        return
    F.select_cheats(s, ["IMMUNITY", "INVINCIBILITY"])
    F.start(s, 7)
    U.wait_state(s, lambda st: U.target(s, st, 8)[6] > 0, 30, "car target 8 created")
    k = U.target(s, U.status(s), 8)[6]
    s.check("into car target 8 (car %d)" % k, F.getin(s, k), str(U.status(s)))
    for ti in VANS:
        t = U.target(s, U.status(s), ti)
        x2, z2, rot = t[3], t[4], t[5]
        # stand 9000 D2 beside the van (outside maxDistance 5000), then 4000 beside it: the van drives out past the player
        fx, fz = math.cos(2 * math.pi * rot / 4096), -math.sin(2 * math.pi * rot / 4096)
        try:
            F.pose_d2(s, int(x2 + 9000 * fx), int(z2 + 9000 * fz), (rot + 3072) & 4095, "T%d van, outside its range" % ti)
            time.sleep(1.0)
            kk = U.target(s, U.status(s), ti)[6]
            p0 = car_d1(s, kk) if kk > 0 else None
            F.pose_d2(s, int(x2 + 4000 * fx), int(z2 + 4000 * fz), (rot + 3072) & 4095, "T%d van, inside its range" % ti)
            kk = U.target(s, U.status(s), ti)[6]
            p1 = car_d1(s, kk) if kk > 0 else None
            shots = []
            for j in range(4):
                time.sleep(1.2)
                shots.append(car_d1(s, kk) if kk > 0 else None)
                s.screenshot("m7_van_t%d_%d" % (ti, j))
            vl = log_tail(s, "van ")
            d = math.hypot(shots[-1][0] - p0[0], shots[-1][1] - p0[1]) / 1.32 if p0 and shots[-1] else -1
            s.record("van T%d" % ti, detail="car %d start %s after trigger %s then %s; moved %.0f D2; log %s" % (kk, p0, p1, shots, d, vl[-3:]))
            if _E.get("CHI_U2_VANS", "1") == "1":
                # #125 C389 (CHI_C386, default ON): the van is a real car on civ_ai.c's controls - it also brakes for a car in its way
                # (SetUpCivCollFlags: T2 and T5 start towards each other when both trigger) -> it must have driven and come to rest
                real = _E.get("CHI_C386", "1") != "0"
                ok = (3500 <= d <= 5600) or (real and d >= 100 and len(shots) >= 2 and shots[-1] and shots[-2]
                                             and math.hypot(shots[-1][0] - shots[-2][0], shots[-1][1] - shots[-2][1]) < 150)
                s.check("T%d van drove out and stopped (~5000 D2 along its heading%s)" % (ti, "; or stopped for a car ahead" if real else ""),
                        ok, "moved %.0f D2" % d)
        except Exception as e:
            s.record("van T%d" % ti, ok=False, detail="%s: %s" % (type(e).__name__, e))
    for name, x, z, rot in SPOTS:
        try:
            F.pose_d2(s, x, z, rot, name)
            time.sleep(1.5)
            s.screenshot("m7_" + name)
        except Exception as e:
            s.record(name, ok=False, detail="%s: %s" % (type(e).__name__, e))
    moved = log_tail(s, "C316 LORRY placement")
    s.check("the hidden LORRY placement moved off the map", bool(moved) == (_E.get("CHI_C316_DUMMY") != "0"), str(moved[:2]))
    trucks = log_tail(s, "MultiCarEvent")
    s.record("trucks", detail=str(trucks[:8]))

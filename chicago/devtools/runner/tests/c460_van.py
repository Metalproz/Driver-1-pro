"""C460 (Infrastructure #167, 17.11.; #164's CHI_C460): Driver 2's van (special model 4) gets its Q45 B damage texture shift only
when the whole specdmg_*.bin is read (CHI_C460=1; off = the old 4-special read, the van's row missing). Visual proof: Chicago M7
through the menu (IMMUNITY + INVINCIBILITY), into car target 8, trigger van T1 (pose 4000 D2 beside it like c316_m7), ram it
RAMS times from its right side (player posed DIST D1 units off its flank, throttle HIT s), then screenshots from that side
(before M7's timer fails the mission).
Run once with CHI_C460=0 and once with =1; compare the shots (devtest contact sheet)."""
import importlib.util, math, os, sys, time
from pathlib import Path

_E = os.environ
_spec = importlib.util.spec_from_file_location("u2m", str(Path(__file__).with_name("u2_mission.py")))
U = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(U)
os.environ.setdefault("RUNNER_SELECT_MISSION", "1")
RAMS = int(_E.get("RAMS", "2"))
DIST = int(_E.get("DIST", "2600"))
HIT = float(_E.get("HIT", "1.4"))
ENV = {"CHI_U2": "1", "CHI_U2_LOG": "1", "CHI_U2_TEST": "1", "CHI_C204": "1", "CHI_C288": "1", "CHI_U2_BRIDGES": "1", "CHI_U2_VANS": "1"}
SESSION = dict(day=_E.get("U2_DAY", "var_m46_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m46_chi_night.lev"), s4=True, env=ENV)


def log_tail(s, pat):
    import glob
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    try:
        return [l.strip() for l in Path(logs[-1]).read_text(errors="replace").splitlines() if pat in l] if logs else []
    except OSError:
        return []


def run(s):
    sys.path.insert(0, str(U.STATUS_JSON.parent))
    import finish as F, types
    F.bind(types.SimpleNamespace(**{k: getattr(U, k) for k in dir(U) if not k.startswith("__")}))
    F.select_cheats(s, ["IMMUNITY", "INVINCIBILITY"])
    F.start(s, 7)
    U.wait_state(s, lambda st: U.target(s, st, 8)[6] > 0, 30, "car target 8 created")
    k8 = U.target(s, U.status(s), 8)[6]
    s.check("into car target 8 (car %d)" % k8, F.getin(s, k8), str(U.status(s)))
    t = U.target(s, U.status(s), 1)
    x2, z2, rot = t[3], t[4], t[5]
    fx, fz = math.cos(2 * math.pi * rot / 4096), -math.sin(2 * math.pi * rot / 4096)
    F.pose_d2(s, int(x2 + 4000 * fx), int(z2 + 4000 * fz), (rot + 3072) & 4095, "T1 van, inside its range")
    U.wait_state(s, lambda st: U.target(s, st, 1)[6] > 0, 20, "van T1 created")
    kk = U.target(s, U.status(s), 1)[6]
    for j in range(4):                                     # c316_m7's view: the van drives out past the posed player and stops
        time.sleep(1.5)
        s.screenshot("trigger_%d" % j)
        s.record("trigger %d" % j, detail="van %s damage %d player %s" % (s.car(kk)[:3], s.car(kk)[4], s.car(0)[:3]))
    spc = log_tail(s, "special 4 loaded")
    s.record("van", detail="car %d; %s" % (kk, spc[-1:]))
    dmg0 = s.car(kk)[4]
    for j in range(RAMS):
        vx, vy, vz, vh, _ = s.car(kk)
        side = 1
        rx, rz = math.cos(vh) * side, -math.sin(vh) * side      # the van's right (left)
        along = (-500, 500)[j // 2 % 2]
        tx, tz = vx + math.sin(vh) * along, vz + math.cos(vh) * along
        px, pz = tx + rx * DIST, tz + rz * DIST
        s.pose(int(px), int(pz), math.atan2(tx - px, tz - pz), settle=0.3)
        s.hold("cross"); time.sleep(HIT); s.release(); time.sleep(0.8)
        s.screenshot("ram_%d" % j)                         # right after the hit: the van fills the view ahead
        s.hold("square"); time.sleep(0.5); s.release(); time.sleep(0.6)   # back off a little: the damaged side in view
        s.screenshot("ram_%d_back" % j)
        s.record("ram %d" % j, detail="van damage %d zones %s" % (s.car(kk)[4], list(U.s32(s.word(U.CAR0 + kk * U.CARSZ + 0x114 + 4 * q)) for q in range(6))))
    s.check("van damaged", s.car(kk)[4] > dmg0, "damage %d -> %d" % (dmg0, s.car(kk)[4]))
    # M7's van stands inside Caine's garage (walls between it and every outside pose): views from inside, 1300 off each side
    # (the south side is behind the garage wall); the heading is turned YAW so the posed player car does not hide the van
    for name, ox, oz, yaw in (("van_from_e", 1150, 0, 13), ("van_from_w", -1150, 0, -13), ("van_from_n", 0, 1150, 13),
                              ("van_from_e2", 1150, 0, -13)):
        vx, vy, vz, vh, _ = s.car(kk)
        px, pz = vx + ox, vz + oz
        s.pose(int(px), int(pz), math.atan2(vx - px, vz - pz) + math.radians(yaw), settle=0.6)
        s.screenshot(name)
    s.record("specdmg log", detail=str(log_tail(s, "specdmg")[-2:] + log_tail(s, "Q45")[-2:]))

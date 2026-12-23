"""C268 U1 (Infrastructure #75): Driver 2 story missions ("Undercover (Driver 2)", CHI_U2=1) - the mission test harness.

MISSION=n (default 1), MODE=logic|bot|golden (default logic), FAIL=timer|wreck|drown (a fail path instead of finishing),
RETRY=1 (after the end: Driver 1's game over menu 'Play Again' -> the mission restarts clean and is finished again),
CHEATS=1 (cheat words on before the start: INVINCIBILITY + LOW POLY + SUPER SPEED (MINIS: see NOTES U2); checks they act inside the mission),
MENU=0 (arm through CHI_U2_MISSION + the Take a Ride Chicago row instead of the mission pages).

The mission core mirrors its state into the status block (pointer 0x800939FC, 'U2S1' at its +0; layout in
chicago/u2/u2_plugin.c u2_status_write). Tiers:
- logic: every objective in script order, satisfied by posing (M1: the target car is set down beside Tanner and he gets in,
  the car is posed near Jones, Tanner gets out, Jones' car is set down beside him and he gets in) -> 'complete'.
- bot: drives the real route with the runner's steering autopilot along Driver 2 road waypoints (u2/m1_route.json) and
  measures the margin (timer left, distance); MODE=golden = the bot run saved as a Driver 1 replay and replayed: the
  replay must end 'complete' bit-exact (CHI_C190_FLOG frame hashes equal).
Writes devtools/u2/status.json (mission -> verified / in progress, per-tier results)."""
import json, math, os, struct, time
from pathlib import Path

_E = os.environ
MISSION = int(_E.get("MISSION", "1"))
MODE = _E.get("MODE", "logic")
FAIL = _E.get("FAIL", "")
RETRY = _E.get("RETRY", "0") == "1"
CHEATS = _E.get("CHEATS", "0") == "1"
MENU = _E.get("MENU", "1") != "0"
ENV = {"CHI_U2": "1", "CHI_U2_LOG": "1", "CHI_U2_TEST": "1", "CHI_C204": "1", "CHI_C204_LOG": "1",
       "CHI_C288": "1"}                               # #86: the mission pages = Undercover > Select Mission
os.environ.setdefault("RUNNER_SELECT_MISSION", "1")  # #86: Mods > Unlock All > Select Mission ticked
BOT = MODE in ("bot", "botgolden")                   # #76: the pad-only autopilot (no test aid, no pose)
if BOT:
    del ENV["CHI_U2_TEST"]
if MODE == "functional":                             # U2-A: the probe-46 run env (D2's bridges / trucks on)
    ENV["CHI_U2_BRIDGES"] = _E.get("CHI_U2_BRIDGES", "1")
MINIS = _E.get("MINIS", "0") == "1"                  # #76 C272: Driver 1's MINIS cheat on (the bot walks to the door)
if not MENU:
    ENV["CHI_U2_MISSION"] = str(MISSION)
if MODE in ("golden", "botgolden"):
    ENV["CHI_C190_FLOG"] = "1"
SESSION = dict(day=_E.get("U2_DAY", "var_m45_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m45_chi_night.lev"), s4=True,
               env=ENV)
U2_PTR, MARK = 0x800939FC, 0x31533255
CAR0, CARSZ, REC = 0x8009B0A4, 0x18C, 0x80098950
FC, EXIT, OVERW = 0x800970D8, 0x8009709C, 0x80096878
PAGE_TITLE = 0x9F0821D8
STATUS_JSON = Path(__file__).resolve().parents[2] / "u2" / "status.json"
H_SIZE = 1
INTRO = 90                                           # #407: core frame 5 comes after the PLAYED intro (CHI_U2_CUTPLAY; M5 434 frames = 14.5 s)


def status(s):
    b = s.word(U2_PTR)
    if b >> 24 not in (0x80, 0x9F) or s.word(b) != MARK:
        return None
    raw = s.ram(b, 128)
    v = struct.unpack_from("<16i", raw, 0)
    msg = raw[64:128].split(b"\0")[0].decode("latin1")
    return dict(mission=v[1], state=v[2], reason=v[3], timer=v[4], msg_off=v[5], done=v[6], frame=v[7], px=v[8], pz=v[9],
                ptype=v[10], pcar=v[11], tgt=v[12], tx=v[13], tz=v[14], cars=v[15], msg=msg, base=b)


def target(s, st, i):
    """MS_TARGET i of the running mission (16 ints) from the core's state block (status + 256)"""
    data = s.word(st["base"] + 0xD0)
    size = struct.unpack("<i", s.ram(data + 4 * H_SIZE, 4))[0]
    return struct.unpack("<16i", s.ram(data + size + 64 * i, 64))


def d2_to_d1(s, x, z):
    """the d2sf transform: D1 = D2 x scale / 65536 + offset, read back from a known pair (status px/pz vs car 0)"""
    st = status(s)
    x1, z1 = s.word(CAR0 + 0x18), s.word(CAR0 + 0x20)
    x1 = x1 - (1 << 32) if x1 >= 1 << 31 else x1
    z1 = z1 - (1 << 32) if z1 >= 1 << 31 else z1
    return int(round(x1 + (x - st["px"]) * 1.32)), int(round(z1 + (z - st["pz"]) * 1.32))


def d2_to_d1_fn(s):
    """#76: d2_to_d1 with one read of the pair (status + car 0): the per-point version cost ~4 debug-server calls (~80 ms)
    each, a 1429-point route ~2 minutes of mission time"""
    st = status(s)
    x1, z1 = s32(s.word(CAR0 + 0x18)), s32(s.word(CAR0 + 0x20))
    return lambda x, z: (int(round(x1 + (x - st["px"]) * 1.32)), int(round(z1 + (z - st["pz"]) * 1.32)))


def U2_HDR_TIMER(h):
    return ((h[9] & 0xFFFF) ^ 0x8000) - 0x8000


def s32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def bring_car(s, k, side=1):
    """set Driver 1 car k down beside Tanner (car 0 = his body), parallel to his heading, at rest; a side whose spot is
    inside scenery (the car is pushed away) is retried on the other side / in front"""
    x, y, z = (s32(s.word(CAR0 + o)) for o in (0x18, 0x1C, 0x20))
    h = s.word(CAR0 + 0xF8) & 4095
    base = CAR0 + k * CARSZ
    y = s32(s.word(base + 0x1C)); my = s.word(base + 0xCC)   # the car's own resting height (Tanner's y is his pelvis)
    for turn, dist in ((side * 1024, 240), (-side * 1024, 240), (0, 600), (2048, 600)):
        a = 2 * math.pi * ((h + turn) & 4095) / 4096.0
        nx, nz = int(x + dist * math.sin(a)), int(z + dist * math.cos(a))
        for off, v in ((0x18, nx), (0x1C, y), (0x20, nz), (0x24, nx << 4), (0x28, y << 4), (0x2C, nz << 4), (0xC8, nx), (0xCC, my), (0xD0, nz)):
            poke(s, base + off, v)
        for off in range(0x40, 0x58, 4):
            poke(s, base + off, 0)
        ch = (h + (1024 if turn == 0 or turn == 2048 else 0)) & 4095
        poke(s, base + 0xF8, ch)
        ca, sa = int(round(4096 * math.cos(2 * math.pi * ch / 4096))), int(round(4096 * math.sin(2 * math.pi * ch / 4096)))
        m = [ca, 0, sa, 0, 4096, 0, -sa, 0, ca]
        for i in range(0, 9, 2):                          # matrix (int16 x 9 at +4), upright
            lo = m[i] & 0xFFFF; hi = (m[i + 1] & 0xFFFF) if i + 1 < 9 else (s.word(base + 4 + 2 * i) >> 16)
            poke(s, base + 4 + 2 * i, lo | (hi << 16))
        hq = 2 * math.pi * ch / 4096 / 2                  # quaternion (0, sin, 0, cos) of half the heading
        for off, v in ((0x30, 0), (0x34, int(round(4096 * math.sin(hq)))), (0x38, 0), (0x3C, int(round(4096 * math.cos(hq))))):
            poke(s, base + off, v)
        time.sleep(0.6)
        cx, cz = s32(s.word(base + 0x18)), s32(s.word(base + 0x20))
        s.record("bring try", detail="turn %d: set %d %d, now %d %d %d, tanner %d %d m11 %d" % (turn, nx, nz, cx, s32(s.word(base + 0x1C)), cz,
                 s32(s.word(CAR0 + 0x18)), s32(s.word(CAR0 + 0x20)), s.word(base + 0xC) & 0xFFFF))
        if math.hypot(cx - nx, cz - nz) < 300:
            s.record("bring car", detail="car %d set down (turn %d, dist %d)" % (k, turn, dist))
            return True
    s.record("bring car", ok=False, detail="car %d pushed away on every side" % k)
    return False


def to_door(s, k, fwd=80):
    """test aid CHI_U2_TEST: Tanner is set at car k's left door (status +0xE0), then TRIANGLE gets him in (C204's rules)"""
    if k > 22:                                       # #407: the own / picked car (24, C561R): the +0xE0 aid takes traffic slots only
        x, y, z = (s32(s.word(CAR0 + k * CARSZ + o)) for o in (0x18, 0x1C, 0x20))
        h = s.word(CAR0 + k * CARSZ + 0xF8) & 4095
        sd = (h + 3072) & 4095
        a, c = 2 * math.pi * sd / 4096.0, 2 * math.pi * h / 4096.0
        b = status(s)["base"]
        for o, v in ((0xB0, int(x + 260 * math.sin(a) + fwd * math.sin(c))), (0xB4, int(z + 260 * math.cos(a) + fwd * math.cos(c))),
                     (0xBC, (sd + 2048) & 4095)):
            poke(s, b + o, v)
        poke(s, b + 0xB8, 2)
        s.wait_for(lambda: s.word(b + 0xB8) == 0, 5, "Tanner at the own car's door (car %d)" % k)
        time.sleep(0.3)
        s.press("triangle", gap=3.0)
        return
    poke(s, status(s)["base"] + 0xE4, 260)
    poke(s, status(s)["base"] + 0xE0, k)
    s.wait_for(lambda: s.word(status(s)["base"] + 0xE0) == 0, 5, "Tanner at car %d's door" % k)
    time.sleep(0.3)
    s.press("triangle", gap=3.0)


def tap2(s, buttons, frames, gap=0.5):
    """UP + TRIANGLE for exactly `frames` game frames (a wall-time hold lasts many frames in a fast headless copy: held
    TRIANGLE after the exit gets Tanner straight back in)"""
    from runner.session import BTN
    m = 0xFFFF
    for b in buttons:
        m &= ~(1 << BTN[b])
    f0 = s.d.frame() or 0
    s.d.cmd("set_input", buttons="0x%04X" % m)
    t = time.time()
    while (s.d.frame() or 0) < f0 + frames and time.time() - t < 2.0:
        pass
    s.d.cmd("clear_input")
    time.sleep(gap)


def poke(s, a, v):
    s.poke32(a, v & 0xFFFFFFFF)


def u2_log(s):
    """the U2 lines of the running copy's log (dev mode: dev/logs/*.log, else run.log)"""
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return [l.strip() for l in open(src, encoding="latin1") if "driver.chicago: U2 " in l]
    except OSError:
        return []


def messages(s, since=0):
    out = []
    for l in u2_log(s)[since:]:
        if " message '" in l:
            out.append(l.split(" message '", 1)[1].rstrip("'"))
    return out


def wait_state(s, pred, timeout, what):
    def ok():
        st = status(s)
        try:
            return st is not None and pred(st)
        except (TypeError, struct.error):
            return False
    return s.wait_for(ok, timeout, what)


def menu_mission(s, n, confirm=True):
    """(U2-A: confirm=False = stop on the mission's row, devtools/u2/finish.py presses cross and polls from core frame 1)
    title -> Undercover -> 'Select Mission' (#86 C288: Mods > Unlock All > Select Mission, CHI_C288=1) -> 'Driver 2 Missions'
    -> the mission's page / row -> cross. MENU=mainmenu: #76's main-menu row 8 (needs CHI_U2_MAINMENU=1); MENU=takeride: #75's
    way (Take a Ride page 0 row 8, needs CHI_U2_TAKERIDE=1)"""
    order = [1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33,
             34, 35, 37, 38, 39, 40]
    city = [0] * 8 + [1] * 10 + [2] * 10 + [3] * 9
    pages, i = [], 0
    while i < len(order):
        j = i
        while j < len(order) and city[j] == city[i]:
            j += 1
        for k in range(i, j, 8):
            pages.append(order[k:min(j, k + 8)])
        i = j
    pi = next(p for p, pg in enumerate(pages) if n in pg)
    row = pages[pi].index(n)
    for _ in range(4):                               # #84: Driver 1's attract demo (~12 s idle on the main menu, 0x80096844 = 1)
        if s.word(0x80096844) != 1:                  # started while the sweep was between missions: end it first
            break
        s.press("start", gap=1.0)
        # #129: wait for the demo's end in game terms (a late exit takes ~420 hw frames, > 3 s wall on a loaded host): a 2nd Start
        # used to reach the main menu, open Undercover, and the later cross started a New Game (Interview + its intro FMV = the
        # '-stall' snapshots, u2_sweep 'timeout waiting for Undercover screen' after a Driver 2 demo, probe 49 gates)
        s.wait_for(lambda: s.word(0x80096844) != 1, 30, "attract demo ended", fail=False)
        s.wait_for(lambda: s.word(0x800967C8) == 1 and s.word(0x801CDE5C) in (0, 1), 30, "frontend back after the demo", fail=False)
        time.sleep(1.0)
    s.press("triangle"); time.sleep(2)
    if _E.get("MENU") == "takeride":
        s.main_to(5)
        s.fe_press("cross")
        time.sleep(1.5)
        s.wait_city_list()
        s.cursor_to(8, "Undercover (Driver 2) row")
        title = s.word(PAGE_TITLE)
        s.fe_press("cross", gap=1.0); time.sleep(1)
        t0 = time.time()
        while time.time() - t0 < 10 and s.word(PAGE_TITLE) == title:
            time.sleep(0.2)
    elif _E.get("MENU") == "mainmenu":
        s.main_to(8)
        time.sleep(0.5)
        s.screenshot("main_menu_row")
        cap = s.word(0x801CDC8C)
        lab = s.ram(cap, 24).split(b"\0")[0].decode("latin1") if cap >> 24 in (0x80, 0x9F, 0x00) and cap else ""
        s.check("main-menu caption", lab == "Undercover (Driver 2)", "caption %08x %r" % (cap, lab))
        s.fe_press("cross")
        time.sleep(1.5)
        s.wait_city_list()
        s.check("opens on the first mission page", s.word(PAGE_TITLE) != 0, "title ptr %08x" % s.word(PAGE_TITLE))
    else:                                            # #86: Undercover > Select Mission > Driver 2 Missions
        s.fe_settle()
        for _ in range(5):                           # #84: a quit lands deeper (the mission list): back to the main menu
            if s.word(0x801CDE5C) == 1:
                break
            s.fe_press("triangle", gap=1.0)
        if s.word(0x801CDE60) != 0:
            s.main_to(0)
        s.fe_press("cross"); time.sleep(1.5)
        s.wait_for(lambda: s.word(0x801CDE5C) == 6, 20, "Undercover screen")
        s.fe_press("up", gap=0.5)                    # row 0 -> up = the last row, 'Select Mission'
        s.fe_press("cross"); time.sleep(1.5)
        s.wait_city_list()
        s.cursor_to(1, "Driver 2 Missions")
        title = s.word(PAGE_TITLE)
        s.fe_press("cross", gap=1.0); time.sleep(1)
        t0 = time.time()
        while time.time() - t0 < 10 and s.word(PAGE_TITLE) == title:
            time.sleep(0.2)
        s.check("Select Mission > Driver 2 Missions: the first mission page", s.word(PAGE_TITLE) != title,
                "title ptr %08x" % s.word(PAGE_TITLE))
    for k in range(pi):                              # mission page 1 -> 'More missions' ...
        s.cursor_to(len(pages[k]), "More missions", timeout=90)   # U2-A: loaded host
        title = s.word(PAGE_TITLE)
        s.fe_press("cross", gap=1.0); time.sleep(1)
        t0 = time.time()
        while time.time() - t0 < 10 and s.word(PAGE_TITLE) == title:
            time.sleep(0.2)
    s.cursor_to(row, "mission %d" % n, timeout=90)
    s.record("mission page", detail="page %d row %d" % (pi, row))
    s.screenshot("mission_select")
    if not confirm:
        return
    for _ in range(3):                                   # a lost press under host load: press again while the list is up
        s.fe_press("cross"); time.sleep(3)
        if s.wait_for(lambda: s.in_level() or s.word(0x801CDE5C) != 2, 8, "mission row confirmed", fail=False):
            break
    fe = lambda: s.in_frontend() or not s.in_level()       # (gInFrontend is 0 until the first level ends; the position is not
    if _E.get("CHI_C561") == "1" and fe() and s.wait_for(lambda: s.word(0x801CDE5C) == 6, 10, "C561 car list", fail=False):   # cleared)
        time.sleep(1.5)                                   # C561 (#189): the car list, on the mission's own car
        car = int(_E.get("C561_CAR", "0"))                # 0 = the mission's car; N = index row N - 1 via the runner picker
        if car:
            s._car_pick_raw(car, None, s.car_groups(None)) if _E.get("CHI_C560") == "1" else s._car_pick(car, None)
        else:
            s.fe_press("cross", gap=1.0); s.fe_press("cross")
        s.record("C561 car", detail="car %d" % car)


def start(s):
    if _E.get("BOT_INV") == "1":                     # bot measurement aid: INVINCIBILITY only (crashes do not end the drive)
        poke(s, 0x8009681C, 1)
    if MINIS:                                        # C272: MINIS (Driver 1's cheat word 0x8009D8E0)
        poke(s, 0x8009D8E0, 1)
    if CHEATS:                                       # cheat words as the Cheats screen leaves them (C252 WORDS)
        for a, v in ((0x8009681C, 1), (0x800937D4, 1), (0x800933CC, 1)):   # INVINCIBILITY, LOW POLY, SUPER SPEED
            poke(s, a, v)
    if MENU:
        menu_mission(s, MISSION)
    elif BOT and RACE and MISSION in (2, 3, 4, 6):
        # #87: chases start at core frame 1 and Session.menu sleeps 3 s after the level is in: the bot lost the chase
        # before it drove. Same menu path, without the sleeps once the level runs (a shim for the session module's time)
        import runner.session as _sm
        real = _sm.time

        class _T:
            def __getattr__(self, k):
                return getattr(real, k)

            def sleep(self, d):
                if d >= 2.5 and s.in_level():
                    return
                real.sleep(d)
        _sm.time = _T()
        try:
            s.menu("take_a_ride/chicago")
        finally:
            _sm.time = real
    else:
        s.menu("take_a_ride/chicago")
    s.wait_for(s.in_level, 120, "in level")
    if BOT and RACE and MISSION in (2, 3, 4) and _E.get("BOT_EARLY") == "1":   # #87 (off: blind throttle crashed at the start) (the cutscene before it is not
        s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << 14)))   # ported): throttle at once, the bot steers later
    elif not (BOT and RACE and MISSION in (2, 3, 4, 6)):         # (chases: the bot at once)
        time.sleep(2)
    s.record("status words", detail="ptr %08x" % s.word(U2_PTR))
    try:
        st = status(s); s.record("status", detail=str(st))
    except Exception as e:
        s.record("status read", ok=False, detail="%s: %s" % (type(e).__name__, e))
    # #79: a pad-free chase mission (FAIL=timer) can be lost before the first read (the chase car is ~15900 away in ~6 s)
    wait_state(s, lambda st: (st["state"] == 1 or (FAIL and st["state"] >= 1)) and st["mission"] == MISSION, 30, "mission %d running" % MISSION)
    st = status(s)
    s.record("mission start", detail=str({k: st[k] for k in ("timer", "msg", "ptype", "px", "pz")}))
    return st


def logic_m1(s):
    # #79: the core's first frames (the on-foot start lands at core frame 2; a fast read saw frame 0 / 1 = in the car)
    wait_state(s, lambda st: st["frame"] >= 5, INTRO, "core frame 5")
    st = status(s)
    s.check("on-foot start", st["ptype"] == 2, "player type %d" % st["ptype"])
    s.check("first message", messages(s)[:1] == ["Get into a car."], repr(messages(s)[:3]))
    s.check("timer 30 s", st["timer"] * 30 + st["frame"] // 1 >= 29 * 30, "timer %d at frame %d" % (st["timer"], st["frame"]))
    s.screenshot("start")
    wait_state(s, lambda st: target(s, st, 0)[6] > 0, 15, "car target 0 created")
    k = target(s, status(s), 0)[6]
    s.record("car 0 target", detail="car %d at %s rec %s" % (k, [s32(s.word(CAR0 + k * CARSZ + o)) for o in (0x18, 0x1C, 0x20)],
                                                       list(s.ram(REC + 0x50 * (k - 1), 0x12))))
    t_before = status(s)["timer"]
    to_door(s, k)
    wait_state(s, lambda st: st["done"] & 1, 15, "got into car 0")
    s.screenshot("message_get_to_jones")
    st = status(s)
    s.check("into the car", st["ptype"] == 1, str(st))
    if CHEATS:                                           # INVINCIBILITY acts in the mission car: damage is repaired
        mx = s.word(0x80096E7C) & 0xFFFF
        poke(s, CAR0 + 0x17C, (s.word(CAR0 + 0x17C) & 0xFFFF0000) | (mx // 2))
        time.sleep(0.5)
        s.check("invincibility repairs the mission car", (s.word(CAR0 + 0x17C) & 0xFFFF) == 0, "damage %d of %d" % (s.word(CAR0 + 0x17C) & 0xFFFF, mx))
    s.wait_for(lambda: "Get to Jones." in messages(s), 10, "message 'Get to Jones.'")
    s.check("timer +150", 120 <= status(s)["timer"] <= 180 and status(s)["timer"] > t_before + 100,
            "timer %d -> %d (150 s added to what was left; the game runs while the runner presses)" % (t_before, status(s)["timer"]))
    s.screenshot("in_car")
    t3 = target(s, status(s), 3)
    t2 = target(s, status(s), 2)                         # Jones' car (not created yet: its script data)

    def pose_near_jones(k):                              # on Jones' street, behind / ahead of his car, along its heading
        d = (-1500, 1500, -3000, 3000)[k % 4]
        a = 2 * math.pi * (t2[5] & 4095) / 4096.0
        x, z = d2_to_d1(s, int(t2[3] + d * math.sin(a)), int(t2[4] + d * math.cos(a)))
        s.pose(x, z, t2[5] & 4095)
    pose_near_jones(0)
    s.wait_for(lambda: "Get into Jones' car." in messages(s), 20, "message 'Get into Jones' car.'")
    wait_state(s, lambda st: target(s, st, 2)[6] > 0, 20, "Jones' car created")
    s.screenshot("near_jones")
    for k in range(4):                                   # Driver 2's exit (C204: UP + TRIANGLE); a press lost under load: again;
        tap2(s, ("up", "triangle"), 4)                   # both doors blocked (C204 begin_exit): the car is posed elsewhere
        if s.wait_for(lambda: (status(s) or {}).get("ptype") == 2, 4, "on foot again", fail=False):
            break
        st_ = status(s) or {}
        s.record("exit try", detail="status %s frame %s ptype %s fc %d" % (st_.get("state"), st_.get("frame"), st_.get("ptype"), s.word(FC)))
        if k in (1, 2):
            pose_near_jones(k)
    wait_state(s, lambda st: st["ptype"] == 2, 6, "on foot again")
    time.sleep(2.5)                                     # the get-out animation ends
    k2 = target(s, status(s), 2)[6]
    to_door(s, k2)
    wait_state(s, lambda st: st["state"] in (3, 5), 20, "mission complete")
    st = status(s)
    seq = messages(s)
    s.check("message sequence", seq[:4] == ["Get into a car.", "Get to Jones.", "Get into Jones' car.",
                                            "Well done, the witness is still here."], repr(seq))
    s.record("margin", detail="timer left %d s (logic tier: posed, not driven)" % st["timer"])
    s.screenshot("complete")
    wait_state(s, lambda st: st["state"] == 5, 15, "end (Driver 1's end of the game)")
    s.wait_for(lambda: s.word(EXIT) != 0 or not s.in_level(), 20, "Driver 1 game over")
    time.sleep(3)
    s.screenshot("end_menu")
    return st


# ---- #77: generic logic tier (missions other than M1) -------------------------------------------------------------
# steps per mission (Driver 2 script order; target indices = MS_TARGET slots, devtools/u2/disasm.py N):
#   ("getin", i)  wait for car target i, Tanner at its door (test aid) + TRIANGLE -> in it
#   ("pose", i)   the player (car / Tanner) posed on point target i -> its done bit
#   ("nocops",)   test aid: felony 0 + no pursuit (Driver 2's 'lose the tail' = no cops in pursuit)
#   ("locked",)   UP + TRIANGLE must NOT get him out (SetDoorsLocked)
LOGIC = {
    5: [("nocops",), ("pose", 2), ("nocops",), ("pose", 3)],
    7: [("getin", 8), ("locked",), ("pose", 15), ("pose", 14)],
    9: [("pose", 0), ("nocops",), ("pose", 1)],
}
FIRST_MSG = {5: "Get to your apartment. No tail.", 7: "Escape from the compound.", 9: "Get to the train."}
LAST_MSG = {5: "Well done, you made it back.", 7: "Well done you escaped.", 9: "Well done, you made the train."}
FELONY, PURSUIT = 0x80097708, 0x8009770C


def hdr(s, st=None):
    st = st or status(s)
    data = s.word(st["base"] + 0xD0)
    return struct.unpack("<33i", s.ram(data, 132))


def nocops(s):
    for _ in range(6):
        poke(s, FELONY, 0); poke(s, PURSUIT, 0)
        time.sleep(0.3)


def sabotage(s):
    """#407 negative control, U2_SABOTAGE=1 (never in a real run): the mission is made to fail by its own death rule once, then the
    test goes on as usual and must say FAIL. The car is wrecked and Tanner counts as stuck in it (C613D2's test aid, status +0xC8 =
    0x5A: a wrecked car alone fails no mission = Driver 2's rule, REDRIVER2 mission.c HandleGameOver / TannerStuckInCar)."""
    if _E.get("U2_SABOTAGE") != "1" or getattr(s, "_u2_sabotaged", False):
        return
    s._u2_sabotaged = True
    wait_state(s, lambda st: st["frame"] >= 5, INTRO, "core frame 5 (after the played intro)")
    mx = s.word(0x80096E7C) & 0xFFFF
    poke(s, status(s)["base"] + 0xC8, 0x5A)
    for _ in range(3):
        poke(s, CAR0 + 0x17C, (s.word(CAR0 + 0x17C) & 0xFFFF0000) | mx)
        time.sleep(0.3)
    s.wait_for(lambda: (status(s) or {}).get("state", 1) != 1, 30, "SABOTAGE: the mission failed", fail=False)
    s.record("SABOTAGE", detail="this run must FAIL: %s %s" % ({k: (status(s) or {}).get(k) for k in ("state", "reason", "done")}, messages(s)[-2:]))


def pose_target(s, i):
    sabotage(s)
    t = target(s, status(s), i)
    x, z = d2_to_d1(s, t[3], t[4])
    s.pose(x, z, 0)


def in_target_already(s, i, wait=3.0):
    """#407: another car picked on the mission's car list (C561R) = the own car stands where the on-foot start puts Tanner and
    he gets in by himself during the intro: car target i then follows the player (slot 24 -> 0)"""
    ok = s.wait_for(lambda: (status(s) or {}).get("ptype") == 1 and target(s, status(s), i)[6] == 0, wait,
                    "already in car target %d (the picked car)" % i, fail=False)
    return bool(ok)


def getin_target(s, i):
    wait_state(s, lambda st: target(s, st, i)[6] > 0 or (st["ptype"] == 1 and target(s, st, i)[6] == 0), 30, "car target %d there" % i)
    if target(s, status(s), i)[6] in (0, 24) and in_target_already(s, i):
        return 0
    wait_state(s, lambda st: target(s, st, i)[6] > 0, 30, "car target %d created" % i)
    k = target(s, status(s), i)[6]
    for q in range(3):
        to_door(s, k, (80, 320, 660)[q])             # (#407: the own car can be a long one: its door window sits further forward)
        if s.wait_for(lambda: (status(s) or {}).get("ptype") == 1, 8, "into car target %d (car %d)" % (i, k), fail=False):
            return k
    wait_state(s, lambda st: st["ptype"] == 1, 5, "into car target %d" % i)
    return k


def logic_generic(s, retry_run=False):
    wait_state(s, lambda st: st["frame"] >= 5, INTRO, "core frame 5")   # #79: the on-foot start lands at core frame 2
    st = status(s); h = hdr(s, st)
    foot = bool(h[8] & 2)
    k0 = 0
    s.check("start type", st["ptype"] == (2 if foot else 1), "player type %d, header on foot %s" % (st["ptype"], foot))
    s.wait_for(lambda: FIRST_MSG.get(MISSION, "") in messages(s, MSG0[0]), 15, "first message", fail=False)
    s.screenshot("start")
    for step in LOGIC[MISSION]:
        if step[0] == "getin":
            getin_target(s, step[1])
        elif step[0] == "pose":
            pose_target(s, step[1])
            wait_state(s, lambda st: st["done"] & (1 << step[1]) or st["state"] != 1, 20, "target %d done" % step[1])
        elif step[0] == "nocops":
            nocops(s)
        elif step[0] == "locked":
            tap2(s, ("up", "triangle"), 4)
            time.sleep(3)
            s.check("doors locked: no getting out", (status(s) or {}).get("ptype") == 1, str(status(s)))
        s.record("step", detail="%s -> %s" % (step, {k: (status(s) or {}).get(k) for k in ("state", "done", "timer", "ptype")}))
    wait_state(s, lambda st: st["state"] in (3, 5), 30, "mission complete")
    st = status(s)
    seq = messages(s, MSG0[0])
    s.check("message sequence", seq[:1] == [FIRST_MSG[MISSION]] and LAST_MSG[MISSION] in seq, repr(seq))
    s.record("margin", detail="timer left %d s (logic tier: posed, not driven)" % st["timer"])
    s.screenshot("complete")
    wait_state(s, lambda st: st["state"] == 5, 15, "end (Driver 1's end of the game)")
    s.wait_for(lambda: s.word(EXIT) != 0, 20, "Driver 1 game over")
    time.sleep(3)
    s.screenshot("end_menu")
    return st


MSG0 = [0]


def fail_path(s):
    wait_state(s, lambda st: st["frame"] >= 5, INTRO, "core frame 5")   # #79: an on-foot start lands at core frame 2
    if FAIL == "timer":
        wait_state(s, lambda st: st["state"] in (2, 4), 45 if MISSION == 1 else 150, "out of time")
        st = status(s)
        tm = {1: "Too late the witness has left.", 9: "Mission failed,  you are too late."}.get(MISSION, "Out of time")
        if MISSION in (2, 4, 6):                         # #79: standing still in a chase = the chase car gets too far
            s.check("fail reason: lost him (chase, D2 TAIL_TOOFAR)", st["reason"] == 4 and any("lost" in m_ for m_ in messages(s)),
                    str(st) + " " + repr(messages(s)) + " chase " + str(chase_status(s)))
        elif MISSION == 3 and _E.get("CHI_U2_TRAIN", "1") != "0":   # #87: the mission train (event target T1) leaves:
            s.check("fail reason: lost the train (event target, > 30000)", st["reason"] == 4   # standing = 'Failed, you lost him.'
                    and "Failed, you lost him." in messages(s), str(st) + " " + repr(messages(s)))
        else:
            # #144: M17 'Failed you are too late, Jericho has left.', M35 'Too late. Mission failed.' ...: reason 1 is the check
            s.check("fail reason time", st["reason"] == 1, str(st) + " " + repr(messages(s)) + " (expected text " + repr(tm) + ")")
    elif FAIL == "wreck":
        if (status(s) or {}).get("ptype") == 2:          # on foot: into the mission's first car (M1 T0, M7 T8)
            getin_target(s, {1: 0, 7: 8}.get(MISSION, 0))
        wait_state(s, lambda st: st["ptype"] == 1, 15, "in a car")
        mx = s.word(0x80096E7C) & 0xFFFF
        for _ in range(3):
            poke(s, CAR0 + 0x17C, (s.word(CAR0 + 0x17C) & 0xFFFF0000) | mx)
            time.sleep(0.3)
        wait_state(s, lambda st: st["state"] in (2, 4), 20, "wrecked")
        st = status(s)
        # #144: each mission says its own MISSIONS.BLK string ('You wrecked your vehicle.', "Your vehicle's wrecked(.)", 'You have smashed
        # the car up.', ...): the core's reason (2 wrecked / 4 message failure) is the check, the string is recorded
        s.check("fail reason wreck", st["reason"] in (2, 4) and len(messages(s)) >= 1, str(st) + " " + repr(messages(s)))
    elif FAIL == "drown":
        # in the target car to Chicago's Take a Ride start (C156: D1 165929, -380741, heading 0 = facing the lake) and on
        # into the water: Driver 1's / C236's deep-water end -> Driver 2's death message
        if (status(s) or {}).get("ptype") == 2:
            getin_target(s, {1: 0, 7: 8}.get(MISSION, 0))
        wait_state(s, lambda st: st["ptype"] == 1, 15, "in a car")
        if MISSION != 1:                                 # #77: felony missions: no cops ramming the car on its way in
            nocops(s); poke(s, 0x80097760, 0)
        # #87: the old D1 spot (165929, -380741) no longer reaches water on the probe-45 levels; offline search
        # (devtest/infra87/water2.py: Driver 2's surface + collision boxes) from #76's drown point D2 (10808, -176920):
        # D2 (9333, -193771) heading 5 deg = 4500 of open land, then the lake
        wx, wz = d2_to_d1(s, 9333, -193771)
        s.pose(wx, wz, math.radians(5))
        s.drive(12 if MISSION == 1 else 20, on_tick=lambda ss: (status(ss) or {}).get("state", 1) != 1)
        s.record("drive into the lake", detail=str(status(s)))
        wait_state(s, lambda st: st["state"] in (2, 4), 30, "drowned")
        st = status(s)
        s.check("fail reason drown", st["reason"] in (2, 3) and any(m in ("You drowned.", "You wrecked your vehicle.") for m in messages(s)),
                str(st) + " " + repr(messages(s)))
    s.screenshot("failed_" + FAIL)
    # the end: the core's own (state 4) or Driver 1 ended the game itself first (wreck / drowning: its game loop stops)
    s.wait_for(lambda: (status(s) or {}).get("state") == 4 or s.word(EXIT) != 0, 20, "end")
    s.wait_for(lambda: s.word(EXIT) != 0 or not s.in_level(), 20, "Driver 1 game over")
    time.sleep(3)
    s.screenshot("end_menu")


def retry(s):
    """Driver 1's game over menu (Film Director, Quick Replay, Save Replay, Play Again, Exit; cursor on the first row):
    'Play Again' = Retry -> the level restarts, the mission parse re-arms it, it runs clean again"""
    f0 = status(s)["frame"]
    for _ in range(3):
        s.press("down", gap=0.6)
    s.screenshot("retry_row")
    s.press("cross", gap=2.0)
    wait_state(s, lambda st: st["state"] == 1 and st["frame"] < f0 and st["frame"] < 900, 90, "mission restarted")
    wait_state(s, lambda st: st["frame"] >= 5, INTRO, "core frame 5 after the restart")   # #79 (as logic_m1)
    st = status(s)
    foot = bool(hdr(s, st)[8] & 2)
    s.check("retry clean", st["done"] == 0 and st["ptype"] == (2 if foot else 1) and (st["timer"] >= 0) == (U2_HDR_TIMER(hdr(s, st)) != 0), str(st))
    s.record("retry", detail="frame %d -> %d" % (f0, st["frame"]))


def golden(s):
    """the winning run as a Driver 1 Quick Replay (game over menu row 2): the replay re-runs the mission core from the
    recorded pad and must reach 'complete' at the same core frame, every car bit-exact (CHI_C190_FLOG per-frame hashes)"""
    f_rec = s.word(FC)
    s.press("down", hold=0.25, gap=0.6)
    s.press("cross", hold=0.25, gap=1.0)
    s.press("left", hold=0.25, gap=0.6); s.press("cross", hold=0.25, gap=0.3)   # "Are You Sure?" -> Yes (as c190)
    s.wait_for(lambda: s.word(FC) < 100, 40, "replay restarted")
    # #78: the replay's level load can take longer than the 2 s 'frame counter still' rule below (host load): wait for the
    # replay to run first (M7: the check ended at frame 3)
    s.wait_for(lambda: s.word(FC) > 60, 90, "replay running")
    last = 0; still = 0; t = time.time()
    while time.time() - t < 240:
        f = s.word(FC)
        if f == last:
            still += 1
            if still > 40:
                break
        else:
            still = 0; last = f
        time.sleep(0.05)
    s.screenshot("replay_end")
    done = [l for l in u2_log(s) if " complete 0 0" in l or (" failed " in l and "mission" not in l)]
    s.check("replay reaches the same end at the live core frame", len(done) >= 2 and done[-1].split()[2:] == done[-2].split()[2:], repr(done[-2:]))
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs else str(s.copy_dir / "run.log")
    runs = [[]]; lastf = -1
    for l in open(src, errors="replace"):
        if "C190F " not in l:
            continue
        l = l.split("C190F ", 1)[1].split(); f = int(l[0][1:])
        if f < lastf:
            runs.append([])
        lastf = f; runs[-1].append((f, l))
    if len(runs) < 2:
        s.check("golden: live run + replay logged", False, "%d runs" % len(runs)); return
    live, rep = dict(runs[-2]), dict(runs[-1])
    common = sorted(set(live) & set(rep))
    diff = [f for f in common if live[f][1:] != rep[f][1:]]
    s.check("golden replay bit-exact", not diff and len(common) > 0.9 * len(live),
            "%d common frames, %d differ, first %s" % (len(common), len(diff), diff[:1]))
    s.check("golden replay reaches the recorded end", last >= f_rec - 30, "last %d recorded %d" % (last, f_rec))


def bot_drive(s, goal_pred, wps_d1, limit_s):
    """the bot's steering autopilot: throttle (cross), steer toward the next waypoint by the movement direction, brake
    (square) into sharp turns, reverse when stuck; returns (seconds, distance driven in D1 units)"""
    BTN = {"cross": 14, "square": 15, "left": 7, "right": 5}
    t0 = time.time(); last = s.pos(); dist = 0.0; stuck = rev = 0; i = 1
    while time.time() - t0 < limit_s:
        st = status(s)
        if st and goal_pred(st):
            break
        p = s.pos(); mvx, mvz = p[0] - last[0], p[2] - last[2]; spd = math.hypot(mvx, mvz); last = p; dist += spd
        while i < len(wps_d1) - 1 and math.hypot(wps_d1[i][0] - p[0], wps_d1[i][1] - p[2]) < 1600:
            i += 1
        for j in range(i + 1, min(i + 6, len(wps_d1))):   # a later waypoint already nearer: skip ahead
            if math.hypot(wps_d1[j][0] - p[0], wps_d1[j][1] - p[2]) < math.hypot(wps_d1[i][0] - p[0], wps_d1[i][1] - p[2]):
                i = j
        tx, tz = wps_d1[i]
        want = math.atan2(tx - p[0], tz - p[2])
        stuck = stuck + 1 if spd < 25 else 0
        m = 0xFFFF & ~(1 << BTN["cross"])
        if rev:
            m = 0xFFFF & ~(1 << BTN["square"]); rev -= 1
        elif stuck > 12:
            rev = 8; stuck = 0
        elif spd > 30:
            err = (math.atan2(mvx, mvz) - want + math.pi) % (2 * math.pi) - math.pi
            if abs(err) > math.radians(6):
                m &= ~(1 << BTN["left" if err > 0 else "right"])
            if abs(err) > math.radians(35) and spd > 150:      # brake into a turn
                m = (m | (1 << BTN["cross"])) & ~(1 << BTN["square"])
        s.d.cmd("set_input", buttons="0x%04X" % m)
        time.sleep(0.1)
    s.release()
    return time.time() - t0, dist


def bot_m1(s):
    """#76: M1 finished by real driving, pad only (devtools/u2/autopilot.py; windowed copy DT_WINDOWED=1): Tanner runs to
    the target car's door and gets in (TRIANGLE), the pilot drives Driver 2's road route to Jones, stops, gets out
    (UP + TRIANGLE), runs to Jones' car door and gets in. No pose, no test aid. Margins = timer left at Jones and at the end."""
    import importlib.util
    spec = importlib.util.spec_from_file_location("u2autopilot", str(Path(__file__).resolve().parents[2] / "u2" / "autopilot.py"))
    ap = importlib.util.module_from_spec(spec); spec.loader.exec_module(ap)
    pl = ap.Pilot(s, log=lambda st, d: s.record(st, detail=d))
    pl.in_car = lambda: (status(s) or {}).get("ptype") == 1
    wait_state(s, lambda st: target(s, st, 0)[6] > 0, 15, "car target 0 created")
    st = status(s); f_start = st["frame"]
    k0 = target(s, st, 0)[6]
    s.record("leg 1", detail="on foot to car %d, timer %d s" % (k0, st["timer"]))
    ok = pl.get_in(k0)
    st = status(s)
    s.check("walked to the target car and got in (pad)", ok and st["ptype"] == 1,
            "ptype %d timer %d s, %.1f game s on foot" % (st["ptype"], st["timer"], (st["frame"] - f_start) / 30.0))
    if not ok:
        return False
    s.wait_for(lambda: "Get to Jones." in messages(s), 10, "message 'Get to Jones.'")
    st = status(s); f0 = st["frame"]
    t3 = target(s, st, 3)
    if ROUTE.get("thread"):
        ROUTE["thread"].join()
    if ROUTE.get("wps"):
        wps, length = ROUTE["wps"], ROUTE["length"]
    else:                                            # no lead file: built now (costs mission time)
        wps, length = ap.dense_route("chicago", (st["px"], st["pz"]), (t3[3], t3[4]))
    conv = d2_to_d1_fn(s)
    wd1 = [conv(x, z) for x, z in wps]
    s.record("route", detail="%d points, %.0f D2 units (x1.32 = %.0f D1), timer %d s" % (len(wps), length, length * 1.32, status(s)["timer"]))
    cnt = [0]

    def at_jones():
        cnt[0] += 1
        if cnt[0] % 4:
            return False
        st_ = status(s) or {}
        return bool(st_.get("done", 0) & 8) or st_.get("state", 1) != 1
    secs, dist, why = race_or_drive(pl, ap, wd1, at_jones, float(_E.get("BOT_LIMIT", "480")), lanes=ROUTE.get("lanes"))
    st = status(s)
    arrived = bool(st["done"] & 8) and st["state"] == 1
    s.check("bot drove to Jones", arrived, "%s after %.1f game s, %.0f D1 driven, timer left %d s, state %d, stats %s"
            % (why, secs, dist, st["timer"], st["state"], pl.stats))
    s.record("margin", detail="timer left %d s at Jones (TIMESCALE %s)" % (st["timer"], _E.get("CHI_U2_TIMESCALE", "1.0")))
    s.screenshot("bot_arrived")
    if not arrived:
        return False
    # on to Jones' car (created with 'Get into Jones' car.'; T3's radius is ~15k D1 wide): follow the route at a walking
    # car's pace until 1500 from it, then stop, get out (Driver 2: UP + TRIANGLE at rest), run to its door and get in
    wait_state(s, lambda st: target(s, st, 2)[6] > 0, 20, "Jones' car created")
    k2 = target(s, status(s), 2)[6]

    stuck0 = pl.stats["stuck"]

    def near_k2():                                   # near it, or the first time the pilot is stuck: get out there
        sn = pl.snap()
        x, _y, z, _h = sn.car(0); cx, _cy, cz, _ch = sn.car(k2)
        return math.hypot(cx - x, cz - z) < (900 if RACE else 2500) or pl.stats["stuck"] > stuck0 or (status(s) or {}).get("state", 1) != 1
    jx, _jy, jz, _jh = pl.car(k2)
    tail = list(wd1) + [(jx, jz)]
    if RACE:                                         # #87: on at speed, braking so it stops ~1200 short of Jones' car
        x0, _y0, z0, _h0 = pl.car(0)
        i0 = min(range(len(tail)), key=lambda q: math.dist(tail[q], (x0, z0)))
        rl = list(ROUTE.get("lanes") or []) + [0]                        # the route's lanes (a parked mission car in
        tlanes = [rl[i0] if i0 < len(rl) else 0] + rl[i0 + 1:len(tail)]   # the lane: round it, not crawl behind it)
        tail = [(x0, z0)] + tail[i0 + 1:]
        cum = [0.0]
        for q in range(len(tail) - 1):
            cum.append(cum[-1] + math.dist(tail[q], tail[q + 1]))
        # the route ends at T3's point on the road beside Jones' car (774 D1 from it): stop there (the last point of the
        # route list is Jones' car itself: dropped), Tanner walks the rest
        tail, cum = tail[:-1], cum[:-1]
        if len(tail) < 2:
            tail, cum = [(x0, z0), (jx, jz)], [0.0, math.dist((x0, z0), (jx, jz))]
        vm = [max(250.0, math.sqrt(2 * 3500.0 * max(0.0, cum[-1] - c))) for c in cum]
        lanes = (tlanes + [0] * len(tail))[:len(tail)]
        secs2, _d2, why2 = race_or_drive(pl, ap, tail, near_k2, 40.0, vmax=vm, lanes=lanes, oncoming=True)   # (round T1)
    else:
        secs2, _d2, why2 = pl.drive(tail, near_k2, timeout=40.0, v_top=2600.0, goal_every=2)
    s.record("to Jones' car", detail="%s after %.1f game s" % (why2, secs2))
    pl.press(ap.mask("square"))
    t = time.time(); last = None
    while time.time() - t < 6:
        x, _y, z, _h = pl.car(0)
        if last and math.hypot(x - last[0], z - last[1]) < 3:
            break
        last = (x, z); time.sleep(0.1)
    pl.press(0xFFFF)
    time.sleep(0.3)
    for k in range(6):
        pl.tap(["up", "triangle"], 4)
        if s.wait_for(lambda: (status(s) or {}).get("ptype") == 2, 4, "on foot again", fail=False):   # (the exit takes > 1.5 s)
            break
    time.sleep(1.0 if RACE else 2.5)
    ok = pl.get_in(k2, first_side=-1 if RACE else None)   # #87: Jones' car stands against a wall: its street side (-1) first
    wait_state(s, lambda st: st["state"] in (3, 5), 20, "mission complete")
    st = status(s)
    seq = messages(s)
    s.check("bot finished M1 (pad only)", ok and st["state"] in (3, 5) and seq[:4] == ["Get into a car.", "Get to Jones.",
            "Get into Jones' car.", "Well done, the witness is still here."], "%s %s" % (st, seq))
    s.record("margin", detail="timer left %d s at the end (TIMESCALE %s), %.1f game s in all"
             % (st["timer"], _E.get("CHI_U2_TIMESCALE", "1.0"), (st["frame"] - f_start) / 30.0))
    s.screenshot("bot_complete")
    wait_state(s, lambda st: st["state"] == 5, 15, "end (Driver 1's end of the game)")
    s.wait_for(lambda: s.word(EXIT) != 0 or not s.in_level(), 20, "Driver 1 game over")
    time.sleep(3)
    s.screenshot("end_menu")
    return True


COPW = {"power 97700": 0x80097700, "speed 97740": 0x80097740, "autoPow C4C7C": 0x800C4C7C, "autoSpd C4C80": 0x800C4C80,
        "diff 96870": 0x80096870, "felony": 0x80097708, "pursuit": 0x8009770C, "cap": 0x80097760}


def cop_words(s, what):
    """#78: Driver 1's cop control words = Driver 2's (cop_ai.c CopControl1): 0x80097700 gCopMaxPowerScale, 0x80097740
    gCopDesiredSpeedScale, [0x800C4C7C] / [0x800C4C80] gCopData.autoMaxPowerScaleLimit / autoDesiredSpeedScaleLimit,
    0x80096870 gCopDifficultyLevel; felony 0x80097708, pursuit 0x8009770C, cop cap 0x80097760 (maxCopCars)"""
    s.record("cops", detail="%s: %s, damage %d" % (what, ", ".join("%s %d" % (k, struct.unpack("<i", struct.pack("<I", s.word(a)))[0])
                                                         for k, a in COPW.items()), s.word(CAR0 + 0x17C) & 0xFFFF))


def bot_points(s):
    """#77: pad-only autopilot for the 'get a car (on foot) + drive to point targets' missions (M5, M7, M9): Tanner runs to
    the lead file's car target and gets in, then the pilot drives the lead route (devtools/u2/m<N>_lead.json: route_from,
    via, route_to; Driver 2's road graph, built while the game boots) until the mission completes / fails / times out.
    Margins: the timer left at the end."""
    import importlib.util
    spec = importlib.util.spec_from_file_location("u2autopilot", str(Path(__file__).resolve().parents[2] / "u2" / "autopilot.py"))
    ap = importlib.util.module_from_spec(spec); spec.loader.exec_module(ap)
    lead = json.loads((Path(__file__).resolve().parents[2] / "u2" / ("m%d_lead.json" % MISSION)).read_text(encoding="utf-8"))
    pl = ap.Pilot(s, log=lambda st, d: s.record(st, detail=d))
    pl.in_car = lambda: (status(s) or {}).get("ptype") == 1
    wait_state(s, lambda st: st["ptype"] in (1, 2) and st["frame"] > 10 and (st["px"] or st["pz"]), 30, "player known")
    st = status(s); f_start = st["frame"]
    if st["ptype"] == 2:
        ci = lead["car_target"]
        wait_state(s, lambda st: target(s, st, ci)[6] > 0, 20, "car target %d created" % ci)
        k = target(s, status(s), ci)[6]
        ok = pl.get_in(k, first_side=lead.get("door_side"))
        st = status(s)
        s.check("walked to the car and got in (pad)", ok and st["ptype"] == 1, "car %d, ptype %d, timer %d s, %.1f game s on foot"
                % (k, st["ptype"], st["timer"], (st["frame"] - f_start) / 30.0))
        if not ok:
            return False
    if ROUTE.get("thread"):
        ROUTE["thread"].join()
    wps, length = ROUTE["wps"], ROUTE["length"]
    conv = d2_to_d1_fn(s)
    wd1 = [conv(x, z) for x, z in wps]
    s.record("route", detail="%d points, %.0f D2 units (x1.32 = %.0f D1), timer %d s" % (len(wps), length, length * 1.32, status(s)["timer"]))
    cnt = [0]

    def goal():
        cnt[0] += 1
        if cnt[0] % 4:
            return False
        st_ = status(s) or {}
        if cnt[0] % 40 == 0:                             # ~every 16 game s: cop words, pursuit, own damage
            cop_words(s, "cops at f%d" % st_.get("frame", 0))
        return st_.get("state", 1) != 1
    vmax = None
    if ROUTE.get("slow"):                        # #78: the off-road lead-in at <= OFFROAD_V D1 units / s
        vmax = [None] * len(wd1)
        for a_, b_, v_ in ROUTE["slow"]:                     # a leg's own "v" (open ground) or OFFROAD_V
            for q in range(a_, min(b_ + 1, len(wd1))):
                vmax[q] = float(v_ or _E.get("OFFROAD_V", "2600"))
    for m_ in ROUTE.get("log", []):
        s.record("offroad", detail=m_)
    cop_words(s, "cops at the drive start")
    secs, dist, why = race_or_drive(pl, ap, wd1, goal, float(_E.get("BOT_LIMIT", "480")), vmax=vmax, lanes=ROUTE.get("lanes"),
                                    vcap_fn=train_pace(s, conv) if MISSION == 3 else None)
    pl.press(ap.mask("square")); time.sleep(1.0); pl.press(0xFFFF)
    if (status(s) or {}).get("state", 1) == 1:                   # at the end of the route: wait for the core a little
        s.wait_for(lambda: (status(s) or {}).get("state", 1) != 1, 20, "mission end at the route's end", fail=False)
    st = status(s)
    done = st["state"] in (3, 5)
    s.check("bot finished M%d (pad only)" % MISSION, done, "%s after %.1f game s, %.0f D1 driven, state %d reason %d, timer left %d s, done %#x, msgs %s, stats %s"
            % (why, secs, dist, st["state"], st["reason"], st["timer"], st["done"], messages(s), pl.stats))
    s.record("margin", detail="timer left %d s at the end (TIMESCALE %s), %.1f game s in all"
             % (st["timer"], _E.get("CHI_U2_TIMESCALE", "1.0"), (st["frame"] - f_start) / 30.0))
    s.screenshot("bot_end")
    if not done:
        return False
    wait_state(s, lambda st: st["state"] == 5, 15, "end (Driver 1's end of the game)")
    s.wait_for(lambda: s.word(EXIT) != 0, 20, "Driver 1 game over")
    time.sleep(3)
    s.screenshot("end_menu")
    return True


def chase_status(s, st=None):
    """#79: the chase stream car (status +0xD4 / +0xD8): state (0 none, 1 running, 2 released, -1 no stream), CUT sub,
    Driver 1 slot, sim frames, the chase target index"""
    st = st or status(s)
    w, w2 = s.word(st["base"] + 0xD4), s.word(st["base"] + 0xD8)
    cs = w & 0xFF
    return dict(cs=cs - 256 if cs >= 128 else cs, sub=(w >> 8) & 0xFF, slot=(w >> 16) & 0xFF, frames=w2 & 0xFFFFFF, ct=w2 >> 24)


EL3 = [(-204500, 283420), (-158924, 283420), (-158924, 247580), (-123084, 247580), (-123084, 188624), (-158924, 188624),
       (-158924, 73520), (-138444, 73520), (-138444, 17200), (-124148, 17200), (-124148, -39120)]   # M3's train path (D2)


def train_pace(s, conv):
    """#87 M3: the mission train's engine = C240's first event record (the city-3 list 0x80089E84[3] -> record 0, +0x14 / +0x1C
    D1); both projected on the train's El path: ahead of it by more than 6000 D1 of path -> a speed cap (wait for it)"""
    el = [conv(x, z) for x, z in EL3]
    cum = [0.0]
    for a, b in zip(el, el[1:]):
        cum.append(cum[-1] + math.dist(a, b))

    def proj(p):
        best = (1e18, 0.0)
        for k, (a, b) in enumerate(zip(el, el[1:])):
            dx, dz = b[0] - a[0], b[1] - a[1]; L2 = dx * dx + dz * dz or 1.0
            u = max(0.0, min(1.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dz) / L2))
            d = math.hypot(p[0] - a[0] - u * dx, p[1] - a[1] - u * dz)
            if d < best[0]:
                best = (d, cum[k] + u * math.sqrt(L2))
        return best[1]
    cnt = [0, None]

    def cap(sn, x, z):
        cnt[0] += 1
        if cnt[0] % 6 == 1:
            lst = s.word(0x80089E84 + 12)                # (Driver 1's own records first: the first ELTRAIN one = train 0's engine)
            rec = 0
            if lst >> 24 == 0x80:
                for q in range(12):
                    r_ = s.word(lst + 4 * q)
                    if r_ >> 24 != 0x80:
                        break
                    if s.word(r_ + 0x28) & 0xFFFF == 1158:
                        rec = r_; break
            if rec >> 24 == 0x80:
                tx, tz = struct.unpack("<i", s.ram(rec + 0x14, 4))[0], struct.unpack("<i", s.ram(rec + 0x1C, 4))[0]
                cnt[1] = proj((x, z)) - proj((tx, tz))
        lead = cnt[1]
        if lead is None or lead < 6000.0:
            return None
        return max(1500.0, 7000.0 - (lead - 6000.0) * 0.5)
    return cap


def civ_car(s, pl, limit=12000.0, tries=40, all_=False):
    """#87: the nearest standing live car (not the chase stream car, speed < 60 D1/s over 4 frames) within `limit` of
    Tanner; waits up to `tries` reads for one (a car stopping at a junction)"""
    for _ in range(tries):
        cs = chase_status(s)
        sn = pl.snap()
        x, _y, z, _h = sn.car(0)
        found = []
        for k in sn.live_cars():
            if k == cs.get("slot"):
                continue
            o = CAR0 + k * CARSZ
            vx, _vy, vz = struct.unpack_from("<3i", sn.raw, o - FC + 0x40)
            cx, _cy, cz, _ch = sn.car(k)
            d = math.hypot(cx - x, cz - z)
            if math.hypot(vx, vz) / 4096 * 30 < 60 and d < limit:
                found.append((d, k))
        if found:
            found.sort()
            return [k for _d, k in found] if all_ else found[0][1]
        time.sleep(0.1)
    return None


def bot_chase(s):
    """#79: pad-only bot for the chase missions (M2 / M4 / M6): on foot -> into the HUD target's car; then follow the HUD
    target (a point: its spot; the chase stream car: its Driver 1 car along its own trail, devtools/u2/chase.py) until the
    mission ends. Margins: the trail gap (Driver 2 fails beyond TAIL_TOOFAR 15900 D2 = ~21000 D1) and the timer left."""
    import sys as _sys
    _sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "u2"))
    import autopilot as ap
    import chase as _ch  # noqa: F401  (Pilot.chase)
    pl = ap.Pilot(s, log=lambda st, d: s.record(st, detail=d))
    pl.in_car = lambda: (status(s) or {}).get("ptype") == 1
    wait_state(s, lambda st: st["ptype"] in (1, 2) and st["frame"] > 10 and (st["px"] or st["pz"]), 30, "player known")
    st = status(s); f_start = st["frame"]
    if st["ptype"] == 2:
        if RACE:                                     # #87: the chase target is no car to take (M6): the standing cars
            ks = civ_car(s, pl, all_=True)           # nearest first (C204 lets Tanner into a standing car), 2 sides each
            s.record("civ car", detail="cars %s" % ks)
            if not ks:
                s.check("a civilian car to take", False, "none standing within 12000"); return False
            ok, k = False, ks[0]
            for k in ks[:3]:
                ok = pl.get_in(k, tries=2)
                if ok:
                    break
        else:
            wait_state(s, lambda st: st["tgt"] >= 0 and target(s, st, st["tgt"])[0] == 2 and target(s, st, st["tgt"])[6] > 0, 30, "a car target to get in")
            st = status(s)
            k = target(s, st, st["tgt"])[6]
            ok = pl.get_in(k)
        st = status(s)
        s.check("walked to the car and got in (pad)", ok and st["ptype"] == 1, "car %d, ptype %d, timer %d s" % (k, st["ptype"], st["timer"]))
        if not ok:
            return False
    conv = d2_to_d1_fn(s)
    st0 = status(s)
    x1_0, z1_0 = s32(s.word(CAR0 + 0x18)), s32(s.word(CAR0 + 0x20))
    pl.d1_to_d2 = lambda x, z: (st0["px"] + (x - x1_0) / 1.32, st0["pz"] + (z - z1_0) / 1.32)   # (conv's inverse)
    if _E.get("BOT_STATIC", "1") != "0" and not RACE:        # #79: Driver 2's collision boxes for the local planner
        import offroad
        pl.planner = offroad.Planner(_E.get("U2_CITY", "chicago"), radius=150)
    info = dict(slot=0, tx=None, n=0, cs=0, sub=0, st=1, maxgap=0)

    def refresh():
        st_ = status(s) or {}
        info["st"] = st_.get("state", 1)
        if st_:
            c = chase_status(s, st_)
            info["cs"], info["sub"] = c["cs"], c["sub"]
            if c["cs"] >= 1 and c["slot"]:
                if info["slot"] != c["slot"]:
                    s.record("chase", detail="chase car %d = CUT%d sub %d (frame %d)" % (c["slot"], MISSION, c["sub"], st_["frame"]))
                info["slot"] = c["slot"]; pl.chase_slot = c["slot"]
            elif st_.get("tgt", -1) >= 0:
                info["tx"] = conv(st_["tx"], st_["tz"])

    def tgt(sn):
        if info["slot"]:
            x, _y, z, _h = sn.car(info["slot"])
            return (x, z)
        return info["tx"]

    def goal():
        info["n"] += 1
        if info["n"] % 3 == 0:
            refresh()
        if info["n"] % (20 if RACE else 90) == 0:
            s.record("thrust", detail="THRS %d (rubber band), chase %d sub %d, car 0 thrust %d" % (s.word(0x800933B8), info["cs"], info["sub"],
                     struct.unpack("<i", s.ram(CAR0 + 0xF0, 4))[0]))
        return info["st"] != 1
    refresh()
    if RACE:                                         # #87: the racer on the stream's own route (known in advance)
        import racer  # noqa: F401
        if ROUTE.get("thread"):
            ROUTE["thread"].join()
        t0 = time.time()
        while time.time() - t0 < 30 and not (info["slot"] and info["sub"] in ROUTE.get("trails", {})) and info["st"] == 1:
            refresh()
        trail = ROUTE.get("trails", {}).get(info["sub"])
        s.check("chase stream known (sub %d)" % info["sub"], trail is not None, "trails %s" % sorted(ROUTE.get("trails", {})))
        if trail is None:
            return False
        sn = pl.snap()
        x0, _y0, z0, _h0 = sn.car(0)
        td1 = [conv(x_, z_) for x_, z_ in trail]
        tx_, tz_ = tgt(sn)
        it = min(range(len(td1)), key=lambda q: math.dist(td1[q], (tx_, tz_)))    # the stream car is here now
        ip = min(range(it + 1), key=lambda q: math.dist(td1[q], (x0, z0)))         # we join its route behind it
        path = [(x0, z0)] + td1[ip + 1:]
        s.record("chase route", detail="sub %d: %d points from %d (car at %d), %.0f D1; us %s heading %.0f deg, path %s, target %s, "
                 "status D2 %s" % (info["sub"], len(path), ip, it, sum(math.dist(path[q], path[q + 1]) for q in range(len(path) - 1)),
                 (int(x0), int(z0)), math.degrees(_h0), [(int(a), int(b)) for a, b in path[:4]], (int(tx_), int(tz_)),
                 (status(s) or {}).get("px"), ))
        secs, dist, why = pl.race(path, goal, timeout=float(_E.get("BOT_LIMIT", "480")), target=tgt,
                                  v_top=float(_E.get("CHASE_VTOP", "9600")),   # (the band: THRS x 8000 / 7000 far behind)
                                  gap=float(_E.get("CHASE_GAP", "12000" if MISSION == 4 else "2500")), offsets=(0.0, -700.0, 700.0))   # M4 = a tail (D2 fails < 4000 D2)
    else:
        secs, dist, why = pl.chase(tgt, goal, timeout=float(_E.get("BOT_LIMIT", "480")), gap=float(_E.get("CHASE_GAP", "2600")),
                                   v_top=float(_E.get("CHASE_VTOP", "12000")), use_dwa=_E.get("CHASE_DWA", "1") != "0",
                                   slow_lanes=_E.get("CHASE_LANES", "1") == "0")
    pl.press(ap.mask("square")); time.sleep(1.0); pl.press(0xFFFF)
    st = status(s)
    done = st["state"] in (3, 5)
    s.check("bot finished M%d (pad only)" % MISSION, done, "%s after %.1f game s, %.0f D1 driven, state %d reason %d, timer left %d s, chase sub %d, msgs %s, stats %s"
            % (why, secs, dist, st["state"], st["reason"], st["timer"], info["sub"], messages(s), pl.stats))
    s.record("margin", detail="timer left %d s at the end (TIMESCALE %s), max trail gap %d D1 (fail beyond ~21000), %.1f game s in all"
             % (st["timer"], _E.get("CHI_U2_TIMESCALE", "1.0"), pl.stats.get("max_gap", 0), (st["frame"] - f_start) / 30.0))
    s.screenshot("bot_end")
    if not done:
        return False
    wait_state(s, lambda st: st["state"] == 5, 15, "end (Driver 1's end of the game)")
    s.wait_for(lambda: s.word(EXIT) != 0, 20, "Driver 1 game over")
    time.sleep(3)
    s.screenshot("end_menu")
    return True


def speed_m1(s):
    """MODE=speed (margin aid): in the target car, full throttle along the street for 10 s; top / mean speed in D1 units
    per game second (game frames from the status block, not wall time)"""
    wait_state(s, lambda st: target(s, st, 0)[6] > 0, 15, "car target 0 created")
    to_door(s, target(s, status(s), 0)[6])
    wait_state(s, lambda st: st["ptype"] == 1, 15, "in the car")
    x, z = d2_to_d1(s, -39936, 153000)                  # the route's longest straight (55k D2 units, heading +z)
    s.pose(x, z, 0)
    time.sleep(1.0)
    samples = []
    s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << 14)))
    t0 = time.time()
    while time.time() - t0 < 16:
        samples.append((status(s)["frame"], s.pos())); time.sleep(0.25)
    s.release()
    best = 0.0
    for (f0, p0), (f1, p1) in zip(samples, samples[4:]):
        if f1 > f0:
            best = max(best, math.hypot(p1[0] - p0[0], p1[2] - p0[2]) / ((f1 - f0) / 30.0))
    s.record("speed", detail="top %.0f D1 units per game second over 1 s windows (%d samples)" % (best, len(samples)))


def write_status(result):
    # U2-A (10.11.): 4 agents write at once -> devtools/u2/statusdb.py (lock file, re-read inside the lock, merge, atomic
    # replace; an unparsable file is never reset to {})
    import sys as _sys
    _sys.path.insert(0, str(STATUS_JSON.parent))
    import statusdb
    statusdb.update(lambda data: _merge_status(data, result), STATUS_JSON)


def _merge_status(data, result):
    m = data.setdefault(str(MISSION), {"state": "in progress", "tiers": {}})
    m.setdefault("tiers", {})
    ts = _E.get("CHI_U2_TIMESCALE", "")
    if MODE == "functional":                         # U2-A: one tier; timescale / bridges / cheats are aids in the record
        key = "functional"
    else:
        key = MODE + (("/fail-" + FAIL) if FAIL else "") + ("/retry" if RETRY else "") + ("/cheats" if CHEATS else "")         + ("/minis" if MINIS else "") + (("/x" + ts) if ts and float(ts) != 1.0 else "")
    if _E.get("CHI_U2_BRIDGES") == "1" and MODE != "functional":
        key += "/bridges"                            # #87: Driver 2's M7 events on: their own tiers
    # #87 (Strategy): never overwrite another run's result: every run is appended to "runs"; a tier keeps its pass
    m.setdefault("runs", []).append(dict(result, tier=key, bot=_E.get("BOT_DRIVER", "race") if BOT else None,
                                         menu=_E.get("MENU", "1")))
    m["runs"] = m["runs"][-60:]
    if key not in m["tiers"] or result.get("pass") or not m["tiers"][key].get("pass"):
        m["tiers"][key] = result
    t = m["tiers"]
    ok = lambda *keys: any(t.get(k, {}).get("pass") for k in keys)
    # verified = finished by the logic tier (+ retry), every fail path, AND by the bot with real driving (the margin check)
    base = (ok("logic", "logic/retry") and ok("logic/fail-timer", "logic/fail-timer/retry") and ok("logic/fail-wreck")
            and ok("logic/fail-drown") and ok("logic/retry", "logic/fail-timer/retry"))
    # #76: finished by the pad-only bot with the default timers = verified; only with CHI_U2_TIMESCALE 1.32 = its own state
    # (the package's mission list marks 'verified' only)
    m["state"] = ("verified" if base and ok("bot", "botgolden") else
                  "verified-x1.32" if base and ok("bot/x1.32", "botgolden/x1.32") else "in progress")
    # U2-A (brief 10.11.): functional-done = the functional tier passed twice in a row (the mission's own logic declared
    # 'complete'; aids allowed and listed per run)
    fr = [r for r in m["runs"] if r.get("tier") == "functional"]
    if fr:
        m["functional"] = dict(done=len(fr) >= 2 and fr[-1].get("pass") and fr[-2].get("pass"), runs=len(fr),
                               last=fr[-1].get("run"), aids=fr[-1].get("aids", []), when=fr[-1].get("when"))


ROUTE = {}
SMOOTH = int(_E.get("BOT_SMOOTH", "10"))             # #87: route smoothing passes (6 before: tighter junction corners)
RACE = _E.get("BOT_DRIVER", "race") == "race"       # #87: devtools/u2/racer.py (BOT_DRIVER=drive = #76's Pilot.drive)


def race_or_drive(pl, ap, wd1, goal, timeout, vmax=None, lanes=None, oncoming=None, vcap_fn=None):
    """#87: the racer (top speed, late braking, traffic look-ahead) or #76's drive()"""
    if RACE:
        import sys as _sys
        _sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "u2"))
        import racer  # noqa: F401  (Pilot.race)
        if not hasattr(pl, "race"):                  # the pilot came from a separately loaded autopilot module
            pl.race = racer._race.__get__(pl)
        return pl.race(wd1, goal, timeout=timeout, vmax=vmax, lanes=lanes if lanes and len(lanes) == len(wd1) else None,
                       oncoming=oncoming, vcap_fn=vcap_fn)
    return pl.drive(wd1, goal, timeout=timeout, vmax=vmax, v_top=float(_E.get("BOT_VTOP", "6500")), a_lat=float(_E.get("BOT_ALAT", "2600")))
BOTS = {3: lambda s: bot_points(s), 5: lambda s: bot_points(s), 7: lambda s: bot_points(s), 9: lambda s: bot_points(s),
        2: lambda s: bot_chase(s), 4: lambda s: bot_chase(s), 6: lambda s: bot_chase(s)}   # #79: chase missions


def mission_cars(tis):
    """#87: (x, z, rot) of the mission's car targets `tis` (D2 units; the planner's car boxes)"""
    out = []
    if not tis:
        return out
    blk = (Path(__file__).resolve().parents[3] / "work" / "u2_missions.blk").read_bytes()
    mdat = blk[(struct.unpack_from("<I", blk, MISSION * 4)[0] & 0x7FFFF):]
    hsz = struct.unpack_from("<i", mdat, 4)[0]
    for ti in tis:
        t = struct.unpack_from("<16i", mdat, hsz + 64 * ti)
        out.append((t[3], t[4], t[5]))
    return out


def mission_trucks(d):
    """#87: Driver 2's multicar events of the lead file's "multicar" targets (event.c MultiCarEvent: MULTICAR_DATA x, z,
    palette, model, rot; LORRY boxes 2 x 210 x 2 x 1270 D2 = its collision box 403 x 2522) as planner boxes"""
    out = []
    if not d.get("multicar"):
        return out
    blk = (Path(__file__).resolve().parents[3] / "work" / "u2_missions.blk").read_bytes()
    mdat = blk[(struct.unpack_from("<I", blk, MISSION * 4)[0] & 0x7FFFF):]
    hsz = struct.unpack_from("<i", mdat, 4)[0]
    for ti in d["multicar"]:
        base = hsz + 64 * ti
        if struct.unpack_from("<i", mdat, base)[0] != 5:
            continue
        for k in range(5):
            x, z, _pal, _mod, rot = struct.unpack_from("<iiBBh", mdat, base + 4 + 12 * k)
            if x == -0x80000000:
                break
            if k == 0:                               # mission.c HandleMissionThreads clears TARGET_FLAG_VISIBLE_ALLP (0x600)
                x = struct.unpack("<i", struct.pack("<I", (x & 0xFFFFFFFF) & ~0x600))[0]   # in word 1 = car 0's x
            out.append((x, z, rot & 4095, 210, 1270))
    if d.get("blocked_bridges"):                     # the raised leaves of the bridges the mission holds up (TriggerEvent):
        import sys as _sys                           # their span x a road's width (route.py BRIDGES / CROSS, D2 units)
        _sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "u2"))
        import route as _rt
        for n in d["blocked_bridges"]:
            p0, _p1, p2, ax = _rt.BRIDGES[n]
            for c in _rt.CROSS[n]:
                mid, hl = (p0 + p2) / 2.0, abs(p2 - p0) / 2.0
                out.append((mid, c, 1024, 3000, hl) if ax else (c, mid, 0, 3000, hl))
    return out


def route_ahead():
    """#76: the bot's road route (Driver 2 units) built in a thread while the game boots, from the lead file's
    route_from / via / route_to (a route built after getting in cost ~2 minutes of mission time)"""
    import importlib.util, threading
    if RACE and MISSION in (2, 4, 6):                # #87: every random chase stream's route (u2_simtest = the plugin's sim)
        def trails():
            import sys as _sys
            _sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "u2"))
            import chase as _ch
            ROUTE["trails"] = _ch.chase_trails(MISSION)
        ROUTE["thread"] = threading.Thread(target=trails, daemon=True)
        ROUTE["thread"].start()
        return
    lead = Path(__file__).resolve().parents[2] / "u2" / ("m%d_lead.json" % MISSION)
    if not lead.exists():
        return
    d = json.loads(lead.read_text(encoding="utf-8"))
    if d.get("blocked_bridges"):                     # #79: bridges the mission holds up (TriggerEvent): not on the route
        os.environ["U2_BLOCKED_BRIDGES"] = ",".join(str(v) for v in d["blocked_bridges"])
    spec = importlib.util.spec_from_file_location("u2autopilot_r", str(Path(__file__).resolve().parents[2] / "u2" / "autopilot.py"))
    ap = importlib.util.module_from_spec(spec); spec.loader.exec_module(ap)

    def work():
        if "legs" in d:                              # #77: legs [{"to": [x, z], "road": 1 | 0}]: road = the D2 road graph,
            cur, wps, length = tuple(d["route_from"]), [], 0.0   # 0 = straight (off-road targets, M7's T15)
            lanes = []                               # #87: lanes per side per point (racer.py)
            slow = []                                # #78: (first, last) point index ranges of off-road lead-ins
            for k, lg in enumerate(d["legs"]):
                to = tuple(lg["to"])
                # #79: bridges held up for this leg (lead-wide "blocked_bridges" + the leg's own "blocked")
                os.environ["U2_BLOCKED_BRIDGES"] = ",".join(str(v) for v in list(d.get("blocked_bridges", [])) + list(lg.get("blocked", [])))
                if lg.get("grid"):                   # #78: an off-road leg on the planner's grid (walls, gates)
                    spec2 = importlib.util.spec_from_file_location("u2offroad", str(Path(__file__).resolve().parents[2] / "u2" / "offroad.py"))
                    orr = importlib.util.module_from_spec(spec2); spec2.loader.exec_module(orr)
                    via = orr.grid_path(d.get("city", "chicago"), cur, to, cars=mission_cars(lg.get("avoid", ())),
                                        log=lambda m: ROUTE.setdefault("log", []).append(m), boxes=mission_trucks(d),
                                        wins=tuple(lg.get("wins", (16000, 48000)))) or [to]
                    pts_ = [cur] + via
                    w = [pts_[0]]
                    for q in pts_[1:]:
                        k_ = max(1, int(math.ceil(math.dist(w[-1], q) / 400)))
                        w += [(w[-1][0] + (q[0] - w[-1][0]) * j_ / k_, w[-1][1] + (q[1] - w[-1][1]) * j_ / k_) for j_ in range(1, k_ + 1)]
                    ln = sum(math.dist(w[q], w[q + 1]) for q in range(len(w) - 1))
                    slow.append((len(wps), len(wps) + len(w) - 1, lg.get("v")))
                elif lg.get("road", 1) and lg.get("offroad"):
                    # #78: off-road start planner (u2/offroad.py: Driver 2's CellEmpty over the city's collision boxes,
                    # grid Dijkstra to the best road entry); the mission's standing cars ("avoid": target numbers) count
                    spec2 = importlib.util.spec_from_file_location("u2offroad", str(Path(__file__).resolve().parents[2] / "u2" / "offroad.py"))
                    orr = importlib.util.module_from_spec(spec2); spec2.loader.exec_module(orr)
                    cars = []
                    if lg.get("avoid"):
                        import sys as _sys
                        _sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "u2"))
                        import d2_missions as dm
                        blk = (Path(__file__).resolve().parents[3] / "work" / "u2_missions.blk").read_bytes()
                        mdat = blk[(struct.unpack_from("<I", blk, MISSION * 4)[0] & 0x7FFFF):]
                        hsz = struct.unpack_from("<i", mdat, 4)[0]
                        for ti in lg["avoid"]:
                            t = struct.unpack_from("<16i", mdat, hsz + 64 * ti)
                            cars.append((t[3], t[4], t[5]))
                    via, node, cost = orr.lead_in(d.get("city", "chicago"), cur, to, cars, log=lambda m: ROUTE.setdefault("log", []).append(m),
                                                  boxes=mission_trucks(d), wins=tuple(lg.get("wins", (16000, 48000, 96000))))
                    info = {}
                    w, ln = ap.dense_route(d.get("city", "chicago"), cur, to, via=via, start_node=node, info=info, smooth=SMOOTH)
                    slow.append((len(wps), len(wps) + info.get("n_lead", 0), lg.get("v")))
                    j = next((q for q in range(info.get("n_lead", 0), len(w)) if math.dist(w[q], to) < 2000), None)
                    j = min(range(len(w)), key=lambda q: math.dist(w[q], to)) if j is None else j
                    w = list(w[:j + 1]) + [to]
                    wl = list(info["lanes"][:j + 1]) + [0]
                    ln = sum(math.dist(w[q], w[q + 1]) for q in range(len(w) - 1))
                elif lg.get("road", 1):
                    info = {}
                    w, ln = ap.dense_route(d.get("city", "chicago"), cur, to, via=d.get("via", []) if k == 0 else [], info=info, smooth=SMOOTH)
                    # the route walks the goal's whole road element and back: cut it at its point nearest the goal
                    near_ = lg.get("near", 2000)               # #87: "near" = a waypoint off the road (an El corner):
                    j = next((q for q in range(len(w)) if math.dist(w[q], to) < near_), None)   # the first pass near it
                    j = min(range(len(w)), key=lambda q: math.dist(w[q], to)) if j is None else j
                    if lg.get("near"):                       # pass it on the road, do not drive to it
                        w = list(w[:j + 1]); wl = list(info["lanes"][:j + 1]); to = w[-1]
                    else:
                        w = list(w[:j + 1]) + [to]
                        wl = list(info["lanes"][:j + 1]) + [0]
                    ln = sum(math.dist(w[q], w[q + 1]) for q in range(len(w) - 1))
                else:
                    ln = math.dist(cur, to); m = max(1, int(ln // 400))
                    w = [(cur[0] + (to[0] - cur[0]) * j / m, cur[1] + (to[1] - cur[1]) * j / m) for j in range(m + 1)]
                if not (lg.get("road", 1) and not lg.get("grid")):
                    wl = [0] * len(w)                # #87: grid / straight legs: no lane changes
                lanes += wl if not wps else wl[1:]
                wps += w if not wps else w[1:]
                length += ln; cur = to
            ROUTE["wps"], ROUTE["length"], ROUTE["slow"], ROUTE["lanes"] = wps, length, slow, lanes
            return
        if "waypoints" in d:                         # #77: legs from -> w0 -> w1 .. (the targets in script order)
            pts = [tuple(d["route_from"])] + [tuple(w) for w in d["waypoints"]]
            wps, length = [], 0.0
            for k in range(len(pts) - 1):
                w, ln = ap.dense_route(d.get("city", "chicago"), pts[k], pts[k + 1], via=d.get("via", []) if k == 0 else [])
                wps += w if not wps else w[1:]
                length += ln
            ROUTE["wps"], ROUTE["length"] = wps, length
            return
        info = {}
        ROUTE["wps"], ROUTE["length"] = ap.dense_route("chicago", tuple(d["route_from"]), tuple(d["route_to"]), via=d.get("via", []),
                                                       info=info, smooth=SMOOTH)
        ROUTE["lanes"] = info["lanes"]
    ROUTE["thread"] = threading.Thread(target=work, daemon=True)
    ROUTE["thread"].start()


def run(s):
    if MODE == "functional":                         # U2-A (10.11.): aids allowed, the mission's own logic must finish it
        import sys as _sys                           # (devtools/u2/finish.py + fin_<city>.py; aids listed in status.json)
        _sys.path.insert(0, str(STATUS_JSON.parent))
        import finish
        import types as _types                       # (the runner loads tests without registering them in sys.modules)
        finish.bind(_sys.modules.get(__name__) or _types.SimpleNamespace(**globals()))
        err = None
        try:
            finish.run_functional(s, MISSION)
        except BaseException as ex:                  # #120: a run that dies (step timeout, crash, hang) is a FAIL in
            err = ex                                 # status.json too (before, only runs that returned were recorded)
        ok = err is None and all(c["ok"] for c in s.checks) and not any(not e["ok"] and e["step"] in ("error", "crash", "dumps") for e in s.steps)
        try:                                         # #120 (C356): which build the run proved (exe md5, first 8)
            import hashlib as _h
            _b = _E.get("CHI_TEST_BUILD", "")
            _exe = Path(__file__).resolve().parents[5] / _b / "Driver_Recompiled.exe"
            build = "%s %s" % (_b, _h.md5(_exe.read_bytes()).hexdigest()[:8])
        except Exception:
            build = _E.get("CHI_TEST_BUILD", "")
        write_status({"pass": ok, "when": time.strftime("%Y-%m-%d %H:%M"), "run": s.dir.name, "aids": finish.aids(s), "build": build,
                      "env": {k: v for k, v in sorted(_E.items()) if k.startswith("CHI_U2_") and k not in ("CHI_U2_LOG", "CHI_U2_TEST")}})
        if err is not None:
            raise err
        return
    if BOT:
        route_ahead()
    start(s)
    if CHEATS:
        s.check("cheat words in the mission", s.word(0x8009681C) == 1 and s.word(0x800937D4) == 1 and s.word(0x800933CC) == 1,
                "%x %x %x" % (s.word(0x8009681C), s.word(0x800937D4), s.word(0x800933CC)))
    if FAIL:
        fail_path(s)
        if MODE == "golden":                             # a pad-free run (FAIL=timer: Tanner stands still) replays exactly
            golden(s)
    elif MISSION == 1 and MODE == "speed":
        speed_m1(s)
    elif MISSION == 1 and BOT:
        if bot_m1(s) and MODE == "botgolden":
            golden(s)
    elif MISSION == 1:
        logic_m1(s)
        if MODE == "golden":
            golden(s)
        if CHEATS:
            s.check("invincibility in the mission", (s.word(CAR0 + 0x17C) & 0xFFFF) == 0, "damage %d" % (s.word(CAR0 + 0x17C) & 0xFFFF))
    elif MISSION in LOGIC and not BOT:
        MSG0[0] = 0
        logic_generic(s)
        if MODE == "golden":
            golden(s)
        if CHEATS:
            s.check("invincibility in the mission", (s.word(CAR0 + 0x17C) & 0xFFFF) == 0, "damage %d" % (s.word(CAR0 + 0x17C) & 0xFFFF))
    elif MISSION in BOTS and BOT:
        if BOTS[MISSION](s) and MODE == "botgolden":
            golden(s)
    else:
        s.check("mission %d logic" % MISSION, False, "no logic script yet (U2+)")
    if RETRY:
        MSG0[0] = len(u2_log(s))
        retry(s)
        if MISSION == 1 and not FAIL:
            logic_m1(s)
        elif MISSION in LOGIC and not FAIL:
            logic_generic(s)
    # #76: the checks decide (a soft wait such as a retried exit press records ok False but is not a failure); errors,
    # crashes and dumps still fail
    ok = all(c["ok"] for c in s.checks) and not any(not e["ok"] and e["step"] in ("error", "crash", "dumps") for e in s.steps)
    write_status({"pass": ok, "when": time.strftime("%Y-%m-%d %H:%M"), "run": s.dir.name})

"""C268 (Infrastructure #77): load sweep of the Driver 2 story missions ("Undercover (Driver 2)", CHI_U2=1) in ONE session.

MISSIONS=1,2,3 (default: all 37 in ladder order), WATCH=s (seconds of play per mission before quitting, default 8).
Per mission, through the real menu (main-menu row 'Undercover (Driver 2)' -> mission page -> row): the level loads with the
mission's city (CITY word + variant = day / night level), C174 weather (status +0xE8), start position (player vs header,
D2 units) and heading (car starts), on-foot start, timer, cop cap, first message, the target marker; then WATCH seconds of
the core's notes from the game log (unsupported features / events / felony / doors / cutscenes ...), a screenshot, quit.
Also the #77 review checks on the fresh boot: the main-menu row is there before any level was played (gInFrontend still 0)
and highlighting it (and scrolling on) arms no mission. Writes devtools/u2/sweep.json (mission -> facts) and the 'load' tier
of devtools/u2/status.json."""
import importlib.util, json, os, re, struct, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))        # city_switch (quit_to_menu)

_E = os.environ
LADDER = [1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33,
          34, 35, 37, 38, 39, 40]
MISSIONS = [int(x) for x in _E.get("MISSIONS", "").split(",") if x.strip()] or LADDER
WATCH = float(_E.get("WATCH", "8"))
_spec = importlib.util.spec_from_file_location("u2m", str(Path(__file__).with_name("u2_mission.py")))
U = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(U)
ENV = {"CHI_U2": "1", "CHI_U2_LOG": "1", "CHI_C204": "1", "CHI_C204_LOG": "1", "CHI_C288": "1"}   # #86: Select Mission
SESSION = dict(day=_E.get("U2_DAY", "var_m45_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m45_chi_night.lev"), s4=True, env=ENV)
SWEEP_JSON = Path(__file__).resolve().parents[2] / "u2" / "sweep.json"
IN_FRONTEND, CH_SCREEN, CAPTION = 0x800967C8, 0x801CDE5C, 0x801CDC8C
VARIANT = {0: (1, 2), 1: (3, 4), 2: (6, 7), 3: (8, 9)}          # D2 city -> (day, night) level variant
WXN = {0: "day", 1: "night", 2: "rain", 3: "dawn", 4: "dusk", 5: "snow"}
# the shell's C174 weather for a header (u2_arm): rain if weather 1, else dawn / dusk / night / day by time
EXP_WX = lambda t, w: 2 if w == 1 else 3 if t == 0 else 4 if t == 2 else 1 if t == 3 else 0


START_ON_DECK = {16}                                  # #89 r4: missions that start on a leaving ferry (carried at once)

def header(s, st):
    data = s.word(st["base"] + 0xD0)
    return struct.unpack("<33i", s.ram(data, 132))


def log_lines(s):
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = Path(logs[-1]) if logs else s.copy_dir / "run.log"
    try:
        return src.read_text(errors="replace").splitlines()
    except OSError:
        return []


def caption(s):
    cap = s.word(CAPTION)
    return s.ram(cap | 0x80000000 if cap < 0x200000 else cap, 24).split(b"\0")[0].decode("latin1") if cap else ""


def review_boot(s):
    """#77 review 3 / 4 on the fresh boot. #86 (C288, Q113): the main-menu row is gone; the boot checks now: the main menu is
    Driver 1's ring (Undercover -> right = Car Chases) and walking it arms no mission"""
    inf0 = s.word(IN_FRONTEND)
    s.press("start", gap=1.5)                        # the title -> main menu right away (no attract demo before)
    s.press("triangle"); time.sleep(2)
    inf1 = s.word(IN_FRONTEND)
    s.main_to(1)                                     # Undercover -> right
    time.sleep(1.0)
    lab = caption(s)
    s.screenshot("fresh_boot_main_menu")
    s.check("C288: no main-menu row 'Undercover (Driver 2)' (right of Undercover = Car Chases)", "Driver 2" not in lab,
            "caption %r, gInFrontend at boot %d / at the main menu %d" % (lab, inf0, inf1))
    time.sleep(2.0)
    s.main_to(0)
    time.sleep(1.5)
    arm = [l for l in log_lines(s) if "U2 armed mission" in l]
    s.check("review 4: no arming on the main menu", not arm, "%d 'armed' lines: %s" % (len(arm), arm[:2]))


def one(s, n, first):
    k0 = len(U.u2_log(s))
    U.menu_mission(s, n)
    # (in_level() = position != 0 stays true after a quit: wait for GameStart + this mission's core instead)
    s.wait_for(lambda: not s.in_frontend() and s.in_level(), 120, "in level (M%d)" % n)
    st0 = U.status(s)                                # #84: where the core is when the level is in (a chase can be lost already)
    s.record("level in", detail="M%d core state %s mission %s frame %s reason %s" % (n, *(st0.get(k) if st0 else None for k in ("state", "mission", "frame", "reason"))))
    # #84: a chase mission (M11 / M13 ...) starts its stream car at core frame 1 and Driver 2 fails it beyond TAIL_TOOFAR (15900)
    # with an idle player (REDRIVER2 mission.c, chasing car target): headless it is lost (frame ~115-125) before the runner sees
    # the level. That is a load that ran and ended as Driver 2 ends it: accepted as loaded, the facts below are read as usual.
    lost = lambda: any(" mission failed (reason 4" in l for l in U.u2_log(s)[k0:])   # 'lost him' / 'let him get away' (message fail)
    U.wait_state(s, lambda st: st["mission"] == n and st["frame"] > 5 and (st["state"] == 1 or (st["state"] >= 2 and st["reason"] == 4 and lost())), 120,
                 "mission %d running (or a chase lost by the idle player, as Driver 2)" % n)
    if U.status(s)["state"] != 1:
        s.record("chase lost", detail="M%d: target lost (message fail) at core frame %d before the runner's first read (Driver 2 TAIL_TOOFAR with an idle player)" % (n, U.status(s)["frame"]))
    st = U.status(s)
    h = header(s, st)
    f = {"mission": n}
    city, var = s.level_city()
    dc = h[2]
    night = h[3] == 3 or (h[3] == 0 and os.environ.get("CHI_C441", "1")[:1] == "0")   # C441 (#141, default ON): dawn on the DAY level as Driver 2 (#150)
    f["city_ok"] = city == 3 and var == VARIANT[dc][1 if night else 0]
    f["city"] = "CITY %d variant %d (want %d)" % (city, var, VARIANT[dc][1 if night else 0])
    shell = s.word(st["base"] + 0xE8)
    wx = (shell >> 8) & 0xFF
    f["weather_ok"] = wx == EXP_WX(h[3], h[4])
    f["weather"] = "%s (D2 time %d weather %d -> want %s)" % (WXN.get(wx, wx), h[3], h[4], WXN[EXP_WX(h[3], h[4])])
    import re
    sx, sz, sr, what = h[5], h[6], h[7], "header"
    for l in U.u2_log(s)[k0:]:                       # #87: CHI_U2_CUTSTART=1 - the start is where the intro cutscene leaves him
        m = re.search(r"M%d starts where its intro cutscene \d+ leaves the player: D2 \((-?\d+), (-?\d+)\) dir (\d+)" % n, l)
        if m:
            sx, sz, sr, what = int(m.group(1)), int(m.group(2)), int(m.group(3)), "intro cutscene end"
    foot_rel = None
    for l in U.u2_log(s)[k0:]:                       # #99 C317: CHI_U2_CUTPLAY=1 - the intro played: where it released the player
        m = re.search(r"f[0-3] cutscene \d+ released \(player D2 (-?\d+), (-?\d+)\) dir (\d+)", l)
        if m and not (h[8] & 2):
            sx, sz, sr, what = int(m.group(1)), int(m.group(2)), int(m.group(3)), "played intro's end"
            break
        if m and foot_rel is None:                   # #129: on foot + C378 CUTPED (Tanner walks in the intro, as D2): he
            foot_rel = (int(m.group(1)), int(m.group(2)), int(m.group(3)))   # starts where D2's intro leaves him (M6 / M7)
    d =((st["px"] - sx) ** 2 + (st["pz"] - sz) ** 2) ** 0.5
    if foot_rel is not None:
        dr = ((st["px"] - foot_rel[0]) ** 2 + (st["pz"] - foot_rel[1]) ** 2) ** 0.5
        if dr < d:
            sx, sz, sr, what, d = foot_rel[0], foot_rel[1], foot_rel[2], "played intro's end (on foot)", dr
    # #89 r4: M16 starts on Havana's ferry as it leaves (its script: TriggerEvent 1 at frame 1 = ferry 2): carsOnBoat carries
    # the player with it (D2). The tolerance grows by what the ferry can travel by this core frame (~7.4 D2 units / frame, 10 allowed)
    carry = 10 * max(0, int(st["frame"])) if n in START_ON_DECK else 0
    if what == "played intro's end":                  # #99 C317: Driver 2 hands the car over still moving (M3 ~150 D2 / frame)
        carry = 250 * max(0, int(st["frame"]))
    f["start_ok"] = d < 1500 + carry
    f["start"] = "player D2 (%d, %d) vs %s (%d, %d): %d%s" % (st["px"], st["pz"], what, sx, sz, d,
                                                               " (start on a leaving deck: up to %d carried)" % carry if carry else "")
    foot = bool(h[8] & 2)
    f["foot_ok"] = (st["ptype"] == 2) == foot
    f["foot"] = "type %d, header on foot %s" % (st["ptype"], foot)
    hd = s.word(U.CAR0 + 0xF8) & 4095
    dh = min((hd - sr) % 4096, (sr - hd) % 4096)
    f["heading_ok"] = foot or dh <= 64
    f["heading"] = "car 0 %d vs %s %d%s" % (hd, what, sr & 4095, " (on foot: not checked)" if foot else "")
    tw = h[9] & 0xFFFF
    tmr = (tw ^ 0x8000) - 0x8000
    # (headless copies run ~4x real time: the core already ran st.frame frames when read)
    f["timer_ok"] = (st["timer"] < 0) == (tmr == 0) and (tmr == 0 or abs(st["timer"] + st["frame"] / 30.0 - tmr) <= 2)
    f["timer"] = "status %d s at core frame %d, header %d s" % (st["timer"], st["frame"], tmr)
    cw = s.word(st["base"] + 0xD4)                         # #79: a chase started (cutscene.c TriggerChase sets the timer:
    if (cw & 0xFF) in (1, 2):                              # (length / 30) +- 5 s, the stream's own length)
        f["timer_ok"] = st["timer"] > 0
        f["timer"] += " (chase CUT%d sub %d: TriggerChase's timer)" % (st["mission"], (cw >> 8) & 0xFF)
    cap = s.word(0x80097760)
    # #87 round 5: maxCopCars = the script's copMax (MRSetVariable; most scripts set it in their first thread), not the
    # header's: the cap must equal the core's live value (status +0xA0; +0xF0 is the state-store sequence word)
    live = s.word(st["base"] + 0xA0) & 0xFF
    f["cops_ok"] = cap == live
    f["cops"] = "cop cap %d, script copMax %d (header max %d)" % (cap, live, h[14])
    # #77: the mission's own car = the C157 pack (game 2, city, model playerCarModel); the city's own car (Las Vegas / Rio
    # model 1 = pack row flag 0x80) = no pack. Status +0xEC = model | city << 8 | game << 16, 0xFFFFFFFF = own car
    pk = s.word(st["base"] + 0xEC)
    own = dc in (2, 3) and h[21] == 1
    # #126 (Strategy 13.11.): the check was stale since C354 (#115): a start car whose Driver 2 model has a civilian slot and a
    # non-base palette (header palette > 0, not an on-foot start) is car 0 = that resident model + Driver 2's palette (u2_plugin.c
    # u2_c354_start_car -> C204's take, log 'U2 C354 start car: Driver 2 model m palette p -> resident r palette byte b: car 0
    # set'), no pack. Every other start car is still #77's C157 pack - only when the session has the packs (CHI_CARPACKS, the
    # probe env); without packs car 0 is the level's own car (0xFFFFFFFF).
    c354 = [l for l in U.u2_log(s)[k0:] if " C354 start car: " in l]
    packs = bool(_E.get("CHI_CARPACKS") or SESSION["env"].get("CHI_CARPACKS"))
    if c354:
        want = "C354 Driver 2 model %d palette %d" % (h[21], h[22])
        f["car_ok"] = (" model %d palette %d " % (h[21], h[22])) in c354[-1] and c354[-1].endswith("car 0 set")
        f["car"] = "%s, pack %08x (header player car model %d palette %d): %s" % (want, pk, h[21], h[22], c354[-1].split("start car: ", 1)[-1])
    else:
        want = 0xFFFFFFFF if (own or not packs) else (h[21] | dc << 8 | 2 << 16)
        f["car_ok"] = pk == want
        f["car"] = "pack %08x, want %08x (header player car model %d palette %d%s%s)" % (pk, want, h[21], h[22], ", on foot" if foot else "",
                                                                                       "" if packs else ", no CHI_CARPACKS: own car")
    s.screenshot("m%02d_start" % n)
    f0 = st["frame"]                                  # WATCH seconds of GAME time (core frames), not wall time
    s.wait_for(lambda: (U.status(s) or {}).get("frame", 0) >= f0 + WATCH * 30 or (U.status(s) or {}).get("state", 1) != 1,
               60, "watch %d s" % WATCH, fail=False)
    st2 = U.status(s) or st
    if _E.get("SAVELOAD") == "1" and st2.get("state") == 1:
        # #87 round 6: savestate save -> 2 s on -> load: the core state comes back from guest memory (U2_SEQ_OFF mismatch
        # -> reload, not the host shadow): frame back near the saved one, mission running, cop cap = live copMax again
        import socket as _so
        def _raw(line):
            c = _so.create_connection(("127.0.0.1", s.port), timeout=40); c.sendall(line.encode() + b"\n"); buf = b""
            while not buf.endswith(b"\n"):
                d = c.recv(1 << 20)
                if not d: break
                buf += d
            return buf.decode()
        _raw('{"id":1,"cmd":"savestate","op":"save","slot":7}'); time.sleep(0.5)
        fs = (U.status(s) or {}).get("frame", 0)
        time.sleep(2.0)
        fa = (U.status(s) or {}).get("frame", 0)
        _raw('{"id":2,"cmd":"savestate","op":"load","slot":7}'); time.sleep(1.0)
        st3 = U.status(s) or {}
        cap3, live3 = s.word(0x80097760), s.word(st3.get("base", st["base"]) + 0xA0) & 0xFF
        f["saveload_ok"] = st3.get("mission") == n and st3.get("state") == 1 and fs <= st3.get("frame", -1) < fa and cap3 == live3
        f["saveload"] = "saved at frame %d, %d before the load, %d after; cap %d live copMax %d" % (fs, fa, st3.get("frame", -1), cap3, live3)
        st2 = st3 or st2
    f["marker"] = "target %d, marker %d" % (st2["tgt"], s.word(0x800C7040))
    f["msgs"] = U.messages(s, k0)[:6]
    lines = [l for l in log_lines(s) if "driver.chicago: U2 f" in l]
    # the notes of this mission: after its 'mission N starts' line
    allu = log_lines(s)
    k = max((i for i, l in enumerate(allu) if "U2 mission %d starts" % n in l), default=0)
    notes = sorted({re.sub(r"^.*U2 f\d+ ", "", l).strip() for l in allu[k:] if re.search(r"U2 f\d+ (unsupported|event|felony|doors|cutscene|multi-car|camera|cops|award|rain)", l)})
    f["notes"] = notes[:20]
    f["state"] = st2["state"]
    s.screenshot("m%02d_watch" % n)
    ok = all(v for kk, v in f.items() if kk.endswith("_ok"))
    s.check("M%d loads as Driver 2's" % n, ok, json.dumps({k2: f[k2] for k2 in f if not k2.endswith("_ok")})[:600])
    return f


def back_to_menu(s):
    """pause menu Exit (city_switch.quit_to_menu), or - after the mission ended (Driver 1's game over menu, 0x8009709C
    set: Film Director / Quick Replay / Save Replay / Play Again / Exit, cursor on the first) - its Exit row"""
    from city_switch import quit_to_menu
    for k in range(3):
        if s.in_frontend():
            break
        st = U.status(s) or {}
        if st.get("state") in (2, 3):                 # the 60-frame end delay: wait for the menu
            s.wait_for(lambda: s.word(U.EXIT) != 0, 15, "game over menu", fail=False)
        if s.word(U.EXIT) != 0:
            time.sleep(2)
            for _ in range(4):
                s.press("down", gap=0.5)
            s.press("cross", gap=1.0); s.press("left", gap=0.4); s.press("cross", gap=1.0)
            time.sleep(5)
        else:
            quit_to_menu(s)
        s.wait_for(s.in_frontend, 25, "back in the menus (try %d)" % (k + 1), fail=False)
    time.sleep(2)


def run(s):
    review_boot(s)
    out = {}
    try:
        old = json.loads(SWEEP_JSON.read_text(encoding="utf-8")) if SWEEP_JSON.exists() else {}
    except ValueError:
        old = {}
    for i, n in enumerate(MISSIONS):
        try:
            out[str(n)] = one(s, n, i == 0)
        except Exception as e:          # one mission failing to load must not stop the sweep
            s.record("M%d" % n, ok=False, detail="%s: %s" % (type(e).__name__, e))
            s.check("M%d loads and runs (no step failed)" % n, False, "%s: %s" % (type(e).__name__, e))   # #84: a failed mission fails the sweep
            out[str(n)] = {"mission": n, "error": "%s: %s" % (type(e).__name__, e)}
            s.screenshot("m%02d_error" % n)
        old[str(n)] = dict(out[str(n)], when=time.strftime("%Y-%m-%d %H:%M"), run=s.dir.name)
        SWEEP_JSON.write_text(json.dumps(old, indent=1, sort_keys=True), encoding="utf-8")
        back_to_menu(s)

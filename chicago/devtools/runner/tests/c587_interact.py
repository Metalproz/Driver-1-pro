"""C587 (Infrastructure #195, 20.11.): Driver 2's Take a Ride switches / garage doors / gates in free ride (CHI_C587=1,
chicago/c587/c587_interact.c; inventory devtest/infra195/inventory.md). CITY = vegas | rio, MODE:
- doors (default): every switch door of the city: a view of the door (closed), TRIANGLE at its switch (C530 press) -> a frame
  series while it opens, the view (open), TRIANGLE again -> closes (series + view), a third TRIANGLE -> opens again (repeat cycle).
  Checks per door: 'TriggerEvent N: door K ... opens' / 'closes' / 'opens' in the plugin log and 'stopped at ... (open|closed)'.
- special (vegas): the 'special garage door' switch T0 twice: two 'TriggerEvent 9' + the sound on (WAV after each press).
- roof (vegas): Tanner at T4 (200789, -109584): the 'You've unlocked a secret area' message (screenshot) once.
- track (rio): the race-track gates: the gates seen closed, TRIANGLE at T5 -> camera event series + message, gates open, the
  gate view; then a car driven through the opening.
AUDIO=1 (default): a WAV (SPU out, tap 0) right after the presses of doors with a motor sound (Vegas DOOR01-03, Rio DOOR1).
Needs the CHI_U2 package (u2_missions.blk) and CHI_C530=1 for the TRIANGLE press (without it: stand 1 s in the point).
Switches come from the shell (CHI_C52x / CHI_C53x / CHI_C58x); the run must be headless + silent (DT_HIDDENVK, no sound out)."""
import glob, json, math, os, struct, time
from pathlib import Path

_E = os.environ
MODE = _E.get("MODE", "doors")
CITY = _E.get("CITY", "vegas")
NIGHT = _E.get("NIGHT") == "1"
AUDIO = _E.get("AUDIO", "1") == "1"
from runner import session as _session
ENV = dict(_session.probe_env())
_CMD = str(Path(_E.get("C587_CMD", r"D:/recomps/Apps/Driver-DriverRecompiled/devtest/infra195/c347_cmd.txt")))
ENV.update({"CHI_C204": "1", "CHI_C204_LOG": "1", "CHI_C347_TEST": _CMD})
for k in [k for k in _E if k.startswith("CHI_C52") or k.startswith("CHI_C53") or k.startswith("CHI_C58")
          or k in ("CHI_VEGAS_DAY", "CHI_VEGAS_NIGHT", "CHI_RIO_DAY", "CHI_RIO_NIGHT")]:
    ENV[k] = _E[k]
# START=x,z[,rot] (Driver 2 units): the Take a Ride level STARTS there (package start CHI_START_<CITY>, tests only): a long
# teleport in a Driver 2 city can leave the target region unpacked (#185) -> one door / spot per run, started beside it.
# DOOR=<name> picks one door (MODE=doors).
START = _E.get("START")
if START:
    ENV["CHI_START_" + CITY.upper()] = START
DOOR = _E.get("DOOR")
SESSION = dict(day=_E.get("U2_DAY", "var_m55_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m55_chi_night.lev"), s4=True, env=ENV)
CAR0, FC, PAD = 0x8009B0A4, 0x800970D8, 0x8009705C

# per city: (name, switch (x, z), door (x, z), log event, has motor sound) - REDRIVER2 event.c vegasDoor / rioDoor + MISSIONS.BLK
DOORS = {
    "vegas": [("DOOR01", (-106472, -216340), (-106242, -216960), 5, True),
              ("DOOR02", (63272, 500452), (63058, 501184), 6, True),
              ("DOOR03", (-158702, 646841), (-159356, 647024), 7, True)],
    "rio": [("DOOR1", (-123233, -254304), (-123328, -254720), 5, True),
            ("DOOR2", (-125144, -256228), (-125248, -256208), 6, False)],
}
VIEW_AXIS = {"DOOR01": "x", "DOOR02": "x", "DOOR03": "z", "DOOR1": "x", "DOOR2": "x"}
_XF = {}


def xf(s, city):
    if city not in _XF:
        sub = "" if city == "chicago" else city + "/"
        f = glob.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / (sub + "d2_surface.bin")))[0]
        _XF[city] = struct.unpack_from("<iii", open(f, "rb").read(), 20)
    return _XF[city]


def d1c(s, x, z):
    sc, ox, oz = xf(s, CITY)
    return ((x * sc) >> 16) + ox, ((z * sc) >> 16) + oz


def glog(s, key="driver."):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    try:
        return [l.strip() for l in open(logs[-1], encoding="latin1") if key in l] if logs else []
    except OSError:
        return []


def cmd(line):
    p = Path(_CMD); t = str(p) + ".t"
    open(t, "w").write(line); os.replace(t, p)
    for _ in range(100):
        if not p.exists():
            return True
        time.sleep(0.05)
    return False


def tap(s, *b, after=1.0, frames=3):
    bits = {"up": 0x1000, "triangle": 0x10, "cross": 0x40, "square": 0x80, "left": 0x8000, "right": 0x2000}
    want = sum(bits.get(x, 0) for x in b)
    s.hold(*b)
    t = time.time()
    while (s.word(PAD) & want) != want and time.time() - t < 3.0:
        time.sleep(0.005)
    f0 = s.word(FC)
    while s.word(FC) < f0 + frames - 1 and time.time() - t < 3.0:
        time.sleep(0.005)
    s.release(); time.sleep(after)


def look(dx, dz):
    return int(round(math.atan2(dx, dz) * 2048 / math.pi)) & 4095


def tanner(s, x2, z2, lk, name=None, settle=2.0):
    x, z = d1c(s, x2, z2)
    ok = cmd("tanner %d %d %d" % (x, z, lk))
    time.sleep(settle)
    s.record("tanner", detail="%s D2 (%d, %d) -> D1 (%d, %d) look %d: cmd %s, car0 now %s" % (CITY, x2, z2, x, z, lk, ok, s.pos()))
    try:
        s.wait_world(what="world at Tanner", timeout=20)
        s.ensure_region()
    except Exception as ex:
        s.record("wait", ok=False, detail=repr(ex))
    if name:
        s.screenshot(name)


def get_out(s):
    s.release(); time.sleep(0.5)
    tap(s, "up", "triangle", after=1.5)


def shots(s, name, n, gap=0.12):
    for k in range(n):
        s.screenshot("%s_%d" % (name, k))
        time.sleep(gap)


def c587(s):
    return glog(s, "C587")


def spu_watch(s, secs=1.6):
    """SPU proof: the voices whose start address is one of C587's samples (the plugin log's 'at SPU 0x.....'), sampled
    every ~30 ms: [(t, voice, start, active, vol_l)] transitions"""
    addrs = set()
    for x in c587(s):
        if " at SPU 0x" in x:
            addrs.add(int(x.split(" at SPU 0x")[1].split()[0].rstrip(","), 16))
    out, prev, t0 = [], {}, time.time()
    while time.time() - t0 < secs:
        rv = s.d.cmd("spu_voices")
        for v in (rv.get("voices", []) if isinstance(rv, dict) else []):
            st = int(str(v.get("start")), 16) if isinstance(v.get("start"), str) else int(v.get("start") or 0)
            on = bool(v.get("active")) and st in addrs
            if on != prev.get(v.get("v"), False):
                out.append((round(time.time() - t0, 2), v.get("v"), "0x%05X" % st, on, v.get("vol_l")))
            prev[v.get("v")] = on
        time.sleep(0.03)
    return out


def wait_log(s, pred, timeout=8.0):
    t = time.time()
    while time.time() - t < timeout:
        if any(pred(x) for x in c587(s)):
            return True
        time.sleep(0.25)
    return False


def on_foot(s):
    return s.word(0x80023244) == 0x08008C9E                         # C204's join word (as i183)


def start_near(s, x2, z2):
    if not START:
        bx, bz = d1c(s, x2, z2 - 1200)
        s.pose(bx, bz, 0.0)
    for k in range(3):
        get_out(s)
        if on_foot(s):
            break
        if START:
            s.drive(1.0)
    s.check("Tanner on foot", on_foot(s), "")


def at_switch(s, sx, sz, lk):
    """Tanner at a switch point: the points sit at (or inside) the wall; Tanner's square collider (Driver 2's 90 x 90, turned
    with his heading) is pushed out of the wall, at an angle by up to 1.4 x. A player presses facing the wall: Tanner is set
    on the point, the push direction gives the wall's normal, then set again facing the wall squarely (the r 150 points need it)."""
    tanner(s, sx, sz, lk, None, settle=1.0)
    p = s.pos(); x1, z1 = d1c(s, sx, sz)
    ddx, ddz = x1 - p[0], z1 - p[2]
    if abs(ddx) + abs(ddz) > 30:
        sq = (int(round(math.atan2(ddx, ddz) / (math.pi / 2))) * 1024) & 4095
        tanner(s, sx, sz, sq, None, settle=1.5)
    p = s.pos()
    s.record("switch", detail="Tanner %s, switch D1 (%d, %d): %.0f D1 off" % (p, x1, z1, math.hypot(p[0] - x1, p[2] - z1)))


def doors(s):
    for name, (sx, sz), (dx, dz), ev, snd in DOORS[CITY]:
        if DOOR and name != DOOR:
            continue
        # the view: along the door panel's normal on the switch's side, 1300 out (X door = hinge along x -> normal z,
        # Z door -> normal x, Y door -> the switch offset's main axis)
        ax = VIEW_AXIS[name]
        if ax == "x":
            vx, vz = dx + (1300 if sx > dx else -1300), dz
        else:
            vx, vz = dx, dz + (1300 if sz > dz else -1300)
        lk = look(dx - vx, dz - vz)
        start_near(s, sx, sz)
        tanner(s, vx, vz, lk, "%s_view_closed" % name)
        states = []
        for cyc, want in enumerate(("opens", "closes", "opens")):
            n0 = len(c587(s))
            at_switch(s, sx, sz, look(dx - sx, dz - sz))
            tap(s, "triangle", after=0.0, frames=1)
            if snd and cyc == 1:                                       # SPU proof first (the motor runs ~23 frames)
                sw = spu_watch(s, secs=0.5)
                s.record("spu", detail="%s cycle %d: C587 sample voices (t, voice, start, on, vol): %s" % (name, cyc, sw))
                s.check("%s cycle 1: the motor voice keyed at the C587 sample" % name, any(w[3] for w in sw), str(sw))
            shots(s, "%s_c%d" % (name, cyc), 4, gap=0.15)
            if AUDIO and snd and cyc < 2:
                s.audio("%s_c%d" % (name, cyc), secs=2.0, tap=0)
            ok = wait_log(s, lambda x: ("TriggerEvent %d:" % ev) in x and want in x and c587(s).index(x) >= n0)
            done = wait_log(s, lambda x: "stopped at" in x and c587(s).index(x) >= n0)
            states.append(ok and done)
            s.check("%s cycle %d: TriggerEvent %d -> %s and stops" % (name, cyc, ev, want), ok and done,
                    " || ".join(c587(s)[n0:][-5:]))
            tanner(s, vx, vz, lk, "%s_view_%d_%s" % (name, cyc, "open" if want == "opens" else "closed"))
        if snd:
            l = c587(s)
            s.check("%s: motor sound started and stopped" % name, any("motor sound on" in x for x in l) and any("motor sound off" in x for x in l), "")


def special(s):
    sx, sz = -157889, 643805
    start_near(s, sx, sz)
    for k in range(2):
        n0 = len(c587(s))
        at_switch(s, sx, sz, look(-157800 - sx, 643700 - sz))
        tap(s, "triangle", after=0.0, frames=1)
        sw = spu_watch(s, secs=0.8)
        s.record("spu", detail="special %d: %s" % (k, sw))
        shots(s, "special_%d" % k, 2, gap=0.2)
        if AUDIO:
            s.audio("special_%d" % k, secs=2.0, tap=0)
        ok = wait_log(s, lambda x: "TriggerEvent 9" in x and c587(s).index(x) >= n0)
        snd = wait_log(s, lambda x: "special door sound on" in x and c587(s).index(x) >= n0)
        s.check("special door press %d: TriggerEvent 9 + the sound" % k, ok and snd, " || ".join(c587(s)[n0:][-4:]))
        tanner(s, sx, sz + 400, 2048, None, settle=1.0)               # out of the point, back in for the next press


def roof(s):
    x, z = 200789, -109584
    start_near(s, x, z)
    s.screenshot("roof_before")                                     # outside the point (r 1000): no message
    n0 = len(c587(s))
    tx, tz = d1c(s, x, z)
    cmd("tanner %d %d %d" % (tx, tz, 0))                            # no settle: the message lasts 2 s of game time
    ok = wait_log(s, lambda x_: "target T4 done" in x_, timeout=5.0)
    shots(s, "roof", 3, gap=0.05)
    s.check("rooftop point T4 -> 'secret area' message", ok, " || ".join(c587(s)[n0:][-3:]))
    time.sleep(2.5)
    s.screenshot("roof_after")                                      # the 2 s message has run out
    tanner(s, x + 3000, z, 0, None, settle=1.0)
    n1 = len(c587(s))
    cmd("tanner %d %d %d" % (tx, tz, 0))                            # the second visit, shot as fast as the first
    time.sleep(0.3)
    shots(s, "roof_again", 3, gap=0.05)
    s.check("the message is one-shot", sum("target T4 done" in x_ for x_ in c587(s)) == 1, "")


def walk_through(s, g, name):
    """Tanner 900 west of the gate line, running east 3 s: True = he got 400 past it (D1 x)"""
    tanner(s, g[0] - 900, g[1], 1024, None, settle=1.0)
    gx, _ = d1c(s, g[0], g[1])
    s.hold("cross"); time.sleep(3.0); s.screenshot(name); s.release(); time.sleep(0.3)
    p = s.pos()
    s.record("walk", detail="%s: Tanner D1 x %d vs gate %d" % (name, p[0], gx))
    return p[0] > gx + 400


def track(s):
    sx, sz = -278387, -311623
    g = (-274000, -321920)                                           # between the two gate leaves
    start_near(s, sx, sz)
    tanner(s, g[0] - 2600, g[1], 1024, "track_closed")               # west of the gates, looking east
    tanner(s, g[0] + 2600, g[1], 3072, "track_closed_in")            # inside, looking west
    walk_closed = walk_through(s, g, "track_walk_closed")
    at_switch(s, sx, sz, 0)
    n0 = len(c587(s))
    tap(s, "triangle", after=0.0, frames=1)
    shots(s, "track_cam", 6, gap=0.05)
    s.screenshot("track_msg")
    l = c587(s)[n0:]
    s.check("T5 -> TriggerEvent 4 (both gates) + camera event", sum("TriggerEvent 4" in x for x in l) == 2 and any("camera event on" in x for x in l), " || ".join(l[-6:]))
    s.check("camera event off when the gate is open", wait_log(s, lambda x: "camera event off" in x), "")
    tanner(s, g[0] - 2600, g[1], 1024, "track_open")
    tanner(s, g[0] + 2600, g[1], 3072, "track_open_in")
    walk_open = walk_through(s, g, "track_walk_open")
    s.check("Tanner blocked by the closed gates, walks through the open ones", not walk_closed and walk_open,
            "closed %s open %s" % (walk_closed, walk_open))
    at_switch(s, sx, sz, 0)
    tap(s, "triangle", after=2.0, frames=1)
    s.check("one-shot: a second press does nothing", sum("TriggerEvent 4" in x for x in c587(s)) == 2, "")


def cheat(s):
    """C587 Q2 = B (user 21.11.): Las Vegas T5 'Dollar Slots' -> 'You've unlocked a cheat.' + INVINCIBILITY on for the session; Rio T2 ->
    the message + IMMUNITY on. Driver 1's own Cheats-screen words; the Cheats screen must show the row On afterwards."""
    sx, sz, name, w, row = ((-53504, 108413, "INVINCIBILITY", 0x8009681C, 1) if CITY == "vegas" else
                            (-121095, -253407, "IMMUNITY", 0x80096820, 2))
    start_near(s, sx, sz)
    w0 = s.word(w)
    s.record("word before", detail="%s %08x = %d" % (name, w, w0))
    at_switch(s, sx, sz, 0)
    s.screenshot("cheat_before")
    n0 = len(c587(s))
    tap(s, "triangle", after=0.0, frames=1)
    ok = wait_log(s, lambda x: "ON for this session" in x, timeout=6.0)
    shots(s, "cheat_msg", 2, gap=0.05)
    time.sleep(2.5)
    s.screenshot("cheat_after")
    s.check("%s switch -> message + %s word 1" % (CITY, name), ok and s.word(w) == 1 and w0 == 0,
            "word %d -> %d || %s" % (w0, s.word(w), " || ".join(c587(s)[n0:][-3:])))
    tanner(s, sx, sz + 1500, 0, None, settle=1.0)
    at_switch(s, sx, sz, 0)
    tap(s, "triangle", after=2.0, frames=1)
    s.check("one-shot: a second press does nothing", sum("target T%d done" % (5 if CITY == "vegas" else 2) in x for x in c587(s)) == 1, "")
    # the Cheats screen shows it On (the menu's own row word)
    import importlib.util as _iu
    spec = _iu.spec_from_file_location("c587_c252", str(Path(__file__).with_name("c252_cheats.py")))
    C = _iu.module_from_spec(spec); spec.loader.exec_module(C)
    s.press("start", gap=1.5)
    for _ in range(7): s.press("down", gap=0.4)
    s.press("cross", gap=1.0); s.press("left", gap=0.4); s.press("cross", gap=1.0)
    time.sleep(6)
    C.enter(s, first=True)
    if C.labels(s) == {0: "CREDITS"}:      # #214 SHARED GATE TEST EDIT (additive): C641 layout, page 1 = CREDITS only -> page 2, row by label
        s.fe_press("right", gap=0.35); C.settle(s, 8)
        row = {v: k for k, v in C.labels(s).items()}.get(name, row)
    shown = C.on_off(s, row)
    s.screenshot("cheats_screen")
    s.check("Cheats screen: %s shown On (row %d)" % (name, row), shown == 1 and C.labels(s).get(row) == name,
            "on_off %s labels %s" % (shown, C.labels(s)))
    C.leave(s)


def games(s):
    """C587 Q2 (user 21.11.): Rio T4 'Mountain track' (action) / T8 'Circuit' (reach, inside the race track) -> 'You've unlocked a
    secret game' only (SPOT=T4 | T8), once."""
    spot = _E.get("SPOT", "T4")
    x, z, act = (-195964, 83609, True) if spot == "T4" else (-272955, -321886, False)
    start_near(s, x, z)
    s.screenshot("game_before")
    n0 = len(c587(s))
    if act:
        at_switch(s, x, z, 0)
        tap(s, "triangle", after=0.0, frames=1)
    else:
        tx, tz = d1c(s, x, z)
        cmd("tanner %d %d %d" % (tx, tz, 0))
    ok = wait_log(s, lambda x_: ("target %s done" % spot) in x_, timeout=6.0)
    shots(s, "game_msg", 2, gap=0.05)
    time.sleep(2.5)
    s.screenshot("game_after")
    s.check("%s -> 'secret game' message" % spot, ok, " || ".join(c587(s)[n0:][-3:]))
    tanner(s, x + 2500, z, 0, None, settle=1.0)
    if act:
        at_switch(s, x, z, 0); tap(s, "triangle", after=2.0, frames=1)
    else:
        tx, tz = d1c(s, x, z); cmd("tanner %d %d %d" % (tx, tz, 0)); time.sleep(0.3)
    shots(s, "game_again", 2, gap=0.05)
    s.check("once only", sum(("target %s done" % spot) in x_ for x_ in c587(s)) == 1, "")
    s.check("nothing else: no cheat word changed", s.word(0x8009681C) == 0 and s.word(0x80096820) == 0, "")


def power(s):
    """C590 D1 (CHI_C590_POWER): Havana's 'I have the power' easter egg: Tanner in the cemetery-entrance zone holds CIRCLE -> rain
    (Driver 1's rain byte 0x80096AA8 = 0x80) + every car shoved; leaving the zone puts the byte back; twice (it repeats)."""
    zx, zz = -231948, -236030
    start_near(s, zx, zz - 300)
    rb0 = s.ram(0x80096AA8, 1)[0]
    s.record("rain byte at start", detail="%02x" % rb0)
    for cyc in range(2):
        tanner(s, zx, zz - 1500, 0, "power_%d_before" % cyc, settle=1.5)
        tanner(s, zx, zz, 0, None, settle=1.0)
        n0 = len(c587(s) + glog(s, "C590"))
        s.hold("circle")
        time.sleep(0.2)
        rb = s.ram(0x80096AA8, 1)[0]                                # while held (a shoved car can knock Tanner out of the 400 x 400 zone)
        shots(s, "power_%d_on" % cyc, 4, gap=0.25)
        s.release(); time.sleep(0.3)
        l = glog(s, "C590")
        s.check("cycle %d: CIRCLE in the zone -> rain byte 0x80 + cars shoved" % cyc,
                rb == 0x80 and any("rain on" in x for x in l[-6:]) and any("shoved" in x for x in l[-6:]), "byte %02x || %s" % (rb, " || ".join(l[-4:])))
        tanner(s, zx, zz - 1500, 0, None, settle=0.5)
        time.sleep(0.5)
        rb2 = s.ram(0x80096AA8, 1)[0]
        s.screenshot("power_%d_after" % cyc)
        s.check("cycle %d: out of the zone -> the rain byte back to %02x" % (cyc, rb0), rb2 == rb0, "byte %02x" % rb2)


def powercar(s):
    """#202 (C590 D1 + CHI_C590_POWER_D2): Driver 2 runs IHaveThePower only while Tanner is on foot -> rain on in the zone, then
    Tanner gets into his car INSIDE the zone: the rain stays (in the car and driving away), and comes back off when he is next on
    foot outside the zone. With CHI_C590_POWER_D2 off (#195's rule) the byte goes back at once when he gets in. Run with
    START=-231948,-236030,0 (his car parked in the zone)."""
    d2 = _E.get("CHI_C590_POWER_D2") == "1"
    zx, zz = -231948, -236030
    sc, ox, oz = xf(s, CITY)
    def zone_d2(p):                                                 # D1 -> D2 (inverse of d1c) + the 400 x 400 zone test
        x2, z2 = ((p[0] - ox) << 16) // sc, ((p[2] - oz) << 16) // sc
        return x2, z2, -232147 <= x2 <= -231749 and -236229 <= z2 <= -235831
    start_near(s, zx, zz)
    rb0 = s.ram(0x80096AA8, 1)[0]
    cx, cy, cz = struct.unpack("<3i", s.ram(CAR0 + 0x18C * 24 + 0x18, 12))
    s.record("start", detail="rain byte %02x, car 24 at D1 (%d, %d) = D2 %s, Tanner %s = D2 %s" % (rb0, cx, cz, zone_d2((cx, 0, cz)),
             s.pos(), zone_d2(s.pos())))
    # Tanner beside his car's door side, inside the zone (D1 offsets around the car, first one inside)
    spot = None
    for dx, dz in ((200, 0), (-200, 0), (0, 230), (0, -230), (260, 0), (-260, 0), (150, 150), (-150, 150), (150, -150), (-150, -150)):
        if zone_d2((cx + dx, 0, cz + dz))[2]:
            spot = (cx + dx, cz + dz); break
    s.check("a spot beside the car inside the zone", spot is not None, "car D2 %s" % (zone_d2((cx, 0, cz)),))
    if spot is None:
        return
    cmd("tanner %d %d %d" % (spot[0], spot[1], 0)); time.sleep(1.5)
    s.screenshot("powercar_before")
    s.hold("circle"); time.sleep(0.15); s.release()                # short hold: rain on, few shove frames (his car stays in reach)
    time.sleep(0.3)
    rb = s.ram(0x80096AA8, 1)[0]
    l = glog(s, "C590")
    s.check("CIRCLE in the zone -> rain byte 0x80", rb == 0x80 and any("rain on" in x for x in l[-6:]), "byte %02x || %s" % (rb, " || ".join(l[-3:])))
    cx, cy, cz = struct.unpack("<3i", s.ram(CAR0 + 0x18C * 24 + 0x18, 12))
    got, where = False, None
    for dx, dz in ((200, 0), (-200, 0), (0, 230), (0, -230), (260, 0), (-260, 0), (0, 300), (0, -300)):
        if not zone_d2((cx + dx, 0, cz + dz))[2]:
            continue                                                # never step out of the zone on foot (that restores in Driver 2 too)
        cmd("tanner %d %d %d" % (cx + dx, cz + dz, 0)); time.sleep(0.8)
        where = zone_d2(s.pos())
        tap(s, "triangle", after=2.5, frames=1)
        if not on_foot(s):
            got = True; break
    shots(s, "powercar_incar", 3, gap=0.3)
    rb_in = s.ram(0x80096AA8, 1)[0]
    s.check("into his car inside the zone (Tanner at D2 %s)" % (where,), got, "car 24 at %d %d" % (cx, cz))
    if not got:
        return
    s.check("in the car: rain byte %s" % ("stays 0x80 (Driver 2)" if d2 else "back to %02x (#195 rule)" % rb0),
            rb_in == (0x80 if d2 else rb0), "byte %02x || %s" % (rb_in, " || ".join(glog(s, "C590")[-2:])))
    s.drive(3.0)
    time.sleep(0.5)
    rb_dr = s.ram(0x80096AA8, 1)[0]
    shots(s, "powercar_drive", 3, gap=0.3)
    s.check("driven away: rain byte %s" % ("still 0x80" if d2 else "%02x" % rb0), rb_dr == (0x80 if d2 else rb0),
            "byte %02x, car0 D2 %s" % (rb_dr, zone_d2(s.pos())))
    for _ in range(3):
        get_out(s)
        if on_foot(s):
            break
    time.sleep(1.0)
    rb_out = s.ram(0x80096AA8, 1)[0]
    s.screenshot("powercar_out")
    s.check("on foot outside the zone -> rain byte back to %02x" % rb0, on_foot(s) and rb_out == rb0 and not zone_d2(s.pos())[2],
            "byte %02x, Tanner D2 %s || %s" % (rb_out, zone_d2(s.pos()), " || ".join(glog(s, "C590")[-2:])))


def sit(s):
    """C590 D2 (CHI_C590_SIT): Tanner sits on a Driver 2 seat (TRIANGLE, no car in reach), TRIANGLE stands him up, then he gets
    back into his car. SEAT=x,z (Driver 2) = the seat (default Havana's seat 0)."""
    sx, sz, srot = (int(v) for v in _E.get("SEAT", "-171850,-207952,3072").split(","))
    start_near(s, sx, sz)
    y0 = s.pos()[1]
    a = srot * math.pi / 2048                                       # in front of the seat (its facing), looking at it
    fx, fz = int(sx + 110 * math.sin(a)), int(sz + 110 * math.cos(a))
    tanner(s, fx, fz, (srot + 2048) & 4095, "sit_before", settle=1.5)
    n0 = len(glog(s, "C590"))
    tap(s, "triangle", after=0.0, frames=1)
    ok = wait_log(s, lambda x: "Tanner sits on seat" in x, timeout=5.0) or any("Tanner sits on seat" in x for x in glog(s, "C590"))
    shots(s, "sit_down", 4, gap=0.12)
    time.sleep(1.5)
    s.screenshot("sit_seated")
    y1 = s.pos()[1]
    s.check("TRIANGLE by the seat -> Tanner sits (lower by ~59)", any("Tanner sits on seat" in x for x in glog(s, "C590")[n0:]) and y1 < y0 - 20,
            "y %d -> %d || %s" % (y0, y1, " || ".join(glog(s, "C590")[-2:])))
    tap(s, "triangle", after=0.0, frames=1)
    shots(s, "sit_up", 4, gap=0.12)
    time.sleep(1.5)
    s.screenshot("sit_stood")
    y2 = s.pos()[1]
    s.check("TRIANGLE again -> he stands up (height back, still on foot)", on_foot(s) and abs(y2 - y0) < 40, "y %d -> %d -> %d" % (y0, y1, y2))
    # back into his car (record 23 = car 24, left at the start)
    cx, cy, cz = struct.unpack("<3i", s.ram(CAR0 + 0x18C * 24 + 0x18, 12))
    got = False
    for dx, dz in ((260, 0), (-260, 0), (0, 300), (0, -300)):
        cmd("tanner %d %d %d" % (cx + dx, cz + dz, 0)); time.sleep(1.0)
        tap(s, "triangle", after=2.5, frames=1)
        if not on_foot(s):
            got = True; break
    s.screenshot("sit_incar")
    s.check("then back into his car", got, "car 24 at %d %d" % (cx, cz))


def run(s):
    wx = _E.get("WX")
    s.menu("take_a_ride/%s%s%s" % (CITY, "/night" if NIGHT else ("/day" if wx else ""), ("/wx=%s" % wx) if wx else ""))
    s.wait_world(what=CITY)
    time.sleep(2)
    try:
        {"doors": doors, "special": special, "roof": roof, "track": track, "cheat": cheat, "games": games, "power": power, "powercar": powercar, "sit": sit}[MODE](s)
    finally:
        s.record("log", detail=" || ".join(c587(s)[-30:]))

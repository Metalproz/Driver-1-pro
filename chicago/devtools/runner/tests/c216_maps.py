"""C216 (Infrastructure #44 07.11., user probe 42: 'engine sounds gone after swapping maps, e.g. Chicago then Miami'): Take a
Ride map sequence SEQ (comma list, item = city[:act[:car]]; act foot = get out + back in, take = get out + take a traffic
car (test aid CHI_C204_TEST_BRING) and QUIT in it, footquit = quit on foot, overquit (#50) = wreck -> game-over menu -> Quit;
car = car list entry, 0 = own car). Package =
PROBE (probes.json name, default the newest probe with env) env + run_env (RUN_ENV="K=V,.." replaces it, "" = none); every
CHI_* from the shell wins (session.probe_env). #50: every level must be the requested city (CITY + variant word), and a
later level must really start (gInFrontend 1 -> 0, then the world loads): a stuck menu restarting the old city fails.
Per level: voices 0 (engine, throttle) / 1 (idle, standing) keyed on and audible (spu_voices), their sample addresses =
bank 0 entries 1 / 2 (0x800BCA84 / 94), and the engine bytes (4 KB at the address) = those of the first visit of the same
city + car (a stale address from the previous map plays other data). Default SEQ = the C216 repro: chicago:take,miami.
NOEXE=1: end-user layout (game.toml exe -> missing file: the text guard arms from the disc, as in probe folders)."""
import os, re, json, time, struct
from runner import session as _session
# #353 (C842): with CHI_353_MP=1 + packaged MP sets the D2 page has "Driver 2 MP maps" before "Driver 1 cities"
D1ROW = 5 if os.environ.get("CHI_353_MP") == "1" and any(os.environ.get("CHI_%sMP_DAY" % k) for k in ("CHI", "HAV", "VEG", "RIO")) else 4
dt = _session.dt
ENV = _session.probe_env()          # #50: PROBE / newest entry; RUN_ENV replaces its run_env; shell CHI_* win
if "take" in os.environ.get("SEQ", ""): ENV["CHI_C204_TEST_BRING"] = "1111"
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, dev_mode=True, env=ENV)
SEQ = [x.split(":") for x in os.environ.get("SEQ", "chicago:take,miami").split(",")]
SFX_TAB = 0x800BCA74
FIRST = {}
D2 = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}; D1 = {"miami": 0, "frisco": 1, "la": 2, "ny": 3}
RES = []
_orig = dt.launch
def _launch(name, port, timeout=90):
    if os.environ.get("NOEXE") == "1":
        g = dt.TEST / name / "game.toml"; t = g.read_text(encoding="utf-8")
        g.write_text(re.sub(r'(?m)^exe = .*$', 'exe = "nodisc_c216/SLUS_008.42"', t), encoding="utf-8")
    return _orig(name, port, timeout)
dt.launch = _launch
def voices(s):
    r = s.d.cmd("spu_voices")
    return {v.get("v"): v for v in (r.get("voices", []) if isinstance(r, dict) else [])}
def chan(s, ch):
    return s.word(0x800BD498 + 0x84 * ch + 0x1C)
def sample(s, tag):
    vs = voices(s)
    out = {}
    for k in (0, 1):
        v = vs.get(k, {})
        out[k] = {kk: v.get(kk) for kk in ("active", "vl", "vr", "vol_l", "vol_r", "adsr_vol", "env", "pitch", "start")}
    a0, a1 = chan(s, 0), chan(s, 1)
    import hashlib
    def spu(a, n=4096):
        r = s.d.cmd("spu_ram", addr=a & 0x7FFFF, len=n)
        return bytes.fromhex(r.get("hex", "")) if isinstance(r, dict) else b""
    for k, a in ((0, a0), (1, a1)):
        b = spu(a); out[k]["h"] = hashlib.md5(b).hexdigest()[:8]; out[k]["nz"] = sum(1 for x in b[16:] if x)
    tab = [s.word(0x800BD484 + 4 * b) for b in range(5)]
    s.record("snd " + tag, detail="ch0 %05x ch1 %05x | v0 %s | v1 %s | banks %s" % (a0, a1, out[0], out[1], ["%05x" % t for t in tab]))
    return out, a0, a1
def _n(x):
    if x is None: return 0
    v = int(x, 0) if isinstance(x, str) else int(x)
    return v - 0x10000 if v >= 0x8000 else v
def loud(o, k):
    v = o[k]
    if not v.get("active"): return 0
    return min(abs(_n(v.get("env"))), max(abs(_n(v.get("vol_l"))), abs(_n(v.get("vol_r")))))
def tap(s, *b, hold=0.25, after=1.0, frames=3):
    bits = {"up": 0x1000, "triangle": 0x10, "cross": 0x40, "square": 0x80}
    want = sum(bits.get(x, 0) for x in b)
    s.hold(*b); t = time.time()
    while (s.word(0x8009705C) & want) != want and time.time() - t < 3.0: time.sleep(0.005)
    f0 = s.word(0x800970D8)
    while s.word(0x800970D8) < f0 + frames - 1 and time.time() - t < 3.0: time.sleep(0.005)
    s.release(); time.sleep(after)
def wspeed(s):
    v = s.word(0x8009B0A4 + 0x104); return v - (1 << 32) if v >> 31 else v
def stop(s, limit=9000, secs=6.0):
    t = time.time()
    while abs(wspeed(s)) > limit and time.time() - t < secs:
        s.hold("square" if wspeed(s) > 0 else "cross"); time.sleep(0.04); s.release(); time.sleep(0.03)
    time.sleep(0.5)
def on_foot(s): return s.word(0x80023244) == 0x08008C9E
def quit_to_menu(s):
    s.press("start", gap=1.5)
    for _ in range(7): s.press("down", gap=0.4)
    s.press("cross", gap=1.0); s.press("left", gap=0.4); s.press("cross", gap=1.0)
    s.wait_for(s.in_frontend, 30, "back in the frontend (gInFrontend)"); time.sleep(4)
def over_quit(s):
    """#50: wreck (damage = max) -> Driver 1's game-over menu -> Exit (5th row) -> Yes."""
    mx = s.word(0x80096E7C) & 0xFFFF
    for b in range(2): s.d.cmd("write_ram", addr="0x%08X" % (0x8009B220 + b), val=(mx >> (8 * b)) & 0xFF)
    t0 = time.time(); m0 = s.word(0x80097534)
    while time.time() - t0 < 25 and ((s.word(0x80097534) - m0) & 0xFFFFFFFF) < 10: time.sleep(0.5)
    time.sleep(2.0); s.screenshot("gameover")
    for _ in range(4): s.press("down", gap=0.4)          # Film Director / Quick Replay / Save Replay / Play Again / Exit (wraps)
    s.press("cross", gap=1.0); s.press("left", gap=0.4); s.press("cross", gap=1.0)
    s.wait_for(s.in_frontend, 30, "back in the frontend after game over (gInFrontend)"); time.sleep(4)
def menu_again(s, first, city, car=0):
    s.fe_press("triangle"); time.sleep(2)
    s.fe_press("cross"); time.sleep(1.5)
    on2 = first in D2
    s.wait_city_list()                                    # C238 r2 (#55): rows by the cursor, not by press counts
    if (city in D2) != on2:
        s.cursor_to(D1ROW if on2 else 7, "page turn")
        s.fe_press("cross", gap=1.5)
    rows = D2 if city in D2 else D1
    s.cursor_to(rows[city], city)
    s.fe_press("cross"); time.sleep(3)
    s.fe_press("cross")
    s._car_pick(car, city)
    s.wait_game_start("%s after %s" % (city, first)); time.sleep(1)
def run(s):
    prev = None
    for i, it in enumerate(SEQ):
        city, act = it[0], (it[1] if len(it) > 1 else "")
        car = int(it[2]) if len(it) > 2 else 0
        if prev is None: s.menu("take_a_ride/%s/car=%d" % (city, car))
        else: menu_again(s, prev, city, car)
        s.wait_world(what="start %s" % city); time.sleep(2)
        s.check_city(city, "level %d" % i)
        for k in range(int(os.environ.get("TRACE", "0"))):        # research: the player slot over time
            r = s.d.cmd("spu_ram", addr=0x3CD60, len=4096); b = bytes.fromhex(r.get("hex", "")) if isinstance(r, dict) else b""
            import hashlib
            s.record("trace", detail="%d %s t%d 3CD60 %s first %s | b2 %05x b3 %05x | e1 %05x" % (i, city, k, hashlib.md5(b).hexdigest()[:8], b[:24].hex(),
                     s.word(0x800BD484 + 8), s.word(0x800BD484 + 12), s.word(SFX_TAB + 16)))
            time.sleep(1.0)
        o1, a0, a1 = sample(s, "%d %s standing" % (i, city))
        h = s.car(0)[3]
        s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << 14)))    # cross = throttle
        # #51 C219: sample within ~1.2 s of throttle: Rio's start (= Driver 2's MISSIONS.BLK 56, facing the beach) reaches
        # D2's sea after ~1.7 s and Driver 1 mutes the engine while the car sinks (was 1 s + 2 s = 'engine 0' in Rio)
        time.sleep(0.2); _p, m = s.audio("%d_%s_throttle" % (i, city), secs=0.9, tap=0); o2, _, _ = sample(s, "%d %s throttle" % (i, city)); s.release()
        ok = loud(o1, 1) > 0 and loud(o2, 0) > 0
        RES.append((i, city, act, loud(o1, 1), loud(o2, 0), o1[0].get("h"), o1[1].get("h"), o1[0].get("nz"), o1[1].get("nz"), {k: m.get(k) for k in list(m)[:3]}))
        s.check("%d %s engine voices" % (i, city), ok, "idle %s engine %s (ch0 %05x ch1 %05x)" % (loud(o1, 1), loud(o2, 0), a0, a1))
        e1, e2 = s.word(SFX_TAB + 16), s.word(SFX_TAB + 32)
        if car == 0: s.check("%d %s voices on bank 0 entries 1 / 2" % (i, city), (a0, a1) == (e1, e2), "ch %05x %05x, entries %05x %05x" % (a0, a1, e1, e2))
        key = (city, car)
        if key in FIRST:
            s.check("%d %s engine bytes = first visit" % (i, city), (o1[0].get("h"), o1[1].get("h")) == FIRST[key],
                    "%s %s vs %s" % (o1[0].get("h"), o1[1].get("h"), FIRST[key]))
        else:
            FIRST[key] = (o1[0].get("h"), o1[1].get("h"))
        if act in ("foot", "footquit", "take", "takerestart"):
            stop(s); tap(s, "up", "triangle", after=1.6)
            s.record("foot", ok=on_foot(s), detail="on foot %s" % on_foot(s))
            if act in ("take", "takerestart"):
                s.hold("cross"); time.sleep(1.0); s.release(); time.sleep(0.4)
                tap(s, "triangle", hold=0.15, after=2.0)
                s.record("took", ok=not on_foot(s), detail="in a car %s" % (not on_foot(s)))
            elif act == "foot":
                tap(s, "triangle", hold=0.15, after=3.0)
            o3, _, _ = sample(s, "%d %s after %s" % (i, city, act))
            if act in ("take", "takerestart"):
                s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << 14))); time.sleep(2.0)
                o4, _, _ = sample(s, "%d %s taken car throttle" % (i, city)); s.release()
                if on_foot(s): s.record("take missed", ok=True, detail="the aid brought no car in reach: on foot (engine silent = Driver 2's rule)")
                else: s.check("%d %s taken car engine" % (i, city), loud(o4, 0) > 0, "engine %s" % loud(o4, 0))
        if act == "takerestart":                    # pause -> Restart (row 2) -> Yes: the same level again, own car
            stop(s); s.press("start", gap=1.5); s.press("down", gap=0.4)
            s.press("cross", gap=1.0); s.press("left", gap=0.4); s.press("cross", gap=1.0)
            s.wait_world(what="restart %s" % city); time.sleep(2)
            o5, b0, b1 = sample(s, "%d %s after restart" % (i, city))
            s.check("%d %s restart: own car's engine back" % (i, city), (o5[0].get("h"), o5[1].get("h")) == FIRST[(city, car)] and loud(o5, 1) > 0,
                    "%s %s vs %s, idle %s, foot %s" % (o5[0].get("h"), o5[1].get("h"), FIRST[(city, car)], loud(o5, 1), on_foot(s)))
        prev = city
        if i < len(SEQ) - 1: (over_quit if act == "overquit" else quit_to_menu)(s)
    s.record("summary", detail=str(RES))

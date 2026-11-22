"""C213 Take a Ride menu behaviour (Infrastructure #38 06.11., user review of probe 41). Package = the newest probe's env +
CHI_C206=1 (+ CHI_C206_BPP=8) + car packs work/polish_carpacks_9 (Interview m07 grey); run-time CHI_C213=1.
Checks, from the title (pages menu):
  (a)/(c) weather screen: cursor + outline on the top row; weather -> groups -> cars -> back -> back: every screen has the
      cursor on its top row and exactly one outlined row (the cursor's); back from the weather screen -> the page's first row.
  (b) every screen change runs Driver 1's wipe: BLNKW (0x800939F0) set by the plugin and consumed by the FRONTEND cave
      (forward 2 -> 1 -> 0, back 1 -> 0); the cave + both call sites are in place.
  (d) the groups start with the map's own city; another city's group starts with that city's own car (Chicago: Buick GSX).
  (e) the Interview beta car pack's CLUT colours are one grey (offline, package file).
Then a game start with a car from another group (runner picker follows the new order) -> 'C157 car select: <name>' in the log.
PROBE=blink / vram / dump: the research probes of 06.11. (main menu states, VRAM dump).
Round 2 (Infrastructure #45 07.11., default; ROUND=1 = the flow above): (f) the select click runs to its END_STOP (SPU events),
(g) per frame from the GP0 ring: the new screen / picture only once the shutter is shut (every forward / back step, page
turns), (h) centred page title, (i) Newtown / Interview / Desert Back -> the map list, (j) groups in Driver 1's order (Miami
on top), (k) Desert opens on the groups and starts with Miami's car. C213B=0/1 (runtime) and COVERS=v5/full (package) override
the defaults. PROBE=snd / geom / wipe: the research probes of 07.11. (SPU events, quad + display mode, per-frame signatures)."""
import glob, json, os, struct, time
from pathlib import Path

_DP = Path(__file__).resolve().parents[4]
_PR = json.load(open(_DP / "probes.json", encoding="utf-8"))
_ENV = dict([v for k, v in _PR.items() if isinstance(v, dict) and v.get("env")][-1]["env"])
_ENV["CHI_C206"] = "1"
if os.environ.get("BPP"):
    _ENV["CHI_C206_BPP"] = os.environ["BPP"]                 # default: the package's own (8)
if os.environ.get("C213"):
    _ENV["CHI_C213"] = os.environ["C213"]                    # default: the plugin's own (on)
_ENV["CHI_CARPACKS"] = str(_DP / "chicago" / "work" / os.environ.get("PACKS", "polish_carpacks_9"))
# C213 round 2 (Infrastructure #45 07.11., user review of probe 42): runtime CHI_C213B (f-k), package CHI_C206_COVERS (full
# covers). Defaults here: the plugin's / package's own; C213B=1 / COVERS=full test them before they become the defaults.
if os.environ.get("C213B"):
    _ENV["CHI_C213B"] = os.environ["C213B"]
if os.environ.get("COVERS"):
    _ENV["CHI_C206_COVERS"] = os.environ["COVERS"]
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=_ENV)

BLNKW, MARK, CAVE = 0x800939F0, 0x800939F4, 0x801CE0FC
DN_CURSOR, MENU_CURSOR = 0x801D2DC0, 0x801CE088


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def dn_list(s):
    """the Day/Night screen's drawn list (cm_patch: lui s0, hi @0x801C4B1C + addiu a1, s0, lo @0x801C4B20)"""
    hi, lo = s.word(0x801C4B1C) & 0xFFFF, s.word(0x801C4B20) & 0xFFFF
    return ((hi << 16) + s16(lo)) & 0xFFFFFFFF


def cstr(s, a):
    b = s.ram(a, 48)
    return b.split(b"\0")[0].decode("latin-1")


def rows(s):
    """[(label, highlight byte)] of the Day/Night screen's list (a row with x 320; the title row of screens 1 / 2 has 0x202)"""
    lst, out = dn_list(s), []
    for r in range(14):
        e = s.ram(lst + 16 * r, 16)
        yx, b4, lab, col = struct.unpack("<4I", e)
        if yx == 0xFFFFFFFF or lab == 0:
            break
        out.append((cstr(s, lab), b4 & 0xFF, b4))
    return out


def screen_ok(s, what, top_label=None):
    time.sleep(0.8)
    rs, cur = rows(s), s.word(DN_CURSOR)
    items = [r for r in rs if (r[2] & 0xFF00) == 0x200 and (r[2] & 0xFF) in (0, 1)]   # selectable rows (not the title 0x202)
    lit = [k for k, r in enumerate(items) if r[1] == 1]
    ok = cur == 0 and lit == [0] and (top_label is None or (items and items[0][0] == top_label))
    s.screenshot("scr_" + what.replace(" ", "_").replace("/", "_")[:40])
    s.check("%s: cursor on the top row, one outline" % what, ok,
            "cursor %d outlined %s top '%s' (want '%s')" % (cur, lit, items[0][0] if items else "-", top_label))
    return items


def wipes(s):
    """'C213 wipe N done' lines the plugin logged so far (it logs when the FRONTEND cave counted its request down to 0)"""
    log = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    txt = open(log[-1], encoding="utf-8", errors="replace").read() if log else ""
    return [l for l in txt.splitlines() if "C213 wipe" in l]


def press_blink(s, button, kind, what, t=3.0):
    """press; Driver 1's wipe must run once (close + open for a forward step, open for a back step)"""
    n0 = len(wipes(s))
    s.press(button, hold=0.1, gap=0.0)
    t0 = time.time()
    while time.time() - t0 < t and len(wipes(s)) <= n0:
        time.sleep(0.2)
    w = wipes(s)[n0:]
    want = "close + open" if kind == 2 else "(open)"
    s.check("%s: wipe ran (%s)" % (what, want), len(w) == 1 and want in w[0], " / ".join(x.split("driver.chicago: ")[-1] for x in w) or "none")
    time.sleep(0.6)


def interview_grey(s):
    f = glob.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / "cars" / "d1_interview_m07.cpk"))
    if not f:
        s.check("Interview beta pack present", False, "no file"); return
    b = open(f[0], "rb").read()
    n, p, cols = struct.unpack_from("<I", b, 8)[0], 12, set()
    for _ in range(n):
        tag, sz = b[p:p + 4], struct.unpack_from("<I", b, p + 4)[0]
        if tag in (b"PGA ", b"PGB "):
            nc = struct.unpack_from("<i", b, p + 8)[0]
            for c in range(nc):
                cols |= {v & 0x7FFF for v in struct.unpack_from("<16H", b, p + 12 + 32 * c) if v}
        p += 8 + ((sz + 3) & ~3)
    s.check("(e) Interview beta car: one grey", len(cols) == 1, " ".join("%04X" % c for c in sorted(cols)[:8]))


def c206_quad_check(s, what, eight):
    q = s.word(0x801D2D74) >> 16
    s.check("%s: LA's quad in %d-bit mode" % (what, 8 if eight else 4), ((q >> 7) & 3) == (1 if eight else 0), "tpage %04X" % q)


def run(s):
    if os.environ.get("PROBE") == "blink":
        return probe_blink(s)
    if os.environ.get("PROBE") == "vram":
        return probe_vram(s)
    if os.environ.get("PROBE") == "dump":
        return probe_dump(s)
    if os.environ.get("PROBE") == "ivcar":
        return probe_ivcar(s)
    if os.environ.get("PROBE") == "snd":
        return probe_snd(s)
    if os.environ.get("PROBE") == "geom":
        return probe_geom(s)
    if os.environ.get("PROBE") == "wipe":
        return probe_wipe(s)
    interview_grey(s)
    if os.environ.get("ROUND", "2") == "2":
        return run_b(s)
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 5 + ["cross"]:
        s.press(b)
    time.sleep(1.5)
    s.check("marker C213", s.word(MARK) == 0x33313243, "%08X" % s.word(MARK))
    cave = [s.word(CAVE + 4 * i) for i in range(8)]
    s.check("blink cave + call sites", cave[0] == 0x3C088009 and cave[6] == 0x08070845
            and s.word(0x801C4B78) == 0x0C07383F and s.word(0x801C43AC) == 0x0C07383F,
            "%08X %08X %08X" % (cave[0], s.word(0x801C4B78), s.word(0x801C43AC)))
    # page 1, Miami: weather screen
    s.press("cross", gap=0.2); time.sleep(2.5)
    screen_ok(s, "Miami weather", "Day")
    s.press("down", gap=0.5); s.press("down", gap=0.5)              # a weather further down (Rain on Miami)
    press_blink(s, "cross", 2, "weather -> groups")
    g = screen_ok(s, "Miami groups", "Miami")
    s.record("groups", detail=" | ".join(r[0] for r in g))
    # Chicago's group (Driver 2's first) -> its cars: top = Chicago's own car
    k = next((i for i, r in enumerate(g) if r[0] == "Chicago"), None)
    for _ in range(k or 0):
        s.press("down", gap=0.4)
    press_blink(s, "cross", 2, "group -> cars")
    c = screen_ok(s, "Chicago cars (from Miami)", "1970 Buick GSX")
    s.press("down", gap=0.4); s.press("down", gap=0.4)
    press_blink(s, "triangle", 1, "cars -> groups")
    screen_ok(s, "back to groups", "Miami")
    s.press("down", gap=0.4)
    press_blink(s, "triangle", 1, "groups -> weather")
    screen_ok(s, "back to weather", "Day")
    s.press("triangle", gap=0.2); time.sleep(2.5)
    s.check("back to the city list (Miami)", s.word(0x801CDE5C) == 2, "screen %d" % s.word(0x801CDE5C))
    # Newtown (row 4): opens on its groups (top = Newtown); back, back -> the city list's first row
    for _ in range(4):
        s.press("down", gap=0.5)
    s.press("cross", gap=0.2); time.sleep(3)
    screen_ok(s, "Newtown groups", "Newtown")
    press_blink(s, "triangle", 1, "Newtown groups -> weather")
    screen_ok(s, "Newtown weather", "Day")
    s.press("triangle", gap=0.2); time.sleep(2.5)
    s.check("back from Newtown: the city list's first row", s.word(MENU_CURSOR) == 0 and s.word(0x801CDE5C) == 2,
            "cursor %d screen %d" % (s.word(MENU_CURSOR), s.word(0x801CDE5C)))
    s.screenshot("city_list_back")
    # LA row (4-bit LA2) then the page row (8-bit cover) -> page 2 (blink) -> Chicago (8-bit)
    s.press("down", gap=0.5); s.press("down", gap=0.5); time.sleep(0.6)
    c206_quad_check(s, "LA row", False)
    for _ in range(5):
        s.press("down", gap=0.5)
    time.sleep(0.8)
    c206_quad_check(s, "page row 'Driver 2 cities'", _ENV.get("CHI_C206_BPP", "8") == "8")
    s.screenshot("cover_d2")
    press_blink(s, "cross", 2, "page turn")
    c206_quad_check(s, "Chicago row", _ENV.get("CHI_C206_BPP", "8") == "8")
    s.screenshot("chicago_row")
    s.press("up", gap=0.6); time.sleep(0.6)
    s.screenshot("cover_d1")
    s.press("down", gap=0.6); time.sleep(0.4)
    # Chicago: weather -> groups: top = Chicago
    s.press("cross", gap=0.2); time.sleep(2.5)
    screen_ok(s, "Chicago weather", "Day")
    press_blink(s, "cross", 2, "Chicago weather -> groups")
    g2 = screen_ok(s, "Chicago groups", "Chicago")
    s.record("groups2", detail=" | ".join(r[0] for r in g2))
    press_blink(s, "cross", 2, "Chicago group -> cars")
    c2 = screen_ok(s, "Chicago own cars", None)
    s.check("Chicago list starts with its own car", bool(c2) and "GSX" in c2[0][0], c2[0][0] if c2 else "-")
    # back to the city list, then start Chicago with a car of another group through the runner's picker
    s.press("triangle", gap=0.8); s.press("triangle", gap=0.8); s.press("triangle", gap=0.2); time.sleep(2.5)
    s.check("page 2 back: Chicago row", s.word(MENU_CURSOR) == 0, "cursor %d" % s.word(MENU_CURSOR))
    groups = s.car_groups("chicago")
    s.record("runner groups", detail=" | ".join("%d/%d:%s" % (g_[0], g_[1], g_[2][:3]) for g_ in groups[:4]))
    miami = next(g_ for g_ in groups if g_[0] == 1 and g_[1] == 0)
    car = miami[2][0]                                               # Miami's own car (top of its group)
    s.press("cross"); time.sleep(3)
    s.press("cross")                                                # Day
    s._car_pick(car, "chicago")
    s.wait_for(s.in_level, 120, "in level (Chicago, Miami car)")
    time.sleep(3)
    log = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    txt = open(log[-1], encoding="utf-8", errors="replace").read() if log else ""
    pick = [l for l in txt.splitlines() if "C157 car select:" in l]
    s.check("game started with Miami's own car (1970 Buick Skylark)", bool(pick) and "Skylark" in pick[-1] and "demo" not in pick[-1],
            pick[-1] if pick else "no log line")
    s.screenshot("in_game")


# ---------------------------------------------------------------- research probes (06.11.)
def probe_blink(s):
    s.press("triangle"); time.sleep(2.5)

    def snap():
        b = s.ram(0x801CDCD8, 0x14 * 8)
        return tuple(int.from_bytes(b[0x14 * k + 8:0x14 * k + 10], "little", signed=True) for k in range(8)), s.word(0x801CDC80), s.word(0x801CDC8C)
    for rep in range(3):
        s.press("right", hold=0.08, gap=0.0)
        t0, last, log = time.time(), None, []
        while time.time() - t0 < 2.0:
            v = snap()
            if v != last:
                log.append("%.3f %s" % (time.time() - t0, v)); last = v
        s.record("blink", detail=" | ".join(log)[:2000])


def vram_dump(s, path):
    """the whole VRAM (1024 x 512, little-endian u16) through 128 x 128 vram_peek tiles (the server's cap)"""
    import numpy as np
    v = np.zeros((512, 1024), np.uint16)
    for ty in range(0, 512, 128):
        for tx in range(0, 1024, 128):
            hx = s.d.cmd("vram_peek", x=tx, y=ty, w=128, h=128)["hex"]
            v[ty:ty + 128, tx:tx + 128] = np.array([int(hx[i:i + 4], 16) for i in range(0, len(hx), 4)], np.uint16).reshape(128, 128)
    Path(path).write_bytes(v.tobytes())


def probe_vram(s):
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 5 + ["cross"]:
        s.press(b)
    time.sleep(1.5)
    for _ in range(7):
        s.press("down", gap=0.6)
    s.press("cross", gap=1.5); time.sleep(1.5)         # page 2, Chicago
    d = Path(os.environ["DUMP"])
    vram_dump(s, d / "vram_chi.bin")
    (d / "prims.bin").write_bytes(s.ram(0x801D2D00, 0xC0))
    s.press("cross", gap=1.5); time.sleep(1.5)         # Day / Night screen
    vram_dump(s, d / "vram_dn.bin")


def probe_dump(s):
    s.press("triangle"); time.sleep(2.5)
    Path(os.environ["DUMP"]).write_bytes(s.ram(0x800E6000, 0x2000))


def probe_ivcar(s):
    """(e) in game: the Interview with its beta car (grey) - one screenshot from the chase camera"""
    idx = glob.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / "cars" / "index.bin"))
    b = open(idx[0], "rb").read()
    n = struct.unpack_from("<I", b, 4)[0]
    row = next(i for i in range(n) if b[8 + 84 * i:8 + 84 * i + 32].rstrip(bytes(1)) == b"d1_interview_m07.cpk")
    s.menu("take_a_ride/interview/car=%d" % (row + 1))
    time.sleep(2)
    s.screenshot("interview_beta")


def spu_seg(s, name, button, secs=2.5):
    """SPU events (KEYON / KEYOFF / END_STOP ...) of one press: [(frame, kind, voice, addr, pitch)]"""
    s.d.cmd("spu_events_reset")
    s.press(button, hold=0.1, gap=0.0)
    time.sleep(secs)
    ev = s.d.cmd("spu_events", count=4096).get("events", [])
    out = [(e["frame"], e["kind"], e["v"], e["addr"], e["pitch"]) for e in ev]
    s.record("spu " + name, detail=" ".join("%d:%s:v%d:%s:%s" % x for x in out)[:3000])
    return out


def probe_snd(s):
    """(f) research: SPU events of the main menu confirm (reference), a city confirm, the weather confirm, a group confirm,
    + the FRONTEND overlay dump (DUMP dir) for the wipe code"""
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 5:
        s.press(b)
    time.sleep(1)
    spu_seg(s, "main menu confirm (Take a Ride)", "cross")
    if os.environ.get("DUMP"):
        Path(os.environ["DUMP"]).write_bytes(s.ram(0x801C0000, 0x10000))
    spu_seg(s, "city confirm (Miami)", "cross", 3.0)
    spu_seg(s, "weather confirm (Day)", "cross", 3.0)
    spu_seg(s, "group confirm", "cross", 3.0)
    spu_seg(s, "back (cars -> groups)", "triangle", 3.0)
    spu_seg(s, "back (groups -> weather)", "triangle", 3.0)
    spu_seg(s, "back (weather -> cities)", "triangle", 3.0)
    spu_seg(s, "move down", "down", 1.5)


def probe_geom(s):
    """(C206) the selector picture quad's screen size + the GPU display mode in the city list"""
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 5 + ["cross"]:
        s.press(b)
    time.sleep(2)
    for q in (0x801D2D10, 0x801D2D60):
        w = struct.unpack("<10I", s.ram(q, 40))
        xy = [(s16(w[i] & 0xFFFF), s16(w[i] >> 16)) for i in (2, 4, 6, 8)]
        uv = [(w[i] & 0xFF, (w[i] >> 8) & 0xFF) for i in (3, 5, 7, 9)]
        s.record("quad %08X" % q, detail="xy %s uv %s clut %04X tpage %04X" % (xy, uv, w[3] >> 16, w[5] >> 16))
    st = s.d.cmd("gpu_state")
    s.record("gpu_state", detail=json.dumps(st)[:1500])
    s.screenshot("citylist")


def frame_sig(s, f):
    """one drawn frame from the GP0 ring: (black bar rows covered, picture quad (y0, clut, tpage) or None, textured prims)"""
    r = s.d.cmd("gpu_frame_dump", frame=int(f), count=8192)
    bars, pic, tex = 0, None, 0
    for e in r.get("entries", []):
        op = int(e["op"], 16) if isinstance(e["op"], str) else int(e["op"])
        w = [int(x, 16) if isinstance(x, str) else int(x) for x in e.get("w", [])]
        if op in (0x28, 0x29) and len(w) >= 5 and (w[0] & 0xFFFFFF) == 0:
            xs = [s16(w[i] & 0xFFFF) for i in (1, 2, 3, 4)]; ys = [s16(w[i] >> 16) for i in (1, 2, 3, 4)]
            if max(xs) - min(xs) >= 300:
                bars += max(ys) - min(ys)
        elif 0x2C <= op <= 0x2F and len(w) >= 9:
            x0, y0 = s16(w[1] & 0xFFFF), s16(w[1] >> 16)
            if x0 == 160 and s16(w[3] & 0xFFFF) == 288:
                pic = (y0, w[2] >> 16, (w[4] >> 16) & 0xFFFF)
            else:
                tex += 1
        elif 0x24 <= op <= 0x27 or 0x64 <= op <= 0x7F or 0x2C <= op <= 0x2F or 0x34 <= op <= 0x3F:
            tex += 1
    return bars, pic, tex


def frames_from(s, f0, n=60, what=""):
    """per-frame signatures f0-4 .. f0+n (GP0 ring, frame = the runtime's frame count)"""
    out = []
    for f in range(f0 - 4, f0 + n):
        try:
            out.append((f,) + frame_sig(s, f))
        except Exception:
            out.append((f, -1, None, -1))
    runs, prev = [], None
    for f, b, p, t in out:
        k = "%d:%s:%d" % (b, ("%d/%04X/%04X" % p) if p else "-", t)
        if runs and runs[-1][0] == k:
            runs[-1][1] += 1
        else:
            runs.append([k, 1, f])
    s.record("frames " + what, detail=" | ".join("%d+%d %s" % (f, c, k) for k, c, f in runs)[:3000])
    return out


def press_frames(s, button, what, n=60, wait=1.5):
    f0 = s.d.frame() or 0
    s.press(button, hold=0.1, gap=0.0)
    time.sleep(wait)
    return frames_from(s, f0, n, what)


def probe_wipe(s):
    """(g) research: per-frame GP0 signature around a page turn (D2 -> D1) and weather -> groups"""
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 5 + ["cross"]:
        s.press(b)
    time.sleep(1.5)
    for _ in range(7):
        s.press("down", gap=0.5)
    press_frames(s, "cross", "page D1 -> D2")
    s.press("up", gap=0.6); time.sleep(0.8)                    # 'Driver 1 cities' row (wraps up from Chicago)
    s.record("cursor", detail="menu cursor %d" % s.word(MENU_CURSOR))
    press_frames(s, "cross", "page D2 -> D1")
    press_frames(s, "cross", "Miami -> weather", 90, 2.0)
    press_frames(s, "cross", "weather -> groups")
    press_frames(s, "triangle", "groups -> weather (back)")
    press_frames(s, "triangle", "weather -> cities (back)", 80)


# ---------------------------------------------------------------- round 2 (C213B f-k, C206 full covers; Infrastructure #45)
CLICK = "0x016F0"                                                 # Driver 1's select click (SPU voice 0, 4 frames)


def spu_click_ok(s, what, want_click=True):
    """(f) the select click plays to its end: after its KEYON no other KEYON on that voice before its END_STOP"""
    ev = s.d.cmd("spu_events", count=4096).get("events", [])
    ks = [e for e in ev if e["kind"] == "KEYON" and e["addr"] == CLICK]
    if not want_click:
        return
    if not ks:
        s.check("(f) %s: select click played" % what, False, "no click KEYON; events %s" % [(e["frame"], e["kind"], e["v"], e["addr"]) for e in ev][:8])
        return
    k = ks[-1]
    after = [e for e in ev if e["seq"] > k["seq"] and e["v"] == k["v"]]
    nxt = after[0] if after else None
    ok = nxt is None or nxt["kind"] in ("END_STOP", "KEYOFF") and nxt["frame"] - k["frame"] >= 3
    s.check("(f) %s: select click plays to its end" % what, ok,
            "click f%d v%d, next on the voice: %s" % (k["frame"], k["v"], ("%s %s f%d" % (nxt["kind"], nxt["addr"], nxt["frame"])) if nxt else "none"))


def wipe_order_ok(s, fr, what, forward=True, new_pic=None):
    """(g) the next screen's content only once the shutter is shut: frames before the first fully closed frame show the old
    screen (or bars only), frames after the last fully closed one show the new screen; a forward step closes over >= 3 frames"""
    base = fr[0][1]
    closed = [i for i, x in enumerate(fr) if x[1] >= base + 500]
    if not closed:
        s.check("(g) %s: shutter closed" % what, False, "no fully closed frame in %d frames (bars %s)" % (len(fr), [x[1] for x in fr][:40]))
        return
    i0, i1 = closed[0], closed[-1]
    old, new = (fr[0][2], fr[0][3]), (fr[-1][2], fr[-1][3])
    pre = fr[:i0]
    closing = [x for x in pre if base < x[1] < base + 500]
    bad1 = [x[0] for x in pre if not ((x[2], x[3]) == old or (x[2] is None and x[3] == 0))]
    post = fr[i1 + 1:]
    bad2 = [x[0] for x in post if x[2] != new[0] or (old[1] != new[1] and x[3] == old[1])]
    ok = not bad1 and not bad2 and (len(closing) >= 3 or not forward) and (new_pic is None or (new[0] and new[0][:2] == new_pic))
    s.check("(g) %s: new content only behind the closed shutter" % what, ok,
            "close frames %d, closed %d..%d, old %s new %s, early-new %s late-old %s" % (len(closing), fr[i0][0], fr[i1][0], old, new, bad1[:5], bad2[:5]))


def fe_step(s, button, what, n=60, forward=True, click=True, new_pic=None):
    f0 = s.d.frame() or 0
    s.d.cmd("spu_events_reset")
    s.fe_press(button, gap=0.3)
    if click and button == "cross":
        spu_click_ok(s, what)
    fr = frames_from(s, f0, n, what)
    if forward is not None:
        wipe_order_ok(s, fr, what, forward, new_pic)
    return fr


MIAMI_PIC = (182, 0x467C)


def run_b(s):
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 5:
        s.press(b)
    time.sleep(0.8)
    s.d.cmd("spu_events_reset")
    s.fe_press("cross", gap=0.5)
    spu_click_ok(s, "main menu -> Take a Ride (reference)")
    mk = s.word(MARK)
    s.check("marker C21B (round 2 on)", mk == 0x42313243, "%08X" % mk)
    cave = [s.word(CAVE + 4 * i) for i in range(8)]
    s.check("cave B at the frame flips, list draws as Driver 1", cave[3] == 0x1120CC36 and s.word(0x801C4B80) == 0x0C07383F
            and s.word(0x801C43B4) == 0x0C07383F and s.word(0x801C4B78) == 0x0C0706F5 and s.word(0x801C43AC) == 0x0C0706F5,
            "%08X %08X %08X" % (cave[3], s.word(0x801C4B80), s.word(0x801C43B4)))
    hx = s.word(0x9F082110 + 0xC0) & 0xFFFF
    s.check("(h) page title centred", hx == 320 and s.word(0x9F082110 + 0xC4) & 0xFFFF == 0x200, "x %d flags %04X" % (hx, s.word(0x9F082110 + 0xC4) & 0xFFFF))
    s.screenshot("b_city_list")
    # Miami -> weather (Driver 1's own confirm) -> groups -> Chicago's cars -> back x3
    fe_step(s, "cross", "Miami -> weather")
    screen_ok(s, "Miami weather", "Day")
    s.fe_press("down", gap=0.3); s.fe_press("down", gap=0.3)
    fe_step(s, "cross", "weather -> groups")
    g = screen_ok(s, "Miami groups", "Miami")
    names = [r[0] for r in g]
    s.check("(j) groups in Driver 1's order", names[:4] == ["Miami", "San Francisco", "Los Angeles", "New York"]
            and names.index("Chicago") > names.index("New York"), " | ".join(names))
    k = names.index("Chicago")
    for _ in range(k):
        s.fe_press("down", gap=0.2)
    fe_step(s, "cross", "group Chicago -> cars")
    screen_ok(s, "Chicago cars (from Miami)", "1970 Buick GSX")
    s.fe_press("down", gap=0.2)
    fe_step(s, "triangle", "cars -> groups (back)", forward=False, click=False)
    screen_ok(s, "back to groups", "Miami")
    fe_step(s, "triangle", "groups -> weather (back)", forward=False, click=False)
    screen_ok(s, "back to weather", "Day")
    fe_step(s, "triangle", "weather -> cities (back)", forward=False, click=False, new_pic=MIAMI_PIC)
    s.check("back to the city list, Miami", s.word(0x801CDE5C) == 2 and s.word(MENU_CURSOR) == 0,
            "screen %d cursor %d" % (s.word(0x801CDE5C), s.word(MENU_CURSOR)))
    # (i) Newtown / Interview / Desert: open on the groups (k: Desert too), Back -> the map list (no weather screen)
    for row, nm, own in ((4, "Newtown", "Newtown"), (5, "Interview", "Interview (beta)" if os.environ.get("CHI_C233") == "0" else "Interview"), (6, "Desert", "Desert")):
        for _ in range(row):
            s.fe_press("down", gap=0.2)
        time.sleep(0.5)
        fe_step(s, "cross", "%s -> groups" % nm)
        gg = screen_ok(s, "%s groups (k: no weather)" % nm, "Miami")
        s.check("%s: own group listed" % nm, own in [r[0] for r in gg], " | ".join(r[0] for r in gg))
        sc = []
        f0 = s.d.frame() or 0
        s.fe_press("triangle", gap=0.0)
        t0 = time.time()
        while time.time() - t0 < 4:
            sc.append(s.word(0x801CDE5C)); time.sleep(0.05)
        fr = frames_from(s, f0, 60, "%s back" % nm)
        wipe_order_ok(s, fr, "%s back -> map list" % nm, forward=False, new_pic=MIAMI_PIC)
        dnrows = [r[0] for r in rows(s)]
        s.check("(i) %s: Back goes straight to the map list" % nm, s.word(0x801CDE5C) == 2 and s.word(MENU_CURSOR) == 0,
                "screen %d cursor %d (screens seen %s)" % (s.word(0x801CDE5C), s.word(MENU_CURSOR), sorted(set(sc))))
        s.screenshot("b_back_%s" % nm.lower())
    # page turns with the covers (C206 full)
    for _ in range(7):
        s.fe_press("down", gap=0.2)
    time.sleep(0.6)
    c206_quad_check(s, "page row 'Driver 2 cities'", True)
    s.screenshot("b_cover_d2")
    fe_step(s, "cross", "page D1 -> D2")
    c206_quad_check(s, "Chicago row", True)
    s.fe_press("up", gap=0.6); time.sleep(0.6)
    s.screenshot("b_cover_d1")
    fe_step(s, "cross", "page D2 -> D1", new_pic=MIAMI_PIC)
    s.check("page D1: Miami row", s.word(MENU_CURSOR) == 0, "cursor %d" % s.word(MENU_CURSOR))
    # Desert game with a car of another group (k): Miami's own car through the runner's picker
    for _ in range(6):
        s.fe_press("down", gap=0.2)
    groups = s.car_groups("desert")
    miami = next(g_ for g_ in groups if g_[0] == 1 and g_[1] == 0)
    s.fe_press("cross", gap=0.5)
    s._car_pick(miami[2][0], "desert")
    s.wait_for(s.in_level, 120, "in level (Desert, Miami car)")
    time.sleep(3)
    log = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    txt = open(log[-1], encoding="utf-8", errors="replace").read() if log else ""
    pick = [l for l in txt.splitlines() if "C157 car select:" in l]
    s.check("(k) Desert started with Miami's own car", bool(pick) and "Skylark" in pick[-1] and s.word(0x80096834) == 6,
            "%s, CITY %d, %s" % (pick[-1] if pick else "no pick line", s.word(0x80096834),
                                 [l.split("driver.chicago: ")[-1] for l in txt.splitlines() if "Desert (car list)" in l or "C157 car pack" in l][-2:]))
    s.screenshot("b_desert_in_game")

"""C627-C631 cheats in action (Infrastructure #204 22.11.). SPD2 0x800933CC bits: 0x40 GIANT, 0x100 GHOST, 0x200 HORN JUMP,
0x400 FREEZE TIMER (switches CHI_C627 / C629 / C630 / C631 = 1 come with the session env). MODE:
  giant  - Take a Ride CITY (default chicago, NIGHT=1 night); GIANT=1 (default) sets the bit in the frontend before the level
           (the models are scaled at the level load), GIANT=0 = the same run without it (A/B). Records the size words (PBX / PBZ /
           PBS / CBXT[0].cz, cosmetics row 0 wheels / head light, model 0 radius, wheel size, camera words, reach) and frames:
           chase view standing, a traffic car held beside the player (CHI_C363_SHOW), a short drive, Tanner out of the car
           (EXIT=1, default on). POSE=x,z,h(rad) D1 first (e.g. a bridge / tunnel).
  ghost  - Take a Ride CITY: a traffic car and a police car (felony raised until a cop exists; NM=1: Nightmare's pursuers) are
           held in a line ahead of the player, then released (parked) and the player drives through both with GHOST on
           (GHOST=0: the same without the bit = the control). Checks: the player passes both, its damage stays, the held cars
           are not pushed. Frames every 0.2 s (SHOTS, default 14).
  hop    - Take a Ride CITY standing: R1 taps with HORN JUMP on: rise / landing per game frame (y, vy, wheel contact bytes),
           a second tap in the air = no new hop, a tap after the landing = a new hop; damage before / after. Frames.
  freeze1- Driver 1 Driving Games -> Pursuit (RACE 0) ROW 0 (Miami): the mission timer (0x800C71A0 flags / 0x800C71A4) for
           OFF_S (4) s without the bit, ON_S (14) s with FREEZE TIMER, OFF_S again; frames at the ON start / middle / end.
  freeze2- Driver 2 mission MISSION (default 1, 'the witness leaves' countdown) via the mission pages: the core's timer
           (status block) for OFF_S / ON_S / OFF_S as freeze1; the mission must still be running (no fail)."""
import importlib.util, math, os, struct, time
from pathlib import Path
from PIL import Image
from runner import session as _session

_E = os.environ
MODE = _E.get("MODE", "giant")
CITY = _E.get("CITY", "chicago")
SPD2, CAR0, REC, FC = 0x800933CC, 0x8009B0A4, 0x80098950, 0x800970D8
D2 = CITY in ("chicago", "havana", "vegas", "rio")
SHOWF = str(Path(_E.get("TEMP", ".")) / ("c627_show_%d.txt" % os.getpid()))
ENV = dict(_session.probe_env(), **{"CHI_C627": "1", "CHI_C628": "1", "CHI_C629": "1", "CHI_C630": "1", "CHI_C631": "1",
                                       "CHI_C627_LOG": "1", "CHI_C363_SHOW": SHOWF})
if MODE == "freeze2":
    ENV.update({"CHI_U2": "1", "CHI_U2_LOG": "1", "CHI_U2_TEST": "1", "CHI_C204": "1", "CHI_C288": "1"})
    os.environ.setdefault("RUNNER_SELECT_MISSION", "1")
SESSION = dict(day=_E.get("DAY", "var_m57_chi_day.lev"), night=_E.get("NIGHTLEV", "var_m57_chi_night.lev"), s4=True,
               dev_mode=True, env=ENV)


def sgn(v): return v - (1 << 32) if v >> 31 else v
def h16(s, a): v = s.word(a & ~3) >> (16 * ((a >> 1) & 1)) & 0xFFFF; return v - 0x10000 if v & 0x8000 else v


def setbit(s, b, on):
    w = s.word(SPD2)
    s.poke32(SPD2, (w | b) if on else (w & ~b))


def sheet(s, paths, name, cols=4):
    ims = [Image.open(p).convert("RGB") for p in paths if p and Path(p).exists()]
    if not ims: return
    w, h = ims[0].width, ims[0].height
    rows = (len(ims) + cols - 1) // cols
    sh = Image.new("RGB", (w * min(cols, len(ims)), h * rows))
    for k, im in enumerate(ims): sh.paste(im.resize((w, h)), ((k % cols) * w, (k // cols) * h))
    sh.save(str(s.dir / name))


def show(lines):
    with open(SHOWF, "w") as f:
        f.write("\n".join(lines) + "\n")


def unshow():
    try: os.remove(SHOWF)
    except OSError: pass


def start(s):
    if D2:
        s.menu("take_a_ride/%s%s/car=%d" % (CITY, "/night" if _E.get("NIGHT") == "1" else "", int(_E.get("CAR", "0"))))
    else:
        s.menu("take_a_ride/%s%s" % (CITY, "/night" if _E.get("NIGHT") == "1" else ""))
    s.wait_world(what="start %s" % CITY); time.sleep(1.5)
    if _E.get("POSE"):
        p = [float(v) for v in _E["POSE"].split(",")]
        s.pose(int(p[0]), int(p[1]), p[2] if len(p) > 2 else s.car(0)[3])


def ahead(s, d, side=0):
    x, y, z, h, _ = s.car(0)
    return int(x + math.sin(h) * d + math.cos(h) * side), int(z + math.cos(h) * d - math.sin(h) * side), h


def traffic(s, cop=None, near=None):
    """AI car slots (1..22) in use: (car, model, cop slot, state, dist)"""
    raw = s.ram(REC, 0x50 * 22)
    x0, _, z0, _, _ = s.car(0)
    out = []
    for i in range(22):
        st, cs, m = raw[0x50 * i + 1], raw[0x50 * i + 5], raw[0x50 * i + 0x10]
        if not st: continue
        if cop is not None and bool(cs) != cop: continue
        x, y, z, _, _ = s.car(i + 1)
        out.append((i + 1, m, cs, st, int(math.hypot(x - x0, z - z0))))
    return sorted(out, key=lambda r: r[4])


def words(s):
    m0 = s.word(0x800A1AB0)
    rad = h16(s, m0 + 8) if m0 else 0
    return dict(pbx=sgn(s.word(0x80093384)), pbz=sgn(s.word(0x80093388)), pbs=h16(s, 0x8009338C), cz=h16(s, 0x80093774),
                wheel0=(h16(s, 0x800A0E60), h16(s, 0x800A0E62), h16(s, 0x800A0E64)), head=(h16(s, 0x800A0E20), h16(s, 0x800A0E22), h16(s, 0x800A0E24)),
                radius=rad, model0="%08X" % m0, rim=sgn(s.word(0x80093394)), wdy=sgn(s.word(0x80093748)),
                cam=(sgn(s.word(0x80096A64)), sgn(s.word(0x8008A1E0)), sgn(s.word(0x80096A84))), reach=h16(s, CAR0 + 0x16),
                skc="%08X" % s.word(0x800937A4), shd=["%08X" % s.word(0x80093480 + 4 * k) for k in range(4)], spd2="%X" % s.word(SPD2))


def run_giant(s):
    g = _E.get("GIANT", "1") == "1"
    if g:
        s.press("triangle"); time.sleep(1.5)
        setbit(s, 0x40, True); time.sleep(0.5)
    start(s)
    w = words(s)
    s.record("size words (GIANT %d)" % g, detail=str(w))
    if g:
        s.check("GIANT bit in the level", s.word(SPD2) & 0x40 != 0, "%X" % s.word(SPD2))
        s.check("player box x 1.5 (PBX / PBZ > 250 / 700)", w["pbx"] > 250 and w["pbz"] > 700, "%d / %d" % (w["pbx"], w["pbz"]))
    shots = [s.screenshot("stand")]
    tr = [t for t in traffic(s, cop=False) if t[1] in (1, 2, 3, 4)]
    if tr:
        c = tr[0][0]
        x, z, h = ahead(s, 900, 700)
        d = int(((-h) % (2 * math.pi)) * 4096 / (2 * math.pi)) & 4095
        show(["%d %d %d %d" % (c, x, z, d)])
        time.sleep(2.5); shots.append(s.screenshot("beside"))
        x2, z2, _ = ahead(s, -700, 750)
        show(["%d %d %d %d" % (c, x2, z2, d)])
        time.sleep(2.5); shots.append(s.screenshot("beside_rear"))
        unshow(); time.sleep(0.5)
        s.record("beside car", detail="car %d model %d at %d %d" % (c, tr[0][1], x, z))
    s.hold("cross"); time.sleep(1.2); shots.append(s.screenshot("drive1")); time.sleep(0.4); shots.append(s.screenshot("drive2"))
    s.hold("square"); time.sleep(1.5); s.release(); time.sleep(1.0)
    shots.append(s.screenshot("stop"))
    s.record("after drive", detail="damage %d words %s" % (s.car(0)[4], words(s)))
    if _E.get("EXIT", "1") == "1":
        time.sleep(1.0)
        s.hold("up", "triangle"); f0 = s.word(FC)                  # Tanner out: UP + TRIANGLE at rest (c204_onfoot)
        s.wait_for(lambda: s.word(FC) - f0 >= 4, 5, "4 game frames", poll=0.01); s.release(); time.sleep(3.0)
        shots.append(s.screenshot("exit"))
        b = s.word(0x800939FC)
        s.record("exit", detail="car0 %s, Tanner? (see frame)" % (s.car(0)[:3],))
    sheet(s, shots, "giant_sheet.png", cols=4)
    s.check("alive", s.alive())


def run_ghost(s):
    g = _E.get("GHOST", "1") == "1"
    start(s)
    nm = _E.get("NM", "0") == "1"
    cops = []
    t0 = time.time()
    while time.time() - t0 < float(_E.get("COPWAIT", "40")):
        if nm: s.poke32(0x800933C8, 1)
        else: s.poke32(0x80097708, 0x1000)
        cops = traffic(s, cop=True)
        if cops: break
        time.sleep(0.5)
    s.record("cops", detail=str(cops[:3]))
    civ = [t for t in traffic(s, cop=False) if t[1] in (1, 2, 3, 4)]
    if not civ or not cops:
        s.check("a traffic car and a police car exist", False, "civ %s cops %s" % (civ[:2], cops[:2])); return
    c1, c2 = civ[0][0], cops[0][0]
    d1, d2 = int(_E.get("D1", "1800")), int(_E.get("D2", "3600"))
    x1, z1, h = ahead(s, d1); x2, z2, _ = ahead(s, d2)
    dd = int(((math.pi / 2 - h) % (2 * math.pi)) * 4096 / (2 * math.pi)) & 4095
    show(["%d %d %d %d" % (c1, x1, z1, dd), "%d %d %d %d" % (c2, x2, z2, dd)])
    s.poke32(0x80097708, 0); s.poke32(0x800933C8, 0)
    time.sleep(3.0)
    unshow(); time.sleep(0.6)
    p1, p2 = s.car(c1)[:3], s.car(c2)[:3]
    setbit(s, 0x100, g)
    px0, _, pz0, h0, dmg0 = s.car(0)
    s.record("line-up", detail="player (%d,%d) h %.2f dmg %d; civ car %d model %d at %s; cop car %d at %s; GHOST %d" % (px0, pz0, h0, dmg0, c1, civ[0][1], p1, c2, p2, g))
    shots = []
    s.hold("cross")
    n = int(_E.get("SHOTS", "14"))
    push = [0.0, 0.0]                                    # largest move of each held car that is not a respawn (> 5000 = pinged out)
    for k in range(n):
        shots.append(s.screenshot("g%02d" % k)); time.sleep(0.2)
        for j, (c, p0) in enumerate(((c1, p1), (c2, p2))):
            q = s.car(c)[:3]; mv = math.hypot(q[0] - p0[0], q[2] - p0[2])
            if mv < 5000: push[j] = max(push[j], mv)
    s.release()
    s.hold("square"); time.sleep(1.0); s.release()
    px1, _, pz1, _, dmg1 = s.car(0)
    along = (px1 - px0) * math.sin(h0) + (pz1 - pz0) * math.cos(h0)
    q1, q2 = s.car(c1)[:3], s.car(c2)[:3]
    m1, m2 = push
    s.record("result", detail="along %d, damage %d -> %d, civ moved %d, cop moved %d" % (along, dmg0, dmg1, m1, m2))
    if g:
        s.check("GHOST: the player drove past both cars", along > d2 + 600, "%d" % along)
        s.check("GHOST: no damage", dmg1 == dmg0, "%d -> %d" % (dmg0, dmg1))
        s.check("GHOST: the cars were not pushed", m1 < 150 and m2 < 150, "%d %d" % (m1, m2))
    else:
        s.check("control (GHOST off): a contact (damage or a pushed car or stopped short)", dmg1 != dmg0 or m1 > 150 or along < d1 + 400,
                "along %d dmg %d->%d moved %d" % (along, dmg0, dmg1, m1))
    sheet(s, shots, "ghost_sheet.png", cols=5)
    setbit(s, 0x100, False)


def run_giantab(s):
    """the SAME pose GIANT off / on (GIANT=0/1, two runs): a traffic car held parked right beside the player (SIDE, default 650,
    level with it), chase-view frame; Tanner out at the door (frame); pairs for the proof sheet"""
    g = _E.get("GIANT", "1") == "1"
    if g:
        s.press("triangle"); time.sleep(1.5)
        setbit(s, 0x40, True); time.sleep(0.5)
    start(s)
    s.record("size words (GIANT %d)" % g, detail=str(words(s)))
    if _E.get("BAR") == "1":                             # a police pack (CAR=1): R1 = siren + the player's light bar
        s.tap("r1", frames=3, gap=0.0); time.sleep(1.5)
        bar = [s.screenshot("ab_bar%d" % k) for k in range(2)]
        s.record("light bar", detail="COPF %X COPP %08X siren %X" % (s.word(0x800937DC), s.word(0x800937E0), s.word(0x80097080)))
        sheet(s, bar, "ab_bar.png", cols=2)
        return
    tr = [t for t in traffic(s, cop=False) if t[1] in (1, 2, 3, 4)]
    if not tr:
        s.check("a traffic car to hold", False, ""); return
    c = tr[0][0]
    side, along = int(_E.get("SIDE", "650")), int(_E.get("ALONG", "0"))
    x, z, h = ahead(s, along, side)
    d = int(_E.get("DIR", "-1"))
    if d < 0:                                            # the parked car parallel to the player: copy its yaw from a pose
        d = int(round((-h) % (2 * math.pi) * 4096 / (2 * math.pi))) & 4095
    show(["%d %d %d %d" % (c, x, z, d)])
    time.sleep(3.0)
    shots = [s.screenshot("ab_beside")]
    s.record("held", detail="car %d model %d at %d %d dir %d (player %s)" % (c, tr[0][1], x, z, d, s.car(0)[:4]))
    s.hold("up", "triangle"); f0 = s.word(FC)
    s.wait_for(lambda: s.word(FC) - f0 >= 4, 5, "4 game frames", poll=0.01); s.release(); time.sleep(3.0)
    shots.append(s.screenshot("ab_tanner"))
    unshow()
    sheet(s, shots, "ab_sheet.png", cols=2)


def samples(s, secs):
    out, t = [], time.time()
    while time.time() - t < secs:
        raw = s.ram(CAR0 + 0x18, 0x70)
        fc = s.word(FC)
        y, vy = struct.unpack_from("<i", raw, 4)[0], struct.unpack_from("<i", raw, 0x44 - 0x18)[0]
        wb = tuple(raw[0x78 - 0x18 + 4 * k] for k in range(4))
        if not out or fc != out[-1][0]: out.append((fc, y, vy, wb))
    return out


def c630_lines(s):
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    return [l for l in open(logs[-1], errors="replace") if "C630 f" in l] if logs else []


def gtap(s, button, n=2):
    """#225 C654 (SHARED GATE TEST EDIT, additive): a tap held for n GAME frames (0x800970D8) instead of s.tap's debug-server
    frames: a loaded / paced copy runs a game frame over several of those, and a 2-frame tap could fall between two pad reads
    (dropped: no 'horn press'). R1: held until the game's horn word 0x80097080 shows it (max 6 game frames), released until it
    reads 0 again (max 4), so every tap is one complete press the game saw."""
    f0 = s.word(FC); t = time.time()
    s.hold(button)
    while time.time() - t < 3.0:
        d = (s.word(FC) - f0) & 0xFFFFFFFF
        if d >= 6 or (d >= n and (button != "r1" or s.word(0x80097080) != 0)):
            break
        time.sleep(0.003)
    s.release(); f1 = s.word(FC)
    while time.time() - t < 5.0:
        d = (s.word(FC) - f1) & 0xFFFFFFFF
        if d >= 4 or (d >= 1 and (button != "r1" or s.word(0x80097080) == 0)):
            break
        time.sleep(0.003)


def run_hop(s):
    start(s)
    tap = (lambda b, frames=2, gap=0.0: gtap(s, b, frames)) if _E.get("GTAP", "1") == "1" else s.tap   # #225 C654
    setbit(s, 0x200, True); time.sleep(1.0)
    _, y0, _, _, dmg0 = s.car(0)
    n0 = len(c630_lines(s))
    tap("r1", frames=2, gap=0.0)
    sm = samples(s, 1.5)
    air = [p for p in sm if not any(p[3])]
    top = max(p[1] for p in sm) if sm else y0          # car +0x1C: y positive = up (trace 23.11.)
    s.record("hop 1", detail="y0 %d top %d (rise %d), airborne frames %d of %d samples: %s" % (y0, top, top - y0, len(air), len(sm), [(p[0], p[1], p[2]) for p in sm[:24]]))
    s.check("HORN JUMP: the car rose and left the ground", top - y0 > 150 and len(air) >= 2, "rise %d air %d" % (top - y0, len(air)))
    time.sleep(1.0)
    shots = []                                           # proof frames: a second hop
    tap("r1", frames=2, gap=0.0)
    for k in range(int(_E.get("HOPSHOTS", "6"))):
        shots.append(s.screenshot("hop%d" % k)); time.sleep(float(_E.get("HOPGAP", "0.05")))
    time.sleep(1.5)
    shots.append(s.screenshot("landed"))
    # a tap in the air: no new hop until the car has landed
    tap("r1", frames=2, gap=0.0)
    f0 = s.word(FC)
    s.wait_for(lambda: s.word(FC) - f0 >= 5, 5, "5 game frames", poll=0.01)
    tap("r1", frames=2, gap=0.0)
    time.sleep(2.0)
    ls = c630_lines(s)[n0:]
    s.record("C630 log", detail=" | ".join(l.strip()[15:100] for l in ls))
    presses = [l for l in ls if "horn press" in l]
    jumps = [l for l in ls if "horn jump" in l]
    s.check("one hop per landing (the tap in the air is refused)", any("hopping 1" in l for l in presses) and len(jumps) == len(presses) - 1,
            "%d presses %d jumps" % (len(presses), len(jumps)))
    _, _, _, _, dmg1 = s.car(0)
    s.check("no damage from normal hops", dmg1 == dmg0, "%d -> %d" % (dmg0, dmg1))
    cx, cz = sgn(s.word(0x8008A8F0)), sgn(s.word(0x8008A8F8))   # the camera: which car sits next to it (frame edge)
    near = []
    for c, m, cs, st, d in traffic(s)[:6]:
        x, y, z, _, _ = s.car(c)
        near.append("car %d model %d state %d cop %d: %d from the player, %d from the camera" % (c, m, st, cs, d, math.hypot(x - cx, z - cz)))
    s.record("cars near the camera", detail=" | ".join(near))
    sheet(s, shots, "hop_sheet.png", cols=3)
    setbit(s, 0x200, False)


def timer_phase(s, secs, read, name, shots, shot_at=()):
    vals, t = [], time.time()
    k = 0
    while time.time() - t < secs:
        vals.append((round(time.time() - t, 1), read()))
        if k < len(shot_at) and time.time() - t >= shot_at[k]:
            shots.append(s.screenshot("%s_%d" % (name, k))); k += 1
        time.sleep(0.5)
    s.record("timer %s" % name, detail=str(vals))
    return vals


def run_freeze1(s):
    """FREEZE TIMER on before the start (Trail Blazer's countdown starts at ~6 s), ON_S held, then OFF_S: it runs out"""
    s.press("triangle"); time.sleep(2)
    setbit(s, 0x400, True)
    for b in ["right"] * 4 + ["cross"]:
        s.press(b)
    time.sleep(1.5)
    for _ in range(int(_E.get("RACE", "3"))):
        s.press("down", gap=0.5)
    s.press("cross"); time.sleep(2)
    for _ in range(int(_E.get("ROW", "0"))):
        s.press("down", gap=0.6)
    s.press("cross"); time.sleep(2)
    s.press("cross")
    s._car_pick(0, "miami")
    s.wait_for(s.in_level, 120, "in level (driving game)")
    s.wait_world(what="driving game"); time.sleep(2)
    s.record("game", detail="mission %#x type %#x flags %#x timer %d SPD2 %X" % (s.word(0x80096808), s.word(0x800967F4), s.word(0x800C71A0), sgn(s.word(0x800C71A4)), s.word(SPD2)))
    rd = lambda: (s.word(0x800C71A0) & 0xFF, sgn(s.word(0x800C71A4)), s.word(FC))
    shots = []
    off = float(_E.get("OFF_S", "6")); on = float(_E.get("ON_S", "14"))
    b = timer_phase(s, on, rd, "on", shots, shot_at=(0.5, on / 2, on - 1.0))
    setbit(s, 0x400, False)
    c = timer_phase(s, off, rd, "off", shots, shot_at=(off - 1.0,))
    s.check("Driver 1 countdown (flags 8 set, 0x80 clear)", (b[0][1][0] & 0x88) == 8, "%#x" % b[0][1][0])
    bv = [v[1][1] for v in b]
    s.check("FREEZE TIMER: held over %.0f s" % on, max(bv) - min(bv) <= 0x222 * 2 and b[-1][1][2] - b[0][1][2] > 200,
            "%d .. %d over %d frames" % (min(bv), max(bv), b[-1][1][2] - b[0][1][2]))
    s.check("cheat off: the countdown runs (out)", c[-1][1][1] < c[0][1][1], "%d -> %d" % (c[0][1][1], c[-1][1][1]))
    sheet(s, shots, "freeze1_sheet.png", cols=4)


def run_freeze2(s):
    _spec = importlib.util.spec_from_file_location("u2m", str(Path(__file__).with_name("u2_mission.py")))
    U = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(U)
    st = U.start(s)
    rd = lambda: ((U.status(s) or {}).get("timer"), (U.status(s) or {}).get("state"), s.word(FC))
    t0, v0 = time.time(), rd()[0]
    while time.time() - t0 < 30 and rd()[0] == v0:      # the countdown starts after the mission's opening message
        time.sleep(0.3)
    s.record("countdown running", detail="%s -> %s after %.1f s" % (v0, rd()[0], time.time() - t0))
    shots = []
    off = float(_E.get("OFF_S", "4")); on = float(_E.get("ON_S", "14"))
    a = timer_phase(s, off, rd, "off1", shots)
    setbit(s, 0x400, True)
    b = timer_phase(s, on, rd, "on", shots, shot_at=(0.5, on / 2, on - 1.0))
    setbit(s, 0x400, False)
    c = timer_phase(s, off, rd, "off2", shots)
    s.check("OFF: the Driver 2 timer runs", a[-1][1][0] is not None and a[-1][1][0] < a[0][1][0], "%s -> %s" % (a[0][1][0], a[-1][1][0]))
    bv = [v[1][0] for v in b[1:] if v[1][0] is not None]
    s.check("FREEZE TIMER: Driver 2 timer held over %.0f s" % on, bv and max(bv) - min(bv) <= 1, "%s" % bv[:6])
    s.check("mission still running", all(v[1][1] == 1 for v in b), str([v[1][1] for v in b][:8]))
    s.check("OFF again: the timer runs", c[-1][1][0] < c[0][1][0], "%s -> %s" % (c[0][1][0], c[-1][1][0]))
    sheet(s, shots, "freeze2_sheet.png", cols=3)


def run(s):
    try:
        {"giant": run_giant, "giantab": run_giantab, "ghost": run_ghost, "hop": run_hop, "freeze1": run_freeze1, "freeze2": run_freeze2}[MODE](s)
    finally:
        unshow()

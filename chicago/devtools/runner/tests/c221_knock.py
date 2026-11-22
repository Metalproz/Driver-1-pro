"""C221 (Infrastructure #53 07.11.): a traffic car must not knock the car Tanner just left. Take a Ride CITY (default havana:
the Driver 2-driven special, car 2, stops alongside the player at the start, side 295-315 = gap ~11 to the Mini's 124 box),
get out like c204_getin (UP + TRIANGLE, again every 40 frames while refused), sampling every game frame: car 0 before, car
24 (the parked own car) for 90 frames after the exit, with the nearest other car in its frame (along / side). Records the
box words (PBX / PBZ, CBXT, SPBX) before and CBXT[0] / car 24's reach after. Check: car 24 moved < 150 in the 90 frames
(knocks were 200-3000; the exit's own creep <= 40 here, <= 122 in c204_leftslide). Package = probe env + run_env.
REPLAY=1 (default): then a Quick Replay compared frame by frame (CHI_C190_FLOG car hashes) + C204 log lines live = replay.
Found by #52 (c204_leftslide / c204_getin); cause + fix CHI_C204_LEFTBOX by #53 (NOTES 'C221').
C222 (#54): WALK=1 = Tanner walks away like c204_getin, then AFTER s watched: car 24 must not be shoved (< 150); records
how far the nearby cars moved and how much they turned on the spot (heading while position + wheel speed still = the
Driver 1 rest-rule turn CHI_C222 removes). CHI_C129_LOGCAR=2 logs the special's controls / brakeLength per frame."""
import glob, importlib.util, math, os, struct, time
from pathlib import Path
from runner import session as _session
os.environ.setdefault("CHI_C190_FLOG", "1")
os.environ.setdefault("CHI_C204_LOG", "1")
REPLAY = os.environ.get("REPLAY", "1") != "0"
WATCH = float(os.environ.get("WATCH", "0"))
# C222 (#54): WALK=1 = Tanner walks away like c204_getin (WALKSEQ "pad[+pad]:frames,..."; default getin's cross 40, right
# 20, cross 25), then AFTER s watched (car 24 and the cars that were within 1500 of it)
WALK = os.environ.get("WALK", "0") != "0"
AFTER = float(os.environ.get("AFTER", "20"))
WALKSEQ = [(tuple(a.split(":")[0].split("+")), int(a.split(":")[1])) for a in
           os.environ.get("WALKSEQ", "cross:40,-:10,right:20,cross:25,-:10").split(",")]
ENV = _session.probe_env()
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "havana")
WAIT = float(os.environ.get("WAIT", "2"))
_spec = importlib.util.spec_from_file_location("c204_getin_mod", Path(__file__).with_name("c204_getin.py"))
gi = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(gi)
CAR0, CSZ, REC, FC = 0x8009B0A4, 0x18C, 0x80098950, 0x800970D8
PBX, CBXT = 0x80093384, 0x80093770


def cars(s):
    raw = s.ram(CAR0, 25 * CSZ); rec = s.ram(REC, 23 * 0x50); out = {}
    for i in range(25):
        o = i * CSZ
        if i and i < 24 and rec[(i - 1) * 0x50 + 1] == 0:
            continue
        x, y, z = struct.unpack_from("<3i", raw, o + 0x18)
        out[i] = dict(m=raw[o + 2], ct=raw[o + 3], x=x, z=z, h=struct.unpack_from("<i", raw, o + 0xF8)[0] & 4095,
                      ws=struct.unpack_from("<i", raw, o + 0x104)[0],
                      st=rec[(i - 1) * 0x50 + 1] if 0 < i < 24 else -1)
    return out


def rel(a, b):
    """b's centre in a's frame: along a's heading, sideways"""
    h = a["h"] * math.pi / 2048.0; dx, dz = b["x"] - a["x"], b["z"] - a["z"]
    return dx * math.sin(h) + dz * math.cos(h), dx * math.cos(h) - dz * math.sin(h)


def near(c, ref, skip):
    best = None
    for i, v in c.items():
        if i in skip:
            continue
        d = math.hypot(v["x"] - ref["x"], v["z"] - ref["z"])
        if d < 3000 and (best is None or d < best[0]):
            best = (d, i)
    return best[1] if best else None


def run(s):
    s.menu("take_a_ride/%s" % CITY); s.wait_world(what=CITY); time.sleep(WAIT)
    gi.stop(s)
    raw = s.ram(PBX, 8); cb = s.ram(CBXT, 48); sp = s.ram(0x800933AC, 8)
    s.record("boxes", detail="PBX/PBZ %s CBXT %s SPBX/Z %s" % (struct.unpack("<2i", raw), struct.unpack("<24h", cb),
                                                                struct.unpack("<2i", sp)))
    # like c204_getin.get_out (the timing #52 saw the knocks with): UP + TRIANGLE, again 40 frames later while refused;
    # every game frame sampled (car 0 before, car 24 after the exit)
    f0 = s.word(FC); last = -1; rows = []; out_f = None; first = None; worst = 0; press = f0; held = False; hf = 0
    while True:
        f = s.word(FC)
        if f == last:
            time.sleep(0.001); continue
        last = f
        if out_f is None and not held and f >= press:
            s.hold("up", "triangle"); held = True; hf = f
        if held and f >= hf + 3:
            s.release(); held = False; press = f + 40
        if out_f is None and gi.foot(s):
            out_f = f
            if held:
                s.release(); held = False
        k = 24 if out_f is not None else 0
        c = cars(s)
        if k not in c:
            break
        me = c[k]
        if out_f is not None:
            if first is None:
                first = me
            worst = max(worst, math.hypot(me["x"] - first["x"], me["z"] - first["z"]))
        j = near(c, me, {0, 24})
        r = "f%d car%d x %d z %d h %d ws %d" % (f, k, me["x"], me["z"], me["h"], me["ws"])
        if j is not None:
            a, sd = rel(me, c[j])
            r += " | car %d m%d st%d along %d side %d ws %d h %d" % (j, c[j]["m"], c[j]["st"], a, sd, c[j]["ws"], c[j]["h"])
        rows.append(r)
        if (out_f is not None and f > out_f + 90) or f > f0 + 900:
            break
    s.record("frames", detail="\n".join(rows))
    s.record("boxes after the exit", detail="CBXT[0] %s car 24 reach %d (LEFTBOX: CBXT[0] half x / z = PBX / PBZ)" % (
        struct.unpack("<4h", s.ram(CBXT, 8)), struct.unpack("<h", s.ram(CAR0 + 24 * CSZ + 0x16, 2))[0]))
    if WATCH > 0 and out_f is not None:                  # WATCH=s: Tanner stands still, car 24 + the nearest car watched
        rows = []; t = time.time(); w0 = cars(s).get(24); late = 0
        while time.time() - t < WATCH and w0:
            c = cars(s); me = c.get(24)
            if not me:
                break
            j = near(c, me, {0, 24}); f = s.word(FC)
            late = max(late, math.hypot(me["x"] - w0["x"], me["z"] - w0["z"]))
            r = "f%d car24 x %d z %d h %d ws %d" % (f, me["x"], me["z"], me["h"], me["ws"])
            if j is not None:
                a, sd = rel(me, c[j])
                r += " | car %d m%d st%d along %d side %d ws %d h %d" % (j, c[j]["m"], c[j]["st"], a, sd, c[j]["ws"], c[j]["h"])
            rows.append(r); gi.frames(s, 4)
        s.record("watch", detail="\n".join(rows))
        s.check("left car stays while traffic moves on (WATCH s: moved < 150)", late < 150, "max moved %d" % late)
    if WALK and out_f is not None:                       # C222 (#54): Tanner walks away (WALKSEQ), then AFTER s
        rows = []; w0 = cars(s).get(24); late = 0; t = time.time(); held = False; last = -1; carmove = {}
        c_start = cars(s); prevc = {}; spin = {}
        seq = list(WALKSEQ); seg_end = None
        while time.time() - t < AFTER + 6 and w0:
            f = s.word(FC)
            if f == last:
                time.sleep(0.002); continue
            last = f
            if seq and (seg_end is None or f >= seg_end):
                if held:
                    s.release(); held = False
                pads, n = seq.pop(0); seg_end = f + n
                if pads != ("-",):
                    s.hold(*pads); held = True
            elif not seq and held and f >= seg_end:
                s.release(); held = False
            c = cars(s); me = c.get(24)
            if not me:
                break
            late = max(late, math.hypot(me["x"] - w0["x"], me["z"] - w0["z"]))
            for i, v in c.items():
                if i in c_start and 0 < i < 24 and math.hypot(c_start[i]["x"] - w0["x"], c_start[i]["z"] - w0["z"]) < 1500:
                    carmove[i] = max(carmove.get(i, 0), math.hypot(v["x"] - c_start[i]["x"], v["z"] - c_start[i]["z"]))
                    p = prevc.get(i)                     # turning on the spot (position still, heading changing)
                    if p and v["x"] == p["x"] and v["z"] == p["z"] and v["ws"] == 0:
                        spin[i] = spin.get(i, 0) + abs((v["h"] - p["h"] + 2048) % 4096 - 2048)
                    prevc[i] = v
            j = near(c, me, {0, 24}); t0 = c.get(0, {})
            r = "f%d car24 x %d z %d h %d ws %d | tanner %d %d" % (f, me["x"], me["z"], me["h"], me["ws"], t0.get("x", 0), t0.get("z", 0))
            if j is not None:
                a, sd = rel(me, c[j])
                r += " | car %d m%d st%d along %d side %d ws %d h %d" % (j, c[j]["m"], c[j]["st"], a, sd, c[j]["ws"], c[j]["h"])
            rows.append(r)
        if held:
            s.release()
        s.record("walk away", detail="\n".join(rows))
        s.record("nearby cars moved", detail=" ".join("car %d %d" % kv for kv in sorted(carmove.items())))
        s.record("nearby cars turned on the spot (heading units while still)", detail=" ".join("car %d %d" % kv for kv in sorted(spin.items())))
        s.check("left car not shoved after Tanner walks away (moved < 150)", late < 150, "max moved %d" % late)
    s.check("got out", out_f is not None, "f%s" % out_f)
    s.check("left car not knocked (moved < 150 in 90 frames)", worst < 150, "max moved %d" % worst)
    if not REPLAY:
        return
    gi.frames(s, 60)
    f_rec = s.word(FC)
    s.quick_replay()                                  # C447 (#152): C442 lost-press safety (was start, 5 x down, cross, left, cross)
    s.wait_for(lambda: s.word(FC) < 100, 40, "replay restarted")
    t = time.time(); last = 0; still = 0
    while time.time() - t < 90:
        f = s.word(FC)
        if f == last:
            still += 1
            if still > 40: break
        else:
            still = 0; last = f
        time.sleep(0.05)
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs else str(s.copy_dir / "run.log")
    runs = [[]]; lastf = -1; c204 = [[]]
    for l in open(src, errors="replace"):
        if "C204 level start" in l:
            c204.append([])
        elif "C204 f" in l and "Tanner drawn" not in l and "C204 snd" not in l:
            c204[-1].append(l.split("C204 ", 1)[1].strip())
        if "C190F " not in l: continue
        p = l.split("C190F ", 1)[1].split(); f = int(p[0][1:])
        if f < lastf: runs.append([])
        lastf = f; runs[-1].append((f, p))
    if len(runs) < 2:
        s.check("per-frame log has a live run and a replay", False, "%d runs" % len(runs)); return
    live, rep = dict(runs[-2]), dict(runs[-1])
    common = sorted(set(live) & set(rep))
    diff = [f for f in common if live[f][1:] != rep[f][1:]]
    s.check("replay bit-exact (every car at every frame)", not diff and len(common) > 0.9 * len(live),
            ("frame %d differs" % diff[0]) if diff else "%d frames" % len(common))
    s.check("replay reaches the recorded end", last >= f_rec - 30, "last %d recorded %d" % (last, f_rec))
    lv, rp = (c204[-2], c204[-1]) if len(c204) >= 3 else ([], [])
    n = min(len(lv), len(rp))
    s.check("C204 log lines live = replay", n > 5 and lv[:n] == rp[:n], "live %d, replay %d; first diff %s" % (
        len(lv), len(rp), next(((a, b) for a, b in zip(lv, rp) if a != b), None)))

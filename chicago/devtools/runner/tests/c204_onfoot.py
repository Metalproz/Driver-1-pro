"""C204 stage 1a (Infrastructure #25): on foot in Take a Ride CITY with the option on (CHI_C204=1 unless C204=0):
get out (UP + TRIANGLE at rest), get straight back in (TRIANGLE), get out again, run, turn, stand (watch), walk back;
then (REPLAY=1, default) a Quick Replay and the per-frame comparison live vs replay (CHI_C190_FLOG car hashes + the C204
log lines). C204=0 runs the same inputs with the option off (Driver 1: nothing happens on foot, replay exact)."""
import glob, math, os, struct, time

os.environ.setdefault("CHI_C190_FLOG", "1")
os.environ.setdefault("CHI_C204_LOG", "1")
ON = os.environ.get("C204", "1") != "0"
if os.environ.get("C204") == "opt":          # the Mods option itself (state.toml), no CHI_C204 override
    os.environ.pop("CHI_C204", None)
    os.environ["CHI_FEATURES_ON"] = ",".join(filter(None, [os.environ.get("CHI_FEATURES_ON"), "driver.personal:on-foot"]))
else:
    os.environ["CHI_C204"] = "1" if ON else "0"
CITY = os.environ.get("CITY", "miami")
REPLAY = os.environ.get("REPLAY", "1") != "0"
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC = 0x800970D8
CAR0, CAR24, REC23 = 0x8009B0A4, 0x8009B0A4 + 24 * 0x18C, 0x80098950 + 23 * 0x50
W_JOIN, J_FOOT, J_ORIG = 0x80023244, 0x08008C9E, 0x0C007FC9


def state(s):
    j = s.word(W_JOIN)
    r = s.ram(REC23, 4)
    c0 = s.ram(CAR0, 0x30)
    c24 = s.ram(CAR24, 0x30)
    return {"foot": j == J_FOOT, "join": j, "rec23": r[1], "car0": struct.unpack_from("<3i", c0, 0x18),
            "car24": struct.unpack_from("<3i", c24, 0x18), "felony": s.word(0x80097708), "cam": (s.word(0x80096A64), s.word(0x8008A1E0) - (1 << 32) if s.word(0x8008A1E0) >> 31 else s.word(0x8008A1E0))}


def ped_tanner(s):
    raw = s.ram(0x800BFA7C, 20 * 0x58)
    for i in range(20):
        p = raw[i * 0x58:(i + 1) * 0x58]
        if struct.unpack_from("<I", p, 0x3C)[0] & 0x10 and p[0x56] == 7:
            return i, struct.unpack_from("<3i", p, 0)
    return None


def tap(s, *b, hold=0.25, after=1.0, frames=3):
    """press for a few GAME frames (a held TRIANGLE after getting out is Driver 2's 'get in' on foot)"""
    bits = {"up": 0x1000, "triangle": 0x10, "cross": 0x40, "square": 0x80}
    want = sum(bits.get(x, 0) for x in b)
    s.hold(*b)
    t = time.time()
    while (s.word(0x8009705C) & want) != want and time.time() - t < 3.0:   # the game frame's (recorded) pad has it
        time.sleep(0.005)
    f0 = s.word(FC)
    while s.word(FC) < f0 + frames - 1 and time.time() - t < 3.0:
        time.sleep(0.005)
    s.release(); time.sleep(after)


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY)
    time.sleep(2.0)
    st0 = state(s)
    s.record("start", detail=str(st0))
    tap(s, "up", "triangle")
    st = state(s)
    s.record("after exit", detail="%s ped %s" % (st, ped_tanner(s)))
    if ON:
        tanner3d = os.environ.get("CHI_TANNER") == "1" and os.environ.get("CHI_TANNER_3D") != "0"   # 1c: no stand-in ped
        s.check("got out (code word, parked car in record 23, %s)" % ("3D Tanner, no stand-in ped" if tanner3d else "stand-in ped"),
                st["foot"] and st["rec23"] == 1 and ((ped_tanner(s) is None) if tanner3d else (ped_tanner(s) is not None)), str(st))
    else:
        s.check("option off: nothing happens", not st["foot"] and st["join"] == J_ORIG and st["rec23"] == 0, str(st))
    tap(s, "triangle", hold=0.15, after=1.3)
    st = state(s)
    s.record("after get in", detail=str(st))
    if ON:
        s.check("back in the own car", not st["foot"] and st["join"] == J_ORIG and st["rec23"] == 0 and ped_tanner(s) is None, str(st))
    tap(s, "up", "triangle")
    st1 = state(s)
    s.hold("cross"); time.sleep(2.0); s.release(); time.sleep(0.3)
    st2 = state(s)
    d = math.hypot(st2["car0"][0] - st1["car0"][0], st2["car0"][2] - st1["car0"][2])
    s.record("ran 2 s", detail="moved %d, %s" % (d, st2))
    if ON:
        s.check("runs (moved > 1500 in 2 s; parked car stays)", d > 1500 and math.hypot(st2["car24"][0] - st1["car24"][0], st2["car24"][2] - st1["car24"][2]) < 50,
                "moved %d" % d)
        s.check("on-foot camera words", st2["cam"] == (1122, -290), str(st2["cam"]))
        s.check("no felony on foot (Driver 2)", st2["felony"] == 0, str(st2["felony"]))
    s.screenshot("running")
    s.hold(os.environ.get("TURN", "right")); time.sleep(0.7); s.hold("cross"); time.sleep(1.0); s.release()   # #215: TURN=left (MIRROR route checks)
    time.sleep(5.0)
    s.screenshot("standing")
    s.hold("square"); time.sleep(1.0); s.release(); time.sleep(0.5)
    st3 = state(s)
    s.record("end", detail="%s ped %s" % (st3, ped_tanner(s)))
    if not REPLAY:
        return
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
    s.screenshot("replay_end")
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs else str(s.copy_dir / "run.log")
    runs = [[]]; lastf = -1
    c204 = [[]]
    for l in open(src, errors="replace"):
        if "C204 level start" in l:
            c204.append([])
        elif "C204 f" in l and "Tanner drawn" not in l:   # 1c: draw lines depend on the (replay) camera, not on game state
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
    det = ""
    if diff:
        a_, b_ = live[diff[0]], rep[diff[0]]
        det = "frame %d: player live %s replay %s" % (diff[0], a_[2:6], b_[2:6])
    s.record("replay vs live per frame", detail="%d common, %d differ %s" % (len(common), len(diff), det))
    s.check("replay bit-exact (every car at every frame)", not diff and len(common) > 0.9 * len(live), det or "%d frames" % len(common))
    s.check("replay reaches the recorded end", last >= f_rec - 30, "last %d recorded %d" % (last, f_rec))
    if ON:
        lv, rp = (c204[-2], c204[-1]) if len(c204) >= 3 else ([], [])
        n = min(len(lv), len(rp))
        same = n > 5 and lv[:n] == rp[:n]
        s.check("Tanner's log lines live = replay", same, "live %d lines, replay %d; first diff %s" % (
            len(lv), len(rp), next(((a, b) for a, b in zip(lv, rp) if a != b), None)))

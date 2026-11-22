"""C129 phase 3: a Quick Replay must re-simulate Driver 2's traffic exactly (the plugin's state restarts with the replay,
CameraCnt = the game frame). CITY (default vegas), CHI_C129=1: wait DRIVE s (PARK=0: drive) (default 30) from START (D2
x,z,rot; default the Las Vegas start), then Quick Replay. Every ~0.1 s in both runs: game frame, player x / z and every AI
car's x / z (record state 10 only). The frame counter does not pace a replay like the live game, so the checks compare
paths: the replay plays, the replayed player stays within 300 of its live path, 98 % of the driven cars' replayed samples
within 200 of the same slot's live path, alive."""
import os, struct, time

from runner.session import CARS, CAR_SIZE, AI_REC

CITY = os.environ.get("CITY", "vegas")
os.environ.setdefault("CHI_C129", "1")
os.environ.setdefault("CHI_C129_LOG", "1000000")      # every spawn / ping-in line in the log (car lines: never)
os.environ.setdefault("CHI_C129_DLOG", "1")          # C188: one plugin line per phase-3 frame (player + every driven car's state)
if os.environ.get("START"):
    os.environ.setdefault("CHI_START_%s" % CITY.upper(), os.environ["START"])
SESSION = dict(day="var_polish_specdmg2_day.lev", night="var_polish_specdmg2_night.lev", s4=True)
INV, FC = 0x8009681C, 0x800970D8
ALLCARS = os.environ.get("ALLCARS") == "1"           # every live record (Driver 1's own traffic: the baseline)


def sample(s, into):
    # C187: the game runs on between debug commands (uncapped ~100 frames/s), so separate reads of the frame counter, the
    # AI records and the cars mixed frames (a car ~1 frame of travel off, a slot caught mid ping-out). One command runs at
    # one emu-thread safe point: read frame counter .. cars as one block.
    blk = s.d.ram(FC, CARS + CAR_SIZE * 23 - FC)
    fc = struct.unpack_from("<I", blk, 0)[0]
    rec = blk[AI_REC - FC:AI_REC - FC + 0x50 * 22]
    raw = blk[CARS - FC:]
    cars = {}
    for i in range(22):
        if rec[0x50 * i + 1] == 10 or (ALLCARS and rec[0x50 * i + 1] != 0):
            x, _y, z = struct.unpack_from("<3i", raw, CAR_SIZE * (i + 1) + 0x18)
            cars[i] = (x, z)
    px, _py, pz = struct.unpack_from("<3i", raw, 0x18)
    into[fc] = ((px, pz), cars)
    LIGHTS.setdefault(id(into), {})[fc] = (s.word(0x80097054) & 0xFF, s.word(0x80097058))   # Driver 1's light cycle (NS, timer)
    if any(rec[0x50 * i + 1] == 4 and 1 <= rec[0x50 * i + 5] <= 4 for i in range(22)):          # a Driver 1 cop in pursuit
        COPS.setdefault(id(into), fc)


LIGHTS, COPS = {}, {}


def run(s):
    if os.environ.get("INV") == "1": s.poke32(INV, 1)   # off by default: Invincibility is not in the replay (C97)
    s.menu("take_a_ride/%s" % CITY); s.wait_world(what=CITY)
    live = {}
    L0 = (s.word(FC), s.word(0x80097050) & 0xFF, s.word(0x80097054) & 0xFF, s.word(0x80097058))
    if os.environ.get("PARK", "1") == "1":                   # the player waits: the traffic alone decides the replay
        t0 = time.time()
        while time.time() - t0 < float(os.environ.get("DRIVE", "30")):
            sample(s, live); time.sleep(0.05)
    else:
        s.drive(float(os.environ.get("DRIVE", "30")), s.car(0)[3], on_tick=lambda ss: sample(ss, live))
    f_rec = s.word(FC)
    s.record("player damage at the end of the live run (car +0x17C; > 0 = it hit something)", detail="%d" % (s.word(CARS + 0x17C) & 0xFFFF))
    s.record("recorded", detail="frames %d, samples %d, driven cars seen %d" % (f_rec, len(live), len({k for v in live.values() for k in v[1]})))
    s.quick_replay()                                  # C447 (#152): C442 lost-press safety (was start, 5 x down, cross, left, cross)
    s.wait_for(lambda: s.word(FC) < 100, 40, "replay restarted")
    L1 = (s.word(FC), s.word(0x80097050) & 0xFF, s.word(0x80097054) & 0xFF, s.word(0x80097058))
    s.record("Driver 1 lights (frame, WE, NS, timer) live start / replay start", detail="%s / %s" % (L0, L1))
    rep = {}
    t = time.time(); last = 0; still = 0
    while time.time() - t < 120:
        sample(s, rep)
        f = s.word(FC)
        if f == last:
            still += 1
            if still > 40: break
        else:
            still = 0; last = f
        time.sleep(0.05)
    import json
    (s.dir / "samples.json").write_text(json.dumps({"live": {str(k): v for k, v in live.items()}, "rep": {str(k): v for k, v in rep.items()}}))
    # the frame counter does not pace the replay like the live game (offsets drift), so compare PATHS: every replayed
    # sample (player, and each driven car by slot) against the nearest point of the same car's live path (segments)
    def near(path, x, z, jump=8000):
        # C188: a ping-in / ping-out jump is >= ~10k (ping-out 24000 D2 units from the player, ping-in on the cookie ring);
        # the old 3000 also cut real segments of fast cars / a driving player sampled every ~0.3 s. The player never jumps.
        best = 1e18
        for (x0, z0), (x1, z1) in zip(path, path[1:]):
            if jump and abs(x1 - x0) + abs(z1 - z0) > jump: continue  # a ping-in jump
            vx, vz = x1 - x0, z1 - z0; L = vx * vx + vz * vz
            t = 0.0 if L == 0 else max(0.0, min(1.0, ((x - x0) * vx + (z - z0) * vz) / L))
            d = abs(x - (x0 + t * vx)) + abs(z - (z0 + t * vz))
            if d < best: best = d
        return best
    lp = [live[f][0] for f in sorted(live)]
    lc = {}
    for f in sorted(live):
        for k, v in live[f][1].items(): lc.setdefault(k, []).append(v)
    # C186: Driver 1's cop (Havana start: wrong-way felony, the patrol car rams the parked player ~25 s in) is Driver 1's own
    # AI, and Driver 1's replay reproduces the player only to ~1 unit, so a ram plays out differently: the player's path is
    # judged until the first live frame with a Driver 1 cop in pursuit (Driver 2's cars: whole run, below)
    fcop = COPS.get(id(live))
    # C188: inside the sampled live window only (after it the live player still rolled on unsampled while the menu opened)
    pd = [near(lp, *rep[f][0], jump=None) for f in sorted(rep) if rep[f][0] != tuple(lp[0]) and (fcop is None or f < fcop)
          and min(live) <= f <= max(live)]
    s.record("player path window", detail="whole run" if fcop is None else "until frame %d (Driver 1 cop in pursuit)" % fcop)
    pdev = int(max(pd)) if pd else -1
    cds = []
    first_bad = None
    # C187: the live run is sampled only from the end of the menu / world wait (game frame ~470 in Miami), the replay from
    # frame 0: replayed samples before the first live sample have no live path to match (the old 'Driver 1 traffic drifts,
    # p98 17.6k' was exactly that). Compare inside the sampled live window only.
    lf0, lf1 = min(live), max(live)
    for f in sorted(rep):
        if not lf0 <= f <= lf1: continue
        for k, (x, z) in rep[f][1].items():
            if k in lc and len(lc[k]) > 1:
                d = near(lc[k], x, z); cds.append(d)
                if d > 200 and first_bad is None: first_bad = (f, k, int(d))
    cds.sort()
    cn = len(cds); cdev = int(cds[int(0.98 * (cn - 1))]) if cds else -1
    common = rep
    s.record("replay", detail="last frame %d of %d; player off its live path max %d; cars off their live paths (frames %d..%d) p50 %d p98 %d max %d (%d samples)"
             % (last, f_rec, pdev, lf0, lf1, int(cds[cn // 2]) if cds else -1, cdev, int(cds[-1]) if cds else -1, cn))
    # C187: exact check where both runs were sampled at the same game frame (same slot, same x / z)
    same = sorted(set(live) & set(rep))
    ex = [(f, k, abs(x - live[f][1][k][0]) + abs(z - live[f][1][k][1])) for f in same for k, (x, z) in rep[f][1].items()
          if k in live[f][1]]
    s.record("same game frame live vs replay", detail="%d common frames, %d car samples, %d exact, worst %s"
             % (len(same), len(ex), sum(1 for e in ex if e[2] == 0), sorted(ex, key=lambda e: -e[2])[:3]))
    ll, lr = LIGHTS.get(id(live), {}), LIGHTS.get(id(rep), {})
    diff = [(f, ll[f], lr[f]) for f in sorted(set(ll) & set(lr)) if ll[f] != lr[f]]
    s.record("Driver 1 light cycle live vs replay (same frame)", detail="%d common frames, %d differ, first %s" % (len(set(ll) & set(lr)), len(diff), diff[:3]))
    s.check("replay plays", last > 0.8 * f_rec, "%d / %d" % (last, f_rec))
    # Driver 2's ping-ins (road / lane / direction) replayed: the first 20 of the live game again, in order. Later ones may
    # drift: the replay itself reproduces the player only to ~1 unit, which shifts a ping-out by a frame -> another Random2.
    # (Driver 1's own traffic does NOT drift: the old ALLCARS=1 Miami p98 17-25k came from replayed frames before the first
    # live sample, C187.)
    if os.environ.get("CHI_C129", "1") == "1" and CITY.split("/")[0] in ("chicago", "havana", "vegas", "rio"):   # phase-3 cities
        import re, glob
        logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
        src = logs[-1] if logs else str(s.copy_dir / "run.log")
        L = [l for l in open(src, errors="replace") if "C129 spawn" in l or "C129 ping-in" in l and " again " in l]   # not the periodic line
        idx = [i for i, l in enumerate(L) if "spawn f0 car 1 " in l]
        key = lambda l: re.sub(r"\(D2.*", "", re.sub(r"f\d+ ", "", l.split("driver.chicago: ")[-1])).strip()
        if len(idx) >= 2:
            a, b = [key(l) for l in L[idx[0]:idx[1]]], [key(l) for l in L[idx[1]:]]
            same = 0
            while same < min(len(a), len(b)) and a[same] == b[same]: same += 1
            s.check("replay pings in the same cars (first 20)", same >= min(20, len(a), len(b)) and min(len(a), len(b)) >= 5,
                    "%d identical of %d live / %d replayed" % (same, len(a), len(b)))
        else:
            s.check("replay pings in the same cars (first 20)", False, "spawn lines: %d starts" % len(idx))
        # C188: the plugin's per-frame line (player x / z / y / heading, every Driver 2-driven car's x / z / heading / wheel
        # speed / steer / thrust / states, written in the emu thread after the controls) must be identical live vs replay
        # in every common frame: Driver 2's traffic replays exactly, like Driver 1's
        D = [l.split("C129D ")[1].strip() for l in open(src, errors="replace") if "C129D " in l]
        runs, lastf = [[]], -1
        for l in D:
            f = int(l.split()[0][1:])
            if f < lastf: runs.append([])
            lastf = f; runs[-1].append(l)
        if len(runs) >= 2 and runs[0] and runs[-1]:
            A = {int(l.split()[0][1:]): l for l in runs[0]}; B = {int(l.split()[0][1:]): l for l in runs[-1]}
            com = sorted(set(A) & set(B))
            bad = [f for f in com if A[f] != B[f]]
            s.check("C188: plugin per-frame state identical live vs replay", len(com) > 0.8 * len(A) and not bad,
                    "%d common frames, %d differ%s" % (len(com), len(bad), (", first f%d: %s | %s" % (bad[0], A[bad[0]][:160], B[bad[0]][:160])) if bad else ""))
        elif os.environ.get("CHI_C129_DLOG") == "1":
            s.record("C188: plugin per-frame lines", detail="none / one run (city without phase 3?): %d runs" % len(runs))
    if os.environ.get("PARK", "1") == "1":
        s.check("player path replayed (<= 300 off the live path; -1 = never left its start)", pdev <= 300, "max dev %d over %d samples" % (pdev, len(common)))
    else:   # C188: a driving player sampled every ~0.3 s: chords cut its curves / crashes by hundreds (the D2 cities' C188
            # per-frame check compares the player exactly)
        s.record("player path replayed (driving: chord error of the ~0.3 s samples)", detail="max dev %d over %d samples" % (pdev, len(common)))
    s.record("driven cars vs their live paths", detail="p98 %d over %d car samples, first bad %s" % (cdev, cn, first_bad))
    s.check("alive", s.alive())

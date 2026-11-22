"""C129 phase 2: Driver 2 traffic lanes (host-side civ-AI core, CHI_C129=1). CITY (default vegas) Take a Ride, the level
starts at START (D2 x,z,rot; default a Las Vegas 45-degree boulevard, straight 0xC9); the player stays parked while every
AI record / car is sampled at ~10 Hz for SECS (default 60): records in state 10 = cars the core drives. Trace CSV
(t, frame, slot, x, z, heading from the car matrix) -> chicago/c129/lanecheck.py with the package's c129_roads.bin:
within 256 (D2 units) of a D2 lane centre line, heading within 64/4096 (<= 3 % may exceed, as D2's own path does), no
axis heading on diagonals / curves, speed <= the road's limit. Also: cars attached, every driven car moves (no stall),
alive. CITY=miami: no record ever in state 10 (Driver 1 traffic untouched).
Phase 3 (02.11., CHI_C129=1 = Driver 2's controller on the physics): lanecheck --phys; SHOTS (default '8,16,24' s) screenshots
looking along the boulevard (START rot 512); CHI_C129=kin = the phase 2 kinematic follow (strict lanecheck)."""
import csv, glob, math, os, struct, subprocess, sys, time

from runner.session import CARS, CAR_SIZE, AI_REC

CITY = os.environ.get("CITY", "vegas")
SECS = float(os.environ.get("SECS", "60"))
START = os.environ.get("START", "-102900,414665,512" if CITY == "vegas" else "")   # Vegas: beside the 45-degree boulevard 0xC9
# (10 lanes), facing along it; other cities: their own (D2) start unless START is given
NEAR = float(os.environ.get("NEAR", "2500"))    # D1 units round the player left out of the lane check (cars wait behind it)
SHOTS = [float(v) for v in os.environ.get("SHOTS", "8,16,24").split(",") if v]
os.environ.setdefault("CHI_C129", "1")
if CITY != "miami" and START:
    os.environ.setdefault("CHI_START_%s" % CITY.upper(), START)
SESSION = dict(day="var_polish_chi8_day.lev", night="var_polish_chi8_night.lev", s4=True)
C129 = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "c129")


def run(s):
    s.menu("take_a_ride/%s" % CITY); s.wait_world(what=CITY)
    rows, moved, first, st10, near_player = [], {}, {}, 0, 0
    lights = {"brake": 0, "ind": 0}
    hist = {}                                         # (state, model) of every live record: the attach filter's view
    t0 = time.time()
    shots = list(SHOTS)
    while time.time() - t0 < SECS:
        if shots and time.time() - t0 >= shots[0]:
            s.screenshot("view_%02d" % int(shots.pop(0)))
        rec = s.d.ram(AI_REC, 0x50 * 22)
        raw = s.d.ram(CARS, CAR_SIZE * 23)
        fc = s.word(0x800970D8)
        for i in range(22):
            k = (rec[0x50 * i + 1], rec[0x50 * i + 0x10], rec[0x50 * i])
            if k[0]:
                hist[k[:2]] = hist.get(k[:2], 0) + 1
            if rec[0x50 * i + 1] != 10:
                continue
            st10 += 1
            lights["brake"] += rec[0x50 * i + 0x15] != 0                  # CivCarFX -> Driver 1's light fields
            lights["ind"] += (rec[0x50 * i + 0x17] & 0x30) != 0
            cid = rec[0x50 * i] + 1
            o = CAR_SIZE * cid
            x, y, z = struct.unpack_from("<3i", raw, o + 0x18)
            m02, m22 = struct.unpack_from("<h", raw, o + 8)[0], struct.unpack_from("<h", raw, o + 20)[0]
            h = int(round(math.atan2(m02, m22) * 4096 / (2 * math.pi))) & 4095
            ppx, ppz = struct.unpack_from("<i", raw, 0x18)[0], struct.unpack_from("<i", raw, 0x20)[0]
            if math.hypot(x - ppx, z - ppz) < NEAR:     # queueing behind / pulling round the parked player: not lane following
                near_player += 1
            else:
                rows.append((round(time.time() - t0, 2), fc, i, x, z, h))
            if i in first:
                moved[i] = max(moved.get(i, 0), math.hypot(x - first[i][0], z - first[i][1]))
            else:
                first[i] = (x, z)
        time.sleep(0.1)
    out = s.dir / "c129_trace.csv"
    with open(out, "w", newline="") as f:
        w = csv.writer(f); w.writerow(["t", "frame", "slot", "x", "z", "heading"]); w.writerows(rows)
    s.record("records", detail="(state, model): samples %s" % sorted(hist.items()))
    s.record("trace", detail="%d samples, %d cars driven by the D2 core -> %s" % (len(rows), len(first), out.name))
    s.record("near the player (left out of the lane check)", detail="%d samples within %d" % (near_player, NEAR))
    s.record("lights", detail="brake light on %d / indicator on %d of %d driven samples" % (lights["brake"], lights["ind"], st10))
    if CITY == "miami":
        s.check("Driver 1 city: no record in state 10", st10 == 0, "%d" % st10)
        s.check("alive", s.alive()); return
    s.check("cars driven by the D2 core", len(first) >= 3, "%d cars" % len(first))
    stuck = [i for i, d in moved.items() if d < 500]
    if os.environ.get("CHI_C129", "1") == "1":       # phase 3: Driver 2 parks some ping-ins (parking lanes, up to 7 of 14)
        s.check("D2-driven cars move (<= 30 % parked / stalled)", len(stuck) <= 0.3 * len(first), "stalled slots %s of %d" % (stuck, len(first)))
    else:
        s.check("no stalled D2-driven car (each moved >= 500)", not stuck, "stalled slots %s" % stuck)
    roads = sorted(glob.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / "**" / "c129_roads.bin"), recursive=True))
    roads = [r for r in roads if os.sep + CITY in r or "/" + CITY in r.replace("\\", "/")] or roads
    if not roads:
        s.check("package carries c129_roads.bin", False, "none under the copy's package"); return
    extra = ["--phys"] if os.environ.get("CHI_C129", "1") == "1" else []
    p = subprocess.run([sys.executable, os.path.join(C129, "lanecheck.py"), roads[0], str(out)] + extra, capture_output=True, text=True)
    (s.dir / "lanecheck.txt").write_text(p.stdout + p.stderr)
    s.record("lanecheck", detail=(p.stdout.strip().splitlines() or ["?"])[-1])
    s.check("D2 lanes (lanecheck)", p.returncode == 0, (p.stdout.strip().splitlines() or ["?"])[-1][:160])
    log = (s.dir / "game.log").read_text(encoding="utf-8", errors="replace") if (s.dir / "game.log").exists() else ""
    if not log:
        logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
        log = open(logs[-1], encoding="utf-8", errors="replace").read() if logs else ""
    s.record("log", detail=" | ".join(l.split("driver.chicago: ")[-1] for l in log.splitlines() if "C129" in l)[-600:])
    s.check("alive", s.alive())

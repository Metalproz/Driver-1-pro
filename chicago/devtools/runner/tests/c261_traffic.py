"""C261 (Infrastructure #69, 08.11.): do traffic and cops in a Driver 2 city spawn and drive on Driver 2's lanes? CITY (default
vegas) Take a Ride; the player drives (throttle, reverse when stuck) from the start (optionally from SPOTS poses on Driver 2 AI
straights, seeded; default 0: poses left the pause menu up), PHASE s each (default 40); in the last phase the felony is held at 0x1000
so Driver 1's cop director wants cops (FUN_80064FE0: pursuit). Every ~0.25 s every AI record (0x80098950 + 0x50 i): state,
model, cop slot, position -> trace.csv (kind spawn = a record that was empty / had another model / jumped > 8000 since the
last sample; kind pos = every sample). Then devtools/c261_lanes.py check: every spawn and position classed by Driver 2's own
road surface (lane = on a straight / curve with an AI lane or its junction, noai, off) -> heat map sheet (one per city).
PASS: 0 off-lane spawns (pursuit records excluded: they spawn as traffic first), traffic positions (states 1 / 2 / 3 / 10)
off a lane <= OFFMAX % (default 2). Package / run env = PROBE (default 'd2 cities 44') + shell CHI_* (CHI_C261=1 = the fix)."""
import csv, math, os, random, struct, sys, time
from runner import session as _session
from runner.session import CARS, CAR_SIZE, AI_REC
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 44")
ENV = _session.probe_env()
SESSION = dict(day=os.path.basename(ENV.get("CHI_DAY_LEV", "var_infra59_chi16_day.lev")), night="var_infra59_chi16_night.lev",
               s4=True, dev_mode=True, env=ENV,
               start=tuple(int(v) for v in os.environ["START"].split(",")) if os.environ.get("START") else None)   # D2 x,z
CITY = os.environ.get("CITY", "vegas")
PHASE = float(os.environ.get("PHASE", "40"))
SPOTS = int(os.environ.get("SPOTS", "0"))   # poses paused the game in the first runs (pause menu up): default none
OFFMAX = float(os.environ.get("OFFMAX", "2"))
sys.path.insert(0, str(dt.CHI / "devtools"))


def who(st, model, slot):
    if st == 4:
        return "pursuit"
    if st == 10:
        return "d2cop" if (slot or model == 1) else "d2"
    if st == 1:
        return "parked"
    return "d1cop" if (slot or model == 1) else "d1"


def run(s):
    import c261_lanes
    R = c261_lanes.D2Lanes(CITY)
    rnd = random.Random(int(os.environ.get("SEED", "261")))
    cands = [st for st in R.ST if R.has_ai(st) and st["len"] > 6000 and (st["nl"] & 15) >= 2]
    spots = []
    for st in rnd.sample(cands, min(SPOTS, len(cands))):
        x, z = R.d2_to_d1(st["x"], st["z"])
        spots.append((x, z, st["ang"] * 2 * math.pi / 4096))
    s.menu("take_a_ride/%s/car=0" % CITY)
    s.wait_world(what="start %s" % CITY); time.sleep(1)
    s.check_city(CITY, "level")
    rows, last, t0 = [], {}, time.time()
    felony = {"on": False}

    def sample(_s=None):
        if felony["on"]:
            if s.d.word(0x80097708) < 0x1000:
                s.poke32(0x80097708, 0x1000)
        rec = s.d.ram(AI_REC, 0x50 * 22)
        raw = s.d.ram(CARS, CAR_SIZE * 23)
        t = round(time.time() - t0, 2)
        for i in range(22):
            st, model, slot = rec[0x50 * i + 1], rec[0x50 * i + 0x10], rec[0x50 * i + 5]
            if not st or rec[0x50 * i] != i:
                last.pop(i, None)
                continue
            o = CAR_SIZE * (i + 1)
            x, y, z = struct.unpack_from("<3i", raw, o + 0x18)
            w = who(st, model, slot)
            p = last.get(i)
            new = p is None or p[0] != model or math.hypot(x - p[1], z - p[2]) > 8000
            last[i] = (model, x, z)
            if new:
                rows.append((t, i, "spawn", w, model, st, x, z))
            rows.append((t, i, "pos", w, model, st, x, z))
        return False

    # no poses: a plain drive, then the same drive with the felony held
    for k in range(len(spots) + 1 + (0 if spots else 1)):
        if k and k <= len(spots):
            x, z, h = spots[k - 1]
            try:
                s.pose(x, z, h)
            except Exception as e:                      # an area border spot: drive on from where the car is
                s.record("pose", ok=False, detail="spot %d skipped: %s" % (k, e))
            last.clear()                                # a teleport: everything round the player is new
        felony["on"] = k == (len(spots) if spots else 1) and k > 0
        s.drive(PHASE, on_tick=sample)
        if s.word(0x800967E8):
            s.record("pause", ok=False, detail="the pause menu is up (0x800967E8) after phase %d" % k)
        s.screenshot("phase%d" % k)
    out = s.dir / "trace.csv"
    with open(out, "w", newline="") as f:
        w = csv.writer(f); w.writerow(["t", "slot", "kind", "who", "model", "state", "x", "z"]); w.writerows(rows)
    sp, pos, bad, lines = c261_lanes.check(CITY, str(out), str(s.dir / ("c261_%s_heat.png" % CITY)))
    for l in lines:
        s.record("lanes", detail=l[:900])
    off_sp = [b for b in bad if b[2] != "pursuit"]
    s.check("no off-lane spawn (Driver 2's road surface)", not off_sp, "%d off-lane spawns %s" % (len(off_sp), off_sp[:6]))
    traffic = {k: v for k, v in pos.items() if k.split("/")[0] in ("d2", "d2cop", "d1", "d1cop", "parked")}
    n = sum(traffic.values()); off = sum(v for k, v in traffic.items() if not k.endswith("/lane"))
    s.record("routes", detail="traffic positions %d, off a D2 lane %d (%.2f %%); by who/class %s" % (n, off, 100.0 * off / max(1, n), dict(sorted(traffic.items()))))
    s.check("traffic drives on Driver 2's lanes (<= OFFMAX %)", n > 0 and 100.0 * off / n <= OFFMAX, "%.2f %% of %d" % (100.0 * off / max(1, n), n))
    s.check("alive", s.alive())

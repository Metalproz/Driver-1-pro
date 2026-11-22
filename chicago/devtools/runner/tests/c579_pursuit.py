"""C579 (Infrastructure #192, 20.11.; user probe 55: 'Driver 1 Pursuit: the scripted cars crash into walls and leave their lanes'):
Driving Games -> Pursuit (RACE=0 default; 1 Getaway) -> list row ROW (Pursuit: Miami 1 / 2, SF 1 / 2, LA 1 / 2, NY 1 / 2) -> with
Driver 1 Pro the C181 weather screen (day, row 0) + the own car; Pro off (CHI_FEATURES_OFF=driver.chicago:chicago-slot) goes straight
in. The player does NOTHING (PADS="" default) or a pad sequence PADS="cross:300,cross+left:30,..." (game frames) for SECS game s.
Every ~2 game frames: frame, every AI record (state, model, cop slot) and car (x, z, heading, wheel speed, damage +0x17C) ->
record 'trace' + trace.csv in the run dir. Summary per moving AI car: distance, damage gained, hard stops (speed drop > 50 % in
<= 4 frames at > 1500 D1/s = a wall / car hit). Compare two configs with devtools c579_cmp.py (first frame where any car differs)."""
import csv, math, os, struct, time
os.environ.setdefault("CHI_C190_FLOG", "1")
os.environ.setdefault("CHI_C190_FLOGN", "25")             # + cars 20..24 (23 = Driver 1's mission car)              # per-frame car hashes in game.log (compare configs frame by frame)
from runner.session import CARS, CAR_SIZE, AI_REC

RACE = int(os.environ.get("RACE", "0"))
ROW = int(os.environ.get("ROW", "0"))
SECS = float(os.environ.get("SECS", "60"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC = 0x800970D8
CITY = ["miami", "frisco", "la", "ny"]


def s32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def snap(s):
    f = s.word(FC)
    recs = s.ram(AI_REC, 0x50 * 24)
    cars = s.ram(CARS, CAR_SIZE * 25)   # one read per ~0.25 s (a faster poll starved the emulator: watchdog stall)
    out = []
    for c in range(25):
        b = c * CAR_SIZE
        x, y, z = struct.unpack_from("<3i", cars, b + 0x18)
        hd = struct.unpack_from("<I", cars, b + 0xF8)[0] & 4095
        ws = struct.unpack_from("<i", cars, b + 0x104)[0]
        dmg = struct.unpack_from("<H", cars, b + 0x17C)[0]
        vx, vz = struct.unpack_from("<i", cars, b + 0x40)[0], struct.unpack_from("<i", cars, b + 0x48)[0]
        st = recs[0x50 * (c - 1) + 1] if c else 255
        cop = recs[0x50 * (c - 1) + 5] if c else 0
        out.append((c, st, cars[b + 2], cop, x, y, z, hd, ws, round(math.hypot(vx, vz) / 4096 * 30), dmg))
    return f, out


def run(s):
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 4 + ["cross"]:
        s.press(b)
    time.sleep(1.5)
    for _ in range(RACE):
        s.press("down", gap=0.5)
    s.press("cross"); time.sleep(2)
    for _ in range(ROW):
        s.press("down", gap=0.6)
    s.press("cross"); time.sleep(3)
    pro = not s.in_level()
    if pro and s.word(0x801CDE5C) != 0:                # C181 weather screen (Driver 1 Pro): day, then the own car
        s.press("cross")
        s._car_pick(0, CITY[ROW if RACE == 1 else ROW // 2])
    s.wait_for(s.in_level, 120, "in level (race %d row %d)" % (RACE, ROW))
    s.wait_world(what="race")
    m, t = s.word(0x80096808), s.word(0x800967F4)
    s.record("game", detail="mission %#x type %#x CITY %d night %d pro-screen %s" % (m, t, s.word(0x80096834), s.word(0x80096850), pro))
    seq = [(tuple(a.split(":")[0].split("+")), int(a.split(":")[1])) for a in os.environ.get("PADS", "").split(",") if a]
    f0 = s.word(FC); tw = time.time(); rows = []; k = 0; acc = 0; ends = []
    for b, n in seq:
        acc += n; ends.append(acc)
    if seq:
        s.hold(*seq[0][0])
    last = None; tchg = time.time()
    while True:
        f, cars = snap(s)
        df = (f - f0) & 0xFFFFFFFF
        if f != last:
            rows.append((df, cars)); last = f; tchg = time.time()
        if f < f0:
            f0 = f
        if df >= SECS * 30 or time.time() - tw > SECS * 4 + 30 or time.time() - tchg > 10:   # frame counter frozen (game over)
            break
        if seq and k < len(seq) - 1 and df >= ends[k]:
            k += 1; s.hold(*seq[k][0])
        elif seq and k == len(seq) - 1 and df >= ends[k]:
            s.release(); seq = []
        time.sleep(0.25)
    s.release()
    s.screenshot("end")
    with open(str(s.dir / "trace.csv"), "w", newline="") as fh:
        w = csv.writer(fh)
        w.writerow(["df", "car", "st", "model", "cop", "x", "y", "z", "hd", "ws", "spd", "dmg"])
        for df, cars in rows:
            for c in cars:
                if c[1] or c[0] == 0:
                    w.writerow((df,) + c)
    # per car summary (moving AI cars)
    per = {}
    for df, cars in rows:
        for c in cars[1:]:
            if not c[1]:
                continue
            p = per.setdefault(c[0], dict(n=0, dist=0.0, d0=c[10], d1=c[10], stops=0, hist=[], st=set(), model=c[2], last=None))
            if p["last"]:
                lx, lz = p["last"]
                step = math.hypot(c[4] - lx, c[6] - lz)
                if step < 3000:
                    p["dist"] += step
            p["last"] = (c[4], c[6]); p["d1"] = c[10]; p["n"] += 1; p["st"].add(c[1])
            p["hist"].append((df, c[9]))
            h = p["hist"]
            if len(h) >= 3 and h[-3][1] > 1500 and h[-1][1] < h[-3][1] * 0.5 and h[-1][0] - h[-3][0] <= 4:
                p["stops"] += 1; p["hist"] = []
    lines = []
    for c, p in sorted(per.items()):
        if p["dist"] < 2000:
            continue
        lines.append("car %d st %s model %d dist %.0f dmg %d->%d hardstops %d" % (c, sorted(p["st"]), p["model"], p["dist"], p["d0"], p["d1"], p["stops"]))
    s.record("summary", detail="; ".join(lines) or "no moving AI car", samples=len(rows))
    s.check("alive", s.alive())

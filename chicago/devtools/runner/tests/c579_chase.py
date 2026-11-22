"""C579 (Infrastructure #192, 20.11.): Driver 1's own Pursuit target car (car 23, AI record state 7: Driver 1 drives it through
ProcessCarPad id 0x17 with its chase-AI pad) observed for SECS game s while the player 'chases' by teleport: every ~0.3 s the
player car is written BEHIND the target (BACK units along its heading, same orientation; the plugin's CHI_TEST_POSE file;
raw byte writes over the debug port stalled the game), so the race does not end. Per sample: the target's position, heading, speed,
damage (+0x17C). Metrics: hits = damage increases, hard stops (speed drops > 50 % within one sample at > 2000 D1/s), big yaw
jumps (> 45 deg in one sample = spins), distance driven. Screenshots every SHOT s (the camera looks past the player at the
target). Same menu path as c579_pursuit (Pro: C181 weather screen + own car; Pro off: straight in). Compare configs over
several runs: Driver 1's session seed is not fixed (frame-exact comparisons between sessions diverge), so the verdict is the
rate of hits / spins per minute, Pro vs CHI_FEATURES_OFF=driver.chicago:chicago-slot CHI_EXCLUDE_PATCHES=all (vanilla code)."""
import math, os, struct, time
from runner.session import CARS, CAR_SIZE, AI_REC

RACE = int(os.environ.get("RACE", "0"))
ROW = int(os.environ.get("ROW", "0"))
SECS = float(os.environ.get("SECS", "60"))
BACK = int(os.environ.get("BACK", "3500"))
SHOT = float(os.environ.get("SHOT", "6"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC = 0x800970D8
CITY = ["miami", "frisco", "la", "ny"]
T = CARS + 23 * CAR_SIZE


def w32(s, a, v):                                      # raw 4-byte write, no record line (poke32 logs every write)
    for k, b in enumerate(struct.pack("<I", v & 0xFFFFFFFF)):
        s.d.cmd("write_ram", addr="0x%08X" % (a + k), val=b)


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
    if pro and s.word(0x801CDE5C) != 0:
        s.press("cross")
        s._car_pick(0, CITY[ROW if RACE == 1 else ROW // 2])
    s.wait_for(s.in_level, 120, "in level (race %d row %d)" % (RACE, ROW))
    s.wait_world(what="race")
    s.record("game", detail="mission %#x type %#x CITY %d pro-screen %s target state %d" % (
        s.word(0x80096808), s.word(0x800967F4), s.word(0x80096834), pro, s.ram(AI_REC + 0x50 * 22 + 1, 1)[0]))
    f0 = s.word(FC); tw = time.time(); tchg = tw; last = None; rows = []; nshot = 0; tshot = tw
    while True:
        b = s.ram(T, CAR_SIZE)
        f = s.word(FC)
        x, y, z = struct.unpack_from("<3i", b, 0x18)
        vx, vz = struct.unpack_from("<i", b, 0x40)[0], struct.unpack_from("<i", b, 0x48)[0]
        hd = struct.unpack_from("<I", b, 0xF8)[0] & 4095
        dmg = struct.unpack_from("<H", b, 0x17C)[0]
        if f != last:
            rows.append(((f - f0) & 0xFFFFFFFF, x, y, z, hd, round(math.hypot(vx, vz) / 4096 * 30), dmg)); last = f; tchg = time.time()
        if rows[-1][0] >= SECS * 30 or time.time() - tw > SECS * 6 + 30 or time.time() - tchg > 10:
            break
        a = hd * 2 * math.pi / 4096
        px, pz = x - int(BACK * math.sin(a)), z - int(BACK * math.cos(a))
        s._write_pose(px, y, pz, a)                        # the plugin's test pose (CHI_TEST_POSE file, held every vblank)
        if time.time() - tshot >= SHOT:
            s.screenshot("chase%02d" % nshot); nshot += 1; tshot = time.time()
        time.sleep(0.25)
    s._release_pose()
    s.screenshot("end")
    with open(str(s.dir / "target.csv"), "w") as fh:
        fh.write("df,x,y,z,hd,spd,dmg\n")
        for r in rows:
            fh.write(",".join(str(v) for v in r) + "\n")
    hits = sum(1 for p, q in zip(rows, rows[1:]) if q[6] > p[6])
    stops = sum(1 for p, q in zip(rows, rows[1:]) if p[5] > 2000 and q[5] < p[5] * 0.5)
    spins = sum(1 for p, q in zip(rows, rows[1:]) if min((q[4] - p[4]) % 4096, (p[4] - q[4]) % 4096) > 512 and q[0] - p[0] <= 15)
    dist = sum(math.hypot(q[1] - p[1], q[3] - p[3]) for p, q in zip(rows, rows[1:]) if math.hypot(q[1] - p[1], q[3] - p[3]) < 8000)
    secs = rows[-1][0] / 30 if rows else 0
    s.record("target", detail="secs %.1f samples %d dist %.0f hits %d (dmg %d) hardstops %d spins %d" % (
        secs, len(rows), dist, hits, rows[-1][6] - rows[0][6] if rows else 0, stops, spins),
        secs=secs, hits=hits, stops=stops, spins=spins, dist=dist)
    s.check("alive", s.alive())

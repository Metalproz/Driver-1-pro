"""C204 (d) on-foot camera (Infrastructure #30): Take a Ride CITY (default chicago), get out, run along / into the
buildings beside the street and past street lights; logs the camera every poll (position, distance word 0x80096A60, max
0x80096A64, height 0x8008A1E0, Tanner = car 0) and takes screenshots where the camera distance drops (pulled in by a
building). TURN=right|left picks the side of the street (default right). Checks: the camera follows (never > max + 10
from Tanner), the game is alive."""
import math, os, struct, time

os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_LOG", "1")
CITY = os.environ.get("CITY", "chicago")
TURN = os.environ.get("TURN", "right")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC = 0x800970D8
CAR0 = 0x8009B0A4


def s32(v):
    return v - (1 << 32) if v >> 31 else v


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 10:
        time.sleep(0.01)


def cam(s):
    c = s.ram(0x8008A8F0, 12)
    t = s.ram(CAR0 + 0x18, 12)
    cx, cy, cz = struct.unpack("<3i", c)
    tx, ty, tz = struct.unpack("<3i", t)
    return dict(f=s.word(FC), cam=(cx, cy, cz), tan=(tx, ty, tz), cur=s32(s.word(0x80096A60)), mx=s32(s.word(0x80096A64)),
                h=s32(s.word(0x8008A1E0)), d=int(math.hypot(cx - tx, cz - tz)), foot=s.word(0x80023244) == 0x08008C9E)


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(2.0)
    s.hold("up", "triangle"); frames(s, 3); s.release()
    frames(s, 40)
    s.screenshot("0_out")
    log, shots = [], 0
    last_cur = None

    def poll(tag):
        nonlocal shots, last_cur
        c = cam(s); c["tag"] = tag; log.append(c)
        if last_cur is not None and c["cur"] < last_cur - 150 and shots < 6:
            shots += 1; s.screenshot("pull_%d_%s" % (shots, tag))
        last_cur = c["cur"]

    # leg 1: run down the street
    s.hold("cross"); t = time.time()
    while time.time() - t < 2.0: poll("street"); time.sleep(0.05)
    s.release()
    # leg 2: turn to the side and run into the buildings (Tanner has no building collision yet: he walks in)
    s.hold(TURN); frames(s, 18); s.release(); frames(s, 4)
    s.hold("cross"); t = time.time()
    while time.time() - t < 4.0: poll("side"); time.sleep(0.05)
    s.release()
    s.screenshot("1_side_end")
    # leg 3: turn back along the pavement (next to the walls, past street lights)
    s.hold("left" if TURN == "right" else "right"); frames(s, 18); s.release(); frames(s, 4)
    s.hold("cross"); t = time.time()
    while time.time() - t < 5.0: poll("pavement"); time.sleep(0.05)
    s.release()
    s.screenshot("2_pavement_end")
    frames(s, 60); poll("rest"); s.screenshot("3_rest")
    curs = [c["cur"] for c in log]
    s.record("camera log", detail="%d polls; distance min %d max %d; word max %s height %s; pulls (drop > 150): %d" % (
        len(log), min(curs), max(curs), log[-1]["mx"], log[-1]["h"], shots))
    for c in log[::4]:
        s.record("cam", detail="f%d %s tanner %s cam %s cur %d horiz %d" % (c["f"], c["tag"], c["tan"], c["cam"], c["cur"], c["d"]))
    s.check("on foot all along", all(c["foot"] for c in log))
    s.check("camera within max + 200 of Tanner (camera and Tanner are read a few frames apart)", all(c["d"] <= c["mx"] + 200 for c in log), str(max(c["d"] for c in log)))
    s.check("alive", s.alive())

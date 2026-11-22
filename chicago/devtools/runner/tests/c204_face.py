"""C204 (l) (Infrastructure #37): Tanner's model faces / animates in the direction he walks. Take a Ride CITY (default
chicago): get out, turn away from the car, run straight (the follow camera ends up behind him: his BACK must show), stop,
walk back, turn on the spot, run a curve. Screenshots per step (a burst of 4 while running = the run cycle) + the logic
heading / movement direction from RAM (car 0 = Tanner's body: +0xF8 = the direction he looks)."""
import math, os, struct, time

os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_LOG", "1")
CITY = os.environ.get("CITY", "chicago")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC, CAR0 = 0x800970D8, 0x8009B0A4


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 10:
        time.sleep(0.004)


def body(s):
    raw = s.ram(CAR0, 0x100)
    x, y, z = struct.unpack_from("<3i", raw, 0x18)
    return x, z, struct.unpack_from("<i", raw, 0xF8)[0] & 4095


def moved(s, label, a, b):
    dx, dz = b[0] - a[0], b[1] - a[1]
    mv = int(math.atan2(dx, dz) * 2048 / math.pi) & 4095 if dx or dz else -1
    s.record(label, detail="look %d -> %d, moved %d units along %d, camera yaw %d" % (
        a[2], b[2], int(math.hypot(dx, dz)), mv, s.word(0x80096A58) & 4095))


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(2.0)
    s.hold("up", "triangle"); frames(s, 3); s.release(); frames(s, 40)
    s.hold("left"); frames(s, 16); s.release(); frames(s, 4)
    a = body(s)
    s.hold("cross"); frames(s, 50)
    for k in range(4):
        s.screenshot("1_run_%d" % k); frames(s, 3)
    s.release(); moved(s, "ran straight", a, body(s))
    frames(s, 30); s.screenshot("2_stand")
    a = body(s); s.hold("square"); frames(s, 24); s.screenshot("3_walk_back"); s.release(); moved(s, "walked back", a, body(s))
    frames(s, 10)
    a = body(s); s.hold("right"); frames(s, 8); s.screenshot("4_turn_spot"); s.release(); moved(s, "turned on the spot", a, body(s))
    frames(s, 10)
    a = body(s); s.hold("cross", "right"); frames(s, 30); s.screenshot("5_run_curve"); s.release(); moved(s, "ran a curve", a, body(s))
    s.check("alive", s.alive())

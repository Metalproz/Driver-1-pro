"""#200 C618 (user probe 56 F32: 'check ALL shadows in the D2 maps: all must work and render properly'): Take a Ride CITY (TOD
day | night, CARN = player choice), then a fixed shot list (HIRES=1: the player's view): start (player car shadow), the car
turned 90 / 180 deg (shadow from the side / front), a 6 s drive (shadow on the move + traffic shadows), 8 s standing (traffic
passing), Tanner out of the car (his shadow) + 2 s walk. Every shot is also a native screenshot. infra200a / 4465, probe-56 env."""
import os, time, math
from runner import session as _session
ENV = _session.probe_env("d2 cities 56")
SESSION = dict(day="var_m56c_chi_day.lev", night="var_m56c_chi_night.lev", s4=True, dev_mode=True, env=ENV,
               copy="infra200a", port=4465, build="build-test")
CITY = os.environ.get("CITY", "havana")
TOD = os.environ.get("TOD", "day")
FC = 0x800970D8
W_JOIN, J_FOOT = 0x80023244, 0x08008C9E


def shot(s, name):
    s.screenshot(name)
    if os.environ.get("HIRES") == "1":
        try:
            q0 = s.d.cmd("present_shot_seq").get("seq", 0)
            s.d.cmd("present_shot", path=str(s.dir / (name + "_hi.png")))
            t_ = time.time()
            while s.d.cmd("present_shot_seq").get("seq", 0) == q0 and time.time() - t_ < 5:
                time.sleep(0.05)
        except Exception as ex:
            s.record("hires", ok=False, detail=str(ex)[:120])


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 30:
        time.sleep(0.005)


def run(s):
    s.menu("take_a_ride/%s%s/car=%s" % (CITY, "/night" if TOD == "night" else "", os.environ.get("CARN", "0")))
    s.wait_world(what="start %s" % CITY); time.sleep(3)
    s.check_city(CITY, "level")
    s.poke32(0x8009681C, 1)                                # invincibility (no wreck while posed)
    x, y, z, h, _ = s.car(0)
    s.record("start", detail="pos (%d, %d, %d) hdg %.0f" % (x, y, z, math.degrees(h)))
    shot(s, "s0_start")
    for k, dh in enumerate((90, 180)):
        try:
            s.pose(x, z, h + math.radians(dh)); time.sleep(1.5)
            shot(s, "s%d_turn%d" % (k + 1, dh))
        except Exception as e:
            s.record("pose_fail", ok=False, detail=str(e)[:100])
    s.pose(x, z, h); time.sleep(1.0); s.release(); time.sleep(4.0)
    shot(s, "s3_traffic")                                  # traffic passing the standing car (their shadows)
    for _ in range(5):                                     # Tanner out (up + triangle, held 3 frames, 40 frames apart: c204_getin)
        s.hold("up", "triangle"); frames(s, 3); s.release(); frames(s, 40)
        if s.word(W_JOIN) == J_FOOT:
            break
    s.record("on foot", detail=str(s.word(W_JOIN) == J_FOOT))
    time.sleep(1.0)
    shot(s, "s5_tanner")
    s.hold("up"); time.sleep(1.5); s.release(); time.sleep(0.5)
    shot(s, "s6_walk")

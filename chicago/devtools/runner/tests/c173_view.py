"""#173 C516 reference (Infrastructure #173 18.11.): what a Driver 1 map shows under the horizon. Take a Ride CITY (default miami),
optional SPOT='x,z' (Driver 1 units, posed there first), the car held at its position turned to HEADINGS headings (default 4),
LIFT (units up, default 0); one screenshot per heading 'view_h<k>'."""
import math, os, time
CITY = os.environ.get("CITY", "miami")
HEADINGS = int(os.environ.get("HEADINGS", "4"))
LIFT = int(os.environ.get("LIFT", "0"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(1.0)
    sp = os.environ.get("SPOT")
    if sp:
        x, z = (int(v) for v in sp.split(","))
        s.pose(x, z, 0.0)
    p = s.pos()
    s.record("pos", detail="%d %d %d" % tuple(p))
    for h in range(HEADINGS):
        s._write_pose(p[0], p[1] + LIFT, p[2], 2 * math.pi * h / HEADINGS)
        time.sleep(1.5)
        s.screenshot("view_h%d" % h)
    s._release_pose()

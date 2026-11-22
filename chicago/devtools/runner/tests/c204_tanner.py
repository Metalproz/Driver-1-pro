"""C204 1c (Infrastructure #28): Driver 2's 3D Tanner in Take a Ride CITY (NIGHT=1: night), option on (CHI_C204=1),
package with CHI_TANNER=1. Screenshots: the world before getting out (sky / textures reference), getting out, standing,
turning, running, the idle watch, walking back, back in the car (world again); checks the drawer's log lines (TPK loaded,
texture uploaded, polygons drawn) and that the game is alive."""
import glob, os, time

os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_LOG", "1")
CITY = os.environ.get("CITY", "chicago")
NIGHT = os.environ.get("NIGHT") == "1"
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC = 0x800970D8


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 10:
        time.sleep(0.01)


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what=CITY); time.sleep(2.0)
    s.screenshot("0_world")
    s.hold("up", "triangle"); frames(s, 3); s.release()
    frames(s, 6); s.screenshot("1_getting_out")
    frames(s, 30); s.screenshot("2_standing")
    s.hold("right"); frames(s, 12); s.screenshot("3_turning"); s.release()
    s.hold("cross"); frames(s, 25); s.screenshot("4_running"); frames(s, 10); s.release()
    frames(s, 150); s.screenshot("5_watch")
    s.hold("square"); frames(s, 14); s.screenshot("6_walk_back"); s.release()
    frames(s, 10)
    s.hold("left"); frames(s, 20); s.release(); frames(s, 5); s.screenshot("7_other_side")
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs else str(s.copy_dir / "run.log")
    txt = open(src, errors="replace").read()
    drawn = [l for l in txt.splitlines() if "Tanner drawn" in l]
    s.record("drawer", detail="%d log lines, last %s" % (len(drawn), drawn[-1].split("C204 ", 1)[1] if drawn else "-"))
    s.check("TPK loaded", "Tanner 3D model loaded" in txt)
    s.check("texture uploaded", "Tanner texture uploaded" in txt)
    s.check("Tanner drawn (polygons > 40)", any(int(l.split("drawn: ")[1].split()[0]) > 40 for l in drawn), str(len(drawn)))
    s.check("alive", s.alive())

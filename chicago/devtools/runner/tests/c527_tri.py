"""C527 (Infrastructure #172, 19.11.): faint red triangles at the bottom edge of the screen in Driver 2 cities (user snap 7: Rio free
ride, cops chasing). Take a Ride CITY (default rio), felony set to FEL (default 0x1000 = full pursuit), drive (cross held) DRIVE s with
a shot every SHOTDT s; then GPUCAP GP0 captures of the newest frames (psxrecomp/tools/gpu_frame_capture.py: every primitive with the
guest function that issued it) -> cap<k>.json / .summary.json / .png in the run dir. Records the felony word and the pursuers."""
import os, subprocess, sys, time

CITY = os.environ.get("CITY", "rio")
FEL = int(os.environ.get("FEL", "0x1000"), 0)
DRIVE = float(os.environ.get("DRIVE", "14"))
SHOTDT = float(os.environ.get("SHOTDT", "1.0"))
GPUCAP = int(os.environ.get("GPUCAP", "2"))
SESSION = dict(day="var_polish_cheats6_day.lev", night="var_polish_cheats6_night.lev", s4=True)
TOOL = r"D:/recomps/Apps/Driver-DriverRecompiled/psxrecomp/tools/gpu_frame_capture.py"


def cap(s, tag):
    r = subprocess.run([sys.executable, TOOL, "--port", "4463", "--tag", tag, "--out", str(s.dir), "--frames", "1"],
                       capture_output=True, text=True, timeout=240, creationflags=0x08000000)
    s.record("gpu capture %s" % tag, detail="rc %d %s" % (r.returncode, (r.stdout + r.stderr).strip().splitlines()[-1:]))


def run(s):
    s.menu("take_a_ride/" + CITY); s.wait_world(what=CITY)
    time.sleep(2)
    t0 = time.time(); k = 0
    from runner import session as _s
    while time.time() - t0 < DRIVE:
        if s.word(0x80097708) < FEL:
            s.poke32(0x80097708, FEL)
        s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << _s.BTN["cross"])))
        s.screenshot("drive%02d" % k); k += 1
        time.sleep(SHOTDT)
    s.record("felony", detail="%d, pursuit word %d" % (s.word(0x80097708), s.word(0x8009770C)))
    for i in range(GPUCAP):
        cap(s, "cap%d" % i)
        s.screenshot("cap%d_shot" % i)
        time.sleep(0.5)
    s.release()

"""C564 (Infrastructure #190, 20.11., user probe 55 snaps 24 / 25: 'San Francisco: minimap not centred on the player dot'):
Take a Ride CITY (Driver 1 cities: miami / frisco / la / ny) at its own start, the corner minimap shot at the start and after
DRIVE driving steps (cross held DRIVE_S s each, the car's x / z / heading recorded). Plain Driver 1 menu words only, so it also
runs on the unpatched vanilla copy (--reuse --copy <vanilla copy>) for the 'is it the original game?' comparison: same start,
same presses -> compare the minimap crops (x 400..495, y 160..219 of the 512 x 240 frame) of both runs."""
import os, time

CITY = os.environ.get("CITY", "frisco")
DRIVE = int(os.environ.get("DRIVE", "3"))
DRIVE_S = float(os.environ.get("DRIVE_S", "1.0"))
SESSION = dict(day="var_polish_cheats6_day.lev", night="var_polish_cheats6_night.lev", s4=True)


def run(s):
    s.menu("take_a_ride/" + CITY)
    time.sleep(float(os.environ.get("SETTLE", "8")))
    for k in range(DRIVE + 1):
        x, y, z, h, _ = s.car(0)
        s.screenshot("mm_%d" % k)
        s.record("pose %d" % k, detail="x %d z %d heading %d city %d" % (x, z, h, s.word(0x80096834)))
        if k < DRIVE:
            s.press("cross", hold=DRIVE_S, gap=0.2)
            time.sleep(1.0)

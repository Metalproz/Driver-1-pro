"""C177 Newtown pause menu probe (Infrastructure #8): Take a Ride CITY (default newtown) with car list row CAR, then the pause
menu: a screenshot after start and after each down press (quit_to_menu's 7 downs did not reach Quit in Newtown)."""
import os, time

CITY = os.environ.get("CITY", "newtown")
CAR = int(os.environ.get("CAR", "45"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def run(s):
    s.menu("take_a_ride/%s/car=%d" % (CITY, CAR)); s.wait_world(what=CITY); time.sleep(3)
    s.press("start", gap=1.5)
    s.screenshot("pause_0")
    for i in range(1, 8):
        s.press("down", gap=0.6)
        s.screenshot("pause_%d" % i)
    s.press("start", gap=1.5)

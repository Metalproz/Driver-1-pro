"""Exploration: screenshots of the main menu carousel positions (Infrastructure #9 helper)."""
import time
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def run(s):
    s.press("triangle"); time.sleep(2)
    s.screenshot("pos0")
    for k in range(1, 8):
        s.press("right", gap=1.2)
        s.screenshot("pos%d" % k)
    s.check("alive", s.alive())

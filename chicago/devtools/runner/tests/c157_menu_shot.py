"""C157 car list look: Take a Ride CITY (default chicago) -> Day/Night -> cross -> the car list; screenshots of page 1, page
2 and the last page (left from page 1), then triangle back. Needs a package built with CHI_CARPACKS."""
import os, time

CITY = os.environ.get("CITY", "chicago")
SESSION = dict(day="var_polish_chi10_day.lev", night="var_polish_chi10_night.lev", s4=True)


def run(s):
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 5 + ["cross"]:
        s.press(b)
    time.sleep(1.5)
    d2rows = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}
    for _ in range(7):
        s.press("down", gap=0.6)
    s.press("cross", gap=1.0); time.sleep(1)
    for _ in range(d2rows[CITY]):
        s.press("down", gap=0.8)
    s.press("cross"); time.sleep(3)
    s.screenshot("daynight")
    s.press("cross"); time.sleep(1.5)
    s.screenshot("cars_p1")
    s.press("down", gap=0.6); s.press("down", gap=0.8)
    s.screenshot("cars_p1_row2")
    s.press("right", gap=1.0)
    s.screenshot("cars_p2")
    s.press("left", gap=0.8); s.press("left", gap=1.0)
    s.screenshot("cars_last")
    s.press("right", gap=1.0)                                  # back to page 1
    for _ in range(3):                                         # cursor on row 3 (index 2) -> row 1 -> wrap to 'Page 2'
        s.press("up", gap=0.6)
    s.press("cross", gap=1.2)                                  # C161: cross on the bottom 'Page N' row = next page
    s.screenshot("cars_pagerow")
    s.check("still in the menu", not s.in_level())

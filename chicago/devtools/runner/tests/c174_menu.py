"""C174 weather list (Infrastructure #7 01.11.): the Day / Night screen of Take a Ride Miami (6 rows) and Chicago (5 rows),
cursor moved to the last row; screenshots side by side (sheet.png); checks the confirm word 0x801D2DBC follows the row
(rain = 1, dawn / dusk / snow = 0) and back out with triangle."""
import time
from PIL import Image
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
DN_DAYNIGHT, DN_CURSOR = 0x801D2DBC, 0x801D2DC0


def run(s):
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 5 + ["cross"]:
        s.press(b)
    time.sleep(1.5)
    s.press("cross"); time.sleep(3)                       # Miami -> Day / Night screen
    got = []
    for r in range(6):
        got.append((s.word(DN_CURSOR), s.word(DN_DAYNIGHT)))
        if r < 5: s.press("down", gap=0.5)
    a = s.screenshot("miami")
    s.record("miami rows", detail=str(got))
    s.check("confirm word per row (day night rain dawn dusk snow)", [d for _c, d in got] == [0, 1, 1, 0, 0, 0], str(got))
    s.press("triangle", gap=1.5)
    for _ in range(7): s.press("down", gap=0.6)           # page 2: Chicago
    s.press("cross", gap=1.0); time.sleep(1)
    s.press("cross"); time.sleep(3)
    for _ in range(4): s.press("down", gap=0.5)
    b = s.screenshot("chicago")
    s.record("chicago cursor", detail="%d dn %d" % (s.word(DN_CURSOR), s.word(DN_DAYNIGHT)))
    s.check("Chicago has 5 rows (cursor on Dusk)", s.word(DN_CURSOR) == 4, "%d" % s.word(DN_CURSOR))
    s.press("triangle", gap=1.5)                          # back to the city list (page 2): Havana's assets now loaded
    s.press("down", gap=0.8); time.sleep(1.5)             # hover Havana (its asset set), then page 1 -> Los Angeles
    for _ in range(3): s.press("down", gap=0.6)
    s.press("cross", gap=1.5)
    for _ in range(2): s.press("down", gap=0.6)
    s.press("cross"); time.sleep(3)
    for _ in range(5): s.press("down", gap=0.5)
    c = s.screenshot("la")
    s.record("la cursor", detail="%d dn %d" % (s.word(DN_CURSOR), s.word(DN_DAYNIGHT)))
    s.check("Los Angeles has 6 rows after a Havana hover (cursor on Snow)", s.word(DN_CURSOR) == 5, "%d" % s.word(DN_CURSOR))
    ims = [Image.open(p) for p in (a, b, c)]
    sh = Image.new("RGB", (ims[0].width * 3, ims[0].height))
    for k, im in enumerate(ims): sh.paste(im, (k * ims[0].width, 0))
    sh.save(str(s.dir / "sheet.png"))

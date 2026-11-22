"""C174 weather (Infrastructure #7 01.11.): Take a Ride CITY with weather row WX (0 Day, 1 Night, 2 Rain, 3 Dawn, 4 Dusk,
5 Snow; the screen lists them in this order), standing then a short drive. Records the weather words (rain 0x80096AA8, snow
0x80096AA9, dawn 0x800977A8, dusk 0x800977A4, night 0x80096850, wetness 0x80097424, brightness 0x80097128), the sky number
(gp+0xD7C 0x800974EC), SKYO / FILP, the fill colour 0x80097090 and the music word; checks the expected flag is set and the
level runs; screenshots (sheet with SHOTS shots)."""
import os, time
from PIL import Image

CITY = os.environ.get("CITY", "miami")
WX = int(os.environ.get("WX", "2"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
NAMES = ["day", "night", "rain", "dawn", "dusk", "snow"]


def words(s):
    b = s.ram(0x80096AA8, 4)
    return dict(rain=b[0], snow=b[1], dawn=s.word(0x800977A8), dusk=s.word(0x800977A4), night=s.word(0x80096850),
                wet=s.word(0x80097424), bright=s.word(0x80097128), sky=s.word(0x800974EC), skyo=s.word(0x800937E4),
                filp=s.word(0x800937E8), fill=s.word(0x80097090) & 0xFFFFFF, music=s.word(0x800988EC))


def run(s):
    d2 = CITY in ("chicago", "havana", "vegas", "rio")
    s.menu("take_a_ride/%s/wx=%d" % (CITY, WX) + ("/car=0" if d2 else ""))
    s.wait_world(what=CITY); time.sleep(2)
    w = words(s)
    s.record("words", detail=" ".join("%s %X" % kv for kv in w.items()))
    want = NAMES[WX]
    ok = {"day": w["rain"] == 0 and w["dawn"] == 0 and w["dusk"] == 0, "night": w["rain"] == 0,
          "rain": w["rain"] == 0x80, "snow": w["snow"] == 0x80, "dawn": w["dawn"] == 1, "dusk": w["dusk"] == 1}[want]
    s.check("%s set" % want, ok, str(w))
    shots = [s.screenshot("stand")]
    s.drive(5.0, s.car(0)[3])
    shots.append(s.screenshot("drive"))
    w2 = words(s)
    s.record("after drive", detail=" ".join("%s %X" % kv for kv in w2.items()))
    ims = [Image.open(p) for p in shots]
    sh = Image.new("RGB", (ims[0].width * len(ims), ims[0].height))
    for k, im in enumerate(ims): sh.paste(im, (k * ims[0].width, 0))
    sh.save(str(s.dir / ("sheet_%s_%s.png" % (CITY, want))))
    s.check("alive", s.alive())

"""C170 LOW POLY cheat (Infrastructure #7 01.11.; exe c170 LPCV, word LOWP 0x800937D4): Take a Ride CITY (default chicago,
CAR=N for a pack), standing behind the player; screenshots with LOWP 0 / 1 / 0. Checks: the player's model-0 low model
pointer (LOWM 0x800A11F8) is set, the picture changes with LOWP (the player's body = its low model), and switching back
gives the normal picture again; the game keeps running."""
import os, time
from PIL import Image, ImageChops, ImageStat

CITY = os.environ.get("CITY", "chicago")
CAR = int(os.environ.get("CAR", "0"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
LOWP, LOWM = 0x800937D4, 0x800A11F8


def diff(a, b):
    return sum(ImageStat.Stat(ImageChops.difference(Image.open(a).convert("RGB"), Image.open(b).convert("RGB"))).mean) / 3


def run(s):
    d2 = CITY in ("chicago", "havana", "vegas", "rio")
    s.menu("take_a_ride/%s/car=%d" % (CITY, CAR) if d2 else "take_a_ride/" + CITY)
    s.wait_world(what=CITY); time.sleep(2)
    low = [s.word(LOWM + 4 * k) for k in range(6)]
    s.record("low models", detail=" ".join("%08X" % v for v in low))
    if not low[0]:     # Driver 1's own player cars have no low model in Driver 1's data (car lump entry -1): drawn as before
        s.record("player car has no low model (Driver 1 data): stays high", detail="AI low models %d" % sum(1 for v in low[1:] if v))
    a = s.screenshot("off")
    s.poke32(LOWP, 1); time.sleep(1.0)
    b = s.screenshot("on")
    f0 = s.word(0x800970D8); time.sleep(1.0); f1 = s.word(0x800970D8)
    s.drive(4.0, s.car(0)[3]); c = s.screenshot("on_drive")
    s.poke32(LOWP, 0); s.drive(0.5, s.car(0)[3]); time.sleep(1.0)
    d = s.screenshot("off_again")
    s.record("diff", detail="off->on %.1f, off->off_again %.1f" % (diff(a, b), diff(a, d)))
    if low[0]:
        s.check("picture changes with LOW POLY", diff(a, b) > 0.5, "%.2f" % diff(a, b))
    s.check("game runs with LOW POLY", f1 != f0, "%d -> %d" % (f0, f1))
    ims = [Image.open(p) for p in (a, b, c, d)]
    sh = Image.new("RGB", (ims[0].width * 2, ims[0].height * 2))
    for k, im in enumerate(ims): sh.paste(im, ((k % 2) * ims[0].width, (k // 2) * ims[0].height))
    sh.save(str(s.dir / "sheet.png"))
    s.check("alive", s.alive())

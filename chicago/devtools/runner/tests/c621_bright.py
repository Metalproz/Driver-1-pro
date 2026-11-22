"""C621 (#197 round 5): demo 401's brightness vs a normal Take a Ride drive at the same spot: Chicago night (+ rain row WX),
the level starts at 401's takeover spot (D2 -82700, -141000), the car drives north 8 s; 4 shots with mean / centre luminance."""
import os, time
from PIL import Image, ImageStat
SESSION = dict(day=os.environ.get("DAY", "var_m56c_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m56c_chi_night.lev"), s4=True,
               start=(int(os.environ.get("SX", "-82700")), int(os.environ.get("SZ", "-141000"))))


def run(s):
    s.menu("take_a_ride/chicago/night" + ("/wx=%s" % os.environ["WX"] if os.environ.get("WX") else "")); s.wait_world(what="start")
    h = s.car(0)[3]; out = []
    for k in range(4):
        s.drive(2.0, h)
        p = s.screenshot("tar_%d" % k)
        im = Image.open(p).convert("L"); w, hh = im.size
        out.append("%.0f/%.0f" % (ImageStat.Stat(im).mean[0], ImageStat.Stat(im.crop((w // 3, hh // 3, 2 * w // 3, hh))).mean[0]))
        import struct
        out.append("ch0 v%d ch1 v%d" % (struct.unpack_from("<H", s.ram(0x800BD498 + 8, 2))[0], struct.unpack_from("<H", s.ram(0x800BD498 + 0x84 + 8, 2))[0]))
    s.record("Take a Ride luminance (mean / centre)", detail=" ".join(out))

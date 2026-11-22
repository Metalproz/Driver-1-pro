"""C586 (#185): Rio's dock yard around Driver 2's secret car (D2 (-69914, 385231) = D1 (-64479, 590801)) drawn as flat ground.
Take a Ride CITY (rio), pose at X, Z with HEADINGS (deg list), each: wait for the world, screenshot, and record the area /
region words, the model table entries (0x80115600) of the yard's models and the PVS buffer around the camera cell."""
import math, os, struct, time

CITY = os.environ.get("CITY", "rio")
X = int(os.environ.get("X", "-64479"))
Z = int(os.environ.get("Z", "590801"))
HEADINGS = [float(h) for h in os.environ.get("HEADINGS", "0,90,180,270").split(",")]
IDS = [int(i) for i in os.environ.get("IDS", "826,1150,723,710,196,1221,1220,1051,984,1050,1052").split(",")]
CMDF = r"D:/recomps/Apps/Driver-DriverRecompiled/devtest/infra185/c586_cmd.txt"   # C347 test aid file (Tanner set-down)
SESSION = dict(s4=True, env={"CHI_C204": "1", "CHI_C347_TEST": CMDF})
MT = 0x80115600
AREA, REGION, ALF, PVSN = 0x800972C0, 0x8009732C, 0x800969E8, 0x800973A8


def sg(v):
    return v - (1 << 32) if v >> 31 else v


def state(s, tag):
    tab = s.ram(MT, 4 * 2048)
    ptr = {i: struct.unpack_from("<I", tab, 4 * i)[0] for i in IDS}
    pvs = s.ram(0x800A80C4, 361)
    centre = pvs[180]
    vis = sum(pvs)
    s.record(tag, detail="area %d region %d alf %d | models %s | pvs centre %d visible %d / 361 (n %d)" % (
        sg(s.word(AREA)), sg(s.word(REGION)), s.word(ALF), " ".join("%d:%x" % (i, p) for i, p in ptr.items()), centre, vis,
        s.word(PVSN)))
    return ptr


def d1c(s, x, z):
    """Driver 2 (x, z) -> Driver 1 via the package's d2_surface.bin transform (as #183's i183.xf)"""
    import glob
    sub = "" if CITY == "chicago" else CITY + "/"
    f = glob.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / (sub + "d2_surface.bin")))[0]
    sc, ox, oz = struct.unpack_from("<iii", open(f, "rb").read(), 20)
    return ((x * sc) >> 16) + ox, ((z * sc) >> 16) + oz


def drive_in(s):
    """DRIVE=x2,z2,heading_deg,secs: pose at that Driver 2 point (area loaded there), then drive holding the heading and
    record the area word + screenshots every 2 s (the way a player enters the yard, no teleport into it)"""
    x2, z2, hd, secs = [float(v) for v in os.environ["DRIVE"].split(",")]
    x, z = d1c(s, int(x2), int(z2))
    s.pose(x, z, math.radians(hd))
    state(s, "drive start")
    t0, k = time.time(), 0
    def tick(ss):
        nonlocal k
        if time.time() - t0 > 2 * (k + 1):
            k += 1
            state(ss, "drive %d pos %s" % (k, ss.pos()))
            ss.screenshot("drive_%02d" % k)
        return False
    s.drive(secs, math.radians(hd), on_tick=tick)
    time.sleep(1.0)
    state(s, "drive end pos %s" % (s.pos(),))
    s.screenshot("drive_end")


def pose_dump(s):
    """POSES="x,z,deg;x,z,deg" (Driver 1): pose, wait, screenshot + full RAM dump (ram_NN.bin) for offline checks"""
    for k, p in enumerate(os.environ["POSES"].split(";")):
        x, z, h = [float(v) for v in p.split(",")]
        s.pose(int(x), int(z), math.radians(h))
        time.sleep(1.5)
        state(s, "p%02d %d %d %d" % (k, x, z, h))
        s.screenshot("p%02d" % k)
        (s.dir / ("ram_%02d.bin" % k)).write_bytes(b"".join(s.ram(0x80000000 + a, 0x10000) for a in range(0, 0x200000, 0x10000)))


def cmd(line):
    from pathlib import Path
    p = Path(CMDF); t = str(p) + ".t"
    open(t, "w").write(line); os.replace(t, p)
    for _ in range(100):
        if not p.exists():
            return True
        time.sleep(0.05)
    return False


def tanner_flow(s):
    """TANNER=1 (#183's way): car posed 1500 south of the stadium action point, Tanner gets out, then is set down at the
    secret car spot (+1500 z) looking south; screenshot + state + player index / camera / car 0 positions"""
    ax, az = d1c(s, -34983, 382653 - 1500)
    s.pose(ax, az, 0.0)
    s.release(); time.sleep(0.5)
    s.hold("up", "triangle"); time.sleep(0.3); s.release(); time.sleep(2.0)
    for k, (x2, z2, look) in enumerate(((-69914, 385231 + 1500, 2048), (-69914, 385231 - 3000, 0), (-50000, 385231, 1024))):
        x, z = d1c(s, x2, z2)
        ok = cmd("tanner %d %d %d" % (x, z, look))
        time.sleep(4.0)
        cam = struct.unpack("<3i", s.ram(0x8008A8F0, 12))
        s.record("tanner %d" % k, detail="cmd %s D1 (%d, %d) player idx %d car0 %s cam %s" % (ok, x, z, s.word(0x80096884), s.pos(), cam))
        state(s, "tanner %d state" % k)
        s.screenshot("tanner_%d" % k)


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    if os.environ.get("TANNER"):
        s.wait_world(what=CITY)
        tanner_flow(s)
        s.check("alive", s.alive())
        return
    if os.environ.get("POSES"):
        s.wait_world(what=CITY)
        pose_dump(s)
        s.check("alive", s.alive())
        return
    if os.environ.get("DRIVE"):
        s.wait_world(what=CITY)
        drive_in(s)
        s.check("alive", s.alive())
        return
    s.wait_world(what=CITY)
    for k, h in enumerate(HEADINGS):
        s.pose(X, Z, math.radians(h))
        time.sleep(1.5)
        state(s, "h%03d" % int(h))
        s.screenshot("yard_h%03d" % int(h))
    s.check("alive", s.alive())

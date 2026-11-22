"""C210 audit (Infrastructure #33 06.11.): every size-dependent attribute of a C210-scaled car in game. Take a Ride CITY
(NIGHT=1: night) with the car pack FILE (e.g. d2_chicago_m10.cpk; its twin <stem>_x.cpk is expected when the car goes to
the other game's map). Package with CHI_C210=1 + CHI_CARPACKS (probe env).
Checks (the loaded file's chunks vs guest words): cosmetics row 0 = COSR (lights / exhaust / smoke / fire / wheel points,
ride height), PBX / PBZ = CBOX x / z, CBXT[0] centre = CBOX cz, tyre-track row SKC = row 0, shadow quad set, chase camera
= C163's formula on CBOX (z, colBox.vy), glow sizes log line; then drive / brake / reverse / burnout + turn (skid marks) /
crash (dents) shots, and the C204 door: get out at rest, Tanner's side offset from the parked car vs its box half width.
DOOR=0 skips the on-foot part."""
import glob, math, os, re, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from c166_pack_sweep import chunks

CITY = os.environ.get("CITY", "miami")
FILE = os.environ.get("FILE", "d2_chicago_m10.cpk")
NIGHT = os.environ.get("NIGHT") == "1"
DOOR = os.environ.get("DOOR", "1") != "0"
os.environ.setdefault("CHI_C204", "1")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
D1MAPS = ("miami", "frisco", "la", "ny", "newtown", "interview", "desert")
CAR0, CAR24 = 0x8009B0A4, 0x8009B0A4 + 24 * 0x18C


def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


def s32(v):
    return v - (1 << 32) if v >> 31 else v


def c163(bz, by):
    num, den = 2 * bz + by + 327, 2 * 495 + 111 + 327

    def sc(base):
        if den <= 0 or num <= 0 or (num * 100 >= den * 85 and num * 100 <= den * 115):
            return base
        q = base * num + den // 2                    # C: int64 division truncates toward zero
        return q // den if q >= 0 else -((-q) // den)
    d, h = sc(1600), sc(-300)
    return max(600, min(4000, d)), min(-40, h)


def logtext(s):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime) + [str(s.copy_dir / "run.log")]
    for cand in logs[::-1]:
        if os.path.exists(cand) and os.path.getmtime(cand) > s.t0:
            return open(cand, encoding="utf-8", errors="replace").read()
    return ""


def tap(s, *b, after=1.0, frames=3):
    bits = {"up": 0x1000, "triangle": 0x10, "cross": 0x40, "square": 0x80}
    want = sum(bits.get(x, 0) for x in b)
    s.hold(*b)
    t = time.time()
    while (s.word(0x8009705C) & want) != want and time.time() - t < 3.0:
        time.sleep(0.005)
    f0 = s.word(0x800970D8)
    while s.word(0x800970D8) < f0 + frames - 1 and time.time() - t < 3.0:
        time.sleep(0.005)
    s.release(); time.sleep(after)


def run(s):
    idx = glob.glob(str(s.copy_dir / "**" / "assets" / "cars" / "index.bin"), recursive=True)[0]
    b = open(idx, "rb").read()
    n = struct.unpack_from("<I", b, 4)[0]
    rows = [b[8 + 84 * i: 8 + 84 * (i + 1)] for i in range(n)]
    car = next(i + 1 for i, r in enumerate(rows) if r[:32].split(b"\0")[0].decode() == FILE)
    game = rows[car - 1][80]
    twin = (game == 2) == (CITY in D1MAPS)
    fx = FILE[:-4] + "_x.cpk" if twin else FILE
    if not os.path.exists(os.path.join(os.path.dirname(idx), fx)):   # a package without C210: the plain pack (comparison)
        fx = FILE
    pk = chunks(open(os.path.join(os.path.dirname(idx), fx), "rb").read())
    cb = struct.unpack_from("<%dh" % (len(pk["CBOX"]) // 2), pk["CBOX"])
    sh = struct.unpack_from("<12i", pk["SHDW"])
    s.record("pack", detail="row %d %s game %d -> %s; CBOX %s SHDW box %s ratio %d WHEL %d" % (
        car, FILE, game, fx, cb, sh[9:11], sh[11], struct.unpack_from("<h", pk["WHEL"])[0]))
    s.menu("take_a_ride/%s%s/car=%d" % (CITY, "/night" if NIGHT else "", car)); s.wait_world(what=CITY); time.sleep(3)
    txt = logtext(s)
    picked = re.findall(r"C157 car \d+ '[^']*' \(([^,]+), (\d+) bytes\)", txt)
    if picked:                                       # the game's stdout is buffered: else see game.log after the run
        s.check("loaded file %s" % fx, picked[-1][0].replace("\\", "/").endswith("/" + fx), str(picked[-1:]))
    s.check("cosmetics row 0 = COSR (lights, exhaust, smoke, fire, wheels, ride height)", s.ram(0x800A0E20, 100) == pk["COSR"])
    pbx, pbz = s.word(0x80093384), s.word(0x80093388)
    s.check("player box PBX / PBZ = CBOX x / z", (pbx, pbz) == (cb[0], cb[1]), "%d / %d vs %s" % (pbx, pbz, cb[:2]))
    pbs = s.word(0x8009338C) & 0xFFFF
    s.record("wall box", detail="PBS low %d (car box x %d x 169 / 186 = %d)" % (pbs, cb[0], (cb[0] * 169 + 93) // 186))
    cz = s16(s.word(0x80093774))
    s.check("box centre CBXT[0].cz = CBOX cz", cz == cb[2], "%d vs %d" % (cz, cb[2]))
    s.check("tyre-track row SKC = row 0 (the car's own wheels)", s.word(0x800937A4) == 0x800A0E20, "%08X" % s.word(0x800937A4))
    shd = [s.word(0x80093480 + 4 * k) for k in range(4)]
    s.check("shadow quad set (SHD words)", any(shd), " ".join("%08X" % w for w in shd))
    d, h = s.word(0x80096A64), s32(s.word(0x8008A1E0))
    ed, eh = c163(cb[1], cb[4] if len(cb) > 4 else 0)
    s.check("chase camera = C163 on the file's box (z %d, y %d)" % (cb[1], cb[4] if len(cb) > 4 else 0), (d, h) == (ed, eh),
            "%d / %d vs %d / %d" % (d, h, ed, eh))
    time.sleep(1.0)
    glow = re.findall(r"C210 player glow sizes ([^\n]+)", logtext(s))
    s.record("glow", detail=glow[-1] if glow else "no log line")
    if glow:
        s.check("glow sizes follow the file's length ratio", ("ratio %d," % sh[11]) in glow[-1], str(glow[-1:]))
    s.screenshot("start")
    for k in range(int(os.environ.get("SHOTS", "0"))):   # comparison shots: traffic passing the standing car
        time.sleep(1.2); s.screenshot("side%d" % k)
    hd = s.car(0)[3]
    for k in range(int(os.environ.get("DRIVE_SHOTS", "0"))):   # comparison shots while driving among traffic
        s.drive(1.0, hd); s.screenshot("drive%d" % k)
    if os.environ.get("ONLY_SHOTS") == "1":
        return
    if struct.unpack_from("<I", pk["INFO"], 12)[0] & 1:   # a police car: siren + light bar (R1, Driver 1's player cop)
        s.record("cop", detail="COPF %d COPP %08X" % (s.word(0x800937DC), s.word(0x800937E0)))
        s.press("r1", hold=0.2, gap=1.5); s.screenshot("siren")
    if DOOR:                                         # C204: get out at rest; Tanner's side offset from the parked car
        tap(s, "up", "triangle", after=2.5)
        c24 = s.ram(CAR24, 0x100); c0 = s.ram(CAR0, 0x30)
        p24 = struct.unpack_from("<3i", c24, 0x18); p0 = struct.unpack_from("<3i", c0, 0x18)
        a = (struct.unpack_from("<i", c24, 0xF8)[0] & 4095) * 2 * math.pi / 4096
        dx, dz = p0[0] - p24[0], p0[2] - p24[2]
        side = abs(dx * math.cos(a) - dz * math.sin(a)); along = dx * math.sin(a) + dz * math.cos(a)
        s.record("door", detail="Tanner %s car24 %s: side %.0f along %.0f (box half w %d / l %d)" % (p0, p24, side, along, cb[0], cb[1]))
        s.check("got out beside the car's own box (side > half width)", side > cb[0], "side %.0f half w %d" % (side, cb[0]))
        s.screenshot("door")
        tap(s, "triangle", after=3.0)
    h0 = s.car(0)[3]
    s.drive(3.0, h0); s.hold("square"); time.sleep(0.5); s.screenshot("brake"); time.sleep(1.5); s.screenshot("reverse")
    s.release(); time.sleep(0.5)
    s.hold("cross", "square"); time.sleep(2.5); s.hold("cross", "left"); time.sleep(1.2); s.release(); time.sleep(0.8)
    s.screenshot("skid")
    dmg0 = s.ram(CAR0 + 0x17C, 2)
    s.drive(8.0)                                     # straight on until something stops the car (crash)
    dmg1 = s.ram(CAR0 + 0x17C, 2)
    s.record("hit", detail="damage %d -> %d" % (struct.unpack("<H", dmg0)[0], struct.unpack("<H", dmg1)[0]))
    s.screenshot("hit")
    s.check("alive", s.alive(2.0))

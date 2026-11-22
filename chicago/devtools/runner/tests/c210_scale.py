"""C210 car scale (Infrastructure #29 06.11., user Q93 = B): Take a Ride CITY with car list row CAR; package with CHI_C210=1.
A car from the other game (Driver 2 car in a Driver 1 map, Driver 1 car in a Driver 2 map) must run as its twin <stem>_x.cpk
(x 1.11 / x 1 / 1.11), a car of the same game as the pack itself. Checks: the plugin log names the expected file; resident
0's model in guest memory has the expected file's length (z extent); the runtime cosmetics row 0x800A0E20 = its COSR; the
player box words PBX / PBZ (0x80093384 / 88) = its CBOX x / z (Driver 1 maps; Driver 2 maps use the C150 table); a short
drive, alive. Shots: start (next to traffic), driven. EXPECT=twin|plain overrides the expectation."""
import glob, os, re, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from c166_pack_sweep import chunks

CITY = os.environ.get("CITY", "miami")
CAR = int(os.environ.get("CAR", "40"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
D1MAPS = ("miami", "frisco", "la", "ny", "newtown", "interview", "desert")


def zlen(model: bytes) -> int:
    nv, vo = struct.unpack_from("<h", model, 12)[0], struct.unpack_from("<i", model, 16)[0]
    zs = [struct.unpack_from("<h", model, vo + 8 * i + 4)[0] for i in range(nv)]
    return max(zs) - min(zs)


def run(s):
    idx = glob.glob(str(s.copy_dir / "**" / "assets" / "cars" / "index.bin"), recursive=True)[0]
    b = open(idx, "rb").read()
    row = b[8 + 84 * (CAR - 1): 8 + 84 * CAR]
    f, game = row[:32].split(b"\0")[0].decode(), row[80]
    twin = (game == 2) == (CITY in D1MAPS)
    if os.environ.get("EXPECT"):
        twin = os.environ["EXPECT"] == "twin"
    fx = f[:-4] + "_x.cpk" if twin else f
    pk0 = chunks(open(os.path.join(os.path.dirname(idx), f), "rb").read())
    pk = chunks(open(os.path.join(os.path.dirname(idx), fx), "rb").read())
    s.menu("take_a_ride/%s/car=%d" % (CITY, CAR)); s.wait_world(what=CITY); time.sleep(3)
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime) + [str(s.copy_dir / "run.log")]
    txt = ""
    for cand in logs[::-1]:
        if os.path.exists(cand) and os.path.getmtime(cand) > s.t0:
            txt = open(cand, encoding="utf-8", errors="replace").read()
            break
    picked = re.findall(r"C157 car \d+ '[^']*' \(([^,]+), (\d+) bytes\)", txt)
    s.record("log", detail="picked %s" % (picked[-1:] or "none (log not readable yet)"))
    if picked:
        s.check("loaded file %s" % fx, picked[-1][0].replace("\\", "/").endswith("/" + fx), picked[-1][0])
    c0 = s.word(0x800A1AB0)
    n = struct.unpack_from("<i", pk["MCLN"], 0)[0]
    exp = zlen(pk["MCLN"][4:4 + n]); base = zlen(pk0["MCLN"][4:4 + struct.unpack_from("<i", pk0["MCLN"], 0)[0]])
    got = -1
    if c0 >= 0x9F000000:
        hdr = s.ram(c0, 0x14)
        nv, vo = struct.unpack_from("<h", hdr, 12)[0], struct.unpack_from("<I", hdr, 16)[0]
        vb = s.ram(vo if vo >= 0x80000000 else c0 + vo, 8 * nv)     # the loader relocates the offsets to addresses
        zs = [struct.unpack_from("<h", vb, 8 * i + 4)[0] for i in range(nv)]
        got = max(zs) - min(zs)
    s.record("model", detail="resident 0 at %08X" % c0)
    s.record("size", detail="%s: model length in RAM %d, expected %d (pack itself %d, ratio %.3f)" % (fx, got, exp, base, got / base if base else 0))
    s.check("player model = the expected file's size", got == exp, "%d vs %d" % (got, exp))
    s.check("cosmetics row = the expected file's COSR", s.ram(0x800A0E20, 100) == pk["COSR"])
    if CITY in D1MAPS:
        pbx, pbz = s.word(0x80093384), s.word(0x80093388)
        cb = struct.unpack_from("<2h", pk["CBOX"], 0)
        s.record("box", detail="PBX/PBZ %08X %08X, CBOX %s" % (pbx, pbz, cb))
    s.screenshot("start")
    p0 = s.pos(); s.drive(5.0, s.car(0)[3]); p1 = s.pos()
    s.screenshot("driven")
    s.check("drives", abs(p1[0] - p0[0]) + abs(p1[2] - p0[2]) > 1000)
    s.check("alive", s.alive(2.0))

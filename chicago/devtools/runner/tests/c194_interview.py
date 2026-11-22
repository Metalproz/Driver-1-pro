"""C194 (user probe 25: 'Take a Ride on Interview shows no car option'): with car packs (CHI_CARPACKS, default work/
polish_carpacks_8) the Interview row opens the car groups like Newtown's (Day only); CAR = list entry (0 = Interview's own
car, N = index row N, default a Driver 2 car). Checks: the level is Interview (CITY 2, mission 0xAE = its own test, the
selector's timer off), the picked pack is the player's car (model 0 pointer in pack memory, vertex / polygon counts), it
drives. CAR=0: Interview's own car (Driver 1's model, no pack).""" 
import glob, os, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from c166_pack_sweep import chunks

WORK = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "work")
CAR = int(os.environ.get("CAR", "45"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True,
               env={"CHI_CARPACKS": os.environ.get("CHI_CARPACKS", os.path.abspath(os.path.join(WORK, "polish_carpacks_8")))})


def run(s):
    idx = glob.glob(str(s.copy_dir / "**" / "assets" / "cars" / "index.bin"), recursive=True)[0]
    b = open(idx, "rb").read()
    f = b[8 + 84 * (CAR - 1): 40 + 84 * (CAR - 1)].split(b"\0")[0].decode() if CAR else "-"
    pk = chunks(open(os.path.join(os.path.dirname(idx), f), "rb").read()) if CAR else {"MCLN": bytes(0x20)}
    s.menu("take_a_ride/interview/car=%d" % CAR); s.wait_world(what="interview"); time.sleep(3)
    city, mission = s.word(0x80096834), s.word(0x80096808)
    c0 = s.word(0x800A1AB0)
    nv, npl = struct.unpack_from("<HH", pk["MCLN"], 4 + 0xC)
    rv, rp = struct.unpack_from("<HH", s.ram(c0, 0x10), 0xC) if c0 else (-1, -1)
    s.record("level", detail="CITY %d mission %#x, pack %s model %d/%d (pack %d/%d), model 0 %08X, timer op %08X"
             % (city, mission, f, rv, rp, nv, npl, c0, s.word(0x801E0714)))
    s.check("Interview loaded (CITY 2, its mission 0xAE)", city == 2 and mission == 0xAE, "CITY %d mission %#x" % (city, mission))
    if CAR:
        s.check("pack is the player's car", c0 >= 0x9F000000 and (rv, rp) == (nv, npl), "%08X %d/%d vs %d/%d" % (c0, rv, rp, nv, npl))
    else:
        s.check("own car: Driver 1's model (RAM, not pack memory)", 0 < c0 < 0x9F000000, "%08X" % c0)
    s.screenshot("pack_car")
    p0 = s.pos(); s.drive(5.0, s.car(0)[3]); p1 = s.pos()
    s.screenshot("pack_driven")
    s.check("drives", abs(p1[0] - p0[0]) + abs(p1[2] - p0[2]) > 2000, "%s -> %s" % (p0, p1))
    s.check("alive", s.alive(2.0))

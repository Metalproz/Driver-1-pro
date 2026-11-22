"""C177 any car in a Driver 1 city (Infrastructure #7 01.11.): Take a Ride CITY (miami / frisco / la / ny) with car list row
CAR. Checks: the pack is resident 0 (pack memory, the pack's vertex / polygon counts), the runtime cosmetics row 0x800A0E20 = the
pack's COSR, the city's player damage pointers -> the pack rows, a Driver 2 pack's engine on voice 0 (slot 29). Then quit,
Take a Ride again with the own car (row 0): Driver 1's damage pointers, box words 0x80093380..8C = 0 (classic bit-exact)."""
import glob, os, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from city_switch import quit_to_menu, menu_again
from c166_pack_sweep import chunks

CITY = os.environ.get("CITY", "miami")
CAR = int(os.environ.get("CAR", "45"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
CSN = {"miami": 0, "frisco": 1, "la": 3, "ny": 5, "newtown": 7}


def run(s):
    idx = glob.glob(str(s.copy_dir / "**" / "assets" / "cars" / "index.bin"), recursive=True)[0]
    b = open(idx, "rb").read()
    f = b[8 + 84 * (CAR - 1): 40 + 84 * (CAR - 1)].split(b"\0")[0].decode()
    pk = chunks(open(os.path.join(os.path.dirname(idx), f), "rb").read())
    cs = CSN[CITY]
    ev0, ep0 = s.word(0x8008A6BC + 4 * cs), s.word(0x8008A6FC + 4 * cs)
    s.menu("take_a_ride/%s/car=%d" % (CITY, CAR)); s.wait_world(what=CITY); time.sleep(3)
    c0 = s.word(0x800A1AB0)
    nv, npl = struct.unpack_from("<HH", pk["MCLN"], 4 + 0xC)
    rv, rp = struct.unpack_from("<HH", s.ram(c0, 0x10), 0xC) if c0 else (-1, -1)
    cos = s.ram(0x800A0E20, 100) == pk["COSR"]
    ev, ep = s.word(0x8008A6BC + 4 * cs), s.word(0x8008A6FC + 4 * cs)
    gp = [s.word(0x80093380 + 4 * i) for i in range(4)]
    v0 = s.word(0x800BD498 + 0x1C); sl29 = s.word(0x800BCA74 + 16 * 29)
    s.record("pack", detail="%s: model %d/%d pack %d/%d, cos %s, dmg ptr %08X/%08X (was %08X/%08X), PDMG/PBX/PBZ/PBS %s, voice0 %05X slot29 %05X"
             % (f, rv, rp, nv, npl, cos, ev, ep, ev0, ep0, gp, v0, sl29))
    s.check("pack is the player's car", c0 >= 0x9F000000 and (rv, rp) == (nv, npl), "%08X" % c0)
    s.check("pack cosmetics row", cos, "")
    s.check("pack damage rows", "DMGR" not in pk or ev >= 0x9F000000, "%08X" % ev)
    game = struct.unpack_from("<i", pk["INFO"], 0)[0]
    if game == 2:
        s.check("Driver 2 pack engine on voice 0", sl29 and v0 == sl29, "%05X vs %05X" % (v0, sl29))
    s.screenshot("pack_car")
    s.drive(4.0, s.car(0)[3]); s.screenshot("pack_driven")
    quit_to_menu(s)
    s.screenshot("after_quit")
    orig = s.car_list_pick
    s.car_list_pick = lambda car_=0, d2=True, city=None, _o=orig: _o(0, d2, city)
    try:
        menu_again(s, CITY, CITY)
    finally:
        s.car_list_pick = orig
    s.wait_world(what="own car"); time.sleep(2)
    ev2, ep2 = s.word(0x8008A6BC + 4 * cs), s.word(0x8008A6FC + 4 * cs)
    gp2 = [s.word(0x80093380 + 4 * i) for i in range(4)]
    s.record("own", detail="dmg ptr %08X/%08X, words %s, model 0 %08X" % (ev2, ep2, gp2, s.word(0x800A1AB0)))
    s.check("own car: Driver 1 pointers back", (ev2, ep2) == (ev0, ep0), "%08X/%08X vs %08X/%08X" % (ev2, ep2, ev0, ep0))
    s.check("own car: no pack words", gp2 == [0, 0, 0, 0] and s.word(0x800A1AB0) < 0x9F000000, str(gp2))
    rl = [s.word(0x80093398), s.word(0x8009339C)]
    s.check("own car: no Driver 2 rule table (C176)", rl == [0, 0], str(rl))

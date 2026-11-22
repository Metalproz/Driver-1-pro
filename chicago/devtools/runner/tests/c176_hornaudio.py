"""C176 picked car's horn by ear and by data (Infrastructure #8 01.11.; user: a D2 car in a D1 map has the wrong horn).
Take a Ride CITY with car list row CAR: hold R1, voice 4's start address -> its SPU bytes vs the car's own horn (pack SNDB
kind 2 = the bytes its own Driver 2 city plays; Driver 1 packs / the demo Buick: Driver 1's horn s8 at bank 0 entry 8);
police packs: R1 toggles the siren (voice 4 never plays a horn). WAV of each honk (tap 3 = SPU voices). Then pause ->
Restart and the same check, then quit and Take a Ride CITY2 (default: another map) with the same row: the same check."""
import glob, os, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from c166_pack_sweep import chunks
from city_switch import quit_to_menu, menu_again

CITY = os.environ.get("CITY", "miami")
CITY2 = os.environ.get("CITY2", "frisco" if CITY != "frisco" else "ny")
CAR = int(os.environ.get("CAR", "57"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
SFX_TAB = 0x800BCA74


def spu(s, a, n):
    r = s.d.cmd("spu_ram", addr=a, len=n)
    return bytes.fromhex(r.get("hex", "")) if isinstance(r, dict) else b""


def honk(s, tag, want, police):
    starts = set()
    s.hold("r1")
    for _ in range(14):
        r = s.d.cmd("spu_voices")
        for v in r.get("voices", []) if isinstance(r, dict) else []:
            if v.get("v") == 4 and v.get("active") and v.get("start"):
                starts.add(int(v["start"], 16))
        time.sleep(0.08)
    s.release()
    try:
        s.audio("horn_%s" % tag, secs=2.0, tap=3)   # the last 2 s = the honk
    except Exception as e:                                 # the WAV is for listening only
        s.record("audio", ok=True, detail="no capture: %s" % e)
    e8 = s.word(SFX_TAB + 16 * 8)
    match = [a for a in starts if want and spu(s, a, len(want)) == want]
    s.record("honk", detail="%s: voice 4 starts %s, entry 8 %05X, own horn match %s" % (tag, sorted("%05X" % a for a in starts), e8, ["%05X" % a for a in match]))
    if police:
        s.check("%s: police pack, R1 = siren (no horn on voice 4)" % tag, not match and e8 not in starts, "")
    else:
        s.check("%s: R1 plays the car's own horn" % tag, bool(match), "starts %s" % sorted("%05X" % a for a in starts))


def run(s):
    idx = glob.glob(str(s.copy_dir / "**" / "assets" / "cars" / "index.bin"), recursive=True)[0]
    b = open(idx, "rb").read()
    f = b[8 + 84 * (CAR - 1): 40 + 84 * (CAR - 1)].split(b"\0")[0].decode()
    pk = chunks(open(os.path.join(os.path.dirname(idx), f), "rb").read())
    game, _c, _m, flags = struct.unpack_from("<4i", pk["INFO"], 0)
    police = bool(flags & 1)
    want = b""
    snd = pk.get("SNDB", b"")
    if snd and game == 2:
        k, q = struct.unpack_from("<I", snd, 0)[0], 4
        for _ in range(k):
            kind, rt, lp, z = struct.unpack_from("<4I", snd, q)
            if kind == 2:
                want = snd[q + 16: q + 16 + min(z, 256)]
            q += 16 + ((z + 3) & ~3)
    s.menu("take_a_ride/%s/car=%d" % (CITY, CAR)); s.wait_world(what=CITY); time.sleep(3)
    if not want:                                            # Driver 1 cars: the city's own player horn (entry 8)
        e8 = s.word(SFX_TAB + 16 * 8)
        want = spu(s, e8, 256)
    s.record("car", detail="%s game %d flags %X police %s, horn bytes %d" % (f, game, flags, police, len(want)))
    honk(s, CITY, want, police)
    s.press("start", gap=1.5); s.press("down", gap=0.5); s.press("cross", gap=1.0); s.press("left", gap=0.4); s.press("cross", gap=1.0)
    s.wait_world(what="restart"); time.sleep(3)
    honk(s, CITY + "_restart", want, police)
    quit_to_menu(s)
    orig = s.car_list_pick
    s.car_list_pick = lambda car_=0, d2=True, city=None, _o=orig: _o(CAR, d2, city)
    try:
        menu_again(s, CITY, CITY2)
    finally:
        s.car_list_pick = orig
    s.wait_world(what=CITY2); time.sleep(3)
    if game != 2:
        want = spu(s, s.word(SFX_TAB + 16 * 8), 256)
    honk(s, CITY2, want, police)

"""C173 Euro Demo 43 beta Buick row (Infrastructure #7 01.11.): Take a Ride CITY (default chicago), car list row CAR (default
5 = right after the retail Skylark m05). The index row has flags 0x40; with the pack file (the demo disc registered / CHI_D1DEMO_CAR) the
pick loads it (resident 0 in pack memory, the pack's vertex / polygon counts); without it (EXPECT=missing) the row is drawn
greyed 'Euro Demo 43 missing!', cross does nothing (the screen stays, no pack loaded)."""
import glob, os, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

CITY = os.environ.get("CITY", "chicago")
CAR = int(os.environ.get("CAR", "5"))
EXPECT = os.environ.get("EXPECT", "present")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def log_text(s):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    return open(logs[-1], errors="replace").read() if logs else ""


def run(s):
    from c166_pack_sweep import chunks
    idx = glob.glob(str(s.copy_dir / "**" / "assets" / "cars" / "index.bin"), recursive=True)[0]
    b = open(idx, "rb").read()
    row = b[8 + 84 * (CAR - 1): 8 + 84 * CAR]
    f = row[:32].split(b"\0")[0].decode(); flags = row[83]
    present = os.path.isfile(os.path.join(os.path.dirname(idx), f))
    s.record("row", detail="%s flags %02X file %s" % (f, flags, "present" if present else "absent"))
    s.check("demo row flagged 0x40", f.startswith("d1demo") and flags == 0x40, "%s %02X" % (f, flags))
    s.check("pack file as expected", present == (EXPECT == "present"), "present %s" % present)
    if EXPECT == "present":
        s.menu("take_a_ride/%s/car=%d" % (CITY, CAR)); s.wait_world(what="demo car"); time.sleep(1.5)
        m = chunks(open(os.path.join(os.path.dirname(idx), f), "rb").read())["MCLN"]
        nv, npl = struct.unpack_from("<HH", m, 4 + 0xC)
        c0 = s.word(0x800A1AB0)
        rv, rp = struct.unpack_from("<HH", s.ram(c0, 0x10), 0xC) if c0 else (-1, -1)
        s.check("demo pack is the player's car", c0 >= 0x9F000000 and (rv, rp) == (nv, npl), "%08X %d/%d vs %d/%d" % (c0, rv, rp, nv, npl))
        s.screenshot("demo_car")
    else:
        try:
            s.menu("take_a_ride/%s/car=%d" % (CITY, CAR))
            s.check("cross on the greyed row does not start a level", False, "a level started")
        except Exception as e:
            s.record("menu stayed", detail=str(e)[:120])
        s.screenshot("greyed_row")
        s.check("no pack loaded for the greyed row", "d1demo" not in log_text(s), "")
        s.check("still in the menu", s.word(0x801CDE5C) == 6, "screen %d" % s.word(0x801CDE5C))

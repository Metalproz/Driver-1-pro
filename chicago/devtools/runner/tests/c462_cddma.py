"""C462 (Infrastructure #167, 17.11.): a CD DMA into mod memory that runs past its end wrapped into main RAM 0x0.. (kernel A0 /
B0 / C0 stubs + PCB wiped; C374's trace 'CD DMA ch3 madr 9F1FFBE0 end 002003E0'). Forced repro: Take a Ride CITY, drive; when
Driver 1's spool reader (dest gp+0xA80 = 0x800971F0, countdown gp+0xA8C = 0x800971FC) is reading into mod memory (dest 0x9F..)
the test moves its dest to 0x9F200000 - OVER (default 0x400): the next sector straddles the end and every later one lies past it.
Checks: kernel RAM 0x80000000..0x800003FF unchanged, game alive (VSync + frame counter run) for HOLD s, and with CHI_C462=1 the
'C462 CD DMA ch3 past mod memory' log line. The region read is lost (world data of that region may be wrong: test only).
Without CHI_C462 the kernel is expected to be wiped (FAIL = the repro)."""
import glob, os, time

CITY = os.environ.get("CITY", "chicago")
OVER = int(os.environ.get("OVER", "0x400"), 0)
HOLD = float(os.environ.get("HOLD", "20"))
TRIES = float(os.environ.get("TRIES", "90"))
SESSION = dict(day=os.environ.get("DAY", "var_polish_chi13_day.lev"), night=os.environ.get("NIGHTLEV", "var_polish_chi13_night.lev"), s4=True)
DEST, COUNT, VSYNC, FRAME = 0x800971F0, 0x800971FC, 0x80095250, 0x800970D8


def log_text(s):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    return open(logs[-1], errors="replace").read() if logs else ""


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what="start"); time.sleep(1.0)
    k0 = s.ram(0x80000000, 0x400)
    s.record("kernel", detail="B0 stub %s" % k0[0xB0:0xC0].hex())
    hit = None
    t = time.time()

    def tick(_s):
        nonlocal hit
        for _ in range(40):
            d, c = s.word(DEST), s.word(COUNT)
            if (d >> 24) == 0x9F and 0 < c < 0x8000:
                s.poke32(DEST, 0x9F200000 - OVER)
                hit = (d, c)
                return True
        return time.time() - t > TRIES

    s.drive(TRIES + 5, on_tick=tick)
    s.check("spool read into mod memory caught", hit is not None,
            "dest %08x countdown %d -> dest %08x" % (hit[0], hit[1], 0x9F200000 - OVER) if hit else "no read seen")
    if not hit:
        return
    v0, f0 = s.word(VSYNC), s.word(FRAME)
    time.sleep(HOLD)
    alive = s.word(VSYNC) != v0 and s.word(FRAME) != f0
    k1 = s.ram(0x80000000, 0x400)
    diff = [i for i in range(0, 0x400, 4) if k0[i:i + 4] != k1[i:i + 4]]
    s.check("kernel RAM 0x0..0x3FF unchanged", not diff, "%d words changed, first %s" % (len(diff), ["%03x" % i for i in diff[:6]]))
    s.check("alive", alive, "vsync %d -> %d, frame %d -> %d" % (v0, s.word(VSYNC), f0, s.word(FRAME)))
    lines = [l for l in log_text(s).splitlines() if "C462" in l]
    s.record("c462 log", detail=" | ".join(lines[:3]))
    if os.environ.get("CHI_C462") == "1":
        s.check("C462 logged", bool(lines), "%d lines" % len(lines))
    s.screenshot("after")

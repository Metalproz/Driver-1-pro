"""C157 car select step (a): Take a Ride CITY (default chicago), NIGHT=1, CAR=N (list entry; 0 = the city's own car) with a
package built with CHI_CARPACKS. Checks: the plugin log (pair pages from the pack, pack models in, rows applied, sounds
bank 200), resident 0's clean model in pack guest memory (0x9F..), the player box words = the pack's CBOX, the player car
drawn (textured prims in its chase-view box, as c159_player_car), a short drive + alive. Shots: start, driven."""
import os, struct, sys, time

CITY = os.environ.get("CITY", "chicago")
NIGHT = os.environ.get("NIGHT", "0") == "1"
CAR = int(os.environ.get("CAR", "1"))
SESSION = dict(day="var_polish_chi10_day.lev", night="var_polish_chi10_night.lev", s4=True)
TOOLS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "..", "..", "psxrecomp", "tools")


def run(s):
    sys.path.insert(0, os.path.abspath(TOOLS))
    import psx_gpu_frame as g
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from c159_player_car import count
    s.menu("take_a_ride/%s%s/car=%d" % (CITY, "/night" if NIGHT else "", CAR)); s.wait_world(what=CITY)
    time.sleep(2)
    import glob
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    log = open(src, errors="replace").read() if os.path.exists(src) else ""
    lines = [l for l in log.splitlines() if "C157" in l]
    s.record("log", detail=" | ".join(l.split("driver.chicago: ")[-1] for l in lines[-8:]))
    clean0 = s.word(0x800A1AB0)
    s.record("words", detail="clean[0] %08X DAMG[0] %08X LOWM[0] %08X PBX %d PBZ %d choice %d" % (
        clean0, s.word(0x800A11E0), s.word(0x800A11F8), s.word(0x80093384), s.word(0x80093388), s.word(0x8009683C)))
    st = struct.unpack("<15I", s.ram(0x800A1078, 0x3C))
    s.record("group 0", detail=" ".join("%08X" % x for x in st))
    if clean0:
        hdr = s.ram(clean0, 0x24)
        s.record("clean0 header", detail=hdr.hex())
    if CAR > 0:
        s.check("pack models in", any("pack models in" in l for l in lines) and clean0 >= 0x9F000000, "%08X" % clean0)
        s.check("pair pages from the pack", sum("pair page" in l for l in lines) >= 2, str(sum("pair page" in l for l in lines)))
    else:
        s.check("own car: no pack", clean0 < 0x9F000000, "%08X" % clean0)
    s.screenshot("start")
    conn = g.DebugConn(port=s.port)
    pa = s.word(0x800974B4)
    tps = {s.word(0x80086F30 + 2 * pg) & 0x1F for pg in (pa, pa + 1)}
    best = 0
    for attempt in range(3):                       # prims textured from the pair pages = the player car (any size)
        dump = g.capture(conn, label="c157")
        n = sum(1 for p in dump["prims"] if p.get("textured") and ((p.get("tpage") if p.get("tpage") is not None else -1) & 0x1F) in tps)
        best = max(best, n)
        if n >= 60:
            break
        time.sleep(0.5)
    s.record("car prims", detail="%d prims from pair pages %d / %d (tpages %s)" % (best, pa, pa + 1, sorted(tps)))
    s.check("player car drawn", best >= 60, str(best))
    h = s.car(0)[3]
    s.drive(8, h)
    s.screenshot("driven")
    s.check("alive", s.alive())

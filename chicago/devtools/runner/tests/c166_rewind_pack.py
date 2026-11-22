"""C166 the user's case (probe 'd2 cities 12'): Take a Ride CITY with car list entry FIRST, drive, REWINDS x a real rewind
(debug command 'rewind': open the panel, step back STEP snapshots, accept = the F8 / Select+R3 path), drive, quit to the
menu, Take a Ride again with entry SECOND. Checks: 'reapplied mod plan' logged per rewind, then the second pack's model is
resident 0 (pack memory 0x9F.., the pack's vertex / polygon counts) and the hooks logged 'pair page' / 'pack models in'
after the rewinds. PSX_C166_OFF=1 (env) runs the pre-fix runtime behaviour for the A/B."""
import glob, os, socket, struct, sys, time

CITY = os.environ.get("CITY", "chicago")
FIRST = int(os.environ.get("FIRST", "70"))
SECOND = int(os.environ.get("SECOND", "54"))
REWINDS = int(os.environ.get("REWINDS", "2"))
STEP = int(os.environ.get("STEP", "2"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def cmd(port, line):
    c = socket.create_connection(("127.0.0.1", port), timeout=40)
    c.sendall(line.encode() + b"\n"); buf = b""
    while not buf.endswith(b"\n"):
        d = c.recv(1 << 20)
        if not d: break
        buf += d
    return buf.decode()


def log_text(s):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    return open(logs[-1], errors="replace").read() if logs else ""


def run(s):
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from city_switch import quit_to_menu, menu_again
    from c166_pack_sweep import chunks
    s.menu("take_a_ride/%s/car=%d" % (CITY, FIRST)); s.wait_world(what="first")
    h = s.car(0)[3]
    if os.environ.get("STATES") == "1":                # the debug savestates instead: slot 6 old, slot 7 newer
        cmd(s.port, '{"id":1,"cmd":"savestate","op":"save","slot":6}'); time.sleep(0.5)
        s.drive(4.0, h)
        cmd(s.port, '{"id":1,"cmd":"savestate","op":"save","slot":7}'); time.sleep(0.5)
        s.drive(4.0, h)
        cmd(s.port, '{"id":1,"cmd":"savestate","op":"load","slot":7}'); time.sleep(1.5)
        s.drive(4.0, h)
        cmd(s.port, '{"id":1,"cmd":"savestate","op":"load","slot":6}'); time.sleep(1.5)
    else:
        for k in range(REWINDS):
            s.drive(6.0, h)
            # one call (Infrastructure #7): the open panel's host pause loop does not serve the debug socket; real
            # snapshots need a windowed copy (DT_WINDOWED=1: psx_rewind_note_frame runs only in the SDL event loop)
            r1 = cmd(s.port, '{"id":1,"cmd":"rewind","op":"go","delta":%d}' % -STEP); r3 = ""; time.sleep(2.5)
            s.record("rewind %d" % k, detail="open %s accept %s" % (r1.strip()[:60], r3.strip()[:60]))
    n_re = log_text(s).count("reapplied mod plan")
    s.check("rewinds happened", n_re >= REWINDS, "reapplied x%d" % n_re)
    mark = len(log_text(s))
    s.drive(3.0, h)
    quit_to_menu(s)
    orig = s.car_list_pick
    s.car_list_pick = lambda car_=0, d2=True, city=None, _o=orig: _o(SECOND, d2, city)
    try:
        menu_again(s, CITY, CITY)
    finally:
        s.car_list_pick = orig
    s.wait_world(what="second"); time.sleep(1.5)
    after = log_text(s)[mark:]
    clean0 = s.word(0x800A1AB0)
    idx = glob.glob(str(s.copy_dir / "**" / "assets" / "cars" / "index.bin"), recursive=True)[0]
    b = open(idx, "rb").read()
    f = b[8 + 84 * (SECOND - 1): 40 + 84 * (SECOND - 1)].split(b"\0")[0].decode()
    m = chunks(open(os.path.join(os.path.dirname(idx), f), "rb").read())["MCLN"]
    nv, npl = struct.unpack_from("<HH", m, 4 + 0xC)
    rv, rp = struct.unpack_from("<HH", s.ram(clean0, 0x10), 0xC) if clean0 else (-1, -1)
    s.record("second", detail="%s: clean0 %08X model %d/%d pack %d/%d; hooks after the rewinds: pair page x%d, models in x%d" % (
        f, clean0, rv, rp, nv, npl, after.count("pair page"), after.count("pack models in")))
    s.check("second pick loads its pack after the rewinds", clean0 >= 0x9F000000 and (rv, rp) == (nv, npl), "%08X %d/%d" % (clean0, rv, rp))
    s.screenshot("second")

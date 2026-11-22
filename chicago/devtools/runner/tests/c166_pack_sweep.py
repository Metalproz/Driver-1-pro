"""C166 / C157 b: every car-list row loads exactly its own pack. CITY (default chicago), CARS = list entries ("1-40", "3,18,
34"; entry 0 = the city's own car, entry N = index row N - 1), REWIND=1: a savestate save + load before each next pick (the
user's 'd2 cities 12' case: after a rewind the H-tex / H-model hooks stopped -> the Buick). Per pick: quit to the menu, Take a
Ride CITY, pick the row; checks resident 0's clean model in pack memory with the pack's MCLN vertex / polygon counts, the
low / damage models, COS row 0 = the pack's COSR wheel rows, the pair pages' prims drawn; one shot per row (sheet: sweep.png)."""
import glob, os, struct, sys, time

CITY = os.environ.get("CITY", "chicago")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
TOOLS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "..", "..", "psxrecomp", "tools")


def cars_arg(n):
    spec = os.environ.get("CARS", "1-%d" % n)
    out = []
    for part in spec.split(","):
        if "-" in part:
            a, b = part.split("-"); out += list(range(int(a), int(b) + 1))
        elif part.strip():
            out.append(int(part))
    return [c for c in out if 0 <= c <= n]


def chunks(pk):
    n = struct.unpack_from("<I", pk, 8)[0]; p = 12; out = {}
    for _ in range(n):
        tag, sz = pk[p:p + 4].decode("latin-1"), struct.unpack_from("<I", pk, p + 4)[0]
        out[tag] = pk[p + 8: p + 8 + sz]; p += 8 + ((sz + 3) & ~3)
    return out


def _log(s):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    return open(logs[-1], errors="replace").read() if logs else ""


def log_len(s):
    return len(_log(s))


def log_tail(s, mark):
    return _log(s)[mark:]


def raw(port, line):
    import socket
    c = socket.create_connection(("127.0.0.1", port), timeout=40)
    c.sendall(line.encode() + b"\n"); buf = b""
    while not buf.endswith(b"\n"):
        d = c.recv(1 << 20)
        if not d: break
        buf += d
    return buf.decode()


def run(s):
    sys.path.insert(0, os.path.abspath(TOOLS))
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import psx_gpu_frame as g
    from city_switch import quit_to_menu, menu_again
    idx = glob.glob(str(s.copy_dir / "**" / "assets" / "cars" / "index.bin"), recursive=True)
    if not idx:
        s.check("car index packaged", False, "no assets/cars/index.bin"); return
    b = open(idx[0], "rb").read(); n = struct.unpack_from("<I", b, 4)[0]
    rows = [(b[8 + 84 * i: 40 + 84 * i].split(b"\0")[0].decode(), b[40 + 84 * i: 88 + 84 * i].split(b"\0")[0].decode("latin-1"))
            for i in range(n)]
    cdir = os.path.dirname(idx[0])
    want = cars_arg(n)
    first = True
    shots, bad = [], []
    import subprocess
    def user_game():                                  # CLAUDE.md: stop when the user starts a game outside devtest
        r = subprocess.run(["powershell", "-NoProfile", "-Command", "(Get-CimInstance Win32_Process -Filter \"Name='Driver_Recompiled.exe'\" | Where-Object { $_.ExecutablePath -notlike '*devtest*' } | Measure-Object).Count"], capture_output=True, text=True)
        return r.stdout.strip() not in ("", "0")
    for car in want:
        if user_game():
            s.record("stopped", ok=False, detail="a user game started: sweep stopped before row %d" % car); break
        if first:
            s.menu("take_a_ride/%s/car=%d" % (CITY, car)); first = False
        else:
            if os.environ.get("REWIND") == "1":
                raw(s.port, '{"id":1,"cmd":"savestate","op":"save","slot":6}'); time.sleep(0.5)
                s.drive(1.0); raw(s.port, '{"id":2,"cmd":"savestate","op":"load","slot":6}'); time.sleep(1.0)
            for attempt in range(2):                     # a missed menu press (runner timing) is retried once
                mark = log_len(s)
                quit_to_menu(s)
                orig = s.car_list_pick
                s.car_list_pick = lambda car_=0, d2=True, city=None, _c=car, _o=orig: _o(_c, d2, city)
                try:
                    menu_again(s, CITY, CITY)
                finally:
                    s.car_list_pick = orig
                if "C157 car %d '" % (car - 1) in log_tail(s, mark):
                    break
                s.record("pick missed %d" % car, ok=True, detail="no 'C157 car %d' line; retry" % (car - 1))
        s.wait_world(what="row %d" % car); time.sleep(1.5)
        clean0 = s.word(0x800A1AB0)
        cos0 = s.ram(0x800A0E20, 100)
        if car == 0:
            ok = clean0 < 0x9F000000
            s.record("row 0", ok=ok, detail="own car clean0 %08X" % clean0)
            if not ok: bad.append(0)
        else:
            f, name = rows[car - 1]
            ch = chunks(open(os.path.join(cdir, f), "rb").read())
            m = ch.get("MCLN", b"")
            nv = struct.unpack_from("<H", m, 4 + 0xC)[0] if len(m) > 0x20 else -1
            npl = struct.unpack_from("<H", m, 4 + 0xE)[0] if len(m) > 0x20 else -1
            rv = struct.unpack_from("<H", s.ram(clean0, 0x10), 0xC)[0] if clean0 else -2
            rp = struct.unpack_from("<H", s.ram(clean0, 0x10), 0xE)[0] if clean0 else -2
            cosr = ch.get("COSR", b"")
            wheels_ok = len(cosr) == 100 and cosr[0x40:0x60] == cos0[0x40:0x60]
            if not wheels_ok and len(cosr) == 100:
                s.record("cos diff %d" % car, detail="pack %s ram %s" % (struct.unpack_from("<16h", cosr, 0x40), struct.unpack_from("<16h", cos0, 0x40)))
            conn = g.DebugConn(port=s.port)
            pa = s.word(0x800974B4)
            tps = {s.word(0x80086F30 + 2 * pg) & 0x1F for pg in (pa, pa + 1)}
            best = 0
            for _ in range(3):
                dump = g.capture(conn, label="c166")
                best = max(best, sum(1 for p in dump["prims"] if p.get("textured") and
                                     ((p.get("tpage") if p.get("tpage") is not None else -1) & 0x1F) in tps))
                if best >= 40: break
                time.sleep(0.4)
            ok = clean0 >= 0x9F000000 and (rv, rp) == (nv, npl) and wheels_ok and best >= 20
            s.record("row %d" % car, ok=ok, detail="%s (%s): clean0 %08X model %d/%d pack %d/%d, COS wheels %s, pair prims %d" % (
                name, f, clean0, rv, rp, nv, npl, "ok" if wheels_ok else "DIFF", best))
            if not ok: bad.append(car)
        shots.append(s.screenshot("row%02d" % car))
    s.check("every row loads its own pack", not bad, "bad rows %s" % bad)
    try:
        from PIL import Image, ImageDraw
        ims = [Image.open(p) for p in shots if p and os.path.exists(str(p))]
        if ims:
            w, h, cols = 320, 240, 8
            sheet = Image.new("RGB", (w * cols, h * ((len(ims) + cols - 1) // cols)))
            for k, (im, car) in enumerate(zip(ims, want)):
                t = im.resize((w, h)); ImageDraw.Draw(t).text((4, 4), "%d %s" % (car, rows[car - 1][1] if car else "own"), fill=(255, 255, 0))
                sheet.paste(t, ((k % cols) * w, (k // cols) * h))
            out = s.dir / "sweep.png"; sheet.save(out); s.record("sheet", detail=str(out))
    except Exception as e:
        s.record("sheet", ok=False, detail=repr(e))

"""C166 rewind / state restore cost (Infrastructure #6 01.11.): Take a Ride CITY (default miami; UNDERCOVER=1: Undercover new
game instead), standing; EMU % (vblanks per wall second, unpaced copy = headroom) and interpreted instructions per second
(dirty_ram_stats) over WIN s before and after a savestate save + load (the rewind path: 'reapplied mod plan'). Before the
C166 runtime fix every patched page stayed dirty after a restore (game text interpreted, entry hooks skipped)."""
import os, socket, time

CITY = os.environ.get("CITY", "miami")
WIN = float(os.environ.get("WIN", "6"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def raw(port, line):
    c = socket.create_connection(("127.0.0.1", port), timeout=40)
    c.sendall(line.encode() + b"\n"); buf = b""
    while not buf.endswith(b"\n"):
        d = c.recv(1 << 20)
        if not d: break
        buf += d
    return buf.decode()


def window(s):
    d0 = s.d.cmd("dirty_ram_stats"); v0, t0 = s.word(0x80095250), time.time()
    time.sleep(WIN)
    d1 = s.d.cmd("dirty_ram_stats"); v1, t1 = s.word(0x80095250), time.time()
    key = next((k for k in ("insns_run", "dirty_ram_insns_run", "insns") if k in d1), None)
    ins = (d1[key] - d0[key]) / (t1 - t0) if key else -1
    return round(((v1 - v0) & 0xFFFFFFFF) / (t1 - t0) / 59.94 * 100), int(ins), key


def run(s):
    if os.environ.get("UNDERCOVER") == "1":
        s.menu("undercover/new_game")
    else:
        s.menu("take_a_ride/" + CITY)
    s.wait_world(what=CITY); time.sleep(2)
    e0, i0, key = window(s)
    if os.environ.get("REAL") == "1":    # real rewinds (windowed copy DT_WINDOWED=1 + RUNNER_REWIND=1; Infrastructure #7)
        for k, dl in enumerate(os.environ.get("DELTAS", "2,2").split(",")):   # the user's d2 cities 12 case: 15,50
            if k: s.drive(float(os.environ.get("GAP", "6")), s.car(0)[3])
            r = raw(s.port, '{"id":1,"cmd":"rewind","op":"go","delta":-%d}' % int(dl)); time.sleep(3.0)
            s.record("real rewind %d" % k, detail=r.strip()[:90])
    else:
        raw(s.port, '{"id":1,"cmd":"savestate","op":"save","slot":6}'); time.sleep(0.5)
        raw(s.port, '{"id":2,"cmd":"savestate","op":"load","slot":6}'); time.sleep(1.5)
    e1, i1, _ = window(s)
    s.record("rewind", detail="EMU %% %d -> %d, interpreted insns/s %d -> %d (%s)" % (e0, e1, i0, i1, key))
    s.check("no interpreter flood after the restore", i1 <= max(2 * i0, i0 + 200000), "%d -> %d" % (i0, i1))
    s.check("alive", s.alive())

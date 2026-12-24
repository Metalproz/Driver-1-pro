"""C616 strictness: rewind (= slot restore) while Driver 2's M15 ferry sails (#384: without CHI_C616 the plugin's statics stay in the
future, the ferry's object ends up in the cell lists twice / in a ring = freeze). Save under way, sail SAIL s, restore, ROUNDS times:
no ring in the cell lists, the ferry is back where it was and sails on, the game lives, the restore was seen by C616 (log)."""
import glob, importlib.util, os, time
from pathlib import Path
import numpy as np
os.environ.update(MISSION="15", EVENT="boat")
T = Path(os.environ["GATES_LIVE"]); sp = importlib.util.spec_from_file_location("u2e2t", T / "u2_events2.py"); E = importlib.util.module_from_spec(sp); sp.loader.exec_module(E); U = E.U
SESSION = dict(day=os.environ["DAY"], night=os.environ["NIGHTLEV"], s4=True, env=dict(E.ENV))
def rings(b):
    rw = lambda a: int.from_bytes(b[a & 0x1FFFFF:(a & 0x1FFFFF) + 4], "little")
    h, l, N = rw(0x800970E0), rw(0x800970D4), rw(0x8009733C); H = np.frombuffer(b[h & 0x1FFFFF:(h & 0x1FFFFF) + 8 * N * N], "<u2"); tot = bad = 0
    for c in range(len(H)):
        k = int(H[c]); v = set()
        while k != 0xFFFF:
            if k in v or len(v) > 5000: bad += 1; break
            v.add(k); k = rw(l + 4 * k) >> 16
        tot += len(v)
    return tot, bad
def op(s, o):
    g = s.d.cmd("savestate_status").get("generation"); s.d.cmd("savestate", op=o, slot=5); t = time.time(); r = {}
    while time.time() - t < 20:
        r = s.d.cmd("savestate_status")
        if r.get("generation") != g and not r.get("pending"): break
        time.sleep(0.05)
    s.check("slot %s" % o, r.get("last_ok") == 1, str(r)[:200])
def log(s):
    l = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime); return open(l[-1], errors="replace").read() if l else ""
def run(s):
    U.start(s); x, z = E.d1(1, 425555, -452); s.pose(x, z, 0.0); base = U.status(s)["base"]; U.poke(s, base + 0xF8, 1); boat = lambda: U.s32(s.word(base + 0xFC))
    s.wait_for(lambda: boat() > 1500, 40, "ferry under way"); op(s, "save"); z0 = boat(); m = len(log(s)); t0 = rings(s.d.ram_all()); s.record("saved", detail="ferry z %d, listed %d, rings %d" % (z0, *t0))
    for k in range(int(os.environ.get("ROUNDS", "3"))):
        time.sleep(float(os.environ.get("SAIL", "6"))); z1 = boat(); op(s, "load"); z2 = boat(); time.sleep(3); z3 = boat(); n, bad = rings(s.d.ram_all())
        s.check("round %d: no ring in the cell lists" % k, bad == 0, "listed %d (saved %d), rings %d" % (n, t0[0], bad))
        s.check("round %d: ferry back and sailing on" % k, z1 > z0 + 1000 and abs(z2 - z0) < 1500 and z3 > z2 + 500, "saved %d, before %d, restored %d, 3 s later %d" % (z0, z1, z2, z3))
        s.check("round %d: alive" % k, s.alive(3.0)); s.screenshot("r%d" % k)
    c = log(s)[m:]; s.check("C616 worked at every restore (log)", c.count("C616 state restore") >= int(os.environ.get("ROUNDS", "3")), "%d lines" % c.count("C616 state restore"))

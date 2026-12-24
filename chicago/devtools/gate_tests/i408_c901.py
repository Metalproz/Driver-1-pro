"""#408 C901 on the probe build: MODE=state (CITY rio | chicago: #392's crash state loaded TRIES times, throttle held 6 s) | chase (Survival Rio, NIGHTMARE
switched on in play, 22 cops, SECS). Reads the car pass' own numbers: cars listed (distances 0x8009784C, sorted) against cars drawn (0x800973B4)."""
import glob, os, re, shutil, struct, sys, time
os.environ.setdefault("I392_LOG", "x"); os.environ.setdefault("V", "exe")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import i392_c901 as M
SESSION = dict(day=os.environ["DAY"], night=os.environ["NIGHTLEV"], s4=True); MODE = os.environ.get("MODE", "chase"); FC = M.FC; CITY = os.environ.get("CITY", "rio")
def log(s):
    l = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime); return open(l[-1], errors="replace").read() if l else ""
BAD = ("C902 PRIM OVER", "C117 OT DMA ended", "FATAL", "unknown command")
def bad(t): return {k: t.count(k) for k in BAD if k in t}
def state(s):
    M.start(s); src = {"rio": "state", "chicago": "state_chi"}[CITY]; cards = s.copy_dir / "cards" / "scph1001"; os.makedirs(cards, exist_ok=True)
    for x in glob.glob(os.environ["GATES_CORPUS"] + "/c901/%s/*slot03*" % src): shutil.copy2(x, cards)
    for i in range(int(os.environ.get("TRIES", "3"))):
        m = len(log(s)); r = s.d.cmd("savestate", op="load", slot=3); time.sleep(0.3); q = s.d.cmd("savestate_status"); s.poke32(M.INV, 1); s.hold("cross"); f0 = s.word(FC); time.sleep(3); s.screenshot("state%d" % i); time.sleep(4); f1 = s.word(FC); t = log(s)[m:]
        s.record("load %d" % i, detail="%s ok %s frames %d..%d cops %d %s" % (str(r)[:80], q.get("last_ok"), f0, f1, M.cops(s), [l[16:170] for l in t.splitlines() if "C902" in l or "C466" in l][:6]))
        s.check("load %d: accepted, runs on, no OVER / C117 / FATAL" % i, q.get("last_ok") == 1 and f1 > f0 + 60 and not bad(t), "%d frames %s" % (f1 - f0, bad(t))); s.release()
def chase(s):
    M.start(s); f0 = s.word(FC); h0 = s.car(0)[3]; t = time.time(); m = len(log(s)); mx = 0; shots = 0; best = 0
    while time.time() - t < float(os.environ.get("SECS", "240")):
        s.drive(1.0, (h0 + ((s.word(FC) - f0) // 90) * 1.9) % 6.2832); s.poke32(M.INV, 1); mx = max(mx, M.cops(s))
        if "FATAL" in log(s)[m:]: break
    f1 = s.word(FC); L = [l[16:200] for l in log(s)[m:].splitlines() if "C902 PRIM" in l]; s.screenshot("chase_end")
    s.record("chase", detail="frames %d, most cops %d, last fill lines %s" % (f1 - f0, mx, L[-2:])); s.check("22 cops around", mx >= 18, str(mx)); s.check("chase: no OVER, no C117, no FATAL, alive", not bad(log(s)[m:]) and s.alive(3.0), str(bad(log(s)[m:])))
def run(s): state(s) if MODE == "state" else chase(s)

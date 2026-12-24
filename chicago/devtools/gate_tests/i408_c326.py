"""#408 C326 with slots and rewind (Las Vegas). MODE=slot_save: throws at a thin wall, slot 9 kept in out/k326; slot_load: a fresh session loads it;
rewind: throws at the wall with real rewinds in between: no throw goes through, the game runs on, one slot load in the same session."""
import glob, math, os, shutil, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import i381_slots as I, c616_rewind_cmd as C
import runner.session as RS
SESSION = I.SESSION; FC = I.FC; M = os.environ["MODE"]; H = os.environ["GATES_TMP"] + "/"; K = H + "k326"; WF = H + "c326_cmd.txt"
os.environ["CHI_C326_TEST"] = WF; W = (-70096, -778533, 2752, 27, 2028, 1)
def throws(s, n):
    open(WF + ".t", "w").write("%d %d %d %d %d %d %d" % (W + (n,))); os.replace(WF + ".t", WF)
def clean():
    """The game reads the command file from the level start on: one left by the run before threw the car about during the pose, and the wall's region never loaded"""
    for f in (WF, WF + ".t"):
        if os.path.exists(f): os.remove(f)
def slot_of(s):
    g = s.word(0x80096A24) // max(1, s.word(0x8009733C)); r = s.word(RS.REGION); return r, 0x800A8024 + 4 * (((r % g) & 1) + 2 * ((r // g) & 1))
def at_wall(s, x, z, h):
    """pose; without the region's data there is no wall at all: then once more from one region away, and no verdict if that does not help"""
    for i in range(3):
        s.pose(x, z, h); r, a = slot_of(s)
        if s.word(a) == r: s.record("setup", detail="region %d loaded, pose %d" % (r, i + 1)); return r, a
        s.pose(x + 95000 * math.sin(h + math.pi), z + 95000 * math.cos(h + math.pi), h)
    s.check("SETUP: the wall's region is loaded (no verdict on the wall)", False, "region %d, slot holds %d" % (r, s.word(a))); raise RS.StepFailed("setup: the wall's region is not loaded")
def tl(s, m=0): return [l for l in I.log(s)[m:].splitlines() if "C326T" in l]
def run(s):
    clean()
    try: go(s)
    finally: clean()
def go(s):
    s.menu("take_a_ride/vegas"); s.wait_world(what="vegas"); I.inv(s); time.sleep(1.5); cards = s.copy_dir / "cards" / "scph1001"; os.makedirs(cards, exist_ok=True); os.makedirs(K, exist_ok=True)
    if M == "slot_load":
        for x in glob.glob(K + "/*slot09.pst"): shutil.copy2(x, cards)
        m = len(I.log(s)); s.d.cmd("savestate", op="load", slot=9); time.sleep(3); q = s.d.cmd("savestate_status"); L = [l[:220] for l in I.log(s)[m:].splitlines() if "C466" in l or "LOADED" in l]
        s.record("load", detail="%s | %s" % (str(q)[:200], " / ".join(L))); s.check("a slot saved after a thin wall loads in a new session", any("LOADED" in l for l in L) and s.alive(3.0), " / ".join(L)[:300]); return
    a = W[2] * math.pi / 2048; ax, az = math.sin(a), math.cos(a); R = at_wall(s, W[0] + ax * 1100, W[1] + az * 1100, math.atan2(-ax, -az)); gone = []
    if M == "slot_save":
        throws(s, 4); s.hold("cross"); t = time.time()
        while len(tl(s)) < 4 and time.time() - t < 60: time.sleep(0.5)
        s.release(); time.sleep(1); s.d.cmd("savestate", op="save", slot=9); time.sleep(3)
        for x in glob.glob(str(s.copy_dir / "cards" / "**" / "*slot09.pst"), recursive=True): shutil.copy2(x, K)
        s.record("throws", detail=" | ".join(l[16:] for l in tl(s))); s.check("kept", bool(glob.glob(K + "/*slot09.pst"))); return
    m = len(I.log(s)); s.hold("cross"); s.d.cmd("savestate", op="save", slot=9); time.sleep(1.5); bad = []; N = int(os.environ.get("NREW", "8"))
    for i in range(N):
        throws(s, 40); time.sleep(3.0 + 0.37 * i); f0 = s.word(FC); r = C.go(s.port, int(os.environ.get("BACK", "4"))); time.sleep(0.6); f1 = s.word(FC); time.sleep(1.2); f2 = s.word(FC)
        s.record("rewind %d" % i, detail="%s frame %d -> %d -> %d" % (str(r)[:80], f0, f1, f2)); bad += [] if f1 < f0 and f2 > f1 else [(f0, f1, f2)]; u = s.word(R[1]); gone += [] if u == R[0] else [(i, u)]
    s.d.cmd("savestate", op="load", slot=9); time.sleep(3); q = s.d.cmd("savestate_status"); s.check("slot in the same session", q.get("last_ok") == 1 and s.alive(3.0), str(q)[:160]); s.release()
    T = tl(s, m); fx = [l for l in I.log(s)[m:].splitlines() if "C326 f" in l]; s.record("throws", detail="%d judged, %d held, %d put back | %s" % (len(T), sum("held" in l for l in T), len(fx), " | ".join(l[16:90] for l in T[:6])))
    s.check("the wall's region stayed loaded after every rewind", not gone, "region %d, (rewind, holds) %s" % (R[0], gone))
    s.check("rewinds went back and the game ran on", not bad, str(bad)); s.check("no throw through the wall", len(T) > 10 and sum("held" in l for l in T) > 5 and not any("THROUGH" in l for l in T), str([l for l in T if "THROUGH" in l])[:300])

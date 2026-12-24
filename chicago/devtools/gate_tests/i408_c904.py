"""#408 C904: slots of several cities, saved at several moments of the frame, loaded across each other in one session.
CITIES=chicago,rio,.. (last may be arena = Survival Rio); NS slots per city; LOADS loads (every ordered pair first, seeded); a stall ends the run with host stacks.
Same-city loads included when SAME=1. EXPECT=stall | ok."""
import glob, os, random, shutil, sys, time, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, r"D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago/devtools/runner/tests"); sys.path.insert(1, os.path.dirname(os.path.abspath(__file__)))
import i381_slots as I
from city_switch import quit_to_menu, menu_again
SESSION = I.SESSION; FC = I.FC; CITY = 0x80096834; VAR = 0x80093620; EXPECT = os.environ.get("EXPECT", "ok")
CIT = os.environ.get("CITIES", "chicago,rio").split(","); GAP = float(os.environ.get('GAP', '0')); AHEAD = os.environ.get('AHEAD') == '1'; NS = int(os.environ.get("NS", "5")); LOADS = int(os.environ.get("LOADS", "12")); rnd = random.Random(int(os.environ.get("SEED", "1")))
def f(s): return glob.glob(str(s.copy_dir / "cards" / "**" / "*slot07.pst"), recursive=True)
def save(s, c, k, S, D):
    for x in f(s): os.remove(x)
    s.d.cmd("savestate", op="save", slot=7); t = time.time(); time.sleep(0.25)
    while not f(s) and time.time() - t < 10: time.sleep(0.1)
    time.sleep(0.3); p = "%s/%s_%d.pst" % (D, c, k); shutil.copy2(f(s)[0], p); s.where = f(s)[0]
    S[(c, k)] = dict(p=p, fc=s.word(FC), city=s.word(CITY) if c != "miami" else 0, var=s.word(VAR), at=s.car(0)[:3])
def stacks(s):
    import hstack, subprocess
    o = [s.p.pid]
    exe = os.environ.get("SYMEXE", ""); p = hstack.P(int(o[0]), exe); b = hstack.busiest(p.pid); L = []
    for _ in range(8): L.append(p.stack(b[0][1])[0]); time.sleep(0.15)
    for l in L: s.record("host stack", detail=" <- ".join(l)[:700])
    v = {}
    for n in ("s_c129_city", "s_assets_city", "s_virtual", "s_c3_seen", "s_c3_fc", "s_c3_mode", "s_c129_off", "NumDriver2Straights", "c129::NumDriver2Straights"):
        if n in p.D: v[n] = p.var(n, 22 if n == "s_c3_mode" else 8).hex()
    s.record("host words", detail=str(v))
    a = [n for n in p.D if n.endswith("::car_data")]
    if a:
        import struct
        r = p.rd(p.D[a[0]] + p.off, 200000); open(str(s.dir if hasattr(s, "dir") else "out") + "/car_data.bin", "wb").write(r); s.record("car_data dumped", detail="%s %d" % (a, len(r)))
def load(s, c, k, S, cur, n):
    q = S[(c, k)]; shutil.copy2(q["p"], s.where); f0 = s.word(FC); m = len(I.log(s)); s.d.cmd("savestate", op="load", slot=7); r = []; t = time.time(); got = None; bad = 0
    try:
        time.sleep(0.4)
        while time.time() - t < 4.5:
            g = s.word(FC); got = got or s.car(0)[:3]; r.append(g); time.sleep(0.5)
    except Exception as e: bad = 1; r.append(repr(e)[:60])
    L = I.log(s)[m:]; pc = [l.split("pc=")[1][:10] for l in L.splitlines() if "resuming pc=" in l][:1]; C = "C904" in L; ref = "slot state refused" in L
    st = bad or len(set(r[2:])) < 2; n0 = "%s f%d -> %s slot %d f%d pc %s" % (cur, f0, c, k, q["fc"], pc)
    if st: s.record("STALL load %d" % n, detail="%s | %s" % (n0, r)); return "stall", pc, q["fc"] > f0
    v = s.word(VAR); ok = got and abs(got[0] - q["at"][0]) + abs(got[2] - q["at"][2]) < 6000 and s.word(CITY) == q["city"] and (q["city"] != 3 or v == q["var"]) and not ref
    drv = sum(s.ram(0x80098950 + 0x50 * i + 1, 1)[0] == 10 for i in range(22)) if q["city"] == 3 else -1
    s.record("load %d" % n, ok=bool(ok), detail="%s | frames %s city %d var %X at %s want %s, %d cars on Driver 2's roads%s" % (n0, r, s.word(CITY), v, got, q["at"], drv, ", C904" if C else "")); return ("ok" if ok else "wrong"), pc, q["fc"] > f0
def run(s):
    D = os.environ["GATES_TMP"] + "/k904_" + time.strftime("%H%M%S"); os.makedirs(D, exist_ok=True); S = {}; prev = None
    for c in CIT:
        if not prev: s.menu("take_a_ride/%s/car=0" % c)
        elif c == "arena":
            quit_to_menu(s); s.press("triangle"); time.sleep(2); s.main_to(4); s.press("cross"); time.sleep(1.5)
            for _ in range(4): s.press("down", gap=0.5)
            s.press("cross"); time.sleep(2); s.wait_city_list(); s.cursor_to(3, "rio"); s.fe_press("cross"); time.sleep(3); s.fe_press("cross"); s.spawn = 1; s._car_pick(0, "rio"); s.wait_for(s.in_level, 120, "in level")
        else: quit_to_menu(s); menu_again(s, prev, c)
        s.wait_world(what=c); I.inv(s); time.sleep(1); h = s.car(0)[3]
        for k in range(NS):
            if os.environ.get('SHOT') and k: s.screenshot('live_%s%d' % (c, k))
            s.drive(0.8 + rnd.random() * 1.7, h); (s.release(), time.sleep(GAP)) if k and GAP else None; save(s, c, k, S, D)
        assert len({S[(c, k)]['fc'] for k in range(NS)}) == NS, 'the level ended while saving (car sank / wrecked)'
        s.release(); s.record("saved " + c, detail=str([(k[1], v["fc"], "%X" % v["var"]) for k, v in S.items() if k[0] == c])); prev = c
    pairs = [(a, b) for a in CIT for b in CIT if a != b or os.environ.get("SAME") == "1"]; cur = CIT[-1]; todo = set(pairs); R = []; use = {c: 0 for c in CIT}
    if os.environ.get("KEPT"):                               # the slot file that stalled on 23.12. 09:28 (Chicago, f230) first
        S[("kept", 0)] = dict(p=os.environ["KEPT"], fc=230, city=3, var=0x56000001, at=(165896, 138, -359978)); r = load(s, "kept", 0, S, cur, -1); R.append((cur, "kept") + r)
        if r[0] == "stall": stacks(s); LO = 0
        else: LO = LOADS; R.pop(); cur = "chicago" if r[0] == "ok" else cur
    else: LO = LOADS
    for n in range(LO):
        o = [b for a, b in todo if a == cur] or [b for a, b in pairs if a == cur]; b = rnd.choice(sorted(o)); todo.discard((cur, b)); k = use[b] % NS; use[b] += 1
        if AHEAD: q = [j for j in range(NS) if S[(b, j)]['fc'] > s.word(FC) + 20]; k = q[0] if q else 0
        r = load(s, b, k, S, cur, n); R.append((cur, b) + r); cur = b if r[0] != "stall" else cur
        if r[0] == "stall": s.release() if 0 else None; stacks(s); break
        if n % 6 == 5:
            a = s.car(0)[:3]; s.drive(3); s.release(); z = s.car(0)[:3]; s.record("drives", ok=abs(a[0] - z[0]) + abs(a[2] - z[2]) > 500, detail="%s: %s -> %s" % (cur, a, z)); 
        if os.environ.get('SHOT') and b in os.environ['SHOT'].split(','): s.screenshot('s%02d_%s%d' % (n, b, k))
        if n % 10 == 9: s.screenshot("n%02d_%s" % (n, cur))
    st = [x for x in R if x[2] == "stall"]; wr = [x for x in R if x[2] == "wrong"]; pcs = sorted({str(x[3]) for x in R})
    s.record("summary", detail="%d loads, %d ordered pairs of %d, %d with the slot's counter ahead, %d different frame moments, stalls %s, wrong %s" % (len(R), len({(x[0], x[1]) for x in R}), len(pairs), sum(bool(x[4]) for x in R), len(pcs), st, wr))
    if EXPECT == "stall": s.check("OFF: a load stops the game", bool(st), str(st))
    else: s.check("no stall", not st, str(st)); s.check("every load = the slot's city, place and variant", not wr and len(R) >= LOADS, str(wr)[:300])

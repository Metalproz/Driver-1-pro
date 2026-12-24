"""gates C904: i408_c904's save / load / judge in one process. Phases: PAIRS loads (every ordered city pair first), then SAMEL loads inside SAMEC,
then AHEADL loads between AHEADC's two cities with the slot's frame counter ahead of the running game (the case that stops without CHI_C904).
GAP secs between the slots of the cities in GAPC (turbo). Differences to i408_c904: the way from city to city runs in turbo and is read back, the
arena is reached from page 2 whatever was played before (i408_c904 after Los Angeles was in New York instead, variant word 5)."""
import os, time
import gate_menu, i408_c904 as M
SESSION = M.SESSION; E = os.environ; L = lambda k, d="": [c for c in E.get(k, d).split(",") if c]
def run(s):
    D = E["GATES_TMP"] + "/k904_%s_%d" % (time.strftime("%H%M%S"), os.getpid()); os.makedirs(D, exist_ok=True); S = {}; prev = None; NS = M.NS; rnd = M.rnd; CIT = L("CITIES"); GC = L("GAPC"); GAP = float(E.get("GAP", "7"))
    for c in CIT:
        if prev: gate_menu.switch(s, prev, c)
        else: s.menu("take_a_ride/%s/car=0" % c)
        s.wait_world(what=c); M.I.inv(s); time.sleep(1); h = s.car(0)[3]
        for k in range(NS):
            s.drive(0.8 + rnd.random() * 1.7, h)
            if k and c in GC:
                s.release()
                with s.fast(): time.sleep(GAP)
            M.save(s, c, k, S, D)
        s.release(); fc = [S[(c, k)]["fc"] for k in range(NS)]; s.record("saved " + c, detail="%s var %X" % (fc, S[(c, 0)]["var"]))
        if len(set(fc)) != NS: raise RuntimeError("test: the level ended while saving in %s" % c)
        prev = c
    st = {"cur": CIT[-1], "n": 0}; use = {c: 0 for c in CIT}; allr = []
    def one(b, k):
        a = st["cur"]; r = M.load(s, b, k, S, a, st["n"]); st["n"] += 1; allr.append((a, b, k) + r)
        if r[0] == "stall":
            try: M.stacks(s)
            except Exception as x: s.record("host stack", detail=repr(x)[:200])
            return False
        st["cur"] = b
        if st["n"] % 6 == 0:
            p = s.car(0)[:3]; s.drive(3); s.release(); q = s.car(0)[:3]; s.record("drives", detail="%s: %s -> %s" % (b, p, q))
        return True
    def judge(tag, R, want):
        x = [r for r in R if r[3] == "stall"]; w = [r for r in R if r[3] == "wrong"]
        s.record("summary " + tag, detail="%d loads, %d ordered pairs, %d with the counter ahead, %d frame moments" % (len(R), len({r[:2] for r in R}), sum(bool(r[5]) for r in R), len({str(r[4]) for r in R})))
        s.check(tag + ": no load stops the game", not x, str(x)); s.check(tag + ": every load = the slot's city, place and variant", not w and len(R) >= want, "%d of %d, wrong %s" % (len(R), want, str(w)[:300]))
        return not x
    go = True
    n = int(E.get("PAIRS", "0"))
    if n:
        pairs = [(a, b) for a in CIT for b in CIT if a != b]; todo = set(pairs); m = len(allr)
        for _ in range(n):
            o = [b for a, b in todo if a == st["cur"]] or [b for a, b in pairs if a == st["cur"]]; b = rnd.choice(sorted(o)); todo.discard((st["cur"], b)); k = use[b] % NS; use[b] += 1
            if not one(b, k): go = False; break
        judge("pairs", allr[m:], n)
        if go: s.check("pairs: all %d" % len(pairs), not todo, str(sorted(todo))[:200])
    AC = L("AHEADC"); n = int(E.get("AHEADL", "0"))
    if go and n:
        m = len(allr)
        if st["cur"] not in AC: go = one(AC[0], 0)
        for _ in range(n if go else 0):
            b = AC[1] if st["cur"] == AC[0] else AC[0]; f = s.word(M.FC); q = [j for j in range(NS) if S[(b, j)]["fc"] > f + 20]
            if not one(b, q[0] if q else 0): go = False; break
        judge("counter ahead", allr[m:], n)
    c = E.get("SAMEC"); n = int(E.get("SAMEL", "0"))
    if go and c and n:
        m = len(allr); go = st["cur"] == c or one(c, 0)
        for k in range(n if go else 0):
            if not one(c, k % NS): go = False; break
        judge("same city", allr[m:], n)
    if go: s.screenshot("end"); s.check("alive", s.alive(3.0))

"""#408 C907: slots across processes. MODE=save: one city, slots early / long / foot / chase / after kept in out/c907/<CORP>/; MODE=load: a NEW process
enters the city and loads them (ORDER). EXPECT=ok: every slot loads, stands at its place, runs on and drives; EXPECT=any: report only.
WARM=secs: the loading session plays first. CITY = miami frisco la ny chicago havana vegas rio."""
import glob, json, math, os, shutil, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import i381_slots as I
SESSION = I.SESSION; FC = I.FC; M = os.environ["MODE"]; C = os.environ.get("CITY", "vegas"); K = os.environ.get("SLOTC", C); D = os.environ["GATES_CORPUS"] + "/" + os.environ.get("CORP", "p83") + "/"
os.environ["CHI_MODMEM_LOG"] = "1"; D2 = ("chicago", "havana", "vegas", "rio"); FEL = 0x80097708
def slotf(s): return glob.glob(str(s.copy_dir / "cards" / "**" / "*slot07.pst"), recursive=True)
def blocks(s): return [l.split("alloc ")[1].split(" (")[0] for l in I.log(s).splitlines() if "mod memory: alloc" in l]
def save(s, k):
    for x in slotf(s): os.remove(x)
    s.d.cmd("savestate", op="save", slot=7); t = time.time()
    while not slotf(s) and time.time() - t < 10: time.sleep(0.1)
    time.sleep(0.6); os.makedirs(D, exist_ok=True); shutil.copy2(slotf(s)[0], D + "%s_%s.pst" % (C, k)); b = blocks(s)
    json.dump(dict(fc=s.word(FC), city=s.word(0x80096834), var=s.word(0x80093620), at=s.car(0)[:3], nb=len(b)), open(D + "%s_%s.json" % (C, k), "w"))
    s.record("saved " + k, detail="f%d at %s, %d blocks, last %s" % (s.word(FC), s.car(0)[:3], len(b), b[-4:]))
def play(s, secs, h, fel=0):
    t = time.time(); k = 0
    while time.time() - t < secs:
        if fel and not k: s.poke32(0x800933C8, 1)
        s.drive(min(4.0, max(0.5, t + secs - time.time())), h + (math.pi if k & 1 else 0), on_tick=(lambda q: q.d.cmd("write_ram", addr="0x%08X" % FEL, hex="00100000") and False) if 0 else None); k += 1
    s.release()
def tst(n):
    import importlib.util
    q = importlib.util.spec_from_file_location(n, "D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago/devtools/runner/tests/" + n + ".py"); m = importlib.util.module_from_spec(q); q.loader.exec_module(m); return m
def pmap(s):
    M = tst("c565_pan").M; M.open_map(s); time.sleep(2.0); s.screenshot("map"); s.vpress("triangle", 0.25, 1.5)
    for _ in range(14):
        if s.word(M.FLAG): s.vpress("triangle", 0.25, 1.0); continue
        if s.word(s.PAUSE_CURSOR) == 0: break
        s.vpress("up", 0.25, 0.5)
    s.screenshot("map_left"); s.vpress("cross", 0.25, 1.0); s.record("map left", detail="flag %d row %d" % (s.word(M.FLAG), s.word(s.PAUSE_CURSOR)))
    f = s.word(FC); time.sleep(0.6); s.record("map visited, game runs", ok=s.word(FC) != f, detail=str(blocks(s)[-4:]))
def city(s):
    p = os.environ.get("PRE")
    if os.environ.get("MENU"): B = tst("c252_cheats"); B.enter(s, first=True); B.to_page(s, 2); B.leave(s); s.record("cheats menu visited", detail=str(blocks(s)[-6:]))
    if p:
        from city_switch import quit_to_menu, menu_again
        s.menu("take_a_ride/" + p + "/car=0"); s.wait_world(what=p); time.sleep(3); quit_to_menu(s); menu_again(s, p, C)
    else: s.menu("take_a_ride/" + C + "/car=0")
JOIN = (0x80023244, 0x08008C9E)
def onfoot(s): return s.word(JOIN[0]) == JOIN[1]
def police(s):
    r = s.ram(0x80098950, 0x50 * 24); return sum(1 for i in range(24) if r[i * 0x50 + 5]), sum(1 for i in range(24) if r[i * 0x50 + 5] and r[i * 0x50 + 1] == 4)
def getout(s):
    s.poke32(0x800933C8, 0); s.poke32(FEL, 0); G = tst("c204_getin")
    for _ in range(4):
        G.stop(s); G.tap(s, "up", "triangle", n=3, after=40)
        if onfoot(s): return True
    return False
def feats(s):
    for b in ("select", "r1", "l1", "select", "select"): s.press(b, hold=0.3, gap=0.4)
    s.press("start", gap=1.5); s.press("start", gap=1.0)
def run(s):
    city(s); s.wait_world(what=C); I.inv(s); h = s.car(0)[3]; time.sleep(float(os.environ.get("SETTLE", "1.5")))
    n0 = len(blocks(s)); s.record("blocks at the city's start", detail=str(n0))
    if M == "save":
        save(s, "early"); play(s, float(os.environ.get("LONG", "50")), h); feats(s); play(s, 8, h); save(s, "long")
        g = getout(s); s.record("on foot", ok=g, detail=str(s.word(JOIN[0]) == JOIN[1])); s.screenshot("foot"); save(s, "foot")
        for _ in range(4):
            if onfoot(s): s.press("triangle", hold=0.2, gap=3.0); (s.hold("up"), time.sleep(0.25), s.release()) if onfoot(s) else None
        s.record("in the car again", detail=str(not onfoot(s)))
        play(s, 40, h, 1); s.record("police (cars, chasing)", detail=str(police(s))); save(s, "chase")
        if os.environ.get("MAP"): pmap(s); save(s, "map")
        s.check("saved", len(glob.glob(D + C + "_*.pst")) >= 4, str(len(blocks(s)))); return
    if os.environ.get("WARM"): play(s, float(os.environ["WARM"]), h); feats(s)
    if os.environ.get("MAPL"): pmap(s)
    os.makedirs(s.copy_dir / "cards" / "scph1001", exist_ok=True); bad = []; R = []
    for k in os.environ.get("ORDER", "early,long,chase,foot,map").split(","):
        if not os.path.exists(D + "%s_%s.json" % (K, k)): continue
        q = json.load(open(D + "%s_%s.json" % (K, k)))
        if not slotf(s):
            s.d.cmd("savestate", op="save", slot=7); time.sleep(1.5)
        w = slotf(s)[0]; shutil.copy2(D + "%s_%s.pst" % (K, k), w); m = len(I.log(s)); f0 = s.word(FC); s.d.cmd("savestate", op="load", slot=7); time.sleep(1.0); got = s.car(0)[:3]; fr = []
        for _ in range(6): fr.append(s.word(FC)); time.sleep(0.6)
        L = I.log(s)[m:]; ref = [l[:150] for l in L.splitlines() if "slot state refused" in l][:1]; why = [l[:200] for l in L.splitlines() if "C907" in l or "C466 " in l and ("differs" in l or "state has" in l) ][-3:]
        near = abs(got[0] - q["at"][0]) + abs(got[2] - q["at"][2]) < 5000; runs = len(set(fr)) > 3 or k == "map"; ok = not ref and near and runs and s.word(0x80096834) == q["city"]
        R.append((k, "refused" if ref else "ok" if ok else "WRONG")); bad += [] if ok else [k]
        s.record("load " + k, ok=ok or bool(ref), detail="%s f%d -> slot f%d %s, off %d | %s" % (R[-1][1], f0, q["fc"], "runs" if runs else fr, abs(got[0] - q["at"][0]) + abs(got[2] - q["at"][2]), " / ".join(w.split("driver.chicago: ")[-1] for w in why)))
        if ok:
            if k == "foot":
                g = onfoot(s); s.screenshot("l_onfoot"); s.press("triangle", hold=0.2, gap=3.0); s.press("triangle", hold=0.2, gap=3.0) if onfoot(s) else None
                s.record("on foot after the load", ok=g, detail="%s, then in a car again %s" % (g, not onfoot(s)))
            if k == "chase": s.record("police (cars, chasing)", detail=str(police(s)))
            if k == "map":
                f = s.word(FC); s.vpress("up", 0.25, 0.5) if s.word(s.PAUSE_CURSOR) else None; s.vpress("cross", 0.25, 1.0); s.record("map slot runs on", ok=s.word(FC) != f, detail=str(s.word(FC) - f))
            I.inv(s); a = s.car(0)[:3]; s.drive(3); s.release(); z = s.car(0)[:3]; s.record("plays on " + k, detail="%s -> %s" % (a, z)); s.screenshot("l_" + k)
    s.record("summary", detail="%s %s" % (C, R))
    if os.environ.get("EXPECT", "ok") == "ok":
        s.check("every slot loads and plays on", not bad and s.alive(3.0), str(R)); feats(s); play(s, 20, h, 1); s.check("still runs after 20 s of chase", s.alive(3.0))
    else: s.check("the game runs on", s.alive(3.0), str(R))

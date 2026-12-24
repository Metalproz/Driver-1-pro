"""#381: player slot saves: new, over an existing slot, target held open / read-only / .tmp name blocked. CITY."""
import glob, hashlib, os, stat, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import i381_slots as I
from c884_fall import pshot
SESSION = I.SESSION; CITY = I.CITY
def md(p): return hashlib.md5(open(p, "rb").read()).hexdigest()[:10]
def op(s, o, n=3, shot=None):
    g = s.d.cmd("savestate_status").get("generation"); s.d.cmd("savestate", op=o, slot=n); t = time.time()
    while time.time() - t < 20:
        r = s.d.cmd("savestate_status")
        if r.get("generation") != g and not r.get("pending"): break
        time.sleep(0.05)
    if shot: pshot(s, str(s.dir / (shot + ".png")))
    return r.get("last_ok"), r
def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/car=0" if CITY in I.D2 else "")); s.wait_world(what=CITY); I.inv(s); s.release(); time.sleep(1.5)
    f = lambda: glob.glob(str(s.copy_dir / "cards" / "**" / "*slot03*"), recursive=True)
    for x in f(): os.chmod(x, stat.S_IWRITE); os.remove(x)
    near = lambda a, b: abs(a[0] - b[0]) + abs(a[2] - b[2]) < 2500
    ok, r = op(s, "save", shot="s1_saved"); p = [x for x in f() if x.endswith(".pst")]; s.check("new slot saved", ok == 1 and len(p) == 1, "%s %s" % (r, [os.path.basename(x) for x in f()])); p = p[0]; m1 = md(p); a = s.car(0)[:3]
    s.drive(5); s.release(); time.sleep(4.0); b = s.car(0)[:3]; ok, r = op(s, "save"); m2 = md(p); s.check("saved over the existing slot", ok == 1 and m2 != m1 and not near(a, b), "%s -> %s, car %s -> %s" % (m1, m2, a, b))
    def tryload(tag):
        s.drive(4); s.release(); time.sleep(1.0); c = s.car(0)[:3]; ok, r = op(s, "load"); time.sleep(1.5); d = s.car(0)[:3]
        s.check("%s: the slot loads the second save" % tag, ok == 1 and near(d, b) and not near(c, b) and s.alive(2.0), "moved to %s, loaded %s, saved %s" % (c, d, b))
    tryload("over")
    def blocked(tag):
        ok, r = op(s, "save", shot="s_" + tag); fl = [os.path.basename(x) for x in f() if os.path.isfile(x)]
        s.check("%s: save reported as failed, old slot intact, no .tmp" % tag, ok == 0 and md(p) == m2 and not any(".tmp" in x for x in fl), "ok %s md5 %s %s" % (ok, md(p), fl))
    h = open(p, "rb"); blocked("held"); h.close(); tryload("held")
    os.chmod(p, stat.S_IREAD); blocked("readonly"); os.chmod(p, stat.S_IWRITE)
    os.mkdir(p[:-4] + ".tmp"); blocked("tmpblocked"); os.rmdir(p[:-4] + ".tmp"); tryload("after all")
    s.drive(2); s.release(); time.sleep(1.0); ok, r = op(s, "save"); s.check("free again: saves", ok == 1 and md(p) != m2, "%s" % r); s.check("alive", s.alive(3.0))

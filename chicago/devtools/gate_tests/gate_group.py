"""gates: several tests that start in the same place, in ONE game process. GROUP = [[label, test, {env}], ...]. The first s.menu() is real and its start is
kept (slot 10); every later s.menu() to the same place loads that start instead. Each test's checks carry its label; one that breaks ends the group."""
import importlib.util, json, os, time
G = json.loads(os.environ["GROUP"]); HERE = os.path.dirname(os.path.abspath(__file__)); LIVE = os.environ["GATES_LIVE"]
SESSION = dict(day=os.environ["DAY"], night=os.environ["NIGHTLEV"], s4=True)
norm = lambda p: p.replace("/car=0", "")
def slot(s, op):
    g = s.d.cmd("savestate_status").get("generation"); s.d.cmd("savestate", op=op, slot=10); t = time.time()
    while time.time() - t < 20:
        r = s.d.cmd("savestate_status")
        if r.get("generation") != g and not r.get("pending"): break
        time.sleep(0.05)
    return r.get("last_ok") == 1
def run(s):
    menu, check, world, at = s.menu, s.check, s.wait_world, {}
    def m2(path):
        if not at:
            menu(path); world(what="start"); at["p"] = norm(path); ok = slot(s, "save"); s.record("group start kept", ok=ok)
            if not ok: raise RuntimeError("the group's start could not be saved")
            return
        if norm(path) != at["p"]: raise RuntimeError("group: %s is not %s" % (path, at["p"]))
        s.release(); ok = slot(s, "load"); time.sleep(1.0); s.record("group start loaded", ok=ok)
        if not ok: raise RuntimeError("the group's start was refused")
    s.menu = m2
    for lab, test, env in G:
        old = {k: os.environ.get(k) for k in env}; os.environ.update(env); s.check = lambda n, c, d="", lab=lab: check(lab + ": " + n, c, d); s.record("=== " + lab, detail=test)
        try:
            p = os.path.join(HERE, test + ".py"); p = p if os.path.exists(p) else os.path.join(LIVE, test + ".py")
            sp = importlib.util.spec_from_file_location("gate_" + lab, p); m = importlib.util.module_from_spec(sp); sp.loader.exec_module(m); m.run(s)
        except Exception as x: s.check("ran to its end", False, "%s: %s" % (type(x).__name__, str(x)[:200])); break
        finally:
            for k, v in old.items(): os.environ.pop(k, None) if v is None else os.environ.__setitem__(k, v)
        s._held_normal = False
    s.check = check; s.menu = menu
    s.check("all %d tests of the group ran" % len(G), lab == G[-1][0], lab)

"""gates C880 (#408 lock_toml): start with mods/state.toml held open by another program: the game starts with defaults, Driver 1 Pro on, the file stays as
it is. No runner test: called by gates.py with COPY PORT DAY."""
import ctypes, glob, hashlib, os, sys, time
sys.path.insert(0, os.environ["GATES_DEVTOOLS"]); import dt; from runner import session
C, P, DAY = sys.argv[1], int(sys.argv[2]), sys.argv[3]; os.environ["DT_NO_FAST"] = "1"; os.environ["CHI_TEST_BUILD"] = dt.BUILD = os.environ["BUILD"]; D = str(dt.prepare(C, None, str(dt.CHI / "work" / DAY))).replace("\\", "/"); F = D + "/mods/state.toml"
open(F, "w", encoding="utf-8").write(session.BASE_STATE); md = lambda: hashlib.md5(open(F, "rb").read()).hexdigest(); a = md(); brk = os.path.exists(F + ".broken"); t0 = time.time()
k = ctypes.windll.kernel32; k.CreateFileW.restype = ctypes.c_void_p; h = k.CreateFileW(F, 0x80000000, 0, None, 3, 0, None); assert h not in (None, ctypes.c_void_p(-1).value)
try: open(F).read(); held = False
except OSError: held = True
p, d = dt.launch(C, P); f = g = 0
try:
    d.cmd("turbo", enabled=1)
    while f < 2300 and time.time() - t0 < 120: time.sleep(0.5); f = d.cmd("frame")["frame"]
    d.cmd("turbo", enabled=0); time.sleep(3); g = d.cmd("frame")["frame"]; d.shot(os.environ["GATES_TMP"] + "/lock.png"); alive = p.poll() is None
finally: p.kill(); p.wait(); k.CloseHandle(ctypes.c_void_p(h))
t = open(D + "/run.log", errors="replace").read()
for l in glob.glob(D + "/dev/logs/*.log"):
    if os.path.getmtime(l) > t0: t += open(l, errors="replace").read()
n = t.count("driver.chicago:"); R = [("the file was held", held), ("the game starts and runs", alive and f >= 2300 and g > f), ("file unchanged", md() == a and (brk or not os.path.exists(F + ".broken"))), ("Driver 1 Pro is on", n > 0), ("the log names C880", "C880" in t)]
print("frames %d %d, driver.chicago lines %d, %.0f s" % (f, g, n, time.time() - t0)); [print("%s check:%s" % ("ok  " if v else "FAIL", q)) for q, v in R]; print("PASS" if all(v for _, v in R) else "FAIL", "checks %d/%d" % (sum(v for _, v in R), len(R)))

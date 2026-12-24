"""#371 C884 r2: RETURN TO FAULTS fall, sky frame series. Take a Ride CITY (TOD), INVINCIBILITY + IMMUNITY, drive a few seconds,
L1 with the cheat on (CHI_C876=1 + CHI_C876_FORCE=1), throttle held, NP present shots (the composed window frame) through the fall
and the first seconds on the lower ground, then NN native shots back to back. shots.txt / cams.txt as c884_burst3 (+ car y).
Offline: c884/flash.py, c884/fallsheet.py."""
import os, time, math
CITY = os.environ.get("CITY", "chicago"); TOD = os.environ.get("TOD", "night")
NP = int(os.environ.get("NP", "120")); NN = int(os.environ.get("NN", "60")); PRE = float(os.environ.get("PRE", "4")); NF = int(os.environ.get("NF", "150"))
D2 = CITY in ("chicago", "havana", "vegas", "rio")
SESSION = dict(day=os.environ.get("DAY", "var_p77_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_p77_chi_night.lev"), s4=True)


def pshot(s, path):
    q0 = s.d.cmd("present_shot_seq").get("seq", 0)
    s.d.cmd("present_shot", path=path)
    t = time.time()
    while s.d.cmd("present_shot_seq").get("seq", 0) == q0 and time.time() - t < 3:
        time.sleep(0.01)


def gfd(s, tag):
    import subprocess, sys
    r = subprocess.run([sys.executable, "D:/recomps/Apps/Driver-DriverRecompiled/psxrecomp/tools/gpu_frame_capture.py", "--port", str(s.port if hasattr(s, "port") else 4466),
                        "--frames", "4", "--no-shot", "--tag", tag, "--out", str(s.dir / "gfd")], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60, creationflags=0x08000000)
    (s.dir / ("gfd_%s.txt" % tag)).write_text(r.stdout + r.stderr + "sun96DC4=%d city=%x\n" % (s.word(0x80096DC4), s.word(0x80097884)))


def run(s):
    s.menu("take_a_ride/%s%s%s" % (CITY, "/night" if TOD == "night" else "", "/car=0" if D2 else ""))
    s.wait_world(what=CITY)
    SPOT = os.environ.get("SPOT", "")
    if SPOT:
        x, z = (int(float(v)) for v in SPOT.split(",")[:2]); h = math.radians(float(os.environ.get("HDG", "0")))
        for _ in range(10):
            c = s.pos()
            if abs(x - c[0]) <= 80000 and abs(z - c[2]) <= 80000: break
            s._write_pose(c[0] + max(-80000, min(80000, x - c[0])), 2500, c[2] + max(-80000, min(80000, z - c[2])), h); time.sleep(1.0)
            s.wait_world(what="hop"); s.ensure_region(); s.unsink()
        s.pose(x, z, h); s.wait_world(what="spot"); s.ensure_region(); s.ensure_area(); time.sleep(2.0)
    s.poke32(0x8009681C, 1); s.poke32(0x80096820, 1)          # INVINCIBILITY + IMMUNITY (as c876_faults)
    s.release(); time.sleep(1.5)
    out, cams = [], []
    def rec(nm, fc):
        y = s.car(0)[1]
        out.append("%s %d %.3f" % (nm, fc, time.time()))
        m = [int.from_bytes(s.ram(0x800BBE84 + 2 * k, 2), "little", signed=True) for k in range(9)]
        cams.append("%s %s %d" % (nm, " ".join(str(v) for v in m), y))
    s.hold("cross")
    for i in range(6):                                        # before: normal driving
        fc = s.word(0x80097534); pshot(s, str(s.dir / ("b%03d.png" % i))); rec("b%03d" % i, fc); time.sleep(PRE / 6)
    s.release(); s.press("l1", hold=0.2, gap=0.1); s.hold("cross")
    y0 = s.car(0)[1]
    if os.environ.get("DROP"):                                # C899: start just under the lowered ground (never lands on a ledge above it)
        time.sleep(0.3); c = s.pos(); v = [int.from_bytes(s.ram(0x80096C24 + 2 * k, 2), "little", signed=True) for k in range(3)]
        hd = math.atan2(v[0], v[2]) if os.environ.get("SUN") else math.radians(float(os.environ.get("HDG", "0")))
        s.record("sun", detail="vector %s heading %.0f" % (v, math.degrees(hd)))
        s._write_pose(c[0], -int(os.environ["DROP"]), c[2], hd); time.sleep(0.4 if not os.environ.get("HOLD") else float(os.environ["HOLD"])); s._release_pose()
    for i in range(NF):
        fc = s.word(0x80097534); s.d.shot(str(s.dir / ("a%03d.png" % i))); rec("a%03d" % i, fc)
    for i in range(NP):
        fc = s.word(0x80097534)
        try:
            pshot(s, str(s.dir / ("f%03d.png" % i)))
        except Exception as ex:
            s.record("present_shot", ok=False, detail=str(ex)[:120]); break
        rec("f%03d" % i, fc)
        if str(i) in os.environ.get("GFDAT", "").split(","):      # C899B: GP0 stream of the last 3 frames (+ registers)
            gfd(s, "f%03d" % i)
        if i == int(os.environ.get("DUMPAT", "-1")):          # C899: 40 vblanks of the shown picture (aid.c)
            q = os.path.join(os.environ["CHI_I371_DUMP"], "arm"); open(q + ".t", "w").write("%s 40" % os.environ.get("TAG0", "fall")); os.replace(q + ".t", q); time.sleep(3)
        if i == int(os.environ.get("PAUSEAT", "-1")):         # C899: pause in the fall, three shots, continue
            s.release(); s.press("start", hold=0.2, gap=1.0); fz = s.word(0x80097534)
            if os.environ.get("GFDAT"): gfd(s, "pause")
            for j in range(3): pshot(s, str(s.dir / ("p%03d.png" % j))); rec("p%03d" % j, s.word(0x80097534)); time.sleep(1.0)
            s.press("start", hold=0.2, gap=0.3); s.hold("cross")
    for i in range(NN):
        fc = s.word(0x80097534); s.d.shot(str(s.dir / ("n%03d.png" % i))); out.append("n%03d %d %.3f" % (i, fc, time.time()))
    RATE = float(os.environ.get("RATE", "0"))
    if RATE > 0:
        f0, t0 = s.word(0x80097534), time.time(); rates = []; tend = t0 + RATE
        while time.time() < tend:
            time.sleep(1.0); f1, t1 = s.word(0x80097534), time.time(); rates.append("%.1f" % ((f1 - f0) / (t1 - t0))); f0, t0 = f1, t1
        s.record("frame rate while below (frames / s)", detail=" ".join(rates))
        (s.dir / "rate.txt").write_text(" ".join(rates))
    s.release()
    (s.dir / "shots.txt").write_text("\n".join(out)); (s.dir / "cams.txt").write_text("\n".join(c.rsplit(" ", 1)[0] for c in cams))
    (s.dir / "ys.txt").write_text("\n".join(c.split()[0] + " " + c.rsplit(" ", 1)[1] for c in cams))
    y1 = s.car(0)[1]
    s.record("fall", detail="y %d -> %d" % (y0, y1))
    s.check("fell", abs(y1 - y0) > 50000, "y %d -> %d" % (y0, y1))
    s.check("alive", s.alive(2.0))

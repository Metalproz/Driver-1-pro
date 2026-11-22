"""C384 (Infrastructure #113): the user's case = Driver 2 mission 3's end, Tanner walking up the El station's stairs to the
platform. Probe env (PROBE, default 'd2 cities 49', CUTPLAY) + the U2 test aid; fin_chicago's M3 recipe (the player car
held on the El path at the train's pace = an aid), then the car is posed at the west stair foot inside the station zone T2,
Tanner gets out, is set at the stair foot (C347 / C384 test aid) and walks up with scripted pads (CHI_C384_PADS) to the
platform point T3 -> 'complete'. The camera is logged every frame (CHI_C384_LOG) -> cam.json + metrics (as c384_stairs)."""
import importlib.util, json, math, os, time
from pathlib import Path

_t = Path(__file__).with_name
_s = importlib.util.spec_from_file_location("c384s", str(_t("c384_stairs.py")))
os.environ.setdefault("MODE", "m3")
S = importlib.util.module_from_spec(_s); _s.loader.exec_module(S)
U = S.U
sys_path = Path(__file__).resolve().parents[2] / "u2"
_f = importlib.util.spec_from_file_location("finish", str(sys_path / "finish.py"))
F = importlib.util.module_from_spec(_f); _f.loader.exec_module(F)
_c = importlib.util.spec_from_file_location("fin_chicago", str(sys_path / "fin_chicago.py"))
FC = importlib.util.module_from_spec(_c); _c.loader.exec_module(FC)
SESSION = S.SESSION
PADS = os.environ.get("PADS", "10:1000;150:0")
SESSION["env"]["CHI_C384_PADS"] = PADS
FOOT = (6450, -136822, 1024)                                   # west stair foot (D1), looking up the stairs (+x)


def run(s):
    F.bind(U)
    st0 = {}

    def early(st):
        y = s.pos()[1]
        c = F.conv(s)
        EL = U.EL3
        cum = [0.0]
        for a, b in zip(EL, EL[1:]):
            cum.append(cum[-1] + math.dist(a, b))

        def at(d):
            d = max(0.0, min(d, cum[-1]))
            for q in range(len(EL) - 1):
                if d <= cum[q + 1]:
                    f = (d - cum[q]) / (cum[q + 1] - cum[q]); a, b = EL[q], EL[q + 1]
                    return a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, int(round(math.atan2(b[0] - a[0], b[1] - a[1]) * 4096 / (2 * math.pi))) & 4095
            return EL[-1][0], EL[-1][1], 0
        F.aid(s, "follow", "player car held on the El path at the train's pace (fin_chicago M3)")
        t0 = time.time()
        try:
            while time.time() - t0 < 600:
                st = U.status(s)
                if not st or st["state"] != 1:
                    break
                d = 140.0 * (st["frame"] + FC.HEAD3) - 3000.0
                x, z, rot = at(d)
                x1, z1 = c(x, z)
                F.hold(s, x1, y + 60, z1, rot)
                if d >= cum[-1] + 3000:
                    break
                time.sleep(0.1)
        finally:
            F.release(s)
    F.start(s, 3, early=early)
    st = U.status(s)
    s.record("train at the station", detail="state %d msg %r" % (st["state"], st["msg"]))
    s.check("mission running at the station", st["state"] == 1, str(st))
    F.aid(s, "pose", "car at the west stair foot (inside T2)")
    y0 = s.pos()[1]
    F.hold(s, 5400, y0, -136300, 1024); time.sleep(0.8); F.release(s)   # quick pose: M3 leaves ~14 s at the station
    U.poke(s, 0x80097708, 0); U.poke(s, 0x8009770C, 0)
    S.tap(s, "up", "triangle"); S.frames(s, 70)
    S.AIDFILE.write_text("tanner %d %d %d" % FOOT); S.frames(s, 20)
    n0 = len(S.log_lines(s))
    t0 = time.time()
    while time.time() - t0 < 14:
        if int(time.time() - t0) % 2 == 0:
            s.screenshot("m3_%02d" % int(time.time() - t0))
        st = U.status(s) or {}
        if st.get("state", 1) != 1:
            break
        time.sleep(0.5)
    rows = []
    for l in S.log_lines(s)[n0:]:
        if " C384 f" in l and " T " in l:
            f = l.split(" C384 f")[1].split()
            rows.append(dict(f=int(f[0]), t=(int(f[2]), int(f[3]), int(f[4])), cam=(int(f[7]), int(f[8]), int(f[9])),
                             yaw=int(f[11]), d=int(f[13]), h=int(f[5])))
    m = S.metrics(rows)
    (s.dir / "cam.json").write_text(json.dumps(dict(rows=rows, metrics=m)))
    s.record("metrics", detail=str(m))
    st = U.status(s)
    s.check("M3 complete on the platform", st["state"] in (3, 5), "state %d done %#x msg %r" % (st["state"], st["done"], st["msg"]))
    s.check("alive", s.alive())

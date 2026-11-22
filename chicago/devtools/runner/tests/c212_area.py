"""C212 (Infrastructure #34, 06.11.): area-switch CD stalls in the D2 cities with Extra draw distance. Take a Ride CITY
(default chicago; NIGHT=1), Invincibility on, POSE="x,z,heading" optional, drive WARM + SECS s holding the start heading
(or STAND=1). A 15 Hz sampler (own debug connection) reads the game frame / vblank counters, the area-loading flag
0x800969E8, the loaded area 0x800972C0, the region 0x8009732C, the spool queue (read 0x800969EC / write 0x800972B0,
entries 0x800A7BA4: +0 type 0 region / 1 page / 3 models, +2 sectors) and the car's cell inside its region
(0x80097320 x, 0x8009731C z, switch direction 0x80097230).
Per area switch (flag 0 -> 1 -> 0): vblanks loading, sectors queued at the start (per type), cell at the start, and the
FROZEN vblanks (sampler intervals without a new game frame = Driver 1's spool-sync wait 0x800334B4) during it.
Guest-time metrics (vblanks) do not depend on host speed; FPS per second is kept for windowed rows.
Env as c202_nm (PROBE, RUNNER_XDRAW, RUNNER_UNCAP / CHI_UNCAP_FIXED, CHI_FEATURES_ON, DT_WINDOWED); LEV_DAY / LEV_NIGHT =
the Chicago day / night level (default var_polish_chi13_*; CHI_XD_LEVELS picks <lev>_xd_<tod>.lev next to them)."""
import json, os, threading, time
from pathlib import Path
from runner import session as _session
dt = _session.dt

CITY = os.environ.get("CITY", "chicago")
WARM = float(os.environ.get("WARM", "3"))
SECS = float(os.environ.get("SECS", "60"))
_PENV = {}
if os.environ.get("PROBE"):
    _PENV = dict(json.load(open(Path(__file__).resolve().parents[4] / "probes.json"))[os.environ["PROBE"]].get("env", {}))
for _k in [k for k in os.environ if k.startswith("PKG_")]:      # PKG_CHI_X=1 -> package env CHI_X=1 (level picks)
    _PENV[_k[4:]] = os.environ[_k]
SESSION = dict(day=os.environ.get("LEV_DAY", "var_polish_chi13_day.lev"),
               night=os.environ.get("LEV_NIGHT", "var_polish_chi13_night.lev"), s4=True,
               dev_mode=os.environ.get("DEV", "1") == "1", env={**_PENV})
FC, VB, INV = 0x800970D8, 0x80095250, 0x8009681C
ALF, AREA, REG, SPR, SPW, Q = 0x800969E8, 0x800972C0, 0x8009732C, 0x800969EC, 0x800972B0, 0x800A7BA4
CX, CZ, DIR, BUSY = 0x80097320, 0x8009731C, 0x80097230, 0x800972D4
ST = {"stop": False, "ph": "level", "samples": []}


def _sampler(port):
    d = dt.Dbg(port=port)
    while not ST["stop"]:
        try:
            v, f, alf, ar, rg = d.word(VB), d.word(FC), d.word(ALF), d.word(AREA), d.word(REG)
            r, w = d.word(SPR), d.word(SPW)
            q = []
            if alf and 0 <= r < w <= 64:
                raw = d.ram(Q + 16 * r, 16 * (w - r))
                q = [(raw[16 * i], raw[16 * i + 2] | raw[16 * i + 3] << 8) for i in range(w - r)]
            cx, cz, di, busy = d.word(CX), d.word(CZ), d.word(DIR), d.word(BUSY)
            p = d.pos()
        except Exception:
            time.sleep(0.05); continue
        ST["samples"].append({"t": round(time.time(), 3), "ph": ST["ph"], "vb": v, "fc": f, "alf": alf, "area": ar,
                              "reg": rg, "q": q, "cx": cx, "cz": cz, "dir": di, "busy": busy, "x": p[0], "z": p[2]})
        time.sleep(1 / 15)


def analyse(S):
    sw, cur = [], None
    for a, b in zip(S, S[1:]):
        dv, df = (b["vb"] - a["vb"]) & 0xFFFFFFFF, (b["fc"] - a["fc"]) & 0xFFFFFFFF
        frozen = dv if df == 0 else 0
        if b["alf"] and not a["alf"]:
            tq = {}
            for ty, n in b["q"]:
                tq[ty] = tq.get(ty, 0) + n
            cur = {"vb0": b["vb"], "area": [a["area"], b["area"]], "reg": b["reg"], "cell": [b["cx"], b["cz"]], "dir": b["dir"],
                   "sectors": tq, "frozen_vb": 0, "frames": 0, "ph": b["ph"], "xz": [b["x"], b["z"]]}
        if cur is not None:
            cur["frozen_vb"] += frozen
            cur["frames"] += df
            if not b["alf"]:
                cur["load_vb"] = b["vb"] - cur["vb0"]; cur["cell_end"] = [b["cx"], b["cz"]]
                sw.append(cur); cur = None
    froz_all = sum(((b["vb"] - a["vb"]) & 0xFFFFFFFF) for a, b in zip(S, S[1:]) if b["fc"] == a["fc"] and b["ph"] != "level")
    return sw, froz_all


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if os.environ.get("NIGHT") == "1" else "")); s.wait_world(what="start")
    s.poke32(INV, 1)
    if os.environ.get("POSE"):
        x, z, hd = (float(v) for v in os.environ["POSE"].split(","))
        s.pose(int(x), int(z), hd)
    threading.Thread(target=_sampler, args=(s.port,), daemon=True).start()
    heading = float(os.environ["HEADING"]) if os.environ.get("HEADING") else s.car(0)[3]
    if os.environ.get("TURN") == "1":                  # route 1: the opposite direction from the start
        import math
        heading = (heading + math.pi) % (2 * math.pi)
    drive = (lambda t: time.sleep(t)) if os.environ.get("STAND") == "1" else (lambda t: s.drive(t, heading))
    ST["ph"] = "warm"; drive(WARM)
    ST["ph"] = "meas"
    if os.environ.get("WANDER"):                       # WANDER=N: turn the held heading by +90 deg every N s (more area edges)
        import math
        step, left = float(os.environ["WANDER"]), SECS
        while left > 0:
            s.drive(min(step, left), heading); left -= step
            heading = (heading + math.pi / 2) % (2 * math.pi)
    else:
        drive(SECS)
    ST["ph"] = "end"; time.sleep(2.0)
    ST["stop"] = True; time.sleep(0.5)
    S = ST["samples"]
    stl = list(s.ram(0x9F082330, 16)) if SESSION["dev_mode"] else []
    sw, froz = analyse([x for x in S if x["ph"] in ("warm", "meas", "end")])
    meas = [x for x in S if x["ph"] == "meas"]
    secs = (meas[-1]["vb"] - meas[0]["vb"]) / 59.94 if len(meas) > 1 else 0
    fr = (meas[-1]["fc"] - meas[0]["fc"]) if len(meas) > 1 else 0
    import struct
    st = struct.unpack("<4I", bytes(stl)) if len(stl) == 16 else None
    res = {"city": CITY, "night": os.environ.get("NIGHT") == "1", "xdraw": os.environ.get("RUNNER_XDRAW", ""),
           "lev": SESSION["day"], "switches": sw, "n_switch": len(sw),
           "frozen_vb_total": froz, "frozen_vb_in_switches": sum(x["frozen_vb"] for x in sw),
           "load_vb": [x.get("load_vb") for x in sw], "guest_s": round(secs, 1), "fps_guest": round(fr / secs, 1) if secs else 0,
           "stl1": {"stalls": st[1], "longest_vb": st[2]} if st and st[0] == 0x314C5453 else None}
    (s.dir / "c212.json").write_text(json.dumps(res, indent=1), encoding="utf-8")
    (s.dir / "samples.json").write_text(json.dumps(S), encoding="utf-8")
    s.record("c212", detail=json.dumps({k: res[k] for k in ("city", "xdraw", "n_switch", "frozen_vb_total",
                                                             "frozen_vb_in_switches", "load_vb", "fps_guest", "stl1")}))
    s.check("alive", s.alive())

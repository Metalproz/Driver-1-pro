"""C260 (Infrastructure #68, 08.11.): seamless driving in the D2 cities - stall routes. Take a Ride CITY (default chicago;
NIGHT=1), Invincibility on, full throttle for SECS s (default 240) along an exploring route: every TURN s (default 7)
the car turns to the world axis heading whose next regions it has visited least (SEED varies the ties), reversing when
stuck (Session.drive). Real driving only (no teleport) so every area / region load happens as in play.
A 15 Hz sampler records the route (x, z, region, area, area flag, spool busy) and FROZEN vblank runs (no new game frame).
Run with CHI_C260_LOG=1 (runtime test aid, driver_gameplay.c): the game log then has one line per spool-sync wait
('C260 WAIT'), per dense read ('C260 drain') and per game frame of >= 4 vblanks ('C260 gap'); c260_stalls.py turns
result dirs into per-city stall tables / maps.
Env as c212_area (PROBE = package env, LEV_DAY / LEV_NIGHT, RUNNER_XDRAW, RUNNER_UNCAP, CHI_XD_LEVELS)."""
import json, math, os, random, threading, time
from pathlib import Path
from runner import session as _session
dt = _session.dt

CITY = os.environ.get("CITY", "chicago")
SECS = float(os.environ.get("SECS", "240"))
TURN = float(os.environ.get("TURN", "7"))
SEED = int(os.environ.get("SEED", "1"))
_PENV = {}
if os.environ.get("PROBE"):
    _PENV = dict(json.load(open(Path(__file__).resolve().parents[4] / "probes.json"))[os.environ["PROBE"]].get("env", {}))
for _k in [k for k in os.environ if k.startswith("PKG_")]:
    _PENV[_k[4:]] = os.environ[_k]
SESSION = dict(day=os.environ.get("LEV_DAY", "var_infra59_chi16_day.lev"),
               night=os.environ.get("LEV_NIGHT", "var_infra59_chi16_night.lev"), s4=True,
               dev_mode=os.environ.get("DEV", "1") == "1", env={**_PENV})
FC, VB, INV = 0x800970D8, 0x80095250, 0x8009681C
ALF, AREA, REG, BUSY, LEFT = 0x800969E8, 0x800972C0, 0x8009732C, 0x800972D4, 0x800971F8
ST = {"stop": False, "ph": "level", "samples": []}


def _sampler(port):
    d = dt.Dbg(port=port)
    while not ST["stop"]:
        try:
            v, f, alf, ar, rg, busy, left = (d.word(a) for a in (VB, FC, ALF, AREA, REG, BUSY, LEFT))
            p = d.pos()
        except Exception:
            time.sleep(0.05); continue
        ST["samples"].append({"t": round(time.time(), 3), "ph": ST["ph"], "vb": v, "fc": f, "alf": alf, "area": ar,
                              "reg": rg, "busy": busy, "left": left, "x": p[0], "z": p[2]})
        time.sleep(1 / 15)


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if os.environ.get("NIGHT") == "1" else "")); s.wait_world(what="start")
    s.poke32(INV, 1)
    threading.Thread(target=_sampler, args=(s.port,), daemon=True).start()
    rnd = random.Random(SEED)
    seen = {}
    REGU = 90000                                       # Driver 1 region = 30 cells x 3000

    def rkey(x, z):
        return (int(x // REGU), int(z // REGU))
    heading = s.car(0)[3]
    ST["ph"] = "meas"
    t0 = time.time()
    while time.time() - t0 < SECS:
        x, _, z = s.pos()
        seen[rkey(x, z)] = seen.get(rkey(x, z), 0) + 1
        cands = []
        for k in range(4):                             # world axes: +z, +x, -z, -x
            hd = k * math.pi / 2
            sx, sz = math.sin(hd), math.cos(hd)
            score = sum(seen.get(rkey(x + sx * REGU * j, z + sz * REGU * j), 0) for j in (1, 2))
            back = abs(((hd - heading + math.pi) % (2 * math.pi)) - math.pi) > 2.5
            cands.append((score + (3 if back else 0) + rnd.random(), hd))
        heading = min(cands)[1]
        s.drive(min(TURN * (0.6 + 0.8 * rnd.random()), SECS - (time.time() - t0)), heading)
    ST["ph"] = "end"; time.sleep(1.5)
    ST["stop"] = True; time.sleep(0.5)
    S = [x for x in ST["samples"] if x["ph"] in ("meas", "end")]
    froz, runs = 0, []
    cur = None
    for a, b in zip(S, S[1:]):
        dv = (b["vb"] - a["vb"]) & 0xFFFFFFFF
        if b["fc"] == a["fc"] and dv:
            froz += dv
            if cur is None:
                cur = {"vb": a["vb"], "x": a["x"], "z": a["z"], "reg": a["reg"], "area": a["area"], "alf": b["alf"],
                       "busy": b["busy"], "frozen": 0}
            cur["frozen"] += dv
        elif cur is not None:
            runs.append(cur); cur = None
    meas = [x for x in S if x["ph"] == "meas"]
    secs = (meas[-1]["vb"] - meas[0]["vb"]) / 59.94 if len(meas) > 1 else 0
    fr = (meas[-1]["fc"] - meas[0]["fc"]) if len(meas) > 1 else 0
    regs = sorted({x["reg"] for x in S})
    dist = sum(math.hypot(b["x"] - a["x"], b["z"] - a["z"]) for a, b in zip(S, S[1:]))
    res = {"city": CITY, "night": os.environ.get("NIGHT") == "1", "xdraw": os.environ.get("RUNNER_XDRAW", ""),
           "uncap": os.environ.get("RUNNER_UNCAP", ""), "c260": os.environ.get("CHI_C260", ""), "seed": SEED,
           "lev": SESSION["day"], "guest_s": round(secs, 1), "fps_guest": round(fr / secs, 1) if secs else 0,
           "frozen_vb": froz, "frozen_runs": [r for r in runs if r["frozen"] >= 3], "regions": len(regs),
           "area_switches": sum(1 for a, b in zip(S, S[1:]) if b["alf"] and not a["alf"]), "dist": int(dist)}
    (s.dir / "c260.json").write_text(json.dumps(res, indent=1), encoding="utf-8")
    (s.dir / "samples.json").write_text(json.dumps(S), encoding="utf-8")
    s.record("c260", detail=json.dumps({k: res[k] for k in ("city", "xdraw", "c260", "guest_s", "fps_guest", "frozen_vb",
                                                             "regions", "area_switches", "dist")}))
    s.check("alive", s.alive())

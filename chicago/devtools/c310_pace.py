"""C310 pacing metric (Infrastructure #104, 10.11.): summary of a PSX_C310_LOG file (one CSV row per pacer call).

Metric (user: 'FPS stays consistent but the game speeds up / slows down, the frames try to catch up'):
- game step vs wall: Driver 1 advances one fixed physics step per game frame (frame counter 0x800970D8), so the game's
  speed in a window = frames x (2 / 59.94 s) / wall (100 % = 30 FPS in real time); guest speed = vblanks / wall / 59.94.
- jitter: wall time between consecutive game frames (p50 / p95 / p99 / max / stdev, ideal 33.37 ms); 'fast frames'
  < 0.8 x 33.37 ms (catch-up), 'slow frames' > 1.25 x (stall / slowdown).
- swings: sliding 0.5 s windows: share outside 95..105 % game speed, min / max; 1 s windows (what the FPS counter sees).
- cause signals per window: pacer debt (ms behind), unpaced vblanks (debt > 0), forgiven debt (flag 1), C310 holds
  (flag 2), emulation thread busy share, Uncap CPU %, level loading / spool words, guest late frames (>= 3 vblanks).
Usage: python c310_pace.py LOG.csv [--skip SECS] [--secs SECS] [--json OUT]
"""
import argparse, json, math, statistics, sys

P_VB = 1000.0 / 59.94          # ms per vblank
P_GF = 2 * P_VB                # ms per 30 FPS game frame


def load(path):
    rows = []
    with open(path, encoding="utf-8", errors="replace") as f:
        hdr = None
        for line in f:
            if line.startswith("#"):
                continue
            parts = line.strip().split(",")
            if hdr is None:
                hdr = parts
                continue
            if len(parts) != len(hdr):
                continue
            try:
                rows.append({k: int(v) for k, v in zip(hdr, parts)})
            except ValueError:
                pass
    return rows


def pct(xs, q):
    if not xs:
        return 0.0
    s = sorted(xs)
    return s[min(len(s) - 1, int(q * (len(s) - 1) + 0.5))]


def summarize(rows, skip=0.0, secs=None):
    if not rows:
        return {"error": "no rows"}
    t0 = rows[0]["t_us"] + skip * 1e6
    rows = [r for r in rows if r["t_us"] >= t0 and (secs is None or r["t_us"] < t0 + secs * 1e6)]
    # only in-level rows with a running frame counter (gf > 0) and no level load
    if len(rows) < 120:
        return {"error": "too few rows (%d)" % len(rows)}
    wall = (rows[-1]["t_us"] - rows[0]["t_us"]) / 1e6
    # game frames: rows where gf changed; frame time = wall between those rows
    ft, fvb, last = [], [], None
    for r in rows:
        if last is not None and r["gf"] != last["gf"]:
            ft.append((r["t_us"], r["vb"]))
        if last is None or r["gf"] != last["gf"]:
            last = r
    dts = [(b[0] - a[0]) / 1000.0 for a, b in zip(ft, ft[1:])]
    dvb = [b[1] - a[1] for a, b in zip(ft, ft[1:])]
    vint = [(b["t_us"] - a["t_us"]) / 1000.0 for a, b in zip(rows, rows[1:])]

    def windows(w):
        out, j = [], 0
        for i in range(len(rows)):
            while j < len(rows) and rows[j]["t_us"] - rows[i]["t_us"] < w * 1e6:
                j += 1
            if j >= len(rows):
                break
            a, b = rows[i], rows[j]
            dt = (b["t_us"] - a["t_us"]) / 1e6
            gfd = (b["gf"] - a["gf"]) & 0xFFFFFFFF
            if gfd > 10000:
                continue
            out.append({"t": (a["t_us"] - rows[0]["t_us"]) / 1e6, "game": 100.0 * gfd * P_GF / 1000.0 / dt,
                        "guest": 100.0 * (b["vb"] - a["vb"]) * P_VB / 1000.0 / dt, "i": i, "j": j})
        return out

    w05 = windows(0.5)[::15]          # every ~0.25 s
    w1 = windows(1.0)[::30]
    seg = rows

    def wstats(ws, key):
        v = [w[key] for w in ws]
        if not v:
            return {}
        return {"min": round(min(v), 1), "max": round(max(v), 1), "sd": round(statistics.pstdev(v), 2),
                "out_95_105_pct": round(100.0 * sum(1 for x in v if x < 95 or x > 105) / len(v), 1),
                "over_103_pct": round(100.0 * sum(1 for x in v if x > 103) / len(v), 1),
                "under_97_pct": round(100.0 * sum(1 for x in v if x < 97) / len(v), 1)}

    busy = sum(r["busy_us"] for r in seg[1:]) / 1000.0
    unpaced = sum(1 for r in seg if r["debt_us"] > 0)
    res = {
        "rows": len(seg), "wall_s": round(wall, 1),
        "game_speed_pct": round(100.0 * len(dts) * P_GF / 1000.0 / ((ft[-1][0] - ft[0][0]) / 1e6), 2) if len(ft) > 2 else 0,
        "guest_speed_pct": round(100.0 * (seg[-1]["vb"] - seg[0]["vb"]) * P_VB / 1000.0 / wall, 2),
        "frame_ms": {"n": len(dts), "p50": round(pct(dts, 0.5), 2), "p95": round(pct(dts, 0.95), 2),
                     "p99": round(pct(dts, 0.99), 2), "max": round(max(dts), 1) if dts else 0,
                     "sd": round(statistics.pstdev(dts), 2) if dts else 0,
                     "fast_lt_0p8": sum(1 for d in dts if d < 0.8 * P_GF),
                     "slow_gt_1p25": sum(1 for d in dts if d > 1.25 * P_GF)},
        "late_frames_3vb": sum(1 for v in dvb if v >= 3),
        "vblank_ms": {"p50": round(pct(vint, 0.5), 2), "p99": round(pct(vint, 0.99), 2), "max": round(max(vint), 1),
                      "stall_gt_2p": sum(1 for d in vint if d > 2 * P_VB)},
        "speed_0p5s": wstats(w05, "game"), "speed_1s": wstats(w1, "game"),
        "guest_0p5s": wstats(w05, "guest"),
        "pacer": {"unpaced_vb_pct": round(100.0 * unpaced / len(seg), 1),
                  "debt_ms_p95": round(pct([max(0, r["debt_us"]) / 1000.0 for r in seg], 0.95), 1),
                  "debt_ms_max": round(max(max(0, r["debt_us"]) for r in seg) / 1000.0, 1),
                  "forgiven": sum(1 for r in seg if r["flags"] & 1),
                  "c310_holds": sum(1 for r in seg if r["flags"] & 2),
                  "idle_pct": round(100.0 * sum(r["wait_us"] - r["hold_us"] for r in seg) / 1000.0 / 1000.0 / wall, 1)},
        "busy_pct": round(100.0 * busy / 1000.0 / wall, 1),
        "oc_pct": {"min": min(r["oc_pct"] for r in seg), "max": max(r["oc_pct"] for r in seg),
                   "avg": round(sum(r["oc_pct"] for r in seg) / len(seg))},
        "loading_vb": sum(1 for r in seg if r["load"]), "spool_vb": sum(1 for r in seg if r["spool"] > 0),
    }
    # the worst swings with their causes (0.5 s windows)
    worst = sorted(w05, key=lambda w: abs(w["game"] - 100.0), reverse=True)[:6]
    res["worst"] = []
    for w in sorted(worst, key=lambda w: w["t"]):
        part = rows[w["i"]:w["j"]]
        dtw = (part[-1]["t_us"] - part[0]["t_us"]) / 1e6 or 1
        res["worst"].append({"t": round(w["t"], 1), "game": round(w["game"], 1), "guest": round(w["guest"], 1),
                             "debt_ms_max": round(max(max(0, r["debt_us"]) for r in part) / 1000.0, 1),
                             "unpaced_pct": round(100.0 * sum(1 for r in part if r["debt_us"] > 0) / len(part)),
                             "busy_pct": round(100.0 * sum(r["busy_us"] for r in part) / 1e6 / dtw),
                             "oc": round(sum(r["oc_pct"] for r in part) / len(part)),
                             "load": sum(1 for r in part if r["load"]), "spool": sum(1 for r in part if r["spool"] > 0)})
    return res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("log")
    ap.add_argument("--skip", type=float, default=0.0)
    ap.add_argument("--secs", type=float, default=None)
    ap.add_argument("--json")
    a = ap.parse_args()
    res = summarize(load(a.log), a.skip, a.secs)
    txt = json.dumps(res, indent=1)
    if a.json:
        open(a.json, "w").write(txt)
    print(txt[:6000])


if __name__ == "__main__":
    sys.exit(main())

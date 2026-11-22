"""C562 (Infrastructure #189) helper: where traffic drives in a small map (Newtown / Interview / Desert) = candidate start points.
Free Ride CITY with the default start; every 0.5 s for SECS (default 90) the AI cars in use: slot, x, z, heading (4096), speed.
Writes roads.json in the run dir (one row per sample) and a screenshot."""
import json, math, os, time

CITY = os.environ.get("CITY", "newtown")
SECS = float(os.environ.get("SECS", "90"))
SESSION = dict(day="var_m55_chi_day.lev", night="var_m55_chi_night.lev", s4=True, env={"CHI_C560": "1"})
AI_REC = 0x80098950


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what="start")
    p = s.car(0)
    s.record("player", detail="(%d, %d, %d) heading %.0f" % (p[0], p[1], p[2], p[3] * 4096 / (2 * math.pi) % 4096))
    s.screenshot("start")
    rows, t0 = [], time.time()
    while time.time() - t0 < SECS:
        for r in range(20):
            rec = s.ram(AI_REC + 0x50 * r, 2)
            if rec[1] and 0 <= rec[0] < 22:
                k = rec[0] + 1
                x, y, z, h, _d = s.car(k)
                rows.append((round(time.time() - t0, 1), k, x, y, z, round(h * 4096 / (2 * math.pi)) % 4096))
        time.sleep(0.5)
    (s.dir / "roads.json").write_text(json.dumps({"city": CITY, "player": p[:4], "rows": rows}))
    s.record("samples", detail="%d car samples" % len(rows))
    s.screenshot("end")

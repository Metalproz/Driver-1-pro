"""C158: AI spawn height trace. CITY (default chicago), NIGHT=1, SECS (15): holds the throttle and samples every AI car
at ~20 Hz; per new car (record state != 0 after 0 / model change / jump > 3000): model, record id, car +2 model byte,
spawn x / z, y series of the first 3 s. Also the cosmetics wheel y (+66) of the runtime rows 0x8009AF04 and COS rows
0x800A0E20 (models 0..5). Prints the cars whose y moves > 120 within 1 s of their first sample."""
import os, struct, time

from runner.session import CARS, CAR_SIZE, AI_REC

SESSION = dict(day="var_polish_cheats6_day.lev", night="var_polish_cheats6_night.lev", s4=True)
CITY = os.environ.get("CITY", "chicago")
NIGHT = os.environ.get("NIGHT") == "1"
SECS = float(os.environ.get("SECS", "15"))


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    rt = s.ram(0x8009AF04, 400); cos = s.ram(0x800A0E20, 600)
    s.record("rows", detail="runtime +66: %s / COS +66: %s" % (
        [s16(struct.unpack_from("<H", rt, 100 * r + 66)[0]) for r in range(4)],
        [s16(struct.unpack_from("<H", cos, 100 * r + 66)[0]) for r in range(6)]))
    s.record("player", detail=str(s.car(0)))
    seen, done = {}, []
    t0 = time.time()
    h = s.car(0)[3]

    def tick(_s):
        rec = _s.ram(AI_REC, 0x50 * 24); raw = _s.ram(CARS, CAR_SIZE * 25)
        now = time.time() - t0
        for i in range(24):
            st, model, rid = rec[0x50 * i + 1], rec[0x50 * i + 0x10], rec[0x50 * i]
            ci = rid + 1
            if ci >= 25:
                continue
            x, y, z = struct.unpack_from("<3i", raw, CAR_SIZE * ci + 0x18)
            m2 = raw[CAR_SIZE * ci + 2]
            k = seen.get(i)
            if st == 0:
                if k:
                    done.append(k); seen.pop(i)
                continue
            if k and (k["m"] != model or abs(x - k["x"][-1]) + abs(z - k["z"][-1]) > 3000):
                done.append(k); k = None
            if not k:
                k = seen[i] = dict(i=i, ci=ci, m=model, m2=m2, t=now, x=[x], z=[z], y=[y], ts=[now])
                continue
            if now - k["t"] <= 3.0:
                k["x"].append(x); k["z"].append(z); k["y"].append(y); k["ts"].append(now)
        return False

    s.drive(SECS, h, on_tick=tick)
    c5 = s.ram(0x800A0E20, 600)
    s.record("rows after", detail="COS +66: %s" % [s16(struct.unpack_from("<H", c5, 100 * r + 66)[0]) for r in range(6)])
    done += list(seen.values())
    bad = []
    for k in done:
        ys = k["y"]
        early = [y for y, t in zip(ys, k["ts"]) if t - k["t"] <= 1.0]
        if max(early) - min(early) > 120:
            bad.append(k)
    s.record("cars", detail="%d tracked, %d with a > 120 move in 1 s" % (len(done), len(bad)))
    for k in bad[:12]:
        s.record("bad", detail="rec %d car %d model %d m2 %d at t %.1f x %d z %d y %s" % (
            k["i"], k["ci"], k["m"], k["m2"], k["t"], k["x"][0], k["z"][0], k["y"][:24]))
    for k in [k for k in done if k["m"] == 5 or max(k["y"]) > 200][:12]:
        s.record("m5/high", detail="rec %d car %d model %d m2 %d t %.1f x %d z %d y %s" % (
            k["i"], k["ci"], k["m"], k["m2"], k["t"], k["x"][0], k["z"][0], k["y"][:16]))
    for k in [k for k in done if k not in bad][:3]:
        s.record("ok", detail="rec %d model %d x %d z %d y %s" % (k["i"], k["m"], k["x"][0], k["z"][0], k["y"][:10]))
    s.check("no AI car moves > 120 in its first second", not bad, str(len(bad)))

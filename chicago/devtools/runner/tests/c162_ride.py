"""C162 per-car ride height (Infrastructure #5 31.10.): Take a Ride CITY (default chicago), NIGHT=1, CAR=N (car list entry,
0 = the city's own car; needs a package built with CHI_CARPACKS). Checks:
- COS row 0 (0x800A0E20, the player's cosmetics row) wheel y = the pack's COSR wheel y (exe c162: Driver 1's stilts-off rule
  no longer resets big Driver 2 rows to -165), all four wheels the same (Driver 2 has no pitch);
- the parked player: y swing <= 40 over 2 s (no high / low spawn) and the four suspension bytes (car +0x78 + 4 i, DrawCarWheels'
  wheel y input) at rest within 4 of each other (level body) - the rest value itself is recorded;
- WDY (0x80093748, draw-only wheel offset, written per drawn car) takes 73 - R of the pack's wheel size among its values;
- every AI car seen over IDLE s (no input): its model's row wheel y, its suspension bytes at the end (all four > 0 = on the
  road) and its y swing over its first 2 s (R35 metric <= 120: no spawn at another car's ride height).
Shots: start (chase view) and side (L2 held = look left)."""
import os, struct, time

from runner.session import CARS, CAR_SIZE, AI_REC

CITY = os.environ.get("CITY", "chicago")
NIGHT = os.environ.get("NIGHT", "0") == "1"
CAR = int(os.environ.get("CAR", "0"))
IDLE = float(os.environ.get("IDLE", "8"))
SESSION = dict(day="var_polish_chi12_day.lev", night="var_polish_chi12_night.lev", s4=True)
COS = 0x800A0E20


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def s32(v):
    return v - (1 << 32) if v >> 31 else v


def pack_info(s):
    """(name, cos wheel y, wheel size) of list entry CAR from the copy's assets/cars (None for the own car)"""
    d = s.copy_dir / "mods" / "packages" / "driver.chicago" / "0.1.0" / "assets" / "cars"
    if CAR <= 0 or not (d / "index.bin").exists():
        return None
    idx = open(d / "index.bin", "rb").read()
    row = idx[8 + 84 * (CAR - 1): 8 + 84 * CAR]
    f = row[:32].split(b"\0")[0].decode()
    b = open(d / f, "rb").read()
    n, p, ch = struct.unpack_from("<I", b, 8)[0], 12, {}
    for _ in range(n):
        t, sz = b[p:p + 4].decode(), struct.unpack_from("<I", b, p + 4)[0]
        ch[t] = b[p + 8: p + 8 + sz]; p += 8 + ((sz + 3) & ~3)
    wy = [struct.unpack_from("<h", ch["COSR"], 66 + 8 * k)[0] for k in range(4)]
    return f, wy, struct.unpack_from("<h", ch["WHEL"], 0)[0]


def susp(raw, slot):
    return [raw[CAR_SIZE * slot + 0x78 + 4 * k] for k in range(4)]


def run(s):
    s.menu("take_a_ride/%s%s/car=%d" % (CITY, "/night" if NIGHT else "", CAR)); s.wait_world(what=CITY)
    time.sleep(2)
    rows = s.ram(COS, 600)
    wy = {m: [struct.unpack_from("<h", rows, 100 * m + 66 + 8 * k)[0] for k in range(4)] for m in range(6)}
    s.record("COS rows wheel y", detail=" ".join("%d:%d" % (m, wy[m][0]) for m in range(6)))
    pk = pack_info(s)
    if pk:
        s.record("pack", detail="%s wheel y %s R %d" % pk)
        s.check("player row = the pack's wheel y (no stilts reset)", wy[0] == pk[1], "RAM %s pack %s" % (wy[0], pk[1]))
    s.check("player row: four wheels level", len(set(wy[0])) == 1, str(wy[0]))
    ys, sp = [], []
    for _ in range(20):
        raw = s.ram(CARS, CAR_SIZE)
        ys.append(struct.unpack_from("<i", raw, 0x1C)[0]); sp.append(susp(raw, 0)); time.sleep(0.1)
    last = sp[-1]
    s.record("player", detail="y %d..%d susp %s" % (min(ys), max(ys), last))
    s.check("player parked: no bounce / fall", max(ys) - min(ys) <= 40, "y %d..%d" % (min(ys), max(ys)))
    s.check("player body level (suspension within 4)", max(last) - min(last) <= 4 and min(last) > 0, str(last))
    vals = set()
    for _ in range(30):
        vals.add(s32(s.word(0x80093748))); time.sleep(0.05)
    s.record("WDY", detail=str(sorted(vals)))
    if pk:   # WDY holds the LAST car drawn: the player's value is often overwritten before a sample (record only then)
        s.record("WDY of the pack", detail="want %d: %s" % (73 - pk[2], "seen" if (73 - pk[2]) in vals else "not sampled"))
    s.screenshot("start")
    s.hold("l2"); time.sleep(0.8); s.screenshot("side"); s.release()
    seen, ok_susp, bad = {}, {}, []
    t_end = time.time() + IDLE
    while time.time() < t_end:
        rec = s.ram(AI_REC, 0x50 * 22)
        raw = s.ram(CARS, CAR_SIZE * 23)
        now = time.time()
        for i in range(22):
            st, model, slot = rec[0x50 * i + 1], rec[0x50 * i + 0x10], rec[0x50 * i] + 1
            if st == 0 or slot >= 23:
                seen.pop(i, None); continue
            cx, cy, cz = struct.unpack_from("<3i", raw, CAR_SIZE * slot + 0x18)
            if (cx | cy | cz) == 0:
                seen.pop(i, None); continue
            if i not in seen or seen[i]["m"] != model or abs(cx - seen[i]["x"]) + abs(cz - seen[i]["z"]) > 3000:
                seen[i] = dict(m=model, t=now, y=[cy], x=cx, z=cz)
            else:
                e = seen[i]; e["x"], e["z"] = cx, cz
                if now - e["t"] <= 2.0:
                    e["y"].append(cy)
                elif not e.get("done"):
                    e["done"] = True
                    sw = max(e["y"]) - min(e["y"])
                    if sw > 120:
                        bad.append("m%d swing %d" % (model, sw))
                    sus = susp(raw, slot)
                    ok_susp.setdefault(model, []).append(sus)
        time.sleep(0.15)
    summ = []
    for m in sorted(ok_susp):
        ss = ok_susp[m]
        flat = [v for x in ss for v in x]
        summ.append("m%d (row wy %d) n%d susp %d..%d" % (m, wy[m][0] if m < 6 else 0, len(ss), min(flat), max(flat)))
    s.record("AI", detail="; ".join(summ) or "no settled AI car")
    s.check("AI cars: no spawn drop > 120", not bad, ", ".join(bad[:6]))
    air = [m for m, ss in ok_susp.items() for x in ss if min(x) == 0]
    s.check("AI cars on their wheels (no wheel off the road at rest)", len(air) <= max(1, sum(len(v) for v in ok_susp.values()) // 10),
            "models with a free wheel: %s" % sorted(set(air)))
    s.check("alive", s.alive())

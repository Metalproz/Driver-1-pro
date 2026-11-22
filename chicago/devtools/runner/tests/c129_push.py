"""C129 / Q76: does traffic push the parked player at the city start? Take a Ride CITY (default havana), player parked for
SECS (40); ~20 Hz samples of the player and every car within 3000: record state (+1), model, thrust +0xF0, wheel angle
+0xF4, wheel speed +0x104, distance. Records the first frames the player moves (> 20 from the start) with the cars in
contact then, and the total displacement. Pass: the player moves < 100 before the first felony (a pursuing cop may
ram afterwards; CHECK=0: report only). SHOTS=s,s: screenshots at those game seconds."""
import math, os, struct, time

from runner.session import CARS, CAR_SIZE, AI_REC

CITY = os.environ.get("CITY", "havana")
NIGHT = os.environ.get("NIGHT", "0") == "1"
SECS = float(os.environ.get("SECS", "40"))
SESSION = dict(day="var_polish_chi10_day.lev", night="var_polish_chi10_night.lev", s4=True)


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    raw = s.ram(CARS, 0x100)
    px, py, pz = struct.unpack_from("<3i", raw, 0x18)
    hist, events, t0, hit = [], [], time.time(), {}
    moved_at = None
    shots = [float(v) for v in os.environ.get("SHOTS", "").split(",") if v]
    while time.time() - t0 < SECS:
        if shots and s.word(0x800970D8) >= shots[0] * 60:
            s.screenshot("f%d" % s.word(0x800970D8)); shots.pop(0)
        r = s.ram(CARS, CAR_SIZE * 23)
        rec = s.ram(AI_REC, 0x50 * 22)
        fc = s.word(0x800970D8)
        qx, qy, qz = struct.unpack_from("<3i", r, 0x18)
        near = []
        for i in range(22):
            if not rec[0x50 * i + 1]:
                continue
            c = rec[0x50 * i] + 1
            o = CAR_SIZE * c
            x, y, z = struct.unpack_from("<3i", r, o + 0x18)
            d = math.hypot(x - qx, z - qz)
            if d < 3000:
                thr, wa, _, _, _, ws = struct.unpack_from("<6i", r, o + 0xF0)
                near.append((round(d), c, rec[0x50 * i + 1], r[o + 2], thr, wa, ws >> 12))
        mv = abs(qx - px) + abs(qz - pz)
        for i in range(22):
            if rec[0x50 * i + 1] and rec[0x50 * i + 2] == 1 and i not in hit:
                c = rec[0x50 * i] + 1
                x, y, z = struct.unpack_from("<3i", r, CAR_SIZE * c + 0x18)
                hit[i] = (fc, c, rec[0x50 * i + 1], r[CAR_SIZE * c + 2], round(math.hypot(x - qx, z - qz)))
        pws = struct.unpack_from("<i", r, 0x104)[0] >> 12
        fel = s.word(0x80097708)
        hist.append((fc, mv, sorted(near)[:3], pws, fel))
        if mv > 20 and moved_at is None:
            moved_at = fc
            events = hist[-8:]
        time.sleep(0.05)
    s.record("start", detail="(%d, %d)" % (px, pz))
    for fc, mv, near, _, _ in events:
        s.record("before move f%d" % fc, detail="moved %d near (dist, car, state, model, thrust, wheel, ws) %s" % (mv, near))
    q = struct.unpack_from("<3i", s.ram(CARS + 0x18, 12))
    moved = abs(q[0] - px) + abs(q[2] - pz)
    closest = min((n[0][0] for _, _, n, _, _ in hist if n), default=-1)
    jumps = [(hist[k][0], hist[k][1] - hist[k - 1][1]) for k in range(1, len(hist)) if abs(hist[k][1] - hist[k - 1][1]) > 300]
    s.record("player path", detail="moved by frame %s; jumps > 300 %s" % ([(h[0], h[1]) for h in hist[::40]], jumps[:6]))
    for h in hist[::60]:
        s.record("f%d" % h[0], detail="player moved %d ws %d felony %#x near %s" % (h[1], h[3], h[4], h[2][:2]))
    fr = [(h[0], h[4]) for k, h in enumerate(hist) if k and h[4] != hist[k - 1][4]]
    s.record("felony changes (frame, value)", detail=str(fr[:12]))
    s.record("record +2 set (frame, car, state, model, dist)", detail=str(sorted(hit.values())[:10]))
    felony = s.word(0x80096FF4)
    s.record("felony / cop wanted word 0x80096FF4", detail="%#x" % felony)
    s.record("player moved", detail="%d (first at frame %s), closest car %d" % (moved, moved_at, closest))
    # Driver 1's wrong-way felony (event 8: the player faces against Driver 1's lane, e.g. Driver 2's Havana start in its
    # oncoming lane) brings a pursuing cop that rams the player: that is Driver 1's / Driver 2's police, not traffic
    f0 = next((h[0] for h in hist if h[4]), None)
    pre = max((h[1] for h in hist if f0 is None or h[0] < f0), default=0)
    s.record("player moved before any felony", detail="%d (first felony at frame %s)" % (pre, f0))
    if os.environ.get("CHECK", "1") != "0":
        s.check("parked player not pushed by traffic (before any felony / cop)", pre < 100, str(pre))

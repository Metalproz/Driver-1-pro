"""C160 (Strategy 31.10.: traffic rams the parked car at the Havana start): Take a Ride CITY, NIGHT. The player stays parked
for SECS (25); every AI car within 8000 of the start is sampled at ~10 Hz: its lateral offset from the player (perpendicular
to the player's heading) and whether it drives with (+) or against (-) the player's heading. Prints the lateral offsets per
direction (traffic lanes as Driver 1 drives them there), the closest approach and the player's displacement (pushed?)."""
import collections, math, os, struct, time

from runner.session import CARS, CAR_SIZE, AI_REC

CITY = os.environ.get("CITY", "havana")
NIGHT = os.environ.get("NIGHT", "0") == "1"
SECS = float(os.environ.get("SECS", "25"))
SESSION = dict(day="var_polish_chi10_day.lev", night="var_polish_chi10_night.lev", s4=True)


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    raw = s.ram(CARS, 0x100)
    px, py, pz = struct.unpack_from("<3i", raw, 0x18)
    hp = struct.unpack_from("<i", raw, 0xF8)[0] & 4095
    fx, fz = math.sin(hp * math.pi / 2048), math.cos(hp * math.pi / 2048)
    lanes = {1: collections.Counter(), -1: collections.Counter()}
    closest = (1e9, None)
    t0 = time.time()
    while time.time() - t0 < SECS:
        r = s.ram(CARS, CAR_SIZE * 23)
        for i in range(1, 23):
            x, y, z = struct.unpack_from("<3i", r, CAR_SIZE * i + 0x18)
            if (x, z) == (0, 0):
                continue
            dx, dz = x - px, z - pz
            if abs(dx) + abs(dz) > 8000:
                continue
            h = struct.unpack_from("<i", r, CAR_SIZE * i + 0xF8)[0] & 4095
            rel = (h - hp) & 4095
            d = 1 if (rel < 512 or rel > 3584) else (-1 if abs(rel - 2048) < 512 else 0)
            lat = -dx * fz + dz * fx
            if d:
                lanes[d][int(round(lat / 50.0)) * 50] += 1
            dist = math.hypot(dx, dz)
            if dist < closest[0]:
                closest = (dist, (i, round(lat), d, round(dx * fx + dz * fz)))
        time.sleep(0.1)
    q = struct.unpack_from("<3i", s.ram(CARS + 0x18, 12))
    s.record("start", detail="(%d, %d) heading %d" % (px, pz, hp))
    s.record("lanes with", detail=str(sorted(lanes[1].items(), key=lambda kv: -kv[1])[:8]))
    s.record("lanes against", detail=str(sorted(lanes[-1].items(), key=lambda kv: -kv[1])[:8]))
    s.record("closest", detail="dist %.0f (car, lateral, dir, along) %s" % closest)
    moved = abs(q[0] - px) + abs(q[2] - pz)
    s.record("player moved", detail="%d" % moved)
    s.check("parked player not pushed by traffic", moved < 100, str(moved))

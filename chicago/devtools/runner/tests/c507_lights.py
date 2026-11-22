"""C507 r3 (Infrastructure #199 21.11., user probe 56 F9: 'at night, parked cars sometimes switch their lights on shortly after
spawning'). Take a Ride CITY (default havana) at night, then for SECS (default 90) the player drives on (DRIVE=1, the start
heading held, reverse when stuck) or stands (DRIVE=0) while every ~0.15 s all AI records are read: state, +0x17 (bit 0x40 =
Driver 1 night lights on the record), position, wheel speed. A car counts as STANDING when its position is within 8 of where
it was 1 s before and its wheel speed is 0. Event = a standing Driver 2-driven car (record state 10) with bit 0x40 set, or a
standing state-1 record with bit 0x40 (Driver 1 parked). Reported per car: first-seen sample, when the bit was seen, model.
Check: no lit standing car that stood since it was first seen (= a parked spawn) - cars that stopped at a light / node are
listed separately (Driver 2 lights those too unless ctrl STOP_AT_NODE)."""
import math, os, struct, time
from runner import session as _session

ENV = _session.probe_env()
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "havana")
SECS = float(os.environ.get("SECS", "90"))
DRIVE = os.environ.get("DRIVE", "1") == "1"
CAR0, CSZ, REC = 0x8009B0A4, 0x18C, 0x80098950


def snap(s):
    cars = s.ram(CAR0, 23 * CSZ); rec = s.ram(REC, 22 * 0x50); out = {}
    for r in range(22):
        st = rec[r * 0x50 + 1]
        if not st or rec[r * 0x50] != r:
            continue
        b = (r + 1) * CSZ
        x, y, z = struct.unpack_from("<3i", cars, b + 0x18)
        ws = struct.unpack_from("<i", cars, b + 0x104)[0]
        out[r + 1] = dict(st=st, f=rec[r * 0x50 + 0x17], m=rec[r * 0x50 + 0x10], x=x, z=z, ws=ws)
    return out


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if os.environ.get("NIGHT", "1") == "1" else "")); s.wait_world(what=CITY); time.sleep(2)
    if os.environ.get("POSE"):                         # C284 r2 (#199): start at a spot (D1 x,z[,heading deg])
        pp = [float(v) for v in os.environ["POSE"].split(",")]
        s.pose(int(pp[0]), int(pp[1]), math.radians(pp[2]) if len(pp) > 2 else 0.0)
    hist = {}          # car -> list of (t, sample)
    first = {}         # car -> (t, x, z) when this car (this spawn) was first seen
    events = {}
    t0 = time.time(); h = s.car(0)[3]; last = s.pos(); stuck = rev = 0
    while time.time() - t0 < SECS:
        t = time.time() - t0
        cur = snap(s)
        for k, c in cur.items():
            fs = first.get(k)
            if fs is None or math.hypot(c["x"] - fs[1], c["z"] - fs[2]) > 6000 and fs[3] != c["m"]:
                first[k] = fs = (t, c["x"], c["z"], c["m"], True)       # a new spawn in this record
            h_ = hist.setdefault(k, [])
            h_.append((t, c));
            while h_ and t - h_[0][0] > 1.2:
                h_.pop(0)
            still = len(h_) > 3 and t - h_[0][0] > 0.9 and math.hypot(c["x"] - h_[0][1]["x"], c["z"] - h_[0][1]["z"]) < 8 and c["ws"] == 0
            moved_since = math.hypot(c["x"] - fs[1], c["z"] - fs[2]) > 30
            if moved_since and fs[4]:
                first[k] = fs = fs[:4] + (False,)
            if still and (c["f"] & 0x40):
                key = (k, fs[0])
                e = events.setdefault(key, dict(car=k, st=c["st"], m=c["m"], spawn_t=round(fs[0], 1), lit_t=round(t, 1),
                                                parked_since_spawn=fs[4], n=0))
                e["n"] += 1
        for k in list(first):
            if k not in cur:
                first.pop(k); hist.pop(k, None)
        if os.environ.get("FELONY") and int(t * 10) % 30 == 0:   # C284 r2 (#199): keep a felony (Driver 1 cop spawns)
            for k_, b_ in enumerate(int(os.environ["FELONY"]).to_bytes(4, "little")):
                s.d.cmd("write_ram", addr="0x%08X" % (0x80097708 + k_), val=b_)
        if DRIVE:   # simple drive: hold the heading, back up when stuck
            p = s.pos(); mx, mz = p[0] - last[0], p[2] - last[2]; spd = math.hypot(mx, mz); last = p
            stuck = stuck + 1 if spd < 5 else 0
            m = 0xFFFF & ~(1 << _session.BTN["cross"])
            if rev:
                m = 0xFFFF & ~(1 << _session.BTN["square"]); rev -= 1
            elif stuck > 12:
                rev = 10; stuck = 0; h += math.radians(70)
            elif spd > 10:
                err = (math.atan2(mx, mz) - h + math.pi) % (2 * math.pi) - math.pi
                if abs(err) > math.radians(8):
                    m &= ~(1 << _session.BTN["left" if err > 0 else "right"])
            s.d.cmd("set_input", buttons="0x%04X" % m)
        time.sleep(0.12)
    s.release()
    ev = sorted(events.values(), key=lambda e: e["lit_t"])
    parked = [e for e in ev if e["parked_since_spawn"]]
    s.record("lit standing cars", detail="%d events, parked since spawn %d: %s" % (len(ev), len(parked), parked[:12]))
    s.record("other lit standing (stopped in traffic)", detail=str([e for e in ev if not e["parked_since_spawn"]][:12]))
    s.check("no parked spawn with its night lights on", not parked, str(parked[:6]))

"""C208 (user 'd2 cities 39': traffic cars appear already wrecked; few paint colours): Take a Ride CITY (default chicago),
NIGHT=1, drive SECS (90) with the throttle held; ~4 Hz samples of every AI record (state, model, palette) and car (position,
damage +0x17C). DAMAGE=1 (default): every traffic car gets a marker damage (DMG, default 0x3000) once in its life, so a car
that comes back (new spawn or ping-in far away) still carrying damage shows that its old state was kept.
Events per record: 'spawn' = state 0 -> non-zero, 'jump' = still alive but moved > JUMP (6000) in one sample (a teleport /
re-ping). Checks: no spawn / jump arrives with damage (>= 1), palettes of new cars vary (>= 3 distinct when >= 12 events).
Prints the per-model palette histogram (D1: 1..4, D2 cities: 1..5)."""
import collections, os, struct, time

from runner.session import CARS, CAR_SIZE, AI_REC

SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
CITY = os.environ.get("CITY", "chicago")
NIGHT = os.environ.get("NIGHT") == "1"
SECS = float(os.environ.get("SECS", "90"))
DAMAGE = os.environ.get("DAMAGE", "1") == "1"
DMG = int(os.environ.get("DMG", "0x3000"), 0)
JUMP = int(os.environ.get("JUMP", "6000"))


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    prev = {}                      # record -> (state, x, z, life id)
    marked = set()                 # life ids that got the marker damage
    life = collections.Counter()
    events = []                    # (t, kind, rec, model, palette, damage, state)
    t0 = time.time()

    fprev = [None]

    def sample(_s):
        fc = s.word(0x800970D8)
        df = (fc - fprev[0]) & 0xFFFFFFFF if fprev[0] is not None else 0
        fprev[0] = fc
        rec = s.ram(AI_REC, 0x50 * 22)
        cars = s.ram(CARS + CAR_SIZE, CAR_SIZE * 22)
        for i in range(22):
            st, nm, model, pal = rec[i * 0x50 + 1], rec[i * 0x50 + 5], rec[i * 0x50 + 0x10], rec[i * 0x50 + 0x11]
            x, _, z = struct.unpack_from("<3i", cars, i * CAR_SIZE + 0x18)
            dmg = struct.unpack_from("<H", cars, i * CAR_SIZE + 0x17C)[0]
            p = prev.get(i)
            kind, dist = None, 0
            if st and (p is None or p[0] == 0):
                kind = "spawn"
            elif st and p and abs(x - p[1]) + abs(z - p[2]) > JUMP * max(1, df // 8):
                kind, dist = "jump", abs(x - p[1]) + abs(z - p[2])
            if kind:
                life[i] += 1
                events.append((round(time.time() - t0, 1), kind, i, model, pal, dmg, st, dist, df))
            prev[i] = (st, x, z)
            lid = (i, life[i])
            if DAMAGE and st in (2, 3, 10) and nm == 0 and model != 1 and lid not in marked and dmg == 0:
                a = CARS + CAR_SIZE * (i + 1) + 0x17C
                w = s.word(a)
                s.d.cmd("write_ram", addr="0x%08X" % a, val=DMG & 0xFF)
                s.d.cmd("write_ram", addr="0x%08X" % (a + 1), val=(DMG >> 8) & 0xFF)
                marked.add(lid)
        return False

    sample(s)
    s.drive(SECS, s.car(0)[3], on_tick=sample)
    s.screenshot("end")
    first = [e for e in events if e[0] > 1.0]          # the level's own first cars are not 'arrivals'
    bad = [e for e in first if e[5] != 0 and e[3] != 1 and e[6] in (1, 2, 3, 10)]   # traffic only (cops are D1 pursuit)
    hist = collections.defaultdict(collections.Counter)
    for e in first:
        hist[e[3]][e[4]] += 1
    s.record("events", detail="%d arrivals (%d spawn, %d jump); with damage: %d" % (
        len(first), sum(e[1] == "spawn" for e in first), sum(e[1] == "jump" for e in first), len(bad)))
    for e in bad[:12]:
        s.record("damaged arrival", ok=False, detail="t %.1f %s rec %d model %d pal %d dmg %#x state %d dist %d frames %d" % e)
    s.record("palettes", detail="; ".join("model %d: %s" % (m, dict(sorted(c.items()))) for m, c in sorted(hist.items())))
    (s.dir / "c208_events.txt").write_text("\n".join("%s %s rec %d model %d pal %d dmg %#x st %d dist %d frames %d" % e for e in events))
    s.check("no arrival carries old damage", not bad, "%d of %d" % (len(bad), len(first)))
    pals = {e[4] for e in first if e[3] != 1}
    s.check("palettes vary", len(first) < 12 or len(pals) >= 3, "distinct %s over %d arrivals" % (sorted(pals), len(first)))
    s.check("alive", s.alive(2.0))

"""C193: contact events from a run's game.log (plugin test aid CHI_C193_LOG=1, 'C193C f i j dvi dvj side' lines).

    python c193_events.py RUNDIR_or_game.log [...]

An event = one pair of cars close (centres < 1300) over consecutive frames (gap <= 2); its sling = the biggest horizontal
velocity change of either car while close. Prints per run: events, sling percentiles, the share of weak events (< 60k /
< 150k) overall and by where the other car sat (front / right / rear / left of car i), and the player's events."""
import os, sys


def events(path):
    if os.path.isdir(path):
        path = os.path.join(path, "game.log")
    ev, open_ = [], {}
    for line in open(path, errors="replace"):
        if "C193C " not in line:
            continue
        p = line.split("C193C ", 1)[1].split()
        f, i, j, a, b, side = int(p[0][1:]), int(p[1]), int(p[2]), int(p[3]), int(p[4]), int(p[5])
        k = (i, j)
        e = open_.get(k)
        if e and f - e["last"] <= 2 and f >= e["last"]:
            e["last"] = f; e["sling"] = max(e["sling"], a, b)
        else:
            if e:
                ev.append(e)
            open_[k] = dict(pair=k, first=f, last=f, sling=max(a, b), side=side)
    ev += open_.values()
    return [e for e in ev if e["last"] > e["first"]]          # at least two frames close


def pct(v, q):
    return v[min(len(v) - 1, int(q * (len(v) - 1)))] if v else -1


for arg in sys.argv[1:]:
    ev = events(arg)
    s = sorted(e["sling"] for e in ev)
    print("%s: %d events, sling p10 %dk p25 %dk p50 %dk p90 %dk, weak <60k %.0f %% <150k %.0f %%" % (
        os.path.basename(arg.rstrip("/\\")), len(ev), pct(s, .1) // 1000, pct(s, .25) // 1000, pct(s, .5) // 1000, pct(s, .9) // 1000,
        100.0 * sum(x < 60000 for x in s) / max(len(s), 1), 100.0 * sum(x < 150000 for x in s) / max(len(s), 1)))
    for side, nm in enumerate(("front", "right", "rear", "left")):
        v = sorted(e["sling"] for e in ev if e["side"] == side)
        print("   %-5s %4d events p25 %4dk p50 %4dk weak<60k %3.0f %%" % (nm, len(v), pct(v, .25) // 1000, pct(v, .5) // 1000,
                                                                     100.0 * sum(x < 60000 for x in v) / max(len(v), 1)))
    v = sorted(e["sling"] for e in ev if 0 in e["pair"])
    print("   player %d events p25 %dk p50 %dk weak<60k %.0f %%" % (len(v), pct(v, .25) // 1000, pct(v, .5) // 1000,
                                                                   100.0 * sum(x < 60000 for x in v) / max(len(v), 1)))

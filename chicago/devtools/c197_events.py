"""C197: per-frame safety events of a run's game.log (plugin test aid CHI_C197_LOG=1: 'C197J / C197G / C197O / C197S' lines).

    python c197_events.py RUNDIR_or_game.log [...]

Prints per run: frames covered, the biggest one-frame move (respawns > 20000 excluded), top horizontal / upward speed, and
the counts + first examples of: vertical snaps (C197Y), one-frame moves > 1200 of a moving car (tunnelling risk; far beyond its speed = a placement), a car centre > 400 below its own ground points
(fell through), a car off the map."""
import os, sys


def summary(path):
    if os.path.isdir(path):
        path = os.path.join(path, "game.log")
    j, g, o, s, y = [], [], [], [], []
    for line in open(path, errors="replace"):
        for tag, lst in (("C197J ", j), ("C197G ", g), ("C197O ", o), ("C197S ", s), ("C197Y ", y)):
            if tag in line:
                lst.append([int(v.lstrip("f")) for v in line.split(tag, 1)[1].split()])
    if not s:
        return "%s: no C197 lines" % path
    # a move far beyond the car's own speed (one frame covers ~speed / 4096) = a placement / respawn (C129 Driver 2 ping-in,
    # Driver 1 respawn), not a flight
    place = [r for r in j if r[2] > 3 * r[3] / 4096 + 300]
    j = [r for r in j if r[2] <= 3 * r[3] / 4096 + 300]
    frames = (s[-1][0] - s[0][0] + 300) if s else 0
    md = max(r[1] for r in s); mh = max(r[2] for r in s); mu = max(r[3] for r in s)
    gc = sorted({r[1] for r in g}); oc = sorted({r[1] for r in o})
    out = ["%s: ~%d frames, max one-frame move %d, max horizontal speed %d, max upward %d" % (
        os.path.basename(os.path.dirname(path)), frames, md, mh, mu),
        "   moves > 1200: %d %s (+ %d placements)" % (len(j), [tuple(r) for r in sorted(j, key=lambda r: -r[2])[:5]], len(place)),
        "   below ground (> 400): %d frames, cars %s %s" % (len(g), gc, [tuple(r) for r in g[:4]]),
        "   off the map: %d frames, cars %s %s" % (len(o), oc, [tuple(r) for r in o[:4]]),
        "   vertical snaps (|dy| > 3 |vy| / 4096 + 300 in a frame): %d %s" % (len(y), [tuple(r) for r in sorted(y, key=lambda r: -abs(r[2]))[:5]])]
    return "\n".join(out)


def verdict(path, flight=1200):
    """(ok, text) for a run: no flight move > `flight` in a frame (1200; C252 PING PONG ULTRA = 2 x the sling: 2400), nobody
    below its ground or off the map (runner checks)."""
    if os.path.isdir(path):
        path = os.path.join(path, "game.log")
    j, g, o = [], 0, 0
    for line in open(path, errors="replace"):
        if "C197J " in line:
            r = [int(v.lstrip("f")) for v in line.split("C197J ", 1)[1].split()]
            if r[2] > flight and r[2] <= 3 * r[3] / 4096 + 300:
                j.append(r)
        g += "C197G " in line
        o += "C197O " in line
    return not j and not g and not o, "flight moves > %d: %d %s, below ground: %d, off map: %d" % (flight, len(j), j[:3], g, o)


if __name__ == "__main__":
    for p in sys.argv[1:]:
        print(summary(p))

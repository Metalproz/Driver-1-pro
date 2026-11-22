"""c260_stalls.py - C260 stall table from runner c260_route result dirs (Infrastructure #68, 08.11.).

    python c260_stalls.py RUN_DIR [RUN_DIR ...]      (devtest/_out/runner/<time>-c260_route)

Per run: city, C260 on/off, Extra draw, guest seconds, guest FPS, distance, regions visited, area switches,
spool-sync waits (game log 'C260 WAIT' lines, CHI_C260_LOG=1: why 1 = region, 2 = area), frames >= 4 vblanks during
a load ('C260 gap' with spool busy or the area flag), frozen vblanks (sampler), dense reads ('C260 drain') with their
mean / max guest cycles, and the wait / gap positions (D1 x, z; region; cell)."""
import json, re, sys
from pathlib import Path

W = re.compile(r"C260 WAIT f(\d+) vb (\d+) why (\d+) spool (\d+) left (\d+) alf (\d+) area (-?\d+) reg (-?\d+) cell (-?\d+),(-?\d+) dir (-?\d+) xz (-?\d+) (-?\d+)")
G = re.compile(r"C260 gap f(\d+) vb (\d+) gap (\d+) spool (\d+) left (\d+) alf (\d+) area (-?\d+) reg (-?\d+) cell (-?\d+),(-?\d+) xz (-?\d+) (-?\d+)")
D = re.compile(r"C260 drain (\S+) f(\d+) vb (\d+) why (\d+) alf (\d+) sectors (\d+) (?:entries \d+ )?cycles (\d+) chunks (\d+)(.*?) reg")


def one(d: Path):
    res = json.loads((d / "c260.json").read_text())
    log = (d / "game.log").read_text(errors="replace") if (d / "game.log").exists() else ""
    waits = [m.groups() for m in W.finditer(log)]
    gaps = [m.groups() for m in G.finditer(log)]
    load_gaps = [g for g in gaps if g[3] != "0" or g[5] != "0"]
    drains = [m.groups() for m in D.finditer(log)]
    cyc = [int(x[6]) for x in drains]
    return res, waits, gaps, load_gaps, drains, cyc


def main(dirs):
    print("| run | city | C260 | xd | guest s | FPS | dist | regions | area sw | waits (region/area) | load frames >=4 vb (max) | other >=4 vb | frozen vb | drains (mean / max cycles) |")
    print("|---|---|---|---|---|---|---|---|---|---|---|---|---|---|")
    detail = []
    for p in dirs:
        d = Path(p)
        try:
            res, waits, gaps, lg, drains, cyc = one(d)
        except FileNotFoundError:
            continue
        wr = sum(1 for w in waits if int(w[2]) & 1); wa = sum(1 for w in waits if int(w[2]) & 2)
        mx = max([int(g[2]) for g in lg], default=0)
        print("| %s | %s | %s | %s | %s | %s | %s | %s | %s | %d (%d/%d) | %d (%d) | %d | %s | %d (%s / %s) |" % (
            d.name[:15], res["city"], res.get("c260") or "0", "on" if res.get("xdraw") else "off", res["guest_s"],
            res["fps_guest"], res.get("dist"), res["regions"], res["area_switches"], len(waits), wr, wa, len(lg), mx,
            len(gaps) - len(lg), res["frozen_vb"], len(drains), int(sum(cyc) / len(cyc)) if cyc else "-",
            max(cyc) if cyc else "-"))
        for w in waits:
            detail.append("%s %s WAIT why %s reg %s cell %s,%s dir %s area %s left %s at %s %s" % (
                d.name[:15], res["city"], w[2], w[7], w[8], w[9], w[10], w[6], w[4], w[11], w[12]))
        for g in lg:
            detail.append("%s %s GAP %s vb reg %s cell %s,%s left %s alf %s at %s %s" % (
                d.name[:15], res["city"], g[2], g[7], g[8], g[9], g[4], g[5], g[10], g[11]))
    if "-v" in sys.argv or len(detail) <= 40:
        print("\n".join(detail[:200]))


def cross(dirs):
    """runner c260_cross dirs: per run, crossings driven, and the waits / load frames >= 4 vblanks / dense reads in the
    drives' frame ranges (the pose teleports in between are not counted)."""
    print("| run | city | C260 | xd | crossings driven | with a wait | waits (region/area) | load frames >=4 vb (max) | other >=4 vb | drains (mean / max cycles) |")
    print("|---|---|---|---|---|---|---|---|---|---|")
    detail = []
    for p in dirs:
        d = Path(p)
        if not (d / "c260_cross.json").exists():
            continue
        res = json.loads((d / "c260_cross.json").read_text())
        log = (d / "game.log").read_text(errors="replace") if (d / "game.log").exists() else ""
        runs = [r for r in res["runs"] if "f0" in r and r.get("crossed")]

        def inr(f):                                   # the first 30 frames after a pose still load the pose's world
            return next((r for r in runs if r["f0"] + 30 <= f <= r["f1"]), None)
        waits = [(m.groups(), inr(int(m.group(1)))) for m in W.finditer(log)]
        waits = [(g, r) for g, r in waits if r]
        gaps = [(m.groups(), inr(int(m.group(1)))) for m in G.finditer(log)]
        gaps = [(g, r) for g, r in gaps if r]
        drains = [(m.groups(), inr(int(m.group(2)))) for m in D.finditer(log)]
        dfr = {int(g[1]) for g, _ in drains}
        # a load frame: the spool / area flag still busy at its end, or a dense read in it or the step before
        lg = [(g, r) for g, r in gaps if g[3] != "0" or g[5] != "0" or int(g[0]) in dfr or int(g[0]) - 1 in dfr]
        cyc = [int(g[6]) for g, r in drains if r]
        wr = sum(1 for g, _ in waits if int(g[2]) & 1); wa = sum(1 for g, _ in waits if int(g[2]) & 2)
        print("| %s | %s | %s | %s | %d | %d | %d (%d/%d) | %d (%d) | %d | %d (%s / %s) |" % (
            d.name[:15], res["city"], res.get("c260") or "0", "on" if res.get("xdraw") else "off", len(runs),
            len({id(r) for _, r in waits}), len(waits), wr, wa, len(lg), max([int(g[2]) for g, _ in lg], default=0),
            len(gaps) - len(lg), len(cyc), int(sum(cyc) / len(cyc)) if cyc else "-", max(cyc) if cyc else "-"))
        for g, r in waits:
            detail.append("%s %s crossing %d (%d->%d) WAIT why %s reg %s cell %s,%s area %s at %s %s" % (
                d.name[:15], res["city"], r["i"], r["from_reg"], r["to_reg"], g[2], g[7], g[8], g[9], g[6], g[11], g[12]))
        for g, r in lg:
            detail.append("%s %s crossing %d GAP %s vb reg %s cell %s,%s alf %s" % (
                d.name[:15], res["city"], r["i"], g[2], g[7], g[8], g[9], g[5]))
    if "-v" in sys.argv:
        print("\n".join(detail[:300]))


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if not a.startswith("-")]
    if "--cross" in sys.argv:
        cross(args)
    else:
        main(args)

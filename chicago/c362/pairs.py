"""C362 / C363 (Infrastructure #117): ours-vs-Driver 2 crop sheet per city from c363_show runs + REDRIVER2 shots.

    python c362/pairs.py OUT.png R2DIR CITY RUNDIR [RUNDIR ...]

RUNDIR = devtest/_out/runner/<time>-c363_show (its steps.jsonl 'car m<model>' records name the Driver 2 model; m<model>.png
the shot). R2DIR/<city>_m<d2 model>.png = devtest/infra117_r2/tools/r2cars.py. One row per Driver 2 model: ours | D2.
Crops: OURS_BOX / R2_BOX env (x0,y0,x1,y1 of the 1280 x 960 shots)."""
from __future__ import annotations
import json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import sheet

OURS = os.environ.get("OURS_BOX", "160,300,1120,900")
R2 = os.environ.get("R2_BOX", "100,250,1180,880")


def runs(dirs):
    out = {}
    for d in dirs:
        for line in open(os.path.join(d, "steps.jsonl")):
            r = json.loads(line)
            if r.get("step", "").startswith("car m") and r.get("d2") is not None:
                png = os.path.join(d, "m%d.png" % r["model"])
                if os.path.exists(png):
                    out[r["d2"]] = (png, r)
    return out


def main(out, r2dir, city, dirs):
    specs = []
    for d2, (png, r) in sorted(runs(dirs).items()):
        lab = "%s m%d ours (err %s)" % (city, d2, r.get("err"))
        specs += ["%s|%s|%s" % (lab, png, OURS)]
        rp = os.path.join(r2dir, "%s_m%d.png" % (city, d2))
        if os.path.exists(rp):
            specs += ["%s m%d Driver 2|%s|%s" % (city, d2, rp, R2)]
        specs.append("--row")
    sheet.main(out, specs)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:])

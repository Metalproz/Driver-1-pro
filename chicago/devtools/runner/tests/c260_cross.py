"""C260 (Infrastructure #68, 08.11.): drive through the area-switch crossings where Driver 1's spool-sync wait can stop
the game. CROSS = a JSON list from the offline stall model (scratchpad amap.py --cross: every street crossing of a
region edge where a switch fires inside the 6-cell wait guard, with a straight street approach: start / cross D1 x, z,
heading). Per crossing (MAX, OFFSET pick a slice): pose at the start (a teleport, 8-20 cells before the edge; its loads
are not counted), then DRIVE through the crossing at full throttle (the loads that matter come from driving) until 4
cells past it or 14 s. The game frame range of every drive is recorded; c260_stalls.py --cross counts the
'C260 WAIT' / 'C260 gap' / 'C260 drain' lines (CHI_C260_LOG=1) inside those ranges.
Env as c260_route (CITY, NIGHT, PROBE, LEV_DAY / LEV_NIGHT, RUNNER_XDRAW, RUNNER_UNCAP)."""
import json, math, os, time
from pathlib import Path
from runner import session as _session

CITY = os.environ.get("CITY", "chicago")
_PENV = {}
if os.environ.get("PROBE"):
    _PENV = dict(json.load(open(Path(__file__).resolve().parents[4] / "probes.json"))[os.environ["PROBE"]].get("env", {}))
SESSION = dict(day=os.environ.get("LEV_DAY", "var_infra59_chi16_day.lev"),
               night=os.environ.get("LEV_NIGHT", "var_infra59_chi16_night.lev"), s4=True,
               dev_mode=os.environ.get("DEV", "1") == "1", env={**_PENV})
FC, INV, REG, AREA = 0x800970D8, 0x8009681C, 0x8009732C, 0x800972C0


def run(s):
    cross = json.load(open(os.environ["CROSS"]))
    off, mx = int(os.environ.get("OFFSET", "0")), int(os.environ.get("MAX", "25"))
    cross = cross[off:off + mx]
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if os.environ.get("NIGHT") == "1" else "")); s.wait_world(what="start")
    s.poke32(INV, 1)
    out = []
    for i, c in enumerate(cross):
        rec = {"i": off + i, "from_reg": c["from_reg"], "to_reg": c["to_reg"], "cross": c["cross"]}
        n0 = len(s.steps)
        try:
            s.pose(int(c["start"][0]), int(c["start"][1]), c["heading"], settle=1.0)
        except Exception as e:                        # StepFailed (area not loadable by a pose) etc.
            rec["skip"] = str(e)[:80]; out.append(rec); continue
        if any("re-posed" in str(e.get("detail", "")) for e in s.steps[n0:]):
            rec["skip"] = "start not on the street level (re-posed)"; out.append(rec); continue   # under a deck / on a ledge
        sx, sz = math.sin(c["heading"]), math.cos(c["heading"])
        cx, cz = c["cross"]

        def past(se):
            p = se.pos()
            return (p[0] - cx) * sx + (p[2] - cz) * sz > 12000
        rec["f0"] = s.word(FC)
        s.drive(14.0, c["heading"], on_tick=past)
        rec["f1"] = s.word(FC)
        if rec["f1"] - rec["f0"] < 10:                # the game left the level (wrecked / drowned / a menu): stop here
            rec["lost"] = True; out.append(rec)
            s.record("cross", ok=False, detail="%d: no game frames during the drive, stopping (OFFSET=%d continues)" % (off + i, off + i + 1))
            break
        p = s.pos()
        rec["crossed"] = (p[0] - cx) * sx + (p[2] - cz) * sz > 0
        rec["reg_end"], rec["area_end"] = s.word(REG), s.word(AREA)
        out.append(rec)
        s.record("cross", detail="%d %d->%d crossed %s frames %s-%s" % (off + i, c["from_reg"], c["to_reg"], rec["crossed"],
                                                                        rec["f0"], rec["f1"]))
    (s.dir / "c260_cross.json").write_text(json.dumps({"city": CITY, "c260": os.environ.get("CHI_C260", ""),
                                                        "xdraw": os.environ.get("RUNNER_XDRAW", ""), "lev": SESSION["day"],
                                                        "runs": out}, indent=0), encoding="utf-8")
    s.check("crossed_some", sum(1 for r in out if r.get("crossed")) > 0)
    s.check("alive", s.alive())

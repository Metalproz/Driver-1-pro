"""scratch (Infrastructure #7, C179): savestate slot 6 standing at Chicago's dense spot (fps_drop_2), Uncap 300."""
import json, time
from pathlib import Path
SPOTS = json.load(open(Path(__file__).resolve().parents[2] / "spots.json"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, start=tuple(SPOTS["fps_drop_2"]["d2"]))


def run(s):
    s.menu("take_a_ride/chicago/car=0"); s.wait_world(what="start"); time.sleep(5)
    r = s.d.cmd("savestate", op="save", slot=6); time.sleep(1)
    s.record("state", detail=str(r)[:200])

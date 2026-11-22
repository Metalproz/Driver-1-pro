"""C198 Beetle variant parity at the VRAM level: Take a Ride in each of CITIES (default all 8 + newtown; NIGHT=1 = night),
stand WAIT s, then the debug command beetle_vram: Beetle's VRAM read back (its resolve to native, centre sub-sample)
against the software VRAM (the CPU authority in the Beetle variant), word for word over the whole VRAM (diff count,
per-channel delta classes, bbox); PNGs (beetle / sw / diff) for PNG=1. Needs the variant on, e.g.
CHI_FEATURES_ON=psx.enhancement.gpu-renderer:gpu-renderer:scale=1|variant=beetle (or DT_RENDERER=vulkan-beetle).
At 1x a difference is a raster-rule mismatch (UV exactness, line rule, edges); at 2x+ also the resolve's sub-sample."""
import json, os, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from city_switch import quit_to_menu, menu_again  # noqa: E402

SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
ALL = ["miami", "frisco", "la", "ny", "newtown", "chicago", "havana", "vegas", "rio"]


def run(s):
    cities = [c for c in os.environ.get("CITIES", ",".join(ALL)).split(",") if c]
    night = os.environ.get("NIGHT") == "1"
    png = os.environ.get("PNG") == "1"
    res, prev = {}, None
    for c in cities:
        if prev is None:
            s.menu("take_a_ride/%s%s" % (c, "/night" if night else ""))
        else:
            quit_to_menu(s)
            if night:
                os.environ["WX2"] = "1"
            menu_again(s, prev, c)
        s.wait_world(what="start %s" % c)
        time.sleep(float(os.environ.get("WAIT", "3")))
        tag = "%s%s" % (c, "_night" if night else "")
        args = {"path": str(s.dir / tag)} if png else {}
        try:
            r = s.d.cmd("beetle_vram", **args)
            r.pop("id", None)
        except Exception as e:
            r = {"error": str(e)[:160]}
        res[tag] = r
        s.record("vram", ok="error" not in r, detail="%s %s" % (tag, json.dumps(r)[:400]))
        s.check("%s alive" % tag, s.alive())
        prev = c
    (s.dir / "beetle_vram.json").write_text(json.dumps(res, indent=1), encoding="utf-8")

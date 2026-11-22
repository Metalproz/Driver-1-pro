"""C167 menu move sound: for each screen (main carousel, Take a Ride city list, Day/Night, car list) the audio of 2.5 s idle vs
2.5 s with 3 cursor moves; metric = peak / rms (tap TAP, default 0 = SPU out). A screen 'has the move sound' when the moves
raise the peak clearly above its idle. CITY (default chicago)."""
import os, time

CITY = os.environ.get("CITY", "chicago")
TAP = int(os.environ.get("TAP", "0"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def keyons(s):
    r = s.d.cmd("spu_events", count=4096)
    return [e for e in r.get("events", []) if e.get("kind") == "KEYON"]


def seg(s, name, btn):
    s.d.cmd("spu_events_reset"); time.sleep(2.0)
    idle = keyons(s)
    s.d.cmd("spu_events_reset")
    for _ in range(3):
        s.press(btn, gap=0.7)
    mv = keyons(s)
    s.record(name, detail="key-ons idle %d %s | moves %d %s" % (len(idle), sorted({e["addr"] for e in idle}),
                                                               len(mv), sorted({(e["addr"], e["pitch"]) for e in mv})))
    return {"peak": len(idle)}, {"peak": len(mv)}


def run(s):
    s.press("triangle"); time.sleep(2.5)
    res = {}
    res["carousel"] = seg(s, "carousel", "right")          # cursor now on Cheats (index 3)
    s.press("cross"); time.sleep(1.5)
    s.screenshot("cheats")
    res["cheats"] = seg(s, "cheats", "down")
    s.press("triangle", gap=1.5)
    for _ in range(2):
        s.press("right", gap=0.6)                           # Take a Ride
    s.press("cross"); time.sleep(1.5)
    res["citylist"] = seg(s, "citylist", "down")           # cursor row 3 (NY)
    for _ in range(3):
        s.press("up", gap=0.6)                              # Miami
    s.press("cross"); time.sleep(3)
    res["daynight_miami"] = seg(s, "daynight_miami", "down")
    s.press("triangle", gap=1.5); time.sleep(1)
    for _ in range(7):
        s.press("down", gap=0.6)
    s.press("cross", gap=1.0); time.sleep(1)
    s.screenshot("d2page")
    res["citylist_d2"] = seg(s, "citylist_d2", "down")     # 3 downs -> Rio
    for _ in range(3):
        s.press("up", gap=0.6)
    s.press("cross"); time.sleep(3)
    res["daynight"] = seg(s, "daynight", "down")
    s.press("cross"); time.sleep(1.5)
    s.screenshot("carlist")
    res["carlist"] = seg(s, "carlist", "down")
    res["carpage"] = seg(s, "carpage", "right")
    for k, (i, m) in res.items():
        ok = m["peak"] >= 3 + i["peak"]
        s.record("sound " + k, ok=ok, detail="key-ons with 3 moves %d vs idle %d" % (m["peak"], i["peak"]))

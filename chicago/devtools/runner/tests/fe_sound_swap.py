"""d2 cities 14 bug (user 01.11.): after Chicago -> Miami -> back to the menu, menu actions play car sounds (engine hum on
'Take a Ride', a horn elsewhere). Clean boot: key-on addresses + SPU bytes (md5 of 512 B) for a carousel move and the Take a
Ride select; then Take a Ride CITY1 (car CAR) -> quit -> CITY2 -> quit -> the same actions. Checks: same sample addresses and
the same SPU bytes there as on the clean boot. Also records the bank 0 table (0x800BCA74, 32 entries) both times."""
import hashlib, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from city_switch import quit_to_menu, menu_again

CITY1 = os.environ.get("CITY1", "chicago")
CITY2 = os.environ.get("CITY2", "miami")
CAR = int(os.environ.get("CAR", "2"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def keyons(s):
    r = s.d.cmd("spu_events", count=4096)
    return sorted({int(e["addr"], 16) if isinstance(e["addr"], str) else e["addr"] for e in r.get("events", []) if e.get("kind") == "KEYON"})


def spu_md5(s, a):
    r = s.d.cmd("spu_ram", addr=a, len=512)
    return hashlib.md5(bytes.fromhex(r.get("hex", ""))).hexdigest()[:8]


def probe(s, tag):
    out = {}
    s.d.cmd("spu_events_reset"); s.press("right", gap=0.8); out["move"] = keyons(s)
    s.press("left", gap=0.8)
    s.d.cmd("spu_events_reset"); s.press("cross", gap=1.2); out["select"] = keyons(s)   # Take a Ride (carousel index 2)
    s.press("triangle", gap=1.2)
    tab = s.ram(0x800BCA74, 16 * 32)
    sums = {k: [(hex(a), spu_md5(s, a)) for a in v] for k, v in out.items()}
    s.record(tag, detail="%s | tab %s" % (sums, hashlib.md5(tab).hexdigest()[:8]))
    return sums


def run(s):
    s.press("triangle"); time.sleep(2.5)
    for _ in range(2): s.press("right", gap=0.6)            # carousel on Take a Ride
    a = probe(s, "clean")
    for _ in range(2): s.press("left", gap=0.6)             # carousel back where Session.menu expects it
    s.menu("take_a_ride/%s/wx=%s/car=%d" % (CITY1, os.environ.get("WX1", "0"), CAR)) if CITY1 in ("chicago", "havana", "vegas", "rio") else s.menu("take_a_ride/" + CITY1)
    s.wait_world(what=CITY1); time.sleep(4)
    quit_to_menu(s)
    menu_again(s, CITY1, CITY2)
    s.wait_for(s.in_level, 120, CITY2); time.sleep(5)
    quit_to_menu(s)
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    mark = len(open(logs[-1], errors="replace").read())
    if os.environ.get("HOVER", "1") == "1":                 # the user's menu: the city list's page 2 (CITY word -> 3)
        s.press("triangle"); time.sleep(2); s.press("cross"); time.sleep(1.5)
        for _ in range(7): s.press("down", gap=0.6)
        s.press("cross", gap=1.5); time.sleep(4)
        s.press("triangle", gap=1.5)
    s.press("triangle"); time.sleep(2.5)
    b = probe(s, "after")
    menu_log = open(logs[-1], errors="replace").read()[mark:]
    r36 = [l for l in menu_log.splitlines() if "R36" in l or "C137" in l]
    s.check("no car-sound writes while in the menu", not r36, str(r36[:3]))
    s.check("menu sounds unchanged after %s -> %s" % (CITY1, CITY2), a == b, "clean %s / after %s" % (a, b))

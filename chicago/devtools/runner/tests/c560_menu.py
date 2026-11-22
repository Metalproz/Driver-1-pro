"""C560 / C562 (Infrastructure #189, 20.11.): the car list is the same for every map (CHI_C560=1) and the start-point screen
follows the car (CHI_C562=1). Free Ride CITY (default desert: it hid Rio before), reading the Day/Night screen's drawn list
(the overlay's own list pointer 0x801C4B1C / 20, as c177_ownname): screen 1 = the ten city groups Miami .. Rio (no map-own
group), the top group's cars (no 'Own car' row, names only), the car's cross -> the start-point rows ('Default Spawn' + the
map's three), triangle back to the cars and forward again, row SPAWN (default 2) starts the game. Screenshots of each screen."""
import os, re, time

CITY = os.environ.get("CITY", "desert")
SPAWN = int(os.environ.get("SPAWN", "2"))
SESSION = dict(day="var_m55_chi_day.lev", night="var_m55_chi_night.lev", s4=True, env={"CHI_C560": "1", "CHI_C562": "1"})
D1ROWS = {"miami": 0, "frisco": 1, "la": 2, "ny": 3, "newtown": 4, "interview": 5, "desert": 6}
D2ROWS = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}
GROUPS = ["Miami", "San Francisco", "Los Angeles", "New York", "Newtown", "Interview", "Chicago", "Havana", "Las Vegas", "Rio"]


def cstr(s, a):
    if not a or (a >> 24) not in (0x80, 0x9F, 0x00):
        return ""
    return s.ram(a, 48).split(b"\0")[0].decode("latin1")


def dn_list(s):
    hi, lo = s.word(0x801C4B1C) & 0xFFFF, s.word(0x801C4B20) & 0xFFFF
    base = ((hi << 16) + (lo - 0x10000 if lo & 0x8000 else lo)) & 0xFFFFFFFF
    out = []
    for r in range(16):
        w = [s.word(base + 16 * r + 4 * k) for k in range(4)]
        if w[0] == 0xFFFFFFFF or not w[2]:
            break
        out.append(cstr(s, w[2]))
    return out


def run(s):
    s.press("triangle"); time.sleep(2)
    s.main_to(5)
    s.fe_press("cross"); time.sleep(1.5)
    s.wait_city_list()
    if CITY in D2ROWS:
        s.cursor_to(7, "Driver 2 cities")
        title = s.word(0x9F0821D8)
        s.fe_press("cross", gap=1.0); time.sleep(1)
        t0 = time.time()
        while time.time() - t0 < 10 and s.word(0x9F0821D8) == title:
            time.sleep(0.2)
        s.cursor_to(D2ROWS[CITY], CITY)
    else:
        s.cursor_to(D1ROWS[CITY], CITY)
    s.fe_press("cross"); time.sleep(3)
    if CITY not in ("newtown", "interview", "desert"):
        s.fe_press("cross"); time.sleep(2)              # Day -> the groups
    time.sleep(1.5)
    g = dn_list(s)
    s.record("groups", detail=str(g))
    s.check("one group list for every map: %s" % ", ".join(GROUPS), g[:10] == GROUPS, str(g))
    s.screenshot("groups_%s" % CITY)
    s.fe_press("cross", gap=1.5); time.sleep(1.0)       # Miami's cars
    c = dn_list(s)
    s.record("Miami cars", detail=str(c))
    s.check("names only (no 'Own car' row), Miami's own Buick on top", c and c[0] == "1970 Buick Skylark" and not any("Own car" in x for x in c), str(c))
    s.screenshot("cars_%s" % CITY)
    s.fe_press("cross", gap=1.5); time.sleep(1.0)       # the Buick -> the start points
    p = dn_list(s)
    s.record("start points", detail=str(p))
    s.check("start-point screen: Default Spawn + 3", len(p) >= 5 and p[0] == "Default Spawn" and p[-1] == "Choose where to start", str(p))
    s.screenshot("spawn_%s" % CITY)
    s.fe_press("triangle", gap=1.5); time.sleep(1.0)
    b = dn_list(s)
    s.check("triangle: back to the cars", b == c, str(b))
    s.fe_press("cross", gap=1.5); time.sleep(1.0)
    s.check("cross: the start points again", dn_list(s) == p, str(dn_list(s)))
    for _ in range(SPAWN - 1):
        s.fe_press("down", gap=0.5)
    s.fe_press("cross")
    s.wait_for(s.in_level, 120, "in level")
    s.wait_world(what="start")
    x, y, z, h, _d = s.car(0)
    s.record("start", detail="(%d, %d, %d) row %d" % (x, y, z, SPAWN))
    time.sleep(2)
    s.screenshot("start_%s" % CITY)

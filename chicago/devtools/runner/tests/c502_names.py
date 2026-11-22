"""C502 (Infrastructure #172, 18.11.): the car select's names (package switch CHI_C502=1 = design/previews/car_names_c502.json over
car_names.json). Take a Ride CITY (default chicago) -> Day -> the car groups screen; for every group: cross -> screenshot of the
group's car list (page 1; 'right' = the next 10 when the group has more) -> triangle back -> down. Records the package's index.bin
names per group (assets/cars/index.bin, 48-byte names) so the shots can be checked against them. Needs CHI_CARPACKS."""
import glob, os, struct, time

CITY = os.environ.get("CITY", "chicago")
SESSION = dict(day="var_polish_cheats6_day.lev", night="var_polish_cheats6_night.lev", s4=True)


def index_names(s):
    idx = glob.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / "cars" / "index.bin"))
    b = open(idx[0], "rb").read() if idx else b""
    n = struct.unpack_from("<I", b, 4)[0] if len(b) >= 8 else 0
    return [b[8 + 84 * i + 32: 8 + 84 * i + 80].split(b"\0")[0].decode("latin-1") for i in range(n)]


def run(s):
    names = index_names(s)
    s.record("index names", detail=" | ".join(names))
    s.check("every name fits 30 characters", all(len(n) <= 30 for n in names), str([n for n in names if len(n) > 30]))
    bad = set("'\"<>#%*;_@[]&")
    s.check("no unsafe characters", not any(set(n) & bad for n in names), str([n for n in names if set(n) & bad]))
    s.press("triangle"); time.sleep(2)
    s.main_to(5); s.fe_press("cross"); time.sleep(1.5); s.wait_city_list()
    d2rows = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}
    s.cursor_to(7, CITY); s.fe_press("cross", gap=1.0); time.sleep(2)
    s.cursor_to(d2rows[CITY], CITY); s.fe_press("cross"); time.sleep(3)
    s.fe_press("cross"); time.sleep(2)                     # Day -> the car groups screen
    groups = s.car_groups(CITY)
    s.record("groups", detail=str([(g, c, len(l)) for g, c, l in groups]))
    s.screenshot("groups")
    for k in range(len(groups)):                       # back (triangle) puts the cursor on the top group: k downs
        for _ in range(k if k else 0):
            s.fe_press("down", gap=0.5)
        s.fe_press("cross", gap=1.0); time.sleep(0.5)
        n = len(groups[k][2])
        for j in range(0, n, 3):                           # the list shows the rows round the cursor: a shot every 3 rows
            s.screenshot("g%02d_r%02d" % (k, j))
            for _ in range(min(3, n - 1 - j)):
                s.fe_press("down", gap=0.4)
        s.fe_press("triangle", gap=1.0); time.sleep(0.5)
    s.check("still in the menu", not s.in_level())

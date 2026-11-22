"""C177 own-car row name (user 01.11.: Miami's first row said "Own car"; like C161 in the D2 cities it must name the car):
Take a Ride CITY (Driver 1 map) -> Day -> the groups -> the own group: the drawn rows (the Day/Night list the plugin points
the overlay at, lui / addiu 0x801C4B1C / 20) are read back; row 0 must be the index name of that map's model-5 pack (the
own car, choice 0) and that pack must not be listed a second time."""
import glob, os, struct, time

CITY = os.environ.get("CITY", "miami")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
D1 = {"miami": 0, "frisco": 1, "la": 2, "ny": 3, "newtown": 4}


def cstr(s, a):
    out = b""
    while len(out) < 64:
        w = s.ram(a + len(out), 4)
        out += w
        if b"\0" in w:
            break
    return out.split(b"\0")[0].decode("latin-1")


def rows(s):
    hi, lo = s.word(0x801C4B1C) & 0xFFFF, s.word(0x801C4B20) & 0xFFFF
    lst = ((hi << 16) + (lo - 0x10000 if lo & 0x8000 else lo)) & 0xFFFFFFFF
    out = []
    for r in range(14):
        y, lab = s.word(lst + 16 * r), s.word(lst + 16 * r + 8)
        if y == 0xFFFFFFFF or not lab:
            break
        out.append(cstr(s, lab))
    return out


def run(s):
    idx = glob.glob(str(s.copy_dir / "**" / "assets" / "cars" / "index.bin"), recursive=True)[0]
    b = open(idx, "rb").read()
    n = struct.unpack_from("<I", b, 4)[0]
    own = [b[40 + 84 * i: 88 + 84 * i].split(b"\0")[0].decode("latin-1") for i in range(n)
           if tuple(b[8 + 84 * i + 80: 8 + 84 * i + 82]) == (1, D1[CITY]) and b[8 + 84 * i + 82] == 5 and not b[8 + 84 * i + 83] & 0x40]
    s.press("triangle"); time.sleep(2)
    for k in ["right"] * 5 + ["cross"]:
        s.press(k)
    time.sleep(1.5)
    for _ in range(D1[CITY]):
        s.press("down", gap=0.6)
    s.press("cross"); time.sleep(3)
    if CITY != "newtown":
        s.press("cross"); time.sleep(1.5)                  # Day -> the groups (Newtown opens on them)
    else:
        time.sleep(1.5)
    s.press("cross"); time.sleep(1.5)                      # the own group (the cursor starts on it)
    r = rows(s)
    s.record("rows", detail="%s: %s (index own %s)" % (CITY, r, own))
    s.screenshot("own_group")
    s.check("own-car row named like its index row", bool(own) and r and r[0] == own[0], "%s vs %s" % (r[:1], own))
    s.check("own car not listed twice", bool(own) and r.count(own[0]) == 1, str(r))

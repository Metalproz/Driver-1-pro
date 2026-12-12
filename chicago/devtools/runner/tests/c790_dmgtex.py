"""C790 (Infrastructure #309, user snap 20261203-234102 probe 70: Rio M37 own car, garbled damaged rear panel): Take a Ride
CITY with the city's own car (CAR 0 = player choice 0), every damage zone set to ZONE (default 1100 = damage level 1, test
aid in the test copy only), then a bump into the scenery (DentCar recomputes every polygon from the zones; the bumped zone
goes higher) -> frames from behind (default camera), the side (L2) and the front (L2 + R2 look back), and the player's
per-polygon offsets 0x800B08B8 recomputed from the zones + the package's dmg_levels.bin row (as c176_dmgrule).
Package switch CHI_C790=1 = the fix (dmg_levels.bin player rows checked against the car pages).
Env: CITY (rio), CAR (0), ZONE (1100) or ZONES (6 values), TAG (file prefix)."""
import glob, math, os, struct, time

CITY = os.environ.get("CITY", "rio")
CAR = int(os.environ.get("CAR", "0"))
ZONE = int(os.environ.get("ZONE", "1100"))
ZONES = [int(v) for v in os.environ.get("ZONES", ",".join([str(ZONE)] * 6)).split(",")]   # per zone (Rio own car: lights in zones 3 + 4)
TAG = os.environ.get("TAG", "c790")
SESSION = dict(day=os.environ.get("DAY", "var_p70_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_p70_chi_night.lev"), s4=True)
CAR0 = 0x8009B0A4
SUB = {"chicago": "", "havana": "havana", "vegas": "vegas", "rio": "rio"}


def zones(s):
    return list(struct.unpack("<6i", s.ram(CAR0 + 0x114, 24)))


def offsets(s, rows):
    clean = s.word(0x800A1AB0)
    npol = struct.unpack("<H", s.ram(clean + 0xE, 2))[0]
    choice = s.word(0x8009683C) & 3
    zt = s.ram(s.word(0x800973D4) + choice * 0x1A4, 0x1A4)
    dmg = zones(s)
    lvl = [0] * npol
    for z in range(6):
        for j in range(0x46):
            p = zt[z * 0x46 + j]
            if p == 0xFF:
                break
            if p < npol:
                lvl[p] = min(lvl[p] + (dmg[z] >> 10), 2)
    nai = 5 if len(rows) == 2304 else 3
    row = rows[256 * (nai + choice): 256 * (nai + choice) + 256]
    exp = [((row[i] & 3) ^ ((row[i] & 3) | l)) << 6 & 0xFF if l else 0 for i, l in enumerate(lvl)]
    got = list(s.ram(0x800B08B8, npol))
    return dmg, lvl, exp, got, npol, choice


def shots(s, name, n=3):
    out = []
    for k in range(n):
        out.append(s.screenshot("%s_%s_%d" % (TAG, name, k)))
        time.sleep(0.15)
    return out


def run(s):
    rows_f = glob.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / SUB[CITY] / "dmg_levels.bin"))
    rows = open(rows_f[0], "rb").read()
    s.record("rows", detail="%s %d B, CHI_C790=%s" % (rows_f[0], len(rows), os.environ.get("CHI_C790", "")))
    s.menu("take_a_ride/%s/car=%d" % (CITY, CAR)); s.wait_world(what=CITY); time.sleep(3)
    x, y, z, h, _ = s.car(0)
    s.record("start", detail="car 0 at %d %d %d heading %.0f, choice %d" % (x, y, z, math.degrees(h), s.word(0x8009683C) & 3))
    s.screenshot("%s_clean" % TAG)
    bumped = False
    for k in range(8):                                     # poke every zone to level 1, then bump until DentCar ran
        for zi in range(6):
            s.poke32(CAR0 + 0x114 + 4 * zi, ZONES[zi])
        before = zones(s)
        btn = ("cross", "left") if k % 2 == 0 else ("cross", "right")
        s.hold(*btn); time.sleep(2.5 + 0.5 * k); s.release()
        time.sleep(0.3); s.hold("square"); time.sleep(1.2); s.release(); time.sleep(1.0)
        now = zones(s)
        if now != before:
            bumped = True
            s.record("bump", detail="try %d: zones %s -> %s" % (k, before, now))
            break
        s.unsink()
    s.check("a bump ran DentCar", bumped, str(zones(s)))
    # phase 2: the zones back to ZONES2 (default ZONES), then a gentle bump into the same obstacle (short throttle from the
    # reversed stop): DentCar runs again with small added damage, so a zone at 1024 stays at level 1
    z2 = [int(v) for v in os.environ.get("ZONES2", ",".join(map(str, ZONES))).split(",")]
    for k in range(5):
        for zi in range(6):
            s.poke32(CAR0 + 0x114 + 4 * zi, z2[zi])
        before = zones(s)
        s.hold("cross"); time.sleep(0.6 + 0.25 * k); s.release(); time.sleep(1.2)
        now = zones(s)
        if now != before:
            s.record("bump2", detail="try %d: zones %s -> %s" % (k, before, now))
            break
        s.hold("square"); time.sleep(0.4 + 0.2 * k); s.release(); time.sleep(0.8)
    time.sleep(1.5)
    dmg, lvl, exp, got, npol, ch = offsets(s, rows)
    hist = {}
    for v in got:
        hist[v] = hist.get(v, 0) + 1
    bad = [i for i in range(npol) if exp[i] != got[i]]
    s.record("dent", detail="choice %d zones %s levels %s offsets %s mismatches %d" % (ch, dmg, {l: lvl.count(l) for l in set(lvl)}, hist, len(bad)))
    blk = s.word(0x8009339C)                               # the plugin's level block (LTAB): row 0 = player, rows 1..5 = AI
    nai = 5 if len(rows) == 2304 else 3
    if blk:
        live = s.ram(blk, 256 * (nai + 1))
        want = bytes([rows[256 * (nai + ch) + i] & 3 for i in range(256)]) + bytes(r & 3 for r in rows[:256 * nai])
        diff = [k for k in range(len(live)) if live[k] != want[k]]
        s.record("ltab", detail="block %08X: %d of %d bytes differ from the package rows (row 0 %d, AI rows 1-4 %d, row 5 %d = special's)" % (
            blk, len(diff), len(live), sum(1 for k in diff if k < 256), sum(1 for k in diff if 256 <= k < 1280),
            sum(1 for k in diff if k >= 1280)))
    s.check("texture offsets = the package row's rule", not bad, "%d of %d differ %s" % (len(bad), npol, bad[:8]))
    shots(s, "rear")
    s.hold("l2"); time.sleep(0.8); shots(s, "side"); s.release(); time.sleep(0.5)
    s.hold("l2", "r2"); time.sleep(0.8); shots(s, "front"); s.release(); time.sleep(0.5)
    s.hold("r2"); time.sleep(0.8); shots(s, "side_r"); s.release()

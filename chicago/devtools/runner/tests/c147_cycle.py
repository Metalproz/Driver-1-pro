"""C147 (b): Driver 2's palette-cycling neon (plugin colour_cycle_vblank, package colcycle_<variant>.bin from polish_cycle).
CITY (default vegas), NIGHT=1 for night, start START (D2 x,z; default Fremont 172000,682000 as c134_clear). Reads the
package's CYC1 table, then for every entry whose page is loaded (tpageslots 0x800BE4F8) its CLUT row twice 0.6 s apart:
the row must change (rotated entries) while the game runs and must be a permutation of itself (same 16 colours).
Checks: table present, >= 1 entry cycling, rows are permutations, alive. CYCLE=0 (CHI_C147_CYCLE=0): no row changes."""
import glob, os, struct, time

CITY = os.environ.get("CITY", "vegas")
NIGHT = os.environ.get("NIGHT") == "1"
os.environ.setdefault("CHI_START_%s" % CITY.upper(), os.environ.get("START", "172000,682000,0"))
SESSION = dict(day="var_polish_chi8_day.lev", night="var_polish_chi8_night.lev", s4=True)


def row(s, cw):
    hx = s.d.cmd("vram_peek", x=(cw & 63) << 4, y=cw >> 6, w=16, h=1)["hex"]
    return [int(hx[i + 2:i + 4] + hx[i:i + 2], 16) for i in range(0, 64, 4)]


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    time.sleep(2)
    tag = ("xd_" if os.environ.get("RUNNER_XDRAW") else "") + ("night" if NIGHT else "day")
    f = sorted(glob.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / "**" / ("colcycle_%s.bin" % tag)), recursive=True))
    f = [x for x in f if (os.sep + CITY + os.sep) in x] or f
    if not f:
        s.check("package carries colcycle_%s.bin" % tag, False, "none"); return
    b = open(f[0], "rb").read()
    n = struct.unpack_from("<I", b, 4)[0]
    s.record("table", detail="%s: %d entries" % (f[0].split("assets")[-1], n))
    slots = list(s.ram(0x800BE4F8, 16))
    moved, perm, seen = [], True, []
    for i in range(n):
        name = b[8 + 28 * i: 20 + 28 * i].rstrip(b"\0").decode("latin-1")
        page, tex = struct.unpack_from("<2h", b, 20 + 28 * i)
        if page not in slots:
            seen.append((name, page, "not loaded")); continue
        cw = struct.unpack("<H", s.ram(0x80087030 + 2 * (page * 32 + tex), 2))[0]
        r0 = row(s, cw); time.sleep(0.6); r1 = row(s, cw)
        seen.append((name, page, hex(cw), r0 != r1))
        if r0 != r1:
            moved.append(name)
            perm = perm and sorted(r0) == sorted(r1)
    s.record("rows", detail=str(seen)[:600])
    if os.environ.get("CHI_C147_CYCLE") == "0":
        s.check("cycling off: no row changes", not moved, str(moved))
    else:
        s.check("neon CLUT rows cycle", len(moved) >= 1, str(moved))
        s.check("cycled rows keep their colours (rotation)", perm, "")
    s.screenshot("neon")
    s.check("alive", s.alive())

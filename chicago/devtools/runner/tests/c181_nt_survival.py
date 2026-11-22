"""C181 stage 3 Newtown (Infrastructure #9 02.11.): Driving Games -> Survival -> Newtown (page 1 row 4; Day only -> the car
groups open at once) -> CAR (0 = own). Checks: LA's Survival script with CITY 7 (mission 0x66), the start (18000, 7500), the
cop model = the asset's Miami police car (clean[1] in mod memory, tpage 0x80086F30[127] = 0x1E), a model-1 car (cop) near
within SECS, its palette 0. Screenshots: the start, the cop chasing (camera follows the player). SCORE=1: idle until
wrecked, then the game over menu must offer the score (Newtown's own table, stage 4)."""
import os, time

CAR = int(os.environ.get("CAR", "0"))
SECS = float(os.environ.get("SECS", "20"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def run(s):
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 4 + ["cross"]:
        s.press(b)
    time.sleep(1.5)
    for _ in range(4):
        s.press("down", gap=0.5)
    s.press("cross"); time.sleep(2)
    lst = 0x9F082110 + 0xC0
    styles = [s.word(lst + 16 * (r + 1) + 4) & 0xFF for r in range(8)]
    s.record("list", detail="row styles %s" % styles)
    s.check("Survival: Newtown usable, Interview / Desert grey", styles[4] != 3 and styles[5:7] == [3, 3], str(styles))
    for _ in range(4):
        s.press("down", gap=0.6)
    s.press("cross"); time.sleep(2.5)                        # Day only: the car groups open at once
    s._car_pick(CAR, "newtown")
    s.wait_for(s.in_level, 120, "in level (survival newtown)")
    p0 = s.pos()
    s.wait_world(what="newtown")
    m, c = s.word(0x80096808), s.word(0x80096834)
    cl1, tp = s.word(0x800A1AB4), s.word(0x80086F30 + 2 * 126) >> 16
    s.record("game", detail="mission %#x CITY %d start (%d, %d) clean[1] %08X tpage[127] %#x" % (m, c, p0[0], p0[2], cl1, tp))
    s.check("LA's Survival script in Newtown (0x66, CITY 7)", m == 0x66 and c == 7, "%#x %d" % (m, c))
    s.check("start (18000, 7500)", abs(p0[0] - 18000) < 1500 and abs(p0[2] - 7500) < 1500, "%d %d" % (p0[0], p0[2]))
    s.check("cop model = the asset's (mod memory), page 127 -> (896, 256)", cl1 >= 0x9F000000 and tp == 0x1E, "%08X %#x" % (cl1, tp))
    s.screenshot("start")
    v = s.d.vram()                                           # the cop block at VRAM (896, 256) = the asset's texels
    import glob as _g, struct as _st
    blob = open(_g.glob(str(s.copy_dir / "mods/packages/driver.chicago/*/assets/cars/nt_cop.bin"))[0], "rb").read()
    q, n = 12, _st.unpack_from("<I", blob, 8)[0]
    tex = None
    for _ in range(n):
        tag, sz = blob[q:q + 4], _st.unpack_from("<I", blob, q + 4)[0]
        if tag == b"TEXL": tex = blob[q + 8:q + 8 + sz]
        q += 8 + sz + (-sz % 4)
    same = sum(1 for y in range(128) for x in range(64) if int(v[256 + y, 896 + x]) == _st.unpack_from("<H", tex, 128 * y + 2 * x)[0])
    s.record("vram", detail="cop block words matching the asset: %d of 8192" % same)
    s.check("cop textures in VRAM (896, 256)", same > 8000, str(same))
    if os.environ.get("FACE") == "1":                         # turn the player towards the coming cop (from z 0)
        s.pose(18000, 7500, 3.14159, settle=0.5)
    t0, seen, near, pal = time.time(), 0, 1e9, None
    while time.time() - t0 < SECS:
        pp = s.pos()
        for i in range(1, 25):
            rec = 0x80098950 + 0x50 * (i - 1)
            if (s.word(rec + 0x10) & 0xFF) == 1:
                x, z = s.word(0x8009B0A4 + 0x18C * i + 0x18), s.word(0x8009B0A4 + 0x18C * i + 0x20)
                x, z = (x - (1 << 32) if x >= 1 << 31 else x), (z - (1 << 32) if z >= 1 << 31 else z)
                if x or z:
                    seen += 1
                    near = min(near, abs(x - pp[0]) + abs(z - pp[2]))
                    pal = (s.word(rec + 0x10) >> 8) & 0xFF
        if near < 4000 and not getattr(s, "_cop_shot", 0):
            s._cop_shot = 1; s.screenshot("cop_near")
        if near < 2500:
            break
        time.sleep(0.5)
    s.record("cop", detail="model-1 samples %d, nearest %d, palette %s after %.1f s" % (seen, near, pal, time.time() - t0))
    s.screenshot("chase")
    s.check("a police car (model 1) comes near", near < 6000, str(near))
    s.check("cop palette 0", pal in (0, None), str(pal))
    if os.environ.get("SCORE") == "1":
        t0 = time.time()
        while time.time() - t0 < 90 and s.word(0x80096F00) == 0 and s.in_level():
            time.sleep(2)
        time.sleep(3)
        s.screenshot("game_over")
        s.record("over", detail="record flag %d, SWPA %d" % (s.word(0x80096F00), s.word(0x80093800)))
        s.check("score offered (Newtown's own table)", s.word(0x80096F00) == 1 and s.word(0x80093800) == 1)
    if os.environ.get("PLAYAGAIN") == "1":                   # C50's Play Again re-parse in Newtown (script stays in place)
        t0 = time.time()
        while time.time() - t0 < 90 and s.word(0x80096F00) == 0 and s.word(0x80093800) == 1 and not s.word(0x800970D8) < 5:
            time.sleep(2)
            if s.word(0x80096F00): break
        time.sleep(3)
        for _ in range(3):
            s.press("down", gap=0.5)
        s.press("cross", gap=1.5); s.press("left", gap=0.6); s.press("cross", gap=1.0)
        time.sleep(12)
        p1 = s.pos()
        s.screenshot("play_again")
        s.record("again", detail="pos (%d, %d) mission %#x CITY %d frame %d" % (p1[0], p1[2], s.word(0x80096808), s.word(0x80096834), s.word(0x800970D8)))
        s.check("Play Again: Newtown Survival restarts (0x66, CITY 7, a fresh game near the start)", s.word(0x80096834) == 7
                and s.word(0x80096808) == 0x66 and s.word(0x800970D8) < 900 and abs(p1[0] - 18000) + abs(p1[2] - 7500) < 15000,
                "%d %d frame %d" % (p1[0], p1[2], s.word(0x800970D8)))
    s.check("alive", s.alive())

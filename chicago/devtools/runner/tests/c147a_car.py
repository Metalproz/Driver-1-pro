"""C147 (a) probe: Take a Ride CITY (default vegas) NIGHT=1|0, start shot + one GPU frame (psx_gpu_frame, all prims with
tpage / clut / uv / colour + guest func) + full VRAM (vram.bin, 1024x512 16-bit) + RAM tables (tpageslots 0x800BE4F8,
CLUT words 0x80087030, car CLUT table 0x800BE9FC..0x800BF400) into the run dir, for offline day / night diffs.
POKES="addr=val,..." (32-bit) optional, applied after the world is up, then 1 s before the capture."""
import json, os, sys, time

CITY = os.environ.get("CITY", "vegas")
NIGHT = os.environ.get("NIGHT", "1") == "1"
SESSION = dict(day="var_polish_chi9_day.lev", night="var_polish_chi9_night.lev", s4=True)
TOOLS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "..", "..", "psxrecomp", "tools")


def run(s):
    sys.path.insert(0, os.path.abspath(TOOLS))
    import psx_gpu_frame as g
    s.record("guardwords", detail="%08X %08X %08X" % (s.word(0x800937A0), s.word(0x800937A4), s.word(0x80023754)))
    if os.environ.get("ONLY_GUARD"):
        return
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    time.sleep(2)
    for kv in filter(None, os.environ.get("POKES", "").split(",")):
        a, v = kv.split("=")
        s.poke32(int(a, 16), int(v, 16))
    time.sleep(1)
    s.screenshot("car")
    s.record("words", detail="974B4 %d 9683C %d 96978 %08X 972F0 %08X 96990 %08X tpage[974B4] %04X clut0 %04X" % (
        s.word(0x800974B4), s.word(0x8009683C), s.word(0x80096978), s.word(0x800972F0), s.word(0x80096990),
        s.word(0x80086F30 + 2 * s.word(0x800974B4)) & 0xFFFF, s.word(0x80087030 + 64 * s.word(0x800974B4)) & 0xFFFF))
    try:
        from PIL import Image
        im = Image.open(str(s.dir / "car.png")).convert("RGB")
        w, h = im.size
        box = (int(w * 0.40), int(h * 0.62), int(w * 0.60), int(h * 0.80))
        px = list(im.crop(box).getdata())
        s.record("car_crop", detail="mean %.1f %.1f %.1f box %s" % tuple([sum(c[i] for c in px) / len(px) for i in range(3)] + [box]))
    except Exception as e:
        s.record("car_crop", ok=False, detail=str(e))
    conn = g.DebugConn(port=s.port)
    dump = g.capture(conn, label="%s_%s" % (CITY, "night" if NIGHT else "day"))
    g.save_dump(dump, str(s.dir / "frame.json"))
    s.record("capture", detail="%d prims" % len(dump["prims"]))
    vram = bytearray()
    for y in range(0, 512, 128):
        rows = [bytearray() for _ in range(128)]
        for x in range(0, 1024, 128):
            hx = s.d.cmd("vram_peek", x=x, y=y, w=128, h=128)["hex"]
            b = bytes.fromhex(hx)
            for r in range(128):
                rows[r] += b[r * 256:(r + 1) * 256]
        for r in rows:
            vram += r
    (s.dir / "vram.bin").write_bytes(bytes(vram))
    (s.dir / "ram_tpageslots.bin").write_bytes(bytes(s.ram(0x800BE4F8, 64)))
    (s.dir / "ram_clutwords.bin").write_bytes(bytes(s.ram(0x80087030, 0x1000)))
    (s.dir / "ram_carclut.bin").write_bytes(bytes(s.ram(0x800BE9FC, 0xA04)))
    s.record("dumps", detail="vram %d bytes" % len(vram))
    s.check("alive", s.alive())

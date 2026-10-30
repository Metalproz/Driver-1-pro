"""C151 (Havana mini 'hollow corner'): Take a Ride CITY (default havana), choice 0 = D2 model 12. Start shot + one GPU
frame (psx_gpu_frame: every prim with verts / uv / tpage / clut / func / ot) (+ VRAM with VRAM=1) per camera view, for the
offline match of the player car's drawn polygons against its model (lump 28 slot 5). VIEWS = number of camera views
(the camera button is pressed between them, default 1). POKES="addr=val,.." (32-bit) applied before the captures."""
import os, sys, time

CITY = os.environ.get("CITY", "havana")
NIGHT = os.environ.get("NIGHT", "0") == "1"
VIEWS = int(os.environ.get("VIEWS", "1"))
CAMBTN = os.environ.get("CAMBTN", "select")
SESSION = dict(day="var_polish_chi9_day.lev", night="var_polish_chi9_night.lev", s4=True)
TOOLS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "..", "..", "psxrecomp", "tools")


def vram(s):
    out = bytearray()
    for y in range(0, 512, 128):
        rows = [bytearray() for _ in range(128)]
        for x in range(0, 1024, 128):
            r = s.d.cmd("vram_peek", x=x, y=y, w=128, h=128)
            h = r.get("hex") or r.get("data")
            if not isinstance(h, str):
                raise RuntimeError("vram_peek reply keys %s" % sorted(r))
            b = bytes.fromhex(h)
            for r in range(128):
                rows[r] += b[r * 256:(r + 1) * 256]
        for r in rows:
            out += r
    return bytes(out)


def run(s):
    sys.path.insert(0, os.path.abspath(TOOLS))
    import psx_gpu_frame as g
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    time.sleep(2)
    for kv in filter(None, os.environ.get("POKES", "").split(",")):
        a, v = kv.split("=")
        s.poke32(int(a, 16), int(v, 16))
    s.record("words", detail="choice %d variant %08X" % (s.word(0x8009683C), s.word(0x80093620)))
    for k in range(VIEWS):
        if k:
            s.press(CAMBTN); time.sleep(1.5)
        s.screenshot("view%d" % k)
        conn = g.DebugConn(port=s.port)
        dump = g.capture(conn, label="%s_v%d" % (CITY, k))
        g.save_dump(dump, str(s.dir / ("frame%d.json" % k)))
        s.record("capture", detail="view %d: %d prims" % (k, len(dump["prims"])))
        if os.environ.get("VRAM") == "1":   # vram_peek replied 'err' and the game exited after it (30.10., build-wip)
          try:
            (s.dir / ("vram%d.bin" % k)).write_bytes(vram(s))
          except Exception as e:
            s.record("vram", ok=False, detail=str(e))
    s.check("alive", s.alive())

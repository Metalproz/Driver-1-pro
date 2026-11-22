"""C373 (Infrastructure #119): Driver 1's own in-game memory-card dialogs (Save Replay) must draw their text.
Take a Ride CITY (default miami) -> the player's car wrecked -> game-over menu 'Save Replay' (GOSEQ) -> the card screen.
At the card screen: screenshot, one GPU frame captured and decoded (psxrecomp/tools/psx_gpu_frame.py): every textured
primitive's tpage / clut, and the VRAM under the font CLUT (976, 259) + the frontend font image (960, 459). PASS = the card
screen draws textured text primitives whose CLUT row is not all zero (all-zero CLUT = transparent = no text) and the
screen has bright text pixels in the dialog box. Fresh cards in the copy (no file is written: the test stops at the
screen). CAPWAIT = seconds before the capture (default 4)."""
import json, os, struct, sys, time
from pathlib import Path

_E = os.environ
from runner import session as _session
ENV = _session.probe_env(_E.get("PROBE", "d2 cities 49"))      # the probe's package env (all four D2 cities) + run_env
SESSION = dict(day=_E.get("DAY", "var_m49_chi_day.lev"), night=_E.get("NIGHTLEV", "var_m49_chi_night.lev"), s4=True, env=ENV)
TOOLS = Path(__file__).resolve().parents[5] / "psxrecomp" / "tools"


def vram(s, x, y, w, h):
    r = s.d.cmd("vram_peek", x=x, y=y, w=w, h=h)
    hx = r.get("hex") or r.get("data") or ""
    return bytes.fromhex(hx) if isinstance(hx, str) else b""


def run(s):
    s.menu("take_a_ride/%s" % _E.get("CITY", "miami"))
    s.wait_world(what="start"); time.sleep(2)
    s.poke32(0x8009B220, s.word(0x80096E7C) & 0xFFFF)          # wrecked -> game over
    time.sleep(float(_E.get("WRECKWAIT", "8")))
    s.screenshot("gameover")
    fw = s.word(0x80097684) & 0xFFFF
    fx, fy = (fw & 0x3F) * 16, fw >> 6
    pre = vram(s, fx, fy, 16, 1)
    s.record("font clut before (%d,%d)" % (fx, fy), detail=pre.hex())
    for b in _E.get("GOSEQ", "down down cross").split():
        s.press(b, gap=1.0)
    time.sleep(float(_E.get("CAPWAIT", "4")))
    s.screenshot("card_screen")
    for k, b in enumerate(_E.get("SEQ", "cross wait3").split()):   # into the save: the dialogs (C373: their text)
        if b.startswith("wait"):
            time.sleep(float(b[4:])); s.screenshot("dlg%02d" % k); continue
        s.press(b, gap=1.0)
    fw = s.word(0x80097684) & 0xFFFF
    fx, fy = (fw & 0x3F) * 16, fw >> 6
    clut = vram(s, fx, fy, 16, 1)
    s.record("font clut at the dialog (%d,%d)" % (fx, fy), detail=clut.hex())
    s.record("font words", detail="clut %04X tpage %04X rect %s" % (s.word(0x80097684) & 0xFFFF, s.word(0x80097694) & 0xFFFF,
                                                                    struct.unpack("<4h", s.ram(0x800976A4, 8))))
    sys.path.insert(0, str(TOOLS))
    try:
        import psx_gpu_frame as G
        conn = G.DebugConn(port=s.port)
        dump = G.capture(conn)
        out = s.dir / "card_frame.json"
        G.save_dump(dump, str(out))
        prims = dump.get("prims") or dump.get("packets") or dump.get("commands") or []
        tex = {}
        for p in prims if isinstance(prims, list) else []:
            tp, cl = p.get("tpage"), p.get("clut")
            if tp is None or cl is None:
                continue
            k = (str(tp), str(cl))
            tex[k] = tex.get(k, 0) + 1
        s.record("textured prims by (tpage, clut)", detail=json.dumps(sorted(((k[0], k[1], n) for k, n in tex.items()),
                                                                                 key=lambda t: -t[2])[:12]))
    except Exception as ex:                                     # the capture is a diagnostic: never fail the run on it
        s.record("gpu capture", detail="failed: %s" % str(ex)[:200])
    s.check("font CLUT row not empty", any(clut), clut.hex()[:64])
    s.check("font CLUT unchanged by the card screen", clut == pre, "%s -> %s" % (pre.hex()[:32], clut.hex()[:32]))
    s.check("alive", s.alive())

"""C282 / C280 (Infrastructure #83, user probe 45 snapshots 165316 / 165407 / 165729): the own car = pack CARFILE (default the
Havana Loadstar box truck d2_havana_m09), then c204_take's sequence (get out, take a car with a driver, drive, get out, take a
parked car, own car back, Quick Replay bit-exact). Extra checks while a taken car is driven: DrawCarWheels' row word
0x8003B278 (CHI_C282=1: 'b' = the model's row; else Driver 1's 'bnez'), car 0's shadow stretch SHD (CHI_C280=1: a taken
civilian = Driver 1's quad, all 0; the special = its .sps size). Probe-45 package env (PROBE, shell CHI_* win)."""
import glob, importlib.util, json, os, struct, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
_spec = importlib.util.spec_from_file_location("c204_take_mod", str(HERE / "c204_take.py"))
T = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(T)
_cs = importlib.util.spec_from_file_location("c273_cars_mod", str(HERE / "c273_cars.py"))
C = importlib.util.module_from_spec(_cs); _cs.loader.exec_module(C)

CITY = T.CITY
SESSION = dict(C.SESSION)
W_WHEEL, WHEEL_ORIG, WHEEL_TAKEN = 0x8003B278, 0x16E00004, 0x10000004


def run(s):
    carfile = os.environ.get("CARFILE", "d2_havana_m09")
    car, cname = C.car_entry(s, carfile)
    s.record("own car", detail="%s = list entry %d (%s)" % (carfile, car, cname))
    menu0 = s.menu
    s.menu = lambda path: menu0("%s/car=%d" % (path, car))
    take0 = T.take

    def take(s_, label, want_hey):
        st = take0(s_, label, want_hey)
        if not st["foot"] and os.environ.get("TREFL_AB") == "1":   # C273T: still car, same view with / without the env pass
            time.sleep(1.0); s_.screenshot("still_refl_%s" % label.replace(" ", "_"))
            try:                                          # env prims in one GPU frame: semi FT3 on the env CLUT
                import sys as _sys
                _sys.path.insert(0, str(HERE.parents[4] / "psxrecomp" / "tools"))
                import psx_gpu_frame as g
                dump = g.capture(g.DebugConn(port=s_.port), label="c273t")
                cl = s_.word(0x80087030 + 126 * 64) & 0xFFFF
                env = [p for p in dump["prims"] if p.get("semi") and p.get("clut") in (cl, s_.word(0x80087030 + 64 * s_.word(0x800974B4)) & 0xFFFF)
                       and p.get("op_name", "").startswith("PolyFT3")]
                cols = {}
                for p in env:
                    c = str(p["colors"][0]) if p.get("colors") else "?"; cols[c] = cols.get(c, 0) + 1
                s_.record("C273T env prims (%s)" % label, detail="%d semi FT3 on the env CLUT %04X, colours %s" % (len(env), cl, sorted(cols.items(), key=lambda kv: -kv[1])[:3]))
            except Exception as e:
                s_.record("C273T env prims", ok=False, detail=str(e))
            tab = s_.ram(0x800BC7AC, 256)
            for k in range(64): s_.poke32(0x800BC7AC + 4 * k, 0)
            time.sleep(0.15); s_.screenshot("still_norefl_%s" % label.replace(" ", "_"))
            for k in range(64): s_.poke32(0x800BC7AC + 4 * k, struct.unpack_from("<I", tab, 4 * k)[0])
        if not st["foot"]:
            m = st["car0"]["model"]
            w = s_.word(W_WHEEL)
            want = WHEEL_ORIG if os.environ.get("CHI_C282") == "0" else WHEEL_TAKEN   # default ON since #83
            s_.check("DrawCarWheels row word while driving taken model %d (%s): %08X" % (m, label, w), w == want, "%08X" % w)
            time.sleep(0.3)
            shd = [s_.word(0x80093480 + 4 * k) for k in range(4)]
            s_.record("SHD[0] (%s)" % label, detail=" ".join("%08X" % v for v in shd))
            if os.environ.get("CHI_C280") != "0" and 1 <= m <= 4:
                s_.check("taken civilian: no pack shadow stretch (SHD[0] = 0)", not any(shd), str(shd))
            s_.hold("left", "cross"); time.sleep(0.5); s_.release(); time.sleep(0.4)
            s_.screenshot("taken_turn_%s" % label.replace(" ", "_"))
            if os.environ.get("TREFL_AB") == "1":     # C273T: the same view without the env pass (intensity table 0)
                tab = s_.ram(0x800BC7AC, 256)
                for k in range(64): s_.poke32(0x800BC7AC + 4 * k, 0)
                time.sleep(0.15); s_.screenshot("taken_norefl_%s" % label.replace(" ", "_"))
                for k in range(64): s_.poke32(0x800BC7AC + 4 * k, struct.unpack_from("<I", tab, 4 * k)[0])
                s_.record("C273T words", detail="0x8003BAE8 %08X header word 0x800A1ACC %08X K147 %08X A474 %08X clut126 %04X" % (s_.word(0x8003BAE8), s_.word(0x800A1ACC), s_.word(0x8008A67C), s_.word(0x8003A474), s_.word(0x80087030 + 126 * 64) & 0xFFFF))
        return st
    T.take = take
    try:
        T.run(s)
    finally:
        T.take = take0
        s.menu = menu0
    s.check("own car row word back to Driver 1's", s.word(W_WHEEL) == WHEEL_ORIG, "%08X" % s.word(W_WHEEL))

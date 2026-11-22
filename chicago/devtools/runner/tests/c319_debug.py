"""C319 debug (#102): a chase-start mission (MISSION, default 2): from the level start, every ~0.1 s the core frame, copmusic,
the song struct (order position +0x1C, row +0x12) and music voices 16-23 (active / vol / env); WAV (tap 0) of the first 4 s."""
import importlib.util, os, time
from pathlib import Path
_E = os.environ
_E.setdefault("PROBE", "d2 cities 46")
_sp = importlib.util.spec_from_file_location("c319m", str(Path(__file__).with_name("c319_music.py")))
M = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(M)
SESSION = M.SESSION
N = int(_E.get("MISSION", "2"))


def run(s):
    from runner import session as _session
    M.U.menu_mission(s, N)
    t0 = time.time()
    while time.time() - t0 < 60 and (s.in_frontend() or s.word(0x800970D8) > 5 or s.word(0x800970D8) == 0):
        time.sleep(0.01)
    a0 = int(s.d.cmd("audio_stats")["taps"][0]["frames"])
    rows = []
    t1 = time.time()
    while time.time() - t1 < 2.5:
        sid = s.word(0x80096C88)
        a = s.word(0x800C7888 + 4 * sid) if sid < 16 else 0
        a = (a & 0x1FFFFF) | 0x80000000 if a else 0
        hdr = s.ram(a, 0x24) if a else b"\0" * 0x24
        r = s.d.cmd("spu_voices")
        act = [(v["v"], v["active"], int(v["vol_l"], 16)) for v in r["voices"] if v["v"] >= 16]
        af = int(s.d.cmd("audio_stats")["taps"][0]["frames"]) - a0
        rows.append("f%d af %d cm %d pos %s row %s | %s" % (s.word(0x800970D8), af, s.word(0x80096C70), hdr[0x1C:0x1E].hex(),
                    hdr[0x12:0x14].hex(), " ".join("%d:%d/%d" % x for x in act)))
    (s.dir / "rows.txt").write_text("\n".join(rows))
    p = s.dir / "start.wav"
    s.d.cmd("audio_wav", path=str(p), tap=0, start=str(a0), count=str(44100 * 4))
    import wave, numpy as np
    with wave.open(str(p)) as w:
        x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, w.getnchannels()).astype(float)
    rms = [int(np.sqrt((x[i:i + 4410] ** 2).mean())) for i in range(0, len(x), 4410)]
    s.record("rms per 0.1 s", detail=str(rms))

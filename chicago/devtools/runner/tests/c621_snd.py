"""C621 sound (#197 round 6): a WAV of a Driver 2 demo stretch with recorded player crashes (DEMO, F0 = track frame to start
recording, SECS), plus the C621 crash / C621SND lines in that stretch. CHI_C621_SND=0 / 1 for the A/B."""
import os, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from runner.session import probe_env  # noqa: E402
from c622_menu import clog, menu_loop  # noqa: E402
HERE = Path(__file__).resolve()
DEMO = int(os.environ.get("DEMO", "0")); F0 = int(os.environ.get("F0", "380")); SECS = float(os.environ.get("SECS", "6"))
ENV = probe_env(os.environ.get("PROBE", "d2 cities 55"))
ENV.update({"CHI_C309": "1", "CHI_C309_DIR": str(HERE.parents[3] / "work" / "c309"), "CHI_C309_FORCE": str(DEMO), "CHI_C621_SNDLOG": "1"})
SESSION = dict(day=os.environ.get("DAY", "var_m56c_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m56c_chi_night.lev"), s4=True, env=ENV)


def run(s):
    menu_loop(s, 120)
    s.d.cmd("write_ram", addr="0x801CDE68", val=0xD0); s.d.cmd("write_ram", addr="0x801CDE69", val=0x05)
    s.wait_for(lambda: s.word(0x80096844) == 1, 30, "demo started")
    s.wait_for(lambda: s.word(0x800970D8) + 1 >= F0, 300, "track frame %d" % F0, poll=0.02)
    f0 = s.word(0x800970D8) + 1
    s.audio("snd_%d" % DEMO, secs=SECS)
    f1 = s.word(0x800970D8) + 1
    ls = [l.split("driver.chicago: ")[-1] for l in clog(s, "driver.chicago: C621")]
    def fr(l):
        try: return int(l.split(" f")[1].split()[0]) if l.startswith("C621SND") else int(l.split(" f")[1].split()[0])
        except Exception: return -1
    win = [l for l in ls if f0 - int(SECS * 60) <= fr(l) <= f1]
    import struct
    chv = []
    for ch in range(16):
        b = s.ram(0x800BD498 + 0x84 * ch, 0x20)
        mask, vl, vr = struct.unpack_from("<I", b, 0)[0] & 0xFFFFFF, struct.unpack_from("<H", b, 8)[0], struct.unpack_from("<H", b, 10)[0]
        chv.append("ch%d m%06X v%d/%d a%05X" % (ch, mask, vl, vr, struct.unpack_from("<I", b, 0x1C)[0]))
    s.record("channels", detail=" | ".join(chv))
    s.record("window", detail="track frames %d..%d" % (f0, f1))
    s.record("crash keys in the window", detail=" | ".join(l for l in win if "crash sound" in l or " bank 0 sample 0 " in l)[:2000] or "none")

"""C204 (f) Driver 2's Tanner sounds (Infrastructure #30): CHI_C204_SND=1, Take a Ride CITY: get out (door open), run
(footsteps), stand, walk back to the car and get in (door close, engine start). Samples voice 4 (spu_voices) and checks
that it plays from the uploaded bank (log 'Tanner sounds at SPU 0x...'), that several different Tanner samples played,
and that the bank window is intact afterwards."""
import glob, json, os, re, time

os.environ["CHI_C204"] = "1"
os.environ["CHI_C204_SND"] = "1"
os.environ.setdefault("CHI_C204_LOG", "1")
CITY = os.environ.get("CITY", "chicago")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC = 0x800970D8


def frames(s, n, tick=None):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 10:
        if tick: tick()
        time.sleep(0.01)


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(2.0)
    seen = {}

    def tick():
        r = s.d.cmd("spu_voices")
        for v in (r.get("voices", []) if isinstance(r, dict) else []):
            if v.get("v") == 4 and v.get("active"):
                k = int(str(v.get("start")), 16) if isinstance(v.get("start"), str) else int(v.get("start") or 0)
                seen[k] = seen.get(k, 0) + 1

    s.hold("up", "triangle"); frames(s, 3); s.release()
    frames(s, 25, tick)
    s.hold("cross"); frames(s, 40, tick); s.release()
    frames(s, 10, tick)
    s.hold("square"); frames(s, 60, tick); s.release()       # walk back towards the car
    frames(s, 5, tick)
    s.hold("triangle"); frames(s, 3, tick); s.release()
    frames(s, 40, tick)
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    txt = open(logs[-1] if logs else str(s.copy_dir / "run.log"), errors="replace").read()
    m = re.search(r"C204 Tanner sounds at SPU 0x([0-9A-F]+) \((\d+) B", txt)
    s.record("placement", detail=m.group(0) if m else "none")
    s.record("voice 4 starts", detail=json.dumps({"0x%05X" % k: n for k, n in sorted(seen.items())}))
    s.check("bank placed", bool(m))
    if m:
        at, n = int(m.group(1), 16), int(m.group(2))
        ours = {k for k in seen if at <= k < at + n}
        s.check("voice 4 played Tanner samples (>= 2 different)", len(ours) >= 2, str(sorted("0x%05X" % k for k in ours)))
        r = s.d.cmd("spu_ram", addr=at, len=16)
        s.check("bank still there", isinstance(r, dict) and r.get("hex", "") != "00" * 16, r.get("hex", "") if isinstance(r, dict) else "")
    s.check("alive", s.alive())

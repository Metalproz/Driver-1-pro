"""C320 car reflections chopped into rectangles (Infrastructure #101, user probe 46 review: 'light reflections of cars in driver 2
look chopped: rectangular squares with different brightness, on almost every car ... make every car consistent like driver 2').

Take a Ride CITY (NIGHT, CAR = car-list entry, 0 = own), still car, chase shots in one scene: 'a' as is, then A/B via the env
pass' per-polygon intensity bytes 0x800BC7AC (Driver 1's FUN_8004C1C8: 14 everywhere + the list 0x8008A910 for ITS player
car's polygon indices): 'uni' = every byte 14, 'off' = 0 (no env pass), then the table back. ROT=n turns + shots (a / uni).
Writes table.json (the 256 bytes as found + the plugin's C320 word if any) and crops (car box x 3, nearest) for the sheet.
Probe env (PROBE, default 'd2 cities 46')."""
import json, os, struct, time
from pathlib import Path
from runner import session as _session

CITY = os.environ.get("CITY", "chicago")
NIGHT = os.environ.get("NIGHT") == "1"
_pr = json.load(open(Path(__file__).resolve().parents[4] / "probes.json", encoding="utf-8"))
_pe = _pr[os.environ.get("PROBE", "d2 cities 46")]
ENV = _session.probe_env(os.environ.get("PROBE", "d2 cities 46"))
SESSION = dict(day=os.path.basename(_pe["lev"]), night=os.path.basename(_pe["night"]), s4=True, env=ENV)
TAB = 0x800BC7AC
FC = 0x800970D8


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 10:
        time.sleep(0.005)


def setall(s, b):
    for k in range(64):
        s.poke32(TAB + 4 * k, b * 0x01010101)


def crop(path):
    from PIL import Image
    im = Image.open(path); w, h = im.size
    c = im.crop((int(w * 0.33), int(h * 0.5), int(w * 0.67), int(h * 0.88)))
    c.resize((c.width * 3, c.height * 3), Image.NEAREST).save(str(path).replace(".png", "_crop.png"))


def shoot(s, tag):
    frames(s, 6)
    p = s.screenshot(tag)
    crop(p)


def run(s):
    car = int(os.environ.get("CAR", "0"))
    s.menu("take_a_ride/%s%s/car=%d" % (CITY, "/night" if NIGHT else "", car))
    s.wait_world(what=CITY); time.sleep(2.0)
    tab = s.ram(TAB, 256)
    (s.dir / "table.json").write_text(json.dumps({"bytes": list(tab), "hist": {str(v): tab.count(v) for v in sorted(set(tab))}}))
    s.record("table", detail="intensity bytes: %s" % {v: tab.count(v) for v in sorted(set(tab))})
    for r in range(1 + int(os.environ.get("ROT", "0"))):
        if r:
            s.hold("left", "cross"); frames(s, 18); s.release(); frames(s, 30)
        shoot(s, "r%d_a" % r)
        setall(s, 14); shoot(s, "r%d_uni" % r)
        setall(s, 0); shoot(s, "r%d_off" % r)
        for k in range(64):
            s.poke32(TAB + 4 * k, struct.unpack_from("<I", tab, 4 * k)[0])
    s.check("alive", s.alive())

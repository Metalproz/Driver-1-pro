"""C590 D5 (Infrastructure #195, 21.11.): SPU channel budget before Driver 2's ambience zones. Drives in Take a Ride CITY (default
chicago) for SECS seconds (the runner's drive aid, traffic + whatever happens) and samples Driver 1's 16 sound channels (table
0x800BD498, 0x84 each: +0x40 playing, +0x41 locked, +0x1C sample address, +0 voice mask) every ~40 ms: how many of the one-shot
channels 10..15 are busy (playing or locked) at once, how often all 6 are, and which voices each channel owns. HONK=1 presses the
horn now and then. Report-only (no checks beyond 'alive')."""
import os, time, collections
from runner import session as _session
_E = os.environ
CITY = _E.get("CITY", "chicago")
SECS = float(_E.get("SECS", "40"))
ENV = dict(_session.probe_env())
SESSION = dict(day=_E.get("U2_DAY", "var_m55_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m55_chi_night.lev"), s4=True, env=ENV)
CH = 0x800BD498


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if _E.get("NIGHT") == "1" else ""))
    s.wait_world(what=CITY)
    time.sleep(2)
    if _E.get("POSE"):                                    # POSE=x,z (Driver 2 units): the car posed there, standing (no drive)
        import glob, struct
        sub = "" if CITY == "chicago" else CITY + "/"
        f = glob.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / (sub + "d2_surface.bin")))[0]
        sc, ox, oz = struct.unpack_from("<iii", open(f, "rb").read(), 20)
        x2, z2 = (int(v) for v in _E["POSE"].split(","))
        s.pose(((x2 * sc) >> 16) + ox, ((z2 * sc) >> 16) + oz, 0.0)
    masks = []
    for k in range(16):
        b = s.ram(CH + 0x84 * k, 4)
        masks.append(int.from_bytes(b, "little") & 0xFFFFFF)
    s.record("voice masks", detail=" ".join("%d:%06x" % (k, m) for k, m in enumerate(masks)))
    hist = collections.Counter(); locked_hist = collections.Counter(); samples = 0
    vact = collections.Counter(); vaddr = {}
    t0 = time.time()
    drive = not _E.get("POSE")
    if drive:
        s.hold("cross", "up")
    while time.time() - t0 < SECS:
        busy = locked = 0
        raw = s.ram(CH, 0x84 * 16)
        for k in range(10, 16):
            o = 0x84 * k
            if raw[o + 0x40] or raw[o + 0x41]:
                busy += 1
            if raw[o + 0x41]:
                locked += 1
        hist[busy] += 1; locked_hist[locked] += 1; samples += 1
        if samples % 5 == 0:                              # SPU voices: which are keyed (the 8 voices 16..23 belong to no Driver 1 channel)
            rv = s.d.cmd("spu_voices")
            for v in (rv.get("voices", []) if isinstance(rv, dict) else []):
                if v.get("active"):
                    vact[int(v.get("v"))] += 1
                    if int(v.get("v")) >= 16: vaddr.setdefault(int(v.get("v")), set()).add(str(v.get("start")))
        if drive:
            if int(time.time() - t0) % 6 == 5:
                s.hold("cross", "left" if int(time.time()) % 2 else "right")
            else:
                s.hold("cross", "up")
        time.sleep(0.04)
    s.release()
    s.record("one-shot channels 10..15 busy", detail="samples %d, busy-count histogram %s, locked histogram %s, max busy %d" % (
        samples, dict(sorted(hist.items())), dict(sorted(locked_hist.items())), max(hist) if hist else -1))
    s.record("voices keyed (samples of 5)", detail="%s; voices 16+ start addresses %s" % (dict(sorted(vact.items())), {k: sorted(v)[:4] for k, v in vaddr.items()}))
    if _E.get("WAV") == "1":
        s.audio("ambience", secs=4.0, tap=0)
    s.check("alive", s.alive(2.0))

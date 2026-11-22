"""C292 (Infrastructure #84 09.11., user probe 45: 'holding the horn while getting out plays the horn of the starting car (fire
truck); it must always be the current car's horn'). Take a Ride CITY (default chicago) in the pack START (default 'm8' = the
fire engine; 'own' = the city's own car); Tanner gets out, takes a traffic car at its door (C245 test aid), then R1 is held
HOLD s in the taken car and, still held, UP + TRIANGLE gets him out; R1 stays held AFTER s more. Voice 4's key-ons (SPU events,
start address) are classified by the bank-0 horn entries: the own car's horn (slot 27 at the start) vs the taken car's (slot 27
while taken); the WAV (tap 3) is saved. Checks: no key-on of the own car's horn from the first R1 press to the end (the taken
car's horn while it is the current car; on foot no horn), the own car's horn entry is back in slot 27 once he is on foot.
PHASE=own also runs the same hold + exit in the start car (its own horn is the current car's: allowed)."""
import glob, math, os, struct, time
from runner import session as _session

os.environ.setdefault("CHI_C204_LOG", "1")
ENV = _session.probe_env()
ENV.setdefault("CHI_C204", "1")
ENV["CHI_C245_TEST"] = "1"
SESSION = dict(day="var_m45_chi_day.lev", night="var_m45_chi_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "chicago")
START = os.environ.get("START", "m8")
HOLD = float(os.environ.get("HOLD", "1.5"))
AFTER = float(os.environ.get("AFTER", "3"))
FC, CAR0, CSZ, REC, SFX = 0x800970D8, 0x8009B0A4, 0x18C, 0x80098950, 0x800BCA74
W_JOIN, J_FOOT = 0x80023244, 0x08008C9E
CITYN = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 30:
        time.sleep(0.005)


def tap(s, *b, after=1.6):
    s.hold(*b); frames(s, 3); s.release(); time.sleep(after)


def on_foot(s):
    return s.word(W_JOIN) == J_FOOT


def entry_of(s, tag):
    if tag == "own":
        return 0
    idx = glob.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / "cars" / "index.bin"))
    b = open(idx[0], "rb").read()
    n = struct.unpack_from("<I", b, 4)[0]
    for i in range(n):
        game, cty, model, flags = b[8 + 84 * i + 80: 8 + 84 * i + 84]
        if game == 2 and cty == CITYN.get(CITY, 0) and model == int(tag[1:]):
            return i + 1
    return None


def slot(s, k):
    return struct.unpack("<I", s.ram(SFX + 16 * k, 4))[0]


def events(s, acc):
    r = s.d.cmd("spu_events", count=4096)
    for e in (r.get("events", []) if isinstance(r, dict) else []):
        if e.get("v") == 4:
            acc[e["seq"]] = dict(e, addr=int(e["addr"], 16))


def audio_frames(s):
    return int(s.d.cmd("audio_stats")["taps"][0]["frames"])


def block_info(s):
    addr = size = None
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    for l in (open(logs[-1], errors="replace") if logs else []):
        if "C204 block at" in l:
            addr = int(l.split("C204 block at ")[1].split()[0], 16); size = int(l.split("(")[1].split()[0])
    return addr, size


def take_civ(s):
    blk, size = block_info(s)
    mx, _, mz = struct.unpack("<3i", s.ram(CAR0 + 0x18, 12))
    best = None
    for i in range(22):
        r = s.ram(REC + 0x50 * i, 0x14)
        if r[1] not in (1, 2, 3, 10) or r[5] or not 2 <= (r[0x10] & 7) <= 4 or r[0] != i:
            continue
        x, _, z = struct.unpack("<3i", s.ram(CAR0 + (i + 1) * CSZ + 0x18, 12))
        d = math.hypot(x - mx, z - mz)
        if best is None or d < best[0]:
            best = (d, i + 1)
    if not best or not blk:
        return False
    t = blk + size - 24
    for n, v in ((1, 0), (2, -1), (3, -1), (4, -1), (0, best[1]), (5, 10)):
        s.poke32(t + 4 * n, v & 0xFFFFFFFF)
    frames(s, 3)
    tap(s, "triangle", after=2.0)
    return not on_foot(s)


def get_out(s):
    for _ in range(4):
        tap(s, "up", "triangle", after=1.6)
        if on_foot(s):
            return True
    return False


def hold_and_exit(s, tag, own_horn, cur_horn):
    """R1 held HOLD s, then (R1 still held) UP + TRIANGLE for 3 frames, R1 held AFTER s more; voice 4 key-ons by sample"""
    s.d.cmd("spu_events_reset"); acc = {}
    st0 = audio_frames(s); t0 = time.time()
    s.hold("r1")
    te = time.time() + HOLD
    while time.time() < te:
        events(s, acc); time.sleep(0.04)
    f_exit = s.word(FC)
    events(s, acc); pre = {q for q in acc}                           # key-ons before the exit press
    s.hold("r1", "up", "triangle"); frames(s, 3); s.hold("r1")
    out_f, back_f = None, None
    te = time.time() + AFTER
    while time.time() < te:
        events(s, acc)
        if out_f is None and on_foot(s):
            out_f = s.word(FC)
        if back_f is None and slot(s, 27) == own_horn:
            back_f = s.word(FC)
        time.sleep(0.04)
    events(s, acc); held = {q for q in acc}                          # key-ons while R1 was held
    s.release(); time.sleep(0.6); events(s, acc)
    if back_f is None and slot(s, 27) == own_horn:                  # C292: restored on foot once R1 is let go
        back_f = s.word(FC)
    kon = sorted((e for e in acc.values() if e["kind"] == "KEYON"), key=lambda e: (e["frame"], e["seq"]))
    by = {"own": [e["frame"] for e in kon if e["addr"] == own_horn and not (own_horn == cur_horn and e["seq"] in pre)],
          "current": [e["frame"] for e in kon if e["addr"] == cur_horn and (own_horn != cur_horn or e["seq"] in pre)],
          "other": [(e["frame"], "%05X" % e["addr"]) for e in kon if e["addr"] not in (own_horn, cur_horn)],
          "pre": sorted(e["frame"] for e in kon if e["seq"] in pre),
          "after_release": sorted((e["frame"], "%05X" % e["addr"]) for e in kon if e["seq"] not in held)}
    s.record("voice 4 key-ons (%s)" % tag, detail="exit press f%d, on foot f%s, slot 27 = own horn again f%s; own horn %05X at %s; "
             "current car's horn %05X at %s; other %s; key-ons before the exit press at %s" % (f_exit, out_f, back_f, own_horn,
                                                          by["own"][:12], cur_horn, by["current"][:12], by["other"][:8], by["pre"][:12]) + "; after R1 let go %s" % by["after_release"][:6])
    p = s.dir / ("c292_%s.wav" % tag.replace(" ", "_"))
    try:
        n = audio_frames(s) - st0
        s.d.cmd("audio_wav", path=str(p), tap=3, start=str(st0), count=str(n))
        s.record("wav", detail=str(p))
    except Exception as ex:
        s.record("audio", ok=False, detail="no capture: %s" % ex)
    return by, out_f, back_f


def run(s):
    e = entry_of(s, START)
    s.menu("take_a_ride/%s/car=%d" % (CITY, e or 0))
    s.wait_world(what=CITY); time.sleep(1.5)
    own_horn = slot(s, 27) or slot(s, 25) or slot(s, 8)
    s.record("start", detail="own horn (slot 27) %05X, slots 8 / 25 / 27: %05X %05X %05X" % (own_horn, slot(s, 8), slot(s, 25), slot(s, 27)))
    if os.environ.get("PHASE") == "own":
        by, out_f, _b = hold_and_exit(s, "own car", own_horn, own_horn)
        s.check("own car: its horn plays while held", len(by["own"]) >= 1, str(by))
        tap(s, "triangle", after=2.5)
    else:
        s.check("got out of the start car", get_out(s))
        time.sleep(0.5)
    ok = False
    for _try in range(4):                                            # a civilian may be out of reach for a moment
        ok = take_civ(s)
        if ok:
            break
        time.sleep(1.5)
    s.check("took a civilian", ok)
    time.sleep(1.0)
    taken_horn = slot(s, 27)
    if taken_horn == own_horn and CITY not in CITYN:                 # Driver 1 city: a taken Driver 1 car honks with
        taken_horn = slot(s, 8)                                      # Driver 1's shared horn (C226e), slot 27 = the pack's
    m = s.ram(CAR0 + 2, 1)[0]
    s.record("taken", detail="model %d, slot 27 %05X (own %05X)" % (m, taken_horn, own_horn))
    s.check("the taken car has another horn sample than the start car", taken_horn != own_horn, "%05X" % taken_horn)
    by, out_f, back_f = hold_and_exit(s, "taken m%d" % m, own_horn, taken_horn)
    s.check("got out while holding the horn", out_f is not None)
    s.check("the taken car's horn plays while it is the current car", len(by["current"]) >= 1, str(by["current"][:6]))
    if os.environ.get("CHI_C292", "1") != "0":                     # default ON since #84 10.11.
        s.check("no key-on of the start car's horn after the taken car's horn started (C292)", not by["own"], str(by["own"][:8]))
        s.check("the own car's horn entry is back in slot 27 on foot (after R1 is let go)", back_f is not None, str(back_f))
    s.check("alive", s.alive())

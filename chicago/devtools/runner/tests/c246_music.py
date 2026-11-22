"""C246 chase music rule (Infrastructure #63 08.11., user review of probe 44). Package = probe env + run_env. Take a Ride
CITY (default miami). Steps: felony 0x400 in the own car -> chase music (copmusic 1, song at the chase cue); felony 0 (the
chase is over) -> the chase music keeps playing (Driver 1, user: 'like it already does'); get out -> CHI_C246=1: back to
the normal music (song position 0.., copmusic held = 2), =0: chase music stays; get back in, felony 0x400 with the cops not
pursuing (0x8009770C = 0: 'a car that already has a felony meter') -> normal music stays; then a pursuit (0x8009770C = 1)
-> chase music again. Records copmusic / song / order position per step + a WAV of each phase (tap 0)."""
import os, time
from runner import session as _session

os.environ.setdefault("CHI_C204_LOG", "1")
ENV = _session.probe_env()
ENV.setdefault("CHI_C204", "1")
ENV.setdefault("CHI_C204_TEST_BRING", "0000")      # the own car set down beside Tanner (cops may push it away)
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "miami")
ON = ENV.get("CHI_C246", "1") != "0"
C248 = ENV.get("CHI_C248", "1") != "0"
ENV["CHI_C245_TEST"] = "1"
FC, FELONY, PURSUIT, W_JOIN, J_FOOT = 0x800970D8, 0x80097708, 0x8009770C, 0x80023244, 0x08008C9E


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 30:
        time.sleep(0.005)


def state(s):
    sid, idx = s.word(0x80096C88), s.word(0x80097298)
    tab = s.word(0x8004CF84) & 0xFFFF, s.word(0x8004CF88) & 0xFFFF
    base = ((tab[0] << 16) + (tab[1] - 0x10000 if tab[1] & 0x8000 else tab[1])) & 0xFFFFFFFF
    entry = s.word(base + 4 * idx) & 0xFFFF if idx < 64 else -1
    song = s.word(0x800C7888 + 4 * sid) if sid < 32 else 0
    song = song | 0x80000000 if 0 < song < 0x200000 else song
    pos = s.word(song + 0x1C) & 0xFFFF if song >> 24 == 0x80 else -1
    return dict(copmusic=s.word(0x80096C70), entry=entry, pos=pos, felony=s.word(FELONY), pursuit=s.word(PURSUIT),
                foot=s.word(W_JOIN) == J_FOOT)


def chase(st):
    return st["entry"] > 0 and st["entry"] <= st["pos"] <= st["entry"] + 4


def tap(s, *b, after=1.6):
    want = {"up": 0x1000, "triangle": 0x10}
    m = sum(want.get(x, 0) for x in b)
    s.hold(*b)
    t = time.time()
    while (s.word(0x8009705C) & m) != m and time.time() - t < 3:
        time.sleep(0.005)
    frames(s, 3); s.release(); time.sleep(after)


def wheel_speed(s):
    v = s.word(0x8009B0A4 + 0x104)
    return v - (1 << 32) if v >> 31 else v


def stop(s, secs=6.0):
    t = time.time()
    while abs(wheel_speed(s)) > 9000 and time.time() - t < secs:
        s.hold("square" if wheel_speed(s) > 0 else "cross"); time.sleep(0.04); s.release(); time.sleep(0.03)
    time.sleep(0.3)


def step(s, name):
    st = state(s)
    s.record(name, detail=str(st))
    return st


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(2)
    a = step(s, "start")
    s.check("start: normal music (copmusic 0)", a["copmusic"] == 0, str(a))
    s.poke32(FELONY, 0x400); time.sleep(3)
    b = step(s, "felony 0x400")
    s.check("chase music starts (copmusic 1, song at the chase cue)", b["copmusic"] == 1 and chase(b), str(b))
    s.audio("c246_chase", secs=2.0)
    s.poke32(FELONY, 0); s.poke32(PURSUIT, 0); time.sleep(3)
    c = step(s, "chase over (felony 0)")
    s.check("chase over: the chase music keeps playing", c["copmusic"] == 1 and c["pos"] >= c["entry"] > 0, str(c))
    for _ in range(6):
        stop(s)
        tap(s, "up", "triangle", after=1.4)
        if s.word(W_JOIN) == J_FOOT:
            break
    time.sleep(1.0)
    d = step(s, "got out")
    s.check("got out", d["foot"])
    if ON:
        s.check("got out: normal music again (song position < the chase cue, copmusic held 2)",
                d["copmusic"] == 2 and 0 <= d["pos"] < d["entry"], str(d))
    else:
        s.check("CHI_C246=0: the chase music stays", d["copmusic"] == 1, str(d))
    s.audio("c246_out", secs=2.0)
    blk, size = block_info(s)
    tc = blk + size - 28 if blk else None                  # Q105 test aid word (CHI_C245_TEST=1): 'a pursuit is on'
    if tc and C248:
        s.poke32(tc, 1); time.sleep(0.3)
        tap(s, "triangle", after=2.0)
        r = step(s, "TRIANGLE during a pursuit (forced)")
        s.check("Q105: no car can be entered during a pursuit", r["foot"] and "TRIANGLE refused" in log_text(s), str(r))
        s.poke32(tc, 0)
    lost = wait_lost(s)
    s.record("pursuit lost", detail="%s after %.1f s" % (lost[0], lost[1]))
    tap(s, "triangle", after=2.5)
    e = step(s, "back in")
    s.check("back in the own car (pursuit lost: entering works again)", not e["foot"])
    s.poke32(FELONY, 0x400); s.poke32(PURSUIT, 0); time.sleep(0.2); s.poke32(PURSUIT, 0)
    f0 = state(s)
    t0 = time.time(); f = None
    while time.time() - t0 < 2.0:
        f = state(s)
        if f["pursuit"] > 0:
            break
        time.sleep(0.1)
    s.record("car with a felony meter, no pursuit", detail=str(f))
    if not ON:
        s.poke32(FELONY, 0); return
    if 0 < f["pursuit"] < 0x80000000:                      # the cops really found him within the window: a new pursuit
        f = f0
    if 0 < f["pursuit"] < 0x80000000:
        s.record("felony car: the cops saw him at once (a real pursuit): not judged here", detail=str(f))
    else:
        s.check("a car with a felony meter: the normal music stays", f["copmusic"] == 2 and not chase(f), str(f))
    force_pursuit(s)
    g = step(s, "pursuit")
    s.check("a new pursuit: chase music again", g["copmusic"] == 1 and chase(g), str(g))
    s.audio("c246_chase2", secs=2.0)
    # Q105 scenario: Tanner ends up in a car while a chase runs -> chase music at once
    s.poke32(FELONY, 0); s.poke32(PURSUIT, 0); time.sleep(1.0)
    for _ in range(6):
        stop(s)
        tap(s, "up", "triangle", after=1.4)
        if s.word(W_JOIN) == J_FOOT:
            break
    h = step(s, "got out again")
    s.check("got out again: normal music", h["foot"] and h["copmusic"] == 2 and 0 <= h["pos"] < h["entry"], str(h))
    lost = wait_lost(s)
    s.record("pursuit lost (2)", detail="%s after %.1f s" % (lost[0], lost[1]))
    tap(s, "triangle", after=0.05)
    t0 = time.time()
    while time.time() - t0 < 4.0 and s.word(0x80096C70) != 1:
        s.poke32(FELONY, 0x400); s.poke32(PURSUIT, 1); time.sleep(0.02)
    time.sleep(1.5)
    k = step(s, "in a car while a chase runs (scenario)")
    s.check("Q105 scenario: in a car during a chase -> chase music at once", not k["foot"] and k["copmusic"] == 1 and chase(k), str(k))
    s.poke32(FELONY, 0)


def log_text(s):
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    return open(logs[-1], errors="replace").read() if logs else ""


def block_info(s):
    addr = size = None
    for l in log_text(s).splitlines():
        if "C204 block at" in l:
            addr = int(l.split("C204 block at ")[1].split()[0], 16); size = int(l.split("(")[1].split()[0])
    return addr, size


def chase_live(s):
    p = s.word(PURSUIT)
    if 0 < p < 0x80000000 and s.word(FELONY) >= 0x293:
        return True
    raw = s.ram(0x80098950, 22 * 0x50)
    return any(raw[i * 0x50 + 1] == 4 for i in range(22))


def wait_lost(s, secs=float(os.environ.get("LOST_WAIT", "60"))):
    """until no cop pursues; after 8 s Tanner is moved 12000 away (block t.x / t.z) so the cops lose sight of him and
    Driver 1 drops the pursuit by its own rule (hidden > 50 frames); TEST_BRING then brings the own car"""
    t0 = time.time(); moved = False
    blk, size = block_info(s)
    while time.time() - t0 < secs:
        s.poke32(FELONY, 0)
        if not chase_live(s):
            return True, time.time() - t0
        if not moved and blk and time.time() - t0 > 8:
            x, z = s.word(blk + 60), s.word(blk + 68)
            s.poke32(blk + 60, (x + 12000) & 0xFFFFFFFF); s.poke32(blk + 68, (z + 12000) & 0xFFFFFFFF)
            moved = True; s.record("Tanner moved out of the cops' sight")
        time.sleep(0.25)
    return False, time.time() - t0


def force_pursuit(s):
    t0 = time.time()                    # the cops pursue: forced (D1 rewrites the word each frame) or for real
    while time.time() - t0 < float(os.environ.get("PURSUIT_WAIT", "25")):
        s.poke32(FELONY, 0x400)
        if time.time() - t0 < 3:
            s.poke32(PURSUIT, 1)
        if s.word(0x80096C70) == 1:
            break
        time.sleep(0.02)
    time.sleep(2.0)

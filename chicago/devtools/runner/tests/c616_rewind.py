"""C616 (Infrastructure #197): does a state restore (rewind / slot load) bring EVERYTHING back? (probe 56 F30: "Rewind sometimes
messes up and unloads stuff in memory").

Double-restore method: Take a Ride CITY, drive PRE s, save slot 6 (state S). (A) load S at once (the plugin's host caches still
match S) and record per-vblank digests (c205_digest: RAM / GPU+VRAM / SPU / CD partitions) for N vblanks with neutral input,
plus RAM + mod memory + VRAM images at the game vblank S+K. Drive DRIVE s (regions, areas, spawns, events: the host caches
move on). (B) load S again, the same digests / images. A deterministic restore gives B == A frame for frame; every partition
that differs (first game vblank, the RAM / mod-memory word ranges that differ at S+K) is host state the state did not carry.
MODE=rewind: (B) is a real rewind instead of the slot load (needs DT_HIDDENVK=1 for snapshots; STEP snapshots back).
Run: bash devtest/infra197/run.sh c616_rewind CITY=havana [DRIVE=30] [N=240] [K=90]"""
import json, os, socket, sys, time
from pathlib import Path

CITY = os.environ.get("CITY", "chicago")
PRE = float(os.environ.get("PRE", "3"))
DRIVE = float(os.environ.get("DRIVE", "30"))
N = int(os.environ.get("N", "240"))
K = int(os.environ.get("K", "90"))
MODE = os.environ.get("MODE", "slot")
SESSION = dict(day=os.environ.get("DAY", "var_m56c_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m56c_chi_night.lev"), s4=True)
VBL = 0x80095250
MOD0, MODN = 0x9F000000, 0x00200000          # mod memory window read for the images (expansion area)


def cmd(port, **kw):
    c = socket.create_connection(("127.0.0.1", port), timeout=60)
    c.sendall((json.dumps(kw) + "\n").encode()); buf = b""
    while not buf.endswith(b"\n"):
        d = c.recv(1 << 20)
        if not d: break
        buf += d
    return json.loads(buf.decode().splitlines()[0])


def neutral(s):
    try:
        s.release()
    except Exception:
        s.d.cmd("clear_input")


def images(s, tag, vb_target):
    t0 = time.time()
    while s.word(VBL) < vb_target and time.time() - t0 < 30:
        time.sleep(0.005)
    vb = s.word(VBL)
    ram = s.d.ram_all()
    mod = b"".join(s.ram(MOD0 + k, 0x10000) for k in range(0, MODN, 0x10000))
    (s.dir / ("ram_%s.bin" % tag)).write_bytes(ram)
    (s.dir / ("mod_%s.bin" % tag)).write_bytes(mod)
    try:
        import numpy as np
        np.save(s.dir / ("vram_%s.npy" % tag), s.d.vram())
    except Exception as e:
        s.record("vram image", ok=False, detail=str(e))
    s.screenshot("shot_" + tag)
    s.record("images %s" % tag, detail="game vblank %d (target %d)" % (vb, vb_target))
    return vb


def restore(s, tag, slot_vb):
    path = str(s.dir / ("dig_%s.txt" % tag))
    neutral(s)
    if tag == "B" and MODE == "rewind":
        r = cmd(s.port, cmd="rewind", op="go", delta=-int(os.environ.get("STEP", "3")), id=1)
        s.record("rewind", detail=str(r)[:200])
    else:
        r = cmd(s.port, cmd="savestate", op="load", slot=6, id=1)
        s.record("load slot 6 (%s)" % tag, detail=str(r)[:200])
    cmd(s.port, cmd="c205_digest", n=N, path=path, id=2)
    vb0 = s.word(VBL)
    s.record("restored %s" % tag, detail="game vblank now %d (saved at %d)" % (vb0, slot_vb))
    vb = images(s, tag, (slot_vb if MODE != "rewind" or tag == "A" else vb0) + K)
    time.sleep(max(0.5, N / 60.0 - K / 60.0 + 1.0))
    return path


def digests(path):
    out = {}
    try:
        for l in open(path):
            p = l.split()
            if len(p) >= 9:
                out[int(p[1], 16)] = p[2:9]       # game vblank -> cpu clk tim ram av spu cd
    except OSError:
        pass
    return out


def rewind_rounds(s):
    """MODE=real (DT_HIDDENVK=1, rewind on): per round drive straight, stop, shot A (+ the ring count), drive DRIVE s with turns
    (regions / areas / spawns), rewind back to A's snapshot, shot B. Same place + same frame window -> B must show what A
    showed (world, textures, cars' models); differences are listed per round (mean abs diff, position)."""
    import numpy as np
    from PIL import Image
    s.poke32(0x8009681C, 1)
    s.menu("take_a_ride/" + CITY); s.wait_world(what="start")
    h = s.car(0)[3]
    out = []
    for k in range(int(os.environ.get("ROUNDS", "3"))):
        s.drive(PRE, h); neutral(s); time.sleep(2.5)
        slot = MODE == "slotrounds"
        c0 = 0 if slot else cmd(s.port, cmd="rewind", op="cancel", id=1).get("count", 0)
        if slot: cmd(s.port, cmd="savestate", op="save", slot=6, id=1); time.sleep(0.3)
        pa = s.pos(); a = s.screenshot("A%d" % k)
        time.sleep(0.6)
        c1 = 0 if slot else cmd(s.port, cmd="rewind", op="cancel", id=1).get("count", 0)
        s.drive(DRIVE, None); neutral(s)
        c2 = 0 if slot else cmd(s.port, cmd="rewind", op="cancel", id=1).get("count", 0)
        back = max(1, c2 - c1 + 1)
        r = cmd(s.port, cmd="savestate", op="load", slot=6, id=2) if slot else cmd(s.port, cmd="rewind", op="go", delta=-back, id=2)
        time.sleep(0.4)
        pb = s.pos(); b = s.screenshot("B%d" % k)
        ia, ib = np.asarray(Image.open(a).convert("RGB"), int), np.asarray(Image.open(b).convert("RGB"), int)
        dif = float(np.abs(ia - ib).mean())
        d = ((pa[0] - pb[0]) ** 2 + (pa[2] - pb[2]) ** 2) ** 0.5
        out.append((k, dif, d))
        s.record("round %d" % k, detail="ring %d/%d/%d back %d -> %s; A pos %s B pos %s (dist %.0f); shot diff %.1f" % (c0, c1, c2, back, str(r)[:80], pa, pb, d, dif))
        time.sleep(1.0)
    n_re = 0
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    if logs: n_re = open(logs[-1], errors="replace").read().count("reapplied mod plan")
    s.check("C616 rewinds happened", n_re >= len(out), "reapplied x%d" % n_re)
    s.check("C616 alive after the rewinds", s.alive(), "")


def midload(s):
    """MODE=midload: the state is saved WHILE Driver 1 loads an area (loading word set, CD spool in flight) - what a rewind
    snapshot can hold any time; drive on, load it, settle: the loading word must clear, the loaded area must be one of the
    region's areas, the world drawn (shot) - per round."""
    from runner.session import AREA, LOADING, REGION
    s.poke32(0x8009681C, 1)
    s.menu("take_a_ride/" + CITY); s.wait_world(what="start")
    ok_all = True
    for k in range(int(os.environ.get("ROUNDS", "3"))):
        t0 = time.time(); got = False
        s.hold("cross")
        while time.time() - t0 < 40:
            if s.word(LOADING) != 0:
                cmd(s.port, cmd="savestate", op="save", slot=6, id=1); got = True; break
            if int(time.time() - t0) % 6 == 5: s.hold("cross", "right")
            else: s.hold("cross")
            time.sleep(0.02)
        st = "area %d region %d loading %d" % (s.word(AREA), s.word(REGION), s.word(LOADING))
        s.drive(DRIVE, None); neutral(s)
        if not got:
            s.record("round %d" % k, ok=False, detail="no area load seen in 40 s"); continue
        cmd(s.port, cmd="savestate", op="load", slot=6, id=2)
        time.sleep(6.0)
        reg, areas, area = s.region_areas()
        ld = s.word(LOADING)
        shot = s.screenshot("M%d" % k)
        ok = ld == 0 and area in areas
        ok_all &= ok
        s.record("round %d" % k, ok=ok, detail="saved at (%s); after load + 6 s: region %d areas %s loaded area %d loading %d" % (st, reg, areas, area, ld))
    s.check("C616 mid-load restores settle (area loaded, loading word clear)", ok_all, "")
    s.check("C616 alive", s.alive(), "")


def run(s):
    if MODE == "midload":
        return midload(s)
    if MODE in ("real", "slotrounds"):
        return rewind_rounds(s)
    s.poke32(0x8009681C, 1)                                   # Invincibility: the drive must not end the run
    s.menu("take_a_ride/" + CITY); s.wait_world(what="start")
    h = s.car(0)[3]
    s.drive(PRE, h)
    neutral(s); time.sleep(1.0)
    r = cmd(s.port, cmd="savestate", op="save", slot=6, id=1); time.sleep(0.5)
    slot_vb = s.word(VBL)
    s.record("save slot 6", detail="%s; game vblank ~%d, pos %s" % (str(r)[:120], slot_vb, s.pos()))
    pa = restore(s, "A", slot_vb)
    s.drive(DRIVE, None if os.environ.get("TURN", "1") == "1" else h)
    s.record("drove", detail="pos %s region %d" % (s.pos(), s.word(0x80097334)))
    pb = restore(s, "B", slot_vb)
    da, db = digests(pa), digests(pb)
    common = sorted(set(da) & set(db))
    names = ("cpu", "clk", "tim", "ram", "av", "spu", "cd")
    first = {}
    for vb in common:
        for i, n in enumerate(names):
            if n not in first and da[vb][i] != db[vb][i]:
                first[n] = vb
    s.record("digests", detail="%d / %d lines, %d common game vblanks %s..%s; first differing: %s" % (
        len(da), len(db), len(common), common[0] if common else "-", common[-1] if common else "-",
        ", ".join("%s @%d" % (k, v) for k, v in first.items()) or "none"))
    ra, rb = (s.dir / "ram_A.bin").read_bytes(), (s.dir / "ram_B.bin").read_bytes()
    ma, mb = (s.dir / "mod_A.bin").read_bytes(), (s.dir / "mod_B.bin").read_bytes()

    def ranges(a, b, base):
        out, cur = [], None
        for k in range(0, min(len(a), len(b)), 4):
            if a[k:k + 4] != b[k:k + 4]:
                if cur and k - cur[1] <= 64: cur[1] = k
                else:
                    cur = [k, k]; out.append(cur)
        return ["%08X..%08X" % (base + x, base + y + 3) for x, y in out]
    rr, mr = ranges(ra, rb, 0x80000000), ranges(ma, mb, MOD0)
    s.record("RAM A vs B", detail="%d ranges: %s" % (len(rr), " ".join(rr[:40])))
    s.record("mod memory A vs B", detail="%d ranges: %s" % (len(mr), " ".join(mr[:40])))
    s.check("C616 alive after the restores", s.alive(), "")

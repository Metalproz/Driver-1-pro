"""C230 (user 07.11., probe 43: NY crash, "it didnt load a full area of the map"): region loads that land shifted on
the disc. Take a Ride CITY (default ny), Invincibility on, POSE="x,z,heading" optional, drive SECS s in a pattern
(straight STRAIGHT s, hard turn TURN s, ...) and check every region slot after each load: Driver 1's LoadRegionData
0x800342D4 queues roadm -> barrel +0, roadh -> +0x1000, cell ptrs, cell data, cell objects and the PVS -> barrel +0
LAST, so a slot whose load finished (loading_region 0x8009728C[slot] == -1) must start with the PVS offset table:
one word per cell (& 0x3FFFFFFF; 0 = no PVS = all visible), the smallest other one = 4 x cells (30 x 30 -> 0xE10), all inside the barrel. The user's hang dump had slot 1 holding the objects'
last sector at +0 and the PVS shifted by 0x800 (every chunk of that load one sector late) -> the cop PVS decode
FUN_8003A270 ran past its buffer into the interrupt chain 0x800CFFCC (FAIL-FAST 0x00010100).
On a bad slot: CD command / sector / DMA history + RAM are saved (bad_*.json / ram_bad.bin) and the test fails.
Env as c217_pop (PROBE + run_env, RUNNER_XDRAW, RUNNER_UNCAP); NIGHT=1; STOP_BAD=0 keeps driving after a bad slot.
MODE=pose: teleport bursts instead (random map points, SEED, HOLD s each, STEP=n = hops of up to n units).
HOLD_HEADING=1: the straight parts hold the heading (long straights cross more regions)."""
import json, math, os, time
from runner import session as _session
dt = _session.dt

CITY = os.environ.get("CITY", "ny")
SECS = float(os.environ.get("SECS", "120"))
_PENV = _session.probe_env(default_newest=False) if os.environ.get("PROBE") else {}
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, dev_mode=True, env=_PENV)
INV = 0x8009681C
UNPACKED, LOADING, BARRELS, RSIZE, NREG = 0x800A8024, 0x8009728C, 0x800AA7E8, 0x8009733C, 0x80097304
INFO, OFFS = 0x80097254, 0x800972AC


def slots(s):
    """-> list of (slot, region, loading, word0, ok) for the 4 region slots"""
    rs = s.word(RSIZE)
    want = 4 * rs * rs
    unp = [s.word(UNPACKED + 4 * k) for k in range(4)]
    ld = s.ram(LOADING, 8)
    ld = [int.from_bytes(ld[2 * k:2 * k + 2], "little", signed=True) for k in range(4)]
    nreg, offs = s.word(NREG), s.word(OFFS)
    out = []
    for k in range(4):
        reg = unp[k]
        if ld[k] != -1 or not 0 <= reg < nreg:
            out.append((k, reg, ld[k], None, True)); continue
        o = int.from_bytes(s.ram(offs + 2 * reg, 2), "little")
        if o == 0xFFFF:                                   # empty region: the barrel keeps the previous PVS
            out.append((k, reg, ld[k], None, True)); continue
        raw = s.ram(s.word(BARRELS + 4 * k), want)
        offs_ = [int.from_bytes(raw[4 * i:4 * i + 4], "little") & 0x3FFFFFFF for i in range(want // 4)]
        nz = [v for v in offs_ if v]
        ok = not nz or (min(nz) == want and max(nz) < 0x10000)
        if not ok:                                        # shifted = the table one sector late (C230); else stale
            w800 = int.from_bytes(s.ram(s.word(BARRELS + 4 * k) + 0x800, 4), "little") & 0x3FFFFFFF
            ok = "shifted" if w800 == want else "stale"
        out.append((k, reg, ld[k], int.from_bytes(raw[:4], "little"), ok))
    return out


def run(s):
    s.menu("take_a_ride/%s%s%s" % (CITY, "/night" if os.environ.get("NIGHT") == "1" else "",   # #185 C544: CAR=N (car list entry)
                                   "/car=%s" % os.environ["CAR"] if os.environ.get("CAR") else "")); s.wait_world(what="start")
    s.poke32(INV, 1)
    if os.environ.get("POSE"):
        x, z, h = (float(v) for v in os.environ["POSE"].split(","))
        s.pose(int(x), int(z), math.radians(h))
    try:
        s.d.cmd("cdrom_command_history_clear"); s.d.cmd("cdrom_sector_history_clear")
    except Exception:
        pass
    wtr = os.environ.get("WTRACE")                        # "lo,hi": RAM-write trace of the reader's words, dumped on a bad slot
    if wtr:
        lo, hi = wtr.split(",")
        s.d.cmd("wtrace_clear"); s.d.cmd("wtrace_range", lo=lo, hi=hi)
    straight, turn = float(os.environ.get("STRAIGHT", "4")), float(os.environ.get("TURN", "1.0"))
    st = {"loads": 0, "bad": [], "seen": set(), "checks": 0, "stale": set()}
    stop_bad = os.environ.get("STOP_BAD", "1") == "1"

    def tick(_s=None):
        try:
            sl = slots(s)
        except Exception:
            return False
        st["checks"] += 1
        for k, reg, ld, w0, ok in sl:
            if w0 is not None and (k, reg) not in st["seen"]:
                st["seen"].add((k, reg)); st["loads"] += 1
            if ok is not True:
                time.sleep(0.3)                           # re-read: a load may just have started
                again = [x for x in slots(s) if x[0] == k][0]
                if again[4] is True or again[1] != reg:
                    continue
                if again[4] == "stale" and os.environ.get("STALE_STOP") != "1":                   # teleport artefact (a region marked loaded whose data never
                    if (k, reg) not in st["stale"]:       # came; runner README 'pose'), not the C230 shift: noted only
                        st["stale"].add((k, reg)); s.record("stale_slot", detail="slot %d region %d" % (k, reg))
                    continue
                if any(b["slot"] == k and b["region"] == reg for b in st["bad"]):
                    continue
                b = {"kind": again[4], "slot": k, "region": reg, "word0": "%08X" % (w0 & 0xFFFFFFFF), "fc": s.word(0x800970D8),
                     "pos": list(s.pos())}
                st["bad"].append(b)
                s.record("bad_slot", ok=False, detail=json.dumps(b))
                for cmd, kw in (("cdrom_command_history", {}), ("cdrom_sector_history", {"count": 400}),
                                ("dma_cdrom_history", {})) + ((("wtrace_dump", {"count": 4000, "newest": 1}),) if wtr else ()):
                    try:
                        (s.dir / ("bad%d_%s.json" % (len(st["bad"]), cmd))).write_text(json.dumps(s.d.cmd(cmd, **kw)), encoding="utf-8")
                    except Exception as e:
                        s.record("hist", ok=False, detail="%s: %s" % (cmd, e))
                try:
                    (s.dir / ("ram_bad%d.bin" % len(st["bad"]))).write_bytes(s.ram(0x80000000, 0x200000))
                except Exception as e:
                    s.record("ram", ok=False, detail=str(e))
                if stop_bad:
                    return True
        return False

    t0 = time.time(); seg = 0
    mode = os.environ.get("MODE", "drive")
    if mode == "pose":                                    # teleport bursts: each jump queues 2-4 region loads
        import random
        rnd = random.Random(int(os.environ.get("SEED", "1")))
        half = (s.word(0x80096A24) * 3000) // 2 - 20000
        y = s.pos()[1]
        while time.time() - t0 < SECS and not (st["bad"] and stop_bad):
            x, z = rnd.randint(-half, half), rnd.randint(-half, half)
            if os.environ.get("STEP"):                    # short hops (one region-ish) from the current place
                p = s.pos(); st_ = int(os.environ["STEP"])
                x = max(-half, min(half, p[0] + rnd.randint(-st_, st_))); z = max(-half, min(half, p[2] + rnd.randint(-st_, st_)))
            s._write_pose(x, y, z, 0.0)
            if wtr and os.environ.get("ROLL") == "1":     # rolling copy of the traces (a crash takes the debug server with it)
                for cmd, kw in (("wtrace_dump", {"count": 2048, "newest": 1}), ("cdrom_sector_history", {"count": 200}),
                                ("cdrom_command_history", {})):
                    try:
                        (s.dir / ("roll_%s.json" % cmd)).write_text(json.dumps(s.d.cmd(cmd, **kw)), encoding="utf-8")
                    except Exception:
                        pass
            t1 = time.time()
            while time.time() - t1 < float(os.environ.get("HOLD", "4")):
                if tick():
                    break
                if wtr and os.environ.get("ROLL") == "1":
                    try:
                        (s.dir / "roll_wtrace_dump.json").write_text(json.dumps(s.d.cmd("wtrace_dump", count=2048, newest=1)), encoding="utf-8")
                        (s.dir / "roll_cdrom_sector_history.json").write_text(json.dumps(s.d.cmd("cdrom_sector_history", count=200)), encoding="utf-8")
                        (s.dir / "roll_cdrom_command_history.json").write_text(json.dumps(s.d.cmd("cdrom_command_history")), encoding="utf-8")
                    except Exception:
                        pass
                time.sleep(0.1)
            seg += 1
        s._release_pose()
    while mode == "drive" and time.time() - t0 < SECS:
        if st["bad"] and stop_bad:
            break
        if seg % 2 == 0:
            s.drive(straight, s.car(0)[3] if os.environ.get("HOLD_HEADING") == "1" else None, on_tick=tick)
        else:
            s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << dt.BTN["cross"]) & ~(1 << dt.BTN["right" if seg % 4 == 1 else "left"])))
            t1 = time.time()
            while time.time() - t1 < turn:
                if tick():
                    break
                time.sleep(0.1)
            s.release()
        seg += 1
        if s.p.poll() is not None:
            raise _session.StepFailed("game exited")
    s.record("summary", detail="%d slot loads seen, %d checks, %d shifted, %d stale (teleport)" % (st["loads"], st["checks"], len(st["bad"]), len(st["stale"])))
    s.check("no shifted region load", not st["bad"], json.dumps(st["bad"])[:300])

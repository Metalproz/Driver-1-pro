"""#119 C376: worst-case depth of Driver 1's interrupt-handler stack (libetc intr.c, top 0x80094328, zone 0x80093310..).

Attaches to a running test copy (headless dt.launch / runner) on PORT and arms a RAM-write trace on the zone; every few
seconds it reads the newest trace entries and keeps the lowest address written by guest code that ran with sp inside the
zone (= a real stack write; plugin vblank writes and exe-load writes have another sp). Prints one summary line per poll
and a final verdict. Run it beside a runner test (it is read-only apart from the trace ring).

    python stackdepth.py PORT SECONDS [OUTJSON]
"""
import json, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import dt  # noqa: E402

LO, HI = 0x00093310, 0x00094328


def main():
    port, secs = int(sys.argv[1]), float(sys.argv[2])
    out = sys.argv[3] if len(sys.argv) > 3 else None
    d = dt.Dbg(port, timeout=120)
    d.cmd("wtrace_clear")
    d.cmd("wtrace_range", lo="0x%08X" % LO, hi="0x%08X" % HI)
    best, best_e, n_stack, polls = HI, None, 0, 0
    per_sp = {}
    end = time.time() + secs
    while time.time() < end:
        time.sleep(1)
        try:
            r = d.cmd("wtrace_dump", count=12000, newest=1, addr_lo="0x%08X" % LO, addr_hi="0x%08X" % HI)
        except Exception:
            try:
                d = dt.Dbg(port, timeout=60)          # the game restarted (a test loop): attach again
                d.cmd("wtrace_range", lo="0x%08X" % LO, hi="0x%08X" % HI)
            except Exception:
                pass                                  # no game right now: keep trying until SECONDS are up
            continue
        polls += 1
        for e in r.get("entries", r.get("writes", [])) or []:
            try:
                a = int(e["addr"], 16) & 0x1FFFFFFF
                sp = int(e.get("sp", "0"), 16) & 0x1FFFFFFF
            except (KeyError, ValueError):
                continue
            if not (LO <= sp < HI + 0x40) or not (sp <= a < sp + 0x400):   # a frame write: at / above sp
                continue
            n_stack += 1
            if a < best:
                best, best_e = a, e
        try:
            d.cmd("wtrace_clear")
            d.cmd("wtrace_range", lo="0x%08X" % LO, hi="0x%08X" % HI)
        except Exception:
            break
        print("poll %d: lowest stack write %08X (%d stack writes seen)" % (polls, 0x80000000 | best, n_stack), flush=True)
    res = dict(lowest="0x%08X" % (0x80000000 | best), depth=HI - best, stack_writes=n_stack, polls=polls, entry=best_e)
    print("RESULT", json.dumps(res)[:600])
    if out:
        Path(out).write_text(json.dumps(res, indent=1))


if __name__ == "__main__":
    main()

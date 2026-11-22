"""C306 refscan (Infrastructure #95 10.11.): who references an exe address range? Every reference form Driver 1 and its
overlays use: jal / j targets, 32-bit words (KSEG0 0x80xxxxxx and the low form 0x00xxxxxx), lui + addiu / ori / load / store
pairs in BOTH forms (lui 0x8007 and lui 0x0008 = the KUSEG callback pointers libmcrd registers, which the old scans missed),
and gp-relative accesses (exe + overlays share gp 0x80096770). Sources: the stock exe (disc/SLUS_008.42.orig) and the
overlays CRED / FRONTEND / IVIEW / MCARD / DT*.BIN from the disc image.

    python refscan.py RANGE [RANGE ...]      RANGE = 0x8007865C..0x80078798 : inbound references (outside the range)
    python refscan.py --caves                every patched run of >= 4 words in disc/SLUS_008.42 (vs .orig): referenced?
    python refscan.py --zones                the LIVE (stack-reachable) RAM zones below (#119 C376)
    python refscan.py --live LO HI           function liveness in LO..HI (functions split at 'jr ra'; live = referenced
                                             from outside the range, from data / overlays, or from a live function)

Caveats: 'jr ra' splitting cuts functions with early returns (Ghidra xrefs, D:/recomps/tools/ghq.py, settle those);
a referenced data word can be a coincidental constant (check the source). A cave is only safe when nothing references
its range AND it is not inside a live function: run --live over the surrounding library and check Ghidra."""
import struct, sys
from pathlib import Path

APP = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(APP / "driver_personal" / "chicago"))
import psxiso  # noqa: E402

B, GP = 0x80010000, 0x80096770
OVL = ("/DRIVER/CRED.BIN", "/DRIVER/FRONTEND.BIN", "/DRIVER/IVIEW.BIN", "/DRIVER/MCARD.BIN", "/DRIVER/DTC.BIN",
       "/DRIVER/DTF.BIN", "/DRIVER/DTI.BIN", "/DRIVER/DTL.BIN", "/DRIVER/DTM.BIN", "/DRIVER/DTN.BIN")


def load():
    orig = (APP / "disc" / "SLUS_008.42.orig").read_bytes()[0x800:]
    cur = (APP / "disc" / "SLUS_008.42").read_bytes()[0x800:]
    blobs = {"exe": orig}
    with psxiso.Disc(str(APP / "disc" / "disc1.bin")) as d:
        for p in OVL:
            blobs[p] = d.get(p)
    return orig, cur, blobs


def refs(blobs):
    """(target KSEG0, source (exe address or overlay name), kind)"""
    out = []
    for n, b in blobs.items():
        ws = struct.unpack_from("<%dI" % (len(b) // 4), b, 0)
        for i, w in enumerate(ws):
            src = (B + 4 * i) if n == "exe" else n
            op = w >> 26
            if op in (2, 3):
                out.append((0x80000000 | ((w & 0x3FFFFFF) << 2), src, "j"))
            if (w >> 24) in (0, 0x80) and w & 0x00FFFFFF:
                out.append((w | 0x80000000, src, "word"))
            if op == 15:
                imm, rt = w & 0xFFFF, (w >> 16) & 31
                for k in range(1, 24):
                    if i + k >= len(ws):
                        break
                    w2 = ws[i + k]
                    op2 = w2 >> 26
                    if op2 in (9, 13, 32, 33, 34, 35, 36, 37, 38, 40, 41, 42, 43, 46) and ((w2 >> 21) & 31) == rt:
                        s = w2 & 0xFFFF
                        full = ((imm << 16) + ((s - 0x10000) if (s & 0x8000 and op2 != 13) else s)) & 0xFFFFFFFF
                        if (full >> 24) in (0, 0x80):
                            out.append((full | 0x80000000, src, "lui"))
                    if op2 == 15 and ((w2 >> 16) & 31) == rt:
                        break
            if ((w >> 21) & 31) == 28 and op in (9, 32, 33, 34, 35, 36, 37, 38, 40, 41, 42, 43, 46):
                s = w & 0xFFFF
                out.append(((GP + ((s - 0x10000) if s & 0x8000 else s)) & 0xFFFFFFFF, src, "gp"))
    return out


# #119 C376: RAM that is LIVE at runtime although the exe image has no reference to it (a stack). Never put caves or plugin
# words here. intr.c's environment (memclr of 0x41A words at the interrupt init) holds the interrupt-handler stack (top
# 0x80094328, growing down); the plugin's older 'zero-block' words sit at its bottom. Measured worst case (devtools/
# stackdepth.py, NOTES '#119'): see STACK_LOW. Everything from STACK_LOW - MARGIN up is stack (R4 caves / C287 nodes sit
# just below it and rely on that); below it the zone is only reachable by a fault: C376 (GlobalTimeStep ran on this stack
# after a handler was abandoned when Driver 1's spool queue overflowed and a runaway CD read wiped the kernel, C374).
STACK_LOW, MARGIN = 0x80093FC0, 0x80   # deepest write ever seen (C183); #119 measured 0x800941C8 over 30+ M9 runs
LIVE = [(0x80093310, 0x80094378, "intr.c environment + interrupt-handler stack (top 0x80094328)"),
        (STACK_LOW - MARGIN, 0x80094328, "interrupt-handler stack: measured depth + margin (never usable)"),
        (0x800938B0, 0x800939D0, "C376: GlobalTimeStep's frame when it ran on the IRQ stack (sp 0x800938B0)"),
        (0x801FE000, 0x80200000, "main stack (top 0x801FFFF0)")]


def live_warn(lo, hi):
    for a, b, why in LIVE:
        if lo < b and a < hi:
            print("   WARNING: %08X..%08X overlaps LIVE %08X..%08X (%s)" % (lo, hi, a, b, why))


def inbound(R, lo, hi):
    return [(t, s, k) for t, s, k in R if lo <= t < hi and not (isinstance(s, int) and lo <= s < hi)]


def fmt(t, s, k):
    return "%08X <- %s (%s)" % (t, ("%08X" % s) if isinstance(s, int) else s, k)


def main():
    orig, cur, blobs = load()
    R = refs(blobs)
    W = lambda img, a: struct.unpack_from("<I", img, a - B)[0]
    if sys.argv[1:2] == ["--zones"]:
        for a, b, why in LIVE:
            print("%08X..%08X  %s" % (a, b, why))
        return
    if sys.argv[1:2] == ["--caves"]:
        runs, a, start = [], B, None
        end = B + len(orig)
        while a < end:
            ch = W(orig, a) != W(cur, a)
            if ch and start is None:
                start = a
            if not ch and start is not None:
                if a - start >= 16:
                    runs.append((start, a))
                start = None
            a += 4
        for lo, hi in runs:
            ib = inbound(R, lo, hi)
            print("%08X..%08X %3d w  %s" % (lo, hi, (hi - lo) // 4, "; ".join(fmt(*x) for x in ib[:4]) if ib else "no inbound reference"))
        return
    if sys.argv[1:2] == ["--live"]:
        lo, hi = int(sys.argv[2], 16), int(sys.argv[3], 16)
        live_warn(lo, hi)
        starts = sorted({lo} | {a + 8 for a in range(lo, hi, 4) if W(orig, a) == 0x03E00008 and a + 8 < hi})
        fn = lambda a: max(s for s in starts if s <= a)
        inb = {s: [] for s in starts}
        for t, s, k in R:
            if lo <= t < hi and not (isinstance(s, int) and lo <= s < hi and fn(s) == fn(t)):
                inb[fn(t)].append((t, s, k))
        live, ch = set(), True
        while ch:
            ch = False
            for f in starts:
                if f not in live and any(not isinstance(s, int) or not (lo <= s < hi) or fn(s) in live for t, s, k in inb[f]):
                    live.add(f); ch = True
        for i, f in enumerate(starts):
            e = starts[i + 1] if i + 1 < len(starts) else hi
            pat = any(W(orig, x) != W(cur, x) for x in range(f, e, 4))
            print("%08X..%08X %3d w %s%s  %s" % (f, e, (e - f) // 4, "LIVE" if f in live else "dead", " PATCHED" if pat else "",
                                                "; ".join(fmt(*x) for x in inb[f][:3])))
        return
    for r in sys.argv[1:]:
        lo, hi = (int(x, 16) for x in r.split(".."))
        ib = inbound(R, lo, hi)
        print("%08X..%08X: %d inbound" % (lo, hi, len(ib)))
        live_warn(lo, hi)
        for x in ib[:20]:
            print("   " + fmt(*x))


if __name__ == "__main__":
    main()

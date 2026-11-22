"""C252 (#64): offline check of FLCV3 (exe c252) against FLCV2 (C197) and the intended model.
For random v1 (= U x (16 + PPM)) and PPM in {0, 16, 48}: FLCV3(PPM 0 / 16) == FLCV2 and FLCV3(48) == 2 x FLCV2(16) for the same U.
Runs the assembled words with a tiny MIPS-I interpreter (delay slots, the subset FLCV uses)."""
import os, random, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import importlib
import capstone

md = capstone.Cs(capstone.CS_ARCH_MIPS, capstone.CS_MODE_MIPS32 + capstone.CS_MODE_LITTLE_ENDIAN)


def load(c252):
    os.environ["CHI_C252_EXE"] = "1" if c252 else "0"
    import exe_patches as e
    e = importlib.reload(e)
    words = e.asm(e.C197_FLCV, e.c197_code())
    return e, words


def s32(x): return ((x & 0xFFFFFFFF) ^ 0x80000000) - 0x80000000


def run(words, base, v1, ppm, ppm_addr):
    code = b"".join(struct.pack("<I", w) for w in words)
    ins = {i.address: i for i in md.disasm(code, base)}
    R = {"v1": v1, "t2": 0x1234, "a2": 0x5678, "zero": 0, "gp": 0x80096770}
    lo = 0
    pc, npc, steps = base, base + 4, 0
    def g(r): return R.get(r.lstrip("$"), 0)
    def st(r, v):
        r = r.lstrip("$")
        if r != "zero": R[r] = s32(v)
    while True:
        steps += 1
        assert steps < 200
        i = ins[pc]; m = i.mnemonic; ops = [o.strip() for o in i.op_str.split(",")] if i.op_str else []
        nnpc = npc + 4
        if m == "lw":
            off, reg = ops[1].split("(")
            addr = (g(reg[:-1]) + int(off, 0)) & 0xFFFFFFFF
            assert addr == ppm_addr, hex(addr)
            st(ops[0], ppm)
        elif m == "sra": st(ops[0], s32(g(ops[1])) >> int(ops[2], 0))
        elif m == "srl": st(ops[0], (g(ops[1]) & 0xFFFFFFFF) >> int(ops[2], 0))
        elif m == "sllv": st(ops[0], g(ops[1]) << (g(ops[2]) & 31))
        elif m == "addiu": st(ops[0], g(ops[1]) + int(ops[2], 0))
        elif m == "andi": st(ops[0], g(ops[1]) & int(ops[2], 0))
        elif m == "ori": st(ops[0], g(ops[1]) | int(ops[2], 0))
        elif m == "lui": st(ops[0], int(ops[1], 0) << 16)
        elif m == "mult": lo = s32(s32(g(ops[0])) * s32(g(ops[1])))
        elif m == "mflo": st(ops[0], lo)
        elif m == "slt": st(ops[0], 1 if s32(g(ops[1])) < s32(g(ops[2])) else 0)
        elif m == "move": st(ops[0], g(ops[1]))
        elif m == "nop": pass
        elif m in ("beq", "beqz", "bltz", "b"):
            if m == "beq": t = g(ops[0]) == g(ops[1]); tgt = int(ops[2], 0)
            elif m == "beqz": t = g(ops[0]) == 0; tgt = int(ops[1], 0)
            elif m == "bltz": t = s32(g(ops[0])) < 0; tgt = int(ops[1], 0)
            else: t = True; tgt = int(ops[0], 0)
            if t: nnpc = tgt
        elif m == "jr":
            nnpc = None
        else:
            raise SystemExit("unhandled " + m)
        if nnpc is None:                       # jr ra: run the delay slot, return
            pc = npc; i = ins[pc]
            if i.mnemonic != "nop":
                m = i.mnemonic; ops = [o.strip() for o in i.op_str.split(",")]
                raise SystemExit("delay slot after jr not modelled: " + m)
            return s32(R["v1"])
        pc, npc = npc, nnpc


def main():
    e2, w2 = load(False)
    base, ppm_addr = e2.C197_FLCV, e2.C180_PPM
    e3, w3 = load(True)
    print("FLCV2 %d words, FLCV3 %d words (end %08X, limit %08X)" % (len(w2), len(w3), base + 4 * len(w3), e3.C252_END))
    rnd = random.Random(252)
    bad = 0
    vals = [0, 1, -1, 15, 16, 0x3000, 0x6000, 0x9999, 0x12C00, -0x12C00] + [rnd.randint(-0x12C00, 0x12C00) for _ in range(20000)]   # U = fp >> 3, fp <= 0x96000
    for U in vals:
        for ppm in (0, 16):
            v = U * (16 + ppm)
            a, b = run(w2, base, v, ppm, ppm_addr), run(w3, base, v, ppm, ppm_addr)
            if a != b:
                bad += 1
                if bad < 5: print("mismatch PPM %d U %d: FLCV2 %d FLCV3 %d" % (ppm, U, a, b))
        n, u = run(w2, base, U * 32, 16, ppm_addr), run(w3, base, U * 64, 48, ppm_addr)
        want = 2 * n
        if (U * 64) >> 4 < 0:
            want = (U * 64) >> 4               # separating: C180's value (the doubled impulse of the ULTRA PPM)
        if u != want:
            bad += 1
            if bad < 10: print("ULTRA mismatch U %d: normal %d ultra %d want %d" % (U, n, u, want))
    print("%d inputs, %d mismatches" % (len(vals), bad))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()

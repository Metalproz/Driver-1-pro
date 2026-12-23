"""exe_patches.py — generate guarded main_exe patches that move Driver 1's
model pointer table (800 entries at 0x800A0E20) to expansion memory.

Every reference is a `lui rX, 0x000A` followed (before rX is redefined) by
addiu/lw/sw rY, 0x0E20+k(rX). Both instructions are retargeted to NEW_BASE.
The scan is exhaustive over the EXE text and refuses any lui whose register
is used for anything else before it is redefined (or a call clobbers it).
"""
from __future__ import annotations

import os, struct

OLD_BASE, OLD_END = 0x000A0E20, 0x000A1AA0     # 800 x 4 bytes
NEW_BASE = 0x80115600                          # S4a (20.10.): main RAM, 8 KB above Driver 1's heap start (the heap now
                                               # starts at 0x80117600, s4_patches); was 0x9F000000 (mod memory)
NEW_ENTRIES = 2048

MEMOPS = {0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x28, 0x29, 0x2A, 0x2B, 0x2E}
CALL_CLOBBERS = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 24, 25, 31}


def load_exe(path):
    data = open(path, "rb").read()
    assert data[:8] == b"PS-X EXE"
    t_addr, t_size = struct.unpack_from("<II", data, 0x18)
    return data[0x800:0x800 + t_size], 0x80000000 | (t_addr & 0x1FFFFFFF)


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def reads(w, r):
    op, rs, rt = w >> 26, (w >> 21) & 31, (w >> 16) & 31
    if op == 0:
        return r in (rs, rt)
    if op in (0x04, 0x05) or op in (0x28, 0x29, 0x2A, 0x2B, 0x2E):
        return r in (rs, rt)
    if op in (0x02, 0x03, 0x0F):
        return False
    return rs == r


def writes(w, r):
    op = w >> 26
    if op == 0:
        funct = w & 0x3F
        if funct in (0x08, 0x18, 0x19, 0x1A, 0x1B, 0x11, 0x13, 0x0C, 0x0D):
            return False
        return ((w >> 11) & 31) == r
    if op == 0x03:
        return r in CALL_CLOBBERS
    if op in (0x01, 0x02, 0x04, 0x05, 0x06, 0x07) or op in (0x28, 0x29, 0x2A, 0x2B, 0x2E):
        return False
    return ((w >> 16) & 31) == r


def find_sites(exe_path, window=48):
    img, base = load_exe(exe_path)
    n = len(img) // 4
    words = struct.unpack_from("<%dI" % n, img)
    sites = []
    for i, x in enumerate(words):
        if x >> 26 != 0x0F:
            continue
        r = (x >> 16) & 31
        hi = (x & 0xFFFF) << 16
        uses, bad = [], False
        j = i + 1
        while j < min(n, i + window):
            y = words[j]
            op = y >> 26
            if reads(y, r):
                if (op == 0x09 or op in MEMOPS) and ((y >> 21) & 31) == r:
                    uses.append((j, (hi + s16(y & 0xFFFF)) & 0x1FFFFFFF))
                else:
                    uses.append((j, None))
            # a jal's delay slot executes before the call clobbers registers
            if op == 0x03 and j + 1 < n and reads(words[j + 1], r):
                y2 = words[j + 1]
                if ((y2 >> 26) == 0x09 or (y2 >> 26) in MEMOPS) and ((y2 >> 21) & 31) == r:
                    uses.append((j + 1, (hi + s16(y2 & 0xFFFF)) & 0x1FFFFFFF))
                j += 1
            if writes(y, r) or op in (0x02,) or (op == 0 and (y & 0x3F) == 0x08):
                break
            j += 1
        hits = [(k, ea) for k, ea in uses if ea is not None and OLD_BASE <= ea < OLD_END]
        if not hits:
            continue
        others = [(k, ea) for k, ea in uses if ea is None or not (OLD_BASE <= ea < OLD_END)]
        sites.append({"lui": (base + 4 * i, x), "uses": [(base + 4 * k, words[k], ea) for k, ea in hits],
                      "conflicts": [(base + 4 * k, ea) for k, ea in others]})
    return sites


def patches(exe_path):
    out = []
    new_hi = (NEW_BASE + 0x8000) >> 16
    for site in find_sites(exe_path):
        if site["conflicts"]:
            raise RuntimeError("lui at %08X shares its register: %r" % (site["lui"][0], site["conflicts"]))
        pc, word = site["lui"]
        out.append((pc, word, (word & 0xFFFF0000) | new_hi, "lui -> 0x%04X" % new_hi))
        for upc, uword, ea in site["uses"]:
            new_ea = NEW_BASE + (ea - OLD_BASE)
            lo = (new_ea - (new_hi << 16)) & 0xFFFF
            out.append((upc, uword, (uword & 0xFFFF0000) | lo, "imm 0x%04X -> 0x%04X (entry %d)"
                        % (uword & 0xFFFF, lo, (ea - OLD_BASE) // 4)))
    return out


# --- cell objects buffer -> mod memory ---------------------------------------
# InitCellData (0x80039748) carves cell pointers, cell objects and cell data from
# the heap. Chicago's cell objects (~290 KB) do not fit in the 2 MB RAM, so the
# objects buffer is placed in mod memory (CD DMA can target it: local runtime
# change in dma.c) and its size is no longer taken from the heap.
CELL_OBJECTS_ADDR = 0x9F002000                 # after the 8 KB model table
CELL_OBJECTS_BYTES = 512 * 1024

CELL_PATCH = [
    # (address, original word, new word, note) -- S4a (20.10.): the cave S4C decides per level: with the S4 flag
    # (gp+0x1120 = 0x80097890, plugin CHI_S4=1) and objects + cell data ending below 0x801F5000 (the replay tape starts at 0x801FABBC; ~12-24 KB of later level allocations) the objects stay on the heap as in
    # Driver 1 (every D1 city), otherwise they go to the mod buffer 0x9F002000 (Chicago until its data diet)
    (0x800397CC, 0x3C010009, 0x03E0C021, "lui at,9 -> move t8, ra (InitCellData is a leaf)"),
    (0x800397D0, 0xAC257108, None, "sw a1,0x7108(at) -> jal S4C (cell objects: heap or mod buffer)"),
    (0x800397D4, 0x00A32821, 0x00000000, "addu a1,a1,v1 -> nop (S4C moves a1 past the objects on the heap path)"),
    (0x800397D8, 0x3C010009, 0x0300F821, "lui at,9 -> move ra, t8 (S4C returns at = 0x90000)"),
]


def cell_patches(exe_path):
    img, base = load_exe(exe_path)
    out = []
    for pc, old, new, note in CELL_PATCH:
        cur = struct.unpack_from("<I", img, pc - base)[0]
        if cur != old:
            raise RuntimeError("unexpected word at %08X: %08X" % (pc, cur))
        if new is None:
            new = asm(pc, ["jal 0x%08x" % _s1_labels()["S4C"]])[0]
        out.append((pc, old, new, note))
    return out


# --- primitive buffer guard ----------------------------------------------------
# Each frame's GPU primitives go to a fixed 0x1E000-byte buffer; when a frame
# overflows it, 0x800513D4 prints a message and parks in a `break` loop (that
# block is now skipped, see SPOOL_RESET), so an overflow silently overwrites
# what follows: buffer A runs into buffer B, buffer B into the road map tables
# at 0x80117220 (cars fell through the street; quay, 2026-10-10). Per frame the
# ground tiles are drawn first (TILE_LIMIT, tile guard), then every collected
# map object in one batch (0x80030ED0, called from 0x8002D664; Chicago peaked at
# 0x235A4 bytes). The batch loop now stops once the frame has used OBJ_LIMIT,
# leaving room for cars, skid marks (0x8002A084), effects and the HUD. The
# check lives in the overflow handler's dead printf/break block.
OBJ_LIMIT = 0x16800           # measured: cars, skid marks, effects and HUD after the objects need ~0x5A00
CAVE = 0x80051460
BATCH_NEXT, BATCH_LOOP, BATCH_EXIT = 0x80030F20, 0x80030F0C, 0x80030F2C
AT, V0, V1, T8, SP = 1, 2, 3, 24, 29


def _j(target):
    return (2 << 26) | ((target >> 2) & 0x3FFFFFF)


def _lw(rt, off, rs):
    return (0x23 << 26) | (rs << 21) | (rt << 16) | (off & 0xFFFF)


def _bne(rs, rt, pc, target):
    return (5 << 26) | (rs << 21) | (rt << 16) | (((target - pc - 4) >> 2) & 0xFFFF)


OBJ_GUARD_CODE = [
    "lw t0, 0xdc0(gp)",            # current draw buffer (0x80097530)
    "lw at, -0x3358(gp)",          # C94: OBJ limit word XOBJ 0x80093418 (default OBJ_LIMIT, image data)
    "lw t0, 8(t0)",                # buffer start
    "nop",
    "subu t0, a1, t0",             # a1 = primitive pointer after this object
    "sltu t0, t0, at",
    "beq t0, zero, OUT",
    "addiu s0, s0, 4",             # (moved from the loop) next list entry
    "blez s1, OUT",
    "nop",
    "j %#x" % BATCH_LOOP,          # next object
    "nop",
    "OUT:",
    "j %#x" % BATCH_EXIT,          # list done or frame full
    "nop",
]


def prim_guard_patches(exe_path):
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if [word(BATCH_NEXT + 4 * k) for k in range(3)] != [0x00402821, 0x1E20FFF9, 0x22100004]:
        raise RuntimeError("unexpected object batch loop at %08X" % BATCH_NEXT)
    code = asm(CAVE, OBJ_GUARD_CODE, 0x8005149C)
    out = [(BATCH_NEXT, word(BATCH_NEXT), _j(CAVE), "move a1,v0 -> j object guard"),
           (BATCH_NEXT + 4, word(BATCH_NEXT + 4), 0x00402821, "bgtz s1 -> move a1,v0 (delay slot of the jump)")]
    for k, new in enumerate(code):
        if word(CAVE + 4 * k) != new:
            out.append((CAVE + 4 * k, word(CAVE + 4 * k), new, "object guard %d" % k))
    return out


# --- tiny assembler for rewritten routines -------------------------------------------
REG = {n: k for k, n in enumerate("zero at v0 v1 a0 a1 a2 a3 t0 t1 t2 t3 t4 t5 t6 t7 "
                                    "s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp fp ra".split())}
_IOP = {"addiu": 9, "slti": 10, "sltiu": 11, "andi": 12, "ori": 13, "xori": 14, "lw": 0x23, "lbu": 0x24, "lhu": 0x25, "sw": 0x2B,
        "lh": 0x21, "sh": 0x29, "sb": 0x28, "lb": 0x20}
_RFN = {"addu": 0x21, "subu": 0x23, "slt": 0x2A, "sltu": 0x2B, "xor": 0x26, "and": 0x24, "or": 0x25, "nor": 0x27}   # nor: #177 C484


def asm(base, lines, end=None):
    """MIPS words for `lines` ("op args", "NAME:" labels; branch targets are
    labels or hex addresses), padded with nops up to `end`."""
    labels, prog, pc = {}, [], base
    for ln in lines:
        if ln.endswith(":"):
            labels[ln[:-1]] = pc
        else:
            prog.append((pc, ln)); pc += 4
    out = []
    for pc, ln in prog:
        op, _, rest = ln.partition(" ")
        a = [x.strip() for x in rest.split(",")] if rest else []
        r = REG.__getitem__
        if op == "nop":
            w = 0
        elif op == ".word":                          # raw word (GTE ops: lwc2 / mfc2 / cop2 commands)
            w = int(a[0], 0)
        elif op == "move":
            w = (r(a[1]) << 21) | (r(a[0]) << 11) | 0x21
        elif op in _RFN:
            w = (r(a[1]) << 21) | (r(a[2]) << 16) | (r(a[0]) << 11) | _RFN[op]
        elif op == "sllv":                           # sllv rd, rt, rs
            w = (r(a[2]) << 21) | (r(a[1]) << 16) | (r(a[0]) << 11) | 4
        elif op in ("sll", "srl", "sra"):
            w = (r(a[1]) << 16) | (r(a[0]) << 11) | (int(a[2], 0) << 6) | {"sll": 0, "srl": 2, "sra": 3}[op]
        elif op == "mult":
            w = (r(a[0]) << 21) | (r(a[1]) << 16) | 0x18
        elif op == "div":                            # div rs, rt (LO = quotient)
            w = (r(a[0]) << 21) | (r(a[1]) << 16) | 0x1A
        elif op == "mflo":
            w = (r(a[0]) << 11) | 0x12
        elif op == "mfhi":
            w = (r(a[0]) << 11) | 0x10
        elif op in ("bgez", "bltz", "bgtz"):
            t = labels[a[-1]] if a[-1] in labels else int(a[-1], 16)
            off = (t - pc - 4) >> 2
            assert -0x8000 <= off < 0x8000
            w = ((1 << 26) | (r(a[0]) << 21) | ((1 if op == "bgez" else 0) << 16) | (off & 0xFFFF)) if op != "bgtz" \
                else ((7 << 26) | (r(a[0]) << 21) | (off & 0xFFFF))
        elif op == "jal":
            t = labels[a[0]] if a[0] in labels else int(a[0], 16)
            w = (3 << 26) | ((t >> 2) & 0x3FFFFFF)
        elif op == "jr":
            w = (r(a[0]) << 21) | 8
        elif op == "lui":
            w = (15 << 26) | (r(a[0]) << 16) | (int(a[1], 0) & 0xFFFF)
        elif op in ("lw", "lbu", "lhu", "sw", "lh", "sh", "sb", "lb"):
            off, _, rb = a[1].partition("(")
            w = (_IOP[op] << 26) | (r(rb[:-1]) << 21) | (r(a[0]) << 16) | (int(off, 0) & 0xFFFF)
        elif op in _IOP:
            w = (_IOP[op] << 26) | (r(a[1]) << 21) | (r(a[0]) << 16) | (int(a[2], 0) & 0xFFFF)
        elif op in ("beq", "bne", "blez"):
            t = labels[a[-1]] if a[-1] in labels else int(a[-1], 16)
            off = (t - pc - 4) >> 2
            assert -0x8000 <= off < 0x8000
            rt = r(a[1]) if op != "blez" else 0
            w = ({"beq": 4, "bne": 5, "blez": 6}[op] << 26) | (r(a[0]) << 21) | (rt << 16) | (off & 0xFFFF)
        elif op == "j":
            t = labels[a[0]] if a[0] in labels else int(a[0], 16)
            w = (2 << 26) | ((t >> 2) & 0x3FFFFFF)
        else:
            raise ValueError(ln)
        out.append(w)
    if end is not None:
        assert base + 4 * len(out) <= end, "routine too long"
        out += [0] * ((end - base) // 4 - len(out))
    return out


def rewrite(exe_path, base, words, note):
    """Patches for the words of a rewritten range that differ from the original."""
    img, b0 = load_exe(exe_path)
    out = []
    for k, w in enumerate(words):
        old = struct.unpack_from("<I", img, base + 4 * k - b0)[0]
        if old != w:
            out.append((base + 4 * k, old, w, "%s %d" % (note, k)))
    return out


# --- area switching ------------------------------------------------------------
# Driver 1 switches the loaded area (0x80033F9C) only in regions with switch
# entries (area, direction): an entry fires when the camera's cell inside the
# region passes 30 - t towards its direction or drops below t on the way back;
# t = 13 if *0x80096884 else 15. With 15 the band without switching is one cell,
# so driving along a region's middle switched areas back and forth (constant CD
# loads; soaks: 42 of 77 switches went straight back). The entry loop and the
# no-switch path (0x8003401C-0x80034134) are rewritten: t is always 13 (a 5-cell
# band, hysteresis), and in Chicago (city 3) a region whose two entries do not
# name the loaded area (or with none loaded yet: a start inside the band kept
# area -1, untextured/missing buildings) loads its own area (second entry), so a stale area cannot
# be carried through the band into regions it does not cover (convert.py
# simulates this rule to build the area sets). Other cities behave as before.
AREA_LOAD, AREA_RET = 0x8003413C, 0x800341F4
AREA_SWITCH_CODE = [
    "lw t4, 0xbcc(gp)",            # region size (0x8009733C)
    "lw t5, 0xb50(gp)",            # loaded area (0x800972C0)
    "addiu t4, t4, -13",           # cell > size - 13 fires towards +z / +x
    "beq t2, zero, NOMATCH",
    "move a2, zero",
    "LOOP:",
    "addu v0, t0, a2",
    "lbu v1, 2(v0)",
    "nop",
    "andi v0, v1, 0x3f",           # entry area
    "beq v0, t5, NEXT",
    "srl v1, v1, 6",               # entry direction: 0 +z, 1 +x, 2 -z, 3 -x
    "sw v1, 0xac0(gp)",
    "andi at, v1, 1",
    "beq at, zero, AXIS",
    "move t3, a1",                 # z cell
    "move t3, a0",                 # x cell
    "AXIS:",
    "sltiu at, v1, 2",
    "beq at, zero, CHECK",
    "slti t1, t3, 13",             # back: cell < 13
    "slt t1, t4, t3",              # towards: cell > size - 13
    "CHECK:",
    "bne t1, zero, %#x" % AREA_LOAD,
    "nop",
    "NEXT:",
    "addiu a2, a2, 1",
    "slt at, a2, t2",
    "bne at, zero, LOOP",
    "nop",
    "NOMATCH:",
    "lui at, 0x8009",              # Chicago active (plugin flag at CHICAGO_FLAG_ADDR 0x8009788C: Chicago may
    "lw at, 0x788c(at)",           # share LA's city index 3 with the original LA since its own Take a Ride slot)
    "nop",
    "bne at, zero, OWN",           # Chicago: also when nothing is loaded yet (-1)
    "addiu at, zero, -1",
    "bne t5, at, %#x" % AREA_RET,  # other cities as before: only when nothing is loaded,
    "nop",
    "lw v0, 0xbd4(gp)",            # the default area (0x80097344)
    "nop",
    "bne v0, at, %#x" % AREA_LOAD,
    "nop",
    "beq zero, zero, %#x" % AREA_RET,
    "nop",
    "OWN:",
    "addiu v0, zero, 2",
    "bne t2, v0, %#x" % AREA_RET,
    "lbu v0, 2(t0)",
    "nop",
    "andi v0, v0, 0x3f",
    "beq v0, t5, %#x" % AREA_RET,
    "lbu v0, 3(t0)",
    "nop",
    "andi v0, v0, 0x3f",
    "bne v0, t5, %#x" % AREA_LOAD,  # loaded area is not one of this region's: load its own
    "nop",
    "beq zero, zero, %#x" % AREA_RET,
    "nop",
]


def area_switch_patches(exe_path):
    return rewrite(exe_path, 0x8003401C, asm(0x8003401C, AREA_SWITCH_CODE, 0x80034138), "area switch")


# --- road map decoder ----------------------------------------------------------------
# A region's road map arrives run-length coded (u32 count, u32 value) and is
# unpacked into 3600 cells (0x800354D8, CD callback) until the count reaches
# exactly 0. A buffer that is stale or not loaded yet (restart race) never sums
# to 3600 or holds zero counts: the callback loops forever and the game hangs
# (0x80035538, after Play Again). Rewritten: a run that is empty or longer than
# the cells left fills the rest, so it always ends after 3600 cells.
ROAD_DECODER_CODE = [
    "lw a0, 0xb4c(gp)",            # spool entry index (0x800972BC)
    "lui v1, 0xa",
    "sll v0, a0, 2",
    "addu v0, v0, a0",
    "sll v0, v0, 2",
    "addu v0, v0, v1",             # 0xA0000 + 20 * index (entries at +0x7EA4)
    "lhu v1, 0x7ea6(v0)",
    "lw v0, 0x7eb4(v0)",           # source data
    "sll v1, v1, 2",
    "addu v1, v1, gp",
    "lw v1, 0x7184(v1)",           # destination (table at 0x8009D8F4)
    "sw zero, 0xb38(gp)",
    "sw v0, 0xb5c(gp)",
    "sw v1, 0xb58(gp)",
    "addiu a2, zero, 3600",
    "RUN:",
    "lw a0, 0(v0)",
    "lw a1, 4(v0)",
    "addiu t0, a0, -1",
    "sltu t0, t0, a2",             # 1 <= count <= cells left
    "bne t0, zero, FILLS",
    "addiu v0, v0, 8",
    "move a0, a2",
    "FILLS:",
    "subu a2, a2, a0",
    "FILL:",
    "sw a1, 0(v1)",
    "addiu a0, a0, -1",
    "bne a0, zero, FILL",
    "addiu v1, v1, 4",
    "bne a2, zero, RUN",
    "nop",
    "jr ra",
    "nop",
]


def road_decoder_patches(exe_path):
    return rewrite(exe_path, 0x800354D8, asm(0x800354D8, ROAD_DECODER_CODE, 0x80035558), "road decoder") \
        + road16_decoder_patches(exe_path)


# C48 (14.10., investigator): the 16-bit road-id map decoder (0x8003542C, CD callback, 3600 s16 cells into
# *(0x8009E724 + slot*4)) read run lengths as signed and never clamped them: a negative count grew the
# remaining total, a long one wrote past the table (seen: 0x801DA000..0x801FBFFE, the draw-buffer struct
# 0x800BE024 filled with 0x2F512F51 -> misaligned dispatch / B0 / PC 0 at load, more often with more roads).
# Rewritten like the 32-bit decoder: a run must be 1..cells left, else it fills the rest and decoding ends.
ROAD16_DECODER_CODE = [                # MIPS I: one instruction between a load and the use of its result
    "lui v1, 0xa",
    "lw a0, 0xb4c(gp)",            # spool entry index (0x800972BC)
    "addiu v1, v1, 0x7ea4",
    "sw zero, 0xb34(gp)",
    "sll v0, a0, 2",
    "addu v0, v0, a0",
    "sll v0, v0, 2",
    "addu v0, v0, v1",             # entry (20 B) at 0x800A7EA4
    "lhu v1, 2(v0)",
    "lw a1, 0xc(v0)",              # source data
    "sll v1, v1, 2",
    "addu v1, v1, gp",
    "lw a0, 0x7fb4(v1)",           # destination: table 0x8009E724 (= gp + 0x7FB4)
    "sw a1, 0xaec(gp)",            # 0x8009725C
    "addiu a2, zero, 3600",
    "sw a0, 0xae8(gp)",
    "lw v1, 0(a1)",
    "addiu v0, zero, -1",
    "bne v1, v0, RUN",
    "nop",
    "move v1, v0",                 # whole region without roads: one run of 3600 x -1
    "beq zero, zero, OK",
    "move v0, a2",
    "RUN:",
    "lh v0, 0(a1)",                # count
    "lh v1, 2(a1)",                # value
    "addiu t0, v0, -1",
    "sltu t0, t0, a2",             # 1 <= count <= cells left
    "bne t0, zero, OK",
    "addiu a1, a1, 4",
    "move v0, a2",                 # bad run: fill the rest with its value, then end
    "OK:",
    "subu a2, a2, v0",
    "FILL:",
    "sh v1, 0(a0)",
    "addiu v0, v0, -1",
    "bne v0, zero, FILL",
    "addiu a0, a0, 2",
    "bne a2, zero, RUN",
    "nop",
    "jr ra",
    "nop",
]


def road16_decoder_patches(exe_path):
    if os.environ.get("CHI_ROAD16_FIX") == "0":      # default since the C48 change (14.10.)
        return []
    return rewrite(exe_path, 0x8003542C, asm(0x8003542C, ROAD16_DECODER_CODE, 0x800354D8), "road16 decoder")


# C48 (14.10.): Driver 1 accepts at most 422 roads (ROADS / ROADBOUNDS loaders: slti 0x1A7, else a
# "MAX_ROADS ... guess what you gotta do" break loop) and builds a 20-byte row per road from 0x8009E744.
# The rows may now grow up to 0x800A0D00 (483 rows; 0x800A0D00.. is C50's script area): the 16-byte
# variable that followed the 422 rows (0x800A083C, two sites) moves to 0x800A0CF0 (unused), and the limit
# becomes 483. Original cities have at most 410 roads, so nothing changes for them. All guest code.
MAX_ROADS = 483
ROAD_LIMIT = [
    (0x8003950C, 0x28C201A7, 0x28C20000 | (MAX_ROADS + 1), "C48: ROADS loader limit 422 -> %d" % MAX_ROADS),
    (0x80039604, 0x28C201A7, 0x28C20000 | (MAX_ROADS + 1), "C48: ROADBOUNDS loader limit 422 -> %d" % MAX_ROADS),
    (0x80024C88, 0x8C64083C, 0x8C640CF0, "C48: variable after the road rows 0x800A083C -> 0x800A0CF0"),
    (0x80024C98, 0x2465083C, 0x24650CF0, "C48: its address (a1)"),
]


def road_limit_patches(exe_path):
    img, base = load_exe(exe_path)
    for pc, old, _new, _n in ROAD_LIMIT:
        if struct.unpack_from("<I", img, pc - base)[0] != old:
            raise RuntimeError("unexpected word at %08X" % pc)
    return list(ROAD_LIMIT)


# The model renderer (0x800307FC) traps bad polygon group data in an endless
# `j self` loop at 0x80030B00 (the game freezes, interrupts and music go on).
# It now leaves the model instead (0x80030BCC: OT write-back + return).
RENDER_TRAP = [
    (0x80030B00, 0x0800C2C0, 0x0800C2F3, "j self -> j 0x80030BCC: skip a model with bad group data"),
    (0x80030B04, 0x0001000D, 0x00000000, "break 1 (delay slot) -> nop"),
]


# Spool reader (CD sector callback 0x80034C74): after each queue entry it chains
# into the next one while its "sectors left" total (0x800971F8) is non-zero. A
# load cut off by a restart (wreck -> Play Again) leaves that total too high, so
# the next session's reader runs past the last entry into an empty one
# (destination 0, count 0) and streams sectors over the kernel at address 0
# (BIOS tables gone -> fatal dispatch). An empty entry now ends the read like a
# finished queue (0x80034D10), and every queue-drained reset also clears the
# total.
SPOOL_CHAIN = [
    (0x80034CF8, 0x8C620008, 0x94620002, "lw v0,8(v1) -> lhu v0,2(v1) (sector count)"),
    (0x80034CFC, 0x94630002, 0x8C630008, "lhu v1,2(v1) -> lw v1,8(v1) (destination)"),
    (0x80034D00, 0xAF820A80, 0x10400003, "sw v0,dest -> beqz v0,0x80034D10 (empty entry: stop)"),
    (0x80034D04, 0xAF830A8C, 0xAF820A8C, "sw v1,count -> sw v0,count"),
    (0x80034D0C, 0x00000000, 0xAF830A80, "nop (delay slot of j) -> sw v1,dest"),
]
# The sector callbacks end a read when the "sectors left" total reaches exactly 0;
# a total gone negative (seen after a teleport during a load, -170) kept them
# chaining into stale queue slots (PC=0 / dispatch 0xB0 crashes) and kept the
# plugin's surface selection idle. They now treat a total <= 0 as done (same
# offsets, only the branch opcode: beqz -> blez, bnez -> bgtz).
SPOOL_END = [
    (0x80034CE0, 0x1060000B, 0x1860000B, "beqz v1 -> blez v1 (main reader: total <= 0 = done)"),
    (0x80034BA8, 0x10A0000A, 0x18A0000A, "beqz a1 -> blez a1 (region reader: total <= 0 = done)"),
    (0x800350CC, 0x14A00009, 0x1CA00009, "bnez a1 -> bgtz a1 (sector reader: go on only while total > 0)"),
    (0x8003531C, 0x14600018, 0x1C600018, "bnez v1 -> bgtz v1 (sector reader: go on only while total > 0)"),
]
# Sea level (C35): for a water cell whose model is "sea" (flags 0x80) the ground query
# 0x8001EEB4 ignores the cell height: ground = wave table value around y 0 (LA's
# harbour at street level) minus a sink term. Chicago's water is drawn 1084 below the
# street, so cars floated ~1000 above it. The same 10 words now also add a sea level
# offset read from mod memory (SEA_LEVEL_ADDR, written by driver_chicago.c: -1084 in
# Chicago, 0 elsewhere = unchanged): the redundant `lui v0,9` and the table base
# `addiu` move into the load (lw/lhu offsets), the load-delay nop loads its address.
SEA_LEVEL_ADDR = 0x80097888       # S4a: main RAM word gp+0x1118 (no exe xrefs; was 0x9F082100 in mod memory)
CHICAGO_FLAG_ADDR = 0x8009788C    # gp+0x111C: 1 while Chicago is the loaded city (plugin; was 0x9F082104)
SEA_LEVEL_OLD = [(0x8001F0C8, "nop"), (0x8001F0D8, "lui v0, 9"), (0x8001F0DC, "lw v0, 0x70fc(v0)"),
                 (0x8001F0E0, "addiu v1, v1, -0x1558"), (0x8001F0E4, "andi v0, v0, 0xfff"),
                 (0x8001F0E8, "sll v0, v0, 2"), (0x8001F0EC, "addu v0, v0, v1"), (0x8001F0F0, "lhu v0, 0(v0)"),
                 (0x8001F0F4, "lw v1, 0x894(gp)"), (0x8001F0F8, "sll v0, v0, 0x10"), (0x8001F0FC, "sra a0, v0, 0x17")]
SEA_LEVEL_NEW = [(0x8001F0C8, "lui at, 0x%X" % (SEA_LEVEL_ADDR >> 16)), (0x8001F0D8, "lw v0, 0x70fc(v1)"),
                 (0x8001F0DC, "lw at, 0x%X(at)" % (SEA_LEVEL_ADDR & 0xFFFF)), (0x8001F0E0, "andi v0, v0, 0xfff"),
                 (0x8001F0E4, "sll v0, v0, 2"), (0x8001F0E8, "addu v0, v0, v1"), (0x8001F0EC, "lhu v0, -0x1558(v0)"),
                 (0x8001F0F0, "lw v1, 0x894(gp)"), (0x8001F0F4, "sll v0, v0, 0x10"), (0x8001F0F8, "sra a0, v0, 0x17"),
                 (0x8001F0FC, "addu a0, a0, at")]


# Model table, a use the lui/use pairing missed (C36, user freeze 2026-10-12 21:11):
# 0x8004B5A4 `lui t7,0xA` (moved to 0x9F00) sits in the delay slot of a branch to
# 0x8004B7A0, whose `addiu t7,t7,0xE20` 0x20C bytes later still added the OLD table's
# offset: the read took entry index + 904, so a model index >= 1144 (Chicago's far
# water 1214 / shore walls 1215) read past the 2048 entries -> garbage model pointer
# -> address error at 0x8004B7CC (lhu flags2) -> the game stopped in the BIOS handler.
MODEL_TABLE_LATE = [
    (0x8004B7B0, 0x25EF0E20, 0x25EF0000 | ((NEW_BASE - (((NEW_BASE + 0x8000) >> 16) << 16)) & 0xFFFF),
     "addiu t7,t7,0xE20 -> addiu t7,t7,lo(NEW_BASE) (t7 = new table base's high half from 0x8004B5A4)"),
    # same class (found 21.10. by a branch-following scan, probe "optimisation 1" hang): 0x8002CED4 `beqz v0, 0x8002CF48`
    # has `lui t7, 0xA` (patched) in its delay slot; the far-object block at 0x8002CF48 adds 0xE20 itself. With the table
    # at 0x9F000000 it read entry index + 904 (wrong far models since the table move); at 0x80115600 it read below the
    # table (garbage pointer -> AdEL at 0x8002CF60 on every map).
    (0x8002CF4C, 0x25EF0E20, 0x25EF0000 | ((NEW_BASE - (((NEW_BASE + 0x8000) >> 16) << 16)) & 0xFFFF),
     "addiu t7,t7,0xE20 -> addiu t7,t7,lo(NEW_BASE) (t7 from the delay-slot lui at 0x8002CED8)"),
]


def sea_level_patches():
    return [(pc, asm(pc, [o])[0], asm(pc, [n])[0], "sea level: " + n)
            for (pc, o), (_, n) in zip(SEA_LEVEL_OLD, SEA_LEVEL_NEW)]


SPOOL_DRAIN_SITES = (0x80034ACC, 0x80034E98, 0x80034FF8, 0x80035288)
SPOOL_DRAIN_OLD = [0xAF800B40, 0x8F820B40, 0x00000000, 0xAF820280, 0x8F820280,
                   0x00000000, 0xAF82027C, 0x8F82027C, 0x00000000, 0xAF820B64]
SPOOL_DRAIN_NEW = [0xAF800B40, 0xAF800280, 0xAF80027C, 0xAF800B64, 0xAF800A88,
                   0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000]


# Spool reset (0x800337D4, run on level start and restart) clears the queue but
# not the reader: a CD read still in flight keeps its sector callback, index
# (0x800969EC / 0x800969F0) and count, and since the reset also clears the
# "reading" flag the main loop starts a second read from the stale index with a
# whole-region count. The read then chains into entries that are not contiguous
# on disc (restart: wrong texture pages, map data) or past the queue (crash).
# The reset now also zeroes both indices and the area loading flag and detaches
# the sector callback (CdReadyCallback(0), 0x8007A12C). The code goes into the overflow check before
# 0x8005149C, dead since the primitive guard (a branch skips it).
SPOOL_RESET = [
    (0x80051438, 0x3C060001, 0x00000000, "lui a2,1 -> nop (dead overflow check)"),
    (0x8005143C, 0x8F820DC0, 0xAF800540, "lw v0,0xdc0(gp) -> sw zero,0x540(gp) (moved up, still on both paths)"),
    (0x80051440, 0x34C6E000, 0x10000016, "ori a2,a2,0xe000 -> b 0x8005149C (rest of the dead overflow check)"),
    (0x80051444, 0xAF800540, 0x00000000, "sw zero,0x540(gp) -> nop (delay slot)"),
    (0x80051448, 0x8C430008, 0xAF80027C, "spool reset: sw zero,reader index"),
    (0x8005144C, 0x8C450000, 0xAF800280, "spool reset: sw zero,read index"),
    (0x80051450, 0x00661021, 0xAF800278, "spool reset: sw zero,area loading flag (an abandoned load must not block switches)"),
    # C38 root fix (14.10.): a restart left the drive streaming the old read (only the callback was
    # dropped); the new level's reads then met a stuck CD interrupt (spool-done wait 0x80033AF8 forever).
    # Now the queue is emptied and the spool's own end-of-queue path 0x80032DEC runs: CdReadyCallback(0)
    # + CdControl(CdlPause), as when a queue ends normally.
    (0x80051454, 0x0045102B, 0xAF800B40, "spool reset: sw zero,write index (queue empty)"),
    (0x80051458, 0x10400010, 0x0800CB7B, "spool reset: j 0x80032DEC (empty queue -> callback none + CdlPause)"),
    (0x8005145C, 0x00A62823, 0xAF800A88, "spool reset: sw zero,stream sectors left (delay slot)"),
    (0x8003381C, 0x8F820AC4, 0x0C014512, "lw v0,0xac4(gp) -> jal spool reset (0x80051448)"),
    (0x80033850, 0xAF820B40, 0xAF800B40, "sw v0,write index -> sw zero,write index"),
]


def spool_patches():
    out = list(SPOOL_CHAIN) + SPOOL_RESET + SPOOL_END
    for site in SPOOL_DRAIN_SITES:
        for k, (old, new) in enumerate(zip(SPOOL_DRAIN_OLD, SPOOL_DRAIN_NEW)):
            if old != new:
                out.append((site + 4 * k, old, new, "queue drained: zero indices and sectors-left total"))
    return out


# Driver 1 starts an area switch (0x80033F9C, called from 0x80039FE8) even while
# the previous area is still loading. The model fix-up 0x80033E54 then installs
# the first area's models under the second area's id list (*0x800972D0): whole
# streets drawn with one wrong model, floating fragments. Driver 1's own 5-cell
# switch band made this rare; Chicago's 1-cell band (AREA_THRESHOLD) does not.
# The call is now skipped while the loading flag 0x800969E8 is set; the check
# runs every frame, so the switch happens as soon as the load is installed.
AREA_SWITCH_WAIT = [
    (0x80039FCC, 0x00000000, 0x8F840278, "nop -> lw a0,0x278(gp) (area loading flag)"),
    (0x80039FE0, 0x8F840BB0, 0x14800003, "lw a0,0xbb0(gp) -> bnez a0,0x80039FF0 (loading: no new switch)"),
    (0x80039FEC, 0x00000000, 0x8F840BB0, "nop (delay slot of jal) -> lw a0,0xbb0(gp)"),
]


# Ground tiles are drawn after the map-object loop (tile list, 0x800270D4) and
# were not limited: a dense view overflowed the 0x1E000 primitive buffer into the
# other frame's buffer while the GPU read it (fatal "GP0 unknown command").
# The tile loop now stops once a frame has used TILE_LIMIT bytes, leaving
# 0x1E000 - TILE_LIMIT for cars, effects and the HUD. The check lives in the
# "LevEdit cellsize" error block (0x8002E1A0), unreachable for Chicago's 3000
# cell size once its branch is made unconditional.
TILE_LIMIT = 0x12000         # ground tiles (drawn first); then map objects up to OBJ_LIMIT
CAVE2 = 0x8002E1A0
TILE_LOOP, TILE_LOOP_ALT, TILE_LOOP_NEXT, TILE_LOOP_EXIT = 0x80027264, 0x8002727C, 0x8002726C, 0x800275F0
S1, S7, ZERO = 17, 23, 0


def _beqz(rs, pc, target):
    return (4 << 26) | (rs << 21) | (((target - pc - 4) >> 2) & 0xFFFF)


def tile_guard_code():
    c = CAVE2
    return [
        (0xF << 26) | (V1 << 16) | 0x8009,               # lui  v1, 0x8009
        _lw(V1, 0x7530, V1),                             # lw   v1, 0x7530(v1)   current draw buffer
        _lw(AT, -0x3354 & 0xFFFF, 28),                   # lw   at, XTILE(gp)    C94: limit word (default TILE_LIMIT)
        _lw(V0, 0, V1),                                  # lw   v0, 0(v1)        primitive pointer
        _lw(V1, 8, V1),                                  # lw   v1, 8(v1)        buffer start
        0,                                               # nop
        (V0 << 21) | (V1 << 16) | (V0 << 11) | 0x23,     # subu v0, v0, v1
        (V0 << 21) | (AT << 16) | (V0 << 11) | 0x2B,     # sltu v0, v0, at
        _beqz(V0, c + 32, TILE_LOOP_EXIT),               # beqz v0, leave the tile loop
        (0xA << 26) | (S1 << 21) | (V0 << 16) | 0x80,    # slti v0, s1, 0x80     (replaced test)
        _beqz(V0, c + 40, TILE_LOOP_ALT),                # beqz v0, 0x8002727C   (replaced branch)
        (S1 << 16) | (V0 << 11) | (2 << 6),              # sll  v0, s1, 2        (its delay slot)
        _j(TILE_LOOP_NEXT),                              # j    back into the loop
        0,
    ]


# The map-object loop appends ground tiles to a list without a bound: 128 on the
# stack, then a 0x800-byte heap buffer (*0x8009715C, 512 entries); beyond 640
# tiles it overwrites the next per-frame list (*0x8009719C) and the heap. Tiles
# past 640 are now skipped. The append goes through the cave's last 5 words.
TILE_CAP = 640
TILE_APPEND = 0x8002D0E0
TILE_APPEND_DONE, CELL_OBJ_NEXT = 0x8002D0F4, 0x8002D250
CAVE2_APPEND = CAVE2 + 4 * 14
S0 = 16


def _bnez(rs, pc, target):
    return (5 << 26) | (rs << 21) | (((target - pc - 4) >> 2) & 0xFFFF)


def tile_cap_code():
    return [
        _lw(V1, 0x715C, V1),                             # lw   v1, 0x715c(v1)  tile buffer
        0,
        (V0 << 21) | (V1 << 16) | (V0 << 11) | 0x21,     # addu v0, v0, v1
        _j(TILE_APPEND_DONE),                            # j    0x8002D0F4      (j next object; s6++)
        (0x2B << 26) | (V0 << 21) | (S0 << 16) | (0xFE00),  # sw s0, -0x200(v0)
    ]


def tile_guard_patches(exe_path):
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if word(0x8002E198) != 0x10620014:
        raise RuntimeError("unexpected cellsize check at 8002E198: %08X" % word(0x8002E198))
    out = [(0x8002E198, 0x10620014, 0x10000014, "beq v1,v0 -> b 0x8002E1EC: cellsize error block unused (3000)")]
    if word(TILE_LOOP) != _beqz(V0, TILE_LOOP, TILE_LOOP_ALT):
        raise RuntimeError("unexpected tile loop at %08X: %08X" % (TILE_LOOP, word(TILE_LOOP)))
    out.append((TILE_LOOP, word(TILE_LOOP), _j(CAVE2), "beqz v0,0x8002727C -> j tile guard"))
    for k, new in enumerate(tile_guard_code()):
        out.append((CAVE2 + 4 * k, word(CAVE2 + 4 * k), new, "tile guard %d" % k))
    # tile list bound
    S6 = 22
    old = [word(TILE_APPEND + 4 * k) for k in range(5)]
    if old != [0x3C030009, 0x8C63715C, 0x00000000, 0x00431021, 0xAC50FE00]:
        raise RuntimeError("unexpected tile append at %08X: %s" % (TILE_APPEND, [hex(w) for w in old]))
    new = [
        (0xA << 26) | (S6 << 21) | (V1 << 16) | TILE_CAP,    # slti v1, s6, 640
        _bnez(V1, TILE_APPEND + 4, CAVE2_APPEND),            # bnez v1, append in the cave
        (0xF << 26) | (V1 << 16) | 0x0009,                   # lui  v1, 9          (delay slot)
        _j(CELL_OBJ_NEXT),                                   # j    next object (list full)
        0,
    ]
    for k in range(5):
        out.append((TILE_APPEND + 4 * k, old[k], new[k], "tile list bound %d" % k))
    for k, w in enumerate(tile_cap_code()):
        out.append((CAVE2_APPEND + 4 * k, word(CAVE2_APPEND + 4 * k), w, "tile list append %d" % k))
    return out


def area_patches(exe_path):
    img, base = load_exe(exe_path)
    out = []
    skip = set(os.environ.get("CHI_EXCLUDE_PATCHES", "").split(","))   # bisection: spool_end, sea, mtlate
    groups = (RENDER_TRAP + AREA_SWITCH_WAIT
              + [q for q in spool_patches() if "spool_end" not in skip or q not in SPOOL_END]
              + (sea_level_patches() if "sea" not in skip else [])
              + (MODEL_TABLE_LATE if "mtlate" not in skip else []))
    for pc, old, new, note in groups:
        cur = struct.unpack_from("<I", img, pc - base)[0]
        if cur != old:
            raise RuntimeError("unexpected word at %08X: %08X (expected %08X)" % (pc, cur, old))
        out.append((pc, old, new, note))
    return out


# Height-aware road surface selection (C16/C17) is NOT an exe patch any more: the exe has
# no spare words (the "unreferenced" function 0x8006C078 is reached via 0x8006C964 -> C22
# crash) and the recomp fail-fasts on code outside its image. driver_chicago.c reorders the
# marked ROADSURF planes around the player every vblank instead (see NOTES.md).


# --- C45 part 3: skip resident stable pages at an area switch (opt-in: CHI_C45_SKIP=1) ---------
# The area loader 0x80033B10 queues a 17-sector read for every page of the new area, resident or not
# (residency 0x800BE278 only picks the slot). Pages below STABLE_END (main RAM word gp+0x2174,
# written by the plugin from the level's stable-page list; 0 = no skipping, every original city)
# have identical content in every area that lists them (Polish, CHI_POLISH_SHAREDPAGES): when such
# a page is resident it keeps its slot and gets no queue entry and no slot/page pair; only its disc
# offset advances. The page loop 0x80033BD4..0x80033D00 is rewritten (the per-page CITY table
# lookup of the sector base is hoisted out, which makes room). P2: the page stream countdown
# (0x80032EC0, = all queued pages) becomes 1, so after every page 0x80032DEC takes the next entry,
# compares the drive position and seeks after a skipped page (contiguous pages stream on).
STABLE_END_GP = 0x2174          # 0x800988E4, unused by the exe (zero in all dumps)
C45_LOOP, C45_LOOP_END = 0x80033BD4, 0x80033D00
C45_SKIP_CODE = [               # MIPS I: one instruction between a load and the use of its result
    "lw v1, 0xb24(gp)",
    "sll v0, t4, 4",
    "addu v0, v0, v1",
    "lhu t6, 0(v0)",               # the area's first page sector (relative to the spooled section)
    "lw v0, 0xc4(gp)",             # CITY
    "beq t2, zero, %#x" % C45_LOOP_END,
    "move a2, zero",
    "sll v0, v0, 5",
    "lui v1, 0xc",
    "addiu v1, v1, -0x1f5c",       # 0x800BE0A4 level location table
    "addu v0, v0, v1",
    "lw a1, 0x18(v0)",             # spooled section, byte position (>= 0)
    "lui v0, 0xc",
    "addiu s2, v0, -0x1d88",       # 0x800BE278 residency (slot + 1)
    "sra a1, a1, 11",
    "addu t6, t6, a1",             # absolute sector of the area's first page
    "lui v0, 0xa",
    "addiu s1, v0, 0x7ba4",        # 0x800A7BA4 spool queue
    "addiu t7, v0, 0x7f54",        # pair table: slot
    "addiu t9, v0, 0x7f50",        # pair table: page
    "sll v0, a3, 2",
    "addu t4, v0, sp",             # free slots (stack)
    "addiu t5, zero, 0x11",
    "lui t3, 3",
    "addiu t3, t3, 0x3870",        # page callback 0x80033870
    "addiu t0, zero, 1",
    "LOOP:",
    "lbu v0, 0(t1)",               # page
    "lw at, %#x(gp)" % STABLE_END_GP,
    "addu a0, v0, s2",
    "lbu v1, 0(a0)",
    "slt at, v0, at",              # stable page?
    "beq v1, zero, FREE",
    "addiu v1, v1, -1",            # (delay) resident: its slot
    "bne at, zero, SKIP",          # resident and stable: nothing to read
    "lw v0, 0xb44(gp)",            # (delay)
    "beq zero, zero, PAIR",
    "nop",
    "FREE:",
    "blez a3, %#x" % C45_LOOP_END,
    "addiu t4, t4, -4",
    "lw v1, 0(t4)",                # a free slot
    "lw v0, 0xb44(gp)",
    "addiu a3, a3, -1",
    "PAIR:",
    "lw a1, 0xb40(gp)",            # queue write index
    "sll a0, v0, 3",
    "addu a0, a0, t7",
    "sw v1, 0(a0)",                # pair: slot
    "addiu v1, v0, 1",
    "sw v1, 0xb44(gp)",
    "sll a0, v0, 3",
    "addu a0, a0, t9",
    "lbu v1, 0(t1)",
    "sll v0, a1, 4",
    "sw v1, 0(a0)",                # pair: page
    "addu a0, v0, s1",
    "addiu a1, a1, 1",
    "sw a1, 0xb40(gp)",
    "sb t0, 0(a0)",                # entry: type 1 (page)
    "sb zero, 1(a0)",
    "sh t5, 2(a0)",                # 17 sectors
    "sw t6, 4(a0)",                # disc sector
    "sw t8, 8(a0)",                # destination
    "sw t3, 0xc(a0)",              # callback
    "SKIP:",
    "addiu t6, t6, 0x11",
    "addiu a2, a2, 1",
    "slt v0, a2, t2",
    "bne v0, zero, LOOP",
    "addiu t1, t1, 1",             # (delay)
]
C45_COUNTDOWN = 0x80032EC0      # lw a1, 0xb44(gp) -> addiu a1, zero, 1


def c45_skip_patches(exe_path):
    if os.environ.get("CHI_C45_SKIP") != "1":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if word(C45_COUNTDOWN) != 0x8F850B44 or word(0x80033C18) != 0x91220000:
        raise RuntimeError("unexpected area page loader")
    out = rewrite(exe_path, C45_LOOP, asm(C45_LOOP, C45_SKIP_CODE, C45_LOOP_END), "C45 page loop")
    out.append((C45_COUNTDOWN, 0x8F850B44, 0x24050001, "C45: page stream countdown 1 (seek after a skipped page)"))
    return out


# --- C47/C39: static "look CITY" instead of RAM code-word switches (opt-in: CHI_LOOK_CITY=1) -------
# The plugin used to rewrite code words in RAM for Chicago by day (CITY 3 = LA's night-only branches);
# every rewritten function then ran in the slow dirty-RAM interpreter (C47: +13-15 % host time in dense
# Chicago, mostly the per-car headlight code 0x8004B000). Now these sites read main-RAM words kept by
# the plugin (M8: a PS1 build sets them in guest code): LOOK_CITY = CITY, or 0x7F for Chicago by day
# (at the CITY loads whose value only feeds "== 3" / "== 5" / "== 1" compares), and C3 = 3, or 0x7F
# (the compare constant at 0x800298D8, whose CITY value is tested "< 4" afterwards; the instruction
# after the load does not use v0, so the load delay holds). C38: the region decoder's error path
# (printf from the CD interrupt) becomes the empty-region path, all cities.
LOOK_CITY_GP, C3_GP = 0x112C, 0x1128     # 0x8009789C / 0x80097898, unused by the exe (zero in all dumps)
# 0x8003B1A4 is NOT redirected: with CITY != 3 it calls 0x80079AF0(0x1F800308) (stack to the
# scratchpad), and Chicago's draw then crashed at level start (PC 0, 14.10. bisection); Chicago by day
# keeps LA's path there (no call), as LA always did.
LOOK_CITY_SITES = [0x80023634, 0x80023794, 0x80023CD0, 0x8003A6B0, 0x8003C970, 0x800437DC,
                   0x8004702C, 0x8004B250]
LOOK_CITY_SITES = [a for a in LOOK_CITY_SITES
                   if "%08X" % a not in os.environ.get("CHI_LOOK_SKIP", "").upper().split(",")]   # bisection


def look_city_patches(exe_path):
    if os.environ.get("CHI_LOOK_CITY") == "0":       # default since 14.10. (C47); 0 = old exe for A/B
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    out = []
    for a in LOOK_CITY_SITES:
        w = word(a)
        rs, imm = (w >> 21) & 31, w & 0xFFFF
        if w >> 26 != 0x23 or not ((rs == 28 and imm == 0xC4) or imm == 0x6834):
            raise RuntimeError("no CITY load at %08X" % a)
        new = (w & 0xFFFF0000) | (LOOK_CITY_GP if rs == 28 else 0x7898 + (LOOK_CITY_GP - 0x1128))
        if a == 0x8004702C and os.environ.get("CHI_MOON_GATE") != "0":   # C55: the sky sun test reads SUN_CITY
            out.append((a, w, (w & 0xFFFF0000) | 0x7884, "C47 + C55: CITY load -> SUN_CITY word (0x80097884)"))
            continue
        out.append((a, w, new, "C47: CITY load -> look CITY word"))
    # C51: the car damage zone tables (0x8003E5A8: CITY indexes 0x8008A6BC/DC/FC/1C) follow the loaded car set
    if word(0x8003E5A8) != 0x8C636834:
        raise RuntimeError("unexpected 0x8003E5A8")
    out.append((0x8003E5A8, 0x8C636834, 0x8C6378A0, "C51: damage zone tables by CARSET_CITY (0x800978A0)"))
    if word(0x800298D8) != 0x24020003:
        raise RuntimeError("unexpected 0x800298D8")
    out.append((0x800298D8, 0x24020003, (0x23 << 26) | (28 << 21) | (2 << 16) | C3_GP, "C47: li v0,3 -> lw v0,C3(gp)"))
    if word(0x80035670) != 0x14A20026:
        raise RuntimeError("unexpected 0x80035670")
    out.append((0x80035670, 0x14A20026, 0x14A2FFCD, "C38: decoder error path -> empty region"))
    return out


# --- C42 step 1: Driver 2 traffic/cop cars get Driver 2's damage zone tables -------------------------
# Driver 1 loads ONE set of damage zone tables for every city at boot (DRIVER/DTL.BIN, 6484 B, to
# 0x801F8BC0); the four per-CITY pointer tables 0x8008A6BC/DC/FC/1C hold the same address in all 8
# entries. Entry 4 (FLAT, not used any more) of the civ verts / civ polys tables now points at
# 0x800A0E20 / 0x800A11A4 (the old model-table area, unused since the model table moved): the plugin
# writes Driver 2's civ tables there (Polish's damage blob) and sets CARSET_CITY (0x800978A0, read at
# 0x8003E5A8) to 4 while Chicago with Driver 2 traffic cars is loaded. Player entries stay DTL's.
# C42 engine step (Infrastructure 17.10.): DentCar indexes the civ rows by the AI car's RESIDENT model (AI record
# +0x10 = 1..3 = lump slots 0..2; resident 0 = the player's car), so the entries point one row (300 / 420 B) below
# the blob: row 1 (cop, slot 0) lands at 0x800A0E20 / 0x800A11A4. Before, slot 1 dented with slot 2's row and slot 2
# read the polygon table (the "no dents on Driver 2 cars" of the d2 cars probe).
C42_TABLES = [
    (0x8008A6EC, 0x001F919C, 0x000A0CF4, "C42: civ verts table, entry 4 -> 0x800A0E20 - 300 (rows by resident model 1..3)"),
    (0x8008A72C, 0x001F9E80, 0x000A1050, "C42: civ polys table, entry 4 -> 0x800A11A4 - 420"),
]


def c42_table_patches(exe_path):
    if os.environ.get("CHI_C42_TABLES") == "0":      # default since 14.10. (applied with the disc exe)
        return []
    img, base = load_exe(exe_path)
    for pc, old, _new, _n in C42_TABLES:
        if struct.unpack_from("<I", img, pc - base)[0] != old:
            raise RuntimeError("unexpected word at %08X" % pc)
    return list(C42_TABLES)



# --- C53 / C42: car cosmetics (wheel and light positions) by car set -----------------------------------
# LoadCosmetics 0x80052620 copies the player's row (base + model) and the cop/civ rows (base + 5..7) of
# the table 0x800853D8 (100-B rows, 8 per city) by a jump-table switch on CITY (0x80010A20: bases 0, 8,
# 0x10, 0x18, -, 0x20, -, 0x28). It now reads CARSET_CITY (0x800978A0, the plugin's car-set word, as the
# damage tables since C51): Chicago by day with Miami's cars gets Miami's rows (C53; it had LA's). The
# jump table becomes a table of bases (lw a0 instead of jr); entry 4 (FLAT, unused) = 0x482 points at
# 0x800A16A0 (old model-table area, free behind the C42 damage tables), where the plugin writes the
# Chicago rows of a level with Driver 2 cars (Polish: Miami / LA rows 0-4 + D2 cop, civ0, civ1 in 5-7).
COSMETICS_ROWS = 0x800A16A0
COSMETICS = [
    (0x80052624, 0x8C636834, 0x8C6378A0, "C53: LoadCosmetics reads CARSET_CITY 0x800978A0 instead of CITY"),
    (0x80052648, 0x8C620000, 0x8C640000, "C53: lw a0, (v1): the base from the table"),
    (0x8005264C, 0x00000000, 0x080149A1, "C53: j 0x80052684 (instead of jr v0)"),
    (0x80052650, 0x00400008, 0x00000000, "C53: nop (delay slot)"),
] + [(0x80010A20 + 4 * i, old, new, "C53: base table entry %d" % i) for i, (old, new) in enumerate([
    (0x00052658, 0x00), (0x00052660, 0x08), (0x00052668, 0x10), (0x00052670, 0x18),
    (0x00052658, (COSMETICS_ROWS - 0x800853D8) // 100), (0x00052678, 0x20), (0x00052658, 0x00), (0x00052680, 0x28)])]


def cosmetics_patches(exe_path):
    if os.environ.get("CHI_COSMETICS") == "0":       # default since 14.10. (applied with the disc exe)
        return []
    img, base = load_exe(exe_path)
    for pc, old, _new, _n in COSMETICS:
        if struct.unpack_from("<I", img, pc - base)[0] != old:
            raise RuntimeError("unexpected word at %08X" % pc)
    return list(COSMETICS)



# --- C17: drowning at a water edge in Driver 2 cities (default; CHI_DROWN_EDGE=0 off; needs COSMETICS) --------
# Drowning (FUN_0003A698, general path 0x8003ADC4) tests the car CENTRE's cell (model flag 0x80) and y < 0xDC,
# but FindSurfaceD2 gives every WHEEL sea ground (wave + sea offset, -1084 in Chicago): a car straddling a
# street / water edge sank on its water wheels while its centre stayed on a street cell, no countdown,
# stuck ~1000 below the street (FAN deckfall, hs_drop). Now: "centre not sea" goes through a cave that
# still takes the sea path when a wheel took FindSurfaceD2's sea path since the last check (0x800970F8,
# written only by FindSurfaceD2, read by nothing: its clear at 0x8001F158 goes, the cave clears it) and the
# car's y lies in [-1120, -500) (the water surface band; the 1352 trench floor is outside), with the band
# width from DROWN_RANGE (gp+0x1138 = 0x800978A8, unused: plugin 620 in Chicago, 0 = off, so the D1 cities
# keep their rule). Cave: the LoadCosmetics case blocks freed by COSMETICS (default block moved up a word).
DROWN_EDGE = [
    (0x80052630, 0x10400009, 0x10400008, "C17: LoadCosmetics default case -> 0x80052654 (moved up)"),
    (0x80052654, 0x00000000, 0x080149A1, "C17: default case: j 0x80052684"),
    (0x80052658, 0x080149A1, 0x00002021, "C17: default case: move a0, zero (delay)"),
    (0x8005265C, 0x00002021, 0x8F831138, "C17 cave: lw v1, 0x1138(gp) (DROWN_RANGE)"),
    (0x80052660, 0x080149A1, 0x8E2500CC, "C17 cave: lw a1, 0xcc(s1) (car y)"),
    (0x80052664, 0x24040008, 0x83820988, "C17 cave: lb v0, 0x988(gp) (a wheel took the sea path)"),
    (0x80052668, 0x080149A1, 0x24A50460, "C17 cave: addiu a1, a1, 1120"),
    (0x8005266C, 0x24040010, 0x00A3282B, "C17 cave: sltu a1, a1, v1 (-1120 <= y < -1120 + range)"),
    (0x80052670, 0x080149A1, 0x00451024, "C17 cave: and v0, v0, a1"),
    (0x80052674, 0x24040018, 0x1440A1D6, "C17 cave: bnez v0, 0x8003ADD0 (the sea path)"),
    (0x80052678, 0x080149A1, 0xA3800988, "C17 cave: sb zero, 0x988(gp) (delay: clear)"),
    (0x8005267C, 0x24040020, 0x0800EB9F, "C17 cave: j 0x8003AE7C (the reset path)"),
    (0x80052680, 0x24040028, 0x27A50088, "C17 cave: addiu a1, sp, 0x88 (delay: the reset path's first word)"),
    (0x8003ADC8, 0x1040002B, 0x10405E24, "C17: centre not sea -> the cave (delay move a0, s2 stays)"),
    (0x8001F158, 0xA02070F8, 0x00000000, "C17: FindSurfaceD2 keeps the sea-wheel flag set (the cave clears it)"),
]


# M3 (27.10., Havana harbour): the band started at Chicago's fixed -1120 (`addiu a1, a1, 1120`). The cave now jumps to a
# bigger one in the 0x8008A2A4..0x8008A464 padding (C113 / C114 share it) that adds BANDW (zero-block word 0x80093624,
# gp -0x314C) instead: the plugin writes the city's band start (Chicago 1120, Havana 2750 + 36); 0 with DROWN_RANGE 0
# in the D1 cities = the D1 rule as before. The old cave words after the jump stay (unreachable).
C17_BANDW, C17_BANDW_GP = 0x80093624, -0x314C
C17_CAVE, C17_CAVE_END = 0x8008A340, 0x8008A378         # (end tightened 28.10. for C133's cave behind it)


def drown_edge_patches(exe_path):
    if os.environ.get("CHI_DROWN_EDGE") == "0":      # default since 14.10. (applied with the disc exe)
        return []
    if not cosmetics_patches(exe_path):
        raise RuntimeError("CHI_DROWN_EDGE needs the COSMETICS group (its cave)")
    img, base = load_exe(exe_path)
    for pc, old, _new, _n in DROWN_EDGE:
        if struct.unpack_from("<I", img, pc - base)[0] != old:
            raise RuntimeError("unexpected word at %08X" % pc)
    out = list(DROWN_EDGE)
    if os.environ.get("CHI_DROWN_BANDW") == "0":     # the old fixed -1120 band (Chicago only)
        return out
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if word(C17_BANDW) != 0:
        raise RuntimeError("C17: BANDW word not free")
    for a in range(C17_CAVE, C17_CAVE_END, 4):
        if word(a) != 0:
            raise RuntimeError("C17: cave word %08X not zero" % a)
    src = ["lw v1, 0x1138(gp)", "lw a1, 0xcc(s1)", "lb v0, 0x988(gp)", "lw at, %d(gp)" % C17_BANDW_GP, "nop",
           "addu a1, a1, at", "sltu a1, a1, v1", "and v0, v0, a1", "beq v0, zero, RST", "sb zero, 0x988(gp)",
           "j 0x8003add0", "nop", "RST:", "j 0x8003ae7c", "addiu a1, sp, 0x88"]
    cw = asm(C17_CAVE, src)
    assert C17_CAVE + 4 * len(cw) <= C17_CAVE_END
    out += [(C17_CAVE + 4 * i, 0, w, "C17 band cave %d (BANDW)" % i) for i, w in enumerate(cw) if w]
    j = asm(0x8005265C, ["j %#x" % C17_CAVE, "nop"])
    out = [(pc, o, (j[0] if pc == 0x8005265C else j[1] if pc == 0x80052660 else n), d) for pc, o, n, d in out]
    return out


# --- Chicago music (milestone 2): Chicago-gated song select ---------------------------------------------
# The mission loader stores the song (mission + 3) & 7 at 0x800687A8..B8 (sll/sra sign extension, addiu 3,
# andi 7, sw 0x1030(gp)); MUSIC.BIN's songs 0-7 belong to the D1 cities. The relocated MUSIC.BIN (Polish,
# built by build_package from the discs) adds 8 = D2 Chicago day, 9 = night. The sign extension is dropped
# (only the low 3 bits count) and a main-RAM word MUSIC_XOR (gp+0x217C = 0x800988EC, unused by the exe,
# zero in all dumps) is XORed in: 0 for every other city (unchanged song), song ^ ((mission + 3) & 7) for
# Chicago (the plugin sets it at the parser entry 0x80068928, which runs just before). PS1-native: guest
# instructions + one RAM word (the Chicago decision itself is the plugin's, host-only list). v1 is free here
# (the function returns right after; jr delay slot nop).
MUSIC_XOR_GP = 0x217C
MUSIC_SELECT = [
    (0x800687A8, 0x00101400, 0x8F83217C, "music: lw v1, 0x217C(gp) (MUSIC_XOR, 0 = unchanged)"),
    (0x800687AC, 0x00021403, 0x26020003, "music: addiu v0, s0, 3 (sign extension dropped: & 7 follows)"),
    (0x800687B0, 0x24420003, 0x30420007, "music: andi v0, v0, 7"),
    (0x800687B4, 0x30420007, 0x00431026, "music: xor v0, v0, v1 (then the original sw v0, 0x1030(gp))"),
]


def music_select_patches(exe_path):
    if os.environ.get("CHI_MUSIC_SELECT") == "0":    # default since 14.10. (applied with the disc exe)
        return []
    img, base = load_exe(exe_path)
    for pc, old, _new, _n in MUSIC_SELECT:
        if struct.unpack_from("<I", img, pc - base)[0] != old:
            raise RuntimeError("unexpected word at %08X" % pc)
    return list(MUSIC_SELECT)


# --- C12 minimap at Driver 2's zoom: the CLUT behind a larger tile table --------------------------------
# The overlay-map loader FUN_80054140 uploads the map CLUT from map + 0x148 (0x80054194 `addiu a1, a1, 0x148`,
# the jal delay slot); D1's lumps have 160 tile slots before it. Chicago at D2's own scale (polish_map F=1)
# needs 252 slots, its CLUT sits at 0x200. The heap-pointer update before the jal is rewritten gp-relative
# (two lui freed) to add MAP_CLUT_EXTRA (gp+0x1134 = 0x800978A4, no exe xrefs) to the CLUT address: 0 for every
# D1 city (unchanged), CLUT_AT - 0x148 for a Driver 2 map (the plugin sets it from the level's frame before the
# level loads). PS1-native: guest instructions + one RAM word.
MAP_CLUT_GP = 0x1134
MAP_CLUT = [
    (0x80054178, 0x3C020009, 0x8F820928, "C12: lw v0, 0x928(gp) (heap pointer 0x80097098)"),
    (0x8005417C, 0x8C427098, 0x8F881134, "C12: lw t0, 0x1134(gp) (MAP_CLUT_EXTRA)"),
    (0x80054180, 0x00000000, 0x00501021, "C12: addu v0, v0, s0"),
    (0x80054184, 0x00501021, 0xAF820928, "C12: sw v0, 0x928(gp)"),
    (0x80054188, 0x3C010009, 0x00A82821, "C12: addu a1, a1, t0 (CLUT = map + 0x148 + extra)"),
    (0x8005418C, 0xAC227098, 0x00000000, "C12: nop"),
]


def map_clut_patches(exe_path):
    if os.environ.get("CHI_MAP_CLUT") == "0":        # default since 16.10. (applied with the disc exe)
        return []
    img, base = load_exe(exe_path)
    for pc, old, _new, _n in MAP_CLUT:
        if struct.unpack_from("<I", img, pc - base)[0] != old:
            raise RuntimeError("unexpected word at %08X" % pc)
    return list(MAP_CLUT)


# --- C37: Driver 2's plane height (sdHeightOnPlane: -d - (a x + c z) / b) for Driver 2 cities --------------------
# MapHeight 0x8001F5B0 and FindSurfaceD2 0x8001EEB4 (the only readers of the surface planes) compute the height as
# ((x a + z c) >> 12) - d - cell height, so a unit normal makes a slope g only g / sqrt(1 + g^2) steep (45 deg ->
# 0.71). Both now divide by divisor = 4096 + ((b - 4096) & D2_PLANES): D2_PLANES (gp+0x1110 = 0x80097880, no exe
# xrefs) is 0 in every D1 city (divisor 4096: div truncates toward zero exactly like the original
# (sum + 0xFFF if negative) >> 12, so D1 heights stay bit-identical) and -1 in a Driver 2 city (the plugin), where
# the data writes Driver 2's unit normals (b > 0) and heights become exact. The blocks are rescheduled in place
# (a load moved into the preceding branch delay slot; HI/LO hazards kept at >= 2 instructions). PS1-native.
D2_PLANES_GP = 0x1110


def _div(rs, rt):
    return ".word 0x%08x" % ((REG[rs] << 21) | (REG[rt] << 16) | 0x1A)


# C86 (23.10.): MapHeight's block added -4096 to v0 one instruction after "lw v0, -8(s0)" (load delay: the divisor came
# from a = -0xc instead of b in Driver 2 cities -> wrong heights for everything MapHeight serves, e.g. the camera)
SLOPE_DIV_MAPHEIGHT = ["lw v0, -0xc(s0)", "lw a3, -4(s0)", "mult s3, v0", "lw v0, -8(s0)", "lw t0, 0x1110(gp)",
                       "mflo v1", "addiu v0, v0, -4096", "and v0, v0, t0", "mult s4, a3", "addiu v0, v0, 4096",
                       "mflo a3", "addu a3, v1, a3", "lw v1, 0(s0)", _div("a3", "v0"), "mflo v0", "subu a0, v0, v1"]
SLOPE_DIV_FINDSURF = ["lw a0, -0xc(s0)", "lw a1, -4(s0)", "mult s3, a0", "lw a3, -8(s0)", "lw t4, 0x1110(gp)",
                      "mflo v0", "addiu v1, a3, -4096", "and v1, v1, t4", "mult s4, a1", "addiu v1, v1, 4096",
                      "lw a2, 0(s0)", "mflo t4", "addu v0, v0, t4", "nop", _div("v0", "v1"), "mflo v0",
                      "subu a2, v0, a2"]


def slope_div_patches(exe_path):
    if os.environ.get("CHI_SLOPE_DIV") == "0":        # default since 16.10. (applied with the disc exe)
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    out = []
    for start, lines, first_old in ((0x8001F8A8, SLOPE_DIV_MAPHEIGHT, 0x00000000), (0x8001F2B4, SLOPE_DIV_FINDSURF, 0x00000000)):
        words = asm(start, lines)
        if word(start) != first_old or word(start - 4) & 0xFC000000 != 0x10000000:   # a nop in a beq delay slot
            raise RuntimeError("C37 slope div: unexpected code at %08X" % start)
        out += [(start + 4 * k, word(start + 4 * k), w, "C37 plane height / b: %s" % ln) for k, (w, ln) in enumerate(zip(words, lines))]
    return out


# --- C55: Chicago's night moon -------------------------------------------------------------------------------------
# The sky sun routine FUN_80046E44 draws the sun disc (0x800473F0) and its glare (0x800493CC) unless LOOK_CITY == 3
# (LA is a night-only city: no sun). Chicago night runs as CITY 3, so its moon (D2's SKYMOON in the SKYSUN slot) was
# never drawn. The test at 0x8004702C now reads its own word SUN_CITY (0x80097884, no exe xrefs; the plugin keeps it
# = LOOK_CITY, except Chicago: 0x7F by day, 0x7E by night), and the glare call goes through a stub that skips it for
# 0x7E (the moon has no glare). Stub in the unused MDEC debug strings 0x80011868.. (no references), seeded.
MOON_STUB = 0x80011868
# C55 follow-up (user reviews of probes "look" / "look 2", 16.10.): at NIGHT a Driver 2 city shows ONLY the moon sprite:
# the stub skips the full-screen glare tile for SUN_CITY 0x7E and clears s1, the caller's sun visibility count, so
# the lens-flare chain after it (0x800470C8: drawn only for s1 != 0) is skipped too (s1 is reassigned or restored
# later in FUN_00046E44). By DAY (0x7F) the sun keeps Driver 1's glare, flare and halo, as in the Driver 1 cities.
MOON_GATE_CODE = ["lw t0, 0x1114(gp)", "addiu t1, zero, 0x7e", "beq t0, t1, MRET", "nop",
                  "j 0x800493cc", "nop", "MRET:", "jr ra", "move s1, zero"]
# The disc itself (FUN_000473F0, block 0x800474A0..0x8004751C, 32 words) is rewritten in place without its load-delay
# nops: the same 24 x 20 quad, but for the night moon (SUN_CITY 0x7E) a bigger quad (CHI_MOON_HW / _HH half sizes) and
# a3 (the visibility count, the brightness of the rotating ray halo drawn next) = 0, so the additive halo adds nothing.
# t2 / t5..t9 are free here (t2, t5 are written before their next use; t6..t9 unused in the function).
MOON_HW = int(os.environ.get("CHI_MOON_HW", "18"))
MOON_HH = int(os.environ.get("CHI_MOON_HH", "15"))
DISC_BLOCK = 0x800474A0
DISC_CODE = ["lhu t7, 0(a0)", "lhu t8, 2(a0)", "lw t6, 0x1114(gp)", "addiu t5, zero, 12", "addiu t9, zero, 10",
             "addiu t2, zero, 0x7e", "bne t6, t2, DSZ", "lui v1, 0xc",
             "move a3, zero", "addiu t5, zero, %d" % MOON_HW, "addiu t9, zero, %d" % MOON_HH,
             "DSZ:", "subu v0, t7, t5", "sh v0, 8(a1)", "subu v0, t8, t9", "sh v0, 0xa(a1)",
             "addu v0, t7, t5", "sh v0, 0x10(a1)", "subu v0, t8, t9", "sh v0, 0x12(a1)",
             "subu v0, t7, t5", "sh v0, 0x18(a1)", "addu v0, t8, t9", "sh v0, 0x1a(a1)",
             "addu v0, t7, t5", "sh v0, 0x20(a1)", "addu v0, t8, t9", "sh v0, 0x22(a1)"] + ["nop"] * 5


def moon_gate_patches(exe_path):
    if os.environ.get("CHI_MOON_GATE") == "0":        # default since 16.10. (applied with the disc exe)
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if img[MOON_STUB - base: MOON_STUB - base + 9] != b"MDEC_rest":
        raise RuntimeError("moon stub: unexpected bytes at %08X" % MOON_STUB)
    # (the load at 0x8004702C is rewritten to SUN_CITY by look_city_patches, which owns that word)
    out = [(0x80047068, 0x0C0124F3, asm(0x80047068, ["jal 0x%08x" % MOON_STUB])[0], "C55: glare via the night stub")]
    for pc, old, _new, _n in out:
        if word(pc) != old:
            raise RuntimeError("unexpected word at %08X" % pc)
    code = asm(MOON_STUB, MOON_GATE_CODE)
    assert MOON_STUB + 4 * len(code) <= CHASE_TAB
    out += [(MOON_STUB + 4 * k, word(MOON_STUB + 4 * k), w, "C55 moon stub %d" % k) for k, w in enumerate(code)]
    if os.environ.get("CHI_SUN_SPRITE") != "0":      # C55 follow-up: sprite only, bigger moon
        if word(DISC_BLOCK) != 0x94820000 or word(0x80047514) != 0x3C03000C or word(0x8004751C) != 0xA4A20022:
            raise RuntimeError("sun disc block: unexpected words")
        dcode = asm(DISC_BLOCK, DISC_CODE)
        assert len(dcode) == 32, len(dcode)
        out += [(DISC_BLOCK + 4 * k, word(DISC_BLOCK + 4 * k), w, "C55 disc block %d" % k) for k, w in enumerate(dcode)]
    return out


# --- C60 chase music: a 10-entry xm_coptrackpos (Infrastructure 16.10.) -------------------------------------------
# The chase switch in 0x8004CF50 (Driver 2's FunkUpDaBGMTunez) jumps to xm_coptrackpos[song] (lhu from table
# 0x8008AA04, 8 ints; base lui/addiu at 0x8004CF84/88, only reference 0x8004CFA4). Chicago's songs 8 / 9 (CHI_POLISH_MUSIC)
# read past its end (InitSound's SPU words) -> no chase music. The base now points at a 10-int copy in the unused MDEC
# debug strings after the C55 moon stub (0x8001188C..0x800118B3, no references, not code): Driver 1's 8 entries
# unchanged + Driver 2's Chicago chase positions (polish_music.coptrackpos_table: day 7, night 8). CHI_CHASE_TABLE=0 = off.
# C120 (probe havana 1: no chase music in Havana): Havana's songs 10 / 11 read past the 10 entries (the next stub's code,
# 0xFFF8 -> a bogus order position). The table is now 16 ints in the zero padding 0x8008A2A4..0x8008A300 (before the C114
# cave; margins kept): Driver 1's 8 + Driver 2's xm_coptrackpos_d2 for the songs of each D2 city in song-slot order
# (Chicago 8 / 9, Havana 10 / 11, Las Vegas 12 / 13, Rio 14 / 15; cityprofile songs -> chase_pos). The MDEC strings
# at 0x8001188C are no longer written. CHI_CHASE_TABLE16=0 = the 10-entry table.
CHASE_TAB = 0x8001188C
CHASE_TAB16 = 0x8008A2B0


def chase_table16() -> bytes:
    import cityprofile as cp
    import polish_music
    pos = list(polish_music.D1_COPTRACKPOS)
    for prof in (cp.CHICAGO, cp.HAVANA, cp.VEGAS, cp.RIO):     # song slots 8.. in this order (plugin s_song_base)
        assert len(prof.chase_pos) == 2, prof.name
        pos += list(prof.chase_pos)
    assert len(pos) == 16 and pos[8:10] == [polish_music.CHASE_POS[8], polish_music.CHASE_POS[9]]
    return struct.pack("<16i", *pos)


def chase_table_patches(exe_path):
    if os.environ.get("CHI_CHASE_TABLE") == "0":
        return []
    import polish_music
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if img[0x80011884 - base: 0x80011884 - base + 12] != b"MDEC_in_sync":
        raise RuntimeError("chase table: unexpected bytes at %08X" % CHASE_TAB)
    t16 = os.environ.get("CHI_CHASE_TABLE16") != "0"
    tab = chase_table16() if t16 else polish_music.coptrackpos_table()
    at = CHASE_TAB16 if t16 else CHASE_TAB
    if tab[:32] != img[0x8008AA04 - base: 0x8008AA24 - base]:
        raise RuntimeError("chase table: Driver 1's xm_coptrackpos differs")
    if t16 and any(word(a) for a in range(0x8008A2A4, 0x8008A300, 4)):
        raise RuntimeError("chase table: padding 0x8008A2A4..0x8008A300 not zero")
    out = [(0x8004CF84, 0x3C020009, 0x3C020000 | (at + 0x8000) >> 16, "C60: xm_coptrackpos base hi"),
           (0x8004CF88, 0x2442AA04, 0x24420000 | (at & 0xFFFF), "C60: xm_coptrackpos base lo")]
    for pc, old, _new, _n in out:
        if word(pc) != old:
            raise RuntimeError("unexpected word at %08X" % pc)
    out += [(at + 4 * k, word(at + 4 * k), struct.unpack_from("<I", tab, 4 * k)[0],
             "C60 chase table %d" % k) for k in range(len(tab) // 4)]
    return out


# --- C68 hang in probe "look" (Infrastructure 16.10.; EXP research_hang_look.md) --------------------------------------
# FUN_0005F0EC (ambient objects on non-road cells, list from FUN_000143CC) calls FUN_000217C8(x, z, local_30) and
# ignores its result: FUN_000217C8 writes local_30[0] (the cell's model index) only when the road-map lookup
# FUN_00021690 finds a non-zero cell word. Chicago has empty cells (word 0) inside its 960 x 1260 grid (Driver 1's
# cities have none), so local_30[0] kept stale stack data (0x3640 = half a pointer), the model table read
# 0x9F000000 + 4 * 13888 gave garbage and "lhu 2(p)" at 0x8005F350 raised AdEL -> BIOS exception loop (the hang).
# The call now goes through a stub that clears local_30[0] first (no cell = model 0, the sky: never water, so the
# object gets the land type as for any dry cell) and also falls back to 0 when the table entry is null (model not
# resident). The index itself is the road map's 10-bit model id (< 900 by the converter), so no 11th bit is needed.
# Stub in the unused part of the libgpu "$Id: sys.c" string (only its address is printed by ResetGraph) and the pad
# before it, 0x800118B4..0x800118EF; seeded. All cities (a stale index can only be wrong). CHI_C68=0 = off.
C68_STUB = 0x800118B4
C68_CODE = ["addiu sp, sp, -8", "sw ra, 0(sp)", "jal 0x800217c8", "sh zero, 0(a2)",
            "lh t0, 0x38(sp)", "lui t1, 0x%x" % ((NEW_BASE + 0x8000) >> 16), "sll t0, t0, 2", "addu t0, t0, t1",
            "lw t0, %d(t0)" % (NEW_BASE - (((NEW_BASE + 0x8000) >> 16) << 16)), "lw ra, 0(sp)",
            "bne t0, zero, C68OK", "addiu sp, sp, 8", "sh zero, 0x30(sp)", "C68OK:", "jr ra", "nop"]


def c68_patches(exe_path):
    if os.environ.get("CHI_C68") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if word(C68_STUB) != 0 or img[0x800118B8 - base: 0x800118B8 - base + 10] != b"$Id: sys.c" or \
            img[0x800118F0 - base: 0x800118F0 - base + 10] != b"ResetGraph":
        raise RuntimeError("C68 stub: unexpected bytes at %08X" % C68_STUB)
    if word(0x8005F334) not in (0x3C03000A, 0x3C039F00, 0x3C030000 | ((NEW_BASE + 0x8000) >> 16)):
        raise RuntimeError("C68: unexpected model table load at 8005F334")
    out = [(0x8005F318, 0x0C0085F2, asm(0x8005F318, ["jal 0x%08x" % C68_STUB])[0], "C68: cell model lookup via the stub")]
    if word(0x8005F318) != 0x0C0085F2:
        raise RuntimeError("unexpected word at 8005F318")
    code = asm(C68_STUB, C68_CODE)
    assert C68_STUB + 4 * len(code) <= 0x800118F0
    out += [(C68_STUB + 4 * k, word(C68_STUB + 4 * k), w, "C68 stub %d" % k) for k, w in enumerate(code)]
    return out


# --- C45 quay: near-only subdivision for Driver 2 cities (Driver 2's own rule, REDRIVER2 draw.c / tile.c) -------
# D1 subdivides a world quad only when its model flags it (0x20 / 0x40) and never a big ground/water tile in its mid
# band, so a large polygon passing the camera projects a vertex at/behind the camera plane (GTE overflow, x/y
# saturated) -> the stretched planes at the quay (GATE 1204, SHOREWALL 1215, water tile 683). Driver 2 subdivides
# whatever gets near and drops the too-near pieces. Gated by NEAR_SUB (gp+0x1124 = 0x80097894, no exe xrefs):
# bit 0 = world quads, bit 1 = tiles; the plugin sets 3 in a Driver 2 city (CHI_NEAR_SUB_BITS overrides for tests),
# 0 keeps every D1 map as before.
# 1. World quads: the polygon handler table entry for textured quads (scratchpad 0x8C, set at 0x8002D534/38,
#    originally 0x8003056C) points at WQ in the cave: with bit 0 set, a quad whose v0-v3 screen diagonal spans
#    >= NEAR_SUB_PX (64) pixels gets its 4 vertices' depth from the GTE (RTPT + RTPS with the object's matrix); if one
#    lies nearer than NEAR_SUB_Z (600) it goes to the 4x4 subdivision handler 0x80030F60, whose pieces pass
#    0x80030C20; every other quad runs a copy of the original handler inline (no extra call).
#    (A screen guard band missed walls whose near vertex projects inside the screen; gating by the object's near
#    level missed the shore walls (level 0 at the camera); all objects without the pre-filter cost 3 % FPS.)
# 2. Ground/water tiles: the near-band test (0x80027518, depth < 2000 -> 3x3 subdivided routine 0x800287A4) admits
#    depth < 2300 to the cave, which keeps depth < 2000 and adds depth < bounding radius (model +8) + 100 when bit 1
#    is set: only a big tile (water 683, radius 2120) whose edge reaches the camera qualifies.
# 3. Sub-pieces (0x80030C20): dropped when avg sz / 2 < 0x20 + NEAR_PIECE (gp+0x113C = 0x800978AC; plugin: 96 in a
#    Driver 2 city, D1 0 = its own 0x20), as Driver 2 drops its too-near pieces.
# Code cave: libgpu debug strings 0x80011924..0x80011AD7 (SetGraphDebug text: printed only for a level != 0, main
# passes 0; SetGrapQue .. PutDispEnv: GPU debug level >= 2 only; GPU-timeout text: only on a GPU timeout;
# 'LoadImage2': no reference); seeded in seeds/ghidra_funcs.txt (KSEG0: WQ, TCAVE) so the recompiler compiles it
# natively. PS1-native (guest code + two RAM words). Cost 16.10. at fps_drop_2: about -1.3 % (world -0.4, tiles
# -0.8: tiles at depth 2000..2300 pass the cave).
NEAR_SUB_GP = 0x1124
NEAR_SUB_CAVE = 0x80011924          # from the SetGraphDebug text (printed only for a level != 0; main sets 0)
NEAR_SUB_CAVE_END = 0x80011AD8      # + the GPU-timeout text and 'LoadImage2' (debug/error prints only)
NEAR_SUB_Z = int(os.environ.get("CHI_NEAR_SUB_Z", "600"))   # a quad with a vertex this near (SZ) is subdivided
NEAR_SUB_PX = int(os.environ.get("CHI_NEAR_SUB_PX", "64"))   # ... if its v0-v3 diagonal spans this many pixels
QUAD_HANDLER = 0x8003056C


def _near_sub_code(img, base):
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    plain = [word(QUAD_HANDLER + 4 * k) for k in range(25)]      # sw ra .. jr ra; sw t0,-0x24(v0) (no relative branches)
    assert plain[23] == 0x03E00008, "unexpected quad handler"
    c = NEAR_SUB_CAVE
    LW = lambda rt, off, base: ".word 0x%08x" % ((0x32 << 26) | (REG[base] << 21) | (rt << 16) | (off & 0xFFFF))   # lwc2
    MF = lambda rt, rd: ".word 0x%08x" % (0x48000000 | (REG[rt] << 16) | (rd << 11))                         # mfc2
    RTPT, RTPS = ".word 0x4a280030", ".word 0x4a180001"
    world = ["WQ:", "lw t0, 0x1124(gp)", "nop", "andi t0, t0, 1", "beq t0, zero, PLAIN", "nop",
             # cheap screen pre-filter: the diagonal v0-v3 spans >= NEAR_SUB_PX (|dx| + |dy|), else plain
             "sll t0, t1, 2", "andi t0, t0, 0x3fc", "addu t0, t0, v1", "lw s2, 0x1f0(t0)",
             "srl t0, t1, 22", "andi t0, t0, 0x3fc", "addu t0, t0, v1", "lw s3, 0x1f0(t0)",
             "sll t0, s2, 16", "sra t0, t0, 16", "sll t4, s3, 16", "sra t4, t4, 16", "subu t0, t4, t0",
             "sra t4, t0, 31", "xor t0, t0, t4", "subu t0, t0, t4",
             "sra s2, s2, 16", "sra s3, s3, 16", "subu s2, s3, s2", "sra t4, s2, 31", "xor s2, s2, t4", "subu s2, s2, t4",
             "addu t0, t0, s2", "sltiu t0, t0, %d" % NEAR_SUB_PX, "bne t0, zero, PLAIN", "lw t5, 0x74(v1)",
             # depth test: SZ of the 4 vertices (GTE, the object's matrix is loaded); any < NEAR_SUB_Z -> 4x4
             "sll t0, t1, 3", "andi t0, t0, 0x7f8", "addu t0, t0, t5", LW(0, 0, "t0"), LW(1, 4, "t0"),
             "srl t0, t1, 5", "andi t0, t0, 0x7f8", "addu t0, t0, t5", LW(2, 0, "t0"), LW(3, 4, "t0"),
             "srl t0, t1, 13", "andi t0, t0, 0x7f8", "addu t0, t0, t5", LW(4, 0, "t0"), LW(5, 4, "t0"),
             "srl t0, t1, 21", "andi t0, t0, 0x7f8", RTPT, "addu t0, t0, t5",
             MF("s2", 17), MF("s3", 18), MF("s4", 19), LW(0, 0, "t0"), LW(1, 4, "t0"), "nop", RTPS,
             "sltiu s2, s2, %d" % NEAR_SUB_Z, "sltiu s3, s3, %d" % NEAR_SUB_Z, MF("t4", 19),
             "sltiu s4, s4, %d" % NEAR_SUB_Z, "or s2, s2, s3", "sltiu t4, t4, %d" % NEAR_SUB_Z,
             "or s2, s2, s4", "or s2, s2, t4",
             "bne s2, zero, 0x80030f60", "nop",
             "PLAIN:"] + ["nop"] * 25
    if os.environ.get("CHI_NEAR_SUB_DBG") == "1":
        # TEST ONLY (isolated roots): no screen pre-filter; after the depth transform the 4 SZ values sit in
        # s2 s3 s4 t0 while a dummy store to 0x80011920 runs, so a RAM-write trace logs them with t1 / a1 per quad
        i0 = world.index("sll t0, t1, 2"); i1 = world.index("lw t5, 0x74(v1)")
        world[i0:i1 + 1] = ["lw t5, 0x74(v1)"]
        j0 = world.index("sltiu s2, s2, %d" % NEAR_SUB_Z); j1 = world.index("bne s2, zero, 0x80030f60")
        world[j0:j1] = [MF("s2", 16), MF("s3", 17), MF("s4", 18), MF("t0", 19), "lui t4, 0x8001", "sw t1, 0x1920(t4)",
                        "sltiu s2, s2, %d" % NEAR_SUB_Z, "sltiu s3, s3, %d" % NEAR_SUB_Z, "sltiu s4, s4, %d" % NEAR_SUB_Z,
                        "sltiu t0, t0, %d" % NEAR_SUB_Z, "or s2, s2, s3", "or s2, s2, s4", "or s2, s2, t0"]
        k = world.index(MF("s2", 17)); world[k:k + 3] = []       # the early SZ reads (the debug block reads all four)
    tile = ["TCAVE:", "slti v0, a3, 0x7d0", "bne v0, zero, TNEAR", "lw v1, 0x1124(gp)",
            "lhu v0, 8(a2)", "andi v1, v1, 2", "beq v1, zero, TMID", "addiu v0, v0, 100",
            "slt v0, a3, v0", "bne v0, zero, TNEAR",              # depth < radius + 100 (only big tiles reach it
            "TMID:", "lui a1, 9", "j 0x80027534", "lw a1, 0x7530(a1)",   # below the 2300 entry band); delay harmless
            "TNEAR:", "jal 0x800287a4", "move a1, a3", "j 0x8002757c", "addiu s1, s1, 1"]
    lines = world + tile
    words = asm(c, lines)
    labels, pc = {}, c
    for ln in lines:
        if ln.endswith(":"):
            labels[ln[:-1]] = pc
        else:
            pc += 4
    k0 = (labels["PLAIN"] - c) // 4
    words[k0:k0 + 25] = plain
    assert c + 4 * len(words) <= 0x80011AC8, "cave overflow: %d words (C144 cave from 0x80011AC8)" % len(words)
    return words, labels


def near_sub_patches(exe_path):
    if os.environ.get("CHI_NEAR_SUB") != "1":        # C45 not accepted yet (16.10.): opt-in, isolated test roots only
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    words, lab = _near_sub_code(img, base)
    if img[NEAR_SUB_CAVE - base: NEAR_SUB_CAVE - base + 13] != b"SetGraphDebug" or img[0x80011A98 - base: 0x80011AA3 - base] != b"GPU timeout":
        raise RuntimeError("near-sub cave: unexpected bytes at %08X" % NEAR_SUB_CAVE)
    wq = lab["WQ"] & 0x1FFFFFFF                       # the table holds KUSEG addresses (0x0003056C)
    out = [(0x8002D534, 0x3C020003, asm(0x8002D534, ["lui v0, 0x%x" % (wq >> 16)])[0],
            "C45: quad handler table entry -> near-sub WQ (cave)"),
           (0x8002D538, 0x2442056C, asm(0x8002D538, ["addiu v0, v0, 0x%x" % (wq & 0xFFFF)])[0], "C45: (low half)"),
           (0x80027518, 0x28E207D0, asm(0x80027518, ["slti v0, a3, 0x8fc"])[0],
            "C45: tile near band: depth < 2300 goes to the cave"),
           (0x80027524, 0x0C00A1E9, asm(0x80027524, ["j 0x%08x" % lab["TCAVE"]])[0], "C45: tile near routine via the cave")]
    # 3. Sub-pieces (0x80030C20, every subdivided world quad): a piece is dropped when its avg sz / 2 < 0x20 + NEAR_PIECE
    #    (gp+0x113C = 0x800978AC, no exe xrefs; 0 = D1's 0x20, the plugin sets Driver 2's value), as Driver 2 drops
    #    its too-near pieces; the original lui at 0x80030CD4 becomes the branch delay slot.
    out += [(0x80030CC0, 0x001188C3, asm(0x80030CC0, ["lw at, 0x113c(gp)"])[0], "C45: piece near limit: lw at, NEAR_PIECE"),
            (0x80030CC4, 0x24010020, 0x001188C3, "C45: sra s1, s1, 3"),
            (0x80030CC8, 0x02210822, asm(0x80030CC8, ["addiu at, at, 0x20"])[0], "C45: addiu at, at, 0x20"),
            (0x80030CCC, 0x0420007B, 0x02210822, "C45: sub at, s1, at"),
            (0x80030CD0, 0x00000000, asm(0x80030CD0, ["bltz at, 0x80030ebc"])[0], "C45: bltz at, drop (delay: the lui)")]
    assert (wq & 0xFFFF) < 0x8000
    for pc, old, _new, _n in out:
        if word(pc) != old:
            raise RuntimeError("unexpected word at %08X" % pc)
    out += [(NEAR_SUB_CAVE + 4 * k, word(NEAR_SUB_CAVE + 4 * k), w, "C45 near-sub cave %d" % k) for k, w in enumerate(words)]
    return out


# --- C67 affine facade seams (Infrastructure 16.10.; Polish NOTES "C7 round 2 + C67") ---------------------------------
# Textured quads flagged 0x40 / 0x60 (Chicago's facades, C40 default) always take Driver 1's light handler
# (handler table entry 0x9C, set at 0x8002D564/68: 0x80030718), a fixed 2 x 2 split, so a tall facade near the camera
# shows the affine kink between the triangles of each piece, while far ones pay for a split they don't need. In a
# Driver 2 city (D2_PLANES gp+0x1110 != 0) the entry now goes to cave LQ, Driver 2's own rule (REDRIVER2 draw.c,
# n == 1): SZ of the 4 corners (GTE, the object's matrix is loaded); diff = max - min; diff * 4 <= minZ - C67_NEAR ->
# the plain handler 0x8003056C (no split); else minZ - C67_FINE < diff * 2 -> the 4 x 4 handler 0x80030F60, else the
# original 2 x 2. Driver 1 cities: straight to 0x80030718. Uses t0 t3 t4 t5 s2 s3 (free at a handler entry; t6 t8 t9
# s1 are the caller's and saved by the handlers). Cave: the libgpu debug strings 0x80011924.. (NEAR_SUB's cave; the
# two groups are exclusive, NEAR_SUB stays an opt-in experiment). CHI_C67=0 = off.
C67_NEAR = int(os.environ.get("CHI_C67_NEAR", "350"))
C67_PX = int(os.environ.get("CHI_C67_PX", "96"))          # round 2: a quad this big on screen is always split (0 = off)
C67_FINE = int(os.environ.get("CHI_C67_FINE", "1"))       # D2: 150; #149 (15.11., C432): 1 = an all-behind quad (minZ 0, diff 0) goes to 4 x 4, whose piece drop removes it; otherwise = 0 (fps_drop_2 baseline; 64 cost 4 %)


def _c67_code():
    LW = lambda rt, off, base: ".word 0x%08x" % ((0x32 << 26) | (REG[base] << 21) | (rt << 16) | (off & 0xFFFF))
    MF = lambda rt, rd: ".word 0x%08x" % (0x48000000 | (REG[rt] << 16) | (rd << 11))
    RTPT, RTPS, NCLIP = ".word 0x4a280030", ".word 0x4a180001", ".word 0x4b400006"
    return ["LQ:", "lw t0, 0x1110(gp)", "lw t5, 0x74(v1)", "beq t0, zero, 0x80030718", "sll t0, t1, 3",
            "andi t0, t0, 0x7f8", "addu t0, t0, t5", LW(0, 0, "t0"), LW(1, 4, "t0"),
            "srl t0, t1, 5", "andi t0, t0, 0x7f8", "addu t0, t0, t5", LW(2, 0, "t0"), LW(3, 4, "t0"),
            "srl t0, t1, 13", "andi t0, t0, 0x7f8", "addu t0, t0, t5", LW(4, 0, "t0"), LW(5, 4, "t0"),
            "srl t0, t1, 21", "andi t0, t0, 0x7f8", RTPT, "addu t0, t0, t5",
            MF("s2", 17), MF("s3", 18), MF("t4", 19), LW(0, 0, "t0"), LW(1, 4, "t0"),
            # C70: Driver 2 draws a quad only when it faces the camera (draw.c: NCLIP of the first three corners > 0);
            # Driver 1 only culls whole polygon groups, so back faces of the quay wall strips (below the road, facing
            # the water) were drawn over the road at the car. NCLIP <= C70_SIGN... -> return without drawing.
        ] + ([NCLIP, MF("t3", 24), "nop", "blez t3, LQBACK" if C70_CULL > 0 else "bgez t3, LQBACK", "nop"] if C70_CULL else []) + [
            # the projected corners go into the screen cache (v1 + 0x1F0 + 4 * index), so the plain handler draws
            # them right even for vertices the renderer did not transform (index >= tri_verts of a near object)
            MF("t3", 12), "sll t5, t1, 2", "andi t5, t5, 0x3fc", "addu t5, t5, v1", "sw t3, 0x1f0(t5)",
            MF("t3", 13), "srl t5, t1, 6", "andi t5, t5, 0x3fc", "addu t5, t5, v1", "sw t3, 0x1f0(t5)",
            MF("t3", 14), "srl t5, t1, 14", "andi t5, t5, 0x3fc", "addu t5, t5, v1", "sw t3, 0x1f0(t5)",
            RTPS, "srl t5, t1, 22", "andi t5, t5, 0x3fc", "addu t5, t5, v1", MF("t3", 14), "sw t3, 0x1f0(t5)",
            "move t0, s2",                                     # t0 = min, s2 = max over s2 s3 t4 t5
            "slt t3, s3, t0", "beq t3, zero, LQ1", "slt t3, s2, s3", "move t0, s3",
            "LQ1:", "beq t3, zero, LQ2", "nop", "move s2, s3",
            "LQ2:", MF("t5", 19), "slt t3, t4, t0", "beq t3, zero, LQ3", "slt t3, s2, t4", "move t0, t4",
            "LQ3:", "beq t3, zero, LQ4", "slt t3, t5, t0", "move s2, t4",
            "LQ4:", "beq t3, zero, LQ5", "slt t3, s2, t5", "move t0, t5",
            "LQ5:", "beq t3, zero, LQ6", "nop", "move s2, t5",
            "LQ6:", "subu s2, s2, t0", "sll s3, s2, 2", "addiu t3, t0, %d" % -C67_NEAR, "slt t3, t3, s3",
            "bne t3, zero, LQSUB", "sll s3, s2, 1"] + ([
            # C67 round 2: a quad big on screen is split even with a small depth spread (affine kinks on facades
            # that span ~100+ px): plain only when the v1-v3 diagonal |dx| + |dy| < C67_PX (GTE SXY0 / SXY2 after
            # the RTPS = corners 1 and 3)
            MF("t3", 12), MF("t5", 14), "nop",
            "sll s3, t3, 16", "sra s3, s3, 16", "sll t4, t5, 16", "sra t4, t4, 16", "subu s3, s3, t4",
            "sra t4, s3, 31", "xor s3, s3, t4", "subu s3, s3, t4",
            "sra t3, t3, 16", "sra t5, t5, 16", "subu t3, t3, t5", "sra t4, t3, 31", "xor t3, t3, t4", "subu t3, t3, t4",
            "addu s3, s3, t3", "sltiu t3, s3, %d" % C67_PX] if C67_PX else ["addiu t3, zero, 1"]) + [
            "bne t3, zero, LQPLAIN", "sll s3, s2, 1",
            "LQSUB:", "addiu t3, t0, %d" % -C67_FINE, "slt t3, t3, s3", "bne t3, zero, 0x80030f60", "nop",
            "j 0x80030718", "nop",
            "LQPLAIN:", "j 0x8003056c", "nop"] + (["LQBACK:", "jr ra", "nop"] if C70_CULL else [])


# --- C70 near-camera strips (Infrastructure 16.10.) -------------------------------------------------------------------
# The quay's long wall strips (models 1114/1115, 0x60, up to 9462 units) pass beside and behind the camera; through C67
# they take the 4 x 4 handler, but a piece with a corner behind the camera (GTE SZ clamped to 0) is still drawn, as a
# stretched grey face at/under the car. Driver 2 drops such sub-quads (draw.c: OTZ / nclip). The piece routine's drop
# test (0x80030CC0..D0: avg sz / 2 < 0x20 -> skip) now calls PCAVE (after LQ in the same cave): the same test, and in
# a Driver 2 city also "any of the piece's 4 grid corners has SZ < C70_NEAR" -> skip. ra is kept in s4 around the call
# (s4 is written before its next read in the routine). CHI_C70=0 = off.
C70_NEAR = int(os.environ.get("CHI_C70_NEAR", "0"))     # #214 window 24.11.: default 0 (probe 54-58 exe; was 32)
C70_CULL = int(os.environ.get("CHI_C70_CULL", "0"))      # TEST ONLY (16.10.: culled railings): 1 = draw only NCLIP > 0 (Driver 2), -1 = only < 0, 0 = off


# #149 (15.11., C432): PCAVE moved to its own cave C70_CAVE = the dead Driver 1 function 0x8005FECC..0x8005FF70 (41
# words; no caller: refscan 0x8005FECC..0x8005FF70 = only its own jump table 0x80010F40 (referenced from inside the
# range), Ghidra xrefs 0, neighbours 0x8005FF70.. live + seeded) - the C67 cave holds LQ only (105 words, full). The
# routine no longer clobbers s1 (the piece's avg sz / 2, read again at 0x80030D78 for the screen-bounds test): the four
# corner indices are walked by shifting t3 with a sentinel bit. Driver 2 (tile.c drawMesh) drops a piece at
# avg z <= 5 / back face; corners behind the camera (GTE SZ 0, saturated SXY) are dropped here (beyond D2).
C70_CAVE, C70_CAVE_END = 0x8005FECC, 0x8005FF70


def _c70_code():
    return ["PCAVE:", "sra s1, s1, 3", "slti at, s1, 0x20", "bne at, zero, PRET", "lw t3, 0x1110(gp)", "nop",
            "beq t3, zero, PRET", "lw t3, -4(t1)", "nop",
            "sll t3, t3, 11", "srl t3, t3, 11", "lui at, 0x20", "or t3, t3, at",      # index bits 0..20 + sentinel bit 21
            "PL:", "andi at, t3, 0x3e", "sll at, at, 2", "addu at, at, v1", "lw at, 0xe8(at)",
            "srl t3, t3, 5", "slti at, at, %d" % C70_NEAR, "bne at, zero, PRET", "nop",
            "sltiu at, t3, 4", "beq at, zero, PL", "nop",
            "jr ra", "move at, zero",
            "PRET:", "jr ra", "nop"]


# --- C42 engine step: Driver 2 player cars (damage rule, damage rows, collision box) -------------------------
# (Infrastructure 17.10.; design in NOTES "C42 engine step".) All gated by main-RAM words the plugin writes only while
# a car set 4 level with Driver 2 player cars is loaded; 0 everywhere else = Driver 1's own behaviour.
#  - DentCar 0x8003E6A0, UV damage per polygon: the player's clamp (3) and shift (<< 6 per stage) come from
#    3 ^ PDMG and 6 ^ (PDMG >> 1) (PDMG = 0x80093380 = gp-0x33F0; 2 = Driver 2 player cars take the AI rule: one stage,
#    +128 = their damage twins; 0 = Driver 1's +64 x 3 stages).
#    Words: 0x80093380.. inside a 3144-byte zero block of the exe image (0x80093378..0x80093FC0: no xrefs, no pointer
#    formation into it, zero in all 71 RAM dumps). NOT free: 0x80097860..0x80097893 (a buffer, non-zero in 17 dumps) and
#    0x800988C8..0x80098977 (the felony event tables, FUN_00063C60 / FUN_000650E4: word k = event k's (counter, threshold);
#    the first C42E draft used events 2-5 there).
#  - player zone rows: entry 4 of the player verts / polys tables (0x8008A6CC / 0x8008A70C, data words) is set by the
#    plugin to its "car tables" block in mod memory (Driver 2 rows for choices 0..3, or Driver 1's copied from DTL for a
#    car set 4 level with Driver 1 player cars); no exe patch (0x9F082310 is the FPS overlay's block).
#  - collision box: Driver 1 uses one box for every car (car-car 0x80067C9C: half 186 x 90 x 520, 162 x 468 variant;
#    scenery 0x8003FF0C: 169 / 138 x 520; broad phase 0x8001FAFC: rotated 209 / 585 + 90). Driver 2 civilians x1.32
#    are within 8 % of that (170-183 x 110-115 x 495-523), its player cars are not (fire engine 263 x 236 x 891):
#    the player car (car index 0) takes half width / length PBX / PBZ (0x80093384 / 88) car-car (height stays 90) and
#    PBS / PBZ (0x8009338C low half) scenery when PBX / PBS != 0; the broad-phase margin is 90 + the high half of PBS
#    for all cars (the player's extra reach over Driver 1's 585 / 209; 0 for Driver 2 cars of Driver 1's size).
C42E_GP = {"PDMG": -0x33F0, "PBX": -0x33EC, "PBZ": -0x33E8, "PBS": -0x33E4}     # 0x80093380..0x8009338C


def c42e_patches(exe_path):
    if os.environ.get("CHI_C42E") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    g = C42E_GP
    expect = {0x8003EA1C: 0x11E00007, 0x8003EA88: 0x11E00004, 0x80067D60: 0x9063012E, 0x8001FBA8: 0x2468005A,
              0x8001FC0C: 0x2463005A, 0x8004006C: 0x24020208,
              0x8003FFAC: 0x8E420018, 0x80040020: 0x8E430040}
    for a, w in expect.items():
        if word(a) != w:
            raise RuntimeError("C42E: unexpected word %08X at %08X" % (word(a), a))
    out = []
    # (DentCar clamp / shift: c42d_patches since C42 r3)
    # car-car box (FUN_00067C9C loop body): copies without load-delay nops, then the original box choice, then the player box
    out += rewrite(exe_path, 0x80067CD0, asm(0x80067CD0, [
        "lh v0, 4(v1)", "lh t2, 0xa(v1)", "lh t3, 0x10(v1)", "lh t4, 6(v1)",
        "sw v0, 0(a1)", "sw t2, 4(a1)", "sw t3, 8(a1)", "sw t4, 0x20(a1)",
        "lh v0, 0xc(v1)", "lh t2, 0x12(v1)", "lh t3, 8(v1)", "lh t4, 0xe(v1)",
        "sw v0, 0x24(a1)", "sw t2, 0x28(a1)", "sw t3, 0x10(a1)", "sw t4, 0x14(a1)",
        "lh v0, 0x14(v1)", "lw t2, 0x18(v1)", "lw t3, 0x1c(v1)", "lw t4, 0x20(v1)",
        "sw v0, 0x18(a1)", "sw t2, 0x30(a1)", "sw t3, 0x34(a1)", "sw t4, 0x38(a1)",
        "move t5, v1",
        "lbu v1, 0x12e(v1)", "addiu v0, zero, 1", "bne v1, v0, PBA", "addiu v0, zero, 0xba",
        "lbu v0, 0(a2)", "nop", "beq v0, zero, PBA", "addiu v0, zero, 0xba",
        "lbu v0, 0x12e(a2)", "nop", "beq v0, v1, PBA0", "addiu v0, zero, 0xa2",
        "sw v0, 0x40(a1)", "j PZ", "addiu v0, zero, 0x1d4",
        "PBA0:", "addiu v0, zero, 0xba",
        "PBA:", "sw v0, 0x40(a1)", "addiu v0, zero, 0x208",
        "PZ:", "sw v0, 0x44(a1)", "addiu v0, zero, 0x5a", "sw v0, 0x48(a1)",
        # R33: the player / special box choice lives in BOXCAVE (c42m, LoadCosmetics' dead space)
        "j %#x" % C42B_CAVE, "nop"] + ([
        # C232 (#58 07.11.): box half HEIGHT per model (CBOX's exit comes here with v0 = the model byte, loaded in its
        # jump's delay slot): YH[model & 7] (int16, zero block 0x80093980, plugin) replaces Driver 1's fixed 90 when set
        "YHB:", "move at, gp", "andi v0, v0, 7", "sll v0, v0, 1", "addu at, at, v0", "lh v0, %d(at)" % C232_YH_GP, "nop",
        "beq v0, zero, YHE", "nop", "sw v0, 0x48(a1)", "YHE:"] if C232_ON and C150_ON else []), 0x80067DB4), "C42E: car-car box")
    # broad phase margin 90 + PBS >> 16
    # C40 lever 1 (24.10.): the margin from each car's OWN matrix pad (car + 0x16 = -0xB6(a2), written by the plugin: the
    # player's / the special's reach, 0 = Driver 1) instead of PBS high half for every car (every traffic pair ran the SAT).
    # CHI_C40M=0: the old shared margin.
    bm = ["lh t2, -0xb6(a2)"] if os.environ.get("CHI_C40M", "1") != "0" else ["lh t2, %d(gp)" % (g["PBS"] + 2)]
    out += [(0x8001FB70, word(0x8001FB70), asm(0x8001FB70, bm)[0], "C42E: broad margin load (C40: per-car pad)"),
            (0x8001FB94, word(0x8001FB94), asm(0x8001FB94, ["addiu t2, t2, 0x5a"])[0], "C42E: broad margin + 90"),
            (0x8001FBA8, word(0x8001FBA8), asm(0x8001FBA8, ["addu t0, v1, t2"])[0], "C42E: broad x margin"),
            (0x8001FC0C, word(0x8001FC0C), asm(0x8001FC0C, ["addu v1, v1, t2"])[0], "C42E: broad z margin")]
    # scenery box (FUN_0003FF0C): shared path compacted (+ car index, PBS, PBZ), non-0x19 path with the player box
    out += rewrite(exe_path, 0x8003FFAC, asm(0x8003FFAC, [
        "lw v0, 0x18(s2)", "lui v1, 0xb", "sw v0, 0x20(sp)", "sw v0, 0x70c4(v1)",
        "lw v0, 0x20(s2)", "addiu a0, v1, 0x70c4", "sw v0, 0x28(sp)", "sw v0, 8(a0)",
        "lw v0, 0xf8(s2)", "lbu t4, 0(s2)", "sw v0, 0x40(a0)",
        "lh t5, %d(gp)" % g["PBS"], "lw t6, %d(gp)" % g["PBZ"], "sltu t4, zero, t4", "addiu t4, t4, -1"], 0x8003FFE8),
        "C42E: scenery shared")
    out += rewrite(exe_path, 0x80040020, asm(0x80040020, [
        "lw v1, 0x40(s2)", "lw v0, 0x48(s2)", "lw a1, 0x18(s2)",
        "addiu v1, v1, 0x800", "sra v1, v1, 12", "sw v1, 0x30(a0)", "addu a1, a1, v1", "sw a1, 0x18(s2)",
        "lw a1, 0x20(s2)", "addiu v0, v0, 0x800", "sra v0, v0, 12", "sw v0, 0x38(a0)", "addu a1, a1, v0", "sw a1, 0x20(s2)"]
        + (["and t5, t5, t4", "jal %#x" % C168_SBOX, "nop", "sw v0, 0x44(a0)", "sw a1, 0x48(a0)"] if C168_ON else [
        "lbu v1, 0x12e(s2)", "and t5, t5, t4", "addiu v0, zero, 0x208", "xori v1, v1, 1",
        "bne v1, zero, S1", "addiu a1, zero, 0xa9", "addiu a1, zero, 0x8a",
        "S1:", "beq t5, zero, S2", "nop", "move a1, t5", "move v0, t6",
        "S2:", "sw v0, 0x44(a0)", "sw a1, 0x48(a0)"]), 0x8004008C), "C42E: scenery box")
    return [o for o in out if o[1] != o[2]]


# --- C66: car polygons through the camera (Infrastructure 17.10.) -----------------------------------------------------
# A car right behind / under the chase camera (a cop ramming the player) had vertices behind the camera: RTPT saturates
# them and the car drawers (triangles 0x8003DF94, quads 0x8003E244) drew huge garbled polygons over the bottom of the
# screen (no near test in Driver 1's car code). Now the GTE FLAG of the RTPT (bit 31: SZ / divide / SX-SY saturation)
# rejects the polygon like a back face, masked by NEARCULL (0x80093390, plugin: 0x80000000 while Chicago is loaded,
# 0 = Driver 1's behaviour). The FLAG is read before NCLIP (which resets it); the quad drawer keeps the mask in fp
# (saved by its prologue), the triangle drawer loads it per polygon into the free load-delay slot.
NEARCULL_GP = -0x33E0


def c66_patches(exe_path):
    if os.environ.get("CHI_C66") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    expect = {0x8003E0A0: 0x4B400006, 0x8003E0A4: 0, 0x8003E0B0: 0, 0x8003E0C8: 0, 0x8003E0D8: 0, 0x8003E0E0: 0,
              0x8003E2C8: 0, 0x8003E35C: 0x4B400006, 0x8003E388: 0, 0x8003E394: 0, 0x8003E398: 0, 0x8003E39C: 0x4A180001}
    for a, w in expect.items():
        if word(a) != w:
            raise RuntimeError("C66: unexpected word %08X at %08X" % (word(a), a))
    W = lambda a: ".word %#x" % word(a)
    out = []
    tri = {0x8003E0A0: ".word 0x4841f800", 0x8003E0A4: ".word 0x4b400006", 0x8003E0B0: "lw v1, %d(gp)" % NEARCULL_GP,
           0x8003E0C8: "and at, at, v1", 0x8003E0D8: "bltz at, 0x8003e204", 0x8003E0DC: "nop", 0x8003E0E0: "bltz v0, 0x8003e204"}
    for a, ln in tri.items():
        out.append((a, word(a), asm(a, [ln])[0], "C66: car triangle near test"))
    out.append((0x8003E2C8, word(0x8003E2C8), asm(0x8003E2C8, ["lw fp, %d(gp)" % NEARCULL_GP])[0], "C66: car quads: mask in fp"))
    quad = asm(0x8003E35C, [
        ".word 0x4843f800",                       # cfc2 v1, FLAG (of the RTPT)
        ".word 0x4b400006",                       # NCLIP
        W(0x8003E360), W(0x8003E364), W(0x8003E368),   # swc2 SXY0..2 -> prim
        W(0x8003E36C),                            # mfc2 t7, MAC0
        "beq s1, zero, QA",
        W(0x8003E374),                            # addiu v0, t1, 0x28
        W(0x8003E378), W(0x8003E37C), W(0x8003E380),
        "QA:", "and v1, v1, fp",
        W(0x8003E38C), W(0x8003E390),             # lwc2 VXY0 / VZ0 of the 4th vertex
        "or t7, t7, v1",
        "bltz t7, 0x8003e500",
        ".word 0x4a180001"], 0x8003E3A0)          # RTPS (delay slot; harmless when skipped)
    for k, w in enumerate(quad):
        a = 0x8003E35C + 4 * k
        if word(a) != w:
            out.append((a, word(a), w, "C66: car quad near test %d" % k))
    return out


# --- C42 r3: wheel size per car (Infrastructure 17.10.) --------------------------------------------------------------
# DrawCarWheels (0x8003B208) rotates the shared wheel models' rim vertices at a fixed radius 101 (x 0x65 as shift-adds,
# 4 sites). The sites now multiply by 101 + WHEEL_RIM (0x80093394 = gp-0x33DC, zero block; the plugin's DrawCarWheels
# entry hook writes the car's rim - 101 together with the tread / hub vertices; 0 = Driver 1's 101).
WHEEL_RIM_GP = -0x33DC


def c42w_patches(exe_path):
    if os.environ.get("CHI_C42W") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    out = []
    for a, src, dst, first in ((0x8003B3CC, "a1", "t2", True), (0x8003B3E8, "v1", "t3", False),
                               (0x8003B488, "a2", "t2", True), (0x8003B4A4, "v1", "t3", False)):
        if word(a + 24) >> 16 != 0x0002 or word(a + 24) & 0x7FF != (0xC << 6) | 3:
            raise RuntimeError("C42W: unexpected rim site at %08X" % a)
        lines = (["lw t9, %d(gp)" % WHEEL_RIM_GP, "nop", "addiu t9, t9, 0x65"] if first else []) + \
                ["mult %s, t9" % src, "mflo v0", "sra %s, v0, 12" % dst]
        out += rewrite(exe_path, a, asm(a, lines, a + 28), "C42W: wheel rim radius")
    return out


# --- C42 r3: Driver 2's DentCar texture rule (Infrastructure 17.10.) -----------------------------------------------------
# D2 (denting.c): level = clamp(sum >> 10, 0, 2), offset = ((L^1) ^ ((L^1)|level)) * 64 with L = the polygon's damage kind
# (0 body: clean at level 1, its +128 twin at level 2; 1 lights: +64 / +128). Driver 1 shifted every damaged polygon of an
# AI car by +128 at level 1 (cap 1): Driver 2 bodies showed their wreck texture at the first scratch and polygons without a
# twin showed neighbours. RULEB (0x80093398) = 1 with a level table (plugin): AI cap 2, the shift loop calls DCAVE, which
# reads L from LTABC (AI rows by resident model, 0x8009339C) or LTABP (player rows by choice, 0x800933A0). RULEB 0 =
# Driver 1's caps / shifts (player cap 3 ^ PDMG, shift 6 ^ (PDMG >> 1), AI 1 / 7). DCAVE lives in the exe's zero block
# (two pieces in unreferenced library version strings, seeded: DCAVE1 = "$Id: intr.c ..." 0x80011BB8 (13 words), DCAVE2 =
# "$Id: bios.c ..." 0x800123E0 (14 words); the exe's zero block 0x80093378.. is cleared at boot, no code there).
# RULEB (0x80093398) = 1: AI cap 2 (player cap 3 ^ PDMG, PDMG 1); LTAB (0x8009339C) = the plugin's 1 KB table of (L ^ 1) per
# polygon, row 0 = the player's choice, rows 1..3 = AI resident models; 0 = Driver 1's shifts (AI 7, player 6).
RULEB_GP, LTAB_GP = -0x33D8, -0x33D4
DCAVE1, DCAVE2 = 0x80011BB8, 0x800123E0


def c42d_patches(exe_path):
    if os.environ.get("CHI_C42D") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if img[DCAVE1 - base: DCAVE1 - base + 11] != b"$Id: intr.c" or img[DCAVE2 - base: DCAVE2 - base + 11] != b"$Id: bios.c":
        raise RuntimeError("C42D: unexpected bytes at the version-string caves")
    g = C42E_GP
    out = []
    out += rewrite(exe_path, 0x8003EA1C, asm(0x8003EA1C, [
        "sb v0, 0(v1)", "andi v0, v0, 0xff", "lw at, %d(gp)" % RULEB_GP, "bne t7, zero, L1", "addiu at, at, 1",
        "lw at, %d(gp)" % g["PDMG"], "nop", "xori at, at, 3",
        "L1:", "sltu v0, at, v0", "beq v0, zero, 0x8003ea50", "nop", "sb at, 0(v1)"], 0x8003EA50), "C42D: DentCar clamp")
    out += rewrite(exe_path, 0x8003EA88, asm(0x8003EA88, ["move t9, ra", "jal %#x" % DCAVE1, "lbu v0, 0(v1)",
                                                        "move ra, t9"], 0x8003EAA8),   # DentCar keeps ra in a register only
                   "C42D: DentCar shift via DCAVE")
    q45b = os.environ.get("CHI_Q45B_EXE", "0") == "1"
    if q45b:
        c1 = asm(DCAVE1, ["lw at, %d(gp)" % LTAB_GP, "sltu a1, zero, t7", "beq at, zero, D1", "addiu a2, a1, 6",
                          "j %#x" % DCAVE2, "nop", "D1:", "jr ra", "sllv v0, v0, a2"], DCAVE1 + 52)
    else:
        # C177 / C176 (Infrastructure #8 01.11.): a Driver 2 pack as the player in a Driver 1 city gets Driver 2's rule while
        # the AI keeps Driver 1's: AI cars (t7 != 0) take the table only with RULEB != 0 (Driver 2 cities); RULEB 0 + LTAB
        # (plugin, D1 city + D2 pack) = the player's row 0 only, AI shift 7 / cap 1 as Driver 1. LTAB 0 = Driver 1 as before;
        # DCAVE2 reloads LTAB itself (at holds RULEB on the AI path). 13 words = the whole DCAVE1 cave.
        c1 = asm(DCAVE1, ["lw at, %d(gp)" % LTAB_GP, "sltu a1, zero, t7", "beq at, zero, D1", "addiu a2, a1, 6",
                          "lw at, %d(gp)" % RULEB_GP, "beq a1, zero, P", "nop", "beq at, zero, D1", "nop",
                          "P:", "j %#x" % DCAVE2, "nop", "D1:", "jr ra", "sllv v0, v0, a2"], DCAVE1 + 52)
    if q45b:   # Q45 B +64 (23.10.; withdrawn: Polish packs D2's u+128 twins, normal rule)
        # Q45 B (user 23.10.): the special (AI row 5) keeps its damage copies 64 rows below the clean textures (split slot,
        # Polish SPECDMG) -> shift 5 instead of 6 for row 5 (+64 where Driver 2 has +128); rows 0-4 unchanged. Row 5 is all
        # 3 (no shift) unless the level ships .spd.bin rows (plugin spd_write_row5), so nothing changes without them.
        c2 = asm(DCAVE2, ["subu a1, zero, a1", "and a1, a1, s0", "sll a1, a1, 8", "xori a2, a1, 0x500", "sltiu a2, a2, 1",
                          "addu at, at, a1", "addu at, at, a0", "lbu a1, 0(at)", "subu a2, zero, a2", "addiu a2, a2, 6",
                          "or v0, a1, v0", "xor v0, a1, v0", "jr ra", "sllv v0, v0, a2"], DCAVE2 + 56)
    else:
        c2 = asm(DCAVE2, ["lw at, %d(gp)" % LTAB_GP, "subu a1, zero, a1", "and a1, a1, s0", "sll a1, a1, 8",
                          "addu at, at, a1", "addu at, at, a0", "lbu a1, 0(at)", "addiu a2, zero, 6", "or v0, a1, v0",
                          "xor v0, a1, v0", "jr ra", "sllv v0, v0, a2"], DCAVE2 + 56)
    out += [(DCAVE1 + 4 * k, word(DCAVE1 + 4 * k), w, "C42D: DCAVE1 %d" % k) for k, w in enumerate(c1)]
    out += [(DCAVE2 + 4 * k, word(DCAVE2 + 4 * k), w, "C42D: DCAVE2 %d" % k) for k, w in enumerate(c2)]
    return [o for o in out if o[1] != o[2]]


def c42d_seeds():
    return [DCAVE1, DCAVE2]


# --- C42 r3 (b): six resident car models like Driver 2 (Infrastructure 17.10.) --------------------------------------------
# Driver 1 keeps 4 resident car models (0 player, 1 cop, 2-3 civilians; lump slots 5+choice, 0, 1, 2) in 4-entry tables:
# cosmetics 0x8009AF04 (4 x 100 B, then 0x8009B094 / the car array), damage / low model pointers 0x800A1AD0 / 0x800A1AE0
# (4 each: damage[4..5] = low[0..1]), polygon groups 0x800AF5B0 (4 x 0x3C, then the car matrices), low-model UV rows
# 0x800B6DBC (4 x 50 B, then the hubcap data); the car draw masks the model with & 3. Driver 2 (PSX) keeps 5 + the player.
# This group gives 6: 0 player, 1 cop, 2-4 civilians (lump slots 1-3), 5 the special (lump slot 4); the loader already
# loads lump slots 0..4 into entries 1..5 (Driver 1 levels leave slots 3-4 empty, so their models 4-5 stay null and
# nothing changes for them). The tables move to the old model-table area (free since the model table moved; same lui
# 0x800A as the cosmetics: only the low halves change): COS 0x800A0E20 (6 x 100), STRUCTS 0x800A1078 (6 x 0x3C),
# DAMG 0x800A11E0 / LOWM 0x800A11F8 (6 words each), LOWUV 0x800A1210 (6 x 50 + slack; stays zero: Driver 2 low models
# have up to 108 polygons, the draw reads past 50). Code: the group builder FUN_0003BBF8 builds 6 groups in a loop
# (flags as Driver 1: player a2 = 1 / stack 1; palettised a3 = 1 for models 2-3 only: models 4-5 draw their own CLUTs,
# Driver 2 gives model 0 / specials palette 0); FUN_0003BDC8's polygon buffer base and cap come from PCAVE ("Library
# Programs" copyright text 0x800932C8, seeded): PBUF / PCAP (0x800933A0 / A4, plugin) or Driver 1's 0x800AB728 / 666 when
# PBUF is 0; the cap sits in $at (unused by the builder). Low UV init FUN_0003E540: models 1..5, skips null low models,
# clears at most 50 bytes. LoadCosmetics: 6 rows (entry 0 = base + choice, entries 1..5 = base + 5..9; car set 4's 10
# rows at 0x800A16A0..0x800A1A88). Civilian spawn (5 sites, 2 + r % 2): model = SPAWN[r & 15] (16 bytes in the same
# copyright text, 0x800932B8, Driver 1's {2, 3} x 8; the plugin writes Driver 2's list for car set 4). The car draw masks
# with & 7. PS1-native (guest code + fixed RAM); the polygon buffer for 6 Driver 2 models (~900 entries) lives in mod
# memory on the PC (M8: needs 22 KB of PS1 RAM, host-only list).
C42M_COS, C42M_STRUCTS, C42M_DAMG, C42M_LOWM, C42M_LOWUV = 0x800A0E20, 0x800A1078, 0x800A11E0, 0x800A11F8, 0x800A1210
C42B_SPBX_GP, C42B_SPBZ_GP = -0x33C4, -0x33C0     # R33: 0x800933AC / B0, the special's car-car box (plugin)
C42B_SPBO_GP = -0x33BC                            # R34: 0x800933B4, the special's box offset along its z axis (plugin)
C42B_CAVE = 0x80052704                            # R33: BOXCAVE inside the rewritten LoadCosmetics (seeded)
C42M_SPAWN, C42M_PCAVE = 0x800932B8, 0x800932C8
C42M_PBUF_GP, C42M_PCAP_GP = -0x33D0, -0x33CC                     # 0x800933A0 / 0x800933A4 (intr stack bottom, plugin)
C42M_SPAWN_SITES = [(0x80015E5C, "v1", "v0", "v1"), (0x80015E84, "v0", "v1", "v0"), (0x800165AC, "v1", "v0", "v0"),
                    (0x80016988, "v1", "v0", "v0"), (0x800169F0, "v1", "v0", "v0")]      # (pc, r, scratch, model)
_MEMOPS = (0x20, 0x21, 0x23, 0x24, 0x25, 0x28, 0x29, 0x2B, 9)


def _lui_uses(img, base, lo, hi, skip=()):
    """(pc, target) of every instruction that forms an address in [lo, hi) from a preceding lui (same register, followed
    through addu index additions, up to 40 instructions); pcs inside `skip` ranges are left out."""
    n = len(img) // 4
    W = lambda i: struct.unpack_from("<I", img, 4 * i)[0]
    out = []
    for i in range(n):
        w = W(i)
        if w >> 26 != 15:
            continue
        rt, hi16 = (w >> 16) & 31, (w & 0xFFFF) << 16
        for j in range(1, 41):
            if i + j >= n:
                break
            v = W(i + j); op = v >> 26; rs = (v >> 21) & 31
            if rs == rt and op in _MEMOPS:
                a = (hi16 + ((v & 0xFFFF) ^ 0x8000) - 0x8000) & 0xFFFFFFFF
                if lo <= (a | 0x80000000) < hi:
                    pc = base + 4 * (i + j)
                    if not any(s0 <= pc < s1 for s0, s1 in skip):
                        out.append((pc, a | 0x80000000))
            dst = None
            if op == 0 and (v & 63) not in (8, 9, 0x18, 0x19, 0x1A, 0x1B, 0x11, 0x13):
                dst = (v >> 11) & 31
            elif op in (3,):
                dst = 31
            elif op in (9, 10, 11, 12, 13, 14, 15, 0x20, 0x21, 0x23, 0x24, 0x25):
                dst = (v >> 16) & 31
            if dst == rt and not (op == 0 and (v & 63) in (0x20, 0x21) and (rs == rt or (v >> 16) & 31 == rt)):
                break
            if op in (2, 3) or (op == 0 and (v & 63) == 8):   # j / jal / jr: its delay slot still counts
                v2 = W(i + j + 1)
                if (v2 >> 21) & 31 == rt and v2 >> 26 in _MEMOPS:
                    a = (hi16 + ((v2 & 0xFFFF) ^ 0x8000) - 0x8000) & 0xFFFFFFFF
                    pc = base + 4 * (i + j + 1)
                    if lo <= (a | 0x80000000) < hi and not any(s0 <= pc < s1 for s0, s1 in skip):
                        out.append((pc, a | 0x80000000))
                break
    return out


def _relo(img, base, pc, old_target, new_target, note):
    w = struct.unpack_from("<I", img, pc - base)[0]
    imm = ((w & 0xFFFF) ^ 0x8000) - 0x8000
    nimm = imm + (new_target - old_target)
    assert -0x8000 <= nimm < 0x8000, hex(pc)
    return (pc, w, (w & 0xFFFF0000) | (nimm & 0xFFFF), note)


def c42m_patches(exe_path):
    if os.environ.get("CHI_C42M") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if img[C42M_SPAWN - base: C42M_SPAWN - base + 4] not in (b"Libr", b"ibra", b"brar", b"rary") and \
            b"Library Programs" not in img[C42M_SPAWN - base - 4: C42M_SPAWN - base + 20]:
        raise RuntimeError("C42M: unexpected bytes at the copyright text cave")
    out = []
    lcos = (0x80052684, 0x800527A4)                     # LoadCosmetics copy loops: rewritten below
    # 1. cosmetics: 4 x 100 B -> 6 x 100 B (lo halves only; 0x8009B094 stays)
    uses = _lui_uses(img, base, 0x8009AF04, 0x8009B094, skip=[lcos])
    if len(uses) != 32:
        raise RuntimeError("C42M: %d cosmetics sites (expected 32)" % len(uses))
    out += [_relo(img, base, pc, 0x8009AF04, C42M_COS, "C42M: cosmetics -> COS") for pc, a in uses]
    # 2. damage / low model pointers (the builder's and the low-UV init's sites are rewritten below)
    skip = [(0x8003BBF8, 0x8003BDC8), (0x8003E56C, 0x8003E66C)]
    for lo, new, name, cnt in ((0x800A1AD0, C42M_DAMG, "DAMG", 4), (0x800A1AE0, C42M_LOWM, "LOWM", 3)):
        uses = _lui_uses(img, base, lo, lo + 16, skip=skip)
        if len(uses) != cnt:
            raise RuntimeError("C42M: %d %s sites (expected %d)" % (len(uses), name, cnt))
        out += [_relo(img, base, pc, lo, new, "C42M: %s" % name) for pc, a in uses]
    out.append((0x8005281C, word(0x8005281C), asm(0x8005281C, ["slti v0, a2, 6"])[0], "C42M: loader clears 6 entries"))
    # 3. polygon group structs + low UV rows (hi 0x800B -> 0x800A): the two draw sites, the struct compare
    for pc, reg, tgt, new in ((0x8003A574, "v0", 0x800AF5B0, C42M_STRUCTS), (0x8003AF24, "v0", 0x800AF5B0, C42M_STRUCTS),
                              (0x8003AB64, "v1", 0x800B6DBC, C42M_LOWUV)):
        if word(pc) != asm(pc, ["lui %s, 0xb" % reg])[0] or word(pc + 4) & 0xFFFF != tgt & 0xFFFF:
            raise RuntimeError("C42M: unexpected word at %08X" % pc)
        out.append((pc, word(pc), asm(pc, ["lui %s, 0xa" % reg])[0], "C42M: table hi"))
        out.append((pc + 4, word(pc + 4), (word(pc + 4) & 0xFFFF0000) | (new & 0xFFFF), "C42M: table lo"))
    # 4. the car draw: model & 7
    for pc, old, new in ((0x8003A6A8, "andi s5, a1, 3", "andi s5, a1, 7"), (0x8003AF14, "andi v0, s3, 3", "andi v0, s3, 7")):
        if word(pc) != asm(pc, [old])[0]:
            raise RuntimeError("C42M: unexpected word at %08X" % pc)
        out.append((pc, word(pc), asm(pc, [new])[0], "C42M: car draw model mask"))
    # 5. group builder FUN_0003BBF8: 6 groups, palette halves, the SF cop offset (city 1)
    S, D = C42M_STRUCTS & 0xFFFF, C42M_DAMG & 0xFFFF
    sf_loop = [".word %#x" % word(a) for a in range(0x8003BD30, 0x8003BDA8, 4)]
    if word(0x8003BDA8) != 0x1C80FFE1:
        raise RuntimeError("C42M: unexpected SF loop end")
    lines = [
        "addiu sp, sp, -0x28", "sw s0, 0x18(sp)", "sw s1, 0x1c(sp)", "sw s2, 0x24(sp)", "sw ra, 0x20(sp)",
        "lui s0, 0xa", "addiu s0, s0, %#x" % S, "lui s1, 0xa", "addiu s1, s1, 0x1ab0", "move s2, zero",
        "B1:", "move a0, s0", "lw a1, 0(s1)", "sltiu a2, s2, 1", "addiu at, s2, -2", "sltiu a3, at, 3",
        "jal 0x8003bdc8", "sw a2, 0x10(sp)",
        "addiu s2, s2, 1", "addiu s0, s0, 0x3c", "slti v0, s2, 6", "bne v0, zero, B1", "addiu s1, s1, 4",
        "lui s0, 0xa", "addiu s0, s0, %#x" % S, "lw v0, 4(s0)", "lui a0, 0xffff", "lw v1, 8(v0)", "lw v0, 0xc(v0)",
        "and v1, v1, a0", "and t1, v0, a0", "addiu a3, zero, 6",
        "B2:", "lw v0, 0x30(s0)", "lw a0, 0x34(s0)", "blez v0, B4", "move a1, zero", "addiu a0, a0, 0xc",
        "B3:", "sw v1, -4(a0)", "sw t1, 0(a0)", "lw v0, 0x30(s0)", "addiu a1, a1, 1", "slt v0, a1, v0",
        "bne v0, zero, B3", "addiu a0, a0, 0x18",
        "B4:", "addiu a3, a3, -1", "bgtz a3, B2", "addiu s0, s0, 0x3c",
        "lui v1, 9", "lw v1, 0x6834(v1)", "addiu v0, zero, 1", "bne v1, v0, BEND", "lui v0, 0xa",
        "lw t1, %#x(v0)" % (S + 0x3C + 0x38), "lui v0, 0xa", "lw v0, 0x1ab4(v0)", "lui v1, 0xa", "lw v1, %#x(v1)" % (D + 4),
        "lhu a3, 0xc(v0)", "lw t0, 0x10(v1)", "move v0, a3", "blez v0, BEND", "addiu a3, a3, -1",
        "addiu a2, t0, 4", "addiu a1, t1, 4",
        "B5:"] + sf_loop + ["bgtz a0, B5", ".word %#x" % word(0x8003BDAC),
        "BEND:", "lw ra, 0x20(sp)", "lw s2, 0x24(sp)", "lw s1, 0x1c(sp)", "lw s0, 0x18(sp)", "jr ra", "addiu sp, sp, 0x28"]
    out += rewrite(exe_path, 0x8003BBF8, asm(0x8003BBF8, lines, 0x8003BDC8), "C42M: group builder")
    # 6. FUN_0003BDC8: buffer base + cap from PCAVE (ra kept in t9; t9 is set right after)
    for pc, old in ((0x8003BE34, "lui v0, 0xb"), (0x8003BE38, "addiu a3, v0, -0x48d8"), (0x8003BE40, "addiu t9, v0, 0x7030"),
                    (0x8003BE44, "lui v0, 8"), (0x8003BF60, "slti v0, t2, 0x29a"), (0x8003C5E0, "slti v0, t2, 0x29a")):
        if word(pc) != asm(pc, [old])[0]:
            raise RuntimeError("C42M: unexpected word at %08X" % pc)
    for pc, new in ((0x8003BE34, "move t9, ra"), (0x8003BE38, "jal %#x" % C42M_PCAVE), (0x8003BE40, "move ra, t9"),
                    (0x8003BE44, "addiu t9, v0, 0x7030"), (0x8003BF60, "slt v0, t2, at"), (0x8003C5E0, "slt v0, t2, at")):
        out.append((pc, word(pc), asm(pc, [new])[0], "C42M: polygon buffer via PCAVE"))
    cave = asm(C42M_PCAVE, ["lw a3, %d(gp)" % C42M_PBUF_GP, "lw at, %d(gp)" % C42M_PCAP_GP, "bne a3, zero, PX", "nop",
                            "lui a3, 0xb", "addiu a3, a3, -0x48d8", "addiu at, zero, 0x29a", "PX:", "jr ra", "nop"])
    out += [(C42M_PCAVE + 4 * k, word(C42M_PCAVE + 4 * k), w, "C42M: PCAVE %d" % k) for k, w in enumerate(cave)]
    # 7. low UV init FUN_0003E540 (models 1..5, null-safe, <= 50 bytes per row); the per-city pointer block
    #    0x8003E588..0x8003E5E4 stays in place (C51 patches 0x8003E5A8)
    out += rewrite(exe_path, 0x8003E56C, asm(0x8003E56C, [
        "lui s4, 0xa", "addiu s4, s4, %#x" % (C42M_LOWUV & 0xFFFF), "lui s0, 0xa", "addiu s0, s0, %#x" % (C42M_LOWM & 0xFFFF)],
        0x8003E588), "C42M: low UV init setup")
    lines = [
        "addiu s1, zero, 1", "addiu s3, s4, 0x32",
        "L1:", "sll v0, s1, 2", "addu v0, s0, v0", "lw v0, 0(v0)", "nop", "beq v0, zero, NX", "nop",
        "lhu a1, 0xe(v0)", "nop", "sltiu at, a1, 0x33", "bne at, zero, OK", "move v1, zero", "addiu a1, zero, 0x32",
        "OK:", "beq a1, zero, NX", "nop",
        "L2:", "addu v0, s3, v1", "addiu v1, v1, 1", "slt at, v1, a1", "bne at, zero, L2", "sb zero, 0(v0)",
        "NX:", "addiu s1, s1, 1", "slti at, s1, 6", "bne at, zero, L1", "addiu s3, s3, 0x32", "move a0, zero"]
    if word(0x8003E66C) != asm(0x8003E66C, ["jal 0x8003eb0c"])[0] or word(0x8003E5E4) != 0xAF830C64:
        raise RuntimeError("C42M: unexpected low UV init")
    out += rewrite(exe_path, 0x8003E5E8, asm(0x8003E5E8, lines, 0x8003E66C), "C42M: low UV init loop")
    # 8. LoadCosmetics: 6 rows (a0 = the car set's base row)
    if word(0x80052684) != asm(0x80052684, ["lui v0, 0xa"])[0] or word(0x800527A4) != asm(0x800527A4, ["jal 0x8001ba14"])[0]:
        raise RuntimeError("C42M: unexpected LoadCosmetics")
    lines = ["lui v0, 0xa", "addiu a2, v0, %#x" % (C42M_COS & 0xFFFF), "lui v1, 9", "lw v1, 0x683c(v1)", "move t0, zero",
             "L:", "bne t0, zero, AI", "addu t1, a0, v1", "beq zero, zero, ROW", "nop",
             "AI:", "addiu t1, a0, 4", "addu t1, t1, t0",
             "ROW:", "sll v0, t1, 1", "addu v0, v0, t1", "sll v0, v0, 3", "addu v0, v0, t1", "sll v0, v0, 2",
             "lui at, 8", "addiu at, at, 0x53d8", "addu a1, v0, at", "addiu t2, zero, 0x19",
             "C:", "lw v0, 0(a1)", "addiu a1, a1, 4", "addiu t2, t2, -1", "sw v0, 0(a2)", "bgtz t2, C", "addiu a2, a2, 4",
             "addiu t0, t0, 1", "slti at, t0, 6", "bne at, zero, L", "nop",
             # R33 BOXCAVE (C42B): the car-car box of the player (PBX / PBZ) or of the special, model 5 (SPBX / SPBZ:
             # Driver 2's colBox of the loaded special x 1.32, plugin; 0 = Driver 1's box); entered from c42e's box tail
             "j 0x800527a4", "nop",
             # C159: GlobalTimeStep passes PHYSICAL car pointers (active_car_list 0x8009AC48 holds 0x0009B0A4): compare with
             # 0x0009B0A4 (the KSEG0 form never matched, so the player always kept Driver 1's 186 x 520 car-car box)
             "BOX:", "lui t2, 0xa", "addiu t2, t2, -0x4f5c", "bne t5, t2, NPB", "lw t3, %d(gp)" % C42E_GP["PBX"],
             "lw t4, %d(gp)" % C42E_GP["PBZ"], "beq zero, zero, SETB", "nop",
             "NPB:", "lbu v0, 2(t5)", "lw t3, %d(gp)" % C42B_SPBX_GP, "xori v0, v0, 5", "bne v0, zero, OUTB",
             "lw t4, %d(gp)" % C42B_SPBZ_GP,
             # R34: Driver 2 centres the box on the body (initOBox: where - R * cog = the drawn body's origin); our body
             # sits at +SPBO along the car's z axis (cog shift) -> box centre (+0x30 / +0x38) += column 2 (+0x10 / +0x18) x SPBO
             ] + ([   # R34 box offset (CHI_R34_BOXOFF=0: without)
             # C86 (23.10.): load-delay safe (v0 was tested / t2 multiplied one instruction after their loads)
             "lw v0, %d(gp)" % C42B_SPBO_GP, "lw t2, 0x10(a1)", "beq v0, zero, SETB", "lw at, 0x30(a1)",
             "mult t2, v0", "mflo t2", "sra t2, t2, 12", "addu at, at, t2", "sw at, 0x30(a1)",
             "lw t2, 0x18(a1)", "lw at, 0x38(a1)", "mult t2, v0", "mflo t2", "sra t2, t2, 12",
             "addu at, at, t2", "sw at, 0x38(a1)"] if os.environ.get("CHI_R34_BOXOFF", "1") != "0" else []) + [
             "SETB:", "beq t3, zero, OUTB", "nop", "sw t3, 0x40(a1)", "sw t4, 0x44(a1)",
             "OUTB:", "j %#x" % (C150_CAVE if C150_ON else 0x80067db4), "nop"]   # C150: on to CBOX
    out += rewrite(exe_path, 0x80052684, asm(0x80052684, lines, 0x800527A4), "C42M: LoadCosmetics 6 rows")
    # 9. civilian spawn: model = SPAWN[r & 15]
    for pc, r, x, m in C42M_SPAWN_SITES:
        old = asm(pc, ["srl %s, %s, 31" % (x, r), "addu %s, %s, %s" % (x, r, x), "sra %s, %s, 1" % (x, x),
                       "sll %s, %s, 1" % (x, x), "subu %s, %s, %s" % (m, r, x), "addiu %s, %s, 2" % (m, m)])
        if [word(pc + 4 * k) for k in range(6)] != old:
            raise RuntimeError("C42M: unexpected spawn site %08X" % pc)
        new = asm(pc, ["andi %s, %s, 0xf" % (x, r), "lui at, 0x8009", "addu at, at, %s" % x,
                       "lbu %s, %#x(at)" % (m, C42M_SPAWN & 0xFFFF), "nop", "nop"])
        out += [(pc + 4 * k, old[k], new[k], "C42M: civ spawn model from SPAWN") for k in range(6)]
    out += [(C42M_SPAWN + 4 * k, word(C42M_SPAWN + 4 * k), 0x03020302, "C42M: SPAWN (Driver 1: 2, 3 x 8)") for k in range(4)]
    return [o for o in out if o[1] != o[2]]


def c42m_seeds():
    return [C42M_PCAVE, C42B_CAVE]


# --- R32 (user 'd2 cars 3'): cop light position + civilian palettes (Infrastructure 18.10.) --------------------------------
# Cop lights (FUN_00046000): Driver 1 draws its red / blue bar at fixed model-space spots x = +-"p`P@@P`p"[i] (table
# 0x8008A8D8), y -164, z 15 (its own cop's roof); on Driver 2's cop (lump model 0, roof bar top y -116, x +-33..66, z
# 30..63) that floated ~48 above the roof. COPW (0x800933A8, plugin): high half = y delta (0 = Driver 1), low byte = z
# (plugin: 15 = Driver 1); the plugin also writes the x table (Chicago: 50 at every step = Driver 2's fixed pair, D1's
# bytes elsewhere). Block 0x800460D4..0x800460FC rewritten with gp loads (night flag, CITY-free pause word) to make room.
# Civilian palettes: spawn palette = 1 + r % 4 at 4 sites -> PALT[r & 15] (16 bytes at 0x800932EC, copyright text after
# PCAVE; Driver 1 {1,2,3,4} x 4; the plugin writes 1..5 for car set 4 so Driver 2's 4 colour variants + the base paint
# are all used: palette 5 = CLUT table slot 3, as Driver 1's own city-5 special case).
C42L_COPW_GP = -0x33C8                     # 0x800933A8
C42P_PALT = 0x800932EC
C42P_SITES = [0x80015ED8, 0x800165C8, 0x800169A4, 0x80016A0C]


def c42l_patches(exe_path):
    if os.environ.get("CHI_C42L") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    old = ["lui v1, 9", "lw v1, 0x6850(v1)", "addiu v0, zero, -0xa4", "sh v0, 0x1a(sp)", "mflo t0", "beq v1, zero, 0x800460f4",
           "sh t0, 0x18(sp)", "addiu a0, zero, 0x32", "lui v0, 9", "lw v0, 0x687c(v0)", "nop"]
    if [word(0x800460D4 + 4 * k) for k in range(11)] != asm(0x800460D4, old):
        raise RuntimeError("C42L: unexpected cop light block")
    for a in (0x80046104, 0x8004611C):
        if word(a) != asm(a, ["addiu v0, zero, 0xf"])[0]:
            raise RuntimeError("C42L: unexpected z site %08X" % a)
    copw = ("jal %#x" % c170_labels()["COPCV"]) if C157B_ON else ("lw t1, %d(gp)" % C42L_COPW_GP)   # C157b: player COPP
    new = ["lw v1, 0xe0(gp)", copw, "mflo t0", "sra v0, t1, 16", "addiu v0, v0, -0xa4",
           "sh v0, 0x1a(sp)", "beq v1, zero, 0x800460f8", "sh t0, 0x18(sp)", "addiu a0, zero, 0x32", "lw v0, 0x10c(gp)", "nop"]
    out = rewrite(exe_path, 0x800460D4, asm(0x800460D4, new), "C42L: cop light y / z word")
    for a in (0x80046104, 0x8004611C):
        out.append((a, word(a), asm(a, ["andi v0, t1, 0xff"])[0], "C42L: cop light z from COPW"))
    return out


def c42p_patches(exe_path):
    if os.environ.get("CHI_C42P") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if b"Entertainment" not in img[C42P_PALT - base - 8: C42P_PALT - base + 16]:
        raise RuntimeError("C42P: unexpected bytes at the PALT cave %r" % img[C42P_PALT - base: C42P_PALT - base + 8])
    out = []
    for pc in C42P_SITES:
        old = asm(pc, ["bgez v1, %#x" % (pc + 12), "move v0, v1", "addiu v0, v1, 3", "sra v0, v0, 2", "sll v0, v0, 2",
                       "subu v0, v1, v0", "addiu v0, v0, 1"])
        if [word(pc + 4 * k) for k in range(7)] != old:
            raise RuntimeError("C42P: unexpected palette site %08X" % pc)
        new = asm(pc, ["andi v0, v1, 0xf", "lui at, 0x8009", "addu at, at, v0", "lbu v0, %#x(at)" % (C42P_PALT & 0xFFFF),
                       "nop", "nop", "nop"])
        out += [(pc + 4 * k, old[k], new[k], "C42P: civ palette from PALT") for k in range(7)]
    out += [(C42P_PALT + 4 * k, word(C42P_PALT + 4 * k), 0x04030201, "C42P: PALT (Driver 1: 1..4 x 4)") for k in range(4)]
    return [o for o in out if o[1] != o[2]]


# --- R35 (user 'd2 cars 7': the player car is faster than in Driver 2) -------------------------------------------------
# Driver 1's pad handler FUN_0001FF24 (player + car 23) sets the thrust (car + 0xF0) to 7200 (0x1C20) when accelerating,
# -7000-ish when braking; Driver 2 (REDRIVER2 handling.c) FIXEDH(powerRatio * 4915) / FIXEDH(powerRatio * rws). Both
# games' wheel forces (thrust vs vel * 12 per wheel) have the same form, so the top speed scales with the thrust: Driver 1
# runs 1.465 x Driver 2 in world units, matching its cities (D2 x 1.38-1.46), but Chicago is D2 x 1.32 -> the player was
# ~11 % too fast for the city. The handler's last block (0x800204CC..0x8002051C: Miami choice 3 thrust x 19/16) becomes a
# general player scale: thrust = (thrust * THRS + 0x800) >> 12 when THRS (0x800933B8, plugin: Chicago's player choice
# = D2 powerRatio * 4915 * 1.32 / 7200, i.e. 3691 for powerRatio 4096) != 0, else the Miami rule as the same multiply
# (19/16 = 4864/4096, (x * 4864 + 0x800) >> 12 == (x * 19 + 8) >> 4 exactly). Brake thrust scales alike (D2 too).
C35T_THRS_GP = -0x33B8                    # 0x800933B8 (zero block)


def c35t_patches(exe_path):
    if os.environ.get("CHI_R35_THRUST", "1") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    old = asm(0x800204CC, ["bne s5, zero, 0x80020520", "addiu v0, zero, 3", "lui v1, 9", "lw v1, 0x683c(v1)", "nop",
                           "bne v1, v0, 0x80020520", "nop", "lui v0, 9", "lw v0, 0x6834(v0)", "nop",
                           "bne v0, zero, 0x80020520", "nop", "lw v1, 0xf0(s3)", "nop", "sll v0, v1, 2", "addu v0, v0, v1",
                           "sll v0, v0, 2", "subu v0, v0, v1", "addiu v0, v0, 8", "sra v0, v0, 4", "sw v0, 0xf0(s3)"])
    if [word(0x800204CC + 4 * k) for k in range(21)] != old:
        raise RuntimeError("C35T: unexpected thrust block at 0x800204CC")
    new = asm(0x800204CC, ["bne s5, zero, 0x80020520", "lw v1, %d(gp)" % C35T_THRS_GP, "lw v0, 0xf0(s3)",
                           "beq v1, zero, MIA", "nop",
                           "MUL:", "mult v0, v1", "mflo v0", "addiu v0, v0, 0x800", "sra v0, v0, 12",
                           "j 0x80020520", "sw v0, 0xf0(s3)",
                           "MIA:", "lui v1, 9", "lw at, 0x683c(v1)", "lw v1, 0x6834(v1)", "xori at, at, 3",
                           "or at, at, v1", "bne at, zero, 0x80020520", "addiu v1, zero, 4864", "j MUL", "nop"],
               0x80020520)
    return [(0x800204CC + 4 * k, old[k], new[k], "C35T: player thrust scale %d" % k) for k in range(21) if old[k] != new[k]]


# --- C76 (user: diagonal 'cut' lines in Chicago's sky) ---------------------------------------------------------------------
# The dome loop FUN_0004F7C8 draws each quad of a quadrant model through FUN_0004F34C(piece): UVs 0x800BDE40[piece * 8],
# CLUT 0x800BDD20[piece]. Chicago's domes (convert.sky_subdivide) have 48 sub-quads that carry 0x80 | parent piece in
# byte 1 and their own UVs in bytes 8..15. FUN_0004F34C writes the four screen points twice (0x8004F500..F5F8 and again
# 0x8004F604..F6E0, identical values); the redundant second copy is replaced in place by: a polygon with byte 1 bit 7
# takes its UVs from the polygon and the CLUT of piece byte1 & 0x7F (whatever the loop's map index), else the table as
# before. No cave; Driver 1's domes (byte 1 = their page index < 128) draw byte-identically.


def sky_dome_patches(exe_path):
    if os.environ.get("CHI_C76D", "1") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    # the duplicate: the second point block equals the first one word for word (except the 0x22 store through a0/v0)
    first = [word(0x8004F500 + 4 * k) for k in range(53)]
    second = [word(0x8004F604 + 4 * k) for k in range(53)]
    tail = asm(0x8004F6DC, ["sll v1, t0, 3", "sh v0, 0x22(a3)", "lui v0, 0xc", "addiu v0, v0, -0x21c0", "addu v1, v1, v0"])
    if first[:49] != second[:49] or [word(0x8004F6DC + 4 * k) for k in range(5)] != tail:
        raise RuntimeError("C76D: unexpected FUN_0004F34C")
    lines = ["lbu v0, 1(a1)", "sll v1, t0, 3", "andi at, v0, 0x80", "beq at, zero, TAB", "nop",
             "andi t0, v0, 0x7f", "beq zero, zero, DONE", "addiu v1, a1, 8",
             "TAB:", "lui at, 0xc", "addiu at, at, -0x21c0", "addu v1, v1, at", "DONE:"]
    return rewrite(exe_path, 0x8004F604, asm(0x8004F604, lines, 0x8004F6F0), "C76D: sky piece UV source")


def c67_patches(exe_path):
    if os.environ.get("CHI_C67") == "0":
        return []
    if os.environ.get("CHI_NEAR_SUB") == "1":
        raise RuntimeError("C67 and the NEAR_SUB experiment share the cave 0x80011924: set CHI_C67=0 for NEAR_SUB")
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if img[NEAR_SUB_CAVE - base: NEAR_SUB_CAVE - base + 13] != b"SetGraphDebug":
        raise RuntimeError("C67 cave: unexpected bytes at %08X" % NEAR_SUB_CAVE)
    lines = _c67_code()
    c70 = os.environ.get("CHI_C70_DROP", "1") != "0"      # PCAVE piece drop (#149: own cave C70_CAVE; default ON, =0 off)
    words = asm(NEAR_SUB_CAVE, lines)
    # the cave may run into the GPU-timeout text (0x80011A98, printed only on a GPU timeout) and 'LoadImage2' (no
    # reference); 0x80011AD8 on are sprintf's digit tables
    if NEAR_SUB_CAVE + 4 * len(words) > 0x80011A98 and img[0x80011A98 - base: 0x80011A98 - base + 11] != b"GPU timeout":
        raise RuntimeError("C67: unexpected bytes at 80011A98")
    assert NEAR_SUB_CAVE + 4 * len(words) <= 0x80011AC8, len(words)   # C144's cave from 0x80011AC8
    lq = NEAR_SUB_CAVE & 0x1FFFFFFF                   # the table holds KUSEG addresses
    out = [(0x8002D564, 0x3C020003, asm(0x8002D564, ["lui v0, 0x%x" % (lq >> 16)])[0], "C67: light quad handler entry -> LQ"),
           (0x8002D568, 0x24420718, asm(0x8002D568, ["addiu v0, v0, 0x%x" % (lq & 0xFFFF)])[0], "C67: (low half)")]
    for pc, old, _new, _n in out:
        if word(pc) != old:
            raise RuntimeError("unexpected word at %08X" % pc)
    if c70:
        if word(C70_CAVE) != 0x27BDFFE0 or word(C70_CAVE_END - 8) != 0x03E00008:
            raise RuntimeError("C70: unexpected words in the cave %08X" % C70_CAVE)
        cw = asm(C70_CAVE, _c70_code())
        assert C70_CAVE + 4 * len(cw) <= C70_CAVE_END, len(cw)
        pc_ = C70_CAVE
        out += [(C70_CAVE + 4 * k, word(C70_CAVE + 4 * k), w, "C70 PCAVE %d" % k) for k, w in enumerate(cw)]
        inl = [(0x80030CC0, 0x001188C3, "move s4, ra"), (0x80030CC4, 0x24010020, "jal 0x%08x" % pc_),
               (0x80030CC8, 0x02210822, "nop"), (0x80030CCC, 0x0420007B, "bne at, zero, 0x80030ebc"),
               (0x80030CD0, 0x00000000, "move ra, s4")]
        for a, old, ins in inl:
            if word(a) != old:
                raise RuntimeError("C70: unexpected word at %08X" % a)
            out.append((a, old, asm(a, [ins])[0], "C70: piece drop via PCAVE (%s)" % ins))
    out += [(NEAR_SUB_CAVE + 4 * k, word(NEAR_SUB_CAVE + 4 * k), w, "C67 cave %d" % k) for k, w in enumerate(words)]
    return out


def _c67_labels(lines):
    labels, pc = {}, NEAR_SUB_CAVE
    for ln in lines:
        if ln.endswith(":"):
            labels[ln[:-1]] = pc
        else:
            pc += 4
    return labels


def c67_seeds():
    out = [NEAR_SUB_CAVE]
    if os.environ.get("CHI_C70_DROP", "1") != "0":
        out.append(C70_CAVE)
    return out


def near_sub_seeds():
    """Cave entries the recompiler must compile natively (seeds/ghidra_funcs.txt, KSEG0 form)."""
    img, base = load_exe(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "disc", "SLUS_008.42.orig"))
    _w, lab = _near_sub_code(img, base)
    return [lab["WQ"], lab["TCAVE"]]


# --- S1 / S2: CLUTs out of VRAM slot 15 + a short permanent page in it (Infrastructure 20.10.) -------------------------
# Driver 1 keeps its CLUTs in the column x 960..1023, y 256..511 (page slot 15): the level-load allocator 0x80097550
# (perm / car / map / sky CLUTs, 4 per row from (960, 256)), then one 64 x 8 block per area slot (table 0x800BE1BC).
# Rows 427..502 hold D1's fixed HUD sprite block, row 426 the loading CLUT, (1008, 511) a fixed night CLUT, (320, 511)
# a fixed CLUT of 0x800508B0. Free in play AND during the level load (the loading screen draws 320 x 480 interlaced at
# x 0..319, y 0..479; in play the framebuffers are 512 x 240 at y 0 / 256): y 496..511 x 0..511, y 240..255 x 320..511,
# (rows 503..511 of the column are NOT free: the HUD block upload is 960, 459, 64 x 53). CLUT_STRIP v3 (20.10.):
#   allocator: region A = y 240..255 x 320..511 (12 per row): first CLUT + map at (320, 240) + the 64 x 3 reservation
#   (rows 240..242 = the sky CLUTs' own cursor 0x800974E0, as before rows 256..258), then region B = y 496..
#   x 0..511 (32 per row); one advance routine ADV
#   (cave) replaces the helper 0x800516AC and its two inline copies;
#   area slots: ONE 512-wide row each, slot s -> (0, 496 + s) (area loader 0x80033870: rect 512 x 1, CLUT words x += 64
#   per 4 instead of y += 1), so region B holds the permanent CLUTs only below row 496 + first area slot
#   Capacity: A 192 (rows 240..242 = the sky CLUT cursor 0x800974E0, up to 36) + B 32 x first area slot (Chicago
#   first 6: 384 positions; var_d2cars16 ends at (352, 501) = 374 used: 10 left).
# That frees x 960..1023, y 256..425 = a 256 x 170-texel page.
# SLOT15: a permanent page whose TEXTUREINFO flags have bit 0x80 ("short", converter CHI_POLISH_S1_SLOT15) is loaded into
# slot index 15 (outside the 0..14 range the area loops use) at (960, 256) with only 170 rows uploaded; the running page
# rect / slot counter / overflow flag are left as they were. Driver 1 levels have no 0x80 page: only the CLUT move applies.
S1_CAVE = 0x800106D0             # sound debug strings 'Error: Can't allocate SFX buffer' .. 'Bank: %d, Sample...' (no reference)
S1_CAVE_END = 0x80010898      # + 'Error: Can't allocate reverb', 'Channel status:', '-----' (no reference)


C82_SPTW_GP = -0x33B4                     # 0x800933BC (zero block): the special's yaw-kick factor (plugin; 0 = Driver 1's 0x37)
# C666 r2 (Infrastructure #224 25.11., Strategy go): Driver 2's bus inertia in the car-car response for EVERY model. CHI_C666_TW_EXE=1
# (default OFF = the C82 TW words above, byte for byte): TW's same 12 words read C165's per-model table TWST (0x800937B0, int16
# twistY - 110 per model byte, plugin-written: the player's pack / the special / with CHI_C666_TW the ALL BUSES bus for models
# 1..4; zero = Driver 1): t1 = 0x37 + TWST[m].dy / 2 = 0x37 x Driver 2 twistRateY / 224 (C165: y = 110 x tY / 224, so 55 + (y - 110)
# / 2 = y / 2) = C82's SPTW rule for the special, now also for models 1..4; the player (model 0) keeps 0x37 (branch to TWX, whose
# delay slot adds t0 = 0). All TWST zero (Driver 1 maps / cheats off) -> 0x37 for every car = Driver 1 exactly. No new cave (the
# TW words in the S1 cave, refscan-proven by C82). PS1-native.
C666_TW_EXE = os.environ.get("CHI_C666_TW_EXE", "1") == "1"   # #228 window 26.11.: default ON (=0 off)
C165_TWST_GP_ = 0x800937B0 - 0x80096770


def _c666_tw():
    return ["lbu t0, 2(t0)", "lw v1, 0x98(sp)", "andi t0, t0, 7", "beq t0, zero, TWX", "addiu t1, zero, 0x37",
            "sll t0, t0, 2", "addu t0, t0, gp", "lh t0, %d(t0)" % C165_TWST_GP_, "nop", "sra t0, t0, 1",
            "TWX:", "jr ra", "addu t1, t1, t0"]


def _s1_cave_code():
    return ["SC:",
            "lw t0, 0xdf4(gp)", "sll t1, a2, 3", "addu t0, t0, t1", "lbu t0, 0(t0)",           # TEXPAGE_POS[page].flags
            "addiu sp, sp, -32", "sw ra, 24(sp)", "andi t0, t0, 0x80", "beq t0, zero, NORM",
            "lw t2, 0xe0c(gp)",                                                                   # (delay) overflow flag
            "nop", "sw t2, 28(sp)",                                                               # (load delay: nops)
            "lui t3, 0x100", "ori t3, t3, 0x3c0", "sw t3, 16(sp)",                               # rect x 960, y 256
            "lui t4, 0xaa", "ori t4, t4, 0x40", "sw t4, 20(sp)",                                 # w 64, h 170
            "addiu a0, sp, 16",
            "lui t5, 0xc", "addu t6, t5, a2", "addiu t7, zero, 15",
            "sb t7, -0x1d88(t6)",                                                                 # page -> slot 15
            "sb a2, -0x1af9(t5)",                                                                 # slot 15 -> page
            "sw t3, -0x18bc(t5)",                                                                 # slot 15 rect (960, 256)
            "lw t0, 0xdf0(gp)", "nop", "addiu t0, t0, -1",                                        # the caller adds 1 back
            "jal 0x800516e4", "sw t0, 0xdf0(gp)",
            "lw t2, 28(sp)", "nop", "sw t2, 0xe0c(gp)",
            "lw ra, 24(sp)", "nop", "jr ra", "addiu sp, sp, 32",
            "NORM:",
            "jal 0x800516e4", "nop",
            "lw ra, 24(sp)", "nop", "jr ra", "addiu sp, sp, 32",
            # ADV(a0 = &allocator {x, y}): the CLUT allocator's advance (v0, v1, at only, like the original helper)
            "ADV:",
            "lhu v0, 0(a0)", "lhu v1, 2(a0)", "addiu v0, v0, 16",
            "addiu at, zero, 0x200", "bne v0, at, STX", "slti at, v1, 255",
            "beq at, zero, B1", "nop",
            "addiu v0, zero, 320", "beq zero, zero, STY", "addiu v1, v1, 1",                      # region A next row
            "B1:", "slti at, v1, 256", "beq at, zero, B2", "move v0, zero",
            "beq zero, zero, STY", "addiu v1, zero, 496",                                          # A full -> region B
            "B2:", "addiu v1, v1, 1",                                                              # region B next row
            "STY:", "sh v1, 2(a0)",
            "STX:", "jr ra", "sh v0, 0(a0)",
            # S4C (InitCellData 0x800397CC, S4a): a1 = heap cursor for the cell objects, v1 = their bytes, v0 = cell
            # data bytes (kept); returns at = 0x90000 and a1 past the objects when they go on the heap
            "S4C:",
            "lw t0, 0x1120(gp)", "addu t1, a1, v1", "addu t2, t1, v0",
            "lui t3, 0x1f", "ori t3, t3, 0x5000", "sll t2, t2, 3", "srl t2, t2, 3",   # limit 0x1F5000: the replay tape
            # buffers start at 0x801FABBC (FUN_80058814) and the level allocates ~12-24 KB more after the cell data (C79)
            "beq t0, zero, S4MOD", "sltu t3, t2, t3",
            "beq t3, zero, S4MOD", "lui at, 9",
            "sw a1, 0x7108(at)", "jr ra", "move a1, t1",                                          # heap (Driver 1)
            "S4MOD:", "lui t3, 0x9f00", "ori t3, t3, 0x2000", "lui at, 9",
            "jr ra", "sw t3, 0x7108(at)",                                                          # mod buffer
            # ZT (level start 0x800228F0, S4a): clear the model table (main RAM, was frontend heap) before the level
            "ZT:",
            "addiu sp, sp, -8", "sw ra, 0(sp)",
            "lui t0, 0x%x" % ((NEW_BASE + 0x8000) >> 16), "addiu t0, t0, %d" % (NEW_BASE - (((NEW_BASE + 0x8000) >> 16) << 16)),
            "addiu t1, t0, 0x2000",
            "ZL:", "sw zero, 0(t0)", "addiu t0, t0, 4", "bne t0, t1, ZL", "nop",
            "jal 0x800505e0", "nop",
            "lw ra, 0(sp)", "nop", "jr ra", "addiu sp, sp, 8",
            # TW (C82, car-car response in GlobalTimeStep 0x8001CC44 / 0x8001CE9C): t1 = the yaw-kick factor of the car in t0
            # (Driver 1: 0x37 for every car; Driver 2: twistRateY / 2 per model) -> SPTW (plugin) for the special (model 5),
            # else 0x37; also does the call site's "lw v1, 0x98(sp)"
            "TW:"] + (_c666_tw() if C666_TW_EXE else [
            "lbu t0, 2(t0)", "lw v1, 0x98(sp)", "xori t0, t0, 5", "bne t0, zero, TWX", "addiu t1, zero, 0x37",
            "lw t0, %d(gp)" % C82_SPTW_GP, "nop", "beq t0, zero, TWX", "nop", "move t1, t0",
            "TWX:", "jr ra", "nop"]) + [
            # NOSES (C87, scenery hits in 0x8003FF0C: jal from 0x800407E8, its 'mflo t2' in the delay slot): the moved
            # 'sra v1, v0, 12', the car (s2) into t9, then C87's shared CORE (ready_cb cave)
            "NOSES:", "sra v1, v0, 12", "j %#x" % (C87_CAVE + 8), "move t9, s2",
            # C91 FEATHER (from the c88 car-car block): finish the id swap, then the tail in the pack-B string
            "FTHR1:", "xor t9, t9, v1", "j %#x" % (0x80010464 + 0x20), "sltu v0, zero, t8"]


def _s1_labels():
    labels, pc = {}, S1_CAVE
    for ln in _s1_cave_code():
        if ln.endswith(":"):
            labels[ln[:-1]] = pc
        else:
            pc += 4
    return labels


def s1_seeds():
    lab = _s1_labels()
    out = []
    if os.environ.get("CHI_S1_SLOT15", "1") != "0":
        out.append(lab["SC"])
    if os.environ.get("CHI_CLUT_STRIP", "1") != "0":
        out.append(lab["ADV"])
    out += [lab["S4C"], lab["ZT"]]
    if os.environ.get("CHI_C82", "1") != "0":
        out.append(lab["TW"])
    return out


def s1_clut_patches(exe_path):
    if os.environ.get("CHI_CLUT_STRIP", "1") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    adv = _s1_labels()["ADV"]
    edits = [  # (address, original instruction, new instruction)
        (0x80051B98, "addiu t1, zero, 0x3c0", "addiu t1, zero, 0x140"),            # allocator x start 320 (+ map x)
        (0x80051BA8, "addiu v0, zero, 0x3d0", "addiu v0, zero, 0x150"),            # x after the first CLUT
        (0x80051BB0, "lui at, 9", "addiu v1, zero, 0xf0"),                          # allocator y start 240
        (0x80051BB4, "sh a0, 0x7552(at)", "sh v1, 0xde2(gp)"),
        (0x80051C34, "sh a0, 0x75a2(at)", "sh v1, 0x75a2(at)"),                     # map CLUT rect y = 240
        # inline advance after the reservation -> ADV
        (0x80051C84, "addiu v0, v0, 0x10", "lui a0, 9"),
        (0x80051C88, "addiu v1, zero, 0x400", "jal 0x%08x" % adv),
        (0x80051C8C, "sh v0, 0xde0(gp)", "addiu a0, a0, 0x7550"),
        (0x80051C90, "sll v0, v0, 0x10", "nop"), (0x80051C94, "sra v0, v0, 0x10", "nop"),
        (0x80051C98, "bne v0, v1, 0x80051cb8", "nop"), (0x80051CA0, "lui v0, 9", "nop"),
        (0x80051CA4, "lhu v0, 0x7552(v0)", "nop"), (0x80051CA8, "sh t1, 0xde0(gp)", "nop"),
        (0x80051CAC, "addiu v0, v0, 1", "nop"), (0x80051CB0, "lui at, 9", "nop"), (0x80051CB4, "sh v0, 0x7552(at)", "nop"),
        # inline advance in the page palette loop (0x800516E4) -> ADV
        (0x80051758, "lhu v0, 0(s0)", "jal 0x%08x" % adv), (0x8005175C, "addiu v1, zero, 0x400", "move a0, s0"),
        (0x80051760, "addiu v0, v0, 0x10", "nop"), (0x80051764, "sh v0, 0(s0)", "nop"),
        (0x80051768, "sll v0, v0, 0x10", "nop"), (0x8005176C, "sra v0, v0, 0x10", "nop"),
        (0x80051770, "bne v0, v1, 0x80051788", "nop"), (0x80051774, "addiu v0, zero, 0x3c0", "nop"),
        (0x80051778, "lhu v1, 2(s0)", "nop"), (0x8005177C, "sh v0, 0(s0)", "nop"),
        (0x80051780, "addiu v1, v1, 1", "nop"), (0x80051784, "sh v1, 2(s0)", "nop"),
        # the helper's callers -> ADV
        (0x8004F03C, "jal 0x800516ac", "jal 0x%08x" % adv), (0x8005670C, "jal 0x800516ac", "jal 0x%08x" % adv),
        # no row align before the area slots
        (0x80052030, "beq v0, v1, 0x80052050", "beq zero, zero, 0x80052050"),
        # area slot CLUT row: (0, 496 + s); the allocator no longer moves per slot
        (0x800520A0, "lhu v0, 0xde0(gp)", "addiu v0, s2, 0x1f0"),
        (0x800520A4, "nop", "sh zero, 0(a0)"),
        (0x800520A8, "sh v0, 0(a0)", "nop"),
        (0x800520AC, "lui v0, 9", "nop"), (0x800520B0, "lhu v0, 0x7552(v0)", "nop"),
        (0x80052150, "addiu v0, v0, 8", "nop"),
        # area page loader: CLUTs as one row (512 x 1), words x += 64 per 4 palettes instead of y += 1
        (0x8003393C, "bgez s0, 0x80033948", "addiu s3, v0, 0x7030"),
        (0x80033940, "addiu s3, v0, 0x7030", "addiu v0, zero, 1"),
        (0x80033944, "addiu a0, s0, 3", "sh v0, 0x16(sp)"),
        (0x80033948, "sra v0, a0, 2", "addiu v0, zero, 0x200"),
        (0x8003394C, "addiu v0, v0, 1", "sh v0, 0x14(sp)"),
        (0x80033950, "sh v0, 0x16(sp)", "nop"),
        (0x800339E0, "lhu v0, 0x12(sp)", "lhu v0, 0x10(sp)"),
        (0x800339E8, "addiu v0, v0, 1", "addiu v0, v0, 0x40"),
        (0x800339EC, "sh v0, 0x12(sp)", "sh v0, 0x10(sp)"),
    ]
    out = []
    for pc, old_s, new_s in edits:
        old, new = asm(pc, [old_s])[0], asm(pc, [new_s])[0]
        if word(pc) != old:
            raise RuntimeError("CLUT strip: unexpected word at %08X (%08X, expected %s)" % (pc, word(pc), old_s))
        out.append((pc, old, new, "S1 CLUT strip: %s -> %s" % (old_s, new_s)))
    return out


def s1_slot15_patches(exe_path):
    if os.environ.get("CHI_S1_SLOT15", "1") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if img[S1_CAVE - base: S1_CAVE - base + 33] != b"Error: Can't allocate SFX buffer\n" \
            or img[0x80010828 - base: 0x80010828 - base + 5] != b"Bank:":
        raise RuntimeError("S1 slot 15: unexpected bytes in the cave at %08X" % S1_CAVE)
    out = []
    for pc, old_s, new_s in [(0x800517B4, "lhu v0, 4(s4)", "lhu s0, 6(s4)"),                # upload height = rect h
                             (0x800517B8, "addiu s0, zero, 0x100", "lhu v0, 4(s4)"),        # (load delays respected)
                             (0x80051DF0, "jal 0x800516e4", "jal 0x%08x" % S1_CAVE)]:       # permanent pages via SC
        old, new = asm(pc, [old_s])[0], asm(pc, [new_s])[0]
        if word(pc) != old:
            raise RuntimeError("S1 slot 15: unexpected word at %08X" % pc)
        out.append((pc, old, new, "S1 slot 15: %s -> %s" % (old_s, new_s)))
    return out


def s1_cave_patches(exe_path):
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if img[S1_CAVE - base: S1_CAVE - base + 33] != b"Error: Can't allocate SFX buffer\n" \
            or img[0x80010828 - base: 0x80010828 - base + 5] != b"Bank:":
        raise RuntimeError("S1 cave: unexpected bytes at %08X" % S1_CAVE)
    words = asm(S1_CAVE, _s1_cave_code())
    assert S1_CAVE + 4 * len(words) <= S1_CAVE_END, len(words)
    return [(S1_CAVE + 4 * k, word(S1_CAVE + 4 * k), w, "S1 cave %d" % k) for k, w in enumerate(words)]


# --- S4a (20.10.): the model table in main RAM: Driver 1's level heap starts 8 KB higher (0x80115600 -> 0x80117600,
# set at the level start 0x800228DC); the table (2048 entries) fills the gap; ZT clears it at the level start (the
# frontend used that RAM) before the level registers its models.
def s4_patches(exe_path):
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    assert NEW_BASE == 0x80115600
    out = []
    for pc, old_s, new_s in [(0x800228DC, "ori v1, v1, 0x5600", "ori v1, v1, 0x7600"),
                             (0x800228F0, "jal 0x800505e0", "jal 0x%08x" % _s1_labels()["ZT"])]:
        old, new = asm(pc, [old_s])[0], asm(pc, [new_s])[0]
        if word(pc) != old:
            raise RuntimeError("S4: unexpected word at %08X" % pc)
        out.append((pc, old, new, "S4a: %s -> %s" % (old_s, new_s)))
    return out


# --- C82 (23.10., user "optimisation 2": ramming the bus front throws / spins the car): Driver 1's car-car response
# (GlobalTimeStep) gives every car the same yaw kick (impulse x lever x 0x37); Driver 2 scales it per model (twistRateY / 2:
# cars 112, bus / fire engine 25, special 9 60), so a bus hit near its long nose spun the bus and its front swept the
# player away. TW (S1 cave) loads the special's factor (SPTW, plugin: 0x37 x D2 twistRateY / 224) for model 5.
# Plus the pair pre-check |d| < 1201 on the car ORIGINS (0x8001C4B4..EC): a bus box reaches 1024 behind its origin, so
# a pair was tested only after the boxes overlapped by up to ~330 -> window 2000 (Driver 1 boxes never touch beyond 1104:
# the exact box test decides, no change for Driver 1 cities).
def c82_patches(exe_path):
    if os.environ.get("CHI_C82", "1") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    tw = _s1_labels()["TW"]
    out = []
    for pc, old_s, new_s in [(0x8001C4B4, "addiu v0, v0, 0x4b0", "addiu v0, v0, 0x7d0"),
                             (0x8001C4B8, "sltiu v0, v0, 0x961", "sltiu v0, v0, 0xfa1"),
                             (0x8001C4D0, "slti v0, v1, 0x4b1", "slti v0, v1, 0x7d1"),
                             (0x8001C4D8, "slti v0, v1, -0x4b0", "slti v0, v1, -0x7d0"),
                             (0x8001C4E0, "slti v0, a0, 0x4b1", "slti v0, a0, 0x7d1"),
                             (0x8001C4E8, "slti v0, a0, -0x4b0", "slti v0, a0, -0x7d0"),
                             (0x8001CC44, "lw v1, 0x98(sp)", "jal 0x%08x" % tw), (0x8001CC48, "nop", "move t0, s7"),
                             (0x8001CE9C, "lw v1, 0x98(sp)", "jal 0x%08x" % tw), (0x8001CEA0, "nop", "move t0, s3")]:
        old, new = asm(pc, [old_s])[0], asm(pc, [new_s])[0]
        if word(pc) != old:
            raise RuntimeError("C82: unexpected word %08X at %08X" % (word(pc), pc))
        out.append((pc, old, new, "C82: %s -> %s" % (old_s, new_s)))
    return out


# --- C87 (48, 23.10.): Driver 2's damage zones for the special. DamageCar3D (D1 0x8003FC98 = D2 bcollide.c) picks the zone
# from nose / door of the lever with lbody = 0x104 for every car; Driver 2 uses colBox.vz / 2 per model and the drawn body's
# centre. A bus (half length 870, box centre 154 behind the origin) put side hits into the corner zones. NOSE (cave in the
# unreferenced 'ready_cb_*' strings 0x800104E0..0x8001052B, xrefs / immediates / pointer words checked) maps the nose of a
# model-5 car to Driver 1's scale: nose' = (nose - SPBO) x SPLB >> 12, SPLB = 260 x 4096 / (SPBZ / 2) (plugin, 0x800933C0;
# 0 = Driver 1). Entered by jal from 0x8003FD70 (the replaced 'addu v0, t1, a0' runs in the delay slot); NOSE does the
# moved 'mflo t0'. PS1-native.
C87_CAVE, C87_END = 0x800104E0, 0x8001052C
C87_SPLB_GP = -0x33B0                         # 0x800933C0 (zero block)


def c87_patches(exe_path):
    if os.environ.get("CHI_C87", "1") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if img[C87_CAVE - base: C87_CAVE - base + 17] != b"ready_cb_textures" or img[C87_END - base: C87_END - base + 6] != b"Ulp!!!":
        raise RuntimeError("C87: unexpected bytes in the cave")
    cave = asm(C87_CAVE, ["mflo t0", "move t9, t2",                       # NOSE (car-car); CORE at +8 (t9 = the car)
                          "lbu t3, 2(t9)", "lw t4, %d(gp)" % C87_SPLB_GP, "xori t3, t3, 5", "bne t3, zero, NX",
                          "lw t3, %d(gp)" % C42B_SPBO_GP, "beq t4, zero, NX", "nop", "subu v1, v1, t3", "mult v1, t4",
                          "mflo v1", "sra v1, v1, 12", "NX:", "jr ra", "nop"], C87_END)
    out = [(C87_CAVE + 4 * k, word(C87_CAVE + 4 * k), w, "C87: NOSE %d" % k) for k, w in enumerate(cave)]
    for pc, old_s, new_s in [(0x8003FD70, "addu v0, t1, a0", "jal %#x" % C87_CAVE), (0x8003FD74, "mflo t0", "addu v0, t1, a0"),
                             (0x800407E8, "sra v1, v0, 12", "jal %#x" % _s1_labels()["NOSES"])]:   # scenery hits
        o, n = asm(pc, [old_s])[0], asm(pc, [new_s])[0]
        if word(pc) != o:
            raise RuntimeError("C87: unexpected word %08X at %08X" % (word(pc), pc))
        out.append((pc, o, n, "C87: %s -> %s" % (old_s, new_s)))
    return out


# --- C88 / C89 (user 24.10., Polish design_c88_cheats.md): new cheats + cheats in Survival ------------------------------
# Words (zero block, menu / plugin): INFM 0x800933C4 infinite mass, NGHT 0x800933C8 nightmare, SPD2 0x800933CC super
# speed (plugin: THRS x 2), 0x800933D0 = dummy target of C89's redirected resets; LOW GRAVITY = Driver 1's hidden word
# 0x8009D8E8. Every cheat off = Driver 1 unchanged.
C88_INFM_GP, C88_NGHT_GP, C88_SPD2_GP, C89_DUMMY_GP = -0x33AC, -0x33A8, -0x33A4, -0x33A0


def c88_patches(exe_path):
    if os.environ.get("CHI_C88", "1") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    out = []
    # LOW GRAVITY: StepOneCar 0x8001D7C4 uses -0xAAA (1/4 g) when 0x8009D8E8 != 0 -> -0x1555 (1/2 g, the cheat's value)
    o, n = asm(0x8001D7D4, ["addiu v0, zero, -0xaaa"])[0], asm(0x8001D7D4, ["addiu v0, zero, -0x1555"])[0]
    if word(0x8001D7D4) != o:
        raise RuntimeError("C88: unexpected gravity word")
    out.append((0x8001D7D4, o, n, "C88: low gravity 1/2 g"))
    # C89: Survival (type 0x13) / type 0x15 cleared Invincibility / Immunity at game start: the 3 stores go to a dummy word
    for pc, off in ((0x80024838, 0xb0), (0x8002483C, 0xac), (0x80024848, 0xb0)):
        o, n = asm(pc, ["sw zero, %d(gp)" % off])[0], asm(pc, ["sw zero, %d(gp)" % C89_DUMMY_GP])[0]
        if word(pc) != o:
            raise RuntimeError("C89: unexpected store at %08X" % pc)
        out.append((pc, o, n, "C89: cheat reset -> dummy (cheats stay on in Survival)"))
    # INFINITE MASS (needs C82's TW, which sets t1 itself): GlobalTimeStep's mission-rule block 0x8001C9FC..0x8001CA4C is
    # rewritten without nops / branches into flags: a2 / t2 (move car s7 / s3) &= mission rule (types 3 / 6: id < 0x17)
    # and, with INFM != 0, &= (car id != 0): the player is never moved by a car-car hit; the other car takes the impulse.
    if os.environ.get("CHI_C82", "1") != "0":
        old = [word(0x8001C9FC + 4 * k) for k in range(21)]
        if old[0] != asm(0x8001C9FC, ["lui v1, 9"])[0] or old[20] != asm(0x8001CA4C, ["move a2, zero"])[0]:
            raise RuntimeError("C88: unexpected mission-rule block")
        # C91: INFM word bit 0x20 = INFINITE MASS (the player is never moved), bit 0x100 = FEATHER (the OTHER car is never
        # moved when it meets the player: the ids are swapped before the same rule). Mission types 3 / 6 keep Driver 1's
        # mission rule only. Tail: S1 cave FTHR1 (3 words) + pack-B string tail (4 words).
        new = asm(0x8001C9FC, ["lbu v1, 0x128(gp)", "lw at, %d(gp)" % C88_INFM_GP, "sw v0, 0x58(sp)", "lbu t8, 0(s3)",
                               "lbu t9, 0(s7)", "addiu v0, v1, -3", "beq v0, zero, MR", "xori v1, v1, 6",
                               "bne v1, zero, INF", "srl v0, at, 8",
                               "MR:", "sltiu v0, t8, 0x17", "and t2, t2, v0", "sltiu v1, t9, 0x17",
                               "beq zero, zero, 0x8001ca50", "and a2, a2, v1",
                               "INF:", "beq at, zero, 0x8001ca50", "subu v0, zero, v0", "xor v1, t8, t9", "and v1, v1, v0",
                               "j %#x" % _s1_labels()["FTHR1"], "xor t8, t8, v1"], 0x8001CA50)
        assert len(new) == 21, len(new)
        out += [(0x8001C9FC + 4 * k, old[k], new[k], "C88: infinite mass / mission rule %d" % k) for k in range(21) if old[k] != new[k]]
    if os.environ.get("CHI_C88_REPLAY", "1") != "0":
        out += c88_replay_patches(img, base, word)
    # HIGH SCORES: FUN_8006C964 skips the record (0x80096F00 = 0 at 0x8006CA80) when 0x8009D8DC / E0 / E4 / E8 is set
    # (4 x lw / nop / bnez). The 15 words 0x8006C9FC..0x8006CA34 become one OR over those 4 + INFM / NGHT / SPD2 and one
    # bnez (same target, same delay slot 'addiu a0, sp, 0x10'); t0..t2 are dead here (t0 written before use, t1 / t2 unused).
    if os.environ.get("CHI_C88_SLOTS", "1") != "0":
        out += c88_slot_patches(word)
    if os.environ.get("CHI_C88_FLIP", "1") != "0":
        # INVINCIBILITY vs the flip wreck: FUN_800230B0 counts frames with the player's up vector y (0x8009B0B0) < 100
        # (0x80096920) and sets damage = max + 100 after 180; with Invincibility (0x8009681C) the counter is reset instead.
        old = ["nop", "lw v0, 0x1b0(gp)", "nop", "addiu v0, v0, 1", "sw v0, 0x1b0(gp)", "slti v0, v0, 0xb5",
               "bne v0, zero, 0x8002347c", "nop", "lui v0, 9"]
        new = ["nop", "lw v0, 0xac(gp)", "lw v1, 0x1b0(gp)", "bne v0, zero, 0x80023478", "addiu v1, v1, 1",
               "sw v1, 0x1b0(gp)", "slti v0, v1, 0xb5", "bne v0, zero, 0x8002347c", "lui v0, 9"]
        o, n = asm(0x80023440, old), asm(0x80023440, new)
        for k in range(len(o)):
            if word(0x80023440 + 4 * k) != o[k]:
                raise RuntimeError("C88 flip: unexpected word at %08X" % (0x80023440 + 4 * k))
        out += [(0x80023440 + 4 * k, o[k], n[k], "C88: no flip wreck with Invincibility %d" % k) for k in range(len(o)) if o[k] != n[k]]
    if os.environ.get("CHI_C88_SLOTS", "1") != "0":
        # route refresh in the pursuit handler: 'frame % 4 == slot - 1' -> '(frame & 3) == (slot - 1) & 3' so cops in
        # slots 5.. (Nightmare chasers) re-plan like Driver 1's (slots 1-4 unchanged for frame >= 0)
        old = ["bgez a0, 0x80066038", "sw a1, 0x2c(s0)", "addiu v1, a0, 3", "sra v1, v1, 2", "lw t2, 0x70(sp)",
               "sll v1, v1, 2", "lbu v0, 5(t2)", "subu v1, a0, v1", "addiu v0, v0, -1"]
        # mask = RMASK (0x800933E4, plugin; 0 = Driver 1) | 3: Nightmare may re-plan less often (CHI_C88_NM_REPLAN)
        new = ["sw a1, 0x2c(s0)", "lw t2, 0x70(sp)", "lw t3, %d(gp)" % C88_RMASK_GP, "lbu v0, 5(t2)", "ori t3, t3, 3",
               "addiu v0, v0, -1", "and v1, a0, t3", "and v0, v0, t3", "nop"]
        o, n = asm(0x8006602C, old), asm(0x8006602C, new)
        for k in range(len(o)):
            if word(0x8006602C + 4 * k) != o[k]:
                raise RuntimeError("C88 route refresh: unexpected word at %08X" % (0x8006602C + 4 * k))
        out += [(0x8006602C + 4 * k, o[k], n[k], "C88: route refresh for slots 5.. %d" % k) for k in range(len(o)) if o[k] != n[k]]
    if os.environ.get("CHI_C88_SCORES", "1") != "0":
        olds = [word(0x8006C9FC + 4 * k) for k in range(15)]
        if olds[0] != asm(0x8006C9FC, ["lw v1, -0x2724(v0)"])[0] or olds[14] != asm(0x8006CA34, ["bne v0, zero, 0x8006ca80"])[0] \
                or word(0x8006CA38) != asm(0x8006CA38, ["addiu a0, sp, 0x10"])[0]:
            raise RuntimeError("C88: unexpected high-score cheat check")
        new = asm(0x8006C9FC, ["lw v1, 0x716c(gp)", "lw t0, 0x7170(gp)", "lw t1, 0x7174(gp)", "lw t2, %d(gp)" % C88_LOWG_GP,
                               "or v1, v1, t0", "lw t0, %d(gp)" % C88_INFM_GP, "or v1, v1, t1", "lw t1, %d(gp)" % C88_NGHT_GP,
                               "or v1, v1, t2", "lw t2, %d(gp)" % C88_SPD2_GP, "or v1, v1, t0", "or v1, v1, t1",
                               "or v1, v1, t2"] + (["j %#x" % c170_labels()["SCCV"], "lw t0, %d(gp)" % (C171_NOCL - _GP)]
                                                   if C171_ON else ["nop", "bne v1, zero, 0x8006ca80"]))
        out += [(0x8006C9FC + 4 * k, olds[k], new[k], "C88: high scores off with any cheat %d" % k)
                for k in range(15) if olds[k] != new[k]]
    return out


# C88 NIGHTMARE slots (user 63 B: every car chases): Driver 1's 4 cop slots (0x800C4E38 + k x 0x7A8: header, a route
# of <= 64 nodes x 0x1C at +0x58, state +0x758..0x7A8; record byte +5 = k + 1) move to a 24-slot array the plugin
# allocates; its address comes from 4 zero-block words (plugin, every vblank): SLOT0 = base, SLOT1 = base - 0x7A8
# (1-based sites 'lui 0xc / addiu 0x4690'), SLOTM = base - 0x4E38 (for a kept 'addiu x, 0x4e38 / 0x4690 / 0x6cd8'),
# SLOTE = base + 24 x 0x7A8. Loops over 24: level clear 0x80016D5C, FUN_8005474C's two (minimap), FUN_800635C0 (both),
# init FUN_80063C60, FUN_800641C0. Kept at 4: the allocators FUN_80063B14 / B74 and FUN_80063AA8 (Driver 1's director /
# missions get slots 1-4 only) and FUN_80064A64's drop loop (it counts empty slots) -> with no chaser Driver 1 behaves
# exactly as before. Chasers are given slots 5.. by the plugin (Nightmare, host; M8: the same from guest code, the array
# in RAM under the stack, NY sized 8).
C88_SLOT0_GP, C88_SLOT1_GP, C88_SLOTM_GP, C88_SLOTE_GP = -0x339C, -0x3398, -0x3394, -0x3390   # 0x800933D4..E0
C88_NSLOTS = 24
C88_RMASK_GP = -0x338C                     # 0x800933E4: route re-plan mask | 3 (plugin)


def c88_slot_patches(word):
    out = []
    def put(pc, old, new, note):
        o, n = asm(pc, [old])[0], asm(pc, [new])[0]
        if word(pc) != o:
            raise RuntimeError("C88 slots: %08X is %08X, expected %s" % (pc, word(pc), old))
        out.append((pc, o, n, "C88 slots: " + note))
    W = {0x4e38: C88_SLOT0_GP, 0x4690: C88_SLOT1_GP}
    adjacent = [(0x80017D00, "v0", "v0", 0x4690), (0x8001966C, "v0", "s5", 0x4690), (0x8001A070, "v0", "s6", 0x4690),
                (0x8001A61C, "v0", "v0", 0x4690), (0x80063F38, "v1", "v1", 0x4690), (0x80065478, "v1", "v1", 0x4690),
                (0x8001661C, "v0", "v0", 0x4e38), (0x800549D4, "v1", "s1", 0x4e38), (0x80063614, "v0", "s0", 0x4e38),
                (0x80063B18, "v0", "a0", 0x4e38), (0x80063B90, "v0", "a0", 0x4e38), (0x80063C08, "v1", "v1", 0x4e38),
                (0x80063C60, "v0", "a2", 0x4e38), (0x800642C8, "v0", "a2", 0x4e38)]
    for pc, rx, ry, imm in adjacent:
        put(pc, "lui %s, 0xc" % rx, "lw %s, %d(gp)" % (ry, W[imm]), "base")
        put(pc + 4, "addiu %s, %s, %#x" % (ry, rx, imm), "nop", "base (load delay)")
    for pc, rx in ((0x80019BEC, "t0"), (0x80065018, "a1")):            # lui / other / addiu: keep the addiu
        put(pc, "lui %s, 0xc" % rx, "lw %s, %d(gp)" % (rx, C88_SLOTM_GP), "base (kept addiu 0x4690)")
    # level clear (FUN_80016CE4): base + end, the end no longer an immediate
    put(0x80016D5C, "lui v0, 0xc", "lw v1, %d(gp)" % C88_SLOT0_GP, "clear base")
    put(0x80016D60, "addiu v1, v0, 0x4e38", "lw a1, %d(gp)" % C88_SLOTE_GP, "clear end")
    put(0x80016D6C, "addiu a1, v1, 0x1ea0", "nop", "clear end (was +4 slots)")
    # FUN_8005474C's two slot loops
    put(0x80054A08, "addiu v1, s1, 0x1ea0", "lw v1, %d(gp)" % C88_SLOTE_GP, "loop 1 end")
    put(0x80054AE4, "lui v0, 0xc", "lw s1, %d(gp)" % C88_SLOT0_GP, "loop 2 base")
    put(0x80054AE8, "addiu s1, v0, 0x4e38", "lw v1, %d(gp)" % C88_SLOTE_GP, "loop 2 end")
    put(0x80054AEC, "addiu v1, s1, 0x1ea0", "nop", "loop 2 end (load delay)")
    # FUN_800635C0 loop 2 (lost pursuit) and loop 1 (index)
    put(0x8006398C, "lui v0, 0xc", "lw s2, %d(gp)" % C88_SLOT0_GP, "lost-pursuit loop base")
    put(0x80063990, "addiu s2, v0, 0x4e38", "lw v1, %d(gp)" % C88_SLOTE_GP, "lost-pursuit loop end")
    put(0x80063994, "addiu v1, s2, 0x1ea0", "nop", "lost-pursuit loop end (load delay)")
    put(0x800638FC, "slti v0, s5, 4", "slti v0, s5, %d" % C88_NSLOTS, "seen loop count")
    put(0x80063D20, "slti v0, a1, 4", "slti v0, a1, %d" % C88_NSLOTS, "init loop count")
    put(0x80064320, "slti v0, a3, 4", "slti v0, a3, %d" % C88_NSLOTS, "spot loop count")
    # FUN_80064A64's drop loop stays on slots 1-4 (base + 0x1EA0 from SLOTM + 0x6cd8)
    put(0x80064BE4, "lui t3, 0xc", "lw v0, %d(gp)" % C88_SLOTM_GP, "drop loop end base")
    put(0x80064BE8, "lui v0, 0xc", "lw t3, %d(gp)" % C88_SLOTM_GP, "drop loop base")
    return out


# C94 "Extra draw distance" (driver.personal feature, 25.10.; design chicago/design_c94_drawdist.md). The map draw
# (cell loop FUN_8002C8FC) walks a 19 x 19 cell window (radius 9) against the camera cell's 19 x 19 PVS (decoded to
# 0x800A80C4). The window, its PVS buffer, the object list, the ground-tile bands and the primitive-buffer limits now
# come from words in the exe's zero block (image data = Driver 1's values, so nothing changes until the plugin writes
# the 1.5x set): window 27 x 27 (radius 13; corners trimmed 6 deep), the 19 x 19 PVS copied into the middle of a 27 x 27
# buffer whose ring stays 1 (no PVS data beyond radius 9: drawn when in the frustum), the plane start values moved 4
# cells out, a 4096-entry object list and bigger primitive buffers in host memory. Not changed: the AI ranges, the
# region / area streaming (2 x 2 regions cover 45000), the PVS used by the cops' line of sight (FUN_800397F4).
C94_WORDS = {   # name: (address, gp offset, Driver 1 value: the exact KUSEG values the original lui / ori built)
    "XB": (0x800933F0, -0x3380, 0x000A80C4), "XS": (0x800933F4, -0x337C, 19), "XW": (0x800933F8, -0x3378, 19),
    "XT": (0x800933FC, -0x3374, 4), "XL": (0x80093400, -0x3370, 18), "XR": (0x80093404, -0x336C, 9),
    "XDD": (0x80093408, -0x3368, 0), "XLIST": (0x8009340C, -0x3364, 0x000A76AC),
    "XTB1": (0x80093410, -0x3360, 7000), "XTB2": (0x80093414, -0x335C, 9000),
    "XOBJ": (0x80093418, -0x3358, OBJ_LIMIT), "XTILE": (0x8009341C, -0x3354, TILE_LIMIT),
    "XPB0": (0x80093420, -0x3350, 0x000D8600), "XPB1": (0x80093424, -0x334C, 0x000F6600),
    "XPBN": (0x80093428, -0x3348, -0x1E000 & 0xFFFFFFFF),   # C96: minus the primitive buffer size (car LOD budget)
}
C101_XPVS, C101_XPVS_GP = 0x80093430, -0x3340   # 0 = Driver 1 PVS (19 x 19); 729 = the level's PVS is 27 x 27 (_xd level)
C101_XTMP, C101_XTMP_GP = 0x80093434, -0x333C   # plugin buffer (729 B) for the cops' 19 x 19 view of a 27 x 27 stream
C101_CAVE, C101_CAVE_END = 0x80094640, 0x80094718  # zero run 0x80094634..0x800947C8 (zero in every dump, no xref)
C102_CAVE, C102_CAVE_END = 0x80094718, 0x800947C8  # same zero run (C102 shadow)
C102_SBUF, C102_SBUF_GP = 0x80093440, -0x3330      # 16 words: the shadow's corner block (copy of car +0x88..+0xC0)
C102_SHD, C102_SHD_GP = 0x80093480, -0x32F0        # 25 x 16 B: per car index 4 x (dx, dz) i16 added to the corners
C94_CAVE, C94_CAVE_END = 0x800947D0, 0x80094890   # a zero run 0x800947CC..0x800949CE (zero in every dump, no xref);
# not the zero block: plugin data words there made the page 'diverged' (code interpreted). 256 B after the end stay zero.
C95_OT_CAVE = 0x80094890   # 2 x 6 words right after the C94 cave (same zero run, ends 0x800948C0)
C97_CAVE, C97_CAVE_END = 0x800948C0, 0x80094910   # replay invincibility (same zero run)
C99_CAVE, C99_CAVE_END = 0x80094910, 0x800949CC   # HELL cheat (same zero run, ends 0x800949CC)
C99_HELL, C99_HELL_GP = 0x8009342C, -0x3344        # HELL word (zero block, plugin cheats menu)
C99_SEEDS = []
C106_PACKX, C106_UNPX, C106_DEMOX = 0x8009479C, 0x800947B4, 0x80094634   # HELL replay bit 9 / demo reset


def c94_all(exe_path):
    """always applied: the guards read XOBJ / XTILE, so the words (Driver 1 values) must exist; the rest is gated at
    run time by the words themselves"""
    img, base = load_exe(exe_path)
    return c94_patches(lambda a: struct.unpack_from("<I", img, a - base)[0])


def c94_patches(word):
    out = []
    for name, (addr, _gp, val) in C94_WORDS.items():
        if word(addr) != 0:
            raise RuntimeError("C94: zero-block word %s %08X not free" % (name, addr))
        # no image data: the zero block is cleared at boot (wtrace 25.10.: the words read 0 at the title although the
        # package wrote them); driver.chicago's vblank writes the Driver 1 values (C94_DEFAULTS) unless extra-draw is on
    g = {k: v[1] for k, v in C94_WORDS.items()}
    def put(pc, old, new, note):
        o, n = asm(pc, [old])[0], asm(pc, [new])[0]
        if word(pc) != o:
            raise RuntimeError("C94: %08X is %08X, expected %s" % (pc, word(pc), old))
        out.append((pc, o, n, "C94: " + note))
    # cave: plane start values 4 cells further out + the PVS copied into the 27 x 27 buffer (only with radius XR != 9;
    # XDD = 1 only marks that driver.personal owns the words)
    cave = asm(C94_CAVE, [
        "PRE:", "lw at, %d(gp)" % g["XR"], "nop", "addiu at, at, -9", "beq at, zero, PRET", "nop",   # radius 9 = Driver 1
        # value -= 4 * (column step + row step) for the three planes (sp of the cell loop: jal keeps sp)
        "lw t1, 0x5c(sp)", "lw t2, 0x60(sp)", "lw t3, 0x74(sp)", "addu t1, t1, t2", "sll t1, t1, 2", "subu t3, t3, t1",
        "sw t3, 0x74(sp)",
        "lw t1, 0x64(sp)", "lw t2, 0x68(sp)", "lw t3, 0x78(sp)", "addu t1, t1, t2", "sll t1, t1, 2", "subu t3, t3, t1",
        "sw t3, 0x78(sp)",
        "lw t1, 0x6c(sp)", "lw t2, 0x70(sp)", "lw t3, 0x7c(sp)", "addu t1, t1, t2", "sll t1, t1, 2", "subu t3, t3, t1",
        "sw t3, 0x7c(sp)",
        # PVS 19 x 19 (0x800A80C4) -> the middle of the 27 x 27 buffer XB (row 4, column 4); not with a native 27 x 27
        # PVS (C101 _xd level: decoded straight into XB)
        "lw at, %d(gp)" % C101_XPVS_GP, "nop", "bne at, zero, PRET",
        "lw t1, %d(gp)" % g["XB"], "lui t2, 0xb", "addiu t2, t2, -0x7f3c", "addiu t1, t1, 112", "addiu t3, zero, 19",
        "ROW:", "addiu at, zero, 19",
        "COL:", "lbu v0, 0(t2)", "addiu t2, t2, 1", "sb v0, 0(t1)", "addiu at, at, -1", "bne at, zero, COL",
        "addiu t1, t1, 1",
        "addiu t3, t3, -1", "bne t3, zero, ROW", "addiu t1, t1, 8",
        "PRET:", "jr ra", "nop"])
    assert C94_CAVE + 4 * len(cave) <= C94_CAVE_END
    out += [(C94_CAVE + 4 * k, word(C94_CAVE + 4 * k), w, "C94: cave %d" % k) for k, w in enumerate(cave)]
    # C95 OT index clamp: world_renderer (0x80030E64) and its subdivided path (0x800315D8) take the OT slot as
    # (sum of 4 vertex depths >> 3) & 0x3FFC: a polygon beyond avg depth ~32760 WRAPPED to a near slot and was drawn over
    # near geometry (cheats 5 'polygons popping at certain angles' with Extra draw distance; D1's corner cells reach it
    # too). Now clamped to the farthest slot 0x3FFC; in-range values are unchanged.
    for k, site in enumerate((0x80030E64, 0x800315D8)):   # andi s1, s1, 0x3ffc; add s4, s4, s1 -> j cave; nop
        cv = C95_OT_CAVE + 0x18 * k
        code = asm(cv, ["sltiu at, s1, 0x4000", "bne at, zero, %#x" % (cv + 16), "andi s1, s1, 0x3ffc",
                        "ori s1, zero, 0x3ffc", "j %#x" % (site + 8), "addu s4, s4, s1"])
        out += [(cv + 4 * i, word(cv + 4 * i), w, "C95: OT clamp cave %d word %d" % (k, i)) for i, w in enumerate(code)]
        put(site, "andi s1, s1, 0x3ffc", "j %#x" % cv, "OT slot clamp (C95) %d" % k)
        if word(site + 4) != 0x0291A020:                  # add s4, s4, s1 (asm() has no 'add'; addu in the cave)
            raise RuntimeError("C95: %08X is %08X" % (site + 4, word(site + 4)))
        out.append((site + 4, 0x0291A020, 0, "C95: OT slot clamp %d, add moved into the cave" % k))
    # C101 native 27 x 27 PVS (Polish's _xd level for Extra draw distance): XPVS = 729 -> the draw decode (FUN_8002D7C4's
    # call 0x8002D97C) runs with *0x800973A8 = 729 straight into XB; the cops' line-of-sight decode (FUN_8003A100's call
    # 0x8003A258) decodes 729 into XTMP and copies the middle 19 x 19 to its own buffer; *0x800973A8 back to 361 after.
    for w_ in (C101_XPVS, C101_XTMP):
        if word(w_) != 0:
            raise RuntimeError("C101: word %08X not free" % w_)
    cx = C101_CAVE
    # the draw decode also refreshes Driver 1's 19 x 19 buffer 0x800A80C4 (middle of the 27 x 27): FUN_800398B0 (car
    # visibility for the car draw list, FUN_80014A8C) reads it - without it cars were culled by a stale PVS (cheats 7
    # 'cars only very close' after NY -> Chicago)
    src = ["DRAW:", "lw at, %d(gp)" % C101_XPVS_GP, "nop", "beq at, zero, D1", "nop",
           "sw at, 0xc38(gp)", "lw a3, %d(gp)" % g["XB"], "addiu sp, sp, -16", "sw ra, 4(sp)",
           "jal 0x8003a270", "nop",
           "lw t1, %d(gp)" % g["XB"], "lui t2, 0xb", "addiu t2, t2, -0x7f3c", "addiu t1, t1, 112", "j CR",
           "addiu t3, zero, 19",
           "D1:", "j 0x8003a270", "nop",
           "COPS:", "lw at, %d(gp)" % C101_XPVS_GP, "nop", "beq at, zero, C1", "nop",
           "sw at, 0xc38(gp)", "addiu sp, sp, -16", "sw ra, 4(sp)", "sw a3, 8(sp)", "lw a3, %d(gp)" % C101_XTMP_GP,
           "jal 0x8003a270", "nop",
           "lw t1, %d(gp)" % C101_XTMP_GP, "lw t2, 8(sp)", "addiu t1, t1, 112", "addiu t3, zero, 19",
           "CR:", "addiu t4, zero, 19",
           "CC:", "lbu v0, 0(t1)", "addiu t1, t1, 1", "sb v0, 0(t2)", "addiu t4, t4, -1", "bne t4, zero, CC",
           "addiu t2, t2, 1",
           "addiu t3, t3, -1", "bne t3, zero, CR", "addiu t1, t1, 8",
           "lw ra, 4(sp)", "addiu sp, sp, 16", "addiu at, zero, 0x169", "jr ra", "sw at, 0xc38(gp)",
           "C1:", "j 0x8003a270", "nop"]
    code = asm(cx, src)
    assert cx + 4 * len(code) <= C101_CAVE_END, hex(cx + 4 * len(code))
    out += [(cx + 4 * i, word(cx + 4 * i), w, "C101: PVS cave %d" % i) for i, w in enumerate(code)]
    lab, k = {}, 0
    for ln in src:
        if ln.endswith(":"): lab[ln[:-1]] = cx + 4 * k
        else: k += 1
    c2 = lab["COPS"]
    put(0x8002D97C, "jal 0x8003a270", "jal %#x" % cx, "C101: draw PVS decode -> cave")
    put(0x8003A258, "jal 0x8003a270", "jal %#x" % c2, "C101: cops PVS decode -> cave")
    # C102 car shadow (FUN_8002ADEC: one PolyFT4 through the car's 4 corner points car +0x88 / 0x98 / 0xA8 / 0xB8, world
    # x, y, z ints, the same points the physics uses): the routine now reads a copy (SBUF) with per-car offsets added to
    # x / z: SHD[car] = 4 x (dx, dz) i16 in SBUF corner order (+0x88, +0x98, +0xA8, +0xB8); the plugin writes them for the
    # special (its .sps.bin quad minus its corner quad, in world axes) every vblank, 0 = Driver 1's quad.
    for w_ in range(C102_SBUF, C102_SHD + 16 * 25, 4):
        if word(w_) != 0:
            raise RuntimeError("C102: word %08X not free" % w_)
    sh = ["addiu v1, gp, %d" % C102_SBUF_GP, "addiu a0, t0, 0x88", "addiu a1, zero, 15", "move a2, v1",
          "CP:", "lw v0, 0(a0)", "addiu a0, a0, 4", "sw v0, 0(a2)", "addiu a1, a1, -1", "bne a1, zero, CP",
          "addiu a2, a2, 4",
          "sll a0, t1, 4", "addu a0, a0, gp", "addiu a0, a0, %d" % C102_SHD_GP, "addiu a1, zero, 4", "move a2, v1",
          "AD:", "lh v0, 0(a0)", "lw at, 0(a2)", "lh a3, 2(a0)", "addu at, at, v0", "sw at, 0(a2)", "lw at, 8(a2)",
          "addiu a0, a0, 4", "addu at, at, a3", "sw at, 8(a2)", "addiu a1, a1, -1", "bne a1, zero, AD",
          "addiu a2, a2, 0x10",
          "addiu t0, v1, -0x88", "lui v1, 9", "lhu v0, 0x88(t0)", "j 0x8002ae38", "nop"]
    shc = asm(C102_CAVE, sh)
    assert C102_CAVE + 4 * len(shc) <= C102_CAVE_END, hex(C102_CAVE + 4 * len(shc))
    out += [(C102_CAVE + 4 * i, word(C102_CAVE + 4 * i), w, "C102: shadow cave %d" % i) for i, w in enumerate(shc)]
    put(0x8002AE30, "lui v1, 9", "j %#x" % C102_CAVE, "C102: shadow corners -> cave (copy + offsets)")
    # cell loop (FUN_8002C8FC)
    put(0x8002CAC0, "nop", "jal %#x" % C94_CAVE, "planes + PVS ring (the 2 HI/LO spacer slots)")
    put(0x8002CAE4, "lui v0, 0xb", "lw v0, %d(gp)" % g["XB"], "PVS base")
    put(0x8002CAE8, "addiu v0, v0, -0x7f3c", "nop", "PVS base (load delay)")
    trim_old = ["lw t7, 0x38(sp)", "nop", "slti v0, t7, 4", "beq v0, zero, 0x8002cb74", "move a1, zero",
                "addiu v0, zero, 4", "j 0x8002cb90", "subu a1, v0, t7", "lw t8, 0x38(sp)", "addiu v0, zero, 0x12",
                "subu v0, v0, t8", "slti v0, v0, 4", "beq v0, zero, 0x8002cb90", "nop", "addiu a1, t8, -0xe"]
    trim_new = ["lw t7, 0x38(sp)", "lw v1, %d(gp)" % g["XT"], "lw t8, %d(gp)" % g["XL"], "subu a1, v1, t7",
                "bgtz a1, 0x8002cb90", "subu v0, t8, t7", "slt v0, v0, v1", "beq v0, zero, 0x8002cb90", "move a1, zero",
                "subu v0, t8, v1", "subu a1, t7, v0", "nop", "nop", "nop", "nop"]
    o, n = asm(0x8002CB54, trim_old), asm(0x8002CB54, trim_new)
    for k in range(len(o)):
        if word(0x8002CB54 + 4 * k) != o[k]:
            raise RuntimeError("C94: trim block %08X" % (0x8002CB54 + 4 * k))
    out += [(0x8002CB54 + 4 * k, o[k], n[k], "C94: corner trim from XT / XL %d" % k) for k in range(len(o)) if o[k] != n[k]]
    put(0x8002CC44, "move s7, a1", "lw v0, %d(gp)" % g["XW"], "window width (columns)")
    put(0x8002CC48, "addiu v0, zero, 0x13", "move s7, a1", "window width (moved)")
    put(0x8002D328, "lui v0, 9", "lw v0, %d(gp)" % g["XS"], "PVS row stride")
    put(0x8002D32C, "lw v0, 0x7364(v0)", "lw at, %d(gp)" % g["XW"], "window width (rows)")
    put(0x8002D344, "slti v0, t8, 0x13", "slt v0, t8, at", "rows")
    for pc in (0x8002D224, 0x8002D36C, 0x8002D400, 0x8002D62C):
        put(pc, "lui a0, 0xa", "lw a0, %d(gp)" % g["XLIST"], "object list base")
        put(pc + 4, "addiu a0, a0, 0x76ac", "nop", "object list base (load delay)")
    # window offset (FUN_8002D7C4): camera cell - radius
    put(0x8002D98C, "lui v0, 0xa", "lw t9, %d(gp)" % g["XR"], "radius (v0 still 0xA0000 from 0x8002D984)")
    put(0x8002D994, "addiu s0, s0, -9", "subu s0, s0, t9", "window x0")
    put(0x8002D9A0, "addiu s1, s1, -9", "subu s1, s1, t9", "window z0")
    # ground-tile LOD bands (written every frame by FUN_8002360C)
    put(0x80023A40, "addiu v0, zero, 0x1b58", "lw v0, %d(gp)" % g["XTB1"], "tile mid band")
    put(0x80023A4C, "addiu v0, zero, 0x2328", "lw v0, %d(gp)" % g["XTB2"], "tile far band")
    # primitive buffers (level setup 0x800515BC): bases from XPB0 / XPB1
    put(0x800515BC, "lui v1, 0xd", "lw v1, %d(gp)" % g["XPB0"], "primitive buffer 0")
    put(0x800515C0, "ori v1, v1, 0x8600", "nop", "primitive buffer 0 (load delay)")
    put(0x800515C4, "lui a1, 0xf", "lw a1, %d(gp)" % g["XPB1"], "primitive buffer 1")
    put(0x800515C8, "ori a1, a1, 0x6600", "nop", "primitive buffer 1 (load delay)")
    # C96 car LOD budget (FUN_80014A8C): free = start - 0x1E000 ... assumed Driver 1's buffer size; with bigger buffers
    # (Extra draw distance, Nightmare) the cars went low-detail / undrawn. Now minus the size from XPBN.
    put(0x80014C54, "lui a1, 0xfffe", "lw a1, %d(gp)" % g["XPBN"], "car budget: buffer size (C96)")
    put(0x80014C5C, "ori a1, a1, 0x2000", "nop", "car budget: buffer size (C96)")
    put(0x80014EF4, "lui a1, 0xfffe", "lw a1, %d(gp)" % g["XPBN"], "car budget: buffer size, loop reload (C96)")
    # C97 (cheats 5: 'Quick Replay ends early with cheats, the car takes damage'): while a replay plays (0x80096899, set
    # by the replay load path) Driver 1 skips the whole player block at 0x80025A38, including INVINCIBILITY's damage
    # reset: the replayed car took the damage the recorded one never kept and was wrecked (replay over), e.g. under
    # Nightmare's rams. In a replay the cave now does only the Invincibility reset (same stores), then skips as before.
    cv = C97_CAVE
    code = asm(cv, ["nop", "bne v0, zero, %#x" % (cv + 20), "nop", "j 0x80025a48", "nop",
                    "lw v0, 0xac(gp)", "lui at, 0xa", "beq v0, zero, %#x" % (cv + 64), "addiu at, at, -0x4f5c",
                    "sh zero, 0x17c(at)", "sw zero, 0x128(at)", "sw zero, 0x124(at)", "sw zero, 0x120(at)",
                    "sw zero, 0x11c(at)", "sw zero, 0x118(at)", "sw zero, 0x114(at)",
                    "j 0x80025b94", "nop"])
    assert cv + 4 * len(code) <= C97_CAVE_END
    out += [(cv + 4 * i, word(cv + 4 * i), w, "C97: replay invincibility cave %d" % i) for i, w in enumerate(code)]
    put(0x80025A38, "lbu v0, 0x129(gp)", "j %#x" % cv, "C97: replay check -> cave")
    put(0x80025A3C, "nop", "lbu v0, 0x129(gp)", "C97: replay flag (delay slot)")
    put(0x80025A40, "bne v0, zero, 0x80025b94", "nop", "C97: old replay branch (unreachable, load-delay checker)")
    # C99 HELL (user R60: Nightmare whose chasers drive at double speed and never wreck), word HELL 0x8009342C:
    # pursuit handler 0x80065424: the wreck check (damage car+0x17C >= 0x4651 frees the cop) sees a reset damage, and the
    # pursuit drive value car+0xF0 (written at 0x80065F8C..FD8) is doubled (thrust x 2, linear drag: top speed x 2).
    if word(C99_HELL) != 0:
        raise RuntimeError("C99: HELL word %08X not free" % C99_HELL)
    hv = C99_CAVE
    HG = "%d(gp)" % C99_HELL_GP
    src = ["WRK:", "lw v0, " + HG, "nop", "beq v0, zero, WRK1", "nop", "sh zero, 0x17c(s1)",       # never wreck
           "WRK1:", "lh v0, 0x17c(s1)", "j 0x800654a4", "nop",
           "SPD:", "lw v0, " + HG, "nop", "beq v0, zero, SPD1", "nop",                         # drive value x 2 (x 4
           "lw v0, 0xf0(s1)", "lbu at, 0x12e(s1)", "sll v0, v0, 1", "addiu at, at, -1",          #  when Driver 1 halved
           "bne at, zero, SPD0", "nop", "sll v0, v0, 1",                                         #  it: car +0x12E == 1)
           "SPD0:", "sw v0, 0xf0(s1)",
           "SPD1:", "lw v0, 0x20(s0)", "j 0x80065fe0", "nop",
           "TGT:", "lw v0, 0x24(s0)", "lw at, " + HG, "nop", "beq at, zero, TGT1", "nop",        # target speed x 2
           "sll v0, v0, 1",
           "TGT1:", "j 0x80065f00", "nop",
           "RBA:", "lw v0, 0x6f0(gp)", "lw at, " + HG, "nop", "beq at, zero, RBA1", "nop",       # no rubber band A
           "move v0, zero",
           "RBA1:", "j 0x80065d14", "nop",
           "RBB:", "lw v0, 0x6f8(gp)", "lw at, " + HG, "nop", "or v0, v0, at",                   # no rubber band B
           "j 0x80065e9c", "nop"]
    code = asm(hv, src)
    assert hv + 4 * len(code) <= C99_CAVE_END, hex(hv + 4 * len(code))
    out += [(hv + 4 * i, word(hv + 4 * i), w, "C99: HELL cave %d" % i) for i, w in enumerate(code)]
    lab, k = {}, 0
    for ln in src:                                         # label addresses (asm() takes labels, returns words only)
        if ln.endswith(":"): lab[ln[:-1]] = hv + 4 * k
        else: k += 1
    put(0x8006549C, "lh v0, 0x17c(s1)", "j %#x" % lab["WRK"], "C99: HELL wreck check -> cave")
    put(0x80065FDC, "lw v0, 0x20(s0)", "j %#x" % lab["SPD"], "C99: HELL drive value -> cave")
    put(0x80065EF8, "lw v0, 0x24(s0)", "j %#x" % lab["TGT"], "C99: HELL target speed -> cave")
    put(0x80065D0C, "lw v0, 0x6f0(gp)", "j %#x" % lab["RBA"], "C99: HELL rubber band A -> cave")
    put(0x80065E94, "lw v0, 0x6f8(gp)", "j %#x" % lab["RBB"], "C99: HELL rubber band B -> cave")
    C99_SEEDS[:] = [lab[x] for x in ("WRK", "SPD", "TGT", "RBA", "RBB")]
    return out


# C88 replay header: Driver 1 saves the cheats in the replay header word 0x80097644 bits 0-3 (MCARD.BIN's packer keeps
# the other bits of the old value) and the load path 0x80024868 restores them. New bits 4-7 = LOW GRAVITY 0x8009D8E8,
# INFM, NGHT, SPD2. PACK: every game start / replay start / demo start calls 0x80024F1C; its first word jumps to a pack
# stub (two dead printf strings: primbuf 0x80010954, its reference is gone under CAVE; cellsize 0x80010464, block
# skipped by the 3000 patch) that writes bits 4-7 from the words, then runs the moved prologue and returns. UNPACK: the
# load block 0x80024868..0x80024934 is rewritten gp-relative (same stores, same order) with 4 more stores (nonzero
# values, every reader tests != 0). DEMO: the attract reset 0x80024D0C..0x80024D48 also zeroes the 4 words.
C88_PACK_A, C88_PACK_A_END = 0x80010954, 0x8001098C     # 'you need to allocate at least %d bytes for primbuffers\n'
C88_PACK_B, C88_PACK_B_END = 0x80010464, 0x80010498     # 'Error LevEdit cellsize %d whilst PSX cellsize %d\n'
C88_LOWG_GP, C88_HDR_GP = 0x7178, 0xED4                 # 0x8009D8E8, 0x80097644


def c88_replay_patches(img, base, word):
    s = lambda a, n: bytes(img[a - base: a - base + n])
    if not s(C88_PACK_A, 8) == b"you need" or not s(C88_PACK_B, 8) == b"Error Le":
        raise RuntimeError("C88 replay: pack stub strings not found")
    if word(0x80024F1C) != asm(0x80024F1C, ["addiu sp, sp, -0x40"])[0] or word(0x80024F20) != asm(0x80024F20, ["sw s0, 0x18(sp)"])[0]:
        raise RuntimeError("C88 replay: unexpected 0x80024F1C prologue")
    # bits: 4 LOWG, 5 INFINITE MASS (INFM word bit 0x20), 6 NGHT, 7 SPD2, 8 FEATHER (INFM word bit 0x100)
    a = asm(C88_PACK_A, ["lw t0, %d(gp)" % C88_LOWG_GP, "lw t2, %d(gp)" % C88_NGHT_GP, "lw t3, %d(gp)" % C88_SPD2_GP,
                         "lw t1, %d(gp)" % C88_INFM_GP, "sltu t0, zero, t0", "sltu t2, zero, t2", "sltu t3, zero, t3",
                         "sll t2, t2, 2", "sll t3, t3, 3", "or t0, t0, t2", "or t0, t0, t3", "sll t0, t0, 4",
                         "j %#x" % (c170_labels()["NCPK"] if C171_ON else C106_PACKX), "andi t1, t1, 0x120"])
    b = asm(C88_PACK_B, ["lw t4, %d(gp)" % C88_HDR_GP, "or t0, t0, t1", "andi t5, t4, %#x" % (0x7f0 if C171_ON else 0x3f0), "xor t4, t4, t5",
                         "or t4, t4, t0", "sw t4, %d(gp)" % C88_HDR_GP, "j 0x80024f24", "sw s0, 0x18(sp)",
                         # C91 FEATHER tail of the car-car block (entered from S1 FTHR1)
                         "and t2, t2, v0", "sltu v1, zero, t9", "j 0x8001ca50", "and a2, a2, v1"])
    assert C88_PACK_B + 0x20 == 0x80010484
    assert C88_PACK_A + 4 * len(a) <= C88_PACK_A_END and C88_PACK_B + 4 * len(b) <= C88_PACK_B_END, (len(a), len(b))
    out = [(C88_PACK_A + 4 * k, word(C88_PACK_A + 4 * k), w, "C88 replay: pack A %d" % k) for k, w in enumerate(a)]
    out += [(C88_PACK_B + 4 * k, word(C88_PACK_B + 4 * k), w, "C88 replay: pack B %d" % k) for k, w in enumerate(b)]
    # C106 HELL = header bit 9 (pack A -> PACKX: | bit 9 into t1 -> pack B, whose mask now clears bits 4-9; unpack: the
    # load block's closing jal 0x80024F1C -> UNPX: HELL = header & 0x200, then the pack; demo reset: DEMOX zeroes HELL)
    px = asm(C106_PACKX, ["lw t6, %d(gp)" % C99_HELL_GP, "nop", "sltu t6, zero, t6", "sll t6, t6, 9",
                          "j %#x" % C88_PACK_B, "or t1, t1, t6"])
    ux = asm(C106_UNPX, ["lw v1, %d(gp)" % C88_HDR_GP, "nop", "andi v1, v1, 0x200", "j 0x80024f1c",
                         "sw v1, %d(gp)" % C99_HELL_GP])
    assert C106_UNPX + 4 * len(ux) <= 0x800947C8 and C106_PACKX + 4 * len(px) <= C106_UNPX
    for k, w_ in enumerate(px + ux):
        a_ = C106_PACKX + 4 * k
        if word(a_) != 0: raise RuntimeError("C106: %08X not free" % a_)
    if not C171_ON:                                    # C171's NCPK / NCUN replace them (C175 reuses the space)
        out = [(C106_PACKX + 4 * k, 0, w_, "C106: HELL pack/unpack cave %d" % k) for k, w_ in enumerate(px + ux)] + out
    out += [(0x80024F1C, word(0x80024F1C), asm(0x80024F1C, ["j %#x" % C88_PACK_A])[0], "C88 replay: 0x80024F1C -> pack"),
            (0x80024F20, word(0x80024F20), asm(0x80024F20, ["addiu sp, sp, -0x40"])[0], "C88 replay: prologue (delay)")]
    # UNPACK (0x80024868..0x80024934, 52 words; the jal 0x80024F1C at 0x80024938 stays)
    if word(0x80024868) != asm(0x80024868, ["lui a0, 9"])[0] or word(0x80024938) != asm(0x80024938, ["jal 0x80024f1c"])[0]:
        raise RuntimeError("C88 replay: unexpected load block")
    un = ["lbu a0, 0xed0(gp)", "lbu a2, 0xed1(gp)", "lbu a1, 0xed2(gp)", "lw v1, 0xed0(gp)",
          "addiu v0, zero, 1", "sb v0, 0x129(gp)", "sw v0, 0x74(gp)",
          "srl v0, v1, 0x18", "andi v0, v0, 1", "sw v0, 0xe4(gp)",
          "srl v0, v1, 0x19", "andi v0, v0, 1", "sw v0, 0xe8(gp)",
          "srl v0, v1, 0x1c", "andi v0, v0, 3", "sw v0, 0x100(gp)",
          "srl v0, v1, 0x1a", "andi v0, v0, 3", "sw v0, 0x14(gp)",                 # 0x80096784
          "srl v0, v1, 0x1f", "srl v1, v1, 0x1e", "andi v1, v1, 1", "sw v1, 0xac(gp)",
          "lw v1, %d(gp)" % C88_HDR_GP, "sw a0, 0xc4(gp)", "sw a2, 0x84(gp)", "sw a1, 0x98(gp)", "sw v0, 0xb0(gp)",
          "andi v0, v1, 1", "sw v0, 0x716c(gp)",                                    # 0x8009D8DC
          "srl v0, v1, 1", "andi v0, v0, 1", "sw v0, 0x7170(gp)",
          "srl v0, v1, 2", "andi v0, v0, 1", "sw v0, 0x7174(gp)",
          "srl v0, v1, 3", "andi v0, v0, 1", "sw v0, 0x717c(gp)",                   # 0x8009D8EC
          "andi v0, v1, 0x10", "sw v0, %d(gp)" % C88_LOWG_GP,
          "andi v0, v1, 0x120", "sw v0, %d(gp)" % C88_INFM_GP,               # INFINITE MASS 0x20 / FEATHER 0x100
          "andi v0, v1, 0x40", "sw v0, %d(gp)" % C88_NGHT_GP,
          "andi v0, v1, 0x80", "sw v0, %d(gp)" % C88_SPD2_GP,
          "addiu v0, zero, 0x13", "bne a2, v0, 0x80024938", "nop",
          "addiu v0, zero, 2", "sw v0, 0x100(gp)"]
    un = asm(0x80024868, un)
    assert len(un) == 52, len(un)
    out += [(0x80024868 + 4 * k, word(0x80024868 + 4 * k), w, "C88 replay: unpack %d" % k)
            for k, w in enumerate(un) if word(0x80024868 + 4 * k) != w]
    out.append((0x80024938, word(0x80024938), asm(0x80024938, ["jal %#x" % (c170_labels()["NCUN"] if C171_ON else C106_UNPX)])[0], "C106/C171: unpack -> HELL (NOCL), then the pack"))
    # DEMO reset (0x80024D0C..0x80024D48, 16 words; v0 is dead after it)
    if word(0x80024D0C) != asm(0x80024D0C, ["lui v0, 0xa"])[0] or word(0x80024D48) != asm(0x80024D48, ["sw a0, 0x6de4(at)"])[0]:
        raise RuntimeError("C88 replay: unexpected demo reset")
    de = asm(0x80024D0C, ["sw zero, 0x716c(gp)", "sw v1, 0xd4(gp)", "sb v1, 0x125(gp)", "sb v1, 0x129(gp)",
                          "sw v1, 0x100(gp)", "sw v1, 0x14(gp)", "sw zero, 0xb0(gp)", "sw zero, 0xac(gp)",
                          "sw zero, 0x7170(gp)", "sw zero, 0x7174(gp)", "sw zero, 0x717c(gp)",
                          "sw zero, %d(gp)" % C88_INFM_GP, "sw zero, %d(gp)" % C88_NGHT_GP, "sw zero, %d(gp)" % C88_SPD2_GP,
                          "sw a0, 0x674(gp)", "sw zero, %d(gp)" % C88_LOWG_GP])     # 0x80096DE4
    dx = asm(C106_DEMOX, ["sw zero, 0x7170(gp)", "j %#x" % (0x80024D0C + 4 * 10), "sw zero, %d(gp)" % C99_HELL_GP])
    for k in range(3):
        if word(C106_DEMOX + 4 * k) != 0: raise RuntimeError("C106: demo cave %08X not free" % (C106_DEMOX + 4 * k))
    de[8] = asm(0x80024D0C + 4 * 8, ["j %#x" % (c170_labels()["NCDM"] if C171_ON else C106_DEMOX)])[0]             # was sw zero, 0x7170(gp) (now in the cave)
    if not C171_ON:                                    # C171's NCDM replaces it
        out += [(C106_DEMOX + 4 * k, 0, w_, "C106: demo reset HELL %d" % k) for k, w_ in enumerate(dx)]
    out += [(0x80024D0C + 4 * k, word(0x80024D0C + 4 * k), w, "C88 replay: demo reset %d" % k)
            for k, w in enumerate(de) if word(0x80024D0C + 4 * k) != w]
    return out


# --- C113 shadow near-plane guard (Infrastructure 26.10.) -------------------------------------------------------------
# FUN_8002ADEC projects the car shadow's 4 corners (rtpt + rtps, SZ at sp+0x38/0x3C/0x40/0x44) and adds the quad with
# no near-plane test: a corner at / behind the camera plane (a car beside or under the camera) gives saturated, garbage
# screen coordinates = a big dark one-frame trapezoid. With SNEAR (zero-block word, 0 = Driver 1) the shadow is skipped
# when any corner's SZ < SNEAR. The plugin writes SNEAR (CHI_SHADOW_NEAR, default off). Cave in the zero padding after
# the 0xFFFF-terminated u16 list at 0x8008A2A0 (run 0x8008A2A4..0x8008A464, zero in every dump, no xref; margins kept).
C113_SNEAR, C113_SNEAR_GP = 0x80093438, -0x3338
C113_CAVE, C113_CAVE_END = 0x8008A3C0, 0x8008A440


def c113_patches(exe_path):
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    for a in range(0x8008A2A4, 0x8008A464, 4):
        if word(a) != 0:
            raise RuntimeError("C113: cave word %08X not zero" % a)
    if word(C113_SNEAR) != 0 or word(C113_SNEAR + 4) != 0:
        raise RuntimeError("C113: SNEAR word not free")
    src = ["lw at, %d(gp)" % C113_SNEAR_GP, "nop", "beq at, zero, GO", "nop"]
    for k, off in enumerate((0x38, 0x3C, 0x40, 0x44)):
        src += ["lw v0, %#x(sp)" % off, "nop", "slt v0, v0, at", "bne v0, zero, SKIP", "nop"]
    src += ["GO:", "lui v1, 9", "j 0x8002b058", "lw v1, 0x6834(v1)", "SKIP:", "j 0x8002b1fc", "nop"]
    cw = asm(C113_CAVE, src)
    assert C113_CAVE + 4 * len(cw) <= C113_CAVE_END, hex(C113_CAVE + 4 * len(cw))
    out = [(C113_CAVE + 4 * i, 0, w, "C113: shadow near guard %d" % i) for i, w in enumerate(cw) if w]
    old = asm(0x8002B050, ["lui v1, 9", "lw v1, 0x6834(v1)"])
    new = asm(0x8002B050, ["j %#x" % C113_CAVE, "nop"])
    for k in range(2):
        if word(0x8002B050 + 4 * k) != old[k]:
            raise RuntimeError("C113: shadow site %08X" % (0x8002B050 + 4 * k))
        out.append((0x8002B050 + 4 * k, old[k], new[k], "C113: shadow -> near guard cave %d" % k))
    return out


# --- C114 pursuer indicators (Infrastructure 27.10.) -------------------------------------------------------------------
# FUN_80055820 draws a red triangle on the bottom screen edge (FUN_800555F4) for every AI record in pursuit (state 4)
# with a cop slot (record +5 != 0) in a cone behind the player. Nightmare / Hell make every car a pursuer (slots 5..),
# so the edge fills with popping triangles. PIND (zero-block word, 0 = Driver 1 = every pursuer) limits it to slots
# 1..PIND; the plugin writes 4 (Driver 1's own cop slots) while Nightmare / Hell run if the user picks that.
C114_PIND, C114_PIND_GP = 0x8009343C, -0x3334
C114_CAVE, C114_CAVE_END = 0x8008A300, 0x8008A340


def c114_patches(exe_path):
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if word(C114_PIND) != 0:
        raise RuntimeError("C114: PIND word not free")
    for a in range(C114_CAVE, C114_CAVE_END, 4):
        if word(a) != 0:
            raise RuntimeError("C114: cave word %08X not zero" % a)
    src = ["lbu v0, 0(s0)", "lw at, %d(gp)" % C114_PIND_GP, "beq v0, zero, SKIP", "nop", "beq at, zero, GO", "nop",
           "addiu v0, v0, -1", "sltu v0, v0, at", "beq v0, zero, SKIP", "nop",
           "GO:", "j 0x800558c0", "addu a0, s1, s5", "SKIP:", "j 0x800559e0", "addu a0, s1, s5"]
    cw = asm(C114_CAVE, src)
    assert C114_CAVE + 4 * len(cw) <= C114_CAVE_END, hex(C114_CAVE + 4 * len(cw))
    out = [(C114_CAVE + 4 * i, 0, w, "C114: pursuer indicator slot limit %d" % i) for i, w in enumerate(cw) if w]
    old = asm(0x800558B0, ["lbu v0, 0(s0)", "nop"])
    new = asm(0x800558B0, ["j %#x" % C114_CAVE, "nop"])
    for k in range(2):
        if word(0x800558B0 + 4 * k) != old[k]:
            raise RuntimeError("C114: site %08X" % (0x800558B0 + 4 * k))
        out.append((0x800558B0 + 4 * k, old[k], new[k], "C114: pursuer indicator -> cave %d" % k))
    return out


# --- C122 pause-menu map for the Driver 2 cities (Infrastructure 27.10.; Analyst study 'Minimap streaming (D2)') ----------
# Driver 1's full map 0x80057AE4 lays CITY 3 out for LA's 192 x 416 overlay (fixed origin, all tiles 1:1 on 512 x 240):
# Chicago (672 x 384) lands off screen, Havana (352 x 544) shows 41 %, and the marker uses LA's constants. With the
# plugin's flag MAPD2 (zero-block word, set while a D2 city with its own minimap frame runs; 0 = Driver 1 unchanged):
#  - cave MAPC (hook 0x80057C40, CITY 3's layout branch): the player's overlay pixel u = x_off + z / scale + K, q = y_off +
#    x / scale + K (table entry 3, as the HUD map 0x800563CC) is put at the screen centre (256, 120): x origin fp =
#    256 - q - sx clamped to [512 - h, 0] (centred when h <= 512), y term l50 = w + 32 - u - 120 + sy clamped to
#    [32, w - 208] (Driver 1's centring when w <= 240); the marker words (sp+0x18 / 0x1C, Driver 1 adds l50 / fp later)
#    get the same transform; d-pad held (0x8009752C: left 0x8000, right 0x2000, up 0x1000, down 0x4000) pans 8 px per
#    frame (MAPSX / MAPSY, reset when the map was not drawn for 60 vblanks; stored clamped). D2-faithful (overmap.c
#    DrawFullscreenMap, non-rotated).
#  - cave MAPW (0x80056310): LoadMapTile's 'CITY 3 skips the x < width test' (east-edge tiles wrap to the next row) only
#    when MAPD2 is 0.
#  - cave MAPK (0x8006C4E8): the map's 'any key closes' ignores the d-pad when MAPD2 is set (D1 cities: any key, as before).
# Caves in the zero run 0x8008A4D0..0x8008A6BC (after the 0xFFFF-terminated u16 list at 0x8008A464; no xrefs). PS1: pure exe
# + one data word (MAPD2 comes from the city's data block on PS1; host plugin today). CHI_C122=0 = off.
C122_MAPD2, C122_MAPD2_GP = 0x80093628, -0x3148
C122_MAPSX_GP, C122_MAPSY_GP, C122_MAPVB_GP = -0x3144, -0x3140, -0x313C
C122_CAVE, C122_CAVE_END = 0x8008A4D0, 0x8008A6A0         # MAPC (the zero run after the list ending 0x8008A4CE; C132 K4 behind it)
C122_MAPW = 0x8001188C                                    # 10 words: the MDEC strings the C60 table used before C120
C122_MAPK, C122_MAPK_END = 0x8008A440, 0x8008A464         # 9 words: zero padding after the C113 cave
C122_K = int(os.environ.get("CHI_C122_K", "49"))     # D1 0x80058278 (CITY 0/5) and D2 WorldToFullscreenMap: + 49
# #172 (18.11.) map screen / minimap rows, all default OFF (exe build switches; the plugin's runtime CHI_C483 / C511 / C494):
C483_EXE = os.environ.get("CHI_C483_EXE", "1") == "1"  # #214: default ON (=0 off)     # C483: Driver 2 map screen layout words from the plugin (MAPC D2 branch)
C511_EXE = os.environ.get("CHI_C511_EXE", "1") == "1"  # #214: default ON (=0 off)     # C511: static map frames draw no tiles + off-screen tiles not decoded
C494_EXE = os.environ.get("CHI_C494_EXE", "1") == "1"  # #214: default ON (=0 off)     # C494: minimap zoom word MZ (Q8, 0 = Driver 1) in both minimap matrices
# #177 (18.11.) C484: sprite (tree) shadows' OT bias from a plugin word (0 = Driver 1 +0x100 slots; D2 cities: Driver 2's +28 x 1.32)
C484_EXE = os.environ.get("CHI_C484_EXE", "1") == "1"   # #214 window 24.11.: default ON (=0 off)
C484_SHB = 0x800937A8        # zero-block word (plugin-written every vblank, cleared at boot = 0 = Driver 1): OT byte delta
# zero-block words (plugin-written every vblank; 0x80093610..1C = the 4 words after C102's SHD table, 0x8009362C..34 = C122's
# old pan words MAPSX / MAPSY / MAPVB, unused since C153's fit layout)
C494_MZ = 0x80093610
C483_MK = 0x80093614
C483_MFP, C483_ML50, C483_MST = 0x8009362C, 0x80093630, 0x80093634
C511_MDRW = 0x8008A530       # MAPC cave tail (C483's MAPC ends 0x8008A530; C150's CBOX starts 0x8008A5E4): 14 words
C511_DCAC = 0x8008A568       # same tail: 17 words (LoadMapTile's decoded-tile cache path)
C483_TGTC, C483_MKT = 0x8008A5AC, 0x8009361C   # C483: target-marker cave (12 words, MAPC tail) + its zero-block word
C511_CACHE = 0x80093618      # zero-block word: the plugin's decoded-tile cache (idx x 512 B) while the map screen is open, 0 = off
C511_MCUL, C511_MCUL_END = 0x8005FF38, 0x8005FF70     # the dead function's tail after C70's PCAVE (14 words; refscan: only its
                                                      # own dead jump table 0x80010F40 points at 0x8005FF34)
C494_MZF, C494_MZF_END = 0x80074F6C, 0x80074FA0       # the dead libgpu function's tail after C181S4's caves (13 words)


def c122_patches(exe_path):
    if os.environ.get("CHI_C122") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    for a in list(range(0x8008A4D0, C122_CAVE_END, 4)) + list(range(C122_MAPK, C122_MAPK_END, 4)):
        if word(a) != 0:
            raise RuntimeError("C122: cave word %08X not zero" % a)
    if img[C122_MAPW - 8 - base: C122_MAPW + 4 - base] != b"MDEC_in_sync":
        raise RuntimeError("C122: MAPW site is not the MDEC strings")
    for a in range(C122_MAPD2, C122_MAPD2 + 16, 4):
        if word(a) != 0:
            raise RuntimeError("C122: word %08X not free" % a)
    K = C122_K
    mapc = [
        "lw at, %d(gp)" % C122_MAPD2_GP, "nop", "bne at, zero, D2", "nop",
        # Driver 1's CITY 3 branch (0x80057C40..58), then its own 'sra fp, v0, 1' at 0x80057C5C
        "lw t3, 0x38(sp)", "nop", "subu v0, s1, t3", "lw t4, 0x3c(sp)", "sra v0, v0, 1", "sw v0, 0x40(sp)",
        "j 0x80057c5c", "subu v0, s2, t4",
        "D2:",
        # pan words: reset when the map was not drawn during the last 5 vblanks
        "lui t5, 9", "lw t5, 0x5250(t5)", "lw t6, %d(gp)" % C122_MAPVB_GP, "sw t5, %d(gp)" % C122_MAPVB_GP,
        "subu t6, t5, t6", "sltiu t6, t6, 60", "bne t6, zero, KEEP", "nop",   # a map frame can take several vblanks
        "sw zero, %d(gp)" % C122_MAPSX_GP, "sw zero, %d(gp)" % C122_MAPSY_GP,
        "KEEP:",
        "lui t7, 9", "lhu t7, 0x752c(t7)", "lw t8, %d(gp)" % C122_MAPSX_GP, "lw t9, %d(gp)" % C122_MAPSY_GP,
        "andi at, t7, 0x8000", "srl at, at, 12", "subu t8, t8, at",      # left: -8
        "andi at, t7, 0x2000", "srl at, at, 10", "addu t8, t8, at",      # right: +8
        "andi at, t7, 0x1000", "srl at, at, 9", "subu t9, t9, at",       # up: -8
        "andi at, t7, 0x4000", "srl at, at, 11", "addu t9, t9, at",      # down: +8
        # u = x_off + z / scale + K, q = y_off + x / scale + K (table entry 3 at 0x8008B0C8; player 0x8009B16C / 74)
        "lui v1, 0x8009", "addiu v1, v1, -0x4f38", "lw t3, 0x14(v1)", "lui t4, 0x800a", "lw t5, -0x4e8c(t4)",
        "lw t6, -0x4e94(t4)", "div t5, t3", "mflo t5", "nop", "nop", "div t6, t3", "lw t3, 0(v1)", "lw t4, 4(v1)",
        "mflo t6", "addu t5, t5, t3", "addiu t5, t5, %d" % K, "addu t6, t6, t4", "addiu t6, t6, %d" % K,
        # t5 = u, t6 = q; w, h
        "lw t3, 0x38(sp)", "lw t4, 0x3c(sp)",
        # x: fp = 256 - q - sx, clamped
        "addiu v0, zero, 0x100", "subu v0, v0, t6", "subu v0, v0, t8",
        "addiu at, t4, -0x201", "bgez at, XCL", "nop",
        "addiu v0, zero, 0x200", "subu v0, v0, t4", "j XOK", "sra v0, v0, 1",
        "XCL:", "bltz v0, XLO", "nop", "move v0, zero", "XLO:",
        "addiu at, zero, 0x200", "subu at, at, t4", "slt t7, v0, at", "beq t7, zero, XOK", "nop", "move v0, at",
        "XOK:",
        "addiu at, zero, 0x100", "subu at, at, t6", "subu at, at, v0", "sw at, %d(gp)" % C122_MAPSX_GP,
        # y: l50 = w + 32 - u - 120 + sy, clamped
        "addiu v1, t3, -88", "subu v1, v1, t5", "addu v1, v1, t9",
        "addiu at, t3, -0xf1", "bgez at, YCL", "nop",
        "addiu v1, zero, 0xf0", "subu v1, v1, t3", "j YOK", "sra v1, v1, 1",
        "YCL:", "slti t7, v1, 32", "beq t7, zero, YLO", "nop", "addiu v1, zero, 32", "YLO:",
        "addiu at, t3, -208", "slt t7, at, v1", "beq t7, zero, YOK", "nop", "move v1, at",
        "YOK:",
        "addiu at, t3, -88", "subu at, at, t5", "subu at, v1, at", "sw at, %d(gp)" % C122_MAPSY_GP,
        "sw v1, 0x40(sp)",
        # marker words: sp18 = q + fp - l50, sp1C = w + 32 - u - l50 - fp
        "addu at, t6, v0", "subu at, at, v1", "sw at, 0x18(sp)",
        "addiu at, t3, 32", "subu at, at, t5", "subu at, at, v1", "subu at, at, v0", "sw at, 0x1c(sp)",
        "j 0x80057c5c", "sll v0, v0, 1",
    ]
    if os.environ.get("CHI_C153", "1") != "0":
        # C153 (user, probe 'd2 cities 8': the map is cut off at the corners): the WHOLE Driver 2 map fits the 512 x 240
        # screen. Tile step s = min(512 / tiles across, 240 / tiles down, 32) (integer; Chicago 11, Havana 21, Las Vegas
        # 24, Rio 18) in t1 / t2 (D1's loop steps, 32 for 1:1), centred: fp = (512 - m s) / 2, l50 = w - (n - 1) s -
        # (240 - n s) / 2 (row k spans y = w - l50 - k s .. + s). The player marker from 0x800563CC's col / row (the corner
        # minimap's own position, C154 calibration included) + 48: X = fp + q s / 32, Y = w - l50 + s - u s / 32; marker
        # words sp18 = X - l50, sp1C = Y - fp (D1 adds l50 / fp). No panning needed (MAPK still keeps the d-pad from
        # closing the map). CHI_C153=0 = C122's 1:1 view with d-pad panning.
        mapc = mapc[:mapc.index("D2:") + 1] + [
            "jal 0x800563cc", "nop",
            "lw t5, 0x5b4(gp)", "lw t6, 0x5b8(gp)", "lw t3, 0x38(sp)", "lw t4, 0x3c(sp)",
            "addiu t5, t5, 48", "addiu t6, t6, 48",
            "sra t7, t4, 5", "sra t8, t3, 5",
            "addiu at, zero, 0x200", "div at, t7", "mflo t9",
            "addiu at, zero, 0xf0", "nop", "div at, t8", "mflo at",
            "slt v0, at, t9", "beq v0, zero, S1", "nop", "move t9, at",
            "S1:", "slti v0, t9, 33", "bne v0, zero, S2", "nop", "addiu t9, zero, 32",
            "S2:", "mult t7, t9", "mflo v0", "addiu v1, zero, 0x200", "subu v0, v1, v0", "sra v0, v0, 1",
            "mult t8, t9", "mflo v1",
            "addiu at, zero, 0xf0", "subu at, at, v1", "sra at, at, 1",
            "subu t7, t3, v1", "addu t7, t7, t9", "subu t7, t7, at", "sw t7, 0x40(sp)",
            "mult t6, t9", "mflo t8", "sra t8, t8, 5", "addu t8, t8, v0",
            "mult t5, t9", "mflo at", "sra at, at, 5",
            "subu v1, t3, t7", "addu v1, v1, t9", "subu v1, v1, at",
            "subu t8, t8, t7", "sw t8, 0x18(sp)", "subu v1, v1, v0", "sw v1, 0x1c(sp)",
            "move t1, t9", "move t2, t9",
            "j 0x80057c5c", "sll v0, v0, 1"]
    if C483_EXE:
        # C483 (Infrastructure #172, 18.11.): the Driver 2 map screen layout comes from the plugin (host-only, M8: the same
        # arithmetic in guest code): x origin MFP (fp), y term ML50 (l50), the marker words MK (sp18 | sp1C << 16), the tile
        # steps MST (x | y << 16: Driver 2's 320-wide view on Driver 1's 512 = 51 x 32, or C153's fit).
        g = lambda a: a - 0x80096770
        mapc = mapc[:mapc.index("D2:") + 1] + [
            "lw v0, %d(gp)" % g(C483_MFP), "lw v1, %d(gp)" % g(C483_ML50),
            "lh at, %d(gp)" % g(C483_MK), "lw t2, %d(gp)" % g(C483_MST),
            "sw at, 0x18(sp)", "lh at, %d(gp)" % (g(C483_MK) + 2),
            "srl t1, t2, 16", "sw at, 0x1c(sp)", "andi t2, t2, 0xff", "sw v1, 0x40(sp)",
            "j 0x80057c5c", "sll v0, v0, 1"]
    mapw = ["lw at, %d(gp)" % C122_MAPD2_GP, "nop", "bne at, zero, TEST", "nop",
            "beq a0, v0, SKIP", "nop", "TEST:", "j 0x80056318", "nop", "SKIP:", "j 0x8005632c", "nop"]
    if C511_EXE:     # C511: the D2 path goes through MCUL (the full map's off-screen tiles: no decode / upload)
        mapw = ["lw at, %d(gp)" % C122_MAPD2_GP, "nop", "bne at, zero, TEST", "nop",
                "beq a0, v0, SKIP", "nop", "TEST:", "j %#x" % C511_MCUL, "nop", "SKIP:", "j 0x8005632c", "nop"]
    mapk = ["lui v0, 9", "lhu v0, 0x7538(v0)", "lw at, %d(gp)" % C122_MAPD2_GP, "nop", "beq at, zero, KR", "nop",
            "andi v0, v0, 0x0fff", "KR:", "jr ra", "nop"]
    out = []
    caves = {"MAPC": C122_CAVE, "MAPW": C122_MAPW, "MAPK": C122_MAPK}
    for name, src, end in (("MAPC", mapc, C122_CAVE_END), ("MAPW", mapw, C122_MAPW + 40), ("MAPK", mapk, C122_MAPK_END)):
        at = caves[name]
        cw = asm(at, src)
        assert at + 4 * len(cw) <= end, (name, hex(at + 4 * len(cw)))
        out += [(at + 4 * i, word(at + 4 * i), w, "C122: %s %d" % (name, i)) for i, w in enumerate(cw)
                if w != word(at + 4 * i)]
    sites = [(0x80057C40, ["lw t3, 0x38(sp)", "nop"], ["j %#x" % caves["MAPC"], "nop"], "full map layout"),
             (0x80056310, ["beq a0, v0, 0x8005632c", "nop"], ["j %#x" % caves["MAPW"], "nop"], "LoadMapTile width test"),
             (0x8006C4E8, ["lui v0, 9", "lh v0, 0x7538(v0)"], ["jal %#x" % caves["MAPK"], "nop"], "map close keys")]
    for pc, old_src, new_src, note in sites:
        old, new = asm(pc, old_src), asm(pc, new_src)
        for k in range(len(old)):
            if word(pc + 4 * k) != old[k]:
                raise RuntimeError("C122: site %08X" % (pc + 4 * k))
            out.append((pc + 4 * k, old[k], new[k], "C122: %s %d" % (note, k)))
    return out


# --- C133 pole traffic light glows (Infrastructure 28.10., vegas4: D2 TLIGHT02 = Driver 1's kind 1 TLIGHT01) ---------------
# Driver 1 draws kind 0 (TLIGHT00) and kind 1 (TLIGHT01) glows through ONE helper (0x80053764): only the x offset (a2 at the
# call sites 0x800530E4 / 0x800530F8, plugin glow words) differs, the lens heights (0x800537E4 / F8 / 0x8005380C) and z
# (0x80053814) are shared. LA / Chicago heads sit at one height; Las Vegas' pole light (vegas4) is ~660 lower than its arm
# heads. Cave LGTY (jal from the helper's draw call 0x80053810, a3 = z already set in the delay slot): an x argument
# a1 >= 0x2000 marks kind 1 with its own height (the plugin writes kind 1's x + 0x4000; real offsets stay below +-3000):
# a1 -= 0x4000, y (a2) += LGDY, z (a3) += LGDZ (zero-block words, plugin per city), then on to 0x8004343C. Unmarked x =
# Driver 1 unchanged. PS1: pure exe + 2 data words. CHI_C133=0 = off.
C133_DY, C133_DY_GP = 0x80093638, -0x3138
C133_DZ_GP = -0x3134
C133_CAVE, C133_CAVE_END = 0x8008A378, 0x8008A3A8   # (end tightened 30.10. to its code for the C155 CLMP cave)


def c133_patches(exe_path):
    if os.environ.get("CHI_C133") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    for a in range(C133_CAVE, C133_CAVE_END, 4):
        if word(a) != 0:
            raise RuntimeError("C133: cave word %08X not zero" % a)
    for a in (C133_DY, C133_DY + 4):
        if word(a) != 0:
            raise RuntimeError("C133: word %08X not free" % a)
    src = ["slti at, a1, 0x2000", "bne at, zero, GO", "nop",
           "addiu a1, a1, -0x4000", "lw at, %d(gp)" % C133_DY_GP, "nop", "addu a2, a2, at",
           "lw at, %d(gp)" % C133_DZ_GP, "nop", "addu a3, a3, at",
           "GO:", "j 0x8004343c", "nop"]
    cw = asm(C133_CAVE, src)
    assert C133_CAVE + 4 * len(cw) <= C133_CAVE_END, hex(C133_CAVE + 4 * len(cw))
    out = [(C133_CAVE + 4 * i, 0, w, "C133: pole light glow height %d" % i) for i, w in enumerate(cw) if w]
    old, new = asm(0x80053810, ["jal 0x8004343c"])[0], asm(0x80053810, ["jal %#x" % C133_CAVE])[0]
    if word(0x80053810) != old:
        raise RuntimeError("C133: site 80053810")
    out.append((0x80053810, old, new, "C133: traffic light glow draw -> LGTY"))
    return out


# --- C143 AI horn by car model (Infrastructure 30.10., Analyst NOTES "C143 horn mapping") ----------------------------------
# Driver 1's AI horn (0x800180D8: FUN_8004D740(-1, 0, 6 + (record id & 3, 3 -> 2))) picks bank 0 entry 6 / 7 / 8 by the
# car's SLOT id. The 9 words 0x80018084..A4 now read entry - 6 from a 256-byte table HORN (zero block 0x80093648..0x80093747,
# gp -0x3128) at model * 32 + id (record s1: id +0 (< 32), model +0x10), entry = 6 + that byte. The plugin writes the table
# every vblank: Driver 1 cities = the old id rule (0 / 1 / 2 / 2 by id & 3: unchanged), D2 cities = the model's horn slot
# - 6 (Driver 2's rule). Zero-safe: an all-zero table (boot, an older plugin) plays entry 6 (Driver 1's / since C137 a D2
# civilian horn), never entry 0 (the crash sample). Same registers out (a0 = -1, a1 = 0, a2 = entry); load delays kept.
# The zero block is intr.c's 4 KB handler stack (top 0x80094328): the table sits ~3 KB below its top. PS1: pure exe + the
# 256-byte table. CHI_C143=0 = off.
C143_TAB, C143_TAB_GP = 0x80093648, -0x3128


def c143_patches(exe_path):
    if os.environ.get("CHI_C143") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    for a in range(C143_TAB, C143_TAB + 256, 4):
        if word(a) != 0:
            raise RuntimeError("C143: table word %08X not free" % a)
    orig = [0x92220000, 0x00000000, 0x30460003, 0x24020003, None, 0x2404FFFF, 0x24060002, 0x00002821, 0x24C60006]
    for k, w in enumerate(orig):
        if w is not None and word(0x80018084 + 4 * k) != w:
            raise RuntimeError("C143: site %08X = %08X" % (0x80018084 + 4 * k, word(0x80018084 + 4 * k)))
    src = ["lbu v0, 0x10(s1)", "lbu a2, 0(s1)", "sll v0, v0, 5", "addu a2, a2, v0", "addu a2, a2, gp",
           "lbu a2, %d(a2)" % C143_TAB_GP, "addiu a0, zero, -1", "move a1, zero", "addiu a2, a2, 6"]
    cw = asm(0x80018084, src)
    assert len(cw) == 9, len(cw)
    return [(0x80018084 + 4 * k, word(0x80018084 + 4 * k), w, "C143: AI horn entry by model %d" % k)
            for k, w in enumerate(cw) if w != word(0x80018084 + 4 * k)]


# --- C144 wheel height per car (Infrastructure 30.10., Analyst NOTES "C144 wheel checkup") -------------------------------
# DrawCarWheels places each wheel centre at y = -disp.vy - (susp + 50) (0x8003B600..14): with Driver 1's rest suspension the
# centre sits ~73 above the road whatever the tyre radius R, so small D2 tyres float (73 - R) and big ones sink. Draw-only
# fix: y += WDY (zero block 0x80093748 = gp-0x3028; the plugin's DrawCarWheels entry hook writes 73 - R per car in D2
# cities, 0 elsewhere = Driver 1). Site 0x8003B60C 'addiu v0, v0, 0x32' -> 'j WCAVE' with that addiu in the delay slot;
# WCAVE (4 words at 0x80011AC8: the GPU-timeout text's tail + the unreferenced 'LoadImage2', behind the C45 cave; seeded):
# lw t9, WDY(gp) / subu v1, v1, v0 / j 0x8003B614 / addu v1, v1, t9. Physics (ride height) untouched. Zero-safe (0 =
# Driver 1). PS1: pure exe + 1 data word. CHI_C144=0 = off.
C144_WDY, C144_WDY_GP = 0x80093748, -0x3028
C144_CAVE = 0x80011AC8


def c144_patches(exe_path):
    if os.environ.get("CHI_C144") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if word(C144_WDY) != 0:
        raise RuntimeError("C144: WDY word not free")
    if img[C144_CAVE - base + 4: C144_CAVE - base + 14] != b"LoadImage2":   # GPU-timeout text tail (4 bytes) + 'LoadImage2'
        raise RuntimeError("C144: cave bytes at %08X are not the GPU-timeout tail + 'LoadImage2'" % C144_CAVE)
    if word(0x8003B60C) != 0x24420032 or word(0x8003B610) != 0x00621823:
        raise RuntimeError("C144: wheel y site %08X %08X" % (word(0x8003B60C), word(0x8003B610)))
    cw = asm(C144_CAVE, ["lw t9, %d(gp)" % C144_WDY_GP, "subu v1, v1, v0", "j 0x8003b614", "addu v1, v1, t9"])
    assert len(cw) == 4
    out = [(C144_CAVE + 4 * i, word(C144_CAVE + 4 * i), w, "C144: wheel height cave %d" % i) for i, w in enumerate(cw)]
    site = asm(0x8003B60C, ["j %#x" % C144_CAVE, "addiu v0, v0, 0x32"])
    out += [(0x8003B60C, word(0x8003B60C), site[0], "C144: wheel y -> WCAVE"),
            (0x8003B610, word(0x8003B610), site[1], "C144: (delay) susp + 50")]
    return out


# --- C148 car light sizes per car (Infrastructure 30.10., user: the Havana mini's glows do not match its size) -----------
# The 14 ShowCarlight size immediates 'addiu a3, zero, N' (reverse 20, indicator 30, brake 25, night head 30, tail 25) ->
# 'lh a3, LSZ+k(gp)' with LSZ = 5 halfwords in the zero block 0x80093750 (gp-0x3020: reverse, indicator, brake, head,
# tail). The plugin's DrawCar entry hook writes the drawn car's sizes (Driver 1's outside D2 cities). The instruction
# after each site does not read a3 (load delay). The table is initialised in the image to Driver 1's sizes (an older
# plugin = Driver 1's lights); the plugin writes it per car.
# PS1: pure exe + a 10-byte table (guest code fills it per car). CHI_C148=0 = off.
C148_LSZ, C148_LSZ_GP = 0x80093750, -0x3020
C148_SITES = [(0x80043970, 20, 0), (0x800439A8, 20, 0), (0x80043BB0, 30, 1), (0x80043BF8, 30, 1), (0x80043C64, 30, 1),
              (0x80043CBC, 30, 1), (0x80043DF4, 25, 2), (0x80043E3C, 25, 2), (0x80046398, 30, 3), (0x800463F0, 30, 3),
              (0x800464AC, 30, 3), (0x80046504, 30, 3), (0x800465A8, 25, 4), (0x800465F4, 25, 4)]


def c148_patches(exe_path):
    if os.environ.get("CHI_C148") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    for k in range(3):
        if word(C148_LSZ + 4 * k) != 0:
            raise RuntimeError("C148: LSZ table not free")
    out = []
    for a, n, k in C148_SITES:
        if word(a) != 0x24070000 | n:
            raise RuntimeError("C148: size site %08X = %08X" % (a, word(a)))
        nxt = word(a + 4)
        if (nxt >> 21) & 31 == 7 or ((nxt >> 16) & 31 == 7 and (nxt >> 26) not in (0x0F,) and (nxt >> 26) != 0x23 and (nxt >> 26) < 0x20 and (nxt >> 26) != 0):
            raise RuntimeError("C148: %08X next instruction reads a3" % a)
        lh = asm(a, ["lh a3, %d(gp)" % (C148_LSZ_GP + 2 * k)])[0]
        out.append((a, word(a), lh, "C148: light size %d -> LSZ[%d]" % (n, k)))
    # the table starts as Driver 1's sizes in the image: an exe + an older plugin (no LSZ writes) keeps every light
    for k, w in enumerate((20 | 30 << 16, 25 | 30 << 16, 25)):
        out.append((C148_LSZ + 4 * k, 0, w, "C148: LSZ initial (Driver 1 sizes) %d" % k))
    return out


# --- C129 phase 2 (Infrastructure 30.10.): Driver 2 traffic core host-side in the plugin (D2 cities) --------------------
# FUN_80013D88 (per-car AI speed / junction logic) returns early for record state 1 and 9; it now returns for state >= 9:
# 0x80013DC4 'addiu v0, zero, 9' -> 'sltiu v0, v1, 9', 0x80013DC8 'beq v1, v0, ret' -> 'beqz v0, ret' (delay slot 'move
# v0, zero' kept). State 10 (handler table entry 10 = the empty handler, never stored by Driver 1) = a car the plugin's
# D2 core drives. States 1 / 9 behave as before. PS1: pure exe. CHI_C129_EXE=0 = off.
def c129_patches(exe_path):
    if os.environ.get("CHI_C129_EXE") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if word(0x80013DC4) != 0x24020009 or word(0x80013DC8) != 0x10620139 or word(0x80013DCC) != 0x00001021:
        raise RuntimeError("C129: FUN_80013D88 state test %08X %08X %08X" % (word(0x80013DC4), word(0x80013DC8), word(0x80013DCC)))
    w = asm(0x80013DC4, ["sltiu v0, v1, 9", "beq v0, zero, 0x800142b0"])
    return [(0x80013DC4, word(0x80013DC4), w[0], "C129: state >= 9 -> return (D2-driven cars = state 10)"),
            (0x80013DC8, word(0x80013DC8), w[1], "C129: (branch)")]


# --- C132 (c) glow kind 4 = SLIGHT02 in CITY 3 (Infrastructure 28.10., user: the D2 night look) --------------------------
# CITY 3's glow table 0x8008AD7C already holds an unused 5th entry {4, 0, "SLIGHT02", 0} (count word 0x8008AE68 = 4); the
# plugin sets the count to 5 for a D2 city whose level keeps SLIGHT02 resident (Las Vegas), 4 elsewhere (an unresolved entry
# keeps model id 0). CITY 3's dispatch (0x800530C8..DC) knows kinds 0-3 only: its default 'j 0x80053254' now jumps to cave
# K4 (delay slot: at = 4): kind 4 draws ONE lamp glow like kind 2 (0x80053104: 5th arg v1, a0 = s1 set in the delay slot of
# 0x800530D0, a1 / a2 = x / y) at (LX4, LY4) (zero-block words, plugin per city), via 0x800531B0 (jal 0x80042EBC, a3 = 0).
# PS1: pure exe + 2 data words + the count word. CHI_C132=0 = off.
C132_LX4, C132_LX4_GP = 0x80093640, -0x3130
C132_LY4_GP = -0x312C
C132_CAVE, C132_CAVE_END = 0x8008A6A0, 0x8008A6BC


def c132_patches(exe_path):
    if os.environ.get("CHI_C132") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    for a in range(C132_CAVE, C132_CAVE_END, 4):
        if word(a) != 0:
            raise RuntimeError("C132: cave word %08X not zero" % a)
    for a in (C132_LX4, C132_LX4 + 4):
        if word(a) != 0:
            raise RuntimeError("C132: word %08X not free" % a)
    if img[0x8008ADBC - base: 0x8008ADCC - base] != struct.pack("<4I", 4, 0, 0x00010A58, 0) or \
            img[0x80010A58 - base: 0x80010A60 - base] != b"SLIGHT02":
        raise RuntimeError("C132: CITY 3's 5th glow entry is not SLIGHT02")
    src = ["beq a1, at, DO", "sw v1, 0x10(sp)", "j 0x80053254", "nop",
           "DO:", "lw a1, %d(gp)" % C132_LX4_GP, "j 0x800531b0", "lw a2, %d(gp)" % C132_LY4_GP]
    cw = asm(C132_CAVE, src)
    assert C132_CAVE + 4 * len(cw) <= C132_CAVE_END, hex(C132_CAVE + 4 * len(cw))
    out = [(C132_CAVE + 4 * i, 0, w, "C132: glow kind 4 (SLIGHT02) %d" % i) for i, w in enumerate(cw) if w]
    old = asm(0x800530D8, ["j 0x80053254", "nop"])
    new = asm(0x800530D8, ["j %#x" % C132_CAVE, "addiu at, zero, 4"])
    for k in range(2):
        if word(0x800530D8 + 4 * k) != old[k]:
            raise RuntimeError("C132: site %08X" % (0x800530D8 + 4 * k))
        out.append((0x800530D8 + 4 * k, old[k], new[k], "C132: CITY 3 glow dispatch default -> K4 %d" % k))
    return out


# --- C154 corner minimap calibration (Infrastructure 30.10., user: the car shows beside the road on the minimap) ----------
# 0x800563CC (the player's map pixel: col = x_off + z / scale, row = y_off + x / scale, C truncation) is rewritten in place
# (its div-by-zero / overflow traps dropped): with MSZ != 0 (zero-block words MSZ / MBZ / MSX / MBX 0x80093760..6C, the
# plugin writes them from the D2 city's mapcal.bin, minimap_cal.py) col = x_off + (z + MBZ) / MSZ - 1024 and
# row = y_off + (x + MBX) / MSX - 1024: per-axis scale, a positive dividend (floor, no jump at world 0) and a sub-pixel
# offset, so the player sits on the texel corner nearest its road-fitted position (+-0.5 px). MSZ = 0 = Driver 1's formula
# (same results as the original code). Load delays and mflo -> div distances kept. PS1: pure exe + 4 data words per city.
# CHI_C154=0 = off.
C154_MSZ, C154_MSZ_GP = 0x80093760, -0x3010          # MSZ, MBZ, MSX, MBX


def c154_patches(exe_path):
    if os.environ.get("CHI_C154") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    for a in range(C154_MSZ, C154_MSZ + 16, 4):
        if word(a) != 0:
            raise RuntimeError("C154: word %08X not free" % a)
    if word(0x800563CC) != 0x3C020009 or word(0x80056494) != 0xAF8205B4 or word(0x8005649C) != 0x03E00008:
        raise RuntimeError("C154: 0x800563CC is not the minimap pixel routine")
    g = C154_MSZ_GP
    src = ["lui v0, 9", "lw v1, 0x6834(v0)", "lw t0, 0x6888(v0)",
           "sll a0, v1, 1", "addu a0, a0, v1", "sll a0, a0, 3", "lui at, 9", "addiu at, at, -0x4f80", "addu a0, a0, at",
           "sll v0, t0, 1", "addu v0, v0, t0", "sll v1, v0, 5", "addu v0, v0, v1", "sll v0, v0, 2",
           "lui a1, 0xa", "addiu a1, a1, -0x4f5c", "addu v0, v0, a1",
           "lw a2, 0xd0(v0)", "lw a1, 0xc8(v0)", "lw t1, %d(gp)" % g, "lw t2, 0x14(a0)",
           "beq t1, zero, D1", "lw t3, %d(gp)" % (g + 8),
           "lw t4, %d(gp)" % (g + 4), "lw t5, %d(gp)" % (g + 12), "addu a2, a2, t4",
           "div a2, t1", "mflo a2", "addu a1, a1, t5", "addiu a2, a2, -1024",
           "div a1, t3", "mflo a1", "beq zero, zero, DONE", "addiu a1, a1, -1024",
           "D1:", "div a2, t2", "mflo a2", "nop", "nop", "div a1, t2", "mflo a1",
           "DONE:", "lw v0, 0(a0)", "lw v1, 4(a0)", "addu v0, v0, a2", "addu v1, v1, a1",
           "sw v0, 0x5b4(gp)", "jr ra", "sw v1, 0x5b8(gp)"]
    cw = asm(0x800563CC, src, end=0x800564A4)
    return [(0x800563CC + 4 * i, word(0x800563CC + 4 * i), w, "C154: minimap pixel %d" % i)
            for i, w in enumerate(cw) if w != word(0x800563CC + 4 * i)]


# --- C155 (a) sound banks with more than 32 samples (Infrastructure 30.10., Analyst 'C155 music checkup') ---------------------
# Driver 1's LoadSoundBank 0x8004E214 memcpys count x 16 B into its bank's 32-entry table (0x800BCA74 + bank x 0x200): Driver
# 2's Havana night song (song 5, 35 samples) spilled samples 32-34 into bank 3's entries 0-2 (police speech). Now the memcpy
# goes through CLMP (0x8008A3A8, zero tail of C133's cave, seeded: size <= 0x200, then on to memcpy 0x80079DB0), and the
# table loop takes each sample's offset from the bank file itself: entries < 32 get offset + SPU address as before, the XM
# player (bank 2: FUN_80073840(vab, i, address)) gets every sample's address, 32-34 included. Banks with <= 32 samples:
# identical results. The plugin's music-end scan reads the bank's real byte size (entry hook, sx_bank_len). PS1: pure exe.
# CHI_C155A=0 = off.
C155_CLMP, C155_CLMP_END = 0x8008A3A8, 0x8008A3C0


def c155a_patches(exe_path):
    if os.environ.get("CHI_C155A") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    for a in range(C155_CLMP, C155_CLMP_END, 4):
        if word(a) != 0:
            raise RuntimeError("C155: CLMP word %08X not zero" % a)
    if word(0x8004E26C) != asm(0x8004E26C, ["jal 0x80079db0"])[0] or word(0x8004E2B8) != asm(0x8004E2B8, ["blez s4, 0x8004e314"])[0]             or word(0x8004E310) != asm(0x8004E310, ["move v0, s4"])[0] or word(0x8004E2F4) != asm(0x8004E2F4, ["jal 0x80073840"])[0]:
        raise RuntimeError("C155: LoadSoundBank 0x8004E214 is not the expected code")
    clmp = asm(C155_CLMP, ["slti at, a2, 0x201", "bne at, zero, GO", "nop", "addiu a2, zero, 0x200",
                           "GO:", "j 0x80079db0", "nop"], C155_CLMP_END)
    out = [(C155_CLMP + 4 * i, 0, w, "C155: CLMP %d" % i) for i, w in enumerate(clmp) if w]
    out.append((0x8004E26C, word(0x8004E26C), asm(0x8004E26C, ["jal %#x" % C155_CLMP])[0], "C155: bank table memcpy -> CLMP"))
    # s1 = sample data (bank file + 4 + count x 16), s0 = count x 16 + 4, s3 = 0 (0x8004E264), s4 = count, s5 = SPU
    # address, s6 = bank, s7 = bank x 0x200, fp = table base
    loop = ["blez s4, 0x8004e314", "move v0, s4",
            "subu s2, s1, s0", "addiu s2, s2, 4", "addu s0, s7, fp", "move s3, zero",
            "L:", "lw a2, 0(s2)", "slti v1, s3, 32", "addu a2, a2, s5", "beq v1, zero, NT", "addiu v0, zero, 2",
            "sw a2, 0(s0)",
            "NT:", "bne s6, v0, NX", "lw a0, 0x51c(gp)", "jal 0x80073840", "move a1, s3",
            "NX:", "addiu s2, s2, 16", "addiu s0, s0, 16", "addiu s3, s3, 1", "slt v0, s3, s4", "bne v0, zero, L", "nop",
            "move v0, s4"]
    out += rewrite(exe_path, 0x8004E2B8, asm(0x8004E2B8, loop, 0x8004E314), "C155: bank table loop")
    return out


def c155a_seeds():
    return [C155_CLMP]


# --- C150 car-car boxes per car model (Infrastructure 30.10., Analyst 'C150 car-car collision', Polish <lev>.cbx.bin) -----
# Driver 1 gives traffic and cops one car-car box (half 186 x 520, chasing cop 162 x 468); Driver 2 uses each model's colBox
# (pursuers x 14/16) centred on the drawn body. BOXCAVE's exit (c42m OUTB) now continues in CBOX (0x8008A5E4, the tail of
# C122's MAPC cave freed by C153; seeded; a first try at 0x80094000 crashed: that zero run is cleared at boot): the player keeps
# PBX / PBZ and gets its body offset CBXT[0].cz; model 5 (the special) keeps SPBX / SPBZ / SPBO; models 1-4 (cop,
# civilians) take CBXT[model] = {half x, half z, centre z} (int16 x 4 per entry, zero block 0x80093770.., plugin from the
# city's car_cbx(_night).bin; 0 = Driver 1's box), a chasing car (D1 chose 162) x 14/16 with Driver 2's z; the centre moves
# cz along the car's z axis (column 2, as R34's SPBO). PS1: pure exe + a 48-byte table per city / time. CHI_C150=0 = off.
C150_CAVE, C150_CAVE_END = 0x8008A5E4, 0x8008A6A0
# C232 (Infrastructure #58 07.11., user: Rio bus without collision): Driver 1's car-car box has a fixed half height of 90
# (0x80067D80) around each car's ORIGIN; a scaled Driver 2 bus rests with its origin 234 above a low Driver 2 car's (wheel
# y -331 vs -97), so the 3D test 0x80067838 rejected every pair on the y axis (|dy| 234 > 90 + 90) and the car drove into
# the bus. Driver 2's initOBox uses each model's own colBox height. Here: YH = 8 int16 (zero block 0x80093980 = gp-0x2DF0,
# cleared at boot = Driver 1's 90 everywhere), model & 7 index (0 = the player's / left own car, 1-4 traffic, 5 special);
# the plugin fills it from the cosmetics rows' wheel y (rest height). The code sits in c42e's padding 0x80067D90..B0
# (9 words, after its 'j BOXCAVE'); CBOX's exit jumps there. PS1: pure exe + a 16-byte table per level. CHI_C232_EXE=0 off.
C232_ON = os.environ.get("CHI_C232_EXE", "1") != "0"
C232_YH, C232_YH_GP = 0x80093980, 0x80093980 - 0x80096770   # behind C122's MAPC (shorter since C153); K147 after CBOX
C150_ON = os.environ.get("CHI_C150", "1") != "0"
C150_CBXT, C150_CBXT_GP = 0x80093770, -0x3000


def c150_patches(exe_path):
    if not C150_ON:
        return []
    if os.environ.get("CHI_C153") == "0":
        raise RuntimeError("C150: CBOX lives in the MAPC tail that only C153's shorter MAPC leaves free (CHI_C150=0 too)")
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    for a in list(range(C150_CAVE, C150_CAVE_END, 4)) + list(range(C150_CBXT, C150_CBXT + 48, 4)):
        if word(a) != 0:
            raise RuntimeError("C150: word %08X not zero" % a)
    g = C150_CBXT_GP
    src = ["lui t2, 0xa", "addiu t2, t2, -0x4f5c", "lbu v0, 2(t5)", "beq t5, t2, PL",   # C159: physical car pointer
           "sltiu at, v0, 5", "beq at, zero, OUT", "sll at, v0, 3",
           "addu at, at, gp", "lh t3, %d(at)" % g, "lh t4, %d(at)" % (g + 2), "lh v0, %d(at)" % (g + 4),
           "beq t3, zero, OUT", "lw t2, 0x40(a1)",
           "addiu at, zero, 0xa2", "bne t2, at, SET", "sll t2, t3, 3", "subu t2, t2, t3", "sra t3, t2, 3",
           "SET:", "sw t3, 0x40(a1)", "sw t4, 0x44(a1)",
           "OFS:", "beq v0, zero, OUT", "addiu t4, a1, 0x10", "addiu t3, a1, 0x20",
           "L:", "lw t2, 0(t4)", "lw at, 0x20(t4)", "mult t2, v0", "mflo t2", "sra t2, t2, 12", "addu at, at, t2",
           "sw at, 0x20(t4)", "addiu t4, t4, 8", "bne t4, t3, L", "nop",
           "OUT:"] + (["j 0x80067d90", "lbu v0, 2(t5)"] if C232_ON else ["j 0x80067db4", "nop"]) + [   # C232: YHB in c42e's tail
           "PL:", "beq zero, zero, OFS", "lh v0, %d(gp)" % (g + 4)]
    cw = asm(C150_CAVE, src)
    assert C150_CAVE + 4 * len(cw) <= C150_CAVE_END
    return [(C150_CAVE + 4 * i, 0, w, "C150: CBOX %d" % i) for i, w in enumerate(cw) if w]


def c150_seeds():
    return [C150_CAVE]


# --- C155 (b) music voices dry in the Driver 2 cities (Infrastructure 30.10., Analyst 'C155 music checkup') ------------------
# Driver 1 starts the XM music with FUN_8004E398(1) (StartXM: SpuSetReverbVoice(on, voices 16-23)) at 0x80023750 for every
# CITY but 2; Driver 2 plays its music dry (StartXM(gDriver1Music = 0)). In game: spu eon 0xFF0000 in Havana / Las Vegas.
# 0x8002374C (the beq's delay-slot nop) 'lw a0, MAPD2(gp)' and the call's 'addiu a0, zero, 1' -> 'sltiu a0, a0, 1':
# a0 = 1 unless a Driver 2 city runs (MAPD2 0x80093628, C122's flag, plugin) -> no new word, zero-safe (the exe's zero
# block is cleared at boot). Load delay: the jal sits between the load and its use. PS1: pure exe + the city flag.
# CHI_C155B=0 = off.
C155B_ON = os.environ.get("CHI_C155B", "1") != "0"


def c155b_patches(exe_path):
    if not C155B_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    old = asm(0x8002374C, ["nop", "jal 0x8004e398", "addiu a0, zero, 1"])
    if [word(0x8002374C + 4 * k) for k in range(3)] != old or word(0x80023748) != asm(0x80023748, ["beq v1, v0, 0x80023758"])[0]:
        raise RuntimeError("C155: StartXM call site 0x80023750")
    new = asm(0x8002374C, ["lw a0, %d(gp)" % C122_MAPD2_GP, "jal 0x8004e398", "sltiu a0, a0, 1"])
    return [(0x8002374C, old[0], new[0], "C155: MAPD2 for StartXM's reverb flag"),
            (0x80023754, old[2], new[2], "C155: StartXM reverb = !MAPD2 (Driver 2 music dry)")]


# --- C149 player tyre tracks from the player's own car (Infrastructure 30.10., user: Havana mini skid marks far too wide) ----
# Driver 1's tyre-track positions (FUN_800299B8) take the wheel x / z for the PLAYER from cosmetics row 1 (orig 0x8009AF68 =
# the car set's first AI model: a Driver 1 quirk, all its cars are alike), AI cars from their model's row. Since C42M the rows
# live at COS 0x800A0E20 with row 0 = the player's choice: 0x80029A74 'addiu s5, v0, 0xe84' (c42m-relocated) -> 'lw s5,
# SKC(gp)', SKC (zero block 0x800937A4, cleared at boot: no image value) = the plugin's row address every vblank once the exe
# runs: 0x800A0E84 (row 1, Driver 1) or 0x800A0E20 (row 0) while a Driver 2 city runs: the marks follow the D2 car's wheels
# (Havana mini x +-132 instead of the civilian's +-178). The next instruction does not read s5. PS1: exe + one word.
# CHI_C149=0 = off.
C149_SKC, C149_SKC_GP = 0x800937A4, -0x2FCC
C149_ON = os.environ.get("CHI_C149", "1") != "0"


def c149_apply(out):
    if not C149_ON:
        return out
    lw = asm(0x80029A74, ["lw s5, %d(gp)" % C149_SKC_GP])[0]
    hit = [k for k, o in enumerate(out) if o[0] == 0x80029A74]
    if len(hit) != 1 or out[hit[0]][2] != asm(0x80029A74, ["addiu s5, v0, 0xe84"])[0]:
        raise RuntimeError("C149: 0x80029A74 is not c42m's relocated player cosmetics row")
    pc, old, _new, note = out[hit[0]]
    out[hit[0]] = (pc, old, lw, note + " + C149: player row from SKC")
    return out


# --- C147 (a) Las Vegas night player car near-black (Infrastructure 30.10., chi-investigator for Infrastructure) -------------
# The car draw FUN_8003A45C adds a semi-transparent pass (lists +0x20 / +0x28, flag 1) textured from special page
# DAT_800974B4 texture 0 (CLUT 0x80087030[page * 32], tpage 0x80086F30[page] | 0x20). With a BLANK special pair (Las Vegas /
# Rio choice 0, C124) that page never gets a CLUT: the word stays at the loader default 0x043C = VRAM (960, 16), texels of
# area slot 7 (Las Vegas night: area page 12's dark opaque texels -> the whole car near-black; by day a faint wrong
# brightening). Cave K147 (0x8008A678, seeded; from 0x8003A630): when that CLUT word is 0x043C the two passes run without
# the reflection (s0 = 0; C159: skipping them hid the car), else Driver 1's code. PS1: pure exe. CHI_C147A=0 = off.
C147_CAVE, C147_CAVE_END = 0x8008A678, 0x8008A6A0   # after C150's CBOX in the MAPC tail
C147_ON = os.environ.get("CHI_C147A", "1") != "0"



# --- C157 car packs: the car group builder accepts models in mod memory (Infrastructure #4 31.10.) -------------------------
# FUN_8003BDC8 (car polygon groups) treats a model pointer p as missing when (p & 0x0FFFFFFF) > 0x800000 (main RAM only), so
# a car pack's model 0 in guest mod memory (0x9F0A....) built no polygons (wheels only). The limit 0x80 << 16 -> 0xFF0 << 16:
# mod memory (masked 0x0F0.....) passes, -1 (0x0FFFFFFF) is still rejected, main-RAM models unchanged. PS1: the pack lives
# in main RAM there (the limit is irrelevant). CHI_C157_EXE=0 = off.
C157_ON = os.environ.get("CHI_C157_EXE", "1") != "0"


def c157_patches(exe_path):
    if not C157_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    old = asm(0x8003BE04, ["lui v0, 0x80"])[0]
    if word(0x8003BE04) != old or word(0x8003BE00) != asm(0x8003BE00, ["and v1, s2, v1"])[0]:
        raise RuntimeError("C157: FUN_8003BDC8 model pointer check")
    return [(0x8003BE04, old, asm(0x8003BE04, ["lui v0, 0xff0"])[0], "C157: car group builder accepts mod-memory models")]

# C162 (Infrastructure #5 31.10.): Driver 1's stilts-off rule resets the PLAYER's cosmetics row (COS row 0) wheel y to -165
# whenever it is <= -201 (LoadCosmetics' tail FUN_8001BA14 and every GlobalTimeStep 0x8001BC74): Driver 1's cars are -165 and
# STILTS writes -245, so it only ever undid the cheat. A Driver 2 truck / bus / fire engine as the player car (C157 packs:
# wheel y -207..-331) was put back to -165 = the body 42-166 units too low. Now only the exact stilts value -245 is reset
# ('addiu v0, v0, 0xf5' + 'bnez' instead of 'slti v0, v0, -0xc8' + 'beqz'): bit-exact for every Driver 1 row. PS1-native.
C162_ON = os.environ.get("CHI_C162_EXE", "1") != "0"


def c162_patches(exe_path):
    if not C162_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    out = []
    for site, skip in ((0x8001BA9C, 0x8001BAB8), (0x8001BC7C, 0x8001BC98)):
        old = asm(site, ["slti v0, v0, -0xc8", "beq v0, zero, %#x" % skip, "addiu v0, zero, -0xa5"])
        if [word(site), word(site + 4), word(site + 8)] != old:
            raise RuntimeError("C162: stilts reset site %08X" % site)
        new = asm(site, ["addiu v0, v0, 0xf5", "bne v0, zero, %#x" % skip])
        out += [(site, old[0], new[0], "C162: stilts reset only for wheel y -245 (keeps Driver 2 ride heights)"),
                (site + 4, old[1], new[1], "C162: stilts reset only for wheel y -245")]
    return out

# --- C164 / C165: per-model angular response (Driver 2's twistRateY / Z) (Infrastructure #6 31.10.) ---------------------
# FUN_8001F490 (from StepOneCar 0x8001EE74 only) = Driver 2's ConvertTorqueToAngularAcceleration with Driver 1's fixed
# inertia: aacc[i] = aacc[i] * 110 + ((m[i][2] * (m.col2 . aacc) >> 12) * 440 - avel[i] * 128 + 0x800 >> 12), i.e. twistY 110,
# twistZ 550 for every car. Driver 2 reads twistRateY / Z per model (car_cosmetics; cars 224 / 1120, buses 50 / 250, Mini
# 420 / 800). The function is rewritten in place (72 words): twistY = 110 + TWST[model].dy, twistZ - twistY = 440 +
# TWST[model].dz (int16 pairs, model byte car +2 & 7; player = model 0). TWST = 32 B in the zero block 0x800937B0..CF
# (plugin-written in Driver 2 cities; zero = Driver 1's constants exactly, so an all-zero table / D1 city = bit-exact
# Driver 1). PS1-native (the table is data). CHI_C165_EXE=0: off.
C165_ON = os.environ.get("CHI_C165_EXE", "1") != "0"
C165_TWST_GP = 0x800937B0 - 0x80096770          # -0x2FC0


def c165_patches(exe_path):
    if not C165_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    fn, end = 0x8001F490, 0x8001F5B0
    if word(fn) != asm(fn, ["lh v1, 8(a0)"])[0] or word(0x8001F4F4) != asm(0x8001F4F4, ["sll v0, v1, 3"])[0] \
            or word(0x8001F5A8) != asm(0x8001F5A8, ["jr ra"])[0]:
        raise RuntimeError("C165: FUN_8001F490 not Driver 1's")
    g = C165_TWST_GP
    src = ["lbu t5, 2(a0)", "lh v1, 8(a0)", "lw v0, 0x50(a1)", "andi t5, t5, 7",
           "mult v1, v0", "sll t5, t5, 2", "addu t5, t5, gp",
           "lh t6, %d(t5)" % g, "lh t5, %d(t5)" % (g + 2),
           "lh v1, 0xe(a0)", "mflo t2", "lw v0, 0x54(a1)", "addiu t6, t6, 110",
           "mult v1, v0", "lh v1, 0x14(a0)", "mflo t1", "lw v0, 0x58(a1)", "addiu t5, t5, 440",
           "mult v1, v0",
           "addiu t0, zero, 2", "addiu t3, zero, 1", "addiu a2, a1, 8", "addiu a3, a0, 8", "addiu a0, a0, 0xc",
           "addu v0, t2, t1", "mflo v1", "addu t1, v0, v1", "addiu v1, t1, 0x800", "sra v1, v1, 0xc",
           "mult v1, t5", "nop", "mflo t1",                                   # t1 = (m.col2 . aacc) * (twistZ - twistY)
           "LOOP:",
           "lh v0, 8(a0)", "nop", "mult v0, t1",
           "lw v0, 0x50(a2)", "lw t7, 0x40(a2)", "mflo t4", "sll t7, t7, 7", "subu t4, t4, t7",
           "mult v0, t6",                                                     # aacc[i] * twistY
           "addiu t4, t4, 0x800", "sra t4, t4, 0xc", "mflo v1", "addu v1, v1, t4", "sw v1, 0x50(a2)",
           "lw v0, 0x60(a1)", "nop", "bne v0, t3, SKIP", "nop",
           "lw v0, 0x40(a2)", "nop", "bgez v0, POS", "nop", "addiu v0, v0, 7",
           "POS:", "sra v0, v0, 3", "subu v0, v1, v0", "sw v0, 0x50(a2)",
           "SKIP:", "addiu a0, a0, -6", "lw v0, 0x50(a2)", "addiu t0, t0, -1", "sw v0, 0x68(a3)",
           "lw v0, 0x30(a2)", "addiu a2, a2, -4", "sw v0, 0x58(a3)",
           "bgez t0, LOOP", "addiu a3, a3, -4",
           "jr ra", "nop"]
    code = asm(fn, src)
    n = (end - fn) // 4
    if len(code) > n:
        raise RuntimeError("C165: %d words > %d" % (len(code), n))
    code += [0] * (n - len(code))
    return [(fn + 4 * k, word(fn + 4 * k), w, "C165: per-model twist (FUN_8001F490 word %d)" % k)
            for k, w in enumerate(code) if word(fn + 4 * k) != w]


# --- C168: per-model car-vs-building box for AI cars (Infrastructure #6 01.11.; Polish 'C168 hitbox audit') --------------
# Driver 1's scenery test FUN_8003FF0C used one box for every AI car: half x 169 (138 for a chasing cop, car +0x12E == 1) x
# half z 520 (the player: PBS / PBZ since C42E). Driver 2 buses / limos / fire engines (half length 800-1060) clipped
# 280-540 into walls, the Havana Mini (277) stopped ~240 short. SBOX (cave after C167's, same zero run): AI models 1-4 ->
# CBXT[model] (0x80093770, half x / half z = Driver 2 colBox x 1.32, plugin-written in Driver 2 cities), model 5 (the
# special) -> SPBX / SPBZ (0x800933AC / B0); a chasing cop keeps Driver 1's narrowing (x 13 / 16 ~ 138 / 169); zero words
# (Driver 1 cities, older plugins) = Driver 1's box exactly. PS1-native (the tables are data). CHI_C168_EXE=0: off.
C168_ON = os.environ.get("CHI_C168_EXE", "1") != "0"
# C183 (Infrastructure #9 02.11.): the C167 / C168 / C170 caves first sat in 0x80086900..0x80086BC0 = Driver 1's Survival /
# Trail Blazer high-score tables (0x800868EC / 0x800869DC, built as KUSEG 'lui 8' by 0x8006E494 / E6AC / E8B0 and copied
# whole by the memcard save / Hi-Scores load): a ranked score or a card load overwrote cave code. Moved into a dead libc
# printf family in .text, 0x8007B638..0x8007B9F8 (no call / jump / pointer / jump-table reference in any mirror from the
# exe or the FRONTEND / MCARD / IVIEW / CRED overlays; its jump table 0x80011E40 unused; scratch c181c/refscan.py). The old
# ranges stay in C183_OLD for the plugin's card sanitizer (driver_chicago.c score_sanitize).
C183_BASE, C183_END = 0x8007B638, 0x8007B9F8
C183_OLD = {"C167": 0x80086900, "C168": 0x800869A0, "C170": 0x80086A60}
C168_SBOX, C168_SBOX_END = 0x8007B6E0, 0x8007B7A0


def c168_code():
    g = lambda a: a - 0x80096770
    return ["SBOX:",
            "lbu v1, 0x12e(s2)", "addiu v0, zero, 0x208", "xori v1, v1, 1",
            "bne v1, zero, SA", "addiu a1, zero, 0xa9", "addiu a1, zero, 0x8a",
            "SA:", "beq t5, zero, SB", "nop", "move a1, t5", "jr ra", "move v0, t6",
            "SB:", "lbu t7, 0(s2)", "lbu t8, 2(s2)", "beq t7, zero, SR", "addiu t9, t8, -1",
            "sltiu t9, t9, 4", "beq t9, zero, S5", "sll t9, t8, 3",
            "addu t9, t9, gp", "lh t7, %d(t9)" % g(0x80093770), "lh t8, %d(t9)" % g(0x80093772),
            "j SC", "nop",
            "S5:", "addiu t9, t8, -5", "bne t9, zero, SR", "nop",
            "lh t7, %d(gp)" % g(0x800933AC), "lh t8, %d(gp)" % g(0x800933B0),
            "SC:", "blez t7, SR", "nop", "blez t8, SR", "nop",
            "move v0, t8", "bne v1, zero, SR", "move a1, t7",
            "sll t9, t7, 3", "sll a1, t7, 2", "addu a1, a1, t9", "addu a1, a1, t7", "sra a1, a1, 4",
            "SR:", "jr ra", "nop"]


def c183_check(word):
    """C183: the cave block must still be the original dead printf code (its first / last words)."""
    if word(C183_BASE) != 0xAFA40000 or word(0x8007B9F0) != 0x03E00008:
        raise RuntimeError("C183: unexpected words at %08X / 8007B9F0: %08X %08X" % (C183_BASE, word(C183_BASE), word(0x8007B9F0)))


# C183 audit (Infrastructure #9 02.11., scratch c181c/refscan.py): the AI car draw FUN_80014A8C collects the distances of up
# to 25 near cars (< 27000) into a 25-word scratch array 0x8009784C (insertion sort, draw order); entries 13..24 =
# 0x80097880..0x800978AF hold project gp words (D2_PLANES, SEA_LEVEL, CHICAGO_FLAG, S4, C3, LOOK_CITY, MAP_CLUT, DROWN_RANGE
# ...), overwritten whenever 14+ cars are near (dense traffic, Nightmare chasers). The array moves to 0x80093B60..0x80093BC4
# (zero block, zero in every RAM dump, far above the deepest interrupt-stack use 0x80093FC0; cleared at boot / after FMVs,
# fine for scratch): its two base loads (s7 at 0x80014ABC, t5 at 0x80014BB4; every access is relative to them).
# CHI_C183_ARRAY=0: Driver 1's place.
C183_ARRAY = 0x80093B60


def c183_patches(exe_path):
    if os.environ.get("CHI_C183_ARRAY") == "0":
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    out = []
    for pc, reg in ((0x80014ABC, "s7"), (0x80014BB4, "t5")):
        old = asm(pc, ["addiu %s, v0, 0x784c" % reg])[0]
        if word(pc) != old or word(pc - 8 if pc == 0x80014ABC else pc - 8) != asm(pc - 8, ["lui v0, 9"])[0]:
            raise RuntimeError("C183: unexpected words at %08X" % pc)
        out.append((pc, old, asm(pc, ["addiu %s, v0, %#x" % (reg, C183_ARRAY & 0xFFFF)])[0], "C183: near-car distance array -> %08X" % C183_ARRAY))
    return out


def c168_patches(exe_path):
    if not C168_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    c183_check(word)
    code = asm(C168_SBOX, c168_code())
    assert C168_SBOX + 4 * len(code) <= C168_SBOX_END, len(code)
    return [(C168_SBOX + 4 * k, word(C168_SBOX + 4 * k), w, "C168 scenery box cave %d" % k) for k, w in enumerate(code)]


# --- C167: menu move sound for the cheats screen and the car list's page turns (Infrastructure #6 31.10.) ----------------
# Driver 1's menu cursor sound = FUN_8004D6B0(0, 0, 0, *0x80096C94, 0x1000) (FRONTEND row handler 0x801C26E4 on a move,
# SPU key-on 0x01010 pitch 0x800). Driver 1's cheats screen (FRONTEND 0x801C7200 / 0x801C72B8, its own down / up code)
# never plays it, and the plugin's car-list page turn is no cursor move. Cave (zero run 0x800868DC..0x80086BC4: no lui
# reference, zero in 300 RAM dumps of every mode; seeded): MSNDC = the sound, then a0 = cursor 0x801D2E48 (replaces the
# cheats screen's 'lw a0, 0x2e48(s0)' at both sites: jal MSNDC); MSNDF = the sound when the flag word MSNDW 0x800937D0
# (zero block, plugin-set) is set (cleared), then j 0x801C19C4 (the Day/Night loop's per-frame call 0x801C4B70: jal MSNDF).
# The FRONTEND words are written by the plugin at runtime (only over Driver 1's words; host-only, M8: FRONTEND disc patch).
C167_ON = os.environ.get("CHI_C167_EXE", "1") != "0"
C167_CAVE, C167_CAVE_END = 0x8007B638, 0x8007B6E0   # C183: was 0x80086900 (score table)
C167_FLAG = 0x800937D0


def c167_code():
    snd = ["addiu sp, sp, -24", "sw ra, 20(sp)", "move a0, zero", "move a1, zero", "move a2, zero",
           "lui v0, 9", "lw a3, 0x6c94(v0)", "addiu v0, zero, 0x1000", "sw v0, 16(sp)",
           "jal 0x8004d6b0", "nop"]
    return (["MSNDC:"] + snd + ["lui a0, 0x1d", "lw a0, 0x2e48(a0)", "lw ra, 20(sp)", "nop", "jr ra", "addiu sp, sp, 24",
             "MSNDF:", "lui v0, 0x8009", "lw v1, 0x37d0(v0)", "nop", "beq v1, zero, MGO", "nop", "sw zero, 0x37d0(v0)"]
            + snd + ["lw ra, 20(sp)", "nop", "addiu sp, sp, 24",
                     "MGO:", "j 0x801c19c4", "nop"])


def c167_patches(exe_path):
    if not C167_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    c183_check(word)
    code = asm(C167_CAVE, c167_code())
    assert C167_CAVE + 4 * len(code) <= C167_CAVE_END, len(code)
    return [(C167_CAVE + 4 * k, word(C167_CAVE + 4 * k), w, "C167 menu sound cave %d" % k) for k, w in enumerate(code)]


# --- C170 LOW POLY / C171 NOCLIP cheats (Infrastructure #7 01.11.) ------------------------------------------------------
# Words (zero block, plugin cheats menu page 3; zero = Driver 1 bit-exact): LOWP 0x800937D4, NOCL 0x800937D8.
# C170 LOW POLY: the car draw FUN_8003A698 takes Driver 1's far-car branch (0x8003AB44: the model's low model through
# FUN_8002E230, no wheels / shadow / damage smoke, as Driver 1 draws a distant car) for every car whose low model pointer
# (LOWM) is set: 0x8003AAE8 'beqz s2, 0x8003abac' -> j LPCV. Car 0x17 and cars without a low model keep the normal path;
# the player (s2 = 0) keeps PlayerCarFX (lights / exhaust) and the cockpit view (0x80096874 == 1) stays the normal path.
# C171 NOCLIP: CheckScenaryCollisions (0x8004AD94) already skips the player (a0 = 0) when 0x80096798 != 0; the test
# becomes 0x80096798 | NOCL (0x8004ADEC..0x8004AE00 rewritten in place, same exit). Cars, road height, water stay.
# NOCL is replay header bit 10 (pack / unpack / attract-demo reset caves next to C106's, which they replace) and turns
# high scores off like Driver 1's cheats (score check tail -> SCCV). All caves in C168's zero run after SBOX (seeded).
C170_ON = os.environ.get("CHI_C170_EXE", "1") != "0"
C171_ON = os.environ.get("CHI_C171_EXE", "1") != "0"
C170_LOWP, C171_NOCL = 0x800937D4, 0x800937D8
C170_CAVE, C170_CAVE_END = 0x8007B7A0, 0x8007B9F8   # C183: was 0x80086A60 (score table)
_GP = 0x80096770


def c170_code(lowm):
    g = lambda a: "%d(gp)" % (a - _GP)
    return ["LPCV:",
            "lw v1, " + g(C170_LOWP), "beq s2, v0, LPN", "nop",           # v0 = 0x17 (delay slot of the j)
            "beq v1, zero, LPN", "sll v1, s3, 2",
            "lui at, %#x" % (lowm >> 16), "addu at, at, v1", "lw v1, %#x(at)" % (lowm & 0xFFFF), "nop",
            "beq v1, zero, LPN", "nop",
            "bne s2, zero, LPLOW", "nop",
            "lw v1, " + g(0x80096874), "addiu at, zero, 1", "beq v1, at, LPN", "nop",
            "move a0, s1", "jal 0x8003b994", "move a1, s2",
            "LPLOW:", "j 0x8003ab44", "lui v0, 0xa",
            "LPN:", "bne s2, zero, LPAI", "nop", "j 0x8003abac", "nop",
            "LPAI:", "j 0x8003aaf0", "addiu v0, zero, 0x17"]


def c171_code():
    g = lambda a: "%d(gp)" % (a - _GP)
    return ["NCPK:",                                                          # pack: HELL bit 9 + NOCL bit 10 -> t1
            "lw t6, %d(gp)" % C99_HELL_GP, "lw t7, " + g(C171_NOCL), "sltu t6, zero, t6", "sll t6, t6, 9",
            "sltu t7, zero, t7", "sll t7, t7, 10", "or t6, t6, t7", "j %#x" % C88_PACK_B, "or t1, t1, t6",
            "NCUN:",                                                          # unpack: header -> HELL / NOCL, then the pack
            "lw v1, %d(gp)" % C88_HDR_GP, "nop", "andi v0, v1, 0x400", "sw v0, " + g(C171_NOCL),
            "andi v1, v1, 0x200", "j 0x80024f1c", "sw v1, %d(gp)" % C99_HELL_GP,
            "NCDM:",                                                          # attract-demo reset
            "sw zero, 0x7170(gp)", "sw zero, " + g(C171_NOCL), "j %#x" % (0x80024D0C + 4 * 10), "sw zero, %d(gp)" % C99_HELL_GP,
            "SCCV:",                                                          # high scores: | NOCL (t0 loaded in the j's delay slot)
            "nop", "or v1, v1, t0", "beq v1, zero, SCGO", "addiu a0, sp, 0x10", "j 0x8006ca80", "nop",
            "SCGO:", "j 0x8006ca3c", "nop"]


C157B_ON = os.environ.get("CHI_C157B_EXE", "1") != "0"
C157B_COPF, C157B_COPP = 0x800937DC, 0x800937E0


def c157b_code():
    g = lambda a: "%d(gp)" % (a - _GP)
    return ["COPCV:",                                                         # cop light bar word: the player's COPP if set
            "lw t1, %d(gp)" % C42L_COPW_GP, "lw t2, " + g(C157B_COPP), "bne s6, zero, CR", "nop",
            "beq t2, zero, CR", "nop", "move t1, t2",
            "CR:", "jr ra", "nop"]


# C174 (Infrastructure #7 01.11.) weather skies: SKYO (0x800937E4, plugin: 0x100 | sky, 0 = Driver 1's choice) replaces LoadSky's
# computed sky number (gp+0xD7C) right before it is used; FILP (0x800937E8, plugin: guest address of a per-sky fill colour table
# {r, g, b, 0} from the package's sky map, 0 = Driver 1's 13-entry table 0x8008AA58) moves the dome fill table for LoadSky
# (0x8004EED8 lui / addiu -> jal SKYCV) and DrawSkyDome's rain re-tint (0x800502D8 -> jal FILCV). The moved table's first 13
# entries are Driver 1's values (checked at package time): skies 0..12 stay bit-exact; skies >= 13 get their zenith colour
# instead of the bytes after the old table. CHI_C174_EXE=0: off.
C174_ON = os.environ.get("CHI_C174_EXE", "1") != "0"
C174_SKYO, C174_FILP = 0x800937E4, 0x800937E8


def c174_code():
    g = lambda a: "%d(gp)" % (a - _GP)
    return ["SKYCV:",
            "lw v0, " + g(C174_SKYO), "nop", "beq v0, zero, SK1", "andi v0, v0, 0xff", "sw v0, 0xd7c(gp)",
            "SK1:", "lw v1, " + g(C174_FILP), "nop", "bne v1, zero, SK2", "nop", "lui v1, 0x8009", "addiu v1, v1, -0x55a8",
            "SK2:", "jr ra", "nop",
            "FILCV:",
            "lw v0, " + g(C174_FILP), "nop", "bne v0, zero, FL2", "nop", "lui v0, 0x8009", "addiu v0, v0, -0x55a8",
            "FL2:", "jr ra", "nop"]


def c170_labels():
    lab, pc = {}, C170_CAVE
    for ln in (c170_code(0) if C170_ON else []) + (c171_code() if C171_ON else []) + (c157b_code() if C157B_ON else [])             + (c174_code() if C174_ON else []):
        if ln.endswith(":"): lab[ln[:-1]] = pc
        else: pc += 4
    return lab


def c170_seeds():
    lab = c170_labels()
    return [lab[k] for k in ("LPCV", "NCPK", "NCUN", "NCDM", "SCCV", "COPCV", "SKYCV", "FILCV") if k in lab]


def c170_patches(exe_path):
    if not (C170_ON or C171_ON or C157B_ON or C174_ON):
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    lowm = 0x800A1AE0 if os.environ.get("CHI_C42M") == "0" else C42M_LOWM
    src = (c170_code(lowm) if C170_ON else []) + (c171_code() if C171_ON else []) + (c157b_code() if C157B_ON else [])         + (c174_code() if C174_ON else [])
    code = asm(C170_CAVE, src)
    assert C170_CAVE + 4 * len(code) <= C170_CAVE_END, len(code)
    c183_check(word)
    out = [(C170_CAVE + 4 * k, word(C170_CAVE + 4 * k), w, "C170/C171 cave %d" % k) for k, w in enumerate(code)]
    lab = c170_labels()
    if C170_ON:
        old = asm(0x8003AAE8, ["beq s2, zero, 0x8003abac", "addiu v0, zero, 0x17"])
        if [word(0x8003AAE8), word(0x8003AAEC)] != old:
            raise RuntimeError("C170: unexpected car draw words at 0x8003AAE8")
        out.append((0x8003AAE8, old[0], asm(0x8003AAE8, ["j %#x" % lab["LPCV"]])[0], "C170: car draw -> LPCV"))
    if C171_ON:
        old = asm(0x8004ADEC, ["nop", "bne t7, zero, 0x8004ae0c", "lui v0, 0xc", "lui v0, 9", "lw v0, 0x6798(v0)", "nop"])
        new = asm(0x8004ADEC, ["lw at, %d(gp)" % (C171_NOCL - _GP), "bne t7, zero, 0x8004ae0c", "lui v0, 0xc",
                               "lw v0, 0x28(gp)", "nop", "or v0, v0, at"])
        for k in range(len(old)):
            if word(0x8004ADEC + 4 * k) != old[k]:
                raise RuntimeError("C171: unexpected word at %08X" % (0x8004ADEC + 4 * k))
        out += [(0x8004ADEC + 4 * k, old[k], new[k], "C171: noclip player scenery test %d" % k) for k in range(len(old)) if old[k] != new[k]]
    if C157B_ON:   # player cop car flag 0x80096840 starts from COPF (0x8002360C: 'move a3, zero')
        old = asm(0x80023610, ["move a3, zero"])[0]
        if word(0x80023610) != old:
            raise RuntimeError("C157b: unexpected word at 0x80023610")
        out.append((0x80023610, old, asm(0x80023610, ["lw a3, %d(gp)" % (C157B_COPF - _GP)])[0], "C157b: 0x80096840 from COPF"))
    if C174_ON:
        o1 = asm(0x8004EED8, ["lui v1, 9", "addiu v1, v1, -0x55a8"])
        o2 = asm(0x800502D8, ["addiu v0, v0, -0x55a8"])[0]
        if [word(0x8004EED8), word(0x8004EEDC)] != o1 or word(0x800502D8) != o2:
            raise RuntimeError("C174: unexpected LoadSky / DrawSkyDome words")
        n1 = asm(0x8004EED8, ["jal %#x" % lab["SKYCV"], "nop"])
        out += [(0x8004EED8, o1[0], n1[0], "C174: LoadSky sky / fill table -> SKYCV"), (0x8004EEDC, o1[1], n1[1], "C174: (delay)")]
        out.append((0x800502D8, o2, asm(0x800502D8, ["jal %#x" % lab["FILCV"]])[0], "C174: DrawSkyDome fill table -> FILCV"))
    return out


def c147a_patches(exe_path):
    if not C147_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    for a in range(C147_CAVE, C147_CAVE_END, 4):
        if word(a) != 0:
            raise RuntimeError("C147: cave word %08X not zero" % a)
    old = asm(0x8003A630, ["addiu s0, zero, 1", "sw zero, 0x10(sp)"])
    if [word(0x8003A630), word(0x8003A634)] != old or word(0x8003A66C) != asm(0x8003A66C, ["lui v1, 9"])[0]:
        raise RuntimeError("C147: FUN_8003A45C semi pass site")
    # C159 (user 'd2 cities 9': no player car in Las Vegas / Rio): lists +0x20 / +0x28 are the car's main textured polygons;
    # with s0 = 1 (param_6) FUN_8003DF94 emits an extra reflection prim from page texture 0 BEFORE each body prim, it does
    # not replace it. Skipping both calls (the first K147) dropped the whole body of a blank-pair car. Now an unloaded page
    # (CLUT 0x043C) only turns the reflection off (s0 = 0): the body draws, without the garbage reflection (C147 a).
    src = ["lhu at, 0x2e(sp)", "addiu s0, zero, 1", "addiu v0, zero, 0x43c", "bne at, v0, GO", "sw zero, 0x10(sp)",
           "move s0, zero", "GO:", "j 0x8003a638", "nop"]
    cw = asm(C147_CAVE, src, C147_CAVE_END)
    out = [(C147_CAVE + 4 * i, 0, w, "C147: K147 %d" % i) for i, w in enumerate(cw) if w]
    new = asm(0x8003A630, ["j %#x" % C147_CAVE, "nop"])
    out += [(0x8003A630 + 4 * k, old[k], new[k], "C147: car semi pass -> K147 %d" % k) for k in range(2)]
    return out


# --- C109 libgpu GPU-timeout limit (Infrastructure 27.10., Strategy go: A) ------------------------------------------------
# libgpu's wait helper FUN_764C4 ends a GPU wait after VSync(-1) passes the deadline (+240 vblanks) or after 0xF0000
# iterations. Inside the interrupt handler VSync does not advance, so a queued StoreImage whose 'ready to send VRAM'
# never came spun ~1M iterations (seconds) and the 4 s freeze watchdog ended the game. Normal play never iterates there
# (runner gpuwait: peak 1 iteration in 6000 samples, Miami / Chicago, Nightmare + Extra draw); 0x10000 = libgpu's own
# 'GPU timeout' recovery (queue + GPU command buffer reset, logged as tty: GPU timeout) after well under a second.
C109_TIMEOUT = [(0x80076508, 0x3C02000F, 0x3C020001, "C109: libgpu GPU-timeout iteration limit 0xF0000 -> 0x10000")]


# --- C175 thunder (Infrastructure #7 01.11.; user: Driver 2's thunder in every rain map, timed to Driver 1's lightning) -------
# Driver 2 (REDRIVER2 debris.c): every lightning frame RequestThunder() arms ThunderTimer = distance >> 8, DoThunder() counts it
# down and plays SFX bank sample 8 (VOICES2 lump 1, 7,488 B at 5000 Hz). Here the plugin keeps that timer (lightning counter
# 0x80096AAC < 0 = a burst; host, M8: guest) and sets THPLAY (0x800937F0); FUN_8002360C's rain-only call of Driver 1's
# lightning FUN_8004A654 (0x80023CC8) -> THCV (12 words in C106's pack / unpack caves, dead since C171's NCPK / NCUN; seeded):
# THPLAY = the pitch (plugin: 3072..5119 as Driver 2) -> clear it and Driver 1's one-shot FUN_8004D6B0(-1 = a free channel,
# bank 0, sample 31, the SFX volume 0x80096C94, that pitch) plays the thunder (the plugin's sample in bank 0 entry 31; ra kept in THRA 0x800937F4); then on
# to the lightning (THPLAY cleared in the jump's delay slot). THPLAY 0 = classic
# Driver 1 + one jump. A first version kept the timer in two 'free' zero runs (0x80086874 / 0x8008EA6C) that are lookup-table
# data: the boot crashed (FAIL-FAST dispatch 0x30303030). CHI_C175_EXE=0: off.
C175_ON = os.environ.get("CHI_C175_EXE", "1") != "0"
C175_CAVE, C175_CAVE_END = 0x80094798, 0x800947C8   # after C102's cave (ends 0x80094798); 0x800947C8 is data
C175_THPLAY, C175_THRA = 0x800937F0, 0x800937F4


def c175_patches(exe_path):
    if not C175_ON or not C171_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    g = lambda a: "%d(gp)" % (a - 0x80096770)
    code = asm(C175_CAVE, ["lw v0, " + g(C175_THPLAY), "lw a3, 0x524(gp)", "beq v0, zero, G", "sw ra, " + g(C175_THRA),
                           "sw v0, 16(sp)", "addiu a0, zero, -1", "move a1, zero", "jal 0x8004d6b0", "addiu a2, zero, 31",
                           "lw ra, " + g(C175_THRA),
                           "G:", "j 0x8004a654", "sw zero, " + g(C175_THPLAY)])
    assert C175_CAVE + 4 * len(code) <= C175_CAVE_END, len(code)
    out = []
    for k, w in enumerate(code):
        if word(C175_CAVE + 4 * k) != 0:
            raise RuntimeError("C175: cave word %08X not zero" % (C175_CAVE + 4 * k))
        out.append((C175_CAVE + 4 * k, 0, w, "C175 thunder cave %d" % k))
    old = asm(0x80023CC8, ["jal 0x8004a654"])[0]
    if word(0x80023CC8) != old:
        raise RuntimeError("C175: unexpected word at 0x80023CC8")
    out.append((0x80023CC8, old, asm(0x80023CC8, ["jal %#x" % C175_CAVE])[0], "C175: rain lightning -> THCV"))
    return out


# C180 PING PONG (Infrastructure #8 01.11., user: car-car hits sling the cars apart). GlobalTimeStep's car-car response
# 0x8001C96C..0x8001C9F8 (36 words: impulse = depth x 0xC000 + closing x 9 / 4, cap 0x96000, x normal >> 3 x (fp >> 3) >> 6)
# is rewritten in place without its load-delay nops: x / z impulse with ((fp >> 3) x (16 + PPM)) >> 4, PPM (0x800937F8, zero
# block, plugin = the cheat's factor - 16 in 1/16) -> PPM 0 = Driver 1 exactly (x 16 >> 4); the VERTICAL part keeps Driver 1's
# fp >> 3 (a scaled one pushed cars through the road: runner c180_pingpong 3x / 4x); the yaw kick follows the impulse.
# a0 / a1 now end shifted (dead after the block: the decompile has no later use of the raw products).
# Both cars, every pair (player / traffic / cops / specials). Replay / score bits: plugin (host, M8 list: no exe space).
C180_ON = os.environ.get("CHI_C180_EXE", "1") != "0"
C180_PPM = 0x800937F8
C180_ORIG = ["sll v0, s2, 3", "addu v0, v0, s2", "bgez v0, 0x8001c980", "nop", "addiu v0, v0, 3", "sra v0, v0, 2",
             "addu fp, fp, v0", "lui v0, 9", "ori v0, v0, 0x6000", "slt v0, v0, fp", "beq v0, zero, 0x8001c9a4", "nop",
             "lui fp, 9", "ori fp, fp, 0x6000", "lw v0, 0x50(sp)", "sra v1, fp, 3", "sra v0, v0, 3", "mult v0, v1",
             "lw v0, 0x54(sp)", "mflo a1", "sra v0, v0, 3", "nop", "mult v0, v1", "lw v0, 0x58(sp)", "mflo a0",
             "sra v0, v0, 3", "nop", "mult v0, v1", "addiu t2, zero, 1", "move a2, t2", "sra v0, a1, 6",
             "sw v0, 0x50(sp)", "sra v0, a0, 6", "sw v0, 0x54(sp)", "mflo v1", "sra v0, v1, 6"]


def c180_patches(exe_path):
    if not C180_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    at0 = 0x8001C96C
    old = asm(at0, C180_ORIG)
    assert len(old) == 36
    for k, w in enumerate(old):
        if word(at0 + 4 * k) != w:
            raise RuntimeError("C180: unexpected word at %08X" % (at0 + 4 * k))
    g = "%d(gp)" % (C180_PPM - 0x80096770)
    new = asm(at0, ["sll v0, s2, 3", "addu v0, v0, s2", "bgez v0, L1", "lui at, 9", "addiu v0, v0, 3",
                    "L1:", "sra v0, v0, 2", "addu fp, fp, v0", "lw v1, " + g, "ori at, at, 0x6000", "slt v0, at, fp",
                    "beq v0, zero, L2", "addiu v1, v1, 16", "move fp, at",
                    "L2:", "sra at, fp, 3", "mult at, v1", "lw v0, 0x50(sp)", "mflo v1"]
                   + (["jal %#x" % (C197_FLCV if C197_ON else C193_FLCV), "sra v0, v0, 3"] if C193_ON
                      else ["sra v0, v0, 3", "sra v1, v1, 4"]) +
                   ["mult v0, v1", "lw v0, 0x54(sp)", "mflo a1", "sra v0, v0, 3", "sra a1, a1, 6", "mult v0, at",
                    "sw a1, 0x50(sp)", "lw v0, 0x58(sp)", "mflo a0", "sra v0, v0, 3", "sra a0, a0, 6", "mult v0, v1",
                    "sw a0, 0x54(sp)", "addiu t2, zero, 1", "move a2, t2", "mflo v1", "sra v0, v1, 6"])
    assert len(new) == 36, len(new)
    out = [(at0 + 4 * k, old[k], new[k], "C180: ping pong impulse %d" % k) for k in range(36) if old[k] != new[k]]
    if C193_ON and not (C252_ON and C197_ON):   # C252: FLCV is dead with C197 (FLCV2 / 3 called): its words hold the C190 table
        if word(C190_CAVE) != 0x3C020009 or word(C190_CAVE_END - 4) != 0x27BD0018:
            raise RuntimeError("C193: cave 0x80076794 is not the dead libc function any more")
        fl = asm(C193_FLCV, c193_code())
        assert C193_FLCV + 4 * len(fl) <= C190_CAVE_END
        out += [(C193_FLCV + 4 * k, word(C193_FLCV + 4 * k), w, "C193 sling floor %d" % k) for k, w in enumerate(fl)]
    return out


# C193 (Infrastructure #16 03.11., user probe 25: 'Ping pong must sling on ANY contact, any side / angle'): Driver 1's car-car
# impulse is depth x 0xC000 + closing speed x 9 / 4, so a side swipe / slow touch gives a small impulse and 2x of small stays
# small. FLCV (8 words at the end of the C190 cave, after its table) gives the HORIZONTAL part a floor while Ping pong is on:
# S = (U x (16 + PPM)) >> 4, then S = max(S, PPF) unsigned (PPF 0x80093808, zero block, plugin = the floor while PPM != 0;
# 0 = no floor: S unsigned < 0 never, Driver 1 exact; a negative S (separating) keeps its value). The vertical part and the
# yaw kick use Driver 1's U / the floored S as before. 'mflo v1; sra v0, 3; sra v1, 4; mult v0, v1' became 'mflo v1; jal FLCV;
# sra v0, 3 (delay); mult v0, v1' (t2 / a2 are written later in the block: free here; GlobalTimeStep saves ra). CHI_C193_EXE=0.
C193_ON = os.environ.get("CHI_C193_EXE", "1") != "0"   # default on since the shared window 03.11. (candidate 28)
C193_PPF = 0x80093808
C193_FLCV = 0x80076870


def c193_code():
    return ["lw t2, %d(gp)" % (C193_PPF - 0x80096770), "sra v1, v1, 4", "sltu a2, v1, t2", "subu t2, t2, v1",
            "subu a2, zero, a2", "and t2, t2, a2", "jr ra", "addu v1, v1, t2"]


# C197 (Infrastructure #18 03.11., user probe 29: 'Ping pong 10 times stronger', no falling through roads / buildings / out of
# the world). Guest only (PS1-native; no host word): (1) FLCV2 (cave = the rest of the dead printf block after C181S4's SWIN,
# 0x8007B998.., free per the C183 / C181S4 audit) replaces C193's FLCV as the C180 block's call: v1 in = U x (16 + PPM), out =
# the horizontal sling S. PPM 0 -> v1 >> 4 = Driver 1 exact; a negative S (separating) keeps C180's value; else S = K x
# (v1 >> 4) (K 10: 10x the 2x cheat), at least FLOOR (10x C193's 0x18000) and at most CAP (the per-contact velocity change
# 8 S x normal is bounded: no in-frame flight far past the post-physics speed cap = anti-tunnelling for car-car pairs).
# PPF (C193's host word) is no longer read. (2) FUN_80014F28 (once per frame after physics: CheckScenaryCollisions for AI
# cars, Driver 1: only records with byte +2 == 1 or +5 set) checks EVERY AI car in use while PPM != 0, so a flung traffic car
# hits buildings / walls instead of passing into them (in place: its load-delay nops). CHI_C197_EXE=0 = off (default on since the
# shared window 03.11.); CHI_C197_K / _FLOOR / _CAP tune the constants.
C197_ON = os.environ.get("CHI_C197_EXE", "1") != "0"   # default on since the shared window 03.11. (candidate 30)
C197_FLCV, C197_END = 0x8007B998, 0x8007B9F0
# C252 (Infrastructure #64 08.11., user probe 44: 'PING PONG ULTRA = ping pong at double intensity', 'ULTRA SPEED = super speed at
# double speed', both mutually exclusive with their base cheat in game memory). Exe group c252 (CHI_C252_EXE):
# (1) FLCV3 replaces FLCV2 (23 words: 0x8007B998..0x8007B9F4, the dead printf block's tail incl. its final jr ra / delay slot,
#     free per the C183 / C181S4 audit: 24 words): PPM bit 0x20 = ULTRA (the menu writes PPM 0x30 = U x (16 + 48) >> 4 = 4U,
#     2 x PING PONG's 2U) and the floor / cap shift left by that bit -> S = 2 x PING PONG's S exactly (K x 4U in [2F, 2C]).
#     PPM without bit 0x20 (0, PING PONG 16): shift 0 = FLCV2 bit for bit (FLOOR / CAP have zero low halves: lui only).
# (2) C190 table rows ULTRA (PPM mask 0x20, header bit 17) and ULTRA SPEED (SPD2 mask 2, bit 18): saved replays / Quick
#     Replay / the attract-demo reset carry them like every cheat (C190). The table grows into C193's FLCV words (dead while
#     C197 calls FLCV2 / 3; not written then). PS1-native (guest code + the menu's words).
C252_ON = os.environ.get("CHI_C252_EXE", "1") != "0"   # default ON since the shared window #64 08.11. (tested: emu_flcv, c190_replay ppu, c180_pingpong PP 48)
C252_END = 0x8007B9F8
C197_K = int(os.environ.get("CHI_C197_K", "10"), 0)
C197_FLOOR = int(os.environ.get("CHI_C197_FLOOR", "0xF0000"), 0)
C197_CAP = int(os.environ.get("CHI_C197_CAP", "0x180000"), 0)
C197_AI = os.environ.get("CHI_C197_AI", "1") != "0"         # part (2): test switch (0 = Driver 1's AI scenery rule)
C197_WALLS = os.environ.get("CHI_C197_WALLS", "1") != "0"   # part (3): test switch


# C278 (Infrastructure #84 09.11., user probe 45: 'Ping Pong: at some angles a touch is a normal crash'): FLCV3 keeps C180's
# plain 2x value for a SEPARATING contact (U < 0: the closing term outweighs the depth term) - a touch whose contact normal
# points along the cars' parting motion (runner c278_angles, Miami, cars at 45 / 225 / 315 deg: 0.38-0.58 M vs 1.2-1.5 M) got no
# sling. CHI_C278_EXE=1: the C180 block's call goes to PRE (cave C84B = the free tail of C237's cave, libapi card error texts
# after C237's 30 words) first: with Ping pong on, a GENTLY separating contact (-0x200000 <= U (16 + PPM) < 0, i.e. the parting
# speed is below the sling the floor gives) counts as 0 -> FLCV3's floor -> it slings like any touch; a pair already flying
# apart (after its sling, in the next substeps) keeps C180's value (no compounding: in-frame flights stay within C197's bound).
# Ping pong off (PPM 0): untouched = Driver 1 exact. PS1-native.
C278_ON = os.environ.get("CHI_C278_EXE", "1") != "0"     # default ON since the shared window #84 10.11. (runner c278_angles)
C84B_CAVE, C84B_END = 0x80011D48, 0x80011D98             # C237 uses 0x80011CD0..0x80011D47 (30 words)
C278_SHIFT = int(os.environ.get("CHI_C278_SHIFT", "25"))   # gentle = U (16 + PPM) >= -(1 << SHIFT)


def c278_code():
    g = "%d(gp)" % (C180_PPM - 0x80096770)
    return ["PRE:", "lw t2, " + g, "sra a2, v1, %d" % C278_SHIFT,
            "beq t2, zero, GO", "addiu a2, a2, 1",                    # Ping pong off: FLCV3 as before; a2 = 0 iff gentle
            "bne a2, zero, GO", "nop",
            "move v1, zero",                                           # gently separating: 0 -> the floor
            "GO:", "j %#x" % C197_FLCV, "nop"]


def c278_apply(out, exe_path):
    """C278: the C180 block's jal FLCV (0x8001C9B0) -> jal PRE; PRE in cave C84B."""
    if not C278_ON:
        return out
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if len(c237_code()) * 4 + C237_CAVE > C84B_CAVE:
        raise RuntimeError("C278: C237's cave grew into C84B")
    if img[0x80011D5C - base: 0x80011D5C - base + 12] != b"alid offset ":
        raise RuntimeError("C278: cave C84B texts not found")
    jal = asm(0x8001C9B0, ["jal %#x" % C84B_CAVE])[0]
    res = []
    for pc, old, new, note in out:
        if pc == 0x8001C9B0:
            if new != asm(0x8001C9B0, ["jal %#x" % C197_FLCV])[0]:
                raise RuntimeError("C278: 0x8001C9B0 is not the jal FLCV")
            res.append((pc, old, jal, note + " -> C278 PRE"))
        else:
            res.append((pc, old, new, note))
    cw = asm(C84B_CAVE, c278_code())
    assert C84B_CAVE + 4 * len(cw) <= C84B_END
    res += [(C84B_CAVE + 4 * k, word(C84B_CAVE + 4 * k), w, "C278 PRE %d" % k) for k, w in enumerate(cw)]
    return res


def c252_code():
    g = "%d(gp)" % (C180_PPM - 0x80096770)
    assert C197_FLOOR & 0xFFFF == 0 and C197_CAP & 0xFFFF == 0 and 0x80000 <= C197_FLOOR < 0x100000, "FLCV3 needs lui-only constants"
    return ["lw t2, " + g, "sra v1, v1, 4",
            "beq t2, zero, R", "addiu a2, zero, %d" % C197_K,          # Ping pong off: Driver 1
            "bltz v1, R", "andi t2, t2, 0x20",                         # separating: C180's value; t2 = ULTRA bit
            "mult v1, a2", "srl t2, t2, 5",                            # t2 = 0 / 1
            "lui a2, %#x" % (C197_FLOOR >> 16), "sllv a2, a2, t2",     # floor << ULTRA
            "mflo v1",
            "slt t2, v1, a2", "beq t2, zero, C", "srl t2, a2, 20",     # delay: the ULTRA bit again (floor < 2^20 <= 2 x floor)
            "move v1, a2",                                             # floor
            "C:", "lui a2, %#x" % (C197_CAP >> 16), "sllv a2, a2, t2", # cap << ULTRA
            "slt t2, a2, v1", "beq t2, zero, R", "nop",
            "move v1, a2",                                             # cap
            "R:", "jr ra", "nop"]


def c197_code():
    if C252_ON:
        return c252_code()
    g = "%d(gp)" % (C180_PPM - 0x80096770)
    return ["lw t2, " + g, "sra v1, v1, 4",
            "beq t2, zero, R", "addiu a2, zero, %d" % C197_K,          # Ping pong off: Driver 1
            "bltz v1, R", "nop",                                       # separating: C180's value
            "mult v1, a2", "lui t2, %#x" % (C197_FLOOR >> 16), "ori t2, t2, %#x" % (C197_FLOOR & 0xFFFF),
            "mflo v1",                                                 # v0 is live (the jal's delay slot set it): t2 / a2 only
            "slt a2, v1, t2", "beq a2, zero, C", "nop",
            "move v1, t2",                                             # floor
            "C:", "lui t2, %#x" % (C197_CAP >> 16), "ori t2, t2, %#x" % (C197_CAP & 0xFFFF),
            "slt a2, t2, v1", "beq a2, zero, R", "nop",
            "move v1, t2",                                             # cap
            "R:", "jr ra", "nop"]


def c197_patches(exe_path):
    if not C197_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    code = asm(C197_FLCV, c197_code())
    assert C197_FLCV + 4 * len(code) <= (C252_END if C252_ON else C197_END), len(code)
    if word(0x8007B9F0) != 0x03E00008:
        raise RuntimeError("C197: cave 0x8007B998 is not in the dead printf block any more")
    out = [(C197_FLCV + 4 * k, word(C197_FLCV + 4 * k), w, "C197 FLCV2 %d" % k) for k, w in enumerate(code)]
    at0 = 0x80014F54
    orig = asm(at0, ["lbu v0, -4(s0)", "nop", "beq v0, zero, 0x80014f90", "nop", "lbu v0, -3(s0)", "nop",
                     "beq v0, s3, 0x80014f84", "nop", "lbu v0, 0(s0)", "nop", "beq v0, zero, 0x80014f90", "nop"])
    for k, w in enumerate(orig):
        if word(at0 + 4 * k) != w:
            raise RuntimeError("C197: unexpected word at %08X" % (at0 + 4 * k))
    new = asm(at0, ["lbu v0, -4(s0)", "lw v1, %d(gp)" % (C180_PPM - 0x80096770), "beq v0, zero, 0x80014f90",
                    "lbu v0, -3(s0)", "bne v1, zero, 0x80014f84", "nop",
                    "beq v0, s3, 0x80014f84", "nop", "lbu v0, 0(s0)", "nop", "beq v0, zero, 0x80014f90", "nop"])
    if C197_AI:
        out += rewrite(exe_path, at0, new, "C197 AI scenery while Ping pong")
    # (3) GlobalTimeStep's in-step CheckScenaryCollisions(0) (subframes 1 / 3, second RK step: Driver 1 only in missions
    # 100..103 and the Interview car park) also runs while PPM != 0: the player meets walls 3x a frame at sling speeds.
    # '(m & ~3) == 100' is now '(m >> 2) == 25' (srl: the same set) to free the word for 'or PPM'. PPM 0 = Driver 1.
    at1 = 0x8001C160
    orig = asm(at1, ["lw v1, 0x7004(v0)", "addiu v0, zero, -4", "and v1, v1, v0", "addiu v0, zero, 0x64",
                     "beq v1, v0, 0x8001c188", "nop", "lw v0, 0x890(gp)", "nop", "beq v0, zero, 0x8001c190", "nop"])
    for k, w in enumerate(orig):
        if word(at1 + 4 * k) != w:
            raise RuntimeError("C197: unexpected word at %08X" % (at1 + 4 * k))
    new = asm(at1, ["lw v1, 0x7004(v0)", "addiu v0, zero, 25", "srl v1, v1, 2", "beq v1, v0, 0x8001c188",
                    "lw v1, %d(gp)" % (C180_PPM - 0x80096770), "lw v0, 0x890(gp)", "nop", "or v0, v0, v1",
                    "beq v0, zero, 0x8001c190", "nop"])
    if C197_WALLS:
        out += rewrite(exe_path, at1, new, "C197 player walls in-step while Ping pong")
    return out


# C190 (Infrastructure #16 03.11., user probe 25: 'every cheat in the replays, also future ones'): ONE cheat table drives the
# replay header bits. Quick Replay keeps the cheat words in RAM (runner c190_replay: every word equal); a SAVED replay only has
# the header word 0x80097644, which C88 / C91 / C106 / C171 filled bit by bit (C180's bit 11 host-side, LOW POLY nowhere).
# Now: pack (0x80024F1C, every game / replay start), unpack (load block, a memcard replay) and the attract-demo reset loop over
# C190_CHEATS = (word, mask, header bit); pack: bit = (word & mask) != 0; unpack: word = (word & ~mask) | (bit ? mask : 0)
# (the mask is the on-value: plugin cheat words are 1, INFM 0x20 / FEATHER 0x100 share a word, PING PONG = 16); demo: word &= ~mask.
# Layout kept (bits 4-11 as before, 12-15 = the level variant, plugin), new cheats take bits 16.. (one table row each).
# Cave = a dead libc function 0x80076794..0x80076890 (no reference in any mirror / overlay: scratch c181c/refscan.py, 63 words);
# the old pack / unpack caves (C88 pack A / B, C106, C171 NCPK / NCUN / NCDM) are left in place, unreachable.
# Table entry = s16 gp offset, u8 log2(mask), u8 bit. PS1-native. CHI_C190_EXE=0: the old per-cheat code.
C190_ON = os.environ.get("CHI_C190_EXE", "1") != "0"   # default on since the shared window 03.11. (candidate 28)
C190_CAVE, C190_CAVE_END = 0x80076794, 0x80076890
C190_CHEATS = [  # (name, word, mask, header bit) - a new cheat = one row here (bit 16 + n), nothing else in the replay path
    ("LOW GRAVITY", 0x8009D8E8, 0x1, 4), ("INFINITE MASS", 0x800933C4, 0x20, 5), ("NIGHTMARE", 0x800933C8, 0x1, 6),
    ("SUPER SPEED", 0x800933CC, 0x1, 7), ("FEATHER", 0x800933C4, 0x100, 8), ("HELL", 0x8009342C, 0x1, 9),
    ("NOCLIP", 0x800937D8, 0x1, 10), ("PING PONG", 0x800937F8, 0x10, 11), ("LOW POLY", 0x800937D4, 0x1, 16)]
if C252_ON:   # C252 (see C252_ON above): ULTRA variants
    C190_CHEATS += [("PING PONG ULTRA", 0x800937F8, 0x20, 17), ("ULTRA SPEED", 0x800933CC, 0x2, 18)]
if os.environ.get("CHI_C286_EXE", "1") != "0":   # C286 (#84): TANK / ONE HIT share DMGX 0x80093990 (bits 0 / 1)
    C190_CHEATS += [("TANK", 0x80093990, 0x1, 19), ("ONE HIT", 0x80093990, 0x2, 20)]


def c190_code(taddr=0):
    hdr = "%d(gp)" % C88_HDR_GP
    tab = "C190T"
    hi, lo = (taddr + 0x8000) >> 16 & 0xFFFF, taddr & 0xFFFF
    return ["C190PK:",                                                     # pack (from 0x80024F1C; sp already adjusted)
            "lui t3, %#x" % hi, "addiu t3, t3, %#x" % lo, "lw t4, " + hdr, "addiu t9, zero, 1",
            "PL:", "lh t1, 0(t3)", "lbu t2, 2(t3)", "beq t1, zero, PD", "lbu t5, 3(t3)",
            "addu t1, t1, gp", "lw t1, 0(t1)", "sllv t2, t9, t2", "sllv t5, t9, t5", "or t4, t4, t5", "and t1, t1, t2",
            "bne t1, zero, PL", "addiu t3, t3, 4", "beq zero, zero, PL", "xor t4, t4, t5",
            "PD:", "sw t4, " + hdr, "j 0x80024f24", "sw s0, 0x18(sp)",
            "C190DM:",                                                     # attract-demo reset (jal from 0x80024D2C)
            "sw zero, 0x7170(gp)", "beq zero, zero, UC", "move t4, zero",
            "C190UN:",                                                     # unpack (jal from the load block)
            "lw t4, " + hdr,
            "UC:", "lui t3, %#x" % hi, "addiu t3, t3, %#x" % lo, "addiu t9, zero, 1",
            "UL:", "lh t1, 0(t3)", "lbu t2, 2(t3)", "beq t1, zero, UD", "lbu t5, 3(t3)",
            "addu t1, t1, gp", "lw t7, 0(t1)", "sllv t2, t9, t2", "sllv t5, t9, t5", "or t7, t7, t2", "and t5, t5, t4",
            "bne t5, zero, UST", "addiu t3, t3, 4", "xor t7, t7, t2",
            "UST:", "beq zero, zero, UL", "sw t7, 0(t1)",
            "UD:", "jr ra", "nop",
            tab + ":"]


def c190_table():
    out = []
    for _n, a, m, b in C190_CHEATS:
        off = a - 0x80096770
        assert -0x8000 <= off < 0x8000 and off != 0 and m & (m - 1) == 0 and 0 <= b < 32 and not 12 <= b <= 15
        out.append((off & 0xFFFF) | ((m.bit_length() - 1) << 16) | (b << 24))
    bits = [b for *_x, b in C190_CHEATS]
    assert len(bits) == len(set(bits))
    return out + [0]


def c190_labels():
    lab, pc = {}, C190_CAVE
    for ln in c190_code():
        if ln.endswith(":"): lab[ln[:-1]] = pc
        else: pc += 4
    return lab


def c190_seeds():
    lab = c190_labels()
    return [lab["C190PK"], lab["C190DM"], lab["C190UN"]]


def c190_apply(out, exe_path):
    """C190 sites replace the C88 / C171 words at the same addresses (their 'old' stays the original word)."""
    if not C190_ON:
        return out
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if word(C190_CAVE) != 0x3C020009 or word(C190_CAVE_END - 4) != 0x27BD0018:
        raise RuntimeError("C190: cave 0x80076794 is not the dead libc function any more")
    lab = c190_labels()
    code = asm(C190_CAVE, c190_code(lab["C190T"]))
    tab = c190_table()
    assert C190_CAVE + 4 * (len(code) + len(tab)) <= (C190_CAVE_END if C252_ON and C197_ON else C193_FLCV),         len(code) + len(tab)   # C193's FLCV follows the table (C252: FLCV is dead, the table may use its words)
    sites = {0x80024F1C: asm(0x80024F1C, ["j %#x" % lab["C190PK"]])[0],
             0x80024904: asm(0x80024904, ["jal %#x" % lab["C190UN"]])[0],
             0x80024938: asm(0x80024938, ["jal 0x80024f1c"])[0],
             0x80024D2C: asm(0x80024D2C, ["jal %#x" % lab["C190DM"]])[0]}
    for a in range(0x80024908, 0x80024924, 4):
        sites[a] = 0
    res, seen = [], set()
    for pc, old, new, note in out:
        if pc in sites:
            seen.add(pc)
            if sites[pc] != old:
                res.append((pc, old, sites[pc], note + " -> C190"))
            continue
        res.append((pc, old, new, note))
    for pc in sorted(set(sites) - seen):                      # not patched before (C88 off): from the original word
        if word(pc) != sites[pc]:
            res.append((pc, word(pc), sites[pc], "C190 site"))
    res += [(C190_CAVE + 4 * k, word(C190_CAVE + 4 * k), w, "C190 replay cheat loop %d" % k) for k, w in enumerate(code)]
    t0 = C190_CAVE + 4 * len(code)
    res += [(t0 + 4 * k, word(t0 + 4 * k), w, "C190 cheat table %d" % k) for k, w in enumerate(tab)]
    return res


# C196 (Infrastructure #17 03.11.): off the map / at the map's top edge the region spool read garbage over the top of RAM
# (FAIL-FAST 0xB0, ra 0x80077AC8: #16's Miami Noclip run at z 594349, C135's flung wreck at z 593k). Two Driver 1 gaps (D2 has
# them too, REDRIVER2 map.c): (1) ControlMap 0x80039D94 turns the player's cell into the region index with no bounds check
# (off the map: index past the spool-info table -> CheckLoadAreaData / UnpackRegion read garbage); (2) CheckUnpackNewRegions
# 0x80039978 tests 'region_z != 0' for the NORTH neighbour too (and region_x < regions_across for the east one), so near the
# top row's north side (Miami: z > 579000, still on the map) it unpacks region + regions_across = past the table.
# Fix, PS1-native, in place in the dead div-by-zero / overflow break checks (region size is never 0 / -1):
#   ControlMap: cell z / x clamped to 0..cells_down-1 / 0..cells_across-1 (branch-free; on the map = identity, so classic
#   Driver 1 and replays stay bit-exact); hi / lo hazards kept (2 instructions after mflo / mfhi before a mult / div).
#   CheckUnpackNewRegions: a neighbour index >= num_regions (0x80097304, unsigned) takes the 'offset 0xFFFF' path (empty
#   region, no spool); the lookup moves into the loop's dead break words 0x80039B80.. (j there and back, intra-function).
# CHI_C196_EXE=0: off.
C196_ON = os.environ.get("CHI_C196_EXE", "1") != "0"   # default on since the shared window 03.11. 18:57
C196_CRC = {(0x80039DF4, 0x80039EA4): 0x57C8C828, (0x80039B78, 0x80039B9C): 0x8BCE5091, (0x80039C1C, 0x80039C44): 0x41A19540}


def c196_code():
    clamp = lambda r, g: ["lw t5, %s(gp)" % g, "sra t6, %s, 31" % r, "and t6, t6, %s" % r, "subu %s, %s, t6" % (r, r),
                          "addiu t5, t5, -1", "slt t6, t5, %s" % r, "subu t6, zero, t6", "subu t7, t5, %s" % r,
                          "and t7, t7, t6", "addu %s, %s, t7" % (r, r)]
    cm = asm(0x80039DF4, clamp("a3", "0x2b8") +                                 # cell z (a3) -> 0..cells_down-1
             ["div a3, a0", "lw a2, 0x2b4(gp)", "lw v0, 0xc8(v0)", "lw v1, 0xc28(gp)", "mflo t0", "nop",
              "addu v0, v0, v1", "div a2, a0", "nop", "mflo a2", "nop", "nop", "mult v0, a1", "sra v0, v0, 31",
              "mfhi t4", "sra a1, t4, 6", "subu a1, a1, v0"] +
             clamp("a1", "0x2b4") +                                             # cell x (a1) -> 0..cells_across-1
             ["div a1, a0"], 0x80039EA0)
    cm.append(0x00004812)                                                       # 0x80039EA0 mflo t1 (unchanged)
    cu1 = asm(0x80039B78, ["beq zero, zero, 0x80039b9c", "nop",                 # skip the region lookup tail below
                           "lhu v1, 0(a0)", "ori v0, zero, 0xffff", "bne v1, v0, 0x80039c44", "nop",
                           "j 0x80039ca4", "sw s0, 0(s4)", "nop"])
    cu2 = asm(0x80039C1C, ["lw v0, %d(gp)" % (0x80097304 - 0x80096770), "lui v1, 9", "sltu v0, s0, v0",
                           "beq v0, zero, 0x80039c3c", "lw v1, 0x72ac(v1)", "sll v0, s0, 1", "j 0x80039b80",
                           "addu a0, v0, v1", "j 0x80039ca4", "sw s0, 0(s4)"])
    assert len(cm) == 44 and len(cu1) == 9 and len(cu2) == 10
    return [(0x80039DF4, cm), (0x80039B78, cu1), (0x80039C1C, cu2)]


def c196_patches(exe_path):
    if not C196_ON:
        return []
    import zlib
    img, base = load_exe(exe_path)
    for (lo, hi), crc in C196_CRC.items():
        if zlib.crc32(img[lo - base:hi - base]) != crc:
            raise RuntimeError("C196: Driver 1's code at %08X..%08X changed" % (lo, hi))
    out = []
    for at0, words in c196_code():
        out += rewrite(exe_path, at0, words, "C196 off-map region clamp %08X" % at0)
    return out


def c109_patches(exe_path):
    img, base = load_exe(exe_path)
    for pc, old, _n, _d in C109_TIMEOUT:
        if struct.unpack_from("<I", img, pc - base)[0] != old:
            raise RuntimeError("C109: unexpected word at %08X" % pc)
    return list(C109_TIMEOUT)


# C544 (Infrastructure #185, 20.11., user probe-55 crash 013950-hoststall: New York, region 39, Rio bus pack): Driver 1's
# CheckLoadAreaData (0x80033F9C, from ControlMap) reads spoolinfo_offsets[current_region] without Driver 2's guard (REDRIVER2
# spool.c CheckLoadAreaData: 'if (spoolinfo_offsets[current_region] == 0xffff) return;'). In a region without data the record
# pointer is RegionSpoolInfo + 0xFFFF: its area byte (0xFF -> & 0x3F = 63) becomes LoadedArea, AreaData[63] (NY has 5 areas)
# queues one ~217-sector area spool into model_spool_buffer that runs over all 4 region slots, and the next draw's PVS decode
# (FUN_8003A270) runs away over ~1 MB (incl. libetc's IRQ chain node 0x800CFFCC) -> FAIL-FAST. Same 13 words, re-ordered:
# current_region via gp, a signed copy of the offset in at, 'beq at, t1(-1), epilogue 0x800341F4' (ra already saved); every
# load keeps its delay slot. Regions with data: Driver 1's exact path (record offsets < 0x8000 in every level). PS1-native.
# CHI_C544_EXE=1 (default OFF until a regenerate window; before it the page 0x80033000 runs interpreted).
C544_EXE = os.environ.get("CHI_C544_EXE", "1") == "1"   # #214 window 24.11.: default ON (=0 off)
C544_AT = 0x80033FA0
C544_OLD = ["move a3, zero", "lui v0, 9", "lw v0, 0x732c(v0)", "lw v1, 0xb3c(gp)", "addiu t1, zero, -1", "sw ra, 0x10(sp)",
            "sll v0, v0, 1", "addu v0, v0, v1", "lhu v1, 0(v0)", "lw v0, 0xae4(gp)", "lui a2, 9", "lw a2, 0x7324(a2)", "nop"]
C544_NEW = ["move a3, zero", "lw v0, %d(gp)" % (0x8009732C - 0x80096770), "lui a2, 9", "lw v1, 0xb3c(gp)",
            "addiu t1, zero, -1", "sw ra, 0x10(sp)", "sll v0, v0, 1", "addu v0, v0, v1", "lhu v1, 0(v0)", "lh at, 0(v0)",
            "lw a2, 0x7324(a2)", "beq at, t1, 0x800341f4", "lw v0, 0xae4(gp)"]


def c544_code_words():
    """[(pc, old, new, note)] for the changed words (also the runner's CHI_C544_POKE test aid)"""
    old, new = asm(C544_AT, C544_OLD), asm(C544_AT, C544_NEW)
    assert len(old) == len(new) == 13
    return [(C544_AT + 4 * k, o, n, "C544 CheckLoadAreaData empty-region guard %d" % k)
            for k, (o, n) in enumerate(zip(old, new)) if o != n]


def c544_patches(exe_path):
    if not C544_EXE:
        return []
    img, base = load_exe(exe_path)
    for pc, o, _n, _d in c544_code_words():
        if struct.unpack_from("<I", img, pc - base)[0] != o:
            raise RuntimeError("C544: unexpected word at %08X" % pc)
    return c544_code_words()


def all_patches(exe_path):
    if "all" in os.environ.get("CHI_EXCLUDE_PATCHES", "").split(","):
        return []                                  # bisection: no engine patches at all
    return _c465_intr_clear_guard(c754_apply(c679_apply(c386_apply(c278_apply(c190_apply(c149_apply(_all_patches(exe_path)), exe_path), exe_path),
                                                        exe_path), exe_path), exe_path))


# --- C902 guards for two unchecked limits (Infrastructure #401, 23.12.; CHI_C902_EXE=1, default OFF; audit devtest/infra401) ------
# (1) XLIST, the drawn-object list: the cell loop FUN_8002C8FC counts every object into 0x4C(sp) and copies the pointers 32 at a time to
#     XLIST (0x000A76AC, room for 318 up to the spool queue 0x800A7BA4) without a limit. Now an object whose entry would be the
#     queue's first word is left out (REDRIVER2 draw.c:1461 'if (other_models_found < MAX_DRAWN_BUILDINGS)' does the same at 192 /
#     384); the last partial copy 0x8002D358 takes only (count & 31) words, so 318 is exact. A list elsewhere (C785, Extra
#     draw distance: 4096 entries) never meets that address. Below the limit: the same list, word for word.
# (2) Light glows / reflections FUN_8004449C and FUN_80045718 link at OT slot (depth >> 3) + *0x80097480, checked at 0 only: with
#     Extra draw distance a lamp beyond depth ~33,800 went past the 0x1080 slots (into the other frame's near slots or behind the second
#     table). Now slot 0x107F, the farthest. Driver 2 has no such check either (debris.c ShowFlare / ShowLight1: only z < 0 / < 1), its draw
#     distance never gets there. In place: both functions build two addresses with addiu that swc2 / lwc2 take as offsets.
# Cave: 0x800516AC..0x800516E4, 14 words, the sibling of C901's texture-page search (refscan: no jump, lui / addiu pair or pointer;
# unchanged in every dump). PS1-native (guest code).
C902_ON = os.environ.get("CHI_C902_EXE", "0") == "1"
C902_CAVE, C902_CAVE_END, C902_OTMAX = 0x800516AC, 0x800516E4, 0x107F


def c902_code():
    CO = lambda op, rt, off, base: ".word 0x%08x" % ((op << 26) | (REG[base] << 21) | (rt << 16) | off)
    S, L = (lambda *a: CO(0x3A, *a)), (lambda *a: CO(0x32, *a))
    return {
        0x8002D1FC: ["j 0x%x" % C902_CAVE],                      # its delay slot 'lw t8, 0x54(sp)' stays
        C902_CAVE: ["lw t7, 0x4c(sp)", "lw at, -0x3364(gp)", "sll v0, t7, 2", "addu at, at, v0", "lui v0, 0xa", "ori v0, v0, 0x7ba4",
                    "beq at, v0, FULL", "nop", "j 0x8002d204", "nop", "FULL:", "j 0x8002d250", "nop"],
        0x8004469C: ["bgez v0, POS", "sh a0, 0xe(s1)", "addu v0, zero, zero",
                     "POS:", "slti at, v0, 0x%x" % (C902_OTMAX + 1), "bne at, zero, IN", S(14, 0x20, "s1"), "addiu v0, zero, 0x%x" % C902_OTMAX,
                     "IN:", "sw v0, 0x30(sp)", "addiu v1, zero, 0x2710", "subu v0, v1, v0", "sra s4, v0, 13", "nop", "nop", "nop", "nop"],
        0x80045930: ["slti at, v0, 0x%x" % (C902_OTMAX + 1), "bne at, zero, IN", S(12, 8, "t0"), "addiu v0, zero, 0x%x" % C902_OTMAX,
                     "sw v0, 0x58(sp)", "IN:", S(13, 0x10, "t0"), S(14, 0x18, "t0"), L(0, 0x28, "sp"), L(1, 0x2C, "sp")]}


C902_OLD = {
    0x8002D1FC: [0x8FAF004C, 0x8FB80054, 0x31E2001F],
    0x8004469C: [0xAFA20030, 0x04410002, 0xA624000E, 0xAFA00030, 0x26220020, 0xE84E0000, 0x8FA30030, 0, 0x28622710, 0x10400004,
                 0x24022710, 0x00431023, 0x080111B6, 0x0002A343, 0x0000A021],
    0x80045930: [0x25040008, 0x25030010, 0x25020018, 0xE88C0000, 0xE86D0000, 0xE84E0000, 0x27A20028, 0xC8400000, 0xC8410004]}


def c902_seeds():
    return [C902_CAVE]


def c902_patches(exe_path):
    if not C902_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    for a, ws in C902_OLD.items():
        for k, w in enumerate(ws):
            if word(a + 4 * k) != w:
                raise RuntimeError("C902: %08X = %08X, not Driver 1's %08X" % (a + 4 * k, word(a + 4 * k), w))
    if word(C902_CAVE) != 0x94820000 or word(C902_CAVE - 8) != 0x03E00008 or word(C902_CAVE_END - 8) != 0x03E00008:
        raise RuntimeError("C902: cave 0x800516AC is not the unreferenced function")
    out = []
    for a, code in c902_code().items():
        ws = asm(a, code, C902_CAVE_END if a == C902_CAVE else a + 4 * len([x for x in code if not x.endswith(":")]))
        out += [(a + 4 * k, word(a + 4 * k), w, "C902 %08X +%d" % (a, k)) for k, w in enumerate(ws) if w != word(a + 4 * k)]
    return out


# --- C465 (Infrastructure #167, 17.11.; #164 audit) guards: no patch output changes -------------------------------------------
# intr.c's setup clears 0x80093310.. (memclr 0x80077898, at boot and after every FMV via 0x8006D56C): 0x41A words, or 0x1BC
# (-> 0x80093A00) with C181S4. An initial value seeded into that range is gone before the game runs, so its 'exe without the
# plugin' fallback is false. Known + accepted: C148's LSZ (0x80093750..5B; the plugin's DrawCar entry hook writes the drawn
# car's sizes before every ShowCarlight, so lights never read the zeros; M8: the PS1 path needs a guest writer, NOTES host-only
# list). Any other seed there raises.
C465_INTR_CLEAR = 0x80093310
C465_SEED_OK = {C148_LSZ, C148_LSZ + 4, C148_LSZ + 8}


def _c465_intr_clear_guard(out):
    end = C465_INTR_CLEAR + 4 * (0x1BC if C181S4_ON else 0x41A)
    bad = [(pc, new, note) for pc, old, new, note in out
           if C465_INTR_CLEAR <= pc < end and old == 0 and new != 0 and pc not in C465_SEED_OK]
    if bad:
        raise RuntimeError("C465: initial values inside intr.c's boot / FMV clear %08X..%08X are wiped before use: %s" % (
            C465_INTR_CLEAR, end, ", ".join("%08X=%08X (%s)" % b for b in bad[:6])))
    return out


# C465 pack B (prepared for a regenerate window, NOT applied by any tool): C88's pack B 0x80010464.. (cave in a dead printf
# string) is reached by 'j 0x80010484' from FTHR1 (car-car hit with INFINITE MASS / FEATHER) and by NCPK (CHI_C190_EXE=0), but
# neither entry is in seeds/ghidra_funcs.txt: generated/ has psx_unknown_dispatch stubs there and the dirty interpreter runs
# the live words (clean game-text miss, correct but not native). Window: append these two lines to seeds/ghidra_funcs.txt,
# regenerate (--bios), rebuild; check generated/ has native entries for both, c190 exact 5/5.
C465_PACKB_SEEDS = (C88_PACK_B, C88_PACK_B + 0x20)


def c465_packb_seed_lines():
    return ["# driver_personal C465 (#167): C88 replay pack B entry + FTHR1 / NCPK jump target (were interpreted, not native)"] + \
        ["0x%08X" % a for a in C465_PACKB_SEEDS]


def _all_patches(exe_path):
    return (patches(exe_path) + cell_patches(exe_path) + prim_guard_patches(exe_path) + area_patches(exe_path)
            + tile_guard_patches(exe_path) + area_switch_patches(exe_path) + road_decoder_patches(exe_path)
            + c45_skip_patches(exe_path) + look_city_patches(exe_path) + road_limit_patches(exe_path)
            + c42_table_patches(exe_path) + music_select_patches(exe_path) + cosmetics_patches(exe_path)
            + drown_edge_patches(exe_path) + map_clut_patches(exe_path) + near_sub_patches(exe_path)
            + slope_div_patches(exe_path) + moon_gate_patches(exe_path) + chase_table_patches(exe_path) + c68_patches(exe_path) + c67_patches(exe_path)
            + c42e_patches(exe_path) + c66_patches(exe_path) + c42w_patches(exe_path) + c42d_patches(exe_path)
            + c42m_patches(exe_path) + c42l_patches(exe_path) + c42p_patches(exe_path) + c35t_patches(exe_path)
            + sky_dome_patches(exe_path) + s1_clut_patches(exe_path) + s1_slot15_patches(exe_path)
            + s1_cave_patches(exe_path) + s4_patches(exe_path) + c82_patches(exe_path) + c87_patches(exe_path) + c88_patches(exe_path)
            + c94_all(exe_path) + c113_patches(exe_path) + c114_patches(exe_path) + c109_patches(exe_path) + c122_patches(exe_path) + c133_patches(exe_path) + c132_patches(exe_path) + c143_patches(exe_path) + c144_patches(exe_path) + c148_patches(exe_path) + c129_patches(exe_path)
            + c154_patches(exe_path) + c155a_patches(exe_path)
            + c150_patches(exe_path) + c155b_patches(exe_path) + c147a_patches(exe_path)
            + c157_patches(exe_path) + c162_patches(exe_path) + c165_patches(exe_path) + c167_patches(exe_path) + c168_patches(exe_path)
            + c170_patches(exe_path) + c175_patches(exe_path) + c180_patches(exe_path) + c183_patches(exe_path) + c181s4_patches(exe_path)
            + c196_patches(exe_path) + c197_patches(exe_path) + c217_patches(exe_path) + c237_patches(exe_path) + c255_patches(exe_path)
            + c249_patches(exe_path) + c255n_patches(exe_path) + c267_patches(exe_path) + c255bil_patches(exe_path)
            + c289_c286_patches(exe_path) + c283_patches(exe_path) + c277_patches(exe_path) + c295p_patches(exe_path)
            + c268x_patches(exe_path) + c263_patches(exe_path) + c239f_patches(exe_path) + c299_patches(exe_path)
            + c902_patches(exe_path) + c300_patches(exe_path) + c303_patches(exe_path) + c344_patches(exe_path) + c386_patches(exe_path)
            + c483t_patches(exe_path) + c511_patches(exe_path) + c494_patches(exe_path) + c484_patches(exe_path)
            + c544_patches(exe_path) + c545e_patches(exe_path) + c546ot_patches(exe_path)
            + c655_patches(exe_path) + c901_patches(exe_path))


# --- C237 Driver 2's cop pathing in the Driver 2 cities (Infrastructure #60 07.11.; NOTES 'C237') ----------------------------
# Driver 1's pursuit handler 0x80065424 (state 4; s0 = cop slot, s1 = car, s3 = distance FindCost 0x800660D8, record saved at
# 0x70(sp), slot = record byte +5) picks its steering target T (stack 0x10 / 0x18) from CarTail (close), the route look-ahead
# 0x80064DEC, or nothing (s4 = 0 -> the cop stops: the player stands off Driver 1's road map). Driver 2's CopControl1 steers
# to WibbleDownTheRoad (pathfind.c distance map) unless close (< 2800 = 3696 here). The plugin fills OVR[slot] = {valid, x, z}
# (zero block 0x80093810.., 12 B per slot 0..24) with that point once per game frame and sets ENA (0x80093940) = 1 in a
# Driver 2 city with CHI_C237; the cave, entered at 0x800659FC (`bnez s4, 0x80065A2C` -> `j C237`, its delay slot `lui v0, 0xc`
# kept), takes T = OVR, s4 = 1, clears the close flag (slot + 0x7A0) and goes on at the smoothing 0x80065A2C (Driver 1's
# targetHistory / zones / thrust = D2's CopControl1 tail); else the original two branches. ENA 0 (Driver 1 cities, CHI_C237=0)
# = Driver 1's handler. Cave: the libapi memory-card error texts 0x80011CD0..0x80011D97 ("Access Denied. : file already open."
# .. "system busy": printf'd to the TTY on card errors only; the jump table before them is untouched), seeded.
# PS1-native (exe + RAM words); the distance map itself is host-side (M8: NOTES). CHI_C237_EXE=0: Driver 1's words.
C237_ON = os.environ.get("CHI_C237_EXE", "1") != "0"
C237_CAVE, C237_CAVE_END = 0x80011CD0, 0x80011D98
C237_OVR, C237_ENA = 0x80093810, 0x80093940
C237_SITE = 0x800659FC


def c237_code():
    g = lambda a: a - 0x80096770
    return ["lw at, %d(gp)" % g(C237_ENA), "nop",
            "beq at, zero, ORIG", "slti at, s3, 3696",
            "bne at, zero, ORIG", "lw t0, 0x70(sp)", "nop",
            "lbu t0, 5(t0)", "nop",
            "sll t1, t0, 3", "sll t0, t0, 2", "addu t0, t0, t1", "addu t0, t0, gp",
            "lw at, %d(t0)" % g(C237_OVR), "lw t1, %d(t0)" % g(C237_OVR + 4),
            "beq at, zero, ORIG", "lw t2, %d(t0)" % g(C237_OVR + 8),
            "sw t1, 0x10(sp)", "sw t2, 0x18(sp)", "sw zero, 0x7a0(s0)",
            "j 0x80065a2c", "addiu s4, zero, 1",
            "ORIG:", "bne s4, zero, SMOOTH", "nop", "j 0x80065a04", "nop",
            "SMOOTH:", "j 0x80065a2c", "nop"]


def c237_patches(exe_path):
    if not C237_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if img[C237_CAVE - base: C237_CAVE - base + 34] != b"Access Denied. : file already open" or             img[0x80011D78 - base: 0x80011D78 - base + 28] != b"Access Denied. : system busy":
        raise RuntimeError("C237: cave texts not found at %08X" % C237_CAVE)
    if word(C237_SITE) != 0x1680000B or word(C237_SITE + 4) != 0x3C02000C:
        raise RuntimeError("C237: pursuit handler words at %08X are not Driver 1's" % C237_SITE)
    for a in range(C237_OVR, C237_ENA + 4, 4):
        if word(a) != 0:
            raise RuntimeError("C237: zero-block word %08X not free" % a)
    cw = asm(C237_CAVE, c237_code())
    assert C237_CAVE + 4 * len(cw) <= C237_CAVE_END, len(cw)
    out = [(C237_CAVE + 4 * k, word(C237_CAVE + 4 * k), w, "C237 cave %d" % k) for k, w in enumerate(cw)]
    out.append((C237_SITE, word(C237_SITE), asm(C237_SITE, ["j %#x" % C237_CAVE])[0], "C237: bnez s4 -> j cave"))
    return out


def c237_seeds():
    return [C237_CAVE]


# --- C239 FRONT: Driver 2's frontLClear / frontRClear in the pursuit zones (Infrastructure #91 10.11.; NOTES 'C239') ---------
# Driver 2's CopControl1 (cop_ai.c): every 8 frames CellAtPositionEmpty(80) at 400 ahead -+ 150 to the side; a target that
# would be steered to in the front zone goes to the side zone instead when that side's front corner is blocked (n < 1:
# `n * -2 >= t || !frontLClear` -> zoneLeft; else `n * 2 >= t || !frontRClear` -> zoneRght), and in a side zone with BOTH
# corners blocked the cop backs up (desiredSpeed -120 instead of 110). Driver 1's pursuit handler 0x80065424 has the same
# zone code without the corner tests (0x80065B88..: front when 2|n| < t; side zone 0x80065DE8: desired 110 / -110). The
# plugin (c237_pathfind.c, CHI_C239_FRONT) writes FCL[slot] (zero block 0x80093950.., one byte per cop slot 0..24: 0x80 =
# valid, bit 0 left clear, bit 1 right clear; 0 = Driver 1) for every pursuing cop in a Driver 2 city. Sites: the two
# front-zone branches 0x80065B90 / 0x80065BB4 (`bnez v0, 0x80065BEC`, delay `move a1, zero` kept) -> CR / CL, and the side
# zone's first word 0x80065DE8 (`lw v0, 0x6F8(gp)`) -> `j CS` (delay nop kept; the word is re-run in the cave). CHK (a
# subroutine: the handler saved ra at 0x6C(sp)) returns at != 0 = Driver 1's way (no valid flags, or the asked side clear).
# FCL 0 everywhere (Driver 1 cities, CHI_C239_FRONT off, the plugin absent) = Driver 1's handler bit for bit. Caves: the
# rest of the unreferenced library functions C283 (0x80078534..0x800785A4, 28 words) and BROW (0x80078440..0x80078468,
# 10 words) use. PS1-native (exe + RAM bytes); the corner tests are host-side like the C237 map (M8). Default ON since the
# #91 window (CHI_C239F_EXE=0: Driver 1's words).
C239F_ON = os.environ.get("CHI_C239F_EXE", "1") == "1"   # default ON since the #91 window (inert while FCL = 0)
C239F_FCL = 0x80093950
C239F_A, C239F_A_END = 0x80078534, 0x800785A4
C239F_B, C239F_B_END = 0x80078440, 0x80078468


def c239f_code_a():
    g = C239F_FCL - 0x80096770
    return ["CHK:", "lw t0, 0x70(sp)", "nop", "lbu t0, 5(t0)", "nop", "addu t0, t0, gp", "lbu at, %d(t0)" % g, "nop",
            "andi t0, at, 0x80", "xori t0, t0, 0x80", "and at, at, t1", "jr ra", "or at, at, t0",
            "CR:", "jal CHK", "addiu t1, zero, 2", "bne at, zero, 0x80065bec", "nop", "j 0x80065b98", "nop",
            "CL:", "jal CHK", "addiu t1, zero, 1", "bne at, zero, 0x80065bec", "nop", "j 0x80065bbc", "nop"]


def c239f_code_b():
    return ["jal %#x" % C239F_A, "addiu t1, zero, 3", "bne at, zero, ORIG", "lw v0, %d(gp)" % (0x80096E68 - 0x80096770),
            "j 0x80065e1c", "addiu v1, zero, -120", "ORIG:", "j 0x80065df0", "nop"]


def c239f_patches(exe_path):
    if not C239F_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    exp = {0x80065B90: 0x14400016, 0x80065B94: 0x00002821, 0x80065BB4: 0x1440000D, 0x80065BB8: 0x00002821,
           0x80065DE8: 0x8F8206F8, 0x80065DEC: 0x00000000}
    for a, w in exp.items():
        if word(a) != w:
            raise RuntimeError("C239F: pursuit handler word %08X = %08X, not Driver 1's %08X" % (a, word(a), w))
    for a in range(C239F_FCL, C239F_FCL + 28, 4):
        if word(a) != 0:
            raise RuntimeError("C239F: zero-block word %08X not free" % a)
    ca, cb = asm(C239F_A, c239f_code_a()), asm(C239F_B, c239f_code_b())
    assert C239F_A + 4 * len(ca) <= C239F_A_END and C239F_B + 4 * len(cb) <= C239F_B_END, (len(ca), len(cb))
    out = [(C239F_A + 4 * k, word(C239F_A + 4 * k), w, "C239F cave A %d" % k) for k, w in enumerate(ca)]
    out += [(C239F_B + 4 * k, word(C239F_B + 4 * k), w, "C239F cave B %d" % k) for k, w in enumerate(cb)]
    cr, cl = C239F_A + 4 * 12, C239F_A + 4 * 18
    out.append((0x80065B90, word(0x80065B90), asm(0x80065B90, ["bne v0, zero, %#x" % cr])[0], "C239F: front (n > 0) -> CR"))
    out.append((0x80065BB4, word(0x80065BB4), asm(0x80065BB4, ["bne v0, zero, %#x" % cl])[0], "C239F: front (n <= 0) -> CL"))
    out.append((0x80065DE8, word(0x80065DE8), asm(0x80065DE8, ["j %#x" % C239F_B])[0], "C239F: side zone -> CS"))
    return out


def c239f_seeds():
    return [C239F_A, C239F_A + 4 * 12, C239F_A + 4 * 18, C239F_B]


# --- C217 Extra draw: no object past the GTE's 16-bit range (Infrastructure #46 07.11.) -----------------------------------
# User (probe 42): "with the far distance mod sprites pop into the picture ... in front of the camera". Driver 1 positions
# every map object by loading its offset from the camera (32-bit) into the GTE's 16-bit IR1..3 (world_renderer
# 0x80030824, draw_trees 0x8002C6DC, FUN_8002C564 for glows, FUN_8002680C): an offset past +-32767 on a world axis WRAPS by
# 65536. Driver 1's 19 x 19 window (radius 9: |offset| <= 30000) never got there; Extra draw's 27 x 27 window (radius 13,
# up to ~42000) does: NY drive, ~40 % of the objects world_renderer drew per frame were wrapped (runner c217_pop,
# CHI_C217_LOG): most landed behind the camera (invisible), some near the camera plane = big pieces of buildings / trees
# in front of the car for a frame. cull_objects (0x8002C5F0, the frustum test every map object, tree, light and car passes;
# it already halves the offset for its own test) now also rejects an object whose x or z offset leaves -32768..32767 when
# the zero-block mask XWRAP (0x800939C0) is set (plugin: Extra draw on). Driver 2 does the same: its PS1 map draw keeps
# every object vector in 16 bits (DrawMapPSX far clip). Rewritten in place (38 words, no cave): the three plane checks
# share one exit; the result is the same 0 / -1. Mask 0 (Driver 1, every city without Extra draw) = Driver 1's result.
# PS1-native (exe code + a RAM word). CHI_C217_EXE=0: Driver 1's words.
C217_ON = os.environ.get("CHI_C217_EXE", "1") != "0"
C217_XWRAP, C217_XWRAP_GP = 0x800939C0, 0x800939C0 - 0x80096770


def c217_code():
    return [".word 0x8C880000", ".word 0x8C890004", ".word 0x8C8A0008",           # lw t0..t2 = object x, y, z
            ".word 0x484BA800", ".word 0x484CB000", ".word 0x484DB800",           # cfc2 t3..t5 = camera (RFC GFC BFC)
            ".word 0x010B5822", ".word 0x012C6022", ".word 0x014D6822",           # sub t3..t5 = offset (draw_trees uses them)
            "sra a0, t3, 1", "sra a2, t4, 1", "sra a3, t5, 1",
            ".word 0x48844800", ".word 0x48865000", ".word 0x48875800",           # mtc2 a0 / a2 / a3 -> IR1..3
            "lui t8, 0xa", ".word 0x4A4BE012", "lw t8, 0x5e30(t8)",              # llir (frustum planes); plane limit
            "lw t9, %d(gp)" % C217_XWRAP_GP,                                      # XWRAP: 0 = Driver 1
            "addiu t6, a0, 0x4000", "addiu t7, a3, 0x4000", "or t6, t6, t7",
            "srl t6, t6, 15", "and t6, t6, t9",                                   # != 0: |x| or |z| offset > 32767
            "sra a1, a1, 1", "subu a1, t8, a1",                                   # limit - radius / 2
            ".word 0x4804C800", ".word 0x4806D000",                               # mfc2 a0 / a2 = MAC1 / MAC2
            "slt v0, a0, a1", "slt at, a2, a1", "or v0, v0, at",
            ".word 0x4804D800", "or v0, v0, t6",                                  # mfc2 a0 = MAC3
            "slt at, a0, a1", "or v0, v0, at",
            "sltu v0, zero, v0", "jr ra", "subu v0, zero, v0"]                     # 0 = visible, -1 = culled


def c217_words():
    code = c217_code()
    if C283_ON:     # C283 (#85): the XWRAP load first, so the cell loop's wrapper C283W can enter at +4 with t9 preset (same result)
        k = code.index("lw t9, %d(gp)" % C217_XWRAP_GP)
        code = [code[k]] + code[:k] + code[k + 1:]
    words = asm(0x8002C5F0, code)
    assert len(words) == 38, len(words)
    return words


def c217_patches(exe_path):
    if not C217_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if word(0x8002C5F0) != 0x8C880000 or word(0x8002C684) != 0 or word(0x8002C680) != 0x03E00008:
        raise RuntimeError("C217: cull_objects 0x8002C5F0 is not Driver 1's")
    if word(C217_XWRAP) != 0:
        raise RuntimeError("C217: XWRAP word not free")
    return rewrite(exe_path, 0x8002C5F0, c217_words(), "C217: cull_objects + 16-bit range test")


# --- C255 Driver 2 ground-tile depth bias (Infrastructure #66 08.11.; NOTES 'C255') ------------------------------------------
# Driver 1's tile loop FUN_800270D4 puts every ground tile into the OT at (centre depth >> 3) + a fixed bias: road tiles (shape
# 0x2000) idx0 +0x280 / idx1 +0x180, other tiles +0x180 / +0xC0 (idx2 +0x32), i.e. 3000-5000 depth units behind every object.
# Driver 1's ground is one level, so that never shows; Driver 2's has decks / bridges over trenches and roads, and the objects
# under them (trench walls, lower roadside models) then draw OVER the deck = 'seeing through the bridge' (user snapshot Chicago
# 132212). Driver 2 (REDRIVER2 tile.c) sorts tiles at (Z >> 1) + 133 (grass / water 229) against objects at Z >> 1: the same
# scale, a ~1000-unit bias. The block 0x80027340..0x800273B8 (31 words) now takes the four biases from a halfword table TB
# (zero block 0x800939D0: road idx0, road idx1, other idx0, other idx1, each XOR Driver 1's value, so 0 = Driver 1) and clamps
# the three indices independently (same result as Driver 1's chained clamp while idx0 >= idx1 >= idx2). The plugin writes TB in
# the Driver 2 cities (CHI_C255_TILEOT). PS1-native (exe + RAM words; M8: the level-load code writes TB). CHI_C255_EXE=0: off (default on).
C255_ON = os.environ.get("CHI_C255_EXE", "1") == "1"   # default ON since the #71 generate window (inert: TB 0 = Driver 1)
C255_TB = 0x800939D0
C255_TB_GP = C255_TB - 0x80096770


def c255_code():
    g = C255_TB_GP
    return ["lhu t1, 0(a2)", "sra v0, a3, 3", "andi t1, t1, 0x2000", "beq t1, zero, NR", "lhu v1, %d(gp)" % g,
            "lhu t1, %d(gp)" % (g + 2), "xori v1, v1, 0x280", "j TL", "xori t1, t1, 0x180",
            "NR:", "lhu v1, %d(gp)" % (g + 4), "lhu t1, %d(gp)" % (g + 6), "xori v1, v1, 0x180", "xori t1, t1, 0xc0",
            "TL:", "addu v1, v0, v1", "addu t1, v0, t1", "addiu v0, v0, 0x32",
            "slti at, v1, 0x1000", "bne at, zero, C1", "sw v1, 0x10(sp)", "sw s4, 0x10(sp)",
            "C1:", "slti at, t1, 0x1000", "bne at, zero, C2", "sw t1, 0x14(sp)", "sw s4, 0x14(sp)",
            "C2:", "slti at, v0, 0x1000", "bne at, zero, C3", "sw v0, 0x18(sp)", "sw s4, 0x18(sp)", "C3:"]


# C607 (Infrastructure #201, 22.11.; user probe 56 F19 'Havana low walls render wrong' + F15 grass through the tunnel ceiling):
# Driver 2 sorts grass / water tile pieces at +229 instead of +133 (REDRIVER2 tile.c Tile1x1 / TileNxN 'grass should be under
# pavements and other things'); C344 ported it for the near band only, so in the mid / far bands Driver 2's grass sat 127 slots
# too far forward: low walls (BARRIER23IA / IB zBias 93 / 97 = +153 / +174 with C481) lost to the grass they stand on, and
# grass over a tunnel beat the tunnel ceiling. CHI_C607_EXE=1 (default OFF): the same 31 words, the model's whole first word is
# loaded (shape | flags2 << 16) and a tile with flags2 0x0400 (the converter's grass / water mark, CHI_C344_GRASS) adds
# (flags2 & 0x0400) >> 3 = 128 slots (96 x 1.32 = 127) to its depth >> 3 for all three OT indices; Driver 1's tiles never carry
# flags2 0x0400 (d1_*.lev: 0 tile models) -> Driver 1 exactly. PS1-native (guest code).
C607_ON = os.environ.get("CHI_C607_EXE", "0") == "1"


def c607_code():
    g = C255_TB_GP
    return ["lw at, 0(a2)", "sra v0, a3, 3", "andi t1, at, 0x2000", "beq t1, zero, NR", "lhu v1, %d(gp)" % g,
            "lhu t1, %d(gp)" % (g + 2), "xori v1, v1, 0x280", "j TL", "xori t1, t1, 0x180",
            "NR:", "lhu v1, %d(gp)" % (g + 4), "lhu t1, %d(gp)" % (g + 6), "xori v1, v1, 0x180", "xori t1, t1, 0xc0",
            "TL:", "srl at, at, 19", "andi at, at, 0x80", "addu v0, v0, at",
            "addu v1, v0, v1", "addu t1, v0, t1", "addiu v0, v0, 0x32",
            "slti at, v1, 0x1000", "bne at, zero, C1", "sw v1, 0x10(sp)", "sw s4, 0x10(sp)",
            "C1:", "slti at, t1, 0x1000", "bne at, zero, C2", "sw t1, 0x14(sp)", "sw s4, 0x14(sp)",
            "C2:", "slti at, v0, 0x1000", "bne at, zero, C3", "sw v0, 0x18(sp)", "sw s4, 0x18(sp)", "C3:"]


def c255_words():
    words = asm(0x80027340, c607_code() if C607_ON else c255_code(), end=0x800273BC)
    assert len(words) == 31, len(words)
    return words


def c255_patches(exe_path):
    if not C255_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if word(0x80027340) != 0x94C20000 or word(0x80027354) != 0x24430280 or word(0x800273B8) != 0xAFB40018:
        raise RuntimeError("C255: tile OT block 0x80027340 is not Driver 1's")
    if any(word(C255_TB + k) for k in (0, 4)):
        raise RuntimeError("C255: TB words not free")
    return rewrite(exe_path, 0x80027340, c255_words(), "C255: tile OT bias table")


# --- C255N near-band tiles by their size (Infrastructure #71 08.11.; NOTES 'C255–C257') --------------------------------------
# Driver 1 picks a ground tile's routine from the depth of the tile's ORIGIN only (0x80027518: depth < 2000 -> the near routine
# 0x800287A4 = 4 x 4 subdivided + near clip; else the mid routine 0x80027098 / 0x800269D4 = whole polygons). Driver 1's tiles all
# have a radius of ~1100 (LA max 1166), so a near-band tile is any tile whose nearest polygon is < ~900 away. Driver 2's tiles are
# up to 5512 wide (Chicago BIGPATH / BIGGRASS strips, Las Vegas / Rio 2756 single quads, radius 1948..2840): a tile whose origin
# is 2000+ ahead still reaches under the camera, goes to the mid routine and its polygons crossing the near plane are dropped =
# 'nothing drawn' wedges at the bottom screen corners (C255 sweep: Rio / Las Vegas / Havana; Driver 2 itself uses TileNxN(2)
# for 2000..4000, REDRIVER2 tile.c DrawTILES). Fix: the band test admits depth < 0x2000 to cave NB; NB keeps Driver 1's rule
# (depth < 2000 -> near) and, while the zero-block word NBM (0x800939D8) != 0, also sends a tile to the near routine when
# depth < its bounding radius (model +8) + NBM (plugin: 900 in a Driver 2 city = Driver 1's own margin for a 1100 tile; 0 in
# Driver 1 cities = Driver 1 exactly). Cave = libcd's CD_newmedia error texts 0x80012058..0x800120AB (printed only on a disc
# format / path table read error), seeded. PS1-native (guest code + one RAM word). CHI_C255N_EXE=0: off (default on).
C255N_ON = os.environ.get("CHI_C255N_EXE", "1") == "1"   # default ON since the #71 window (inert while NBM = 0)
C255N_CAVE, C255N_END = 0x80012058, 0x800120AC
C255N_NBM = 0x800939D8


def c255n_code():
    g = "%d(gp)" % (C255N_NBM - 0x80096770)
    return ["slti at, a3, 0x7d0", "bne at, zero, NEAR", "lw v0, " + g,      # Driver 1's band (delay: NBM)
            "nop", "beq v0, zero, MID", "lh at, 8(a2)",                     # NBM 0 = Driver 1; delay: tile radius
            "nop", "addu v0, v0, at", "slt at, a3, v0", "beq at, zero, MID", "nop",
            "NEAR:", "jal 0x800287a4", "move a1, a3",                       # the original call + its delay slot
            "j 0x8002752c", "nop",
            "MID:", "j 0x80027534", "nop"]


def c255n_patches(exe_path):
    if not C255N_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if (word(0x80027518), word(0x80027524), word(0x80027528)) != (0x28E207D0, 0x0C00A1E9, 0x00E02821):
        raise RuntimeError("C255N: tile band test 0x80027518 is not Driver 1's: %08X %08X %08X"
                           % (word(0x80027518), word(0x80027524), word(0x80027528)))
    if img[0x80012058 - base: 0x80012058 - base + 12] != b"CD_newmedia:" or img[0x80012088 - base: 0x80012088 - base + 12] != b"CD_newmedia:":
        raise RuntimeError("C255N: cave 0x80012058 is not the CD_newmedia texts")
    words = asm(C255N_CAVE, c655_cave_code() if C655_ON else c255n_code())   # C655 (#229): superset of C255N
    assert C255N_CAVE + 4 * len(words) <= C255N_END, len(words)
    out = [(C255N_CAVE + 4 * k, word(C255N_CAVE + 4 * k), w, "C255N cave %d" % k) for k, w in enumerate(words)]
    out.append((0x80027518, 0x28E207D0, asm(0x80027518, ["slti v0, a3, 0x2000"])[0], "C255N: band test admits the cave"))
    out.append((0x80027524, 0x0C00A1E9, asm(0x80027524, ["j 0x%x" % C255N_CAVE])[0], "C255N: near call -> cave NB"))
    out.append((0x80027528, 0x00E02821, 0, "C255N: (delay slot: a1 stays for the mid path)"))
    return out


def c255n_seeds():
    return [C255N_CAVE]


# --- C181 stage 4: own Survival score tables for the new maps (Infrastructure #9 02.11.; NOTES 'C181 stage 4') -------------
# H = 0x80093A00 (zero block, above the project words; zero in every RAM dump): 'C181' + 5 tables x 0x3C (0 Newtown, 1 Chicago,
# 2 Havana, 3 Las Vegas, 4 Rio) + byte sum. The intr setup's clear (0x80077898 memclr(0x80093310, 0x41A words), at boot and after
# every FMV via 0x8006D56C) stops at 0x80093A00 (0x1BC words): H survives a session (the interrupt stack above keeps working,
# it never needed zeroing). Caves: A = the C183 printf block tail 0x8007B8F8.. (SWIN), B = a dead libgpu function
# 0x80074DA8..0x80074FA0 (no reference in any mirror / overlay: scratch c181c/refscan.py) for SWOUT, CAVS, CAVL, VGET, VCNT.
# Sites in FRONTEND / MCARD are written by the plugin (host-only; M8: FRONTEND / MCARD disc patches). CHI_C181S4_EXE=0: none.
C181S4_ON = os.environ.get("CHI_C181S4_EXE", "1") != "0"   # default on since probe candidate d2 cities 21 (Strategy 02.11.)
C181S4_A, C181S4_A_END = 0x8007B8F8, 0x8007B9F8
C181S4_B, C181S4_B_END = 0x80074DA8, 0x80074FA0

H = 0x80093A00          # magic 'C181' (0x31383143), 5 tables x 0x3C (0 Newtown, 1 Chicago, 2 Havana, 3 Las Vegas, 4 Rio), sum
H_TAB, H_SUM, H_END = H + 4, H + 0x130, H + 0x134
SWPF, SWPA, VWF = 0x800937FC, 0x80093800, 0x80093804   # VWF: plugin set the viewer's 9-name table (rows 4..8 allowed)    # plugin: 1 + table of the selected new-map Survival (0 none); active swap
LA_ROW = 0x80086964                    # Driver 1's Survival table row 2 (LA) = 0x800868EC + 2 x 0x3C
MAGIC_HI, MAGIC_LO = 0x3138, 0x3143

def xchg(tag):   # exchange LA's row with H table (t1 = 1 + index); keeps a0 / a1 / v0; uses t2..t9
    return ["addiu t2, t1, -1", "sll t3, t2, 6", "sll t2, t2, 2", "subu t3, t3, t2",          # t3 = index x 0x3C
            "lui t4, 0x8009", "addiu t4, t4, %#x" % (H_TAB & 0xFFFF), "addu t4, t4, t3",  # H table
            "lui t5, 0x8008", "addiu t5, t5, %#x" % (LA_ROW & 0xFFFF), "addiu t6, t5, 0x3c",
            "X%s:" % tag, "lw t7, 0(t5)", "lw t8, 0(t4)", "addiu t5, t5, 4", "sw t8, -4(t5)", "sw t7, 0(t4)",
            "bne t5, t6, X%s" % tag, "addiu t4, t4, 4"]

def hinit(tag):  # H magic missing -> empty tables + magic (keeps a0..a3 / v0)
    return ["lui t4, 0x8009", "lw t2, %#x(t4)" % (H & 0xFFFF), "lui t3, %#x" % MAGIC_HI, "ori t3, t3, %#x" % MAGIC_LO,
            "beq t2, t3, I%s" % tag, "addiu t5, t4, %#x" % (H_TAB & 0xFFFF), "sw t3, %#x(t4)" % (H & 0xFFFF),
            "addiu t6, t4, %#x" % (H_SUM & 0xFFFF),
            "Z%s:" % tag, "addiu t5, t5, 4", "bne t5, t6, Z%s" % tag, "sw zero, -4(t5)",
            "I%s:" % tag]

def swin():      # FRONTEND 0x801C4BFC 'jal 0x8006E418' (getter: a0 type, a1 row) -> jal SWIN
    return (["SWIN:", "lui t0, 0x8009", "lw t1, %#x(t0)" % (SWPF & 0xFFFF), "addiu t2, zero, 0x13", "beq t1, zero, SWGO",
             "nop", "bne a0, t2, SWGO", "addiu t2, zero, 2", "bne a1, t2, SWGO", "nop",
             "sw t1, %#x(t0)" % (SWPA & 0xFFFF)] + hinit("S") + xchg("S") + ["SWGO:", "j 0x8006e418", "nop"])

def swout():     # FRONTEND 0x801C4CE4 'lw ra, 0x28(sp)' -> 'j SWOUT' (its delay slot 0x801C4CE8 'lw s3' runs first)
    return (["SWOUT:", "lui t0, 0x8009", "lw t1, %#x(t0)" % (SWPA & 0xFFFF), "nop", "beq t1, zero, SWBK", "nop",
             "sw zero, %#x(t0)" % (SWPA & 0xFFFF)] + xchg("O") + ["SWBK:", "lw ra, 0x28(sp)", "j 0x801c4cec", "nop"])

def caves():     # MCARD 0x800E8624 'j 0x800E8814' -> 'j CAVS' (a3 = dst + 0x5E0, the checksum word already stored)
    s = (["CAVS:"] + hinit("C") +
         ["addiu t5, t4, %#x" % (H_TAB & 0xFFFF), "addiu t6, t4, %#x" % (H_SUM & 0xFFFF), "move t2, zero",
          "CS1:", "lbu t7, 0(t5)", "addiu t5, t5, 1", "bne t5, t6, CS1", "addu t2, t2, t7",
          "sw t2, %#x(t4)" % (H_SUM & 0xFFFF), "addiu t5, t4, %#x" % (H & 0xFFFF), "addiu t6, t4, %#x" % (H_END & 0xFFFF),
          "CS2:", "lw t7, 0(t5)", "addiu t5, t5, 4", "sw t7, 4(a3)", "bne t5, t6, CS2", "addiu a3, a3, 4",
          "j 0x800e8814", "nop"])
    return s

def cavel():     # MCARD 0x800E9B54 'j 0x800E9C30' (Hi-Scores load; a2 = card data + 0x5E0) -> 'j CAVL'
    return (["CAVL:", "lui t4, 0x8009", "addiu t3, a2, 4", "lw t1, 0(t3)", "lui t2, %#x" % MAGIC_HI, "ori t2, t2, %#x" % MAGIC_LO,
             "bne t1, t2, CLR", "addiu t5, t3, 4", "addiu t6, t3, 0x130", "move t2, zero",
             "CL1:", "lbu t7, 0(t5)", "addiu t5, t5, 1", "bne t5, t6, CL1", "addu t2, t2, t7",
             "lw t7, 0(t6)", "nop", "bne t7, t2, CLR", "addiu t6, t3, 0x134",
             "addiu t5, t4, %#x" % (H & 0xFFFF),
             "CL2:", "lw t7, 0(t3)", "addiu t3, t3, 4", "sw t7, 0(t5)", "bne t3, t6, CL2", "addiu t5, t5, 4",
             "j 0x800e9c30", "nop",
             "CLR:", "lui t3, %#x" % MAGIC_HI, "ori t3, t3, %#x" % MAGIC_LO, "sw t3, %#x(t4)" % (H & 0xFFFF),
             "addiu t5, t4, %#x" % (H_TAB & 0xFFFF), "addiu t6, t4, %#x" % (H_SUM & 0xFFFF),
             "CL3:", "addiu t5, t5, 4", "bne t5, t6, CL3", "sw zero, -4(t5)",
             "j 0x800e9c30", "nop"])



def vget():      # FRONTEND High Scores viewer 0x801C7A70 'jal 0x8006E418' -> jal VGET: Survival rows 4..8 = the new tables
    return ["VGET:", "addiu t0, zero, 0x13", "bne a0, t0, VGO", "slti t0, a1, 4", "bne t0, zero, VGO",
            "addiu t1, a1, -4", "sll t2, t1, 6", "sll t1, t1, 2", "subu t2, t2, t1",
            "lui v0, 0x8009", "addiu v0, v0, %#x" % (H_TAB & 0xFFFF), "jr ra", "addu v0, v0, t2",
            "VGO:", "j 0x8006e418", "nop"]

def vcnt():      # viewer redraw 0x801C798C 'addiu v0, zero, 4' -> 'jal VCNT' (its delay slot 'sw v0, 0x2f28(v1)' runs first)
    return ["VCNT:", "lui t1, 0x8009", "lw t1, %#x(t1)" % (VWF & 0xFFFF), "addiu v0, zero, 4", "beq t1, zero, VC1",
            "addiu t0, zero, 2", "bne s5, t0, VC1", "nop", "addiu v0, zero, 9",
            "VC1:", "jr ra", "sw v0, 0x2f28(v1)"]


def c181s4_patches(exe_path):
    if not C181S4_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if word(C181S4_B) != 0x27BDFFD8 or word(0x80074F98) != 0x03E00008 or word(0x80074F9C) != 0x27BD0028:
        raise RuntimeError("C181 stage 4: unexpected words in cave B %08X" % C181S4_B)
    c183_check(word)
    if word(0x8007789C) != 0x2405041A:
        raise RuntimeError("C181 stage 4: clear length site 8007789C: %08X" % word(0x8007789C))
    a = asm(C181S4_A, swin()); b = asm(C181S4_B, swout() + caves() + cavel() + vget() + vcnt())
    assert C181S4_A + 4 * len(a) <= C181S4_A_END and C181S4_B + 4 * len(b) <= C181S4_B_END, (len(a), len(b))
    out = [(C181S4_A + 4 * k, word(C181S4_A + 4 * k), w, "C181s4 cave A %d" % k) for k, w in enumerate(a)]
    out += [(C181S4_B + 4 * k, word(C181S4_B + 4 * k), w, "C181s4 cave B %d" % k) for k, w in enumerate(b)]
    out.append((0x8007789C, 0x2405041A, asm(0x8007789C, ["addiu a1, zero, 0x1bc"])[0], "C181s4: intr clear stops at H 0x80093A00"))
    return out


def c181s4_labels():
    lab = {}
    for base, src in ((C181S4_A, swin()), (C181S4_B, swout() + caves() + cavel() + vget() + vcnt())):
        pc = base
        for ln in src:
            if ln.endswith(":"): lab[ln[:-1]] = pc
            else: pc += 4
    return lab


def apply(exe_in, exe_out):
    """Write the patched executable that `generate` compiles natively."""
    data = bytearray(open(exe_in, "rb").read())
    img, base = load_exe(exe_in)
    for pc, old, new, _note in all_patches(exe_in):
        off = 0x800 + pc - base
        assert struct.unpack_from("<I", data, off)[0] == old
        struct.pack_into("<I", data, off, new)
    open(exe_out, "wb").write(bytes(data))
    # C209 (Infrastructure #39): the shared recompiler input -> refresh the end-user text-reference table (c209_textref.inc,
    # compiled into driver_chicago.c at the next rebuild); a private output (scratch exe) leaves the table alone
    if os.path.abspath(exe_out) == os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..",
                                                                  "disc", "SLUS_008.42")):
        import c209_textref
        print("# C209 text reference: %d words (md5 %s)" % c209_textref.write(exe_in, exe_out))


def toml(exe_path, feature):
    lines = []
    for pc, old, new, note in all_patches(exe_path):
        b = lambda v: " ".join("%02x" % c for c in struct.pack("<I", v))
        lines += ["[[patch]]", 'feature = "%s"' % feature, 'target = "main_exe"',
                  "address = 0x%08X" % pc, 'expected = "%s"' % b(old), 'replace = "%s"   # %s' % (b(new), note), ""]
    return "\n".join(lines)


def load_delay_hazards(exe_path):
    """C86 (23.10.): R3000 load delay - the instruction right after a load still sees the register's OLD value (the
    recompiler models it). Returns (pc, load word, next word) for every patched load whose next instruction reads it."""
    img, base = load_exe(exe_path)
    img = bytearray(img)
    pat = all_patches(exe_path)
    for a, _o, n, _d in pat:
        struct.pack_into("<I", img, a - base, n)
    W = lambda a: struct.unpack_from("<I", img, a - base)[0]

    def reads(w):
        op, rs, rt = w >> 26, (w >> 21) & 31, (w >> 16) & 31
        if op == 0:
            f = w & 63
            return {rt} if f in (0, 2, 3) else ({rs} if f in (8, 9) else (set() if f in (16, 18) else {rs, rt}))
        if op in (2, 3, 15):
            return set()
        if op in (4, 5, 0x28, 0x29, 0x2A, 0x2B, 0x2E):
            return {rs, rt}
        return {rs}
    out, addrs = [], {p[0] for p in pat}
    for a in sorted(addrs | {x - 4 for x in addrs}):
        w, n = W(a), W(a + 4)
        if w >> 26 in (0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26) and (w >> 16) & 31 and (w >> 16) & 31 in reads(n):
            out.append((a, w, n))
    return out


# --- C249 smashed objects fly again (Infrastructure #65 08.11.; NOTES 'C249') ----------------------------------------------
# Driver 1's damaged-object ring 0x800B7F3C (8 x 0x18: cell object pointer, spin, velocity, saved x; damage_object
# FUN_80043270 = Driver 2's damage_object) is stepped by FUN_80042BD0 (= MoveSmashable_object) and drawn by FUN_8004287C
# (= DrawSmashable_sprites) only for pointers <= 0x01FFFFFF (Driver 1's cell objects in kuseg RAM). Since S4 the cell
# objects live in mod memory (0x9F00xxxx): a hit cone / box / barrier was removed with sparks + debris but never flew,
# spun and fell like Driver 1 / Driver 2 (user C249, probe 44). The limit becomes 0x9FFFFFFF (lui 0x1FF -> 0x9FFF; the
# ori 0xFFFF stays): kuseg and mod-memory pointers pass. Every city (Driver 1's own smash animation is back too).
# PS1 (M8): a PS1 build keeps the cell objects in RAM (no mod memory), where the original limit already holds.
C249_ON = os.environ.get("CHI_C249_EXE", "1") != "0"


def c249_patches(exe_path):
    if not C249_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    out = []
    for a, orig, new in ((0x80042BDC, 0x3C0801FF, 0x3C089FFF), (0x800428DC, 0x3C0201FF, 0x3C029FFF)):
        if word(a) not in (orig, new) or word(a + 4) not in (0x3508FFFF, 0x3442FFFF):
            raise RuntimeError("C249: smashed-object pointer limit at %08X is not Driver 1's" % a)
        out += rewrite(exe_path, a, [new], "C249: smashed-object pointer limit")
    return out


# --- C267 Driver 2's gravity in the Driver 2 cities (Infrastructure #65 08.11.; user Q108; NOTES 'C267') ---------------------
# StepOneCar 0x8001D7C4..E0 (every car: player, traffic, cops, the parked left car): acc y = LOW GRAVITY (0x8009D8E8) ?
# -0x1555 : -0x2AAA (Driver 1's -10922). Driver 2 (REDRIVER2 wheelforces.c GRAVITY_FORCE) = -7456 in a world 1.32x smaller:
# -9842 in ours. Patch (in place, 2 words): the load-delay nop 0x8001D7CC loads the zero-block word GD 0x800939E0
# (gp - 0x2D90) into at, the normal branch 0x8001D7D8 becomes v0 = at - 0x2AAA. GD = 0 (boot, every Driver 1 city, CHI_C267
# off) = Driver 1 exactly; the plugin writes 1080 (-> -9842) while a Driver 2 city runs. LOW GRAVITY keeps -0x1555. $at is
# not read after 0x8001D7DC in StepOneCar (checked to 0x8001DA00). PS1-native (M8: the level-load code writes GD).
C267_ON = os.environ.get("CHI_C267_EXE", "1") != "0"   # inert while GD = 0
C267_GD = 0x800939E0


def c267_patches(exe_path):
    if not C267_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if word(0x8001D7CC) not in (0, 0x8F81D270) or word(0x8001D7D8) not in (0x2402D556, 0x2422D556) \
            or word(0x8001D7E0) != 0xAE220034:
        raise RuntimeError("C267: StepOneCar gravity block 0x8001D7CC is not Driver 1's")
    return (rewrite(exe_path, 0x8001D7CC, asm(0x8001D7CC, ["lw at, -0x2d90(gp)"]), "C267: gravity delta GD")
            + rewrite(exe_path, 0x8001D7D8, asm(0x8001D7D8, ["addiu v0, at, -0x2aaa"]), "C267: gravity -0x2AAA + GD"))


# --- C255 / C241 near ground tiles: Driver 2's 4-corner (bilinear) 4 x 4 grid (Infrastructure #72 08.11.; NOTES 'C255-C257') ---
# Driver 1's near tile routine 0x800287A4 (tiles < 2000 in front of the camera) builds the 4 x 4 sub-quads of tile polygon types
# 0 / 1 with FUN_80027A4C, a PARALLELOGRAM grid: A + i (B - A) / 4 + j (D - A) / 4 from corners v0 / v1 / v3, uv likewise; the
# fourth corner v2 is never read. Driver 1's own tiles are parallelograms; Driver 2's ground quads often are not (kerb corners,
# crossings, pavement wedges: Rio models 214 / 215 v0 + v2 - v1 - v3 = 280 units, ~5 % of the placed 4 x 4 polygons in each
# Driver 2 city), so the grid misses a TRIANGLE at the v2 corner while the tile is near = the 'edge wedges' of the C255 sweep
# (#72: ray cast of the magenta pixels of Rio (119338, -97508) headings 1 / 3 onto the level's tiles: every hole pixel lies in
# such a polygon outside its parallelogram). Driver 2 (TileNxN / SubdivNxM) interpolates all four corners. Driver 1 has a
# 4-corner variant too (FUN_80029448, only for shape flags 0x42), but it never stores the vertex depths (stale SZ = nothing
# drawn, C234 cause 1). Fix (D2 way, D1's own 29448 arithmetic): the entry of 80027A4C jumps to cave BSET, which stores the
# per-row change of the along-row step, ((v2 - v3) >> 2 - (v1 - v0) >> 2) >> 2 for x / y / z and u0 + u2 - u1 - u3,
# v0 + v2 - v1 - v3 (1/16 texel units) for uv, in the free frame slots 0x18 / 0x1A / 0x1C / 0x1E / 0x2C; the row advance
# 0x80027C28 jumps to cave BROW, which adds them to the step slots 0 / 2 / 4 / 0x10 / 0x12 before Driver 1's own row update.
# The zero-block word BIL (0x800939E4) = 0 (boot, every Driver 1 city) -> BSET stores zeros = Driver 1's grid exactly; the plugin
# (CHI_C255_BIL) sets 1 in a Driver 2 city. Caves = two unreferenced library functions (refscan: no reference from the exe or the
# overlays, never compiled before): BSET 0x8007B08C..0x8007B160, BROW 0x800783B0..0x80078468, seeded. PS1-native (guest code +
# one RAM word; M8: the level-load code writes BIL). CHI_C255BIL_EXE=0: off.
C255BIL_ON = os.environ.get("CHI_C255BIL_EXE", "1") == "1"   # default ON since the #72 window (inert while BIL = 0)
C255BIL_GATE = 0x800939E4
C255BIL_SET, C255BIL_SET_END = 0x8007B08C, 0x8007B160
C255BIL_ROW, C255BIL_ROW_END = 0x800783B0, 0x80078468
C255BIL_UV, C255BIL_UV_END = 0x800785A4, 0x8007865C                   # BSET's uv half + BOFF (a third such function)


def c255bil_set_code():
    g = "%d(gp)" % (C255BIL_GATE - 0x80096770)
    xyz = []
    for c in (0, 2, 4):                                  # x / y / z: ((C - D) >> 2 - (B - A) >> 2) >> 2 (FUN_80029448's rounding)
        xyz += ["lh t5, %d(t3)" % c, "lh t6, %d(t4)" % c, "lh t7, %d(t2)" % c, "lh t8, %d(t1)" % c,
                "subu t5, t5, t6", "sra t5, t5, 2", "subu t7, t7, t8", "sra t7, t7, 2",
                "subu t5, t5, t7", "sra t5, t5, 2", "sh t5, %d(sp)" % (0x18 + c)]
    return (["lw t0, " + g, "andi t1, a0, 0xff", "beq t0, zero, BOFF",
             "sll t1, t1, 3",                             # delay: A offset
             "addu t1, t1, a3",                           # A = v0
             "srl t2, a0, 5", "andi t2, t2, 0x7f8", "addu t2, t2, a3",      # B = v1
             "srl t3, a0, 13", "andi t3, t3, 0x7f8", "addu t3, t3, a3",     # C = v2
             "srl t4, a0, 24", "sll t4, t4, 3", "addu t4, t4, a3"]          # D = v3
            + xyz
            + ["j BUV", "nop",
               "BUV:", "andi t5, a1, 0xff", "srl t6, a1, 16", "andi t6, t6, 0xff",  # u0, u1
               "andi t7, a2, 0xff", "srl t8, a2, 16", "andi t8, t8, 0xff",  # u2, u3
               "addu t5, t5, t7", "subu t5, t5, t6", "subu t5, t5, t8", "sh t5, 0x1e(sp)",
               "srl t5, a1, 8", "andi t5, t5, 0xff", "srl t6, a1, 24",      # v0, v1
               "srl t7, a2, 8", "andi t7, t7, 0xff", "srl t8, a2, 24",      # v2, v3
               "addu t5, t5, t7", "subu t5, t5, t6", "subu t5, t5, t8",
               "sh t5, 0x2c(sp)", "j 0x80027a54", "andi v0, a1, 0xff",   # delay: Driver 1's 0x80027A50
               "BOFF:", "sh zero, 0x18(sp)", "sh zero, 0x1a(sp)", "sh zero, 0x1c(sp)", "sh zero, 0x1e(sp)",
               "sh zero, 0x2c(sp)",
               "j 0x80027a54", "andi v0, a1, 0xff"])      # Driver 1's 0x80027A50 (moved: its slot holds the frame push)


def c255bil_row_code():
    add = []
    for st, inc in ((0, 0x18), (2, 0x1A), (4, 0x1C), (0x10, 0x1E), (0x12, 0x2C)):
        add += ["lhu v0, %d(sp)" % st, "lhu at, %d(sp)" % inc, "nop", "addu v0, v0, at", "sh v0, %d(sp)" % st]
    return (add                                          # entered after 0x80027C2C 'lhu v1, 0xc(sp)' (the j's delay slot)
            + ["lhu v0, 8(sp)", "nop", "addu t9, t9, v0", "addu t7, t7, v1",          # Driver 1's 0x80027C28..0x80027C48
               "lhu v0, 0xa(sp)", "lhu v1, 0x16(sp)", "addu t8, t8, v0", "lhu v0, 0x14(sp)", "addu s1, s1, v1",
               "j 0x80027c4c", "nop"])                   # 0x80027C4C beqz t5 / delay addu s2, s2, v0


def c255bil_patches(exe_path):
    if not C255BIL_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if (word(0x80027A4C), word(0x80027A50), word(0x80027C28), word(0x80027C2C), word(0x80027C4C)) != \
            (0x27BDFFC0, 0x30A200FF, 0x97A20008, 0x97A3000C, 0x11A00022):
        raise RuntimeError("C255BIL: FUN_80027A4C is not Driver 1's: %08X %08X %08X %08X %08X" % (
            word(0x80027A4C), word(0x80027A50), word(0x80027C28), word(0x80027C2C), word(0x80027C4C)))
    if word(C255BIL_SET) != 0x3C020009 or word(C255BIL_ROW) != 0x27BDFFE8:
        raise RuntimeError("C255BIL: caves 0x8007B08C / 0x800783B0 are not the unreferenced library functions")
    if word(C255BIL_UV) != 0x27BDFFE8:
        raise RuntimeError("C255BIL: cave 0x800785A4 is not the unreferenced library function")
    out = []
    code = c255bil_set_code()
    k = code.index("BUV:")
    parts = [(C255BIL_SET, C255BIL_SET_END, code[:k], "BSET"), (C255BIL_UV, C255BIL_UV_END, code[k:], "BUV"),
             (C255BIL_ROW, C255BIL_ROW_END, c255bil_row_code(), "BROW")]
    for cave, end, lines, tag in parts:
        # labels of the other part: BUV / BOFF live in the second cave (absolute addresses for the branches)
        ext = []
        if tag == "BSET":
            boff = C255BIL_UV + 4 * [x for x in code[k:] if not x.endswith(":") or x in ("BOFF:",)].index("BOFF:")
            lines = [x.replace("BOFF", "0x%x" % boff).replace("j BUV", "j 0x%x" % C255BIL_UV) for x in lines]
        words = asm(cave, lines)
        assert cave + 4 * len(words) <= end, (tag, len(words))
        out += [(cave + 4 * k2, word(cave + 4 * k2), w, "C255BIL %s %d" % (tag, k2)) for k2, w in enumerate(words)]
    out.append((0x80027A4C, 0x27BDFFC0, asm(0x80027A4C, ["j 0x%x" % C255BIL_SET])[0], "C255BIL: 4x4 grid entry -> BSET"))
    out.append((0x80027A50, 0x30A200FF, asm(0x80027A50, ["addiu sp, sp, -0x40"])[0], "C255BIL: (delay: Driver 1's frame push)"))
    out.append((0x80027C28, 0x97A20008, asm(0x80027C28, ["j 0x%x" % C255BIL_ROW])[0], "C255BIL: row advance -> BROW"))
    return out


def c255bil_seeds():
    return [C255BIL_SET, C255BIL_UV, C255BIL_ROW]


# --- C283 far buildings with Extra draw (Infrastructure #85 09.11.; user probe 45 "buildings disappear at certain angles";
# NOTES 'C283') -----------------------------------------------------------------------------------------------------------------
# Extra draw walks a 27 x 27 window (radius 13 cells, ~40000 units), but C217 culls every object whose x or z offset from the
# camera leaves -32768..32767 (Driver 1 loads that offset into the GTE's 16-bit IR1..3). So buildings 33-40k away vanish when
# they lie along a world axis and stay when they lie diagonally: offline (scratch i85/xwrap.py, m45 _xd levels, random road
# poses x 32 headings) 24 % of the tall (> 2500) buildings in view and in the window are culled that way (Las Vegas 21 %).
# Driver 2 (DrawMapPSX) keeps its map vectors in 16 bits too, but in Driver 2 units (x 1.32 = ~43000 of ours) with a 60000
# far clip, so its whole PVS range draws. Fix (PS1-native, guest code + 1 zero-block word FARW 0x800939E8, plugin: 1 in a
# Driver 2 city): (1) cull_objects' XWRAP load moved to its first word (same result); the cell loop's call 0x8002CDFC goes to
# wrapper C283W, which for a plain building (shape / flags2 without sprite 0x4000, tile 0x400 / 0x80, light 4, special 8,
# 0x00800000 / 0x20000000 / 0xC0000000 lists) enters cull_objects at +4 with t9 = 0 (no axis cut; the cull itself halves the
# offset, valid to +-65535); everything else (trees, glows, lists whose drawers stay 16-bit) keeps C217's cut. (2) the world
# renderer 0x800307FC: a building whose x or z offset leaves 16 bits takes WFAR: offset halved into IR, MVMVA, camera-space
# position = MAC1..3 x 2 (32-bit TR; Driver 1 read the saturated IR) and the halved offset for the model-space camera vector
# (group back-face planes: approximate, only faces turned > ~70 degrees can flip at that range). FARW = 0 (every Driver 1
# city, every build without the plugin word): both hooks run Driver 1's / C217's path bit for bit. Caves: the unreferenced
# library function 0x80078468..0x800785A4 (between #72's BROW and BUV; refscan i85/refscan.py: no reference from the exe or
# the FRONTEND / MCARD / IVIEW / CRED / DTC overlays). CHI_C283_EXE=0: off (default ON since the #85 window).
C283_ON = os.environ.get("CHI_C283_EXE", "1") == "1"   # default ON since the #85 window (inert while FARW = 0)
C283_FARW = 0x800939E8
C283_FARW_GP = C283_FARW - 0x80096770
C283_CAVE, C283_CAVE_END = 0x80078468, 0x800785A4
C283_CALL = 0x8002CDFC                 # cell loop: jal cull_objects (delay: move a0, s0; s1 = model, a1 = radius)
C283_WR = 0x80030824                   # world renderer: mtc2 t0, IR1 (after the three offset subs)
C283_MASK = 0xE080448C                 # not a plain building: 0xC0000000 | 0x20000000 | 0x00800000 | 0x4000 | 0x400 | 0x80 | 8 | 4
# C546 (Infrastructure #186, 20.11.; user probe 55: the Las Vegas pyramid deforms with view / distance, worst far away): Driver 1
# loads the 32-bit object -> camera offset into IR and reads the rotated result back from the SATURATED IR1..3 (lcir / MVMVA
# lm=0): an object whose camera-space x / y / z leaves +-32767 is drawn with a clamped translation (wrong place / size; the
# pyramid's 4 face models at 33-47k lateral / depth bent its silhouette), and the model-space camera vector for the group
# back-face planes saturates the same way. Driver 2 (REDRIVER2 ASM/rndrasm.c Apply_InvCameraMatrixSetTrans, PSX branch:
# gte_ldsv + gte_lcir + gte_stlvl = the 32-bit MAC) keeps the unsaturated value. CHI_C546_EXE=1 (default OFF): WFAR's test
# becomes |x| + |z| >= C546_LIM 0x7000 (a rotated component can leave 16 bits only when |x| + |y| + |z| >= 0x8000; 4096 is left
# for |y|) instead of 'x or z leaves 16 bits', so every such object takes C283's FAR path (offset halved, MVMVA, TR = MAC x 2: exact to one unit; the halved
# model-space vector for the group planes). Objects nearer than that keep Driver 1's path bit for bit; FARW = 0 (Driver 1 cities)
# unchanged. PS1-native (guest code in the C283 cave).
C546_ON = os.environ.get("CHI_C546_EXE", "1") == "1"   # #214 window 24.11.: default ON (=0 off)
C546_LIM = int(os.environ.get("CHI_C546_LIM", "28672"))  # |x| + |z| limit (0x7000: leaves 4096 for |y|; the cave has 1 word left)


def c283_code():
    g = "%d(gp)" % C283_FARW_GP
    w = ["C283W:", "lw t8, " + g, "lw t7, 0(s1)",                  # FARW; model shape | flags2 << 16
         "beq t8, zero, PLAIN", "lui t8, 0x%x" % (C283_MASK >> 16),
         "ori t8, t8, 0x%x" % (C283_MASK & 0xFFFF), "and t7, t7, t8",
         "beq t7, zero, BLD", "nop",
         "PLAIN:", "j 0x8002c5f0", "nop",                             # C217 cull (XWRAP from memory), returns to the cell loop
         "BLD:", "j 0x8002c5f4", "addu t9, zero, zero"]               # cull_objects after its XWRAP load: no axis cut
    f = ["WFAR:", "nop",                                             # load delay: at = FARW (loaded in the hook's delay slot)
         "beq at, zero, NEAR", "srl t9, t3, 3"]                      # Driver 1's 0x80030830
    if C546_ON:                                                      # C546: |x| + |y| + |z| >= 0x8000 -> FAR
        f += ["sra t7, t0, 31", "xor t8, t0, t7", "subu t8, t8, t7",
              "sra t7, t2, 31", "xor at, t2, t7", "subu at, at, t7", "addu t8, t8, at",
              "sltiu t7, t8, %d" % C546_LIM, "beq t7, zero, FAR", "nop"]
    else:
        f += ["addiu t7, t0, 0x4000", "addiu t7, t7, 0x4000", "addiu t8, t2, 0x4000", "addiu t8, t8, 0x4000",
              "or t7, t7, t8", "srl t7, t7, 16", "bne t7, zero, FAR", "nop"]
    f += [
         "NEAR:", ".word 0x48884800", ".word 0x48895000",           # mtc2 t0 / t1 -> IR1 / IR2 (Driver 1's 0x80030824 / 28)
         ".word 0x488A5800",                                          # mtc2 t2 -> IR3 (0x8003082C)
         "j 0x80030830", "nop",                                       # back at Driver 1's srl / andi t9 (2 words before the MVMVA)
         "FAR:", "sra t0, t0, 1", "sra t1, t1, 1", "sra t2, t2, 1",
         ".word 0x48884800", ".word 0x48895000", ".word 0x488A5800",
         "andi t9, t9, 0x7e0", "lui a0, 0xa", ".word 0x4A4DE012",    # Driver 1's MVMVA (camera matrix x offset)
         "addiu a0, a0, 0x668c", "addu a0, a0, t9",
         "lw t4, 0(a0)", "lw t5, 4(a0)", "lw t6, 8(a0)", "lw t7, 0xc(a0)", "lw t8, 0x10(a0)",
         ".word 0x4801C800", ".word 0x4803D000", ".word 0x4802D800",  # mfc2 at / v1 / v0 = MAC1..3 (32-bit, unsaturated)
         "sll at, at, 1", "sll v1, v1, 1",
         "j 0x80030868", "sll v0, v0, 1"]                             # Driver 1's ctc2 TR / rotation from 0x80030868 on
    return w + f


# --- C545E event models with more than 127 vertices (Infrastructure #186 20.11.; user probe 55: 'M7 Caine's compound trucks
# stretch across the screen', snapshots 59 / 60) ---------------------------------------------------------------------------------
# Driver 1's event model drawer FUN_8002E6B8 (DrawEvents 0x80031AE0 -> trains, M7's LORRY trucks via C240's records) keeps the
# vertices' screen points at 0x1F800044 + 4 i and their depths (SZ >> 3, then rebased in place by the loop 0x8002EAA0) at
# 0x1F800240 + 2 i: for more than 127 vertices the depth array runs over the screen points of vertices 127.. (Chicago's LORRY
# has 144: the rebase loop wrote depths into them -> corners far off screen = the stretched truck boxes). Driver 2 draws per
# polygon (REDRIVER2 draw.c / models: no shared point cache), so its event models may have more. CHI_C545E_EXE=1 (default OFF):
# the depth array starts at max(0x240, 0x44 + 4 N) (N = model +0xC vertices; <= 158 fit the 1 KB scratchpad): N <= 127 = Driver
# 1's 0x240 exactly, so every Driver 1 event model is drawn bit for bit (no city gate). Sites: 0x8002E6D4 'lui s5' -> j CAV (its
# delay slot 'ori s5' is harmless, CAV sets s5); 0x8002E768 / 6C 'lui / ori a1, 0x1F800240' -> 'move a1, s5; nop' (the write
# pointer of the same array; s5 is also what the handlers get via 0x1F80001C). Cave CAV = 10 words at 0x80093B34 (zero block
# between C181S4's H end 0x80093B34 and C183's array 0x80093B60: refscan 0 inbound, zero in .orig and all 73 probe-55 RAM
# dumps; the lower intr stack like R4 = needs C181S4). PS1-native (guest code).
C545E_EXE = os.environ.get("CHI_C545E_EXE", "1") == "1"   # #214 window 24.11.: default ON (=0 off)
C545E_CAV, C545E_END = 0x80093B34, 0x80093B5C   # 10 words; 0x80093B5C = C546OT's OTCS word


def c545e_patches(exe_path):
    if not C545E_EXE:
        return []
    if not C181S4_ON:
        raise RuntimeError("C545E: cave 0x80093B34 needs C181S4 (the intr clear must stop at 0x80093A00)")
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    exp = {0x8002E6D4: asm(0x8002E6D4, ["lui s5, 0x1f80"])[0], 0x8002E6D8: asm(0x8002E6D8, ["ori s5, s5, 0x240"])[0],
           0x8002E768: asm(0x8002E768, ["lui a1, 0x1f80"])[0], 0x8002E76C: asm(0x8002E76C, ["ori a1, a1, 0x240"])[0]}
    for a, w in exp.items():
        if word(a) != w:
            raise RuntimeError("C545E: %08X is not Driver 1's event drawer word" % a)
    cw = asm(C545E_CAV, ["lhu t9, 0xc(a0)", "lui s5, 0x1f80", "sll t9, t9, 2", "addiu t9, t9, 0x44",
                         "sltiu at, t9, 0x240", "beq at, zero, BIG", "nop", "addiu t9, zero, 0x240",
                         "BIG:", "j 0x8002e6dc", "or s5, s5, t9"], C545E_END)
    out = [(C545E_CAV + 4 * k, word(C545E_CAV + 4 * k), w, "C545E cave %d" % k) for k, w in enumerate(cw)]
    if any(o != 0 for _a, o, _w, _n in out):
        raise RuntimeError("C545E: cave 0x80093B34 is not free")
    out.append((0x8002E6D4, exp[0x8002E6D4], asm(0x8002E6D4, ["j %#x" % C545E_CAV])[0], "C545E: depth array base -> CAV"))
    out.append((0x8002E768, exp[0x8002E768], asm(0x8002E768, ["addu a1, s5, zero"])[0], "C545E: depth write pointer = s5"))
    out.append((0x8002E76C, exp[0x8002E76C], 0, "C545E: nop"))
    return out


# --- C546 the Las Vegas pyramid vanishes far away (Infrastructure #186 20.11.; NOTES '#186 C546 round 3') -------------------------
# world_renderer 0x800307FC puts a model's SORTED polygons into OT slot v0 = min(depth / 2, 0x3ffc) (0x80030970) and builds its
# UNSORTED groups as a private chain that the object's end (0x80030BCC..D8) stores into slot t9 = min(v0 + 0x1000, 0x3ffc)
# (0x80030988), restoring the slot's old head it saved at the start (0x800309A0..A8). At camera depth >= 32760 both clamp to
# 0x3ffc = the SAME slot, so that final store overwrites the slot head with the saved one and drops every sorted polygon linked
# there meanwhile (OT write trace: the 46 pyramid prims linked into 0x...41FC by 0x800304BC, then unlinked by 0x80030BD8). Driver 1's
# 19 x 19 window never reaches 32760; Driver 2's landmarks (the pyramid, model 788 x 4, listed in every cell its 27k sphere covers)
# do -> the pyramid vanished face by face when it was straight ahead (REDRIVER2: no shared slot, ot + 8 + z >> 1). CHI_C546OT_EXE=1
# (default OFF): the sorted clamp comes from OTCS 0x80093B5C (image value 0x3FFC = Driver 1 bit for bit; plugin CHI_C546=1 writes
# 0x3FF8 in a Driver 2 city, so t9 > v0 always). Words: 0x80030964 (beqz delay nop) -> lw t7, OTCS(gp); 0x8003096C move v0, t7 ->
# addiu v0, zero, 0x80 (t7 was 0x80 there); 0x80030970 addiu t7, 0x3ffc -> nop (the load delay). No cave. PS1-native.
C546OT_EXE = os.environ.get("CHI_C546OT_EXE", "1") == "1"   # #214 window 24.11.: default ON (=0 off)
C546_OTCS = 0x80093B5C


def c546ot_patches(exe_path):
    if not C546OT_EXE:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    g = C546_OTCS - 0x80096770
    old = {0x80030964: 0, 0x8003096C: asm(0x8003096C, ["move v0, t7"])[0], 0x80030970: asm(0x80030970, ["addiu t7, zero, 0x3ffc"])[0]}
    for a, w in old.items():
        if word(a) != w:
            raise RuntimeError("C546OT: %08X is not Driver 1's world renderer word" % a)
    if word(C546_OTCS) != 0:
        raise RuntimeError("C546OT: OTCS 0x80093B5C is not free")
    return [(C546_OTCS, 0, 0x3FFC, "C546OT: OTCS image value = Driver 1's sorted OT clamp"),
            (0x80030964, 0, asm(0x80030964, ["lw t7, %d(gp)" % g])[0], "C546OT: sorted OT clamp from OTCS"),
            (0x8003096C, old[0x8003096C], asm(0x8003096C, ["addiu v0, zero, 0x80"])[0], "C546OT: min slot 0x80 (t7 is OTCS now)"),
            (0x80030970, old[0x80030970], 0, "C546OT: nop (load delay)")]


def c545e_seeds():
    return [C545E_CAV] if C545E_EXE else []


def c283_patches(exe_path):
    if not C283_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if (word(C283_CALL), word(C283_CALL + 4), word(C283_WR), word(C283_WR + 4), word(0x80030830), word(0x80030868)) != \
            (0x0C00B17C, 0x02002021, 0x48884800, 0x48895000, 0x000BC8C2, 0x48C12800):
        raise RuntimeError("C283: cell loop call / world renderer are not Driver 1's")
    if not _c306_cave_ok(word, C283_CAVE, C283_CAVE_END, 0x27BDFFE0) or word(C283_FARW) != 0:   # C306: R4 when relocated
        raise RuntimeError("C283: cave 0x80078468 is not the unreferenced library function, or FARW is not free")
    code = asm(C283_CAVE, c283_code())
    assert C283_CAVE + 4 * len(code) <= C283_CAVE_END, len(code)
    lab = C283_CAVE + 4 * [x for x in c283_code() if not x.endswith(":") or x == "WFAR:"].index("WFAR:")
    out = [(C283_CAVE + 4 * k, word(C283_CAVE + 4 * k), w, "C283 cave %d" % k) for k, w in enumerate(code)]
    out.append((C283_CALL, 0x0C00B17C, asm(C283_CALL, ["jal 0x%x" % C283_CAVE])[0], "C283: cell loop cull -> C283W"))
    out.append((C283_WR, 0x48884800, asm(C283_WR, ["j 0x%x" % lab])[0], "C283: world renderer offset -> WFAR"))
    out.append((C283_WR + 4, 0x48895000, asm(C283_WR + 4, ["lw at, %d(gp)" % C283_FARW_GP])[0], "C283: (delay) at = FARW"))
    return out


def c283_seeds():
    code = c283_code()
    return [C283_CAVE, C283_CAVE + 4 * [x for x in code if not x.endswith(":") or x == "WFAR:"].index("WFAR:")]


# --- C277 Miami overpass decks drivable (Infrastructure #88 10.11.; user probe 45 review; NOTES 'C277 (#88)') ------------------
# Driver 1's Miami overpasses are scenery: no ground under a car on the deck. Driver 1 itself answers one rectangle in code
# (MapHeight / FindSurfaceD2: Frisco x -0x543A8..-0x50334, height -0x5DC). Same idea, from a table: both functions'
# entries jump to cave glue (delay slot = their own 'addiu sp'); DQ looks the query point up in DECK's quad list (gate word
# DECK 0x800939EC = guest pointer to {n, n x 64 B: minx, maxx, minz, maxz, ylim, ytop, x0 z0 x1 z1 x2 z2 x3 z3 x0 z0}; a hit
# needs the point inside the convex quad (4 cross products >= 0) and its y >= ylim = top - 450 (query points and answers are
# y UP in these two functions: top 1500, ylim 1050; Frisco's raised rectangle -1500 is a sunken one), so a car under the deck
# keeps the street). Hit: MapHeight returns top; FindSurfaceD2 returns 0x1000 with a flat normal (0, 0x1000, 0), out =
# (x, top, z), water flag 0x80096FFC = 0. Miss / DECK = 0 (every city but Pro Take a Ride Miami, every build without the
# plugin word): Driver 1's word 1 is run in the cave and the function goes on at +8 = Driver 1 bit for bit (t0 / t1 / t9 are
# dead at a C function's entry). Cave: the unreferenced library function 0x8007817C..0x800783B0 (right before #72's BROW;
# refscan i85/refscan.py: no jump / pointer / lui-addiu reference from the exe or the FRONTEND / MCARD / IVIEW / CRED / DTC
# overlays; Ghidra: no function, 0 xrefs). PS1-native; the plugin fills the table (assets/c277_decks.bin) and DECK.
# CHI_C277_EXE=0: off.
C277_ON = os.environ.get("CHI_C277_EXE", "1") == "1"   # default ON since the #88 window (inert while DECK = 0)
C277_DECK = 0x800939EC
C277_DECK_GP = C277_DECK - 0x80096770
C277_CAVE, C277_CAVE_END = 0x8007817C, 0x800783B0
C277_MH, C277_FS = 0x8001F5B0, 0x8001EEB4       # MapHeight / FindSurfaceD2
C277_V2 = os.environ.get("CHI_C277_V2", "1") == "1"   # #88 round 2: CreateCar spawn skip + 3 nops less (default ON since the #88 window 3; =0 = window-1 code)
C277_SPAWN_RA = 0x8001AFF4     # CreateCar FUN_8001AF2C's MapHeight call returns here: it fills only x / z (y = stack
                               # garbage), so a civilian spawned 'on' a deck when the garbage was >= ylim (#88 round 2):
                               # that query keeps Driver 1's street answer (AI roads never lie on a deck)


def _c277_code_v1():
    dq = ["DQ:", "lw t0, %d(gp)" % C277_DECK_GP, "nop",
          "beq t0, zero, NONE", "lw t1, 4(a0)",
          "nop", "slti t2, t1, 1000",
          "bne t2, zero, NONE", "lw t3, 0(t0)",
          "lw t4, 0(a0)", "lw t5, 8(a0)", "addiu t0, t0, 4",
          "LOOP:", "blez t3, NONE", "addiu t3, t3, -1",
          "lw t6, 0(t0)", "lw t7, 4(t0)", "slt t8, t4, t6", "bne t8, zero, NEXT", "slt t8, t7, t4",
          "bne t8, zero, NEXT", "lw t6, 8(t0)",
          "lw t7, 12(t0)", "slt t8, t5, t6", "bne t8, zero, NEXT", "slt t8, t7, t5",
          "bne t8, zero, NEXT", "lw t6, 16(t0)",                      # ylim
          "nop", "slt t8, t1, t6", "bne t8, zero, NEXT", "addiu v1, t0, 24",
          "addiu v0, zero, 4",
          "EDGE:", "lw t6, 0(v1)", "lw t7, 4(v1)", "lw t8, 8(v1)", "lw t2, 12(v1)",
          "subu t8, t8, t6", "subu t6, t4, t6", "subu t2, t2, t7", "subu t7, t5, t7",   # ex, px, ez, pz
          "mult t8, t7", "mflo t8", "nop", "nop", "mult t2, t6", "mflo t2",
          "subu t8, t8, t2", "bltz t8, NEXT", "addiu v0, v0, -1",
          "bne v0, zero, EDGE", "addiu v1, v1, 8",
          "lw v0, 20(t0)", "jr ra", "nop",                            # top
          "NEXT:", "beq zero, zero, LOOP", "addiu t0, t0, 64",
          "NONE:", "jr ra", "addu v0, zero, zero"]
    gm = ["GM:", "addu t9, ra, zero", "jal DQ", "nop", "addu ra, t9, zero",
          "bne v0, zero, MHIT", "nop",
          "j 0x%x" % (C277_MH + 8), "sw a0, 0x50(sp)",
          "MHIT:", "jr ra", "addiu sp, sp, 0x50"]
    gf = ["GF:", "addu t9, ra, zero", "jal DQ", "nop", "addu ra, t9, zero",
          "bne v0, zero, FHIT", "nop",
          "j 0x%x" % (C277_FS + 8), "addu t2, a0, zero",              # Driver 1's FindSurfaceD2 word 1 (move t2, a0)
          "FHIT:", "lw t6, 0(a0)", "lw t7, 8(a0)", "sw zero, 0(a1)", "addiu t8, zero, 0x1000", "sw t8, 4(a1)",
          "sw zero, 8(a1)", "sw t6, 0(a2)", "sw v0, 4(a2)", "sw t7, 8(a2)",
          "sw zero, 0x88c(gp)",                                       # 0x80096FFC water flag off
          "addiu sp, sp, 0x58", "jr ra", "addiu v0, zero, 0x1000"]
    return dq + gm + gf




# C343 (Infrastructure #110 11.11., user probe 48 155503: "the one that leads from the water up does not [drive]: the player needs
# to drive up the bridge smoothly"): exe c277 v3 = sloped quads for the 6 ramps (model 78) up to the decks. Table (plugin, layout
# v3 when it finds C277_V3_MARK): {n | nramp << 16, n x 72 B: minx, maxx, minz, maxz, K, top, x0 z0 .. x3 z3, x0 z0, nx | nz << 16,
# ny}; the nramp ramp entries come first. A query below y 1000 walks only them (the flat decks need y >= 1000 as before); after the
# 4 edge tests t8 = edge 3's cross product = |e3| x the distance from the quad's low edge, so height = top + hi32(t8 x K) (K = slope
# x 2^32 / |e3|; 0 = flat deck) and the hit needs y >= height - 450 (the ylim test moved behind the edges). FindSurfaceD2 returns the
# entry's normal (flat decks (0, 4096, 0)). Same 88 words as v2 (no new cave; #119: R4's tail is stack): DQ is no subroutine any
# more, GF / GM enter it with t9 = 1 / 0 and its hit / miss ends branch to their returns. DQ = 0: Driver 1 bit for bit as before.
# CHI_C277_V3 default ON since #110's window 11.11. (=0 = v2).
C277_V3 = os.environ.get("CHI_C277_V3", "1") == "1"   # default ON since #110's window 11.11. (=0 = v2)
C277_V3_MARK = (14, 0x000B5C02)           # cave word 14 = DQ's srl t3, t3, 16 (the plugin builds the v3 table only when it reads this)


def _c277_code_v3():
    gf = ["GF:", "beq zero, zero, DQ", "addiu t9, zero, 1"]                # FindSurfaceD2 (its 'addiu sp' ran in the entry's delay)
    gm = ["GM:", "lui t8, 0x%x" % (C277_SPAWN_RA >> 16), "ori t8, t8, 0x%x" % (C277_SPAWN_RA & 0xFFFF),
          "beq ra, t8, MMISS", "addu t9, zero, zero"]                     # MapHeight; CreateCar's query (y garbage): street
    dq = ["DQ:", "lw t0, %d(gp)" % C277_DECK_GP, "lw t1, 4(a0)",     # query y (UP)
          "beq t0, zero, NONE", "slti t2, t1, 1000",
          "lw t3, 0(t0)",                                            # n | nramp << 16
          "lw t4, 0(a0)",
          "beq t2, zero, ALL", "lw t5, 8(a0)",
          "srl t3, t3, 16",                                          # y < 1000: the leading ramp entries only
          "ALL:", "andi t3, t3, 0xffff",
          "addiu t0, t0, 4",
          "LOOP:", "blez t3, NONE", "addiu t3, t3, -1",
          "lw t6, 0(t0)", "lw t7, 4(t0)", "slt t8, t4, t6", "bne t8, zero, NEXT", "slt t8, t7, t4",
          "bne t8, zero, NEXT", "lw t6, 8(t0)",
          "lw t7, 12(t0)", "slt t8, t5, t6", "bne t8, zero, NEXT", "slt t8, t7, t5",
          "bne t8, zero, NEXT", "addiu v1, t0, 24",
          "addiu v0, zero, 4",
          "EDGE:", "lw t6, 0(v1)", "lw t7, 4(v1)", "lw t8, 8(v1)", "lw t2, 12(v1)",
          "subu t8, t8, t6", "subu t6, t4, t6", "subu t2, t2, t7", "subu t7, t5, t7",   # ex, px, ez, pz
          "mult t8, t7", "mflo t8", "nop", "nop", "mult t2, t6", "mflo t2",
          "subu t8, t8, t2", "bltz t8, NEXT", "addiu v0, v0, -1",
          "bne v0, zero, EDGE", "addiu v1, v1, 8",
          "lw t2, 16(t0)", "lw v0, 20(t0)",                          # K, height at the low edge (y UP)
          "mult t8, t2", "mfhi t8",                                  # t8 = edge 3's cross product (|e3| x distance)
          "addu v0, v0, t8",
          "addiu t6, v0, -450", "slt t6, t1, t6",                    # y < height - 450: under the deck / ramp
          "bne t6, zero, NEXT", "nop",
          "bne t9, zero, FHIT", "lw t6, 0(a0)",                      # hit (delay: FHIT's first word, harmless for MapHeight)
          "jr ra", "addiu sp, sp, 0x50",                             # MapHeight returns the height
          "NEXT:", "beq zero, zero, LOOP", "addiu t0, t0, 72",
          "NONE:", "bne t9, zero, FMISS", "addu t2, a0, zero",       # Driver 1's FindSurfaceD2 word 1 (t2 is dead in MapHeight)
          "MMISS:", "j 0x%x" % (C277_MH + 8), "sw a0, 0x50(sp)",      # Driver 1's MapHeight word 1
          "FMISS:", "j 0x%x" % (C277_FS + 8), "nop",
          "FHIT:", "lw t7, 8(a0)",
          "lh t8, 64(t0)", "lh t2, 66(t0)", "sw t8, 0(a1)",          # normal x
          "lw t8, 68(t0)", "sw t2, 8(a1)", "sw t8, 4(a1)",           # normal z, y
          "sw t6, 0(a2)", "sw v0, 4(a2)", "sw t7, 8(a2)",
          "sw zero, 0x88c(gp)",                                      # 0x80096FFC water flag off
          "addiu sp, sp, 0x58", "jr ra", "addiu v0, zero, 0x1000"]
    return gf + gm + dq


def c277_code():
    if C277_V3:
        return _c277_code_v3()
    if not C277_V2:
        return _c277_code_v1()   # as applied in disc exe eb1676d5 (#88 window 1)
    dq = ["DQ:", "lw t0, %d(gp)" % C277_DECK_GP, "lw t1, 4(a0)",     # query y (UP: FindSurfaceD2's own sea test y < 220)
          "beq t0, zero, NONE", "slti t2, t1, 1000",                 # every deck's ylim is >= 1000 up
          "bne t2, zero, NONE", "lw t3, 0(t0)",                      # n
          "lw t4, 0(a0)", "lw t5, 8(a0)", "addiu t0, t0, 4",
          "LOOP:", "blez t3, NONE", "addiu t3, t3, -1",
          "lw t6, 0(t0)", "lw t7, 4(t0)", "slt t8, t4, t6", "bne t8, zero, NEXT", "slt t8, t7, t4",
          "bne t8, zero, NEXT", "lw t6, 8(t0)",
          "lw t7, 12(t0)", "slt t8, t5, t6", "bne t8, zero, NEXT", "slt t8, t7, t5",
          "bne t8, zero, NEXT", "lw t6, 16(t0)",                      # ylim
          "addiu v1, t0, 24", "slt t8, t1, t6", "bne t8, zero, NEXT", "addiu v0, zero, 4",   # y < ylim: under the deck
          "EDGE:", "lw t6, 0(v1)", "lw t7, 4(v1)", "lw t8, 8(v1)", "lw t2, 12(v1)",
          "subu t8, t8, t6", "subu t6, t4, t6", "subu t2, t2, t7", "subu t7, t5, t7",   # ex, px, ez, pz
          "mult t8, t7", "mflo t8", "nop", "nop", "mult t2, t6", "mflo t2",
          "subu t8, t8, t2", "bltz t8, NEXT", "addiu v0, v0, -1",
          "bne v0, zero, EDGE", "addiu v1, v1, 8",
          "lw v0, 20(t0)", "jr ra", "nop",                            # top
          "NEXT:", "beq zero, zero, LOOP", "addiu t0, t0, 64",
          "NONE:", "jr ra", "addu v0, zero, zero"]
    gm = ["GM:", "lui t8, 0x%x" % (C277_SPAWN_RA >> 16), "ori t8, t8, 0x%x" % (C277_SPAWN_RA & 0xFFFF),
          "beq ra, t8, MMISS", "addu t9, ra, zero",                   # CreateCar's query (y = stack garbage): street
          "jal DQ", "nop", "addu ra, t9, zero",
          "bne v0, zero, MHIT", "nop",
          "MMISS:", "j 0x%x" % (C277_MH + 8), "sw a0, 0x50(sp)",      # Driver 1's MapHeight word 1
          "MHIT:", "jr ra", "addiu sp, sp, 0x50"]
    gf = ["GF:", "addu t9, ra, zero", "jal DQ", "nop", "addu ra, t9, zero",
          "bne v0, zero, FHIT", "nop",
          "j 0x%x" % (C277_FS + 8), "addu t2, a0, zero",              # Driver 1's FindSurfaceD2 word 1 (move t2, a0)
          "FHIT:", "lw t6, 0(a0)", "lw t7, 8(a0)", "sw zero, 0(a1)", "addiu t8, zero, 0x1000", "sw t8, 4(a1)",
          "sw zero, 8(a1)", "sw t6, 0(a2)", "sw v0, 4(a2)", "sw t7, 8(a2)",
          "sw zero, 0x88c(gp)",                                       # 0x80096FFC water flag off
          "addiu sp, sp, 0x58", "jr ra", "addiu v0, zero, 0x1000"]
    return dq + gm + gf


def _c277_label(name):
    code = c277_code()
    return C277_CAVE + 4 * [x for x in code if not x.endswith(":") or x == name + ":"].index(name + ":")


def c277_patches(exe_path):
    if not C277_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if (word(C277_MH), word(C277_MH + 4), word(C277_FS), word(C277_FS + 4)) != (0x27BDFFB0, 0xAFA40050, 0x27BDFFA8, 0x00805021):
        raise RuntimeError("C277: MapHeight / FindSurfaceD2 entries are not Driver 1's")
    if not _c306_cave_ok(word, C277_CAVE, C277_CAVE_END, 0x27BDFFE0) or word(C277_DECK) != 0:   # C306: R4 when relocated
        raise RuntimeError("C277: cave 0x8007817C is not the unreferenced library function, or DECK is not free")
    code = asm(C277_CAVE, c277_code())
    assert C277_CAVE + 4 * len(code) <= C277_CAVE_END, len(code)
    out = [(C277_CAVE + 4 * k, word(C277_CAVE + 4 * k), w, "C277 cave %d" % k) for k, w in enumerate(code)]
    gm, gf = _c277_label("GM"), _c277_label("GF")
    out.append((C277_MH, 0x27BDFFB0, asm(C277_MH, ["j 0x%x" % gm])[0], "C277: MapHeight -> GM"))
    out.append((C277_MH + 4, 0xAFA40050, 0x27BDFFB0, "C277: (delay) addiu sp, sp, -0x50"))
    out.append((C277_FS, 0x27BDFFA8, asm(C277_FS, ["j 0x%x" % gf])[0], "C277: FindSurfaceD2 -> GF"))
    out.append((C277_FS + 4, 0x00805021, 0x27BDFFA8, "C277: (delay) addiu sp, sp, -0x58"))
    if C277_V3:                                                       # C343: the plugin's table-layout mark
        assert code[C277_V3_MARK[0]] == C277_V3_MARK[1], hex(code[C277_V3_MARK[0]])
    return out


def c277_seeds():
    return [C277_CAVE, _c277_label("GM"), _c277_label("GF")] if C277_ON else []


# --- C295P / RIO-5 area pages re-uploaded in the Driver 2 cities (Infrastructure #88 10.11.; NOTES 'C277 / C295 (#88)') -------
# The area-page callback 0x80033870 (17-sector page chunks) skips the whole upload (CLUT block 0x800338D4, texel chunks
# 0x80033A5C: `beq s0, v0` = target slot == tpageloaded[page] - 1) when the page is already resident in that slot; Driver 2's
# SendTPage has the same skip (spool.c 'slot != tpageloaded[tpage2send] - 1'). Both assume one content per page index; the
# converter's per-area page contents (texrepack CHI_PER_AREA) give one index other contents in other areas, so a page that
# stays resident kept the first area's texels / CLUTs (RIO-5: Rio night facades with area 6's bright CLUT in area 4). Fix: each
# skip branch -> a cave that skips only while TPGW (zero block 0x800939C4) = 0; plugin TPGW = 1 in a Driver 2 city (CHI_C295P).
# The CD read happened anyway; only the VRAM upload is added. TPGW 0 = Driver 1 bit for bit. Caves after C277's code in the
# same unreferenced library function. PS1-native. CHI_C295P_EXE=0: off.
C295P_ON = os.environ.get("CHI_C295P_EXE", "1") == "1"   # default ON since the #88 window (inert while TPGW = 0)
C295P_TPGW = 0x800939C4
C295P_CAVE = 0x800782E0
C295P_A, C295P_B = 0x800338D4, 0x80033A5C


def c295p_code():
    g = "lw at, %d(gp)" % (C295P_TPGW - 0x80096770)
    return ["PA:", g, "nop", "bne at, zero, PAGO", "nop", "bne s0, v0, PAGO", "nop", "j 0x80033ad8", "nop",   # skip
            "PAGO:", "j 0x800338dc", "nop",
            "PB:", g, "nop", "bne at, zero, PBGO", "nop", "bne s0, v0, PBGO", "nop", "j 0x80033a88", "nop",
            "PBGO:", "j 0x80033a64", "nop"]


def c295p_patches(exe_path):
    if not C295P_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if (word(C295P_A), word(C295P_A + 4), word(C295P_B), word(C295P_B + 4)) != (0x12020080, 0x24A54000, 0x1202000A, 0x00A32821):
        raise RuntimeError("C295P: area-page callback skips are not Driver 1's")
    if not _c306_cave_ok(word, C295P_CAVE, C295P_END, None) or word(C295P_TPGW) != 0:   # C306: R3 when relocated
        raise RuntimeError("C295P: cave function is not the unreferenced library function, or TPGW is not free")
    assert C306_ON or C277_CAVE + 4 * len(asm(C277_CAVE, c277_code())) <= C295P_CAVE
    code = asm(C295P_CAVE, c295p_code())
    assert C295P_CAVE + 4 * len(code) <= C295P_END, len(code)
    out = [(C295P_CAVE + 4 * k, word(C295P_CAVE + 4 * k), w, "C295P cave %d" % k) for k, w in enumerate(code)]
    pb = C295P_CAVE + 4 * [x for x in c295p_code() if not x.endswith(":") or x == "PB:"].index("PB:")
    out.append((C295P_A, 0x12020080, asm(C295P_A, ["j 0x%x" % C295P_CAVE])[0], "C295P: CLUT block skip -> PA"))
    out.append((C295P_B, 0x1202000A, asm(C295P_B, ["j 0x%x" % pb])[0], "C295P: texel chunk skip -> PB"))
    return out


def c295p_seeds():
    if not C295P_ON:
        return []
    return [C295P_CAVE, C295P_CAVE + 4 * [x for x in c295p_code() if not x.endswith(":") or x == "PB:"].index("PB:")]


# --- C268X detonation fireball / flash / sound (Infrastructure #89 10.11.; NOTES '#89 round 4') ------------------------------
# Driver 2's AddExplosion (BIG_BANG / HEY_MOMMA, bomberman.c; the U2 detonator and #90's bombs) draws a fireball, flashes the
# screen and plays an explosion. Driver 1 has exactly that for its bomb car: draw FUN_800669B8 (called from 0x800258B8 while
# 0x800970EC is set) = dome FUN_80066FF0((age & 31) << 7) at the midpoint of 0x800C6CD8 / 0x800C6CE8 (mesh built on first use,
# 0x80096E74), flash FUN_800493CC(c, c, 7) with c = (9 - age) * 0x181818 for age < 8; sim FUN_80066224 = sound
# FUN_8004D8B0(2, 0, 0, x, -y, z) at age 0 (channel 2 = the crash channel, also the car-object hits 0x80040430). Patch: the
# skip 0x800258B0 -> nop and the call 0x800258B8 -> jal FX; FX tail-calls FUN_800669B8 while 0x800970EC is set (Driver 1's bomb
# car bit for bit); else, while FXG (zero block 0x80093E00) != 0: sound when FXA (0x80093E04, the dome argument) = 0, the dome
# with FXA, the flash with FXC (0x80093E08, 0 = none). The plugin (u2_events2.c u2e2_fx_tick) owns the age and writes the
# arguments and 0x800C6CD8.. (only while 0x800970EC = 0). FXG = 0 (boot, every Driver 1 city, no detonation): FUN_80025748
# runs Driver 1's path (the cave's taken branch only clobbers temporaries that are dead at 0x800258C0). Cave: the 32 words
# after C295P's code in the same unreferenced library function. PS1-native (guest code; M8: the age / argument writes are
# plugin-side like the rest of U2). CHI_C268X_EXE=0: off.
C268X_ON = os.environ.get("CHI_C268X_EXE", "1") == "1"   # default ON since the #89 window (inert while FXG = 0)
C268X_FXG, C268X_FXA, C268X_FXC = 0x80093E00, 0x80093E04, 0x80093E08
C268X_CAVE = 0x80078330
C268X_SKIP, C268X_CALL = 0x800258B0, 0x800258B8


def c268x_code():
    g = lambda a: "%d(gp)" % (a - 0x80096770)
    return ["FX:", "lw at, " + g(C268X_FXG), "bne v0, zero, FXD1", "lui t2, 0x800c",    # Driver 1's bomb car: its own draw
            "beq at, zero, FXR", "lw a3, 0x6cd8(t2)",                                   # gate 0: nothing (a3: dead temp)
            "addiu sp, sp, -32", "sw ra, 28(sp)",
            "lw at, " + g(C268X_FXA), "lw t4, 0x6cdc(t2)", "bne at, zero, FXD", "lw t5, 0x6ce0(t2)",
            "sw t4, 16(sp)", "sw t5, 20(sp)", "addiu a0, zero, 2", "move a1, zero",     # age 0: FUN_8004D8B0(2, 0, 0, x, y, z)
            "jal 0x8004d8b0", "move a2, zero",
            "FXD:", "lw a0, " + g(C268X_FXA), "jal 0x80066ff0", "nop",                    # the dome
            "lw ra, 28(sp)", "lw a0, " + g(C268X_FXC), "addiu sp, sp, 32", "move a1, a0",
            "beq a0, zero, FXR", "addiu a2, zero, 7", "j 0x800493cc", "nop",            # the flash (tail call)
            "FXR:", "jr ra", "nop",
            "FXD1:", "j 0x800669b8", "nop"]


def c268x_patches(exe_path):
    if not C268X_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if (word(C268X_SKIP), word(C268X_SKIP + 4), word(C268X_CALL), word(C268X_CALL + 4)) != (0x10400003, 0, 0x0C019A6E, 0):
        raise RuntimeError("C268X: the bomb-car draw call 0x800258B0..BC is not Driver 1's")
    if not _c306_cave_ok(word, C268X_CAVE, C268X_END, None) or any(word(a) for a in (C268X_FXG, C268X_FXA, C268X_FXC)):
        raise RuntimeError("C268X: cave function is not the unreferenced library function, or FXG / FXA / FXC are not free")
    assert C306_ON or C295P_CAVE + 4 * len(asm(C295P_CAVE, c295p_code())) <= C268X_CAVE
    code = asm(C268X_CAVE, c268x_code())
    assert C268X_CAVE + 4 * len(code) <= C268X_END, len(code)
    out = [(C268X_CAVE + 4 * k, word(C268X_CAVE + 4 * k), w, "C268X cave %d" % k) for k, w in enumerate(code)]
    out.append((C268X_SKIP, 0x10400003, 0, "C268X: bomb-car draw skip -> nop (FX decides)"))
    out.append((C268X_CALL, 0x0C019A6E, asm(C268X_CALL, ["jal 0x%x" % C268X_CAVE])[0], "C268X: jal FUN_800669B8 -> jal FX"))
    return out


def c268x_seeds():
    return [C268X_CAVE] if C268X_ON else []


# --- C289 / C286 (Infrastructure #84 09.11., user probe 45) -------------------------------------------------------------------
# Cave C84 = libcd's CD_newmedia / CD_cachefile DEBUG texts 0x800120AC..0x8001213F ("sarching dir..", "\t%08x,..", "%d dir
# entries found", "dir not found", "searching..."): printed only when CD_debug (0x800952B0) >= 1 / 2, a word no code ever
# writes (ghq: 20 reads, 0 writes; 0 in game RAM) -> dead data, as C255N's error texts before it (C255N ends 0x800120AC).
# "." / ".." at 0x80012140 / 44 are READ by CD_cachefile (name compares): not in the cave. 37 words. Seeded.
C84_CAVE, C84_CAVE_END = 0x800120AC, 0x80012140
# C289 (cones not knocked over by the fire truck; snapshot Chicago 171111): Driver 1's car-vs-object test FUN_8003FF0C rejects
# an object when |car.y + obj.y| > obj height / 2 (0x8003FF64..7C) - around the car ORIGIN only. Driver 2's CarBuildingCollision
# (REDRIVER2 bcollide.c) widens it by the car's own box height (+ oBox.length[1] >> 1). Our scaled Driver 2 trucks / buses rest
# with the origin far higher than a Driver 1 car (C232 YH: fire engine 341, Driver 1's rows 165): a low cone / barrier sat
# entirely below the window and was never hit. YCV: the half height + max(0, YH[model] - 165) (YH = C232's 8 int16 at
# 0x80093980 by car +2 & 7, plugin per level; cars 0..24 only, not the 0x19 collider) = every car's window starts at its own
# road level like a Driver 1 car's. YH zero (Driver 1 cities, Driver 1 cars, C232 off) = Driver 1 exact. PS1-native.
C289_ON = os.environ.get("CHI_C289_EXE", "1") != "0"     # default ON since the shared window #84 10.11. (runner c289_cones)
C289_BASE = 165                                          # Driver 1's rest height (exe cosmetics rows +66: -165)
# C286 (cheats TANK / ONE HIT): Driver 1's damage routine FUN_8003FAE8 (car, zone, amount, flag) scales the PLAYER car's amount
# by 0x800977B0 (4096 = 1:1) before it adds it to the total (+0x17C, wreck at 0x80096E7C = 22000; HUD bar) and the zone (dents).
# DMGX (zero block 0x80093990, plugin cheats menu; bit 0 TANK, bit 1 ONE HIT): TANK = amount / 5 (mult 0x33333334, HI) = the
# capacity x 5; ONE HIT = amount x 100 (clamped to 0x7FFF, the routine's own cap) = capacity - 99 %. In place: 0x8003FB08..2C
# without the lui / load-delay nop, then 'j DCV' (FUN_8003FAE8 is a leaf: no jal); DMGX 0 = Driver 1's amount exactly.
# C190 table rows TANK (bit 19), ONE HIT (bit 20). PS1-native (the menu's word as every cheat).
C286_ON = os.environ.get("CHI_C286_EXE", "1") != "0"     # default ON since the shared window #84 10.11. (runner c286_damage)
C286_DMGX = 0x80093990


def c289_code():
    yh = C232_YH - 0x80096770
    return ["YCV:", "addu v0, v0, v1", "lbu v1, 0(s2)", "sra v0, v0, 1",        # h / 2 (Driver 1), car id
            "sltiu v1, v1, 25", "beq v1, zero, YR", "lbu v1, 2(s2)", "nop",
            "andi v1, v1, 7", "sll v1, v1, 1", "addu v1, v1, gp", "lh v1, %d(v1)" % yh, "nop",
            "addiu v1, v1, -%d" % C289_BASE, "blez v1, YR", "nop", "addu v0, v0, v1",
            "YR:", "jr ra", "nop"]


def c286_code():
    return ["DCV:", "beq t3, zero, BACK", "andi t4, t3, 1",
            "beq t4, zero, OH", "lui t4, 0x3333", "ori t4, t4, 0x3334", "mult a2, t4", "mfhi a2",
            "BACK:", "j 0x8003fb30", "nop",
            "OH:", "sltiu t4, a2, 328", "beq t4, zero, MX", "sll t4, a2, 6", "sll t5, a2, 5", "addu t4, t4, t5",
            "sll t5, a2, 2", "j 0x8003fb30", "addu a2, t4, t5",
            "MX:", "j 0x8003fb30", "addiu a2, zero, 0x7fff"]


def c84_layout():
    """(YCV address, DCV address) inside cave C84 (C289 first, C286 after it)."""
    y = C84_CAVE
    d = y + 4 * len([x for x in c289_code() if not x.endswith(":")])
    return y, d


def c289_c286_patches(exe_path):
    if not (C289_ON or C286_ON):
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if img[0x800120AC - base: 0x800120AC - base + 28] != b"CD_newmedia: sarching dir..\n" or \
            img[0x80012124 - base: 0x80012124 - base + 27] != b"CD_cachefile: searching...\n":
        raise RuntimeError("C84: cave texts not found at 0x800120AC")
    ycv, dcv = c84_layout()
    out = []
    if C289_ON:
        if [word(0x8003FF64 + 4 * k) for k in range(5)] != asm(0x8003FF64, ["lw v0, 0x1c(a3)", "lw s4, 0(a1)", "srl v1, v0, 31",
                                                                           "addu v0, v0, v1", "sra v0, v0, 1"]):
            raise RuntimeError("C289: FUN_8003FF0C's height test is not Driver 1's")
        cw = asm(ycv, c289_code())
        assert ycv + 4 * len(cw) <= dcv
        out += [(ycv + 4 * k, word(ycv + 4 * k), w, "C289 YCV %d" % k) for k, w in enumerate(cw)]
        out += rewrite(exe_path, 0x8003FF6C, asm(0x8003FF6C, ["jal %#x" % ycv, "srl v1, v0, 31", "nop"]),
                       "C289: object height window + the car's own height")
    if C286_ON:
        if word(C286_DMGX) != 0:
            raise RuntimeError("C286: zero-block word %08X not free" % C286_DMGX)
        old = asm(0x8003FB08, ["lui v0, 9", "lw v0, 0x77b0(v0)", "nop", "mult a2, v0", "lui v1, 0xc", "addiu v0, zero, 1",
                               "sb v0, 0x6f00(v1)", "mflo t2", "addiu v0, t2, 0x800", "sra a2, v0, 0xc"])
        if [word(0x8003FB08 + 4 * k) for k in range(10)] != old:
            raise RuntimeError("C286: FUN_8003FAE8's player damage scale is not Driver 1's")
        cw = asm(dcv, c286_code())
        assert dcv + 4 * len(cw) <= C84_CAVE_END, len(cw)
        out += [(dcv + 4 * k, word(dcv + 4 * k), w, "C286 DCV %d" % k) for k, w in enumerate(cw)]
        new = asm(0x8003FB08, ["lw v0, %d(gp)" % (0x800977B0 - 0x80096770), "lw t3, %d(gp)" % (C286_DMGX - 0x80096770),
                               "mult a2, v0", "lui v1, 0xc", "addiu v0, zero, 1", "sb v0, 0x6f00(v1)", "mflo t2",
                               "addiu v0, t2, 0x800", "j %#x" % dcv, "sra a2, v0, 0xc"])
        out += rewrite(exe_path, 0x8003FB08, new, "C286: player damage x TANK / ONE HIT")
    return out


def c289_c286_seeds():
    ycv, dcv = c84_layout()
    return ([ycv] if C289_ON else []) + ([dcv] if C286_ON else [])


# --- C263 Driver 1's scenery collision list limits (Infrastructure #93 10.11.; NOTES 'C263') ------------------------------------
# CheckScenaryCollisions 0x8004AD94 collects the objects of the 2 x 2 cells around a car into the buffer *0x800974A4 (the first
# 0x800 bytes of the 0x900 block FUN_80022818 gives the ground-tile list; the collision list is built and used within the
# physics step): a raw list (stops after 296 entries: `slti v0, s5, 0x128` 0x8004B060), then FUN_8004AC88 merges the four cell
# lists sorted / de-duplicated into the same buffer after the raw entries, each merge stopping at entry 299 (`slti v0, t1, 0x12b`
# 0x8004ACCC / 0x8004AD5C) -> the final list has room for 299 - raw entries: a window with more than ~149 raw entries loses its
# highest-address objects (Rio: one window, 4 small props at D1 (-260500, 277400) on the 1352 deck, raw 196; C258 audit).
# Driver 2 (REDRIVER2 objcoll.c CheckScenaryCollisions) has no such cap (its 300 checks are commented out). Fix (constants
# only, PS1-native): raw cap 256 (0x100), merge end 512 (0x200) = 2 x raw, so every merge fits; 512 words = 0x800 bytes = the
# tile list's own part of the block (base + 0x800 = 0x8009719C's buffer is not reached). Offline (scratch c263_windows.py, the
# exact list build per 2 x 2 window): Driver 1 Miami / Frisco / LA / New York max raw 82 / 63 / 81 / 51, no window truncates
# under either limit set -> the lists are identical = Driver 1 bit for bit (C61); probe-45 Rio 1 window truncated -> 0,
# Chicago / Havana / Las Vegas 0 -> 0. CHI_C263_EXE=0 off (default ON since #93's window).
C263_ON = os.environ.get("CHI_C263_EXE", "1") != "0"   # default ON since #93's window 10.11. (runner c263_collist A/B 103 -> 112)


def c263_patches(exe_path):
    if not C263_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    out = []
    for a, orig, new, what in ((0x8004B060, 0x2AA20128, 0x2AA20100, "raw cap 296 -> 256"),
                               (0x8004ACCC, 0x2922012B, 0x29220200, "merge end 299 -> 512"),
                               (0x8004AD5C, 0x2922012B, 0x29220200, "merge end 299 -> 512 (loop)")):
        if word(a) not in (orig, new):
            raise RuntimeError("C263: collision list limit at %08X is not Driver 1's (%08X)" % (a, word(a)))
        out += rewrite(exe_path, a, [new], "C263: " + what)
    return out


# --- C306 caves out of the libmcrd callbacks (Infrastructure #95 10.11.; NOTES '#95 C306') --------------------------------
# The 'unreferenced library functions' 0x8007817C.. (C277 / C295P / C268X), 0x80078468.. (C283, C239F-A tail) and
# 0x8007865C.. / 0x800788B0.. (c299) are libmcrd (MCARD overlay) completion callbacks: live code registers them through
# low-form pointers (lui a0, 8 + addiu: 0x0007817C ...), which the old refscans missed. With a cave there a memory-card save
# hangs at 'CHECKING MEMORY CARD' (probe 46: C277 / C295P / C268X; runner c299_card pc probes: 0x8007817C x154, 0x8007865C
# x138, 0x800788B0 x2 per Hi-Scores save). C306 moves the five shipped caves into strictly dead space (refscan with low-form
# pointers + Ghidra 0 xrefs + 122 RAM dumps):
#   R4 = 0x80093BC8..0x80093E00 / 0x80093E44..0x80093F00: the lower part of intr.c's 4 KB handler stack (top 0x80094328,
#        deepest use seen 0x80093FC0; C183's array 0x80093B60.. and C287's nodes 0x80093F00.. rely on the same), in the exe
#        image and no longer cleared at boot / after FMVs since C181S4 (clear stops at 0x80093A00) -> needs C181S4.
#   R3 = 0x800793B8..0x8007946C: dead libmcrd code (no reference at all).
# C277 -> 0x80093BC8, C283 -> 0x80093D28, C268X -> 0x80093E44, C295P -> 0x800793B8, C239F-A -> 0x80079408. The libmcrd
# functions get their own words back. Reserved for #96's C303: 0x80076BFC..0x80076C30 (13 dead words). CHI_C306_EXE=0: old places.
C306_ON = os.environ.get("CHI_C306_EXE", "1") != "0"   # default ON since #95's C306 window 10.11. (runner c306_card)
C295P_END = C268X_END = C277_CAVE_END
if C306_ON:
    C277_CAVE, C277_CAVE_END = 0x80093BC8, 0x80093D28
    C283_CAVE, C283_CAVE_END = 0x80093D28, 0x80093E00
    C268X_CAVE, C268X_END = 0x80093E44, 0x80093F00
    C295P_CAVE, C295P_END = 0x800793B8, 0x80079408
    C239F_A, C239F_A_END = 0x80079408, 0x8007946C
C306_R4 = ((0x80093BC8, 0x80093E00), (0x80093E44, 0x80093F00))
C306_R3 = (0x800793B8, 0x8007946C)
C303_RESERVED = (0x80076BFC, 0x80076C30)


def _c306_cave_ok(word, lo, hi, first):
    """Old places: Driver 1's library function (first word, jr ra at hi - 8). C306 places: R4 zero words (and C181S4 on,
    else the intr clear wipes them), R3 = the dead function (jr ra before and at its end)."""
    if not C306_ON:
        # C465 (#167): the old places are LIVE libmcrd callbacks (0x8007817C, 0x80078468, 0x8007865C, 0x800788B0: registered
        # via low-form pointers) -> memory-card freeze. A build must fail loudly instead.
        raise RuntimeError("C465: CHI_C306_EXE=0 puts the C277 / C283 / C268X / C295P / C239F-A caves on live libmcrd "
                           "callbacks (memory-card freeze, C306); not buildable")
    if any(a <= lo and hi <= b for a, b in C306_R4):
        if not C181S4_ON:
            raise RuntimeError("C306: R4 caves need C181S4 (the intr clear must stop at 0x80093A00)")
        return all(word(x) == 0 for x in range(lo, hi, 4))
    a, b = C306_R3
    return a <= lo and hi <= b and word(a - 8) == 0x03E00008 and word(b - 8) == 0x03E00008


# --- C299 MINIS: car effects at the mini car (Infrastructure #95 10.11.; NOTES '#95 C299') ---------------------------------
# Driver 1's MINIS (0x8009D8E0) draws every car at 1/4 (DrawCar FUN_8003A698: draw matrix 0x800AF6A0 + car * 32 >> 2 while the
# car is drawn, restored at its end) and 120 units lower (y + 0x78; + 0xB4 with STILTS 0x8009D8E4 too). Its effects were left
# at the full car: (1) ShowCarlight 0x80043FDC (brake / reverse / indicator / head / tail glows, siren bars) places the glow at
# the car's position without the + 120, and the AI indicators / brake lights and the siren bars (FUN_80014A8C / FUN_80046000,
# called after DrawCar) rotate their points with the restored FULL matrix -> glows 120 above the mini car, AI / cop glows at
# full-size offsets, siren bars full size (their size is the pulse, not the C148 LSZ table). (2) Setup_Smoke 0x80047A90 from the
# exhaust FUN_800467DC (20 -> 100 / 200), the engine smoke FUN_80046A1C (100 -> 400 / 500, black - 50), the engine fire
# FUN_80046C58 (50 -> 100) and the player's wheelspin / burnout smoke FUN_80029C00 (100 -> 500, 50 above the wheel's ground)
# = full-size puffs (Driver 2 cosmetic.c AddExhaustSmoke / AddSmokingEngine / AddFlamingEngine and shadow.c AddTyreTrack use
# the same constants for the full car), the car ones 120 above the mini. (3) Tyre tracks: FUN_80029C00's strip is 40 wide
# (sin / cos x 40) and FUN_800299B8 shifts the second wheel's strip by + 25.
# Fix (every branch gated by MINIS in guest RAM, so MINIS off = Driver 1 bit for bit, C61):
#  LIGHT (0x8004418C 'swc2 $25' -> j LIGHT, after the GTE rotated the light point): + 120 (180 with stilts) on y; when the GTE
#   rotation is the full matrix (|R11| + |R12| + |R13| >= 2900: full 4096..7094, mini 1024..1774) the offset from the car's
#   translation is / 4 (= the mini's matrix); siren bars (return 0x800461B4) size / 4.
#  SMX / SME / SMF / SMT (the five 'jal Setup_Smoke' sites): start / end width / 4, y + 120 / 180 (exhaust, engine, fire),
#   + 38 for the black engine smoke's - 50 and the tyre smoke's - 50 (-> - 12), drift / 4 (engine, tyre), and where Setup_Smoke
#   adds rand & 63 to x / z, - 24 (mean 31.5 -> 7.5 = / 4).
#  TWA / TWB (0x80029E70 / 0x80029E90 'addu v0, v0, v1' of the x 5 x 8): strip width 40 -> 10; TOFF (0x80029AA0): + 25 -> + 6.
# Caves: two unreferenced library functions (refscan of the exe + FRONTEND / MCARD / IVIEW / CRED / DT*: no call / jump /
# pointer / lui pair; MCARD's libcard calls start at 0x80078798): 0x8007865C..0x80078798, 0x800788B0..0x800789B8. Seeded.
# PS1-native (guest code reading Driver 1's own cheat words). CHI_C299_EXE=0: off.
C299_ON = os.environ.get("CHI_C299_EXE", "0") == "1"   # default OFF since C306 (10.11.): its caves 0x8007865C / 0x800788B0 are libmcrd callbacks; redo pending (C305)
C299_A, C299_A_END = 0x8007865C, 0x80078798
C299_B, C299_B_END = 0x800788B0, 0x800789B8
C299_MINIS_GP, C299_STILTS_GP = 0x8009D8E0 - 0x80096770, 0x8009D8E4 - 0x80096770
C299_SMOKE = 0x80047A90
C299_SITES = {0x800469F4: "SMX", 0x80046C30: "SME", 0x80046E28: "SMF", 0x80029DDC: "SMT", 0x80029E28: "SMT"}


def _cfc2(rt, rd):
    return ".word %#x" % (0x48400000 | (REG[rt] << 16) | (rd << 11))


def _swc2(rt, off, base):
    return ".word %#x" % (0xE8000000 | (REG[base] << 21) | (rt << 16) | off)


def c299_code_a():
    m, s = C299_MINIS_GP, C299_STILTS_GP
    absr = lambda r: ["sra t8, %s, 31" % r, "xor %s, %s, t8" % (r, r), "subu %s, %s, t8" % (r, r)]
    light = ["LIGHT:", _swc2(25, 0, "s1"), _swc2(27, 8, "s1"),
             "lw t0, %d(gp)" % m, "lw t1, %d(gp)" % s, "beq t0, zero, LOUT", "addiu t2, zero, 120",
             "beq t1, zero, L1", "nop", "addiu t2, zero, 180",
             "L1:", "lw t3, 0x50(sp)", "lui t4, 0x8004", "ori t4, t4, 0x61b4", "bne t3, t4, L2", "nop", "sra s5, s5, 2",
             "L2:", _cfc2("t3", 0), _cfc2("t4", 1), "nop",
             "sll t5, t3, 16", "sra t5, t5, 16", "sra t6, t3, 16", "sll t7, t4, 16", "sra t7, t7, 16"]
    light += absr("t5") + absr("t6") + absr("t7")
    light += ["addu t5, t5, t6", "addu t5, t5, t7", "slti t5, t5, 2900", "bne t5, zero, LY", "nop",
              _cfc2("t3", 5), _cfc2("t4", 6), _cfc2("t5", 7), "lw t6, 0(s1)", "lw t7, 4(s1)", "lw t8, 8(s1)"]
    for r, tr, off in (("t6", "t3", 0), ("t7", "t4", 4), ("t8", "t5", 8)):
        light += ["subu %s, %s, %s" % (r, r, tr), "sra %s, %s, 2" % (r, r), "addu %s, %s, %s" % (r, r, tr),
                  "sw %s, %d(s1)" % (r, off)]
    light += ["LY:", "lw t6, 4(s1)", "nop", "addu t6, t6, t2", "sw t6, 4(s1)",
              "LOUT:", "j 0x80044198", "nop"]
    tw = []
    for name, reg in (("TWA", "a0"), ("TWB", "a2")):   # entered by jal with the delay slot 'sll REG, v0, 3' (v0 = 4 x) done
        tw += [name + ":", "sll at, v1, 3", "addu %s, %s, at" % (reg, reg), "lw at, %d(gp)" % m, "nop",
               "beq at, zero, %s_R" % name, "nop", "sra %s, %s, 2" % (reg, reg), name + "_R:", "jr ra", "nop"]
    return light + tw


def c299_code_b():
    # every entry jumps only to the seeded SOFF, Setup_Smoke or back into Driver 1's code (no jump into another entry's body)
    m, s = C299_MINIS_GP, C299_STILTS_GP
    return ["SMX:", "addiu t3, zero, 1", "j SOFF", "addiu t9, zero, 0",           # exhaust: jitter iff type 1, no drift
            "SME:", "addiu t3, zero, 2", "j SOFF", "addiu t9, zero, 2",           # engine: jitter iff type 2, drift / 4
            "SMF:", "addiu t3, zero, -1", "j SOFF", "addiu t9, zero, 0",          # fire: no jitter, no drift
            "SMT:", "addiu t3, zero, 2", "addiu t9, zero, 6", "j SOFF", "addiu t2, zero, 38",   # tyre: fixed + 38, drift
            "SOFF:", "lw t0, %d(gp)" % m, "lw t1, %d(gp)" % s, "beq t0, zero, SGO", "andi t4, t9, 4",
            "bne t4, zero, S2", "nop", "beq t1, zero, S1", "addiu t2, zero, 120", "addiu t2, zero, 180",
            "S1:", "andi t4, t9, 2", "beq t4, zero, S2", "addiu t4, zero, 1", "bne a3, t4, S2", "nop", "addiu t2, t2, 38",
            "S2:", "bne a3, t3, SCOM", "nop", "ori t9, t9, 1",
            "SCOM:", "sra a1, a1, 2", "sra a2, a2, 2", "lw t4, 4(a0)", "andi t5, t9, 1", "addu t4, t4, t2", "sw t4, 4(a0)",
            "beq t5, zero, S3", "lw t4, 0(a0)", "lw t5, 8(a0)", "addiu t4, t4, -24", "addiu t5, t5, -24",
            "sw t4, 0(a0)", "sw t5, 8(a0)",
            "S3:", "andi t5, t9, 2", "beq t5, zero, SGO", "lw t6, 0x14(sp)", "nop",
            "lw t4, 0(t6)", "lw t5, 4(t6)", "lw t7, 8(t6)", "sra t4, t4, 2", "sra t5, t5, 2", "sra t7, t7, 2",
            "sw t4, 0(t6)", "sw t5, 4(t6)", "sw t7, 8(t6)",
            "SGO:", "j %#x" % C299_SMOKE, "nop",
            "TOFF:", "lw at, %d(gp)" % m, "nop", "beq at, zero, TOFF_R", "nop", "addiu v0, v0, -19",
            "TOFF_R:", "j 0x80029aac", "nop"]


def _c299_labels(base, lines):
    labels, pc = {}, base
    for ln in lines:
        if ln.endswith(":"):
            labels[ln[:-1]] = pc
        else:
            pc += 4
    return labels


def c299_patches(exe_path):
    if not C299_ON:
        return []
    # C465 (#167): its caves 0x8007865C.. / 0x800788B0.. are LIVE libmcrd completion callbacks (C306: memory-card save hangs at
    # 'CHECKING MEMORY CARD'); a build with them must fail, not ship. Redo pending (C305: new caves first).
    raise RuntimeError("C465: CHI_C299_EXE=1 puts caves on live libmcrd callbacks 0x8007865C / 0x800788B0 (C306); "
                       "move C299's caves first (C305)")
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    exp = {0x8004418C: 0xEA390000, 0x80044190: 0xEA3A0004, 0x80044194: 0xEA3B0008, 0x80029E70: 0x00431021,
           0x80029E74: 0x000220C0, 0x80029E90: 0x00431021, 0x80029E94: 0x000230C0, 0x80029AA0: 0x0800A6AB,
           0x80029AA4: 0x24420019, 0x800461AC: 0x0C010FF7}
    exp.update({a: 0x0C011EA4 for a in C299_SITES})
    for a, w in exp.items():
        if word(a) != w:
            raise RuntimeError("C299: word %08X = %08X, not Driver 1's %08X" % (a, word(a), w))
    for lo, hi in ((C299_A, C299_A_END), (C299_B, C299_B_END)):
        if word(lo - 8) != 0x03E00008 or word(hi - 8) != 0x03E00008:
            raise RuntimeError("C299: cave %08X..%08X is not the unreferenced library function" % (lo, hi))
    la, lb = c299_code_a(), c299_code_b()
    ca, cb = asm(C299_A, la), asm(C299_B, lb)
    assert C299_A + 4 * len(ca) <= C299_A_END and C299_B + 4 * len(cb) <= C299_B_END, (len(ca), len(cb))
    A, B = _c299_labels(C299_A, la), _c299_labels(C299_B, lb)
    out = [(C299_A + 4 * k, word(C299_A + 4 * k), w, "C299 cave A %d" % k) for k, w in enumerate(ca)]
    out += [(C299_B + 4 * k, word(C299_B + 4 * k), w, "C299 cave B %d" % k) for k, w in enumerate(cb)]
    out.append((0x8004418C, word(0x8004418C), asm(0x8004418C, ["j %#x" % A["LIGHT"]])[0], "C299: ShowCarlight -> LIGHT"))
    for a, name in C299_SITES.items():
        out.append((a, word(a), asm(a, ["jal %#x" % B[name]])[0], "C299: Setup_Smoke call -> " + name))
    out.append((0x80029E70, word(0x80029E70), asm(0x80029E70, ["jal %#x" % A["TWA"]])[0], "C299: track width -> TWA"))
    out.append((0x80029E90, word(0x80029E90), asm(0x80029E90, ["jal %#x" % A["TWB"]])[0], "C299: track width -> TWB"))
    out.append((0x80029AA0, word(0x80029AA0), asm(0x80029AA0, ["jal %#x" % B["TOFF"]])[0], "C299: track wheel 2 + 25 -> TOFF"))
    return out


def c299_seeds():
    A, B = _c299_labels(C299_A, c299_code_a()), _c299_labels(C299_B, c299_code_b())
    return [A["LIGHT"], A["TWA"], A["TWB"], B["SMX"], B["SME"], B["SMF"], B["SMT"], B["SOFF"], B["TOFF"]]


# --- C300 cars / effects follow the Extra-draw window (Infrastructure #96 10.11.; NOTES '#96 C300') -------------------------
# Driver 1's 'position visible' test FUN_800398B0 (car draw list FUN_80014A8C, smoke / animated objects / debris / events)
# reads the 19 x 19 PVS 0x800A80C4 with radius 9 (0x8009735C) and the AI car draw list also drops cars whose Manhattan distance
# from the camera is >= 27000 (`slti v0, a0, 0x6978` 0x80014B4C). C94 moved the world's cell loop to the window words XB / XW /
# XR (Extra draw: 27 x 27, radius 13, ~39000) but not these two (C94 note: 'Not changed: the AI ranges'), so with Extra draw
# every car beyond 9 cells / 27000 Manhattan (~19000 on a diagonal) was undrawn while the street and buildings behind it drew
# out to ~39000: cars popped into view when the player came closer (user probe 45 Las Vegas; C257 COST made the D2 cities'
# view reach the full 13 cells). Fix (PS1-native, 8 words, no cave): FUN_800398B0 takes radius XR, row width XW and buffer
# XB (Driver 1 values 9 / 19 / 0x000A80C4 = the old immediates, so Driver 1 bit for bit while the words hold them); the car
# list limit = 27000 XOR XCAR (zero block 0x800939C8, 0 = Driver 1; the extra-draw plugin writes 44000 ^ 27000 while it owns
# the window). C217's 16-bit cut in cull_objects (DrawCar / the effects) still applies. CHI_C300_EXE=0 off (default ON since
# #96's window 10.11.).
C300_ON = os.environ.get("CHI_C300_EXE", "1") != "0"   # default ON since #96's window 10.11. (runner c300_cars)
C300_XCAR = 0x800939C8
C300_XCAR_GP = C300_XCAR - 0x80096770


def c300_patches(exe_path):
    if not C300_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    g = {k: v[1] for k, v in C94_WORDS.items()}
    if word(C300_XCAR) != 0:
        raise RuntimeError("C300: XCAR word %08X not free" % C300_XCAR)
    out = []
    for a, old, new, what in (
            (0x8003990C, "lw a0, 0xbec(gp)", "lw a0, %d(gp)" % g["XR"], "visible: radius XR"),
            (0x80039940, "lw v0, 0xbf4(gp)", "lw v0, %d(gp)" % g["XW"], "visible: row width XW"),
            (0x80039944, "addiu v1, v1, 9", "addu v1, v1, a0", "visible: row + radius"),
            (0x8003994C, "addiu a1, a1, 9", "addu a1, a1, a0", "visible: column + radius"),
            (0x80039950, "lui v1, 0xb", "lw v1, %d(gp)" % g["XB"], "visible: PVS buffer XB"),
            (0x80039954, "addiu v1, v1, -0x7f3c", "nop", "visible: PVS buffer (load delay)"),
            (0x80014B1C, "nop", "lw at, %d(gp)" % C300_XCAR_GP, "car list: XCAR (load-delay slot)"),
            (0x80014B34, "nop", "xori at, at, 0x6978", "car list: limit = 27000 ^ XCAR (load-delay slot)"),
            (0x80014B4C, "slti v0, a0, 0x6978", "slt v0, a0, at", "car list: Manhattan limit")):
        o, n = asm(a, [old])[0], asm(a, [new])[0]
        if word(a) not in (o, n):
            raise RuntimeError("C300: %08X is not Driver 1's %s (%08X)" % (a, old, word(a)))
        out += rewrite(exe_path, a, [n], "C300: " + what)
    return out


# --- C303 Driver 1 cities: spawn ring past the Extra-draw car range (Infrastructure #96 10.11.; NOTES '#96 C303') -----------
# Driver 1 spawns traffic on a ring of road-map cells around the player: FUN_800143CC reads 120 cell offsets (cells of 1500) from
# the table 0x80099B08, which FUN_800147C4 builds once per level from 128 angles (step 0x20) of the sine table 0x8008EAA8 x 19,
# consecutive duplicates dropped = exactly 120 points at 27.6-29.1k (0x80099CE8 right after the table is GlobalTimeStep data, so
# the table must stay <= 120 entries). With Extra draw the street reaches ~39000. Fix: the builder calls the cave RING (0x80076BFC,
# 13 dead words, refscan 0 inbound, reserved by #95 C306) which loads XRING (zero block 0x800939CC): t0 = 19 XOR XRING (radius),
# t1 / t2 = angle step / limit = 0x20 / 0x1000, or 0x22 / 0xFF0 (120 angles) while XRING != 0; the two x19 shift sequences become
# mult by t0, the loop step / limit read t1 / t2. XRING 0 = Driver 1 bit for bit (19 x = the shifts). Radius 25 (plugin CHI_C303:
# XRING = 25 ^ 19 while Extra draw owns the window) = 120 distinct points (checked offline) at 37.1-39k: undrawn on arrival under
# C300's car limit (XCAR 44000, set in the Driver 1 cities too with CHI_C303) + C217's axis cut; Driver 1's despawn (40527) and the
# 2 x 2 loaded road regions (>= 45000) are unchanged. CHI_C303_EXE=0 off (default ON since #96's C303 window 10.11.). PS1-native (exe + RAM word).
C303_ON = os.environ.get("CHI_C303_EXE", "1") != "0"   # default ON since #96's C303 window 10.11. (runner c303_ring / c300_cars)
C303_RING, C303_RING_END = 0x80076BFC, 0x80076C30
C303_XRING = 0x800939CC
C303_XRING_GP = C303_XRING - 0x80096770


def c303_code():
    return ["lw t0, %d(gp)" % C303_XRING_GP, "lui v0, 9", "addiu t1, zero, 0x20", "addiu t2, zero, 0x1000",
            "beq t0, zero, END", "xori t0, t0, 19", "addiu t1, zero, 0x22", "addiu t2, zero, 0xff0",
            "END:", "jr ra", "nop"]


def c303_patches(exe_path):
    if not C303_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    if word(C303_XRING) != 0:
        raise RuntimeError("C303: XRING word %08X not free" % C303_XRING)
    orig_cave = [0x3C080009, 0x2508EA6C]
    if [word(C303_RING), word(C303_RING + 4)] != orig_cave and word(C303_RING) != asm(C303_RING, c303_code())[0]:
        raise RuntimeError("C303: cave %08X is not the dead library code" % C303_RING)
    code = asm(C303_RING, c303_code())
    assert C303_RING + 4 * len(code) <= C303_RING_END
    out = [(C303_RING + 4 * k, word(C303_RING + 4 * k), w, "C303: RING cave %d" % k) for k, w in enumerate(code)
           if word(C303_RING + 4 * k) != w]
    for a, old, new, what in (
            (0x800147E8, "move a2, zero", "jal %#x" % C303_RING, "builder: radius / step / limit (cave)"),
            (0x800147EC, "lui v0, 9", "move a2, zero", "builder: a2 = 0 (delay slot; the cave sets v0)"),
            (0x80014820, "sll v0, v1, 2", "mult v1, t0", "builder x: v1 x radius"),
            (0x80014824, "addu v0, v0, v1", "mflo v0", "builder x"),
            (0x80014828, "sll v0, v0, 2", "nop", "builder x"),
            (0x8001482C, "subu v0, v0, v1", "nop", "builder x"),
            (0x80014844, "sll v0, a0, 2", "mult a0, t0", "builder z: a0 x radius"),
            (0x80014848, "addu v0, v0, a0", "mflo v0", "builder z"),
            (0x8001484C, "sll v0, v0, 2", "nop", "builder z"),
            (0x80014850, "subu v0, v0, a0", "nop", "builder z"),
            (0x800148A0, "addiu a2, a2, 0x20", "addu a2, a2, t1", "builder: angle step t1"),
            (0x800148A4, "slti v0, a2, 0x1000", "slt v0, a2, t2", "builder: angle limit t2")):
        o, n = asm(a, [old])[0], asm(a, [new])[0]
        if word(a) not in (o, n):
            raise RuntimeError("C303: %08X is not Driver 1's %s (%08X)" % (a, old, word(a)))
        out += rewrite(exe_path, a, [n], "C303: " + what)
    return out


def c303_seeds():
    return [C303_RING]




# --- C344 / C346 Driver 2's per-piece ground sort in the near band (Infrastructure #111 11.11.; NOTES '#111 C344') ------------
# Driver 1's tile loop FUN_800270D4 sorts each ground TILE at one OT slot (centre depth >> 3 + TB bias, C255); the near routine
# 0x800287A4 subdivides the tile's polygons (4 x 4 / 2 x 2) but all pieces go to those cached slots (scratch heads 0x1F800200..,
# written back after the tile). Driver 2 (REDRIVER2 tile.c TileNxN / SubdivNxM / drawMesh) sorts every PIECE at its own depth:
# ot + (z >> 1) + 133 (grass / water 229, type-3 strips Dofse 75). Driver 2's tiles are up to 5512 long, so a tile whose centre
# is near the camera lands in front of the car standing on it (C344, user probe 48: low cars covered by pavement; GPU frame at
# 161242: near pieces over 1233 car pixels) and overlapping grass / pavement tiles flip as whole tiles = 'chopped' turns (C346,
# 160805 stair-steps). Fix (in place, no cave; Driver 1's own redundant code freed):
#  A 0x80027EE0..F28: the 'all four SZ zero' test now sums the 4 SZ (same skip) and keeps sum >> 5 (= avg depth >> 3) at 0x20(sp).
#  B 0x800281A4 / 0x800281B0..0x80028268: the second, identical uv copy (0x800281C0..0x80028254) is gone; the clip call and the
#    OT insert take the head from PP: gate WP (zero block 0x800939DC; R | G << 9 | D << 18) = 0 -> s2 (Driver 1's cached head,
#    bit for bit), else &ot[min(avg >> 3 + bias, 0xFFF)], bias = R (others) / G (model flags2 0x0400 = converter's D2 grass /
#    water mark, CHI_C344_GRASS) / D (head [8], 4 pieces and MK 0x800939A0 != 0 = type 3; the near routine's type-3
#    path sets MK in its free delay slot 0x8002894C, the type-4 path clears it in its load-delay nop 0x80028964).
#  C 0x8002752C: the near band's return goes to NEARRET: with WP set it skips the cached-head write-back (the heads were not
#    used; writing them back would drop pieces inserted into those 4 slots directly), else Driver 1's write-back.
# Driver 1 cities: WP = 0. PS1-native (guest code + 2 RAM words; M8: the level-load code writes WP). CHI_C344_EXE=0: off.
# WP sits above 0x800939D0 on purpose: 0x800938B0..0x800939CF is GlobalTimeStep's 0x120-byte frame when it runs with sp
# 0x800938B0 (seen by #111: a gate word at 0x80093998 was zeroed by 0x8001CF4C 'sw t6, 0xe8(sp)').
C344_ON = os.environ.get("CHI_C344_EXE", "1") != "0"    # default ON since #111's window 11.11. (inert while WP = 0)
C344_WP, C344_MK = 0x800939DC, 0x800939A0      # WP = R | G << 9 | D << 18 (0 = off); MK = type-3 mark
C344_B = 0x800281C8                                         # NEARRET, PP, then INS (falls into Driver 1's 0x80028270)


def c344_code_a():
    return ["lhu v0, 0(a0)", "sll t0, a2, 1", "addu t0, t0, a1", "lhu t0, 0(t0)",
            "sll t1, a3, 1", "addu t1, t1, a1", "lhu t1, 0(t1)",
            "sll t2, v1, 1", "addu t2, t2, a1", "lhu t2, 0(t2)",
            "addu v0, v0, t0", "addu t1, t1, t2", "addu v0, v0, t1", "srl t0, v0, 5",
            "beq v0, zero, 0x80028310", "sw t0, 0x20(sp)"]           # all four zero <=> sum zero (unsigned halfwords)


def c344_code_b():
    g = lambda a: "%d(gp)" % (a - 0x80096770)
    return ["NEARRET:", "addiu s1, s1, 1", "bne at, zero, 0x800275e4", "nop", "j 0x8002757c", "nop",
            "PP:", "lw t1, 0xdc0(gp)", "lw t5, " + g(C344_WP), "move t9, s2", "lhu t2, 2(fp)",
            "beq t5, zero, PPRET", "andi t6, t5, 0x1ff", "andi t2, t2, 0x400", "beq t2, zero, PPG", "nop",
            "srl t6, t5, 9", "andi t6, t6, 0x1ff",
            "PPG:", "andi t2, s2, 8", "lw t0, 0x20(sp)", "beq t2, zero, PPB", "lw t3, 4(t1)",
            "addiu t2, s3, -4", "bne t2, zero, PPB", "lw t2, " + g(C344_MK), "nop", "beq t2, zero, PPB", "nop",
            "srl t6, t5, 18",
            "PPB:", "addu t0, t0, t6", "slti at, t0, 0x1000", "bne at, zero, PPC", "sll t2, t0, 2",
            "addiu t2, zero, 0x3ffc",
            "PPC:", "addu t9, t3, t2",
            "PPRET:", "jr ra", "nop",
            "INS:", "jal PP", "lui v1, 0x900", "lw v0, 0(t9)", "lw a0, 0(t1)", "or v0, v0, v1", "sw v0, 0(a0)",
            "sw a0, 0(t9)"]


# C604 / C600 (Infrastructure #201, 22.11.; user probe 56 F16 'blue water quads through the grass' (Havana) + F11 'water shows
# through the road' (Rio)): our water tiles (shape 0x80, no tile flag 0x0400) lie under the shore / road where a 3000 tile
# reaches past the water's own road cells; Driver 1 draws them in its back OT slots (tile loop 0x800272E0: 0x107B -> heads
# 0x1078 / 0x1077 / 0x107F / 0x107E) so land always covers them - but C344's per-piece sort put their NEAR-band pieces at
# depth + G (302) in front of mid-band land tiles sorted at their far origin (+133): blue patches next to the car (runner A/B:
# CHI_C344=0 removes them). CHI_C604_EXE=1 (default OFF): code B rewritten in the same 42 words; a near-band piece of a model
# with flags2 0x4000 (Driver 1's water mark = our water tiles; in RAM shape 0x21) goes straight into ot[0x1078] (Driver 1's back slot of a type-0
# water polygon; drawn before every land piece), the rest exactly as C344 (the clamp becomes '& 0xFFF': near-band pieces stay
# far below 0x1000). Same registers as C344 (t0 / t6 / at temporaries, all clobbered by C344's own path). PS1-native.
C604_ON = os.environ.get("CHI_C604_EXE", "0") == "1"


def c604_code_b():
    g = lambda a: "%d(gp)" % (a - 0x80096770)
    return ["NEARRET:", "addiu s1, s1, 1", "bne at, zero, 0x800275e4", "nop", "j 0x8002757c", "nop",
            "PP:", "lw t1, 0xdc0(gp)", "lw t5, " + g(C344_WP), "lw t2, 0(fp)", "beq t5, zero, PPRET", "lw t3, 4(t1)",
            "lw t0, 0x20(sp)", "sll t6, t2, 1", "sll at, t2, 5", "bltz t6, PPC", "addiu t2, zero, 0x41e0",
            "bgez at, PPG", "andi t6, t5, 0x1ff",
            "srl t6, t5, 9", "andi t6, t6, 0x1ff",
            "PPG:", "andi t2, s2, 8", "beq t2, zero, PPB", "addiu t2, s3, -4",
            "bne t2, zero, PPB", "lw t2, " + g(C344_MK), "nop", "beq t2, zero, PPB", "nop",
            "srl t6, t5, 18",
            "PPB:", "addu t0, t0, t6", "andi t0, t0, 0xfff", "sll t2, t0, 2",
            "PPC:", "jr ra", "addu t9, t3, t2",
            "PPRET:", "jr ra", "move t9, s2",
            "INS:", "jal PP", "lui v1, 0x900", "lw v0, 0(t9)", "lw a0, 0(t1)", "or v0, v0, v1", "sw v0, 0(a0)",
            "sw a0, 0(t9)"]


def c344_labels():
    pc, lab = C344_B, {}
    for ln in (c604_code_b() if C604_ON else c344_code_b()):
        if ln.endswith(":"):
            lab[ln[:-1]] = pc
        else:
            pc += 4
    lab["END"] = pc
    return lab


def c344_patches(exe_path, force=False):
    if not (C344_ON or force):
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    want = {0x80027EE0: 0x94820000, 0x80027F24: 0x104000FA, 0x800281A4: 0x14400006, 0x800281B0: 0x0C00A3E9,
            0x800281C0: 0x8FA20010, 0x80028258: 0x3C030900, 0x8002826C: 0xAE440000, 0x8002752C: 0x08009D5F,
            0x80027530: 0x26310001, 0x80028948: 0x0800A299, 0x8002894C: 0, 0x80028960: 0x8F8301C8, 0x80028964: 0}
    bad = {hex(a): "%08X" % word(a) for a, w in want.items() if word(a) != w}
    if bad:
        raise RuntimeError("C344: near-tile emitter / tile loop words are not Driver 1's: %s" % bad)
    if word(C344_WP) or word(C344_MK):
        raise RuntimeError("C344: WP / MK words not free")
    lab = c344_labels()
    assert lab["END"] == 0x80028270, hex(lab["END"])
    a = asm(0x80027EE0, c344_code_a(), end=0x80027F2C)
    b = asm(C344_B, c604_code_b() if C604_ON else c344_code_b(), end=0x80028270)
    out = rewrite(exe_path, 0x80027EE0, a, "C344 A: SZ sum")
    out += rewrite(exe_path, C344_B, b, "C344 B")
    g = lambda x: "%d(gp)" % (x - 0x80096770)
    for adr, ln, note in ((0x800281A4, "bne v0, zero, 0x%x" % lab["INS"], "no-clip branch -> INS"),
                          (0x800281B0, "jal 0x%x" % lab["PP"], "clip path: PP first (ra 0x800281B8)"),
                          (0x800281B8, "jal 0x80028fa4", "the clip call (returns to 0x800281C0)"),
                          (0x800281BC, "move a0, t9", "(delay: the piece's head)"),
                          (0x800281C0, "j 0x80028314", "after the clip"),
                          (0x800281C4, "addiu s0, s0, 1", "(delay: next piece)"),
                          (0x8002752C, "j 0x%x" % lab["NEARRET"], "near band return -> NEARRET"),
                          (0x80027530, "lw at, " + g(C344_WP), "(delay: gate WP)"),
                          (0x8002894C, "sw sp, " + g(C344_MK), "type-3 polygon: MK != 0 (delay of j)"),
                          (0x80028964, "sw zero, " + g(C344_MK), "type-4 polygon: MK = 0 (load-delay slot)")):
        w = asm(adr, [ln])[0]
        if word(adr) != w:
            out.append((adr, word(adr), w, "C344 " + note))
    return out


def c344_seeds():
    lab = c344_labels()
    return [lab["PP"], lab["NEARRET"]]


# --- C386 (Infrastructure #125, 12.11.; Strategy go 12.11.): Driver 2's steering grip rule for its hndType-0 / lead cars ----------------
# wheelforces.c GetFrictionScalesDriver1 adds (2 ab + ab) x 15 (ab = autoBrake, capped 13) to the front friction share of every car whose
# handling has hp[3] (hndType 0: the player and the chase / cutscene cars; hndType 5: lead cars) while it steers. Driver 1's StepOneCar
# has the same code at 0x8001E010..0x8001E0C0 but only for car ids 0 / 0x17. Rewritten in place (23 words, no cave): an id other than
# 0 / 0x17 goes straight to the wheelspin / autoBrake (car +0x17E > 0) / wheel-speed tests; Driver 1 never gives such a car an
# autoBrake > 0 (only ProcessCarPad FUN_8001FF24 increments it, for the player's car; StepOneCar 0x8001E99C writes -1, InitCar
# 0x8001B500 0), so every Driver 1 car runs the old path; ids 0 / 0x17 keep Driver 1's original tests word for word. The plugin
# (u2_c386.c) writes autoBrake only for its Driver 2 mission cars (chase / tail stream cars, lead AI cars) in Driver 2 missions.
# PS1-native (M8): the 23 words + the plugin's per-frame byte (guest code later). Grip part: CHI_C386_GRIP_EXE=1 (default OFF).
C386_EXE_ON = os.environ.get("CHI_C386_EXE", "1") != "0"    # default ON since #125's window 13.11. (=0 off; the grip part: CHI_C386_GRIP_EXE)
C386_GRIP_OLD = [0x3C030009, 0x8C6367F4, 0x24020016, 0x10620005, 0x24020017, 0x92A30000, 0x00000000, 0x10620005, 0x00000000, 0x8F820014,
                 0x00000000, 0x10400021, 0x00000000, 0x8EA20100, 0x00000000, 0x1440001D, 0x00000000, 0x92A30000, 0x00000000, 0x10600003,
                 0x24020017, 0x14620017, 0x00000000]


def c386_code():
    return ["lbu v1, 0(s5)", "addiu v0, zero, 0x17", "beq v1, v0, ORIG", "nop",
            "bne v1, zero, WS", "nop",                               # a Driver 2 mission car: wheelspin / autoBrake / wheel speed
            "ORIG:", "lui v1, 9", "lw v1, 0x67f4(v1)", "addiu v0, zero, 0x16", "beq v1, v0, GP", "addiu v0, zero, 0x17",
            "lbu v1, 0(s5)", "nop", "beq v1, v0, WS", "nop",
            "GP:", "lw v0, 0x14(gp)", "nop", "beq v0, zero, 0x8001e0c4", "nop",
            "WS:", "lw v0, 0x100(s5)", "nop", "bne v0, zero, 0x8001e0c4", "nop"]


# (#125 measured 12.11.: with the closed-loop driver the grip rule made the real chase car slower and wider - M2 lag 33 -> 46..324
# frames, route deviation 31 -> 67..127 D1 avg - so the grip part has its own switch CHI_C386_GRIP_EXE=1, default OFF; the mass part
# below is CHI_C386_EXE.)
C386_GRIP_ON = os.environ.get("CHI_C386_GRIP_EXE", "1") == "1"   # #214 window 24.11.: default ON (=0 off)


def c386_patches(exe_path, force=False):
    if not (C386_GRIP_ON or force):
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    old = [word(0x8001E010 + 4 * k) for k in range(23)]
    if old != C386_GRIP_OLD:
        raise RuntimeError("C386: StepOneCar's autoBrake test 0x8001E010.. is not Driver 1's")
    new = asm(0x8001E010, c386_code(), 0x8001E06C)
    assert len(new) == 23
    return [(0x8001E010 + 4 * k, old[k], new[k], "C386: D2 grip rule %d" % k) for k in range(23) if old[k] != new[k]]


# C386 part 2: Driver 2's infinite mass for its chase / cutscene car (handling.c CheckCarToCarCollisions: c1InfiniteMass =
# CONTROL_TYPE_CUTSCENE; the stream chase car until mission.c RegisterChaseHit's budget releases it). GlobalTimeStep's car-car pair
# starts with 'addiu t2, zero, 1 / move a2, t2' (move car s3 / car s7; C180's rewrite put them at 0x8001C9EC / F0, then C88's flag
# block ANDs the mission / INFINITE MASS rules into them): 'jal MASS / nop'; MASS (cave R4 0x80093EC4, 10 words; NOTES '#95 C306'
# map: R4's last 15 free words 0x80093EC4..0x80093F00, refscan dead) sets t2 = (id s3 != IMW - 1), a2 = (id s7 != IMW - 1): IMW
# (0x80093EFC, R4's last word, plugin) = the immovable car's id + 1, 0 = none -> t2 = a2 = 1 = Driver 1 exactly. Needs C180 + C181S4.
C386_MASS = 0x80093EC4
C386_IMW = 0x80093EFC


def c386_mass_code():
    return ["lui v0, 0x8009", "lw v0, %#x(v0)" % (C386_IMW & 0xFFFF), "lbu t2, 0(s3)", "lbu a2, 0(s7)", "addiu v0, v0, -1",
            "xor t2, t2, v0", "xor a2, a2, v0", "sltu t2, zero, t2", "jr ra", "sltu a2, zero, a2"]


def c386_apply(out, exe_path):
    if not C386_EXE_ON:
        return out
    if not (C180_ON and os.environ.get("CHI_C181S4", "1") != "0"):
        raise RuntimeError("C386: the mass part needs C180 (pair start at 0x8001C9EC) and C181S4 (R4 cave)")
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    t2w, a2w = asm(0x8001C9EC, ["addiu t2, zero, 1"])[0], asm(0x8001C9F0, ["move a2, t2"])[0]
    res, seen = [], 0
    for pc, old, new, note in out:
        if pc == 0x8001C9EC:
            if new != t2w:
                raise RuntimeError("C386: 0x8001C9EC is not C180's 'addiu t2, zero, 1'")
            res.append((pc, old, asm(pc, ["jal %#x" % C386_MASS])[0], note + " -> C386 jal MASS")); seen |= 1
        elif pc == 0x8001C9F0:
            if new != a2w:
                raise RuntimeError("C386: 0x8001C9F0 is not C180's 'move a2, t2'")
            res.append((pc, old, 0, note + " -> C386 nop")); seen |= 2
        else:
            res.append((pc, old, new, note))
    if seen != 3:
        raise RuntimeError("C386: C180's pair start not found")
    if any(pc >= C386_MASS and pc < C386_IMW + 4 for pc, _o, _n, _t in out):
        raise RuntimeError("C386: R4 cave 0x80093EC4.. is taken")
    cw = asm(C386_MASS, c386_mass_code())
    assert C386_MASS + 4 * len(cw) <= C386_IMW
    res += [(C386_MASS + 4 * k, word(C386_MASS + 4 * k), w, "C386 MASS %d" % k) for k, w in enumerate(cw)]
    return res



# --- C511 / C494 (Infrastructure #172, 18.11.; user probe 54) ------------------------------------------------------------------
# C511 'opening the map in D2 maps drops FPS / emulation speed a lot' (snap 10: Rio map screen FPS 7, EMU 23 %). Measured (runner
# c483_map, probe-54 build): the map screen costs 8 VBlanks of guest time per frame in Rio / Chicago (FPS(guest) 7.5; Havana 8.6,
# LA 15): the pause loop FUN_80025C04 draws the WHOLE frozen world every frame (FUN_80025748: tiles, objects, cars, traffic) and
# the full map 0x80057AE4 then clears it away and redraws EVERY tile (234 / 252) with an RNC2 decode + LoadImage + DrawSync and two
# DrawSync'd prims each (one CPU-upload -> textured-draw pair per tile for the renderer). Driver 2 (pause.c / overmap.c
# DrawFullscreenMap) draws only the map, and only the tiles on screen. Fix (exe, Driver 2 cities only = MAPD2):
#  (1) MDRW (cave, the MAPC tail): the pause loop's draw call 0x80025C1C goes to the HUD FUN_800543D8 alone (map + its text)
#      while the map is open (0x800967E8) in a Driver 2 city; else FUN_80025748 as before;
#  (2) MCUL: LoadMapTile called by the full map (ra 0x80057E3C) for a tile whose top-left corner (the caller's s0 / s1) lies
#      off the 512 x 240 screen returns before the decode / upload (its paper / map quads are clipped by the GPU anyway).
def c511_patches(exe_path):
    if not C511_EXE:
        return []
    if not C483_EXE or os.environ.get("CHI_C122") == "0":
        raise RuntimeError("C511: needs C483's MAPC variant (CHI_C483_EXE=1: MDRW lives in its tail) and C122")
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    out = []
    for a in range(C511_MDRW, C511_MDRW + 56, 4):
        if word(a) != 0:
            raise RuntimeError("C511: MDRW word %08X not free" % a)
    # MST bit 15 (plugin: the layout has not changed for 3 drawn frames = both buffers hold this map): no draw at all; nothing
    # else draws into the buffer while the map is open, so it keeps the map picture
    cw = asm(C511_MDRW, ["lw at, 0x78(gp)", "lw t0, %d(gp)" % C122_MAPD2_GP, "beq at, zero, D1", "lw t1, %d(gp)" % (C483_MST - 0x80096770),
                         "beq t0, zero, D1", "andi t1, t1, 0x8000", "bne t1, zero, SKIP", "nop", "j 0x800543d8", "nop",
                         "SKIP:", "jr ra", "nop", "D1:", "j 0x80025748", "nop"], C511_MDRW + 56)
    out += [(C511_MDRW + 4 * k, 0, w, "C511 MDRW %d" % k) for k, w in enumerate(cw) if w]
    old, new = asm(0x80025C1C, ["jal 0x80025748"])[0], asm(0x80025C1C, ["jal %#x" % C511_MDRW])[0]
    if word(0x80025C1C) != old:
        raise RuntimeError("C511: 0x80025C1C is not the pause loop's jal 0x80025748")
    out.append((0x80025C1C, old, new, "C511: pause loop draw -> MDRW"))
    #  (3) DCAC: LoadMapTile's decode (0x80056384: lump base, RNC2 FUN_80026140 into 0x800BE790, LoadImage) copies the tile from
    #      the plugin's decoded cache CACHE + idx x 512 into 0x800BE790 instead (128 words, ~0.6k cycles vs the RNC2 decode)
    #      when CACHE != 0 (only while the map screen is open in a Driver 2 city; host-only memory, M8: the PS1 path decodes as
    #      before). v0 = idx x 2 here; Driver 1's LoadImage setup at 0x800563A4 follows.
    for a in range(C511_DCAC, C511_DCAC + 68, 4):
        if word(a) != 0:
            raise RuntimeError("C511: DCAC word %08X not free" % a)
    cw = asm(C511_DCAC, ["lw t1, %d(gp)" % (C511_CACHE - 0x80096770), "lw v1, 0xe88(gp)", "beq t1, zero, ORIG", "sll t2, v0, 8",
                         "addu t1, t1, t2", "lui t3, 0x800c", "addiu t3, t3, -0x1870", "addiu t4, t1, 512",
                         "L:", "lw t5, 0(t1)", "addiu t1, t1, 4", "sw t5, 0(t3)", "bne t1, t4, L", "addiu t3, t3, 4",
                         "j 0x800563a4", "nop", "ORIG:", "j 0x80056388", "nop"], C511_DCAC + 68)
    out += [(C511_DCAC + 4 * k, 0, w, "C511 DCAC %d" % k) for k, w in enumerate(cw) if w]
    old = asm(0x80056384, ["lw v1, 0xe88(gp)"])[0]
    if word(0x80056384) != old:
        raise RuntimeError("C511: 0x80056384 is not LoadMapTile's 'lw v1, 0xe88(gp)'")
    out.append((0x80056384, old, asm(0x80056384, ["j %#x" % C511_DCAC])[0], "C511: LoadMapTile decode -> DCAC"))
    cw = asm(C511_MCUL, ["lui t1, 0x8005", "addiu t1, t1, 0x7e3c", "bne ra, t1, VIS", "addiu t2, s0, 63",
                         "sltiu t2, t2, 575", "addiu t3, s1, 63", "sltiu t3, t3, 303", "and t2, t2, t3",
                         "bne t2, zero, VIS", "nop", "j 0x800563bc", "nop", "VIS:", "j 0x80056318", "nop"], C511_MCUL_END)
    out += [(C511_MCUL + 4 * k, word(C511_MCUL + 4 * k), w, "C511 MCUL %d" % k) for k, w in enumerate(cw)
            if w != word(C511_MCUL + 4 * k)]
    return out


# C483 (part 2): the map screen's mission-target marker 0x800BE9B4 / BC goes through FUN_80058278, whose CITY 3 branch uses LA's
# constants (0x118, -0x1C; C122's open item); in a Driver 2 city (MAPD2) TGTC takes the plugin's words MKT (lo = X - l50, hi = Y -
# fp, the same transform as the player's marker) instead; the drawing (FUN_8005813C marker, FUN_8005847C line) is Driver 1's.
def c483t_patches(exe_path):
    if not C483_EXE:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    for a in range(C483_TGTC, C483_TGTC + 48, 4):
        if word(a) != 0:
            raise RuntimeError("C483: TGTC word %08X not free" % a)
    g = lambda a: a - 0x80096770
    cw = asm(C483_TGTC, ["lw at, %d(gp)" % C122_MAPD2_GP, "lw t0, %d(gp)" % g(C483_MKT), "beq at, zero, D1", "nop",
                         "sra t1, t0, 16", "sll t0, t0, 16", "sra t0, t0, 16", "sw t0, 0(a0)", "jr ra", "sw t1, 4(a0)",
                         "D1:", "j 0x80058278", "nop"], C483_TGTC + 48)
    out = [(C483_TGTC + 4 * k, 0, w, "C483 TGTC %d" % k) for k, w in enumerate(cw) if w]
    old, new = asm(0x80058068, ["jal 0x80058278"])[0], asm(0x80058068, ["jal %#x" % C483_TGTC])[0]
    if word(0x80058068) != old:
        raise RuntimeError("C483: 0x80058068 is not the target marker's jal 0x80058278")
    out.append((0x80058068, old, new, "C483: map-screen target marker -> TGTC"))
    return out


def c511_seeds():
    """#172 caves to seed (seeds/ghidra_funcs.txt) in the regenerate window: C483's TGTC + C511's MCUL / MDRW / DCAC"""
    return ([C483_TGTC] if C483_EXE else []) + ([C511_MCUL, C511_MDRW, C511_DCAC] if C511_EXE else [])


# C494 'D2 maps minimap: zoom in 20 %': Driver 1 scales its minimap two ways - the tile mesh in FUN_8005474C (RotMatrix z, row 0
# x 1.5 at 0x80054EB4..0x80054F04) and every marker / blip / cone / compass / pointer in WorldToOverheadMapPositions FUN_800539C8
# (rows x 1.6 / x 1). MZF (cave, 13 words) scales all 9 elements of the matrix at v0 by MZ / 256 (zero-block word, plugin: 307 in a
# Driver 2 city with CHI_C494, else 0 = return at once). Sites: 0x80054EB4.. rewritten to Driver 1's exact 1.5 (|3m| < 32768, so the
# int16 round trip of the original is the identity) + jal MZF (v0 = s0 = the matrix); 0x80053AB0.. (the translation branch, 10
# words) compacted + jal MZF with 'addiu v0, sp, 0x10' (Driver 1's next word) as its delay slot. Row 2 of the 0x8005474C matrix
# and row 1 of the 0x800539C8 matrix only reach unused outputs (vz / vy of a vz / vy = 0 input). The plugin also shortens CITY 3's
# compass vector (0x8008B248) by the same factor so the N keeps Driver 1's size.
def c494_patches(exe_path):
    if not C494_EXE:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    g = lambda a: a - 0x80096770
    cw = asm(C494_MZF, ["lw t8, %d(gp)" % g(C494_MZ), "addiu t9, v0, 18", "beq t8, zero, RET", "move v1, v0",
                        "L:", "lh t7, 0(v1)", "addiu v1, v1, 2", "mult t7, t8", "mflo t7", "sra t7, t7, 8",
                        "bne v1, t9, L", "sh t7, -2(v1)", "RET:", "jr ra", "nop"], C494_MZF_END)
    out = [(C494_MZF + 4 * k, word(C494_MZF + 4 * k), w, "C494 MZF %d" % k) for k, w in enumerate(cw)
           if w != word(C494_MZF + 4 * k)]
    a0, n0 = 0x80054EB4, 21
    oldm = [word(a0 + 4 * k) for k in range(n0)]
    exp = asm(a0, ["lh v0, 0x270(sp)", "lh a2, 0x272(sp)", "lh a1, 0x274(sp)", "sll a0, v0, 1", "addu a0, a0, v0",
                   "sll v1, a2, 1", "addu v1, v1, a2", "sll v0, a1, 1", "addu v0, v0, a1", "sh a0, 0x270(sp)",
                   "sll a0, a0, 16", "sra a0, a0, 17", "sh v1, 0x272(sp)", "sll v1, v1, 16", "sra v1, v1, 17",
                   "sh v0, 0x274(sp)", "sll v0, v0, 16", "sra v0, v0, 17", "sh a0, 0x270(sp)", "sh v1, 0x272(sp)",
                   "sh v0, 0x274(sp)"])
    if oldm != exp:
        raise RuntimeError("C494: 0x80054EB4.. is not Driver 1's row-0 x 1.5")
    newm = asm(a0, ["lh v0, 0x270(sp)", "lh a2, 0x272(sp)", "lh a1, 0x274(sp)", "sll a0, v0, 1", "addu a0, a0, v0",
                    "sll v1, a2, 1", "addu v1, v1, a2", "sll v0, a1, 1", "addu v0, v0, a1", "sra a0, a0, 1",
                    "sra v1, v1, 1", "sra v0, v0, 1", "sh a0, 0x270(sp)", "sh v1, 0x272(sp)", "sh v0, 0x274(sp)",
                    "jal %#x" % C494_MZF, "move v0, s0"], a0 + 4 * n0)
    out += [(a0 + 4 * k, oldm[k], newm[k], "C494: minimap mesh matrix %d" % k) for k in range(n0) if oldm[k] != newm[k]]
    b0, n1 = 0x80053AB0, 10
    oldb = [word(b0 + 4 * k) for k in range(n1)]
    expb = asm(b0, ["beq t1, zero, 0x80053ac4", "sh v0, 0x14(sp)", "sw zero, 0x24(sp)", "j 0x80053ad4", "sw zero, 0x2c(sp)",
                    "addiu v0, zero, 0x1c0", "sw v0, 0x24(sp)", "addiu v0, zero, 0xbe", "sw v0, 0x2c(sp)", "addiu v0, sp, 0x10"])
    if oldb != expb:
        raise RuntimeError("C494: 0x80053AB0.. is not Driver 1's translation branch")
    newb = asm(b0, ["sh v0, 0x14(sp)", "addiu v0, zero, 0x1c0", "beq t1, zero, T", "addiu at, zero, 0xbe", "move v0, zero",
                    "move at, zero", "T:", "sw v0, 0x24(sp)", "sw at, 0x2c(sp)", "jal %#x" % C494_MZF, "addiu v0, sp, 0x10"])
    out += [(b0 + 4 * k, oldb[k], newb[k], "C494: blip matrix %d" % k) for k in range(n1) if oldb[k] != newb[k]]
    return out


# --- C484 sprite (tree) shadows sorted under the ground in the Driver 2 cities (Infrastructure #177, 18.11.) ---------------------
# Driver 1's sprite shadows (DrawMapPSX 0x8002CE04..: near FUN_8002BDB0 = 4 x 4 pieces at (sum of 4 SZ >> 5), far FUN_8002C29C =
# one quad at SZ >> 3) go into the OT at index + 0x100 (the '0x400(reg)' of both addPrims). Driver 1's ground tiles sit at
# + 0x180 / + 0x280, so its shadows lie on the ground. C255 / C344 moved the Driver 2 cities' ground to Driver 2's per-piece depth
# (+ 176 road / + 302 grass / + 99 strips = REDRIVER2 tile.c 133 / 229 / 75 x 1.32): the shadows at + 256 now sort BEHIND most ground
# pieces near them and are painted over piecewise (cut / missing shadows that change with the view). Driver 2 (REDRIVER2 draw.c
# addSubdivSpriteShadow) puts a sprite shadow at its depth + 28 (= 37 at our 1.32 scale), i.e. over the tiles at that depth.
# Fix (in place, no cave): both OT byte offsets get + SHB (zero-block word, plugin: 0 in Driver 1 cities = Driver 1 bit for bit,
# (37 - 256) x 4 in the Driver 2 cities). Far: draw_buffer via gp (lw a3, 0xdc0(gp) = 0x80097530) and a1 = nor(t0) free the 2 words
# for 'lw t1, SHB(gp)' + 'addu a0, a0, t1'; near: draw_buffer via gp frees 1 word, the 't2 += 0x28' moves into the load-delay
# nop after the second OT read (t2 is not read in between). PS1-native (exe + one RAM word).
def c484_patches(exe_path):
    if not C484_EXE:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    g = lambda a: a - 0x80096770
    out = []
    a0 = 0x8002C4AC
    old = asm(a0, ["lui a1, 0xff", "ori a1, a1, 0xffff", "lui t0, 0xff00", "lw a0, 0x54(sp)", "lui a3, 9",
                   "lw a3, 0x7530(a3)", "lw v1, 0(a2)", "sra a0, a0, 3", "lw v0, 4(a3)", "sll a0, a0, 2", "addu v0, a0, v0"])
    new = asm(a0, ["lui t0, 0xff00", "lw a0, 0x54(sp)", "nor a1, t0, zero", "lw a3, %d(gp)" % g(0x80097530),
                   "lw t1, %d(gp)" % g(C484_SHB), "sra a0, a0, 3", "lw v1, 0(a2)", "sll a0, a0, 2", "lw v0, 4(a3)",
                   "addu a0, a0, t1", "addu v0, a0, v0"])
    for k in range(len(old)):
        if word(a0 + 4 * k) != old[k]:
            raise RuntimeError("C484: far sprite shadow site %08X" % (a0 + 4 * k))
        if old[k] != new[k]:
            out.append((a0 + 4 * k, old[k], new[k], "C484: far sprite shadow OT + SHB %d" % k))
    b0 = 0x8002C228
    old = asm(b0, ["lui a1, 9", "lw a1, 0x7530(a1)", "addiu t2, t2, 0x28", "lw v0, 4(a1)", "lw v1, 0(t3)", "addu v0, a0, v0",
                   "lw v0, 0x400(v0)", "and v1, v1, s0", "and v0, v0, t8", "or v1, v1, v0", "sw v1, 0(t3)", "lw v0, 4(a1)",
                   "and v1, t3, t8", "addu a0, a0, v0", "lw v0, 0x400(a0)", "nop"])
    new = asm(b0, ["lw a1, %d(gp)" % g(0x80097530), "lw v1, %d(gp)" % g(C484_SHB), "lw v0, 4(a1)", "addu a0, a0, v1",
                   "lw v1, 0(t3)", "addu v0, a0, v0",
                   "lw v0, 0x400(v0)", "and v1, v1, s0", "and v0, v0, t8", "or v1, v1, v0", "sw v1, 0(t3)", "lw v0, 4(a1)",
                   "addiu t2, t2, 0x28", "addu a0, a0, v0", "lw v0, 0x400(a0)", "and v1, t3, t8"])
    for k in range(len(old)):
        if word(b0 + 4 * k) != old[k]:
            raise RuntimeError("C484: near sprite shadow site %08X" % (b0 + 4 * k))
        if old[k] != new[k]:
            out.append((b0 + 4 * k, old[k], new[k], "C484: near sprite shadow OT + SHB %d" % k))
    return out


def c494_seeds():
    return [C494_MZF] if C494_EXE else []



# --- C655 Driver 2's 2 x 2 mid-band ground pieces (Infrastructure #229 26.11.; user probe 60 snap 184747 'grounds / slabs through
# the road'; NOTES '#229') ----------------------------------------------------------------------------------------------------
# Driver 2 (REDRIVER2 tile.c DrawTILES): Z < 2000 TileNxN(4), Z <= 4000 TileNxN(2, 35), beyond Tile1x1; every piece / polygon at
# its own depth (drawMesh addPrim(ot + (Z >> 1) + ofse)). Driver 1: origin depth < 2000 -> the near routine 0x800287A4 (4 x 4 +
# clip; per piece since C344), else the hand-written mid routine 0x80027098 = ONE OT slot per tile, so a sunken slope tile
# (Chicago 122) whose origin is nearer than the DETAIL_ROAD1 tile over it painted over the road at 2000..5300 (#221: per-polygon
# slots cannot order them either; 2 x 2 pieces can). CHI_C655_EXE=1 (default OFF):
#   CAVE  C255N's cave rewritten in its 21 words (0x80012058..0x800120AB, the tail = the rest of the same libcd error text):
#         Driver 1's band + C255N's NBM rule unchanged; then, while MM (0x80093EF8) != 0 and depth < MM, the tile also takes the
#         near routine, with CNT (0x80093EF4) = C655_TBL + 0x18 for that call (cleared after it).
#   NEAR  the three 4 x 4 calls of FUN_80027E08 (polygon types 0 / 1) pass a2 = CNT (0 = Driver 1's 4 x 4), the strip call 0x14.
#   E08   FUN_80027E08's prologue: count = (a2 & 0x1F) ^ 0x10 (0 -> 16, 0x14 -> 4, TBL + 0x18 -> 4), table 0x8008904C + (count &
#         0x10) (= Driver 1's 0x8008905C / 0x8008904C) or, a2 < 0, a2 - 0x18 = C655_TBL and MK (0x800939A0) cleared (no strip
#         bias for 2 x 2 type-1 pieces, Driver 2 _ofse[1] = ofse); `move a1, a0` dropped (a0 / a1 swap roles in its texture lookup).
#   TBL   0x800103FC..0x8001040B = the near routine's 'error!! = %d\n' (printf'd only for a polygon type > 4; refscan: no other
#         reference) -> the 2 x 2 piece table = corners of the 5 x 5 grid (0x80089030 layout, as 0x8008905C).
# MM 0 (every Driver 1 city; plugin CHI_C655 off) = Driver 1 / C255N exactly. Pieces sort through C344's PP (WP): the plugin
# writes MM only with WP set. Needs C255N (default on). PS1-native (exe + 2 RAM words; M8: the level-load code writes MM).
C655_ON = os.environ.get("CHI_C655_EXE", "1") == "1"   # #233 window 27.11.: default ON (=0 off)
C655_CNT, C655_MM, C655_TBL = 0x80093EF4, 0x80093EF8, 0x800103FC


def c655_cave_code():
    g = lambda a: "%d(gp)" % (a - 0x80096770)
    t = C655_TBL + 0x18
    lo = t & 0xFFFF
    return ["slti at, a3, 0x7d0", "bne at, zero, NEAR", "lw v0, " + g(C255N_NBM),   # Driver 1's band (delay: NBM)
            "lh at, 8(a2)",                                                       # tile radius (C255N)
            "beq v0, zero, T2", "addu v0, v0, at",
            "slt at, a3, v0", "bne at, zero, NEAR", "nop",                        # C255N: depth < radius + NBM -> 4 x 4
            "T2:", "lw v0, " + g(C655_MM), "lui at, 0x%x" % ((t + 0x8000) >> 16),
            "slt v0, a3, v0", "beq v0, zero, MID", "addiu at, at, %d" % (lo - 0x10000 if lo & 0x8000 else lo),
            "sw at, " + g(C655_CNT),                                              # C655: depth < MM -> 2 x 2
            "NEAR:", "jal 0x800287a4", "move a1, a3",
            "j 0x8002752c", "sw zero, " + g(C655_CNT),
            "MID:", "j 0x80027534", "nop"]


def c655_table():
    rows = [[0, 1, 3, 6, 7], [2, 5, 4, 9, 8], [15, 16, 12, 10, 11], [18, 17, 13, 14, 21], [19, 20, 24, 23, 22]]  # 0x80089030
    out = []
    for i in (0, 2):
        for j in (0, 2):
            b = [rows[i][j], rows[i][j + 2], rows[i + 2][j], rows[i + 2][j + 2]]
            out.append(b[0] | b[1] << 8 | b[2] << 16 | b[3] << 24)
    return out


def c655_patches(exe_path):
    if not C655_ON:
        return []
    if not (C255N_ON and C344_ON):
        raise RuntimeError("C655 needs C255N (cave) and C344 (per-piece slots)")
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    g = lambda a: "%d(gp)" % (a - 0x80096770)
    out = []

    def put(a, ln, old, note):
        if word(a) != old:
            raise RuntimeError("C655: %08X is %08X, not Driver 1's %08X (%s)" % (a, word(a), old, note))
        new = asm(a, [ln])[0] if isinstance(ln, str) else ln
        if new != old:
            out.append((a, old, new, note))
    if word(C655_CNT) or word(C655_MM):
        raise RuntimeError("C655: CNT / MM words not free")
    if img[C655_TBL - base:C655_TBL - base + 16] != b"error!! = %d\n\x00\x00\x00":
        raise RuntimeError("C655: 0x800103FC is not the near routine's error text")
    pro = asm(0x80027E08, ["addiu sp, sp, -0x58", "sw s3, 0x4c(sp)", "sw s2, 0x48(sp)", "move s2, a3", "sw ra, 0x50(sp)",
                           "sw s1, 0x44(sp)", "sw s0, 0x40(sp)",
                           "andi s3, a2, 0x1f", "xori s3, s3, 0x10", "lui s1, 0x8009", "andi v0, s3, 0x10", "addu s1, s1, v0",
                           "bgez a2, 0x80027e48", "addiu s1, s1, -0x6fb4",
                           "addiu s1, a2, -0x18", "sw zero, " + g(C344_MK)])
    old = [0x27BDFFA8, 0x00802821, 0xAFB3004C, 0x00C09821, 0xAFB20048, 0x00E09021, 0x24020010, 0xAFBF0050, 0xAFB10044,
           0x16620004, 0xAFB00040, 0x3C020009, 0x08009F92, 0x2451905C, 0x3C020009, 0x2451904C]
    for k in range(16):
        put(0x80027E08 + 4 * k, pro[k], old[k], "C655: FUN_80027E08 prologue %d (count / table)" % k)
    for a, ln, o in ((0x80027E48, "sra v1, a0, 8", 0x00051A03), (0x80027E58, "sll a1, v1, 1", 0x00032040),
                     (0x80027E5C, "addu a1, a1, v0", 0x00822021), (0x80027E70, "sra v0, a0, 0xf", 0x000513C3),
                     (0x80027E7C, "lhu v1, 0(a1)", 0x94830000)):
        put(a, ln, o, "C655: FUN_80027E08 texture lookup a0 / a1 swap")
    for a in (0x800288CC, 0x800288E4, 0x80028914):
        put(a, "lw a2, " + g(C655_CNT), 0x24060010, "C655: near 4 x 4 call -> a2 = CNT")
    put(0x80028A6C, "addiu a2, zero, 0x14", 0x24060004, "C655: near strip call -> 0x14")
    for k, w in enumerate(c655_table()):
        put(C655_TBL + 4 * k, w, word(C655_TBL + 4 * k), "C655: 2 x 2 piece table %d" % k)
    return out


# --- C679 Extra draw: trees to the building edge + the lamp glow list nearest-first (Infrastructure #247, 27.11.; NOTES '#247') ---
# With Extra draw (27 x 27 window, buildings to ~39-42k through C283 / C546's FAR path) trees stopped at C217's 16-bit axis cut and,
# on diagonals, at camera depth 32767: draw_trees 0x8002C6DC loads the 32-bit offset into IR (16 bits) and puts the SATURATED IR into
# TR (C610 culls those in Driver 2 cities = trees end ~32.7k); the lamp glow list 0x800A663C (20 slots) is filled in cell order and
# a full list overwrites its last slot, so near lights could lose theirs once the window doubled. CHI_C679_EXE=1 (default OFF):
#   TC    the cell loop's cull call 0x8002CDFC -> TC (then C283W): while G679 != 0 a pure sprite (shape | flags2 << 16 & C283_MASK ==
#         0x4000 = a tree) enters cull_objects after its XWRAP load (no axis cut, as C283's buildings); lamps (flag 4) keep the cut.
#   TF    draw_trees' first word 'mtc2 t3, IR1' -> j TF (delay 'mtc2 t4, IR2' kept): G679 = 0 or |x| + |z| < 0x7000 -> Driver 1's
#         words; else TFAR = C283's FAR path: offset halved, MVMVA, TR = MAC x 2 (the true 32-bit depth, exact to one unit), Driver 1's
#         near reject (depth <= 100), and the OT slot from min(depth, 0x7FE8) (slot 4093 of the 4224-entry OT; 'srl at, t4, 1' at
#         0x8002C73C) while TRZ keeps the true depth (the cell loop stores it at sp + 0x2C).
#   GL    the glow-list add 0x8002D038 'bne s4, v0' -> j GL (delay 'lui t7, 0xa' kept): G679 = 0 -> Driver 1's branch / wrap; else
#         G679 = a 20-word depth array: a light deeper than 32700 is not listed (its glow would come from the saturated GTE IR), the
#         list appends while < 20 (D[n] = depth), a full list replaces its farthest entry when the new light is nearer (GF / GT).
# Caves (refscan + current-exe branch scan: no inbound reference): CV1 = C76D's 46-word nop slide 0x8004F638.. (the slide's first
# word 0x8004F630 becomes 'b 0x8004F6F0'; needs C76D), CV2 = the area-switch rewrite's tail 0x800340EC..0x80034138 after its 'b'
# and delay slot, CV3 = the dead libspu setter 0x800822A8..0x80082300, CV4 = the dead libmcrd function's tail after C255BIL's BUV
# 0x80078618..0x8007865C, CV5 = the C42M group-builder rewrite's tail 0x8003BD8C..0x8003BDC8 after its jr ra (Ghidra 0 xrefs
# for CV3; NOT 0x800849D8: its block 0x800849AC..0x80084A1C is copied at runtime (lui pair at 0x80084B4C / 54)). Gate G679 0x80093600
# (zero block, zero in 19 probe-60 / 61 RAM dumps, refscan 0). Plugin: chicago/c679/c679_xd.c (CHI_C679=1, default OFF: G679 =
# the array while Extra draw owns the window). G679 = 0 = Driver 1 bit for bit (CV1's branch only skips nops). PS1-native (exe +
# RAM; M8: a fixed 80-byte guest buffer instead of the host-allocated array). Seeds: c679_seeds() (TF, TFAR, TC, GL, GF, GT).
C679_ON = os.environ.get("CHI_C679_EXE", "0") == "1"
C679_G = 0x80093600
C679_GG = "%d(gp)" % (C679_G - 0x80096770)
C679_LIM, C679_ZOT, C679_GZ = 0x7000, 0x7FE8, 32700
C679_CV = ((0x8004F638, 0x8004F6F0), (0x800340EC, 0x80034138), (0x800822A8, 0x80082300), (0x80078618, 0x8007865C),
           (0x8003BD8C, 0x8003BDC8))


def _c679_gte(base, rt, rd):
    return ".word 0x%08X" % (base | REG[rt] << 16 | rd << 11)


def _c679_blocks():
    m2 = lambda rt, rd: _c679_gte(0x48800000, rt, rd)          # mtc2
    f2 = lambda rt, rd: _c679_gte(0x48000000, rt, rd)          # mfc2
    c2 = lambda rt, rd: _c679_gte(0x48C00000, rt, rd)          # ctc2
    cv1 = ["TFAR:", "sra t3, t3, 1", "sra t4, t4, 1", "sra t5, t5, 1", m2("t3", 9), m2("t4", 10), m2("t5", 11),
           "lui t3, 0xff00", "lui v0, 0x1f80", ".word 0x4A4DE012",                     # Driver 1's 0x8002C6E8..F0 (MVMVA)
           m2("ra", 23), "lw v1, 0x10(a0)", "lw t0, 0x1f0(v0)",                         # Driver 1's 0x8002C6F4..FC
           f2("t4", 25), f2("t2", 26), f2("t7", 27), "sll t4, t4, 1", "sll t2, t2, 1", "sll t7, t7, 1",   # TR = MAC x 2
           c2("t4", 5), c2("t2", 6),
           "slti t9, t7, 101", "beq t9, zero, TGO", "move t4, t7", "j 0x8002c724", "nop",   # Driver 1's near reject
           "TGO:", "jal 0x8002c694", c2("t7", 7),                                       # Driver 1's 0x8002C730 / 34, TRZ = depth
           "sltiu t9, t7, %d" % (C679_ZOT + 1), "bne t9, zero, TOK", "nop", "addiu t4, zero, %d" % C679_ZOT,   # OT clamp
           "TOK:", "j 0x8002c738", "nop",
           "TC:", "lw t8, " + C679_GG, "lw t7, 0(s1)", "beq t8, zero, TCP", "lui t8, 0x%x" % (C283_MASK >> 16),
           "ori t8, t8, 0x%x" % (C283_MASK & 0xFFFF), "and t7, t7, t8", "xori t7, t7, 0x4000", "beq t7, zero, TCX", "nop",
           "TCP:", "j 0x%x" % C283_CAVE, "nop",                                          # C283W
           "TCX:", "j 0x8002c5f4", "addu t9, zero, zero"]                                # cull_objects without the axis cut
    cv2 = ["TF:", "lw t9, " + C679_GG, m2("t3", 9), "bne t9, zero, TFT", m2("t5", 11),   # Driver 1's 0x8002C6DC / E4
           "TN:", "j 0x8002c6e8", "nop",
           "TFT:", "sra t9, t3, 31", "xor t8, t3, t9", "subu t8, t8, t9", "sra t9, t5, 31", "xor t7, t5, t9", "subu t7, t7, t9",
           "addu t8, t8, t7", "sltiu t8, t8, 0x%x" % C679_LIM, "bne t8, zero, TN", "nop", "j TFAR", "nop"]
    cv3 = ["GL:", "lw t9, " + C679_GG, "lw t8, 0x2c(sp)", "bne t9, zero, GON", "addiu t7, t7, 0x663c",
           "bne s4, v0, GROOM", "nop", "j 0x8002d044", "nop",                            # Driver 1 (v0 = 0x14): wrap
           "GROOM:", "j 0x8002d04c", "nop",
           "GON:", "slti at, t8, %d" % (C679_GZ + 1), "beq at, zero, GSKIP", "sltiu at, s4, 20", "bne at, zero, GAPP",
           "sll v1, s4, 2", "j GF", "addiu t0, t9, 76",
           "GAPP:", "addu v1, v1, t9", "j 0x8002d04c", "sw t8, 0(v1)",                    # D[n] = depth; Driver 1 appends
           "GSKIP:", "j 0x8002d250", "nop"]
    cv4 = ["GF:", "move t2, t9", "lw t1, 0(t9)",
           "GL1:", "lw t4, 0(t0)", "nop", "slt t5, t1, t4", "beq t5, zero, GN", "nop", "move t1, t4", "move t2, t0",
           "GN:", "bne t0, t9, GL1", "addiu t0, t0, -4", "j GT", "nop"]
    cv5 = ["GT:", "slt t5, t8, t1", "beq t5, zero, GX", "subu t3, t2, t9", "sw t8, 0(t2)", "addu t3, t3, t7", "sw s0, 0(t3)",
           "GX:", "j 0x8002d250", "nop"]
    blocks = list(zip(C679_CV, (cv1, cv2, cv3, cv4, cv5)))
    lab = {}
    for (lo, _hi), code in blocks:
        pc = lo
        for ln in code:
            if ln.endswith(":"):
                lab[ln[:-1]] = pc
            else:
                pc += 4
    res = lambda ln: " ".join(ln.split(" ")[:-1] + ["0x%x" % lab[ln.split(" ")[-1]]]) \
        if ln.split(" ")[0] in ("j", "jal") and ln.split(" ")[-1] in lab else ln
    return [((lo, hi), [res(x) for x in code]) for (lo, hi), code in blocks], lab


# --- C679 r3 (Infrastructure #264, 28.11.; user probe 62: with Extra draw the far end of the Star Island bridge, trees and other
# structures 'move with the camera', stretched / sliding; NOTES '#264') -------------------------------------------------------------
# Cause (buildings): C283 / C546's FAR path makes an object's TRANSLATION exact (TR = MAC x 2), but every vertex still goes through
# RTPT, whose IR1 / IR2 saturate at +-32767 before the perspective divide. The camera matrix row 0 carries the 512-wide x 1.6, so a
# vertex more than 20480 to the side is clamped; it can be on screen only deeper than 32767 (H = 256: |x| x 1.6 / z < 1), i.e. only
# with Extra draw. There its screen x sticks at 256 +- 32767 x 256 / SZ: a column near the screen edge that moves with the camera,
# the far bridge end 'following the car', stretched towards it. CHI_C679_EXE=3 (default OFF; r3 replaces #247's r2 words, never
# both): the FAR path's tail 0x80093DEC (C283 cave, 'sll at, at, 1') -> j F3 (delay 'sll v1, v1, 1' kept). F3: gate G679 0x80093600
# (runtime CHI_C679=1, Extra draw only) 0 -> C283's words (TR = MAC x 2, j 0x80030868); else the object is transformed at HALF scale:
# TR = MAC1..3 (the halved offset rotated, 32-bit), Driver 1's L matrix / model-space camera vector (0x80030874..A0), and the
# per-yaw rotation 0xA5E3C + t9 with every element halved (arithmetic, per halfword) before ctc2. RTPT then yields IR and SZ at half
# scale: SX = OFX + IR1 x H / SZ is unchanged (to one unit), IR1 saturates only beyond 2 x 20480 to the side (= off screen up to
# depth 65535), SZ = depth / 2 is read by no plain handler (screen points only; the subdivision handlers run for objects < 9000 deep,
# never FAR), and v0 keeps the true depth for Driver 1's LOD / OT code (0x80030920..). Back at 0x800308D8 (Driver 1's VXY0 packing).
# Caves (as #247 proved them: refscan + branch scan, no inbound reference): CV1 = C76D's nop slide 0x8004F638.. (0x8004F630 ->
# 'b 0x8004F6F0'), CV3 = the dead libspu setter 0x800822A8..0x80082300. Gate 0 / FARW 0 = Driver 1 / C283 bit for bit.
# PS1-native (guest code). Seeds: c679_seeds() (F3, F3B).
C679R3_ON = os.environ.get("CHI_C679_EXE", "3") == "3"   # #267 window 28.11. (probe 64): default r3 ON (=0 off, =1 r2)
C679R3_MINZ = 0x2000                   # half depth: objects nearer than 16384 keep C283's path (subdivision / near handlers)
C679R3_TAIL = 0x80093DEC               # C283 cave FAR tail 'sll at, at, 1' (C306 place, C546 on)


def _c679r3_blocks():
    m2 = lambda rt, rd: _c679_gte(0x48800000, rt, rd)          # mtc2
    f2 = lambda rt, rd: _c679_gte(0x48000000, rt, rd)          # mfc2
    c2 = lambda rt, rd: _c679_gte(0x48C00000, rt, rd)          # ctc2
    half = lambda w: ["srl t4, %s, 1" % w, "and t4, t4, t7", "and a3, %s, t8" % w, "or %s, t4, a3" % w]
    cv1 = ["F3:", "lw a3, " + C679_GG, "nop", "bne a3, zero, F3G", "nop",
           "F3OLD:", "sll at, at, 1", "j 0x80030868", "sll v0, v0, 1",                  # gate 0: C283's FAR tail
           "F3G:", "slti a3, v0, 0x%x" % C679R3_MINZ, "bne a3, zero, F3OLD", "nop",     # depth < 16384 (v0 = half): C283's
           "sra v1, v1, 1",                                                    # undo the delay slot's x 2
           c2("at", 5), c2("v1", 6), c2("v0", 7), "sll v0, v0, 1",                      # TR = half; v0 = true depth (LOD / OT)
           c2("t4", 8), c2("t5", 9), c2("t6", 10), c2("t7", 11), c2("t8", 12),          # Driver 1's 0x80030874..84 (L matrix)
           m2("t0", 9), m2("t1", 10), m2("t2", 11),                                      # 0x80030888..90 (halved offset, as C283)
           "lui a0, 0xa", "addiu a0, a0, 0x5e3c", ".word 0x4A4BE012", "addu a0, a0, t9",  # 0x80030894..A0 (L x IR)
           "lw t0, 0(a0)", "lw t1, 4(a0)", "lw t2, 8(a0)", "lw t5, 0xc(a0)", "lhu t6, 0x10(a0)",   # 0x800308A4..B4 (rotation)
           "lui t8, 0x8000", "ori t8, t8, 0x8000", "nor t7, t8, zero"]                  # sign mask / 0x7FFF7FFF
    cv1 += half("t0") + half("t1") + ["j F3B", "nop"]
    cv3 = ["F3B:"] + half("t2") + half("t5") + ["sll t6, t6, 16", "sra t6, t6, 17",                 # R33 halved (ctc2 takes the low 16)
           c2("t0", 0), c2("t1", 1), c2("t2", 2), c2("t5", 3),                          # 0x800308B8..C4
           f2("t0", 9), f2("t1", 10), "andi t0, t0, 0xffff", c2("t6", 4),               # 0x800308C8..D4
           "j 0x800308d8", "nop"]
    blocks = [((0x8004F638, 0x8004F6F0), cv1), ((0x800822A8, 0x80082300), cv3)]
    lab = {}
    for (lo, _hi), code in blocks:
        pc = lo
        for ln in code:
            if ln.endswith(":"):
                lab[ln[:-1]] = pc
            else:
                pc += 4
    res = lambda ln: " ".join(ln.split(" ")[:-1] + ["0x%x" % lab[ln.split(" ")[-1]]]) \
        if ln.split(" ")[0] in ("j", "jal") and ln.split(" ")[-1] in lab else ln
    return [((lo, hi), [res(x) for x in code]) for (lo, hi), code in blocks], lab


def _c679r3_apply(out, exe_path):
    """C679 r3 words merged into the composed patch list (0x80093DEC sits on C283's cave words)."""
    if not (C283_ON and C306_ON and C546_ON and os.environ.get("CHI_C76D", "1") != "0"):
        raise RuntimeError("C679 r3 needs C283 (C306 place), C546_EXE (the FAR tail at 0x80093DEC) and C76D (cave CV1)")
    img, base = load_exe(exe_path)
    cur = {pc: new for pc, _o, new, _n in out}
    word = lambda a: cur[a] if a in cur else struct.unpack_from("<I", img, a - base)[0]
    if word(C679_G) != 0:
        raise RuntimeError("C679 r3: G679 0x80093600 is not free")
    if word(C679R3_TAIL) != asm(C679R3_TAIL, ["sll at, at, 1"])[0] or word(C679R3_TAIL + 4) != asm(0, ["sll v1, v1, 1"])[0]             or word(C679R3_TAIL + 8) != asm(C679R3_TAIL + 8, ["j 0x80030868"])[0]:
        raise RuntimeError("C679 r3: C283's FAR tail is not at 0x80093DEC")
    if word(0x8004F630) != 0 or word(0x8004F634) != 0 or word(0x8004F6F0) != 0x90620004 or word(0x800822A8) != 0x3C050009:
        raise RuntimeError("C679 r3: C76D slide / libspu setter moved")
    blocks, lab = _c679r3_blocks()
    new = {}
    for k, ((lo, hi), code) in enumerate(blocks):
        if k == 0 and any(word(a) != 0 for a in range(lo, hi, 4)):
            raise RuntimeError("C679 r3: cave %08X is not the expected zero tail" % lo)
        for i, w in enumerate(asm(lo, code, hi)):
            new[lo + 4 * i] = (w, "C679 r3 cave %08X +%d" % (lo, i))
    new[0x8004F630] = (asm(0x8004F630, ["beq zero, zero, 0x8004f6f0"])[0], "C679 r3: C76D nop slide skipped (cave CV1)")
    new[C679R3_TAIL] = (asm(C679R3_TAIL, ["j 0x%x" % lab["F3"]])[0], "C679 r3: C283 FAR tail -> F3 (delay: sll v1, v1, 1)")
    res = []
    for pc, old, nw, note in out:
        if pc in new:
            nw, n2 = new.pop(pc)
            note = note + " + " + n2
        res.append((pc, old, nw, note))
    for pc in sorted(new):
        w, note = new[pc]
        o = struct.unpack_from("<I", img, pc - base)[0]
        if w != o:
            res.append((pc, o, w, note))
    return res


def c679_seeds():
    if C679R3_ON:
        lab = _c679r3_blocks()[1]
        return [lab["F3"], lab["F3B"]]
    if not C679_ON:
        return []
    lab = _c679_blocks()[1]
    return [lab[k] for k in ("TF", "TFAR", "TC", "GL", "GF", "GT")]


def c679_apply(out, exe_path):
    """C679 words merged into the composed patch list (CV1 / CV2 / 0x8002CDFC sit on C76D / area-switch / C283 words)."""
    if C679R3_ON:
        return _c679r3_apply(out, exe_path)
    if not C679_ON:
        return out
    if not (C283_ON and C306_ON and os.environ.get("CHI_C76D", "1") != "0" and os.environ.get("CHI_C42M") != "0"):
        raise RuntimeError("C679 needs C283 (C306 place), C76D (cave CV1), the area switch (CV2) and C42M (CV5)")
    img, base = load_exe(exe_path)
    cur = {pc: new for pc, _o, new, _n in out}
    word = lambda a: cur[a] if a in cur else struct.unpack_from("<I", img, a - base)[0]
    blocks, lab = _c679_blocks()
    new = {}
    if word(C679_G) != 0:
        raise RuntimeError("C679: G679 0x80093600 is not free")
    for k, ((lo, hi), code) in enumerate(blocks):
        if k in (0, 1, 4) and any(word(a) != 0 for a in range(lo, hi, 4)):
            raise RuntimeError("C679: cave %08X is not the expected zero tail" % lo)
        for i, w in enumerate(asm(lo, code, hi)):
            new[lo + 4 * i] = (w, "C679 cave %08X +%d" % (lo, i))
    if word(0x8004F630) != 0 or word(0x8004F634) != 0 or word(0x8004F6F0) != 0x90620004 or word(0x800340E4) != 0x10000043:
        raise RuntimeError("C679: C76D slide / area-switch tail moved")
    for a, old, ln, note in ((0x8004F630, 0, "beq zero, zero, 0x8004f6f0", "C679: C76D nop slide skipped (cave CV1)"),
                             (0x8002C6DC, 0x488B4800, "j 0x%x" % lab["TF"], "C679: draw_trees -> TF (delay: mtc2 t4, IR2)"),
                             (C283_CALL, asm(C283_CALL, ["jal 0x%x" % C283_CAVE])[0], "jal 0x%x" % lab["TC"],
                              "C679: cell-loop cull -> TC (then C283W)"),
                             (0x8002D038, 0x16820004, "j 0x%x" % lab["GL"], "C679: glow list add -> GL (delay: lui t7, 0xa)")):
        if word(a) != old:
            raise RuntimeError("C679: %08X is %08X, not %08X" % (a, word(a), old))
        new[a] = (asm(a, [ln])[0], note)
    res = []
    for pc, old, nw, note in out:
        if pc in new:
            nw, n2 = new.pop(pc)
            note = note + " + " + n2
        res.append((pc, old, nw, note))
    for pc in sorted(new):
        w, note = new[pc]
        o = struct.unpack_from("<I", img, pc - base)[0]
        if w != o:
            res.append((pc, o, w, note))
    return res


# --- C754 Driver 2's per-polygon sort for the PLAIN object polygons (Infrastructure #281, 29.11.; user: M4 'Tailing the drop'
# end cutscene, the gate post drawn over the car; NOTES '#281') ---------------------------------------------------------------
# Driver 1's world_renderer links every plain polygon of a model's sorted groups at the object's ORIGIN slot (0x78(v1) = a2 +
# depth / 2); only the near / light-quad handlers use a per-polygon slot ([0x1F8001AC] + (sum of 4 corner SZ >> 3) & 0x3FFC).
# Driver 2 (REDRIVER2 draw.c PlotBuildingModel: gte_avsz4, addPrim(ot + (Z >> 1))) sorts every building polygon by its own
# average depth, so a big model (the gate 826) whose origin is nearer than a car no longer paints its far post over it.
# CHI_C754_EXE=1 (default OFF):
#   TS   the transform store 0x80031074 'addi t7, t7, -3' -> j TS (delay = Driver 1's swc2 SXY0): SXY1 / SXY2 as Driver 1, and
#        while G754 != 0 and s0 < 0x1F800400 also SZ1..3 at T + (s0 - 0x1F8001F0) (T = 528 B, one word per screen point 0..131).
#   HB   the textured helper's link block 0x8003049C..0x800304CC rewritten in its 13 words: unsorted group -> s3 = s5 (Driver 1's
#        list), sorted -> s3 = origin entry; G754 != 0 -> j HC0 (-> HC). Then Driver 1's lw t3 / lw at, (s3) / sw v0, (s3).
#   HC   sum = SZ[c0] + SZ[c1] + SZ[c2] + SZ[c3] (FT4) or SZ[c2] again (FT3 = Driver 2's quad with a repeated corner), index bytes
#        of t1 as Driver 1 (mask 0x3FC), slot = (sum >> 3) & 0x3FFC, s3 = [0x1F8001AC] + slot; an object whose origin offset is
#        >= 0x2000 (depth >= 16384: C679 r3 may project it at half scale) keeps Driver 1's origin slot.
#   C67  C67's light-quad cave projects its quads itself and sends small ones to the plain FT4 handler (0x80011AC0): its delay slot
#        stores the polygon's prim pointer in W; HC0 (dead getter 0x80073EEC) sees W == v0 -> HG / HGB sum the GTE's SZ0..3.
# Caves = C679 r2's CV4 (TS + HG), CV2 (HC), CV5 (HC2 + HGB) - free while r3 is the C679 variant (r2 + C754 refused) - and the dead
# libgpu getter 0x80073EEC (HC0). T 0x800A1400 = the old model-table area between C42M's LOWUV rows (+ read slack to 0x800A1376)
# and car set 4's cosmetics rows 0x800A16A0. G754 0x800935F0 / W 0x800935F4 (zero block; G754 by the plugin: c335_coplight.c
# c754_frame, CHI_C754=1 in Driver 2 cities). G754 0 = Driver 1's links bit for bit (dead $at / s3 / s4 values and W differ).
# Flat F3 / F4 (rare in Driver 2 cities) keep the origin slot (no cave). Needs C67 (its 0x80011AC0 / C4 words) and C679 != r2.
# PS1-native (guest code + guest RAM; M8 host-only: the gate writer). Seeds: c754_seeds() (TS, HC0, HC, HC2, HC2B, HGB, HG).
# NOTES '#281' (proof: M4 end cutscene VK + GL, 4 D2 cities, Miami, c190 x5).
C754_ON = os.environ.get("CHI_C754_EXE", "0") == "1"
# C758 (#286, 30.11., memory checkup): G754 / W at 0x800935F0 / F4 lie INSIDE C102's per-car shadow offsets SHD[25] (0x80093480 + 16 x car):
# = SHD[23] corners 0 / 1 (the C721 class: G679 = SHD[24]). Car slot 23's shadow gets corner 0 + (G754, 0) and corner 1 + the prim
# pointer W (a band 30000 long), and C362's own SHD[23] writes flip the gate mid-frame. CHI_C758_EXE=1 (default OFF = C754 as built):
# both words move to the free words after C237's ENA (0x80093944 / 48; no D1 / project reference, C237 OVR ends 0x8009393C). The plugin
# reads the gate's address from TS's first word with CHI_C758=1 (c335_coplight.c).
C758_ON = os.environ.get("CHI_C758_EXE", "0") == "1"
C754_G = 0x80093944 if C758_ON else 0x800935F0
C754_GG = "%d(gp)" % (C754_G - 0x80096770)
C754_T = 0x800A1400
C754_TS = (0x80078618, 0x8007865C)                  # CV4: TS (13 words) + HGb (4)
C754_HC = ((0x800340EC, 0x80034138), (0x8003BD8C, 0x8003BDC8))   # CV2 (HC), CV5 (HC2 11 + HG 4)
C754_H0 = (0x80073EEC, 0x80073F04)                  # dead 6-word libgpu getter (refscan / Ghidra / bscan: no reference): HC0
C754_W = C754_G + 4                                 # C67's plain-path polygon (its v0), set in C67's delay slot 0x80011AC4
C754_WG = "%d(gp)" % (C754_W - 0x80096770)


def _c754_swc2(rt, off, base):
    return ".word 0x%08X" % ((0x3A << 26) | (REG[base] << 21) | (rt << 16) | (off & 0xFFFF))


def _c754_mfc2(rt, rd):
    return ".word 0x%08X" % (0x48000000 | (REG[rt] << 16) | (rd << 11))


def _c754_blocks():
    k = (C754_T - 0x1F8001F0) & 0xFFFFFFFF
    khi, klo = ((k + 0x8000) >> 16) & 0xFFFF, k & 0xFFFF
    tlo = C754_T & 0xFFFF
    srlv = ".word 0x%08X" % ((REG["t3"] << 21) | (REG["t1"] << 16) | (REG["s2"] << 11) | 6)   # srlv s2, t1, t3
    ts = ["TS:", "lw at, " + C754_GG, _c754_swc2(13, 4, "s0"), _c754_swc2(14, 8, "s0"),
          "beq at, zero, TSX", "andi at, s0, 0x400",
          "bne at, zero, TSX", "lui at, 0x%x" % khi, "addu at, at, s0",
          _c754_swc2(17, klo, "at"), _c754_swc2(18, klo + 4, "at"), _c754_swc2(19, klo + 8, "at"),
          "TSX:", "j 0x80031084", ".word 0x21EFFFFD",                            # delay: Driver 1's addi t7, t7, -3
          # HG (C67 path; within beq range of HC0): GTE SZ0..2 = corners 0..2
          "HG:", _c754_mfc2("at", 16), _c754_mfc2("s2", 17), "j HGB", _c754_mfc2("t3", 18)]
    # HC0: entered from HB with s4 = T & 0xFFFF0000 and s2 = t1 << 2 (its two delay slots). A polygon that C67's light-quad
    # handler projected itself (corners beyond tri_verts, not in T) arrives with W == v0: its corner SZ are still GTE SZ0..3.
    h0 = ["HC0:", "lw at, " + C754_WG, "andi s2, s2, 0x3fc", "beq at, v0, HG", "addu s2, s2, s4",
          "j HC", "sw zero, " + C754_WG]
    # s3 keeps Driver 1's origin entry until the end; t3 (loaded by Driver 1 only after HC) is a free temp here
    hc1 = ["HC:", "lw at, 0x%x(s2)" % tlo,                                                           # c0
           "srl s2, t1, 6", "andi s2, s2, 0x3fc", "addu s2, s2, s4", "lw t3, 0x%x(s2)" % tlo,      # c1
           "srl s2, t1, 14", "andi s2, s2, 0x3fc", "addu s2, s2, s4", "lw s2, 0x%x(s2)" % tlo,     # c2
           "addu at, at, t3", "srl t3, t0, 22", "addiu t3, t3, -14",                               # 14 (FT3) / 22 (FT4)
           "addu at, at, s2", srlv, "andi s2, s2, 0x3fc", "j HC2", "addu s2, s2, s4"]
    # origin offset >= 0x2000 (object depth >= 16384: C679 r3 may have projected it at half scale) -> Driver 1's origin slot
    hc2 = ["HC2:", "lw s2, 0x%x(s2)" % tlo,                                                        # c3 / c2 again
           "HC2B:", "lw t3, 0x1ac(v1)", "addu at, at, s2",
           "srl at, at, 3", "subu s2, s3, t3", "sltiu s2, s2, 0x2000", "beq s2, zero, HC4",
           "andi at, at, 0x3ffc", "addu s3, t3, at",
           "HC4:", "j 0x800304c4", "nop",
           # HGB (C67 path, 2nd half): at = c0 + c1 (+ c2 in the delay), s2 = SZ3 = corner 3 -> HC2's base load
           "HGB:", "addu at, at, s2", _c754_mfc2("s2", 19), "j HC2B", "addu at, at, t3"]
    blocks = [(C754_TS, ts), (C754_H0, h0), (C754_HC[0], hc1), (C754_HC[1], hc2)]
    lab = {}
    for (lo, _hi), code in blocks:
        pc = lo
        for ln in code:
            if ln.endswith(":"):
                lab[ln[:-1]] = pc
            else:
                pc += 4
    res = lambda ln: " ".join(ln.split(" ")[:-1] + ["0x%x" % lab[ln.split(" ")[-1]]]) \
        if ln.split(" ")[0] in ("j", "jal", "beq", "bne") and ln.split(" ")[-1] in lab else ln
    return [((lo, hi), [res(x) for x in code]) for (lo, hi), code in blocks], lab


def _c754_hb(lab):
    return ["andi at, s5, 0xf", "lw t2, 8(a1)", "beq at, zero, 0x800304c4", "move s3, s5",          # unsorted: Driver 1's list
            "lw at, " + C754_GG, "lw s3, 0x78(v1)", "beq at, zero, 0x800304c4", "lui s4, 0x%x" % (C754_T >> 16),
            "j 0x%x" % lab["HC0"], "sll s2, t1, 2",                                                 # gate on: per polygon
            "lw t3, 0xc(a1)", "lw at, 0(s3)", "sw v0, 0(s3)"]


def c754_seeds():
    if not C754_ON:
        return []
    lab = _c754_blocks()[1]
    return [lab["TS"], lab["HC0"], lab["HC"], lab["HC2"], lab["HC2B"], lab["HGB"], lab["HG"]]


def c754_apply(out, exe_path):
    """C754 words merged into the composed patch list (caves = C679 r2's CV2 / CV4 / CV5)."""
    if not C754_ON:
        return out
    if C679_ON:
        raise RuntimeError("C754 uses C679 r2's caves CV2 / CV4 / CV5: not with CHI_C679_EXE=1")
    img, base = load_exe(exe_path)
    cur = {pc: new for pc, _o, new, _n in out}
    word = lambda a: cur[a] if a in cur else struct.unpack_from("<I", img, a - base)[0]
    if word(C754_G) != 0 or any(word(a) for a in range(C754_T, C754_T + 0x210, 4) if base <= a < base + len(img)):
        raise RuntimeError("C754: G754 / T not free")
    hb_old = [0x32A1000F, 0x10200007, 0, 0x8C730078, 0x8CAA0008, 0x8CAB000C, 0x8E610000, 0x0800C134, 0xAE620000,
              0x8EA10000, 0x8CAA0008, 0x8CAB000C, 0xAEA20000]
    if [word(0x8003049C + 4 * i) for i in range(13)] != hb_old or word(0x80031074) != 0x21EFFFFD \
            or word(0x80031078) != 0xEA0C0000 or word(0x80031084) != 0x1DE00003:
        raise RuntimeError("C754: world_renderer helper / transform store not Driver 1's words")
    if word(0x800340E4) != 0x10000043 or word(0x8003BD84) != 0x03E00008 or word(0x80078610) != asm(0x80078610, ["j 0x80027a54"])[0]:
        raise RuntimeError("C754: cave fences moved (area-switch 'b' / C42M jr ra / BUV j)")
    if any(word(a) for r in C754_HC for a in range(r[0], r[1], 4)):
        raise RuntimeError("C754: CV2 / CV5 not the expected nops")
    if [word(C754_H0[0] + 4 * i) for i in range(6)] != [0x3C020009, 0x8C42E8BC, 0, 0x8C420000, 0x03E00008, 0]:
        raise RuntimeError("C754: the dead getter 0x80073EEC is not the expected words")
    if word(C754_W) != 0 or word(0x80011AC0) != asm(0x80011AC0, ["j 0x8003056c"])[0] or word(0x80011AC4) != 0:
        raise RuntimeError("C754: W not free or C67's plain-path jump 0x80011AC0 / nop 0x80011AC4 moved (needs C67)")
    blocks, lab = _c754_blocks()
    new = {}
    for (lo, hi), code in blocks:
        for i, w in enumerate(asm(lo, code, hi)):
            new[lo + 4 * i] = (w, "C754 cave %08X +%d" % (lo, i))
    for i, w in enumerate(asm(0x8003049C, _c754_hb(lab))):
        new[0x8003049C + 4 * i] = (w, "C754: textured helper link block %d" % i)
    new[0x80031074] = (asm(0x80031074, ["j 0x%x" % lab["TS"]])[0], "C754: transform store -> TS (delay: swc2 SXY0)")
    new[0x80011AC4] = (asm(0x80011AC4, ["sw v0, " + C754_WG])[0], "C754: C67 plain path marks its polygon (W = v0)")
    res = []
    for pc, old, nw, note in out:
        if pc in new:
            if nw != 0 or not (any(lo <= pc < hi for lo, hi in C754_HC) or pc == 0x80011AC4):   # CV2 / CV5 nops, C67's delay nop
                raise RuntimeError("C754: %08X already patched (%s)" % (pc, note))
            w2, n2 = new.pop(pc)
            nw, note = w2, note + " + " + n2
        res.append((pc, old, nw, note))
    for pc in sorted(new):
        w, note = new[pc]
        o = struct.unpack_from("<I", img, pc - base)[0]
        if w != o:
            res.append((pc, o, w, note))
    return res


# --- C901 primitive buffer: Driver 1's effects pass after the cars (Infrastructure #392, 23.12.; CHI_C901_EXE=1, default OFF) ----
# FUN_80048660 (hubcaps, debris 60, leaves 50, smoke / sparks 80 slots) runs after the car pass and has no size check; the car
# pass FUN_80014A8C keeps only 3000 B free. Survival, NIGHTMARE switched on in play, 22 cops: up to 3300 B past the 0x1E000 buffer
# (#401's C902 guard) -> C117 parser reset / GP0 halt. Driver 1's own overflow stop in 0x800513D4 is gone since SPOOL_RESET.
#  (1) car pass: Driver 2's rule (REDRIVER2 draw.c:557-561: stop below 3000 + 5800 free, low detail below that + 2000 per car still to
#      draw) with 11640 = the largest car 7200 (measured 7136, with the plugins' packets) + hubcaps 1400 (measured 462) + 3040 for the
#      replay panel (532 with one camera) or the pause menu (1932): what is drawn without a check always fits. The effects are not in it:
#      40 B per live slot on top made near cars low detail in many frames. The player's car is drawn before this pass.
#  (2) effects pass: a debris / leaf / smoke / spark packet is only built while more than C901_KEEP bytes are left (the plugins'
#      own limit too); the slot's movement and life go on, only the picture is left out for that frame. Buffer size = -XPBN
#      (0x1E000, or 0x50000 with Extra draw distance / Nightmare set before the level).
# Cave: the unreferenced texture-page search 0x80051898..0x8005192C, 26 of 37 words (refscan: no jump, no lui / addiu pair and no pointer in
# KSEG0 or KUSEG form; the library functions 0x80077C30 / 0x80084EDC look dead too but sit in libapi's / libpad's pointer tables).
C901_ON = os.environ.get("CHI_C901_EXE", "0") == "1"
C901_CAVE, C901_CAVE_END = 0x80051898, 0x8005192C
C901_KEEP = 0x1000
C901_CARS = 7200 + 1400 + 3040
C901_XPBN = -0x3348
C901_DEBRIS, C901_SMOKE = (0x80048714, 0x80048750, 0x8004886C, 0x80048A34), (0x80048AC0, 0x80048AD0, 0x80048C54)


def c901_code():
    return ["lw v1, 0xdc0(gp)", "lw v0, %d(gp)" % C901_XPBN, "lw at, 0(v1)", "lw v1, 8(v1)", "addu v0, v0, at", "subu v0, v0, v1",
            "slti v0, v0, %d" % -C901_KEEP, "beq v0, zero, FULL", "andi v1, ra, 0xfff",       # called instead of the four drawers,
            "slti v0, v1, 0xac0", "beq v0, zero, SMOKES", "slti v0, v1, 0xad8",               # told apart by the return address
            "j 0x800481c8", "nop",
            "SMOKES:", "bne v0, zero, WATER", "slti v0, v1, 0xb00", "beq v0, zero, SPARK", "nop", "j 0x80048e88", "nop",
            "WATER:", "j 0x80045a04", "nop", "SPARK:", "j 0x80045cec", "nop", "FULL:", "jr ra", "nop"]


def c901_seeds():
    return [C901_CAVE]


def c901_patches(exe_path):
    if not C901_ON:
        return []
    img, base = load_exe(exe_path)
    word = lambda a: struct.unpack_from("<I", img, a - base)[0]
    jal = lambda t: asm(0x80048660, ["jal 0x%x" % t])[0]
    want = {0x80014C98: 0x2463F448, 0x80014CB8: 0x28620FA0, 0x80048AC0: jal(0x80045A04), 0x80048AD0: jal(0x80048E88),
            0x80048C54: jal(0x80045CEC), C901_CAVE: 0x9482000E, C901_CAVE_END - 8: 0x03E00008, C901_CAVE - 8: 0x03E00008}
    want.update({a: jal(0x800481C8) for a in C901_DEBRIS})
    for a, w in want.items():
        if word(a) != w:
            raise RuntimeError("C901: %08X = %08X, not Driver 1's %08X" % (a, word(a), w))
    new = {0x80014C98: "addiu v1, v1, %d" % -C901_CARS, 0x80014CB8: "slti v0, v1, 0"}
    new.update({a: "jal 0x%x" % C901_CAVE for a in C901_DEBRIS + C901_SMOKE})
    out = [(a, word(a), asm(a, [ln])[0], "C901: " + ln) for a, ln in new.items()]
    code = asm(C901_CAVE, c901_code(), C901_CAVE_END)
    return out + [(C901_CAVE + 4 * k, word(C901_CAVE + 4 * k), w, "C901 cave %d" % k) for k, w in enumerate(code) if w != word(C901_CAVE + 4 * k)]


if __name__ == "__main__":
    import sys
    exe = sys.argv[1]
    hz = load_delay_hazards(exe)
    if hz:
        raise SystemExit("load-delay hazards in the patches (fix before applying): " +
                         ", ".join("%08X %08X->%08X" % h for h in hz))
    sites = find_sites(exe)
    print("# %d lui sites, %d uses, %d with conflicts" % (
        len(sites), sum(len(s["uses"]) for s in sites), sum(1 for s in sites if s["conflicts"])))
    for s in sites:
        if s["conflicts"]:
            print("# CONFLICT", hex(s["lui"][0]), s["conflicts"])
    if len(sys.argv) > 3 and sys.argv[2] == "--apply":
        apply(exe, sys.argv[3])
        print("# wrote patched executable", sys.argv[3])
    elif len(sys.argv) > 2:
        open(sys.argv[2], "w", newline="\n").write(toml(exe, "model-table") + "\n")
        print("# wrote", sys.argv[2])


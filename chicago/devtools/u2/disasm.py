"""#77 (C268): disassemble one Driver 2 story mission (MISSIONS.BLK from work/u2_missions.blk = chicago/u2/fetch_blk.py):
header, targets (MS_TARGET words by type), script (mission.c MRCommand / MROperator / ProcessTarget names), strings.
Usage: python disasm.py N [N ...]  (prints to stdout; disc-derived text: never commit an output)"""
import struct, sys, os
BLK = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "work", "u2_missions.blk")
CMDS = {0x1000051: "PlayCutscene", 0x1000021: "CompleteAllActiveTargets", 0x1000010: "SetVariable", 0x1000011: "Jump",
        0x1000001: "BranchIf", 0x1000022: "MultiCarEvent", 0x1000030: "SetPlayerFelony", 0x1000050: "ShowPlayerMessage",
        0x1000070: "TriggerEvent", 0x1000080: "SetDoorsLocked", 0x1000054: "SetStealMessage", 0x1000055: "ShowOutOfTimeMessage",
        0x1001000: "StopThread", 0x1001002: "StartThread", 0x1001003: "StartThread2", 0x1000100: "SetCameraEvent",
        0x1000071: "AwardPlayerCheat", 0x1000090: "SetRaining", 0x1000040: "TimerCounterOn", 0x1000042: "BombTimer",
        0x1000041: "TimerCounterOff", 0x1001001: "SetMissionComplete", 0x1000081: "cmd81", 0x1000082: "cmd82"}
OPS = {0x3000003: "AND", 0x3000004: "OR", 0x3000005: "NEQ", 0x3000006: "EQ", 0x3000007: "GT", 0x3000008: "LT", 0x3000009: "ADD"}
VARS = {0x2000008: "timer", 0x2000100: "copSpeed", 0x2000101: "copPower", 0x2000102: "copMin", 0x2000103: "copMax"}
TT = {1: "point", 2: "car", 3: "event", 4: "p2start", 5: "multicar"}


def load(n):
    blk = open(BLK, "rb").read()
    hdr = struct.unpack_from("<I", blk, 4 * n)[0]
    off, ln = hdr & 0x7FFFF, hdr >> 19
    return blk[off:off + ln]


def main(n):
    d = load(n)
    h = struct.unpack_from("<33i", d, 0)
    size, nstr = h[1], h[10]
    so = size + 16 * 64
    stro = so + 4 * nstr
    S = lambda o: d[stro + o:d.index(b"\0", stro + o)].decode("latin1") if 0 <= o < len(d) - stro else "?%d" % o
    tw = h[9] & 0xFFFF; tf = (h[9] >> 16) & 0xFFFF
    print("M%d city %d time %d weather %d start (%d,%d) rot %d type %#x timer %d flags %#x cops %d..%d spd %d pow %d maxdmg %d pcar %d pcol %d"
          % (n, h[2], h[3], h[4], h[5], h[6], h[7], h[8], (tw ^ 0x8000) - 0x8000, tf, h[13], h[14], h[11], h[12], h[23], h[21], h[22]))
    for i in range(16):
        t = struct.unpack_from("<16i", d, size + 64 * i)
        if not t[0]:
            continue
        if t[0] == 1:
            ex = "r %d y %d h %d loseTail %s action %#x" % (t[5], t[6], t[7], S(t[8]) if t[8] != -1 else "-", t[9] & 0xFFFFFFFF)
        elif t[0] == 2:
            ex = "rot %d model %d pal %d type %d cflags %#x cut %d maxdist %d d13 %d d14 %d d15 %d" % t[5 - 0 + 0:5] if False else \
                 "rot %d model %d pal %d type %d cflags %#x cut %d maxdist %d d13 %d d14 %d d15 %d" % (t[5], t[7], t[8], t[9], t[10], t[11], t[12], t[13], t[14], t[15])
        else:
            ex = " ".join(str(x) for x in t[5:])
        print("  T%-2d %-8s flags %#x pos (%d,%d) %s" % (i, TT.get(t[0], t[0]), t[1], t[3], t[4], ex))
    sc = struct.unpack_from("<%dI" % nstr, d, so)
    for pc, v in enumerate(sc):
        hi = v & 0xFF000000
        if hi in (0, 0xFF000000):
            s = "push %d" % struct.unpack("<i", struct.pack("<I", v))[0]
        elif hi == 0x2000000:
            s = "push var %s" % VARS.get(v, hex(v))
        elif hi == 0x1000000:
            s = CMDS.get(v, "cmd %#x" % v)
        elif hi == 0x3000000:
            s = OPS.get(v, "op %#x" % v)
        elif v == 0x4000020:
            s = "ProcessTarget"
        else:
            s = "?? %#x" % v
        print("  %3d  %s" % (pc, s))
    o, k = 0, 0
    msgs = []
    while stro + o < len(d):
        e = d.find(b"\0", stro + o)
        if e < 0:
            break
        if e > stro + o:
            msgs.append("%d:%s" % (o, d[stro + o:e].decode("latin1")))
        o = e - stro + 1
    print("  strings:", " | ".join(msgs))


for a in sys.argv[1:]:
    main(int(a))

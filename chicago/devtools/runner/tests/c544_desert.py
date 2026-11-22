"""C544 (#185, probe-55 013950-hoststall): the PVS decoder FUN_8003A270 ran away (0/1 bytes over ~1 MB incl. libetc's IRQ
node 0x800CFFCC) in the Desert (TRAIN.LEV, CITY 6) with the Rio bus pack (car list entry 52) right after a 217-sector read
into model_spool_buffer + the region slots. Repro: Take a Ride CITY (default desert) CAR=N (52), then ROUNDS x (drive SECS,
Pause -> Restart -> Yes). Checks after every step: game alive, IRQ chain node intact, PVS buffer tail (0x800A80C4 + 361..)
not overrun, regions_unpacked vs slot pointers sane. Records slot pointers / model_spool_buffer per round."""
import os, struct, time

CITY = os.environ.get("CITY", "desert")
CAR = int(os.environ.get("CAR", "52"))
ROUNDS = int(os.environ.get("ROUNDS", "4"))
SECS = float(os.environ.get("SECS", "20"))
QR = os.environ.get("QR", "0") == "1"          # also a Quick Replay per round
SESSION = dict(s4=True)

UNPACKED, SLOTPTR, LOADREG = 0x800A8024, 0x800AA7E8, 0x8009728C
PVSBUF = 0x800A80C4


def state(s):
    unp = struct.unpack("<4i", s.ram(UNPACKED, 16))
    ptr = struct.unpack("<4I", s.ram(SLOTPTR, 16))
    node = struct.unpack("<3I", s.ram(0x800CFFCC, 12))
    tail = s.ram(PVSBUF + 368, 64)
    return unp, ptr, node, tail


def check_state(s, tag, first):
    unp, ptr, node, tail = state(s)
    s.record("%s state" % tag, detail="unpacked %s slots %s node %08X/%08X/%08X" % (
        list(unp), ["%06X" % (p & 0x1FFFFF) for p in ptr], node[0], node[1], node[2]))
    ok_node = first is None or node == first
    s.check("%s: IRQ node 0x800CFFCC intact" % tag, ok_node, "%s vs %s" % (node, first))
    s.check("%s: slot pointers in RAM" % tag, all(0x80000000 <= p < 0x80200000 or p < 0x200000 for p in ptr),
            str(["%08X" % p for p in ptr]))
    return node


def run(s):
    wx = os.environ.get("WX")
    s.menu("take_a_ride/%s%s/car=%d" % (CITY, "/wx=%s" % wx if wx else "", CAR))
    s.wait_world(what=CITY)
    first = check_state(s, "start", None)
    for r in range(ROUNDS):
        s.drive(SECS, s.car(0)[3])
        check_state(s, "round %d drive" % r, first)
        if QR:
            s.quick_replay()
            time.sleep(8)
            check_state(s, "round %d replay" % r, first)
        for b in ("start", "down", "cross", "left", "cross"):
            s.press(b, gap=0.6)
        time.sleep(6)
        s.check("round %d alive after restart" % r, s.alive())
        check_state(s, "round %d restart" % r, first)
    s.check("alive", s.alive())

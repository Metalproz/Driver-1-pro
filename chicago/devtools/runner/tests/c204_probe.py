"""C204 (Infrastructure #25): static facts check on a plain build (no C204 code): car 0 speed words at rest / rolling,
heading vs matrix, pad word with UP + TRIANGLE, Driver 1 ped slots, camera words. Prints, no verdict."""
import os, struct, time

CITY = os.environ.get("CITY", "miami")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
CAR0 = 0x8009B0A4


def car0(s, tag):
    r = s.ram(CAR0, 0x18C)
    m = struct.unpack_from("<9h", r, 4)
    pos = struct.unpack_from("<3i", r, 0x18)
    mp = struct.unpack_from("<3i", r, 0xC8)
    q = struct.unpack_from("<4i", r, 0x30)
    v = struct.unpack_from("<3i", r, 0x40)
    s.record("car0 " + tag, detail="pos %s map %s head %d m %s q %s vel %s +100 %d +104 %d +108 %d model %d flag3 %d pad188 %x" % (
        pos, mp, struct.unpack_from("<i", r, 0xF8)[0], m, q, v, struct.unpack_from("<i", r, 0x100)[0],
        struct.unpack_from("<i", r, 0x104)[0], struct.unpack_from("<i", r, 0x108)[0], r[2], r[3],
        struct.unpack_from("<I", r, 0x188)[0]))


def peds(s):
    raw = s.ram(0x800BFA7C, 20 * 0x58)
    act = []
    for i in range(20):
        p = raw[i * 0x58:(i + 1) * 0x58]
        fl = struct.unpack_from("<I", p, 0x3C)[0]
        if fl & 0x10:
            act.append("slot%d pos %s ang %s fl %x f48 %d mot %08x lt %08x pal %x pers %d sp %d" % (
                i, struct.unpack_from("<3i", p, 0), struct.unpack_from("<3h", p, 0x18), fl,
                struct.unpack_from("<h", p, 0x48)[0], struct.unpack_from("<I", p, 0x4C)[0],
                struct.unpack_from("<I", p, 0x38)[0], p[0x55], p[0x56], p[0x50]))
    s.record("peds", detail="enable %d free %d motions %s | %s" % (
        s.word(0x800970D0), s.word(0x800976C0), [hex(s.word(0x800C015C + 4 * k)) for k in range(4)], " || ".join(act[:4])))


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY)
    time.sleep(1)
    car0(s, "rest")
    s.record("cam", detail="mode %d dist %d max %d height %d 96874 %d 96884 %d 96888 %d" % (
        s.word(0x80096897) & 0xFF, s.word(0x80096A60), s.word(0x80096A64), s.word(0x8008A1E0) - (1 << 32) if s.word(0x8008A1E0) >> 31 else s.word(0x8008A1E0),
        s.word(0x80096874), s.word(0x80096884), s.word(0x80096888)))
    s.hold("up", "triangle"); time.sleep(0.5)
    s.record("pad up+tri", detail="raw 752C %x rec 705C %x" % (s.word(0x8009752C) & 0xFFFF, s.word(0x8009705C) & 0xFFFF))
    s.release()
    s.hold("cross"); time.sleep(1.5)
    car0(s, "rolling")
    s.hold("cross", "left"); time.sleep(0.6)
    car0(s, "turning")
    s.hold("square"); time.sleep(0.4)
    car0(s, "braking")
    s.release(); time.sleep(3)
    car0(s, "stopped")
    peds(s)
    s.hold("cross"); time.sleep(4); s.release(); time.sleep(2)
    peds(s)

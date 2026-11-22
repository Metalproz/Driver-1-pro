r"""C357 (Infrastructure #121): Driver 2's intro cutscene car streams as REDRIVER2 played them (recorded channel, CHI_C357_CARREC).
#99's u2_carsim replays the pad streams with Driver 2's physics and matches REDRIVER2 exactly in every intro but M23 (stream 0
drifts from frame ~130 by ~1 % and parks ~1300 off, stream 1 takes another street from frame ~560) and M16 (the ferry stream).
This writes, for the intros named on the command line, every car stream's per-frame state from REDRIVER2's trace (F lines:
car_data[].hd.where.t, direction, st.n.orientation, linearVelocity) as chicago/work/u2_cutcar_<m>_0.bin (disc-derived; package
switch CHI_U2_CUTPED=1 packs it with the pedestrians): 'U2CC', int32 version 1, mission, cut, nstreams; per stream: int32 stream
index, nframes, then nframes x 11 int32 (x, y, z, direction, q[4], vx, vy, vz) for sim step 0..nframes-1 (F line CameraCnt).
Streams are matched by their start position (the CUT file's STREAM_SOURCE, via u2_simtest's stream list).
Usage: python cutcars.py TRACE_DIR M [M ...]   (TRACE_DIR = r2cam.py's output with CARS=1: trace_m<M>.txt)"""
import os, re, struct, subprocess, sys, json, math

HERE = os.path.dirname(os.path.abspath(__file__))
CHI = os.path.normpath(os.path.join(HERE, "..", ".."))
WORK = os.path.join(CHI, "work")
EXE = os.path.join(CHI, "u2", "out", "u2_simtest.exe")
DISC = os.path.normpath(os.path.join(CHI, "..", "..", "disc", "SLUS_008.42.orig"))
CITY = {}


def city_of(m):
    sys.path.insert(0, HERE)
    import cutaudit
    h, _calls, _t = cutaudit.script_calls(m)
    return cutaudit.CITY.get(h[2], "chicago")


def stream_starts(m, city):
    out = []
    for k in range(8):
        o = subprocess.run([EXE, DISC, WORK, city, str(m), "0", str(k), "-trace", "100000"], capture_output=True, text=True,
                           creationflags=0x08000000).stdout
        mm = re.search(r"stream %d: model \d+ rot \d+ start \((-?\d+), -?\d+, (-?\d+)\)" % k, o)
        if mm:
            out.append((k, int(mm.group(1)), int(mm.group(2))))
    return out


def main():
    src, ms = sys.argv[1], [int(a) for a in sys.argv[2:]]
    for m in ms:
        p = os.path.join(src, "trace_m%d.txt" % m)
        if not os.path.exists(p):
            print("M%d: no trace" % m); continue
        cars = {}
        for l in open(p):
            q = l.split()
            if not q or q[0] != "F" or q[5] != "7":                 # controlType 7 = CONTROL_TYPE_CUTSCENE
                continue
            cc, c = int(q[1]), int(q[3])
            cars.setdefault(c, {})[cc] = tuple(int(x) for x in (q[11], q[12], q[13], q[15], q[21], q[22], q[23], q[24], q[26], q[27], q[28]))
        city = city_of(m)
        recs = []
        for k, sx, sz in stream_starts(m, city):
            best = None
            for c, fr in cars.items():
                f0 = min(fr)
                d = math.hypot(fr[f0][0] - sx, fr[f0][2] - sz)
                if best is None or d < best[0]:
                    best = (d, c)
            if not best or best[0] > 64:
                print("M%d stream %d: no REDRIVER2 car at its start (%s)" % (m, k, best)); continue
            fr = cars[best[1]]
            n = max(fr) + 1
            rows = []
            last = fr[min(fr)]
            for f in range(n):
                last = fr.get(f, last)
                rows.append(last)
            recs.append((k, rows))
            print("M%d stream %d = REDRIVER2 car %d: %d frames" % (m, k, best[1], n))
        out = bytearray(b"U2CC" + struct.pack("<4i", 1, m, 0, len(recs)))
        for k, rows in recs:
            out += struct.pack("<2i", k, len(rows))
            for r in rows:
                out += struct.pack("<11i", *[(v & 4095) if i == 3 else v for i, v in enumerate(r)])
        dst = os.path.join(WORK, "u2_cutcar_%d_0.bin" % m)
        open(dst, "wb").write(out)
        print("-> %s (%d B)" % (dst, len(out)))


if __name__ == "__main__":
    main()

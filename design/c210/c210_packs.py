import struct, glob, os, sys
D = r"D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago/work/polish_carpacks_8"
def chunks(b):
    assert b[:4] == b"CPK1"
    n = struct.unpack_from("<I", b, 8)[0]; p = 12; out = {}
    for _ in range(n):
        tag = b[p:p+4].decode(errors="replace").strip("\0 "); sz = struct.unpack_from("<I", b, p+4)[0]
        out[tag] = b[p+8:p+8+sz]; p += 8 + sz; p = (p + 3) & ~3
    return out
def ext(blob):
    m = blob[4:]
    nv = struct.unpack_from("<h", m, 12)[0]; vo = struct.unpack_from("<i", m, 16)[0]
    vs = [struct.unpack_from("<3h", m, vo + 8*i) for i in range(nv)]
    return [(min(v[k] for v in vs), max(v[k] for v in vs)) for k in range(3)], struct.unpack_from("<h", m, 8)[0]
print("%-20s %-28s %5s %5s %5s %4s %4s | %4s %4s %4s %4s" % ("pack","name","L","W","H","whl","bs","bx","bz","cz","by"))
rows = []
for f in sorted(glob.glob(D + "/*.cpk")):
    c = chunks(open(f, "rb").read())
    info = c["INFO"]; name = info[-48:].split(b"\0")[0].decode(errors="replace")
    (xr, yr, zr), bs = ext(c["MCLN"])
    L, W, H = zr[1]-zr[0], xr[1]-xr[0], yr[1]-yr[0]
    whl = struct.unpack_from("<h", c["WHEL"], 0)[0] if "WHEL" in c else -1
    cb = struct.unpack_from("<%dh" % (len(c["CBOX"])//2), c["CBOX"]) if "CBOX" in c else ()
    tag = os.path.basename(f)[:-4]
    print("%-20s %-28s %5d %5d %5d %4d %4d | %s  y%d..%d" % (tag, name[:28], L, W, H, whl, bs, " ".join("%4d" % v for v in cb), yr[0], yr[1]))

# ---- summary (regular cars) ----
REAL = {  # approx real length (m) for named models (names from design/previews/car_names.json)
 "d1_miami_m01": 5.47, "d1_miami_m02": 5.28, "d1_miami_m05": 5.14, "d1_miami_m06": 5.08, "d1_miami_m08": 4.72,
 "d1_la_m06": 4.96, "d1_frisco_m01": 5.46, "d1_frisco_m07": 5.10, "d1_ny_m09": 5.62, "d1_newtown_m05": 4.95,
 "d2_chicago_m01": 5.17, "d2_chicago_m02": 5.69, "d2_chicago_m03": 5.11, "d2_chicago_m12": 5.13,
 "d2_havana_m01": 5.40, "d2_havana_m02": 4.97, "d2_havana_m03": 5.02, "d2_havana_m12": 3.05, "d2_havana_m11": 4.50,
 "d2_rio_m01": 5.21, "d2_rio_m02": 4.39, "d2_rio_m03": 4.50, "d2_vegas_m01": 4.86, "d2_vegas_m02": 5.10,
 "d2_vegas_m03": 5.59, "d2_vegas_m12": 5.15, "d2_vegas_m04": 4.85}
import statistics as st
data = {}
for f in sorted(glob.glob(D + "/*.cpk")):
    c = chunks(open(f, "rb").read()); (xr, yr, zr), bs = ext(c["MCLN"])
    cb = struct.unpack_from("<4h", c["CBOX"])
    data[os.path.basename(f)[:-4]] = (zr[1]-zr[0], xr[1]-xr[0], yr[1]-yr[0], struct.unpack_from("<h", c["WHEL"])[0], cb[0], cb[1])
def regular(k):
    if k.startswith("d1"): return True
    m = int(k[-2:]); return (m <= 4 or m == 12) and k not in ("d2_chicago_m04", "d2_havana_m12", "d2_rio_m12")
print()
groups = {"D1 all": [k for k in data if k.startswith("d1")]}
for city in ("chicago", "havana", "rio", "vegas"):
    groups["D2 " + city] = [k for k in data if k.startswith("d2_" + city) and regular(k)]
groups["D2 all"] = [k for k in data if k.startswith("d2") and regular(k)]
print("%-12s %3s %6s %6s %6s %5s %6s %6s" % ("group", "n", "L", "W", "H", "whl", "boxX2", "boxZ2"))
for g, ks in groups.items():
    col = lambda i: st.mean(data[k][i] for k in ks)
    print("%-12s %3d %6.0f %6.0f %6.0f %5.1f %6.0f %6.0f" % (g, len(ks), col(0), col(1), col(2), col(3), 2*col(4), 2*col(5)))
d1 = groups["D1 all"]; d2 = groups["D2 all"]
for i, n in enumerate(("L", "W", "H", "whl", "boxX", "boxZ")):
    a = st.mean(data[k][i] for k in d1); b = st.mean(data[k][i] for k in d2)
    print("ratio D1/D2(x1.32) %-4s %.3f" % (n, a / b))
u1 = [data[k][0] / REAL[k] for k in REAL if k.startswith("d1")]
u2 = [data[k][0] / REAL[k] for k in REAL if k.startswith("d2")]
print("units per real metre (D1 units): D1 %.0f (sd %.0f, n %d); D2 x1.32 %.0f (sd %.0f, n %d) = D2 %.0f; ratio %.3f"
      % (st.mean(u1), st.stdev(u1), len(u1), st.mean(u2), st.stdev(u2), len(u2), st.mean(u2) / 1.32, st.mean(u1) / st.mean(u2)))
print("median-based ratio %.3f" % (st.median(u1) / st.median(u2)))

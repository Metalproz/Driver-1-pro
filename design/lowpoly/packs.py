import struct, sys, glob, os, json
sys.path.insert(0, "lowpoly")
from inventory import *
# C227 (Infrastructure #57): CHI_LOWPOLY_PACKS = another pack dir (setup_chicago runs make_lowpoly.py --slim --inplace on its packs)
PACKS = Path(os.environ.get("CHI_LOWPOLY_PACKS") or (Path(__file__).parents[2] / "chicago" / "work" / "polish_carpacks_8"))
def read_cpk(path):
    b = open(path, "rb").read()
    assert b[:4] == b"CPK1"
    n = struct.unpack_from("<2I", b, 4)[1]; p = 12; out = {}
    for _ in range(n):
        tag = b[p:p+4].decode(); sz = struct.unpack_from("<I", b, p+4)[0]
        out[tag] = b[p+8:p+8+sz]; p += 8 + sz + (-sz % 4)
    return out
def model_of(chunk):
    sz = struct.unpack_from("<i", chunk, 0)[0]
    return chunk[4:4+sz]
if __name__ == "__main__":
    idx = json.loads(open(Path(__file__).parents[1] / "previews" / "car_names.json").read()) if False else None
    seen = {}
    for f in sorted(glob.glob(str(PACKS / "*.cpk"))):
        c = read_cpk(f)
        nm = os.path.basename(f)[:-4]
        info = c["INFO"]; name = info[20:68].split(b"\0")[0].decode()
        hv, hp = cm.decode(model_of(c["MCLN"]))
        low = ""
        if "MLOW" in c and len(c["MLOW"]) > 8:
            lv, lp = cm.decode(model_of(c["MLOW"])); low = "v%d p%d" % (len(lv), len(lp))
        dg = cm.digest(model_of(c["MCLN"]))
        print("%-22s %-28s clean v%3d p%3d  low %-10s %s" % (nm, name, len(hv), len(hp), low or "NONE", ("dup of " + seen[dg]) if dg in seen else ""))
        seen.setdefault(dg, nm)

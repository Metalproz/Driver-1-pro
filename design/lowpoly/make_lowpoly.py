"""Design C227: write the low-poly models for every pack without an MLOW chunk.

    python design/lowpoly/make_lowpoly.py            -> chicago/work/design_src/lowpoly/{mlow,packs}/ + design/lowpoly/LOWPOLY_OUT.json
Per car NAME (e.g. d1_miami_m05):
    mlow/NAME.mlow.bin   the MLOW chunk payload = int32 size + MODEL blob (lump-28 layout, pack page bytes 0xFA / 0xFB = the clean
                         model's own pages, ids = the clean model's own CLUT indices; nothing new for PGA / PGB)
    packs/NAME.cpk       the pack from polish_carpacks_8 with that MLOW chunk inserted after MDMG (all other chunks byte-identical)
Disc-derived data: stays under chicago/work (git-ignored)."""
import sys, os, struct, json, glob
sys.path.insert(0, os.path.dirname(__file__))
import numpy as np
from lowgen import *
from packtex import PackTex

OUT = Path(__file__).parents[2] / "chicago" / "work" / "design_src" / "lowpoly"

def cpk_chunks(path):
    b = open(path, "rb").read()
    ver, n = struct.unpack_from("<2I", b, 4); p = 12; ch = []
    for _ in range(n):
        tag = b[p:p + 4]; sz = struct.unpack_from("<I", b, p + 4)[0]
        ch.append((tag, b[p + 8:p + 8 + sz])); p += 8 + sz + (-sz % 4)
    return ver, ch

def cpk_write(path, ver, ch):
    out = [b"CPK1", struct.pack("<2I", ver, len(ch))]
    for tag, data in ch:
        out += [tag, struct.pack("<I", len(data)), data, b"\0" * (-len(data) % 4)]
    open(path, "wb").write(b"".join(out))

def missing():
    for f in sorted(glob.glob(str(PACKS / "*.cpk"))):
        c = read_cpk(f)
        if "MLOW" not in c or len(c["MLOW"]) <= 8: yield os.path.basename(f)[:-4]

def checks(nm, blob, c):
    V, P = cm.decode(blob); m = Model.parse(-1, blob)
    assert m.num_vertices == len(V) <= 128 and m.num_polys == len(P) <= 260
    assert len(blob) < 32768
    for p in P:
        assert all(0 <= i < len(V) for i in p["v"])
        if p["uv"]:
            assert p["page"] in (0xFA, 0xFB), p["page"]
            assert (p["page"], p["id"]) in PackTex(c).cl, (p["page"], p["id"])
    hi = cm.decode(model_of(c["MCLN"]))[0]
    return True

if __name__ == "__main__":
    import sys as _s
    SLIM = "--slim" in _s.argv
    INPLACE = "--inplace" in _s.argv   # C227 (Infrastructure #57): add the MLOW chunk to the packs in PACKS itself (setup_chicago)
    if SLIM: OUT = OUT / "slim"
    if not INPLACE: (OUT / "mlow").mkdir(parents=True, exist_ok=True); (OUT / "packs").mkdir(exist_ok=True)
    index = {}
    for nm in missing():
        c = read_cpk(PACKS / (nm + ".cpk"))
        vt, polys, nb = build(nm, slim=SLIM)
        blob = write_blob(vt, polys)
        checks(nm, blob, c)
        data = struct.pack("<i", len(blob)) + blob
        if not INPLACE: open(OUT / "mlow" / (nm + ".mlow.bin"), "wb").write(data)
        ver, ch = cpk_chunks(PACKS / (nm + ".cpk"))
        tags = [t for t, _ in ch]
        ch = [x for x in ch if x[0] != b"MLOW"]
        k = [t for t, _ in ch].index(b"MDMG") + 1
        ch.insert(k, (b"MLOW", data))
        cpk_write((PACKS if INPLACE else OUT / "packs") / (nm + ".cpk"), ver, ch)
        V, P = cm.decode(blob)
        index[nm] = dict(verts=len(V), polys=len(P), textured=sum(1 for p in P if p["uv"]), quads=sum(1 for p in P if len(p["v"]) == 4),
                         flat=sum(1 for p in P if not p["uv"]), bytes=len(blob), high_polys=len(cm.decode(model_of(c["MCLN"]))[1]),
                         high_verts=len(cm.decode(model_of(c["MCLN"]))[0]), name=c["INFO"][20:68].split(b"\0")[0].decode(),
                         left_as_high_polys=[list(map(int, (a, b_))) + [n] for (a, b_), _w, n in [((k_[0], k_[1]), w_, n_) for k_, w_, n_ in build.skipped]])
        print(nm, index[nm]["verts"], index[nm]["polys"], index[nm]["name"])
    if not INPLACE: json.dump(index, open(Path(__file__).parent / ("LOWPOLY_OUT_slim.json" if SLIM else "LOWPOLY_OUT.json"), "w"), indent=1)
    print("wrote", len(index), "models to", OUT)

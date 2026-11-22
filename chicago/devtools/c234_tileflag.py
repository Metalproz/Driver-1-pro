"""c234_tileflag.py - apply convert.py's CHI_C234_TILEFLAG=1 rule to an already converted level (C234, Infrastructure #59).

    python c234_tileflag.py IN.lev OUT.lev [--d2-models N]

Clears shape flag 0x0002 on every ground-tile model (flags & 0x2400, not a sprite 0x4000) in the in-memory MODELS lump
and in every area's model block (all copies), leaving every other byte as it is. The base city's engine models, the generated FARWATER / SHOREWALL models and the sky slots 0..3 are not touched (as
in convert.py's build_models; quay copies QRAIL / QGHOST are, since the converter copies already-cleared models). Meant for the probe line's levels, whose
converter run is known; check once against a real conversion with CHI_C234_TILEFLAG=1 (byte-identical).
"""
from __future__ import annotations

import argparse, struct, sys
from pathlib import Path

CHI = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(CHI))
from levfile import Lev                       # noqa: E402
from mapinfo import MODELS, SPOOLINFO, SpoolInfo, MODELNAMES   # noqa: E402

BLOCK = 2048


def fix(d: bytearray, at: int) -> int:
    fl = struct.unpack_from("<H", d, at)[0]
    if fl & 0x2400 and not fl & 0x4000 and fl & 0x0002:
        struct.pack_into("<H", d, at, fl & ~0x0002)
        return 1
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("inp"); ap.add_argument("out")
    ap.add_argument("--d2-models", type=int, default=0)
    a = ap.parse_args()
    raw = open(a.inp, "rb").read()
    lev = Lev.parse(raw)
    if lev.build() != raw:
        sys.exit("round trip failed: not patching")
    names = lev.loadtime.get(MODELNAMES).data.split(b"\0") if lev.loadtime.find(MODELNAMES) else \
        lev.inmem.get(MODELNAMES).data.split(b"\0")
    # convert.py clears the flag in its Driver 2 model set BEFORE it copies quay rails / ghosts (QRAIL* / QGHOST*, appended
    # after the engine models), so only the base city's engine models, the generated water / wall models and the sky
    # slots 0..3 keep theirs
    from texrepack import ENGINE_MODEL_NAMES
    keep = {n.encode() for n in ENGINE_MODEL_NAMES} | {b"FARWATER", b"SHOREWALL"}
    skip = {i for i, n in enumerate(names) if n in keep or n.startswith(b"_") or i < 4}
    if a.d2_models:
        skip |= set(range(a.d2_models, len(names)))
    ml = lev.inmem.get(MODELS)
    d = bytearray(ml.data)
    cnt = struct.unpack_from("<i", d, 0)[0]
    p, n_mem = 4, 0
    for i in range(cnt):
        size = struct.unpack_from("<i", d, p)[0]; p += 4
        if size > 0:
            if i not in skip:
                n_mem += fix(d, p)
            p += size
    ml.data = bytes(d)
    sp = SpoolInfo.parse(lev.inmem.get(SPOOLINFO).data)
    s = bytearray(lev.spooled)
    n_area, seen = 0, set()
    for area in sp.areas:
        mo, ms = area[1], area[4]
        if not ms or (mo, ms) in seen or (mo + ms) * BLOCK > len(s):
            continue
        seen.add((mo, ms))
        base = mo * BLOCK
        tail = base + (ms - 1) * BLOCK
        k = struct.unpack_from("<H", s, tail)[0]
        if k > 1500 or 2 + 2 * k > BLOCK:
            continue
        ids = struct.unpack_from("<%dH" % k, s, tail + 2)
        q = base
        for mid in ids:
            size = struct.unpack_from("<i", s, q)[0]; q += 4
            if size > 0:
                if mid not in skip:
                    n_area += fix(s, q)
                q += size
    lev.spooled = bytes(s)
    out = lev.build()
    assert len(out) == len(raw)
    open(a.out, "wb").write(out)
    diff = sum(1 for x, y in zip(raw, out) if x != y)
    print("%s -> %s: tile flag 0x02 cleared in %d in-memory + %d area copies (%d models skipped), %d bytes changed"
          % (a.inp, a.out, n_mem, n_area, len(skip), diff))


if __name__ == "__main__":
    main()

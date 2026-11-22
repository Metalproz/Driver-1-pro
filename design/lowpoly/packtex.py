"""Design C227: textures of a CPK1 pack (PGA/PGB) as a render_cars.Tex-compatible object (pages 0xFA / 0xFB, tid = CLUT index)."""
import sys, os
sys.path.insert(0, os.path.dirname(__file__))
import numpy as np
from packs import *
from texpages import decode_compressed
import render_cars as rc

class PackTex:
    def __init__(self, cpk):
        self.idx, self.cl, self._c = {}, {}, {}
        for tag, pg in (("PGA ", 0xFA), ("PGB ", 0xFB)):
            if tag not in cpk: continue
            page, _ = decode_compressed(cpk[tag])
            a = np.frombuffer(bytes(page.texels), np.uint8).reshape(256, 128)
            full = np.zeros((256, 256), np.uint8)
            full[:, 0::2] = a & 15; full[:, 1::2] = a >> 4
            self.idx[pg] = full
            for k, c in enumerate(page.cluts): self.cl[(pg, k)] = bytes(c)
    def palette(self, page, tid):
        k = (page, tid)
        if k not in self._c:
            c = self.cl.get(k); self._c[k] = rc.pal_rgba(c) if c else None
        return self._c[k]

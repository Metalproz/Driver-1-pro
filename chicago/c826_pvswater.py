"""C826 (Infrastructure #352, 09.12.): water cells stay in the PVS window (CHI_C826_PVSWATER=1, default OFF).

Driver 2's own PVS (CHI_POLISH_PVS=d2, polish_pvs.py) hides Driver 1 cells where Driver 2 drew nothing: Driver 2 showed its
mirrored sky dome there. Our display water in those cells (C410 void water, C826 fill tiles, far water planes) was then skipped
by Driver 1's cell loop PVS test (FUN_8002C8FC, byte test at 0x8002CCF0): Chicago lake / harbour water vanished 7-13k from the
camera (#352 trace: nop 0x8002CCF0 -> lower-half magenta 135 / 110 per mille -> 0). This re-opens every window entry whose cell
holds a water tile or a far water plane, inside the cell's own radius disc (pvs.py budget unchanged; C410_PVSFREE already keeps
the added water out of the budget). Driver 2 equivalent: none needed there (REDRIVER2 sky.c draws the dome's lower rows where
no tile is). Level data only = PS1-native.
"""
from __future__ import annotations

import os

import numpy as np


def enabled() -> bool:
    return os.environ.get("CHI_C826_PVSWATER", "0") == "1"


def reopen(masks: dict, world: dict, water_models: set, pvs) -> int:
    """Set the window bits of water cells (inside the radius disc) in masks {(cx, cz): bit list}; returns entries added."""
    ol = world["obj_list"]
    across, down = world["across"], world["down"]
    W1 = pvs.WINDOW
    R = W1 // 2
    G = np.zeros((down + 2 * R, across + 2 * R), bool)
    n_wet = 0
    for c, ks in world["cell_lists"].items():
        cx, cz = c
        if 0 <= cx < across and 0 <= cz < down and any(ol[k].model in water_models for k in ks):
            G[cz + R, cx + R] = True
            n_wet += 1
    discs = {r: np.array(pvs.mask(r), bool).reshape(W1, W1) for r in range(pvs.MIN_RADIUS, pvs.MAX_RADIUS + 1)}
    full = np.ones((W1, W1), bool)
    added = 0
    for (cx, cz), bits in masks.items():
        b = np.array(bits, bool).reshape(W1, W1)
        nb = b | (G[cz: cz + W1, cx: cx + W1] & discs.get(int(world["radii"][cz, cx]), full))
        n = int(nb.sum() - b.sum())
        if n:
            added += n
            masks[(cx, cz)] = nb.flatten().astype(np.uint8).tolist()
    print("C826_PVSWATER: %d water cells, %d window entries re-opened" % (n_wet, added))
    return added

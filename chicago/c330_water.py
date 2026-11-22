"""C330 (Infrastructure #107, C322 audit): Driver 2's water colour per city on Driver 1's SEA texture.

Our port draws every Driver 2 city's water with Driver 1 Miami's 'SEA' (texrepack.water_from_miami; Driver 1's water engine
needs that name for its waves). Real Driver 2 (REDRIVER2 tile.c DrawTILES / sky.c, user's discs; analyst3 11.11.):
  Chicago, Havana: no water polygons at all - the sky dome's bottom rows show through (D2 SKYn.RAW rows 166-167, PlotSkyPoly
                   x128/128) = neutral grey (Chicago day (95,97,98), night (30,30,28); Havana day (130,130,123), night (10,11,9));
  Rio:             its own SEA on tiles 783 / 51 / 777 (161,177,194), night tiles x42/128 (fst_div_3 of NightAmbient 128);
  Las Vegas:       tile 539 (flag 0x80) uses GRAVEL01 (unverified: off unless CHI_C330_VEGAS=1).
  Rio is off unless CHI_C330_RIO=1 (A/B: the SEA-based target is far too bright on screen; Rio keeps Miami's SEA + C254's D2 tiles).
Measured on screen: Chicago day lake D2 (101,104,105) vs ours (94,131,153).

CHI_C330_WATER=1 (default OFF): Miami SEA's 16-entry palette is mapped per channel new = T + g (old - M) (M = the texture's
pixel-weighted mean, T = the city's target, one gain g for all channels: every entry keeps its brightness order, so Driver 1's
wave / palette animation is unchanged), 5-bit, STP bit kept, never 0x0000. K = Driver 2 source -> our palette (Driver 1 draws
SEA at ~0.85 of its palette, D2 shows its sky row at 1.07). Night replaces the x0.17 darkening; Chicago's night stays as is
(the approved Q73 night look) unless CHI_C330_CHINIGHT=1. PS1-native (a palette in the level)."""
from __future__ import annotations

import os
import struct

K = (1.219, 1.273, 1.281)
D2_SRC = {   # (day, night) colour Driver 2 draws on open water, 8-bit, before K
    "CHICAGO": ((95, 97, 98), (30, 30, 28)),
    "HAVANA": ((130, 130, 123), (10, 11, 9)),
    "VEGAS": ((174.8, 166.0, 155.2), (57.4, 54.5, 51.0)),
    "RIO": ((160.8, 177.2, 193.7), (43.1, 46.9, 51.1)),
}
GAIN = {"day": 0.6, "night": 0.35}


def enabled(city: str, night: bool) -> bool:
    if os.environ.get("CHI_C330_WATER", "0") != "1" or city not in D2_SRC:
        return False
    if city == "VEGAS" and os.environ.get("CHI_C330_VEGAS") != "1":
        return False
    if city == "RIO" and os.environ.get("CHI_C330_RIO") != "1":
        return False                                     # #107 A/B: Rio's target came out far too bright on screen (lagoon
                                                         # (195,222,243) vs D2 (52,70,80)); Rio's open sea is D2's own SEA tiles (C254)
    if city == "CHICAGO" and night and os.environ.get("CHI_C330_CHINIGHT") != "1":
        return False
    if city == "CHICAGO" and os.environ.get("CHI_C499") == "1":
        return False                                     # C499 (#170, user 18.11.): Chicago keeps Driver 1 Miami's blue SEA
    if city == "HAVANA" and os.environ.get("CHI_C554") == "1":
        return False                                     # C554 (#188, user 20.11.): Havana's water the same blue as Chicago's
    return True


def target(city: str, night: bool):
    src = D2_SRC[city][1 if night else 0]
    g = GAIN["night" if night else "day"]
    if city == "HAVANA" and night:
        g = 0.2                                          # very dark: 5-bit rounding would swap entries at 0.35
    return tuple(min(255.0, s * k) for s, k in zip(src, K)), g


def _hist(rows):
    h = [0] * 16
    for r in rows:
        for v in r:
            h[v & 15] += 1
    return h


def _decode(clut):
    return list(struct.unpack("<16H", clut[:32].ljust(32, bytes(1))))


def _mean(c16, h):
    n = sum(h[i] for i in range(16) if c16[i]) or 1
    return [sum(h[i] * ((c16[i] >> (5 * ch)) & 31) * 255 / 31 for i in range(16) if c16[i]) / n for ch in range(3)]


def tint_clut(rows, clut: bytes, tgt, gain: float) -> bytes:
    """rows = the 4-bit texture rows (pixel indices), clut = 16 x 15-bit entries (+ any tail kept)."""
    h = _hist(rows)
    c16 = _decode(clut)
    m = _mean(c16, h)
    bias = [0.0, 0.0, 0.0]
    out = list(c16)
    for _ in range(4):                                   # correct the 5-bit rounding drift of the weighted mean
        out = list(c16)
        for i, c in enumerate(c16):
            if c == 0:
                continue
            ch = []
            for k in range(3):
                v8 = ((c >> (5 * k)) & 31) * 255 / 31
                x = tgt[k] + bias[k] + gain * (v8 - m[k])
                ch.append(max(0, min(31, int(x * 31 / 255 + 0.5))))
            n = (c & 0x8000) | ch[0] | ch[1] << 5 | ch[2] << 10
            out[i] = n if n & 0x7FFF else (n | 0x0421)
        got = _mean(out, h)
        err = [t - g for t, g in zip(tgt, got)]
        if max(abs(e) for e in err) < 2:
            break
        bias = [b + e for b, e in zip(bias, err)]
    return struct.pack("<16H", *out) + bytes(clut[32:])

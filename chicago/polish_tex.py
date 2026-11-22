"""polish_tex.py - texture downscaling quality for the repack (Polish, C7/C31).

Switch CHI_POLISH_TEX (comma list, default "filter" since b11; empty = texrepack unchanged):
  filter  halve with a box filter: each pair of texels becomes the palette colour
          nearest to their average (instead of dropping every second texel), so thin
          details (window frames, sills, lane lines) blend instead of vanishing and
          shimmer less at a distance
  cost    pick the texture to halve by visual loss: among the candidates of the same
          class (seen only from afar first, as before) the one whose halving changes
          the fewest colours goes first (largest first within a loss band), instead of
          simply the largest

texrepack calls `halve(item)` and `pick(cands, fail_areas)` only when the switch is set.
"""
from __future__ import annotations

import os

OPTS = set(filter(None, os.environ.get("CHI_POLISH_TEX", "filter").split(",")))
FILTER = "filter" in OPTS
COST = "cost" in OPTS
# C301 (#97, CHI_C301_LITHALVE=1, default off): night conversions only (texrepack.collect sets LIT_NIGHT): a pair of a lit
# texel (any channel >= LIT_T of 255) and a dark one (all < LIT_DARK) keeps the lit texel instead of the averaged colour. Driver 2 draws its NLEVELS
# night textures at full size (lamp dots, windows, neon); our VRAM halving averaged single lit texels into the dark base
# (Fremont canopy FREFLO3C 64 x 64 -> 16 x 32: 225 dot texels -> 0, blue-grey blur; 73 Vegas lit night textures halved).
LITHALVE = os.environ.get("CHI_C301_LITHALVE", "") == "1"
LIT_NIGHT = False
LIT_T = 160
LIT_DARK = 80            # only 'light dot on dark' pairs (lit + lit, e.g. a neon sign's letters + bulbs, still average)
LOSS_BAND = 6.0          # RGB (0..255 per channel) mean error band for the "cost" order


def _palette(clut: bytes):
    """16 entries of (r, g, b, opaque) in 0..255; colour word 0 = transparent on the PSX."""
    out = []
    for k in range(16):
        w = clut[2 * k] | clut[2 * k + 1] << 8 if 2 * k + 1 < len(clut) else 0
        out.append(((w & 31) * 255 // 31, (w >> 5 & 31) * 255 // 31, (w >> 10 & 31) * 255 // 31, w != 0))
    return out


def _merge_pair(a, b, pal, cache):
    """Palette index for the average of texels a, b (box filter, requantised)."""
    if a == b:
        return a
    key = (a, b) if a < b else (b, a)
    r = cache.get(key)
    if r is not None:
        return r
    pa, pb = pal[a], pal[b]
    if not (pa[3] and pb[3]):            # transparency involved: keep the old pick (first texel)
        r = a
    elif LIT_NIGHT and max(max(pa[:3]), max(pb[:3])) >= LIT_T and min(max(pa[:3]), max(pb[:3])) < LIT_DARK:
        r = a if sum(pa[:3]) >= sum(pb[:3]) else b   # C301: a lit night texel on a dark one survives the halving
    else:
        avg = [(pa[c] + pb[c]) / 2 for c in range(3)]
        r = min((k for k in range(16) if pal[k][3]),
                key=lambda k: sum((pal[k][c] - avg[c]) ** 2 for c in range(3)))
    cache[key] = r
    return r


def halved_rows(rows, w, h, clut, filtered=True):
    """The rows after halving the longer side (same rule as texrepack.Item.halve)."""
    if not filtered:
        if w >= h and w > 1:
            return [row[::2] for row in rows]
        return rows[::2] if h > 1 else rows
    pal, cache = _palette(clut), {}
    if w >= h and w > 1:
        out = []
        for row in rows:
            out.append(bytes(_merge_pair(row[i], row[i + 1] if i + 1 < len(row) else row[i], pal, cache)
                             for i in range(0, len(row), 2)))
        return out
    if h > 1:
        out = []
        for j in range(0, len(rows), 2):
            r0 = rows[j]
            r1 = rows[j + 1] if j + 1 < len(rows) else r0
            out.append(bytes(_merge_pair(r0[i], r1[i], pal, cache) for i in range(len(r0))))
        return out
    return rows


def halve(it):
    """Replacement for texrepack.Item.halve (switch 'filter')."""
    it.rows = halved_rows(it.rows, it.w, it.h, it.clut, True)
    it.h = len(it.rows)
    it.w = len(it.rows[0])
    it.shrink += 1


def loss(it):
    """Mean RGB error per texel if `it` were halved now (upsampled back, opaque texels)."""
    key = (it.shrink, it.w, it.h)
    c = getattr(it, "_polish_loss", None)
    if c and c[0] == key:
        return c[1]
    pal = _palette(it.clut)
    new = halved_rows(it.rows, it.w, it.h, it.clut, FILTER)
    horiz = it.w >= it.h and it.w > 1
    err = n = 0
    for j, row in enumerate(it.rows):
        nrow = new[j] if horiz else new[min(j // 2, len(new) - 1)]
        for i, t in enumerate(row):
            p = pal[t]
            if not p[3]:
                continue
            q = pal[nrow[min(i // 2, len(nrow) - 1)] if horiz else nrow[i]]
            err += abs(p[0] - q[0]) + abs(p[1] - q[1]) + abs(p[2] - q[2])
            n += 1
    v = err / (3 * n) if n else 0.0
    it._polish_loss = (key, v)
    return v


def pick(cands, fail_areas):
    """Replacement for the halving choice in texrepack.repack (switch 'cost')."""
    return max(cands, key=lambda it: (not (it.near & fail_areas) and max(it.w, it.h) >= 32,
                                      -int(loss(it) // LOSS_BAND), it.w * it.h))


# --- street-level detail first (Design review 14.10., CHI_POLISH_TEX_HEIGHT=1) ----------------------
# When the budget forces halving, textures used high up (roofs, upper storeys) go before street-level
# ones (shopfronts, window grids at eye height). Height = mean model-space height (-y) of the polygons
# using the texture over all Chicago models; HIGH_FROM units and above count as high.
import os as _os
HEIGHT = _os.environ.get("CHI_POLISH_TEX_HEIGHT", "1") == "1"      # C7 adopted 16.10. (user, probe "look 2"); 0 = off
HIGH_FROM = int(_os.environ.get("CHI_POLISH_TEX_HIGH", "1536"))   # C7 default 16.10. (was 1200)
# C7 round 2 (user 16.10.: blur only from 2-3 storeys up): D2 storeys are 512 units (mode of the vertex-level spacing
# of Chicago's 448 tall models: 510-519). CHI_POLISH_TEX_HIGH_MODE=min rates a texture by its lowest vertex over all
# its polygons instead of the mean height (a facade grid tiled from the ground up counted as high and was softened
# at street level too); with CHI_POLISH_TEX_HIGH=1536 only textures wholly above the 3rd storey go first.
HIGH_MODE = _os.environ.get("CHI_POLISH_TEX_HIGH_MODE", "mean")
HIGH_SHARE = float(_os.environ.get("CHI_POLISH_TEX_HIGH_SHARE", "0.75"))
# C256 (#66, user 08.11.: ground-level walls still blurry): CHI_C256_TEXLOW=1 rates a texture by the SHARE OF ITS POLYGON
# AREA above HIGH_FROM (3 storeys; per polygon the y range is clipped linearly, weighted by its 3D area) and halves the
# textures with the largest share first (then far-only, then the largest). A facade grid tiled from the ground to the roof
# (mean height above 3 storeys) then ranks by how much of it is up high, and ground-floor-only textures go last. Same VRAM
# budget (only the choice changes): street-level texels lost (below 1 storey) Chicago -22 %, Havana -27 %, Las Vegas -6 %,
# Rio -14 % in #66's simulation (#71 measured Chicago: street-level -5.6 %, all texels +2.8 %; Havana all +6.9 %). Default ON (#71).
C256_TEXLOW = _os.environ.get("CHI_C256_TEXLOW", "1") == "1"   # default ON since #71 (user Q102 / Q103); =0 off


def texture_heights(models: dict) -> dict:
    """{(page, tex): mean height above the model origin (-y) of the vertices of polygons using it}."""
    import struct as _st
    from models import POLY_SIZES as _PS
    acc = {}
    for i, m in models.items():
        src = models.get(m.instance_number, m) if m.instance_number >= 0 and m.instance_number != i else m
        vb, nv = src.vertices, src.num_vertices
        if m.poly_block >= len(m.data) or vb <= 0 or vb + 8 * nv > len(src.data):
            continue
        q = m.poly_block
        for _ in range(m.num_polys):
            t = m.data[q] & 31
            if t in (4, 5, 7, 9, 10, 11, 17, 20, 21, 22, 23) and m.data[q + 1] != 0xFF:
                ys = []
                for vi in m.data[q + 4: q + 7]:
                    if vi < nv:
                        ys.append(-_st.unpack_from("<h", src.data, vb + 8 * vi + 2)[0])
                if C256_TEXLOW:
                    vs = []
                    for vi in m.data[q + 4: q + (8 if t in (5, 7, 9, 11, 17, 21, 23) else 7)]:
                        if vi < nv:
                            vs.append(_st.unpack_from("<3h", src.data, vb + 8 * vi))
                    if vs:
                        area = 0.0
                        for k in range(1, len(vs) - 1):
                            u = [vs[k][j] - vs[0][j] for j in range(3)]; w = [vs[k + 1][j] - vs[0][j] for j in range(3)]
                            area += 0.5 * ((u[1] * w[2] - u[2] * w[1]) ** 2 + (u[2] * w[0] - u[0] * w[2]) ** 2
                                           + (u[0] * w[1] - u[1] * w[0]) ** 2) ** 0.5
                        y0, y1 = min(-v[1] for v in vs), max(-v[1] for v in vs)
                        up = (1.0 if y0 >= HIGH_FROM else 0.0) if y1 <= y0 else min(1.0, max(0.0, (y1 - HIGH_FROM) / (y1 - y0)))
                        a = acc.setdefault((m.data[q + 1], m.data[q + 2]), [0.0, 0, 1e9, 0, 0.0, 0.0])
                        a[4] += max(area, 1.0) * up; a[5] += max(area, 1.0)
                if ys:
                    a = acc.setdefault((m.data[q + 1], m.data[q + 2]), [0.0, 0, 1e9, 0, 0.0, 0.0])
                    a[0] += sum(ys) / len(ys); a[1] += 1
                    a[2] = min(a[2], min(ys))
                    a[3] += min(ys) >= HIGH_FROM
            q += _PS.get(t, 4)
    if C256_TEXLOW:              # C256: HIGH_FROM x share of the polygon area above HIGH_FROM (0..HIGH_FROM)
        return {k: HIGH_FROM * (a[4] / a[5] if a[5] else 0.0) for k, a in acc.items() if a[1]}
    if HIGH_MODE == "min":       # C7 r2: high only if the texture's LOWEST use is above HIGH_FROM
        return {k: a[2] for k, a in acc.items() if a[1]}
    if HIGH_MODE == "share":     # C7 r2: high if at least HIGH_SHARE of its polygons lie wholly above HIGH_FROM
        return {k: (HIGH_FROM if a[3] >= HIGH_SHARE * a[1] else 0) for k, a in acc.items() if a[1]}
    return {k: a[0] / a[1] for k, a in acc.items() if a[1]}


# C256 stat (#71 08.11.): CHI_C256_STAT=1 prints the street-level texels lost (log only, the level does not change):
# per texture the share of its polygon area below LOW_TO (1 storey = 512), weighted like C256_TEXLOW's share above.
C256_STAT = _os.environ.get("CHI_C256_STAT", "0") == "1"
LOW_TO = int(_os.environ.get("CHI_C256_LOW_TO", "512"))


def texture_low_share(models: dict) -> dict:
    """{(page, tex): share 0..1 of the polygon area (3D) below LOW_TO units above the model origin}."""
    import struct as _st
    from models import POLY_SIZES as _PS
    acc = {}
    for i, m in models.items():
        src = models.get(m.instance_number, m) if m.instance_number >= 0 and m.instance_number != i else m
        vb, nv = src.vertices, src.num_vertices
        if m.poly_block >= len(m.data) or vb <= 0 or vb + 8 * nv > len(src.data):
            continue
        q = m.poly_block
        for _ in range(m.num_polys):
            t = m.data[q] & 31
            if t in (4, 5, 7, 9, 10, 11, 17, 20, 21, 22, 23) and m.data[q + 1] != 0xFF:
                vs = [_st.unpack_from("<3h", src.data, vb + 8 * vi)
                      for vi in m.data[q + 4: q + (8 if t in (5, 7, 9, 11, 17, 21, 23) else 7)] if vi < nv]
                if vs:
                    area = 0.0
                    for k in range(1, len(vs) - 1):
                        u = [vs[k][j] - vs[0][j] for j in range(3)]; w = [vs[k + 1][j] - vs[0][j] for j in range(3)]
                        area += 0.5 * ((u[1] * w[2] - u[2] * w[1]) ** 2 + (u[2] * w[0] - u[0] * w[2]) ** 2
                                       + (u[0] * w[1] - u[1] * w[0]) ** 2) ** 0.5
                    y0, y1 = min(-v[1] for v in vs), max(-v[1] for v in vs)
                    lo = (1.0 if y0 < LOW_TO else 0.0) if y1 <= y0 else min(1.0, max(0.0, (LOW_TO - y0) / (y1 - y0)))
                    a = acc.setdefault((m.data[q + 1], m.data[q + 2]), [0.0, 0.0])
                    a[0] += max(area, 1.0) * lo; a[1] += max(area, 1.0)
            q += _PS.get(t, 4)
    return {k: a[0] / a[1] for k, a in acc.items() if a[1]}


# C45 corr5 (Polish 17.10.): CHI_POLISH_TEX_PROTECT=1 keeps Chicago's landmark textures (Navy Pier, Art Institute,
# Merchandise Mart, Field Museum, Adler, Chinatown, Soldier Field, Wrigley, Hancock, the EL ...) out of the halving
# while any other candidate is left (larger areas share pages and the budget used to fall on them).
PROTECT = _os.environ.get("CHI_POLISH_TEX_PROTECT", "1") == "1"   # default since corr5 (user 17.10.)
LANDMARK_PREFIX = tuple(__import__("cityprofile").P.landmark_prefix)   # M3 profile (Chicago: Navy Pier ... Tribune)


# C253 (#65 08.11., user: the Chicago bridge must look like Driver 2's): the lifting-bridge deck texture ROADBRDG (64 x 64
# in D2) was halved three times to 16 x 32; CHI_C253_DECKTEX=1 protects it like a landmark (default off until tested)
C253_DECKTEX = ("ROADBRDG",) if _os.environ.get("CHI_C253_DECKTEX", "0") == "1" and     __import__("cityprofile").P.name == "CHICAGO" else ()


# C495 (Infrastructure #177, 18.11., user probe 54 snap 24: 'a tunnel has low-quality wall textures - a drivable area, use high-
# quality textures'): convert.py (CHI_C495=1) fills this with the textures of every model listed in a Driver 2 tunnel cell (a cell
# holding a MODEL_FLAG_INDOORS model, flags2 0x100 = Driver 2's / Driver 1's 'no rain here' tunnel mark): halved last, like a
# landmark (Chicago's underground: 47 cells, 10 textures, 0.4 page of texels; the other cities carry no INDOORS model).
C495_NAMES = set()


def protected(it) -> bool:
    if not PROTECT:
        return False
    n = it.name.decode("latin-1").upper() if isinstance(it.name, bytes) else str(it.name).upper()
    return n.startswith(LANDMARK_PREFIX + C253_DECKTEX) or n in C495_NAMES


def pick_height(cands, fail_areas):
    """Halving choice with street-level detail first: high textures, then far-only ones, then the largest."""
    if C256_TEXLOW:              # C256: the larger the share up high, the earlier
        return max(cands, key=lambda it: (not protected(it), round(getattr(it, "height", 0) / HIGH_FROM, 1),
                                          not (it.near & fail_areas) and max(it.w, it.h) >= 32, it.w * it.h))
    return max(cands, key=lambda it: (not protected(it), getattr(it, "height", 0) >= HIGH_FROM,
                                      not (it.near & fail_areas) and max(it.w, it.h) >= 32, it.w * it.h))

"""polish_carpack.py - C157: one CPK1 car pack per Driver 2 car model (NOTES 'C157 design' / 'car pack file format CPK1').

    python polish_carpack.py OUTDIR [--city CHICAGO,HAVANA,VEGAS,RIO] [--models 0,8]

Writes OUTDIR/d2_<city>_m<NN>.cpk for every model of the city's lump 28 (Chicago 9, Havana / Las Vegas / Rio 10 = 39) in
player-car format, from the Driver 2 inputs only (no converted level needed), with the switches of the current probe
levels (C144 ride / C145 light shift / C151 player fit / C152 smoke / C159 exhaust; os.environ.setdefault below):
  - MCLN / MDMG: polish_cars.fitted(player=True) (x1.32, cog shift, R33 player fit); MLOW: scaled + shifted like lump28().
  - PGB = the model's main texture page (most polygons: a palettised civilian's / cop's own page with its base paint, or a
    special's major page) verbatim, CLUT index = Driver 2's detail index. PGA = everything else in the BOTTOM half (v 128..255:
    the top-right quarter of the pair's first page is Driver 1's minimap tile cache, convert.py R32): a minor special page
    whose used textures all lie in one half is copied whole-width (u and the u+128 damage twins unchanged, v + 128); else
    each texture (+ its u+128 twin when that is inside the page and not empty) is packed by a column skyline keeping its u
    (INFO flag 16 when the top-left quarter had to be used). No reference to any permanent page is left except UNDER
    (the car underside every Driver 2 car takes from the city's shared car page): page byte 0xFC, detail 0, UVs relative
    to UNDER's top-left (the plugin resolves the target level's UNDER by name).
  - COSR = polish_cosmetics.d1_row (+ R35 thrust tail, Miami row-0 tail like the day rows), WHEL / CBOX / SHDW as convert.py
    (.whl / .box + .cbx / .pps rows), DMGR = DentCar player zone rows (fit-mapped, rule 2), LVLR = L ^ 1 per polygon, 3 (no
    shift) where the texture has no damage copy in the pack (UNDER, packed textures without a twin).
  - INFO = int32 game 2, city (Driver 2 order: 0 Chicago, 1 Havana, 2 Las Vegas, 3 Rio), model, flags (1 police, 2 taxi,
    4 big vehicle, 8 palettised source, 16 A top used), Driver 2 sound bank (profile car_banks, CHI_POLISH_D2BANKS), name
    48 B (design/previews/car_names.json, font-safe). SNDB not written yet.
Each city runs in its own process (cityprofile is chosen at import by CHI_CITY).
"""
from __future__ import annotations

import json
import os
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RECIPE = {"CHI_POLISH_D2CARS": "1", "CHI_POLISH_RIDEEXACT": "1", "CHI_POLISH_WALLFULL": "1", "CHI_POLISH_LIGHTCOG": "1", "CHI_POLISH_WHEELROAD": "1", "CHI_POLISH_SPCRIDE": "d2wheel",
          "CHI_POLISH_SMOKEFIX": "1", "CHI_POLISH_EXHAUST": "1", "CHI_POLISH_FITLARGE": "1", "CHI_POLISH_CARS_FITANGLE": "5",
          "CHI_POLISH_D2BANKS": "1"}
CITIES = {"CHICAGO": (0, "chicago"), "HAVANA": (1, "havana"), "VEGAS": (2, "vegas"), "RIO": (3, "rio")}
PAGE_A, PAGE_B, PAGE_UNDER = 0xFA, 0xFB, 0xFC
UVOFF = {4: (8, 3), 10: (8, 3), 20: (8, 3), 5: (8, 4), 11: (8, 4), 21: (8, 4), 22: (12, 3), 23: (12, 4)}   # convert.py
PAGE_ONLY = {9, 17}
TEXTURED = {4, 5, 7, 9, 10, 11, 17, 20, 21, 22, 23}
FONT_OK = set("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 !()+,-./:=?"
              "ÀÁÂÃÄÅÇÈÉÊËÌÍÎÏÑÒÓÔÕÖÙÚÛÜÝàáâãäåçèéêëìíîïñòóôõöùúûüýÿß")
WALLFULL = os.environ.get("CHI_POLISH_WALLFULL", "") == "1"   # C168 (Strategy 31.10.): D2 packs' wall half x = car box half x
BIG_LENGTH = 1500                 # body length (D1 units) above which INFO flag 4 'big vehicle' is set (buses, fire engines)


def chunk(tag: str, data: bytes) -> bytes:
    data = bytes(data)
    return tag.encode("ascii") + struct.pack("<I", len(data)) + data + b"\0" * (-len(data) % 4)


def _car_names():
    """car_names.json + C502's overlay (CHI_C502=1, build_package.car_names_load)"""
    import build_package
    return build_package.car_names_load(os.path.join(HERE, "..", "design", "previews", "car_names.json"))


def font_safe(s: str) -> str:
    s = s.replace("&", "+").replace("'", "").replace('"', "").replace(";", ",").replace("_", " ")
    return "".join(c if c in FONT_OK else " " for c in s).strip()


def _polys(data: bytes):
    """(offset, type) of every polygon of a model blob (no size prefix)."""
    from models import Model, POLY_SIZES
    m = Model.parse(-1, data)
    q = m.poly_block
    if q >= len(data):
        return
    for _ in range(m.num_polys):
        t = data[q] & 31
        yield q, t
        q += POLY_SIZES[t]


def remap_polys(data: bytes, remap: dict) -> bytes:
    """remap[(page, detail)] = (page byte, detail, nx, ny, ox, oy, ow, oh, nw, nh) (convert.remap_polys rule)."""
    b = bytearray(data)
    for q, t in _polys(data):
        if (t in UVOFF or t in PAGE_ONLY) and b[q + 1] != 0xFF:
            r = remap.get((b[q + 1], b[q + 2]))
            if r is None:
                raise ValueError("texture %d/%d not in the pack" % (b[q + 1], b[q + 2]))
            np_, nd, nx, ny, ox, oy, ow, oh, nw, nh = r
            b[q + 1], b[q + 2] = np_, nd
            if t in UVOFF:
                off, n = UVOFF[t]
                for k in range(n):
                    u, v = b[q + off + 2 * k], b[q + off + 2 * k + 1]
                    b[q + off + 2 * k] = min(max(nx + (u - ox) * nw // ow, nx), nx + nw - 1)
                    b[q + off + 2 * k + 1] = min(max(ny + (v - oy) * nh // oh, ny), ny + nh - 1)
    return bytes(b)


def texrefs(data: bytes, counts=None) -> set:
    out = set()
    for q, t in _polys(data):
        if t in TEXTURED and data[q + 1] != 0xFF:
            out.add((data[q + 1], data[q + 2]))
            if counts is not None:
                counts[data[q + 1]] = counts.get(data[q + 1], 0) + 1
    return out


def _skyline(items, rows, cols_ok, top=None):
    """items: list of (cols [(x0, x1)], h); place each at the lowest y >= its columns' fill where all its columns are free
    for h rows (y + h <= rows[1]); cols_ok(x0, x1, y, h) may veto a spot; top: initial per-column fill. Returns [y] or None."""
    top = list(top) if top else [rows[0]] * 256
    out = []
    for cols, h in items:
        y = max([rows[0]] + [top[x] for a, b in cols for x in range(a, b)])
        if y + h > rows[1] or not all(cols_ok(a, b, y, h) for a, b in cols):
            return None
        for a, b in cols:
            for x in range(a, b):
                top[x] = y + h
        out.append(y)
    return out


def page_a(items: list, pages: dict, ti):
    """items: [(page, detail)] for the pack's first page. Returns (Page, remap entries, info dict). The source page holding
    most of the items is copied whole-width as one half (u and its u+128 damage twins unchanged, v -> 128..255) when its
    used textures all lie in that half; the other items (+ their u+128 twin when inside the page and not empty) go below by
    a column skyline that keeps u; the top-left quarter only when the bottom half is full (never u >= 128 above v 128:
    Driver 1's minimap tile cache)."""
    from texpages import Page
    import collections
    rect = lambda p, d: (ti.details[p][d][2], ti.details[p][d][3], ti.details[p][d][4] or 256, ti.details[p][d][5] or 256)
    remap, info = {}, {"mode": "blank", "top": False, "twinned": set()}
    pg = Page([], bytearray(128 * 256))
    if not items:
        return pg, remap, info
    top = [128] * 256
    rest = list(items)
    p0, _n = collections.Counter(p for p, _d in items).most_common(1)[0]
    mine = [(p, d) for p, d in items if p == p0]
    for lo in (0, 128):
        if len(mine) > 1 and all(lo <= y and y + h <= lo + 128 for _x, y, _w, h in (rect(*it) for it in mine)):
            src = pages[p0]
            pg.texels[128 * 128:] = src.texels[lo * 128:(lo + 128) * 128]
            pg.cluts = list(src.cluts)
            for p, d in mine:
                x, y, w, h = rect(p, d)
                remap[(p, d)] = (PAGE_A, d, x, y - lo + 128, x, y, w, h, w, h)
            for x in range(256):                     # fill = last non-empty texel row of the copied half, per column
                for r in range(255, 127, -1):
                    if pg.get(x, r):
                        top[x] = r + 1
                        break
            info.update(mode="half %d of page %d" % (lo, p0), twinned=set(mine))
            for e in ti.details[p0]:
                x, y, w, h = e[2], e[3], e[4] or 256, e[5] or 256
                if lo <= y < lo + 128:
                    info.setdefault("rects", []).append((x, y - lo + 128, w, min(h, lo + 128 - y)))
                    if x + 128 + w <= 256:
                        info["rects"].append((x + 128, y - lo + 128, w, min(h, lo + 128 - y)))
            rest = [it for it in items if it[0] != p0]
            break
    if not rest:
        return pg, remap, info
    order = sorted(rest, key=lambda it: -rect(*it)[3])
    specs, twin = [], set()
    for p, d in order:
        x, y, w, h = rect(p, d)
        cols = [(x, x + w)]
        if x + 128 + w <= 256 and any(any(r) for r in pages[p].rect(x + 128, y, w, h)):
            cols.append((x + 128, x + 128 + w))
            twin.add((p, d))
        specs.append((cols, h))
    pos = _skyline(specs, (128, 256), lambda a, b, y, h: True, top)
    if pos is None:
        if info["mode"] != "blank":
            raise SystemExit("page A: %d extra textures do not fit below the half copy" % len(rest))
        pos = _skyline(specs, (0, 256), lambda a, b, y, h: y >= 128 or b <= 128, [0] * 256)
        if pos is None:
            raise SystemExit("page A: %d textures do not fit" % len(items))
    if len(pg.cluts) + len(order) > 31:
        raise SystemExit("page A: %d CLUTs" % (len(pg.cluts) + len(order)))
    for (p, d), (cols, h), ny in zip(order, specs, pos):
        x, y, w, _h = rect(p, d)
        for a, b in cols:
            pg.blit(a, ny, pages[p].rect(a, y, b - a, h))
            info.setdefault("rects", []).append((a, ny, b - a, h))
        remap[(p, d)] = (PAGE_A, len(pg.cluts), x, ny, x, y, w, h, w, h)
        pg.cluts.append(pages[p].cluts[d])
    info["twinned"] |= twin
    info["mode"] = (info["mode"] + " + " if info["mode"] != "blank" else "") + "skyline %d" % len(order)
    info["top"] = min(pos) < 128
    return pg, remap, info


def place_free(pb, rects, items, pages, ti, page_byte, rows_min=0):
    """Put items (no damage twin) into empty texels of page pb (rows >= rows_min) outside rects (x, y, w, h: the page's
    textures and their u+128 twins), halving an item (nearest) up to 3 times when it does not fit whole.
    Returns (new Page, remap entries); items that find no spot are left out."""
    from texpages import Page
    pg = Page(list(pb.cluts), bytearray(pb.texels))
    used = [[j < rows_min] * 256 for j in range(256)]
    for x, y, w, h in rects:
        for j in range(y, min(256, y + h)):
            for i in range(x, min(256, x + w)):
                used[j][i] = True
    out = {}
    for p, d in items:
        x, y, w, h = ti.details[p][d][2], ti.details[p][d][3], ti.details[p][d][4] or 256, ti.details[p][d][5] or 256
        if len(pg.cluts) >= 31:
            break
        for s in range(4):
            nw, nh = max(4, w >> s), max(4, h >> s)
            spot = None
            for ny in range(rows_min, 257 - nh, 4):
                for nx in range(0, 257 - nw, 4):
                    if all(not used[j][i] and not pg.get(i, j) for j in range(ny, ny + nh) for i in range(nx, nx + nw)):
                        spot = (nx, ny)
                        break
                if spot:
                    break
            if spot:
                break
        if not spot:
            continue
        nx, ny = spot
        src = pages[p].rect(x, y, w, h)
        pg.blit(nx, ny, [bytes(src[j * h // nh][i * w // nw] for i in range(nw)) for j in range(nh)])
        for j in range(ny, ny + nh):
            for i in range(nx, nx + nw):
                used[j][i] = True
        out[(p, d)] = (page_byte, len(pg.cluts), nx, ny, x, y, w, h, nw, nh)
        pg.cluts.append(pages[p].cluts[d])
    return pg, out


def build_city(outdir: str, models=None) -> list:
    import inputs, polish_cars as pc, polish_cosmetics as cos
    from levfile import Lev
    from models import Model
    from texpages import read_pages, encode_compressed
    from cityprofile import P
    city_id, tag = CITIES[P.name]
    lev = Lev.parse(inputs.read(P.lev_day))
    cm = lev.loadtime.get(28).data
    ti, pages = read_pages(lev)
    tnames = lev.loadtime.get(5).data
    tname = lambda p, d: tnames[ti.details[p][d][1]: tnames.index(b"\0", ti.details[p][d][1])].decode("latin-1")
    lcf = inputs.read(P.lcf)
    lofs = struct.unpack_from("<13i", lcf, 0)
    den = inputs.read(P.den)
    d2 = cos.d2_models(lcf)
    names = _car_names()                                  # (C502: CHI_C502=1 overlays the researched names)
    ents = pc._entries(cm)
    tail0 = cos.exe_rows(cos.BASES["miami"])[0][96:100]
    out = []
    for m in range(13):
        if ents[m][0] == -1 or (models is not None and m not in models):
            continue
        f = pc.fitted(cm, m, True)
        if not f:
            raise SystemExit("CHI_POLISH_CARS_FIT=0: packs need the player fit")
        clean, dmg, vmap, pmap = f
        sh = pc.cog_shift(m)
        low = pc.shift_model(pc.scale_model(pc._model_bytes(cm, ents[m][2])), sh) if ents[m][2] != -1 else None
        # --- textures
        cnt = {}
        refs = texrefs(clean, cnt) | (texrefs(low) if low else set()) | (texrefs(dmg) if dmg else set())
        main = max({p for p, d in refs if tname(p, d) != "UNDER"}, key=lambda p: cnt.get(p, 0))
        remap, a_items, under = {}, [], []
        for p, d in sorted(refs):
            x, y, w, h = ti.details[p][d][2], ti.details[p][d][3], ti.details[p][d][4] or 256, ti.details[p][d][5] or 256
            if p == main and d < 31:                   # texrepack.MAX_CLUTS: B keeps CLUTs 0..30, a later one moves to A
                remap[(p, d)] = (PAGE_B, d, x, y, x, y, w, h, w, h)
            else:
                a_items.append((p, d))
                if tname(p, d).endswith("UNDER"):
                    under.append(tname(p, d))
        pb = pages[main]
        if len(pb.cluts) > 31:
            from texpages import Page
            pb = Page(list(pb.cluts[:31]), pb.texels)
        placed = set()
        try:
            pa, ra, ainfo = page_a(a_items, pages, ti)
        except SystemExit as e:                        # the underside into a free spot of B, else by name (0xFC)
            und = [(p, d) for p, d in a_items if tname(p, d).endswith("UNDER")]
            pa, ra, ainfo = page_a([it for it in a_items if it not in und], pages, ti)
            pa, rb = place_free(pa, ainfo.get("rects", []), und, pages, ti, PAGE_A, 128)
            ra.update(rb)
            left = [it for it in und if it not in rb]
            brects = []
            for e in ti.details[main]:
                x, y, w, h = e[2], e[3], e[4] or 256, e[5] or 256
                brects += [(x, y, w, h)] + ([(x + 128, y, w, h)] if x + 128 + w <= 256 else [])
            pb, rb2 = place_free(pb, brects, left, pages, ti, PAGE_B)
            rb.update(rb2)
            left = [it for it in und if it not in rb]
            if left:                                   # last: A's top-left quarter (INFO flag 16, Driver 2-city targets)
                pa, rb3 = place_free(pa, ainfo.get("rects", []) + [(128, 0, 128, 128)], left, pages, ti, PAGE_A, 0)
                rb.update(rb3)
                ra.update(rb3)
                ainfo["top"] = ainfo["top"] or bool(rb3)
            remap.update(rb)
            placed = set(rb)
            for p, d in und:
                if (p, d) not in rb:
                    x, y, w, h = ti.details[p][d][2], ti.details[p][d][3], ti.details[p][d][4] or 256, ti.details[p][d][5] or 256
                    remap[(p, d)] = (PAGE_UNDER, 0, 0, 0, x, y, w, h, w, h)
            under = ["%s %s %dx%d" % ({PAGE_A: "A", PAGE_B: "B"}.get(rb[it][0]) if it in rb else "0xFC", tname(*it),
                                     rb[it][8] if it in rb else 0, rb[it][9] if it in rb else 0) for it in und]
        remap.update(ra)
        palettised = main in {p for p, _ in ti.permanent}
        mcln = remap_polys(clean, remap)
        mdmg = remap_polys(dmg, remap) if dmg else None
        mlow = remap_polys(low, remap) if low else None
        # --- rows
        d2[m]["depth"] = cos.body_depths(inputs.path(P.lev_day), {m})[m]
        tail = struct.pack("<h", cos.thrust_scale(d2[m])) + tail0[2:] if cos.THRUST else tail0
        cosr = cos.d1_row(d2[m], tail, cos.scale(), cos.light_shift(m))
        whl = int(round(struct.unpack_from("<h", lcf, lofs[m] + 114)[0] * pc.SCALE))
        bx, by, bz = struct.unpack_from("<3h", lcf, lofs[m] + 212)
        bx, by, bz = int(round(bx * pc.SCALE)), int(round(by * pc.SCALE)), int(round(bz * pc.SCALE))
        wall = bx if WALLFULL else (bx * 169 + 93) // 186        # C168: CHI_POLISH_WALLFULL=1 = the wall box as wide as the car box
        cbox = struct.pack("<5h", bx, bz, sh[1], wall, by)        # +8: colBox.vy x 1.32 (C163 camera)
        pts = [struct.unpack_from("<3h", lcf, lofs[m] + 116 + 8 * k) for k in range(4)]
        length = (max(p_[2] for p_ in pts) - min(p_[2] for p_ in pts)) * pc.SCALE
        shdw = struct.pack("<i", m) + b"".join(struct.pack("<2i", int(round(cx * pc.SCALE)), int(round(cz * pc.SCALE)))
                                               for cx, _cy, cz in pts) + \
            struct.pack("<3i", bx, bz, int(round(4096 * length / 1040.0)))
        saved = pc.slot_map
        pc.slot_map = lambda: {5: m}
        try:
            fits = {m: (vmap, pmap)}
            t = pc.damage_tables(den, fits, fits)
            lv = pc.level_rows(den, fits, fits)
        finally:
            pc.slot_map = saved
        dmgr = struct.pack("<I", 2) + t["player_verts"][:300] + t["player_polys"][:420]
        lvlr = bytearray(lv[256 * len(pc.AI_SLOTS): 256 * len(pc.AI_SLOTS) + 256])
        # textures without a damage copy in the pack (no u+128 twin): UNDER by name, packed extras, free-spot placements
        notwin = {(r[0], r[1]) for k, r in remap.items() if r[0] == PAGE_UNDER or
                  (r[0] == PAGE_A and k not in ainfo["twinned"]) or k in placed}
        nolvl = 0
        for i, (q, ty) in enumerate(_polys(mcln)):
            if i < 256 and ty in TEXTURED and (mcln[q + 1], mcln[q + 2]) in notwin:
                lvlr[i] = 3; nolvl += 1
        # --- INFO
        key = "d2_%s_m%02d.png" % (tag, m)
        name = font_safe(names.get(key, {}).get("name", "%s car %d" % (P.label, m)))
        low_name = name.lower()
        body = Model.parse(-1, clean)
        zs = [struct.unpack_from("<3h", clean, body.vertices + 8 * i)[2] for i in range(body.num_vertices)]
        flags = (1 if "police" in low_name or "cop" in low_name.split() else 0) | (2 if "taxi" in low_name else 0) | \
            (4 if max(zs) - min(zs) > BIG_LENGTH else 0) | (8 if palettised else 0) | (16 if ainfo["top"] else 0)
        bank = P.car_banks.get(m, -1)
        info = struct.pack("<5i", 2, city_id, m, flags, bank) + name.encode("latin-1")[:47].ljust(48, b"\0")
        ch = [chunk("INFO", info), chunk("MCLN", struct.pack("<i", len(mcln)) + mcln)]
        if mdmg:
            ch.append(chunk("MDMG", struct.pack("<i", len(mdmg)) + mdmg))
        if mlow:
            ch.append(chunk("MLOW", struct.pack("<i", len(mlow)) + mlow))
        blk_a, blk_b = encode_compressed(pa), encode_compressed(pb)
        ch += [chunk("PGA ", blk_a), chunk("PGB ", blk_b), chunk("COSR", cosr), chunk("WHEL", struct.pack("<h", whl)),
               chunk("CBOX", cbox), chunk("SHDW", shdw), chunk("DMGR", dmgr), chunk("LVLR", bytes(lvlr)),
               chunk("HNDL", struct.pack("<2h", *struct.unpack_from("<2h", lcf, lofs[m] + 230)))]   # C165: twistRateY, Z
        data = b"CPK1" + struct.pack("<II", 1, len(ch)) + b"".join(ch)
        fn = "d2_%s_m%02d.cpk" % (tag, m)
        open(os.path.join(outdir, fn), "wb").write(data)
        out.append(fn)
        print("%s: %d B, '%s' flags %d bank %d | B = page %d (%d CLUTs, %d B) | A = %s (%d CLUTs, %d B, top %s) | "
              "UNDER %s | models %d/%d/%s B | lvl no-shift %d" % (
                  fn, len(data), name, flags, bank, main, len(pb.cluts), len(blk_b), ainfo["mode"],
                  len(pa.cluts), len(blk_a), ainfo["top"], under, len(mcln), len(mdmg or b""),
                  len(mlow) if mlow else "-", nolvl))
    return out


# ---- C157 step (b): Driver 1 cars as CPK1 (Polish 31.10.) ------------------------------------------------------------------
# Every Driver 1 car model drives exactly as in Driver 1: its own lump 28 blobs (D1 units, no fit), its own cosmetics row of
# the exe table 0x800853D8 (player choice k = base + k, AI lump entry e = base + 5 + e), wheel 73 (Driver 1's fixed draw
# radius: the C144 offset 73 - R = 0), Driver 1's boxes (car 186 x 520, wall 169, height 90), Driver 1's shadow box
# (370 x 1040), DentCar rows of DTL.BIN (player choice k = player row k, AI entry e = civ row e + 1; DMGR rule 0) and an
# LVLR of 0 bytes (the Driver 2 rule with L ^ 1 = 0 shifts +64 per stage = Driver 1's rule; 3 where a texture has no stage
# copy in the pack). Textures: the same pair-page rules as the Driver 2 packs. No SNDB (Driver 1's engine sample is shared).
D1_LEVELS = [  # tag (build_package CAR_CITY_ORDER["d1"]), car_names.json tag, city id, source, cosmetics base
    ("miami", "miami", 0, "d1_MIAMI.lev", 0x00), ("frisco", "sf", 1, "d1_FRISCO.lev", 0x08), ("la", "la", 2, "d1_LA.lev", 0x18),
    ("ny", "ny", 3, "d1_NEWYORK.lev", 0x20), ("newtown", "newtown", 4, "/DRIVER/LEVELS/CREDITS.LEV", 0x28),
    ("interview", "interview", 5, "d1_IVIEW.lev", 0x10)]
# C157 (b) fix (Polish 31.10.): FUN_80022818 loads the CITY's damage table file (name table 0x80086F00 by city index: Miami
# DTM, SF DTF, Interview DTI, LA DTL, NY DTN, Newtown DTC) to 0x801F8BBC; the pointer tables 0x8008A6BC.. point at
# 0x801F8BC0 = file offset 4 (a 4-byte header): packs_3 / 4 read LA's file for every city and 4 bytes early.
D1_DT = {"miami": "DTM.BIN", "frisco": "DTF.BIN", "interview": "DTI.BIN", "la": "DTL.BIN", "ny": "DTN.BIN", "newtown": "DTC.BIN"}
D1_CAR = dict(box_x=186, box_z=520, wall_x=169, box_y=90, wheel=73, shadow=(185, 520))
# C192 (Polish 02.11.; user 'd2 cities 25': damage textures glitched on some cars): a Driver 1 AI model (cop / civilian, m < 5)
# picked as the player in a Driver 1 map got Driver 1's PLAYER rule (+64 per stage, PDMG 0) on textures laid out for the AI
# rule (+128 twin), and twins that did not fit were dropped (the shift then hit empty texels). CHI_POLISH_D1AIRULE=1: DMGR rule
# word 2 (-> PDMG 2 = Driver 1's AI rule, no plugin change), every texture of a damage-zone polygon packed by its used UV box
# with its twin = the source columns (u + 128) & 255, twin items first. Driver 1 player models and Driver 2 packs unchanged.
D1AIRULE = os.environ.get("CHI_POLISH_D1AIRULE", "") == "1"
# C651 (Infrastructure #217, 24.11., Strategy: user 'decent quality' undersides; BEYOND DRIVER 1): the Los Angeles pickup (LA lump
# model 1, 'Chevrolet C10') is the only Driver 1 car whose bottom is 18 flat black polygons instead of the UNDER texture every
# other Driver 1 car has. CHI_C651_PICKUP=1 (pack build): those polygons become textured ones on LA's UNDER (64 x 64; UVs =
# the bottom's x / z extent mapped onto the texture like LA's own sedans, u along x, v along z), same vertices / order / count
# (damage rows stay valid); UNDER is kept out of the C192 zone twins (no damage copy: LVLR 3 = no shift). Default OFF.
C651_PICKUP = os.environ.get("CHI_C651_PICKUP", "0") == "1"
C651_PICKUP_CARS = {("la", 1)}
# C694 (Infrastructure #244, 26.11.; user: turn on the Interview Police Car's damage 'as close as possible to its potential
# authentic self'): IVIEW.LEV's cop (m00, 96 v / 150 p) ships a dented damage model and 7 damage twins at u + 128 (POLICE10 / 9 /
# 6 / 3 / 5 / 7 / 2 -> 1COP1-7COP1) but DTI.BIN's cop row is empty, so it never dents (FINDINGS 26.11.). CHI_C694=1 (pack build,
# with CHI_POLISH_D1AIRULE=1 so the twins get packed): the d1_interview_m00 pack's DMGR rows = C694_ROWS, derived offline by
# c694/c694_ivcop.py (docstring: the cop's own dent vertices, twin-textured polygons only, zone layout of Driver 1's Miami cop
# row DTM civ row 1; `--check` proves this table). Default OFF (DTI's empty row: packs byte-identical). PS1-native: pack data only.
C694 = os.environ.get("CHI_C694", "0") == "1"
# C701 (Infrastructure #251, 27.11.; user 2a): CHI_C701_BUICK=1 (pack build, default OFF = packs byte-identical) adds
# d1_interview_m09 = the old Miami Buick of IVIEW's MODELS lump (PLAYER1CLEANOLD / DAMOLD; c701/c701_buick.py).
C701_BUICK = os.environ.get("CHI_C701_BUICK", "0") == "1"
C694_ROWS = {"verts": [[9, 10, 11, 12, 13, 14, 15, 16, 18, 19, 24, 25, 34, 35, 36, 59, 65, 70, 71, 77, 78],
                       [9, 10, 11, 12, 13, 14, 15, 16, 18, 19, 24, 25, 34, 35, 36, 65, 68, 69, 74, 77, 78], [68, 69],
                       [0, 1, 4, 5, 6, 7, 37, 41, 47, 48, 49, 50, 66, 81, 82, 83, 87, 92, 93],
                       [0, 1, 4, 5, 6, 7, 41, 47, 48, 49, 50, 66, 72, 81, 82, 83, 86, 87, 92, 93], [70, 71]],
             "polys": [[4, 6, 11, 12, 13, 14, 16, 21, 22, 38, 45, 47, 48, 62, 63, 66, 79, 84, 85, 113, 114, 125, 126, 127, 128, 129,
                        130, 134],
                       [1, 2, 3, 10, 11, 12, 13, 16, 21, 22, 38, 45, 47, 48, 62, 63, 67, 79, 80, 84, 85, 114, 125, 126, 127, 128,
                        129, 131, 135], [0, 2, 41, 92, 119],
                       [9, 23, 27, 28, 29, 39, 40, 51, 52, 53, 58, 64, 65, 81, 83, 89, 98, 102, 105, 106, 115, 116, 121, 122, 124,
                        138, 139, 141, 142, 143],
                       [9, 27, 28, 29, 39, 40, 43, 51, 52, 53, 58, 64, 65, 81, 83, 88, 98, 101, 105, 106, 115, 116, 121, 122, 123,
                        138, 139, 140, 141, 142, 147], [5, 7, 42, 100, 118]]}


def c694_rows() -> bytes:
    """C694_ROWS as a DentCar row (d1_rows_dtl layout): 6 x 50 vertex bytes + 6 x 70 polygon bytes, 0xFF-terminated / padded."""
    r = bytearray(b"\xff" * 720)
    for k in range(6):
        v, p = C694_ROWS["verts"][k], C694_ROWS["polys"][k]
        r[50 * k: 50 * k + len(v)] = bytes(v)
        r[300 + 70 * k: 300 + 70 * k + len(p)] = bytes(p)
    return bytes(r)


def c651_bottom(clean: bytes, under, col: bytes = bytes((0, 7, 0, 0x18))) -> bytes:
    """the flat (type 0 / 1) horizontal polygons whose vertices all lie low (y >= 75 % of the body's lowest point) ->
    FT3 / FT4 on `under` = (page, detail, x, y, w, h); vertices, polygon order and count unchanged. Returns the new blob."""
    from models import Model
    m = Model.parse(-1, clean)
    if m.poly_block + 1 > len(clean) or any(o > m.poly_block for o in (m.vertices, m.normals) if o):
        return clean
    V = [struct.unpack_from("<3h", clean, m.vertices + 8 * i) for i in range(m.num_vertices)]
    ymax = max(v[1] for v in V)
    pol = list(_polys(clean))
    bot = []
    for q, t in pol:
        if t in (0, 1):
            vi = list(clean[q + 1:q + 4]) if t == 0 else list(clean[q + 4:q + 8])
            a_, b_, c_ = (V[j] for j in vi[:3])
            u_ = [b_[k] - a_[k] for k in range(3)]; w_ = [c_[k] - a_[k] for k in range(3)]
            n_ = (u_[1] * w_[2] - u_[2] * w_[1], u_[2] * w_[0] - u_[0] * w_[2], u_[0] * w_[1] - u_[1] * w_[0])
            ln_ = (n_[0] ** 2 + n_[1] ** 2 + n_[2] ** 2) ** 0.5 or 1.0
            if all(V[j][1] >= 0.75 * ymax for j in vi) and abs(n_[1]) / ln_ > 0.9:   # flat, horizontal, at the bottom
                bot.append((q, t, vi))
    if not bot:
        return clean
    xs = [V[j][0] for _q, _t, vi in bot for j in vi]; zs = [V[j][2] for _q, _t, vi in bot for j in vi]
    x0, x1, z0, z1 = min(xs), max(xs), min(zs), max(zs)
    p, d, ux, uy, uw, uh = under
    uv = lambda j: bytes((ux + round((V[j][0] - x0) * (uw - 1) / max(1, x1 - x0)), uy + round((V[j][2] - z0) * (uh - 1) / max(1, z1 - z0))))
    out, nb = bytearray(), set(q for q, _t, _v in bot)
    from models import POLY_SIZES
    for q, t in pol:
        if q not in nb:
            out += clean[q:q + POLY_SIZES[t]]
            continue
        vi = list(clean[q + 1:q + 4]) if t == 0 else list(clean[q + 4:q + 8])
        if t == 0:
            out += bytes((20, p, d, 0, vi[0], vi[1], vi[2], 0)) + uv(vi[0]) + uv(vi[1]) + uv(vi[2]) + bytes(2) + col
        else:
            out += bytes((21, p, d, 0, vi[0], vi[1], vi[2], vi[3])) + uv(vi[0]) + uv(vi[1]) + uv(vi[2]) + uv(vi[3]) + col
    b = bytearray(clean[:m.poly_block]) + out
    print("C651: %d flat bottom polygons -> UNDER (page %d detail %d), x %d..%d z %d..%d" % (len(bot), p, d, x0, x1, z0, z1))
    return bytes(b)


def d1_sources():
    """{tag: LEV bytes}, DTL.BIN (Driver 1 disc image for CREDITS.LEV / DTL.BIN, read in memory)."""
    import inputs, psxiso
    out = {}
    with psxiso.Disc(inputs.disc_path("d1")) as disc:
        for tag, ntag, cid, src, base in D1_LEVELS:
            out[tag] = disc.get(src) if src.startswith("/") else inputs.read(src)
        dtl = {tag: disc.get("/DRIVER/%s" % D1_DT[tag]) for tag in D1_DT}
        global D1_VOICES
        D1_VOICES = disc.get("/DRIVER/SOUND/VOICES.BLK")
    return out, dtl


D1_VOICES = None
D1_SND_RATE = int(os.environ.get("CHI_POLISH_D1SND_RATE", "11025"))   # engine / idle resample (D2 packs: CHI_CAR_SFX_RATE 11025)
D1_HORN_RATE = int(os.environ.get("CHI_POLISH_D1HORN_RATE", "0"))     # 0 = Driver 1's own 22050


def d1_sndb() -> bytes:
    """C157 (b) sounds: Driver 1 has no per-car sound - every car of every city uses VOICES.BLK lump 0 (= SPU bank 0) sample 1
    (engine loop, 57,744 B @ 22050), sample 2 (idle loop, 15,440 B @ 22050) and the player horn sample 8 (R1, 4,144 B @
    22050; AI horns 6 / 7 / 8 by car id). SNDB in the Driver 2 packs' format (build_package.car_pack_sndb): u32 n, n x {kind
    0 engine / 1 idle / 2 horn, rate, loop, size, VAG, pad 4}; engine / idle resampled to D1_SND_RATE."""
    import vag
    offs = struct.unpack_from("<11I", D1_VOICES, 0)
    blk = D1_VOICES[offs[0]:offs[1]]
    cnt = struct.unpack_from("<I", blk, 0)[0]
    body = blk[4 + 16 * cnt:]
    smp = []
    for kind, idx in ((0, 1), (1, 2), (2, 8)):
        o, size, loop, rate = struct.unpack_from("<4I", blk, 4 + 16 * idx)
        data = body[o:o + size]
        want = D1_SND_RATE if kind < 2 else (D1_HORN_RATE or rate)
        if want and want != rate:
            data, rate = vag.convert(data, rate, want, bool(loop)), want
        smp.append(struct.pack("<4I", kind, rate, loop, len(data)) + data + bytes(-len(data) % 4))
    return struct.pack("<I", len(smp)) + b"".join(smp)


def d1_rows_dtl(dtl: bytes, player: bool, idx: int) -> bytes:
    """DTL.BIN (0x801F8BC0): player verts 5 x 300 B @0, civ verts 4 x 300 @0x5DC, player polys 5 x 420 @0xA8C, civ polys
    4 x 420 @0x12C0 (exe pointer tables 0x8008A6BC / DC / FC / 0x8008A71C, the same for every city)."""
    v = 4 + (0 if player else 0x5DC) + 300 * idx
    p = 4 + (0xA8C if player else 0x12C0) + 420 * idx
    return dtl[v:v + 300] + dtl[p:p + 420]


def _skyline2d(specs, top, rows, veto):
    """specs: [(w, h, twin)]; free x placement (twin: the item also occupies x + 128, so x <= 128 - w), lowest y first.
    top: per-column fill (modified). Returns [(x, y, twin_used)] or None for an item that does not fit (others placed)."""
    out = []
    for w, h, twin in specs:
        best = None
        for use_twin in ((True, False) if twin else (False,)):
            xmax = (128 - w) if use_twin else (256 - w)
            for x in range(0, xmax + 1, 4):
                cols = [(x, x + w)] + ([(x + 128, x + 128 + w)] if use_twin else [])
                y = max([rows[0]] + [top[c] for a, b in cols for c in range(a, b)])
                if y + h > rows[1] or any(veto(a, b, y, h) for a, b in cols):
                    continue
                if best is None or (y, x) < (best[1], best[0]):
                    best = (x, y, use_twin, cols)
            if best:
                break
        if best is None:
            out.append(None)
            continue
        x, y, ut, cols = best
        for a, b in cols:
            for c in range(a, b):
                top[c] = y + h
        out.append((x, y, ut))
    return out


def page_a_general(items, pages, ti, pb, main_details, twin_ok, used=None, wrap=False, half=True):
    """C157 (b) Driver 1 cars: page A = the minor page's used half (whole width, stages / twins kept) when there is one,
    the other textures by a free 2D column skyline (+ their u+128 twin when twin_ok(p, d)), leftovers into empty texels of A's
    bottom half, then B, then A's top-left quarter (flag 16), halved up to 3 x. Returns (pa, pb, remap, info).
    C192 (CHI_POLISH_D1AIRULE): used = {(p, d): (x, y, w, h)} the UV box the polygons really use (packed instead of the whole
    detail rect); wrap = the twin is the source's columns (u + 128) & 255 (Driver 1's byte add: a texture at u >= 128 has its
    twin at u - 128), and the twin items are placed first."""
    import collections
    from texpages import Page
    _rect = lambda p, d: (ti.details[p][d][2], ti.details[p][d][3], ti.details[p][d][4] or 256, ti.details[p][d][5] or 256)
    rect = (lambda p, d: used.get((p, d)) or _rect(p, d)) if used else _rect
    twin_rows = (lambda p, x, y, w, h: [bytes(pages[p].get((x + 128 + i) & 255, y + j) for i in range(w)) for j in range(h)]) if wrap \
        else (lambda p, x, y, w, h: pages[p].rect(x + 128, y, w, h))
    pa = Page([], bytearray(128 * 256))
    remap, info = {}, {"mode": "blank", "top": False, "twinned": set(), "rects": []}
    rest = list(items)
    top = [128] * 256
    if items and half:
        p0, _n = collections.Counter(p for p, _d in items).most_common(1)[0]
        mine = [it for it in items if it[0] == p0]
        for lo in (0, 128):
            if len(mine) > 1 and all(lo <= y and y + h <= lo + 128 for _x, y, _w, h in (rect(*it) for it in mine)):
                src = pages[p0]
                pa.texels[128 * 128:] = src.texels[lo * 128:(lo + 128) * 128]
                for p, d in mine:                       # only the used CLUTs (a damage stage keeps its polygon's CLUT)
                    x, y, w, h = rect(p, d)
                    remap[(p, d)] = (PAGE_A, len(pa.cluts), x, y - lo + 128, x, y, w, h, w, h)
                    pa.cluts.append(src.cluts[d])
                for e in ti.details[p0]:
                    x, y, w, h = e[2], e[3], e[4] or 256, e[5] or 256
                    if lo <= y < lo + 128:
                        info["rects"].append((x, y - lo + 128, w, min(h, lo + 128 - y)))
                for x in range(256):
                    for r in range(255, 127, -1):
                        if pa.get(x, r):
                            top[x] = r + 1
                            break
                info.update(mode="half %d of page %d" % (lo, p0), twinned=set(mine))
                rest = [it for it in items if it[0] != p0]
                break
    order = sorted(rest, key=lambda it: -(rect(*it)[2] * rect(*it)[3]))
    if wrap:                                           # C192: the twin items first (tallest first), then the rest
        order = sorted(rest, key=lambda it: (not twin_ok(*it), -rect(*it)[3], -rect(*it)[2]))
    specs = [(rect(*it)[2], rect(*it)[3], twin_ok(*it)) for it in order]
    pos = _skyline2d(specs, top, (128, 256), lambda a, b, y, h: False) if order else []
    left = []
    for it, sp, ps in zip(order, specs, pos):
        if ps is None or len(pa.cluts) >= 31:
            left.append(it)
            continue
        p, d = it
        x, y, w, h = rect(p, d)
        nx, ny, ut = ps
        pa.blit(nx, ny, pages[p].rect(x, y, w, h))
        info["rects"].append((nx, ny, w, h))
        if ut:
            pa.blit(nx + 128, ny, twin_rows(p, x, y, w, h))
            info["rects"].append((nx + 128, ny, w, h))
            info["twinned"].add(it)
        remap[it] = (PAGE_A, len(pa.cluts), nx, ny, x, y, w, h, w, h)
        pa.cluts.append(pages[p].cluts[d])
        info["mode"] = info["mode"].replace("blank", "") + " +2d"
    if left:
        pa, r1 = place_free(pa, info["rects"], left, pages, ti, PAGE_A, 128)
        remap.update(r1)
        left = [it for it in left if it not in r1]
    if left:
        brects = []
        for e in main_details:
            x, y, w, h = e[2], e[3], e[4] or 256, e[5] or 256
            brects += [(x, y, w, h)] + ([(x + 128, y, w, h)] if x + 128 + w <= 256 else [])
        pb, r2 = place_free(pb, brects, left, pages, ti, PAGE_B)
        remap.update(r2)
        left = [it for it in left if it not in r2]
    if left:
        pa, r3 = place_free(pa, info["rects"] + [(128, 0, 128, 128)], left, pages, ti, PAGE_A, 0)
        remap.update(r3)
        info["top"] = info["top"] or bool(r3)
        left = [it for it in left if it not in r3]
    info["left"] = left
    if wrap and half and info["mode"].startswith("half") and any(twin_ok(*it) and it not in info["twinned"] for it in items):
        return page_a_general(items, pages, ti, pb, main_details, twin_ok, used, wrap, half=False)   # C192: no room for a twin
    return pa, pb, remap, info


# C157 (b) Interview m06 / m08 (Polish 31.10.): IVIEW.LEV's texture table names their pairs (pages 62 / 63 = the '1' car set
# 1BON_.. / 1BCK.., page 75 = the '5' set 5BCK..) but ships no texels for them, and every polygon names detail 0 of its
# page. The polygons' UVs follow Driver 1's standard player-car page template (the DM0 column), so they are retextured from
# the city level that ships that set: each polygon gets the detail whose rectangle holds its UVs. m07's pair (72 / 73) has
# no names: not retextured (left out, see NOTES).
D1_RETEX = {}
# C173 decision (Strategy 01.11., user rule "add them if truly different"; shape study design/previews/out/cars/beta_compare.png):
# m06 / m08 are scaled early copies of Miami's Cutlass / San Francisco m05 -> dropped as duplicates (CHI_POLISH_IV68=1 packs them
# again); m07 is a distinct body -> packs_6 build it with CHI_POLISH_IV7=ny8 (option A).
if os.environ.get("CHI_POLISH_IV68") == "1":
    D1_RETEX.update({("interview", 6): ("miami", {62: 75, 63: 76}), ("interview", 8): ("frisco", {74: 61, 75: 62})})
if os.environ.get("CHI_POLISH_IV7") in ("ny8", "grey"):   # option (not decided): m07 with New York m08's '8' set (closest size)
    D1_RETEX[("interview", 7)] = ("ny", {72: 68, 73: 69})
# C213 (e) (Infrastructure #38 06.11., user review of probe 41: 'remove the colour model we added, use the default grey'):
# CHI_POLISH_IV7=grey keeps m07's geometry, UV mapping and the body move of 'ny8' but paints every texel one flat grey (every
# non-transparent CLUT entry of its pages = IV7_GREY, the STP bit kept), i.e. the untextured grey shell IVIEW.LEV ships.
IV7_GREY = (165, 165, 165)


def grey_cluts(cluts):
    g = (IV7_GREY[0] >> 3) | ((IV7_GREY[1] >> 3) << 5) | ((IV7_GREY[2] >> 3) << 10)
    out = []
    for c in cluts:
        e = list(struct.unpack("<16H", c))
        out.append(struct.pack("<16H", *[v if v == 0 else (v & 0x8000) | g for v in e]))
    return out


def retexture(blob: bytes, pagemap: dict, src_ti, under_from, under_to) -> bytes:
    """Polygons on pagemap pages -> the source page and the detail whose rect holds all their UVs (DM0 column first);
    the underside (under_from (page, detail, x, y)) -> under_to with the UVs moved by the rect offset."""
    b = bytearray(blob)
    for q, t in _polys(blob):
        if t not in UVOFF or b[q + 1] == 0xFF:
            continue
        off, n = UVOFF[t]
        uv = [(b[q + off + 2 * k], b[q + off + 2 * k + 1]) for k in range(n)]
        pg = b[q + 1]
        if pg in pagemap:
            sp = pagemap[pg]
            hit = None
            for k, e in sorted(enumerate(src_ti.details[sp]), key=lambda ke: ke[1][2]):
                x, y, w, h = e[2], e[3], e[4] or 256, e[5] or 256
                if all(x <= u < x + w and y <= v < y + h for u, v in uv):
                    hit = k
                    break
            dx = 0
            if hit is not None and src_ti.details[sp][hit][2] > 0:     # a damage stage column (DM1..3): its DM0 twin instead
                e = src_ti.details[sp][hit]
                twin = next((k for k, f in enumerate(src_ti.details[sp]) if f[2] == 0 and f[3] == e[3] and f[4] == e[4] and f[5] == e[5]), None)
                if twin is not None:
                    hit, dx = twin, -e[2]
            b[q + 1], b[q + 2] = sp, hit if hit is not None else 0
            if dx:
                for k in range(n):
                    b[q + off + 2 * k] = uv[k][0] + dx
        elif under_from and (pg, b[q + 2]) == under_from[:2]:
            dx, dy = under_to[2] - under_from[2], under_to[3] - under_from[3]
            b[q + 1], b[q + 2] = under_to[0], under_to[1]
            for k in range(n):
                b[q + off + 2 * k] = max(0, min(255, uv[k][0] + dx))
                b[q + off + 2 * k + 1] = max(0, min(255, uv[k][1] + dy))
    return bytes(b)


def build_d1(outdir: str, only=None) -> list:
    import polish_cars as pc, polish_cosmetics as cos
    from levfile import Lev
    from models import Model
    from texpages import read_pages, encode_compressed, Page
    names = _car_names()                                  # (C502: CHI_C502=1 overlays the researched names)
    levs, dtl = d1_sources()
    sndb = d1_sndb()
    print("d1 SNDB: %d B (engine / idle %d Hz, horn %s)" % (len(sndb), D1_SND_RATE, D1_HORN_RATE or "22050"))
    out, seen, srcinfo = [], {}, {}
    for tag, ntag, cid, src, base in D1_LEVELS:
        if only and tag not in only:
            continue
        lev = Lev.parse(levs[tag])
        cm = lev.loadtime.get(28).data
        ti, pages = read_pages(lev)
        tnames = lev.loadtime.get(5).data
        tname = lambda p, d: tnames[ti.details[p][d][1]: tnames.index(b"\0", ti.details[p][d][1])].decode("latin-1")
        rows = cos.exe_rows(base)
        ents = pc._entries(cm)
        for m in range(13):
            e = ents[m]
            c701b = C701_BUICK and (tag, m) == ("interview", 9)   # C701 (#251): IVIEW lump 28 entry 9 is empty
            if e[0] == -1 and not c701b:
                continue
            nm = names.get("d1_%s_m%02d.png" % (ntag, m), {}).get("name", "")
            if m > 9 or m in (3, 4):
                print("d1 %s m%02d: lump entry outside the car slots, skipped" % (tag, m))
                continue
            if ("placeholder" in nm.lower() or "untextured" in nm.lower()) and (tag, m) not in D1_RETEX:
                print("d1 %s m%02d: '%s' skipped" % (tag, m, nm))
                continue
            player = m >= 5
            blob = lambda k: pc._model_bytes(cm, e[k]) if e[k] != -1 else None
            clean, dmg, low = (None, None, None) if c701b else (blob(0), blob(1), blob(2))
            ti_m, pages_m, tname_m = ti, pages, tname
            if c701b:                                  # C701: the old Miami Buick (MODELS 15 / 16), retextured on IVIEW's 'C' set
                sys.path.insert(0, os.path.join(HERE, "c701"))
                import c701_buick
                clean, dmg = c701_buick.models(lev, ti, tname)
                if not clean:
                    print("d1 interview m09: %s / %s not in IVIEW's MODELS, skipped" % (c701_buick.CLEAN, c701_buick.DAMAGED))
                    continue
                nm = c701_buick.NAME
            if (tag, m) in D1_RETEX:
                stag, pmap = D1_RETEX[(tag, m)]
                if stag not in srcinfo:
                    sl = Lev.parse(levs[stag]); st, sp_ = read_pages(sl); sn = sl.loadtime.get(5).data
                    srcinfo[stag] = (st, sp_, (lambda st_, sn_: lambda p, d: sn_[st_.details[p][d][1]: sn_.index(b"\0", st_.details[p][d][1])].decode("latin-1"))(st, sn))
                ti_m, pages_m, tname_m = srcinfo[stag]
                uf = next(((p, d, e[2], e[3]) for p, dl in enumerate(ti.details) for d, e in enumerate(dl) if tname(p, d) == "UNDER"), None)
                ut = next(((p, d, e[2], e[3]) for p, dl in enumerate(ti_m.details) for d, e in enumerate(dl) if tname_m(p, d) == "UNDER" and p in pages_m), None)
                clean, dmg, low = (retexture(x, pmap, ti_m, uf, ut) if x else x for x in (clean, dmg, low))
                # the beta models sit on their origin (y -272..-40) while Driver 1's cars are centred on it (-128..128) and
                # the Interview rows ride like them (-165): bodies floated ~170 above the wheels -> body bottom to y 128
                _cm = Model.parse(-1, clean)
                dy = 128 - max(struct.unpack_from("<h", clean, _cm.vertices + 8 * i + 2)[0] for i in range(_cm.num_vertices))
                clean, dmg, low = (pc.shift_model(x, (0, 0, dy)) if x else x for x in (clean, dmg, low))
                nm = "%s (beta, %s paint)" % (nm.split(" (untextured")[0], stag)
                print("d1 %s m%02d: retextured from %s pages %s, underside %s -> %s, body moved down %d" % (tag, m, stag, pmap, uf, ut, dy))
            if C651_PICKUP and (tag, m) in C651_PICKUP_CARS:   # C651: the pickup's flat black bottom -> the city's UNDER
                ud = next(((p, d, e[2], e[3], e[4] or 256, e[5] or 256) for p, dl in enumerate(ti.details) for d, e in enumerate(dl)
                           if tname(p, d) == "UNDER"), None)
                if ud:
                    clean = c651_bottom(clean, ud)
            _mm = Model.parse(-1, clean)                 # same geometry as an earlier pack (Interview's cars): skipped
            geo = (bytes(clean[_mm.vertices:_mm.vertices + 8 * _mm.num_vertices]), _mm.num_polys)
            if geo in seen and m != 0 and "police" not in nm.lower():
                print("d1 %s m%02d: '%s' = %s (same geometry), skipped" % (tag, m, nm, seen[geo]))
                continue
            seen.setdefault(geo, "d1_%s_m%02d" % (tag, m))
            cnt = {}
            refs = texrefs(clean, cnt) | (texrefs(low) if low else set()) | (texrefs(dmg) if dmg and not c701b else set())
            remap, a_items, badref = {}, [], []
            for p, d in sorted(refs):                  # polygons naming a detail the page does not have (keep as they are)
                if p >= len(ti_m.details) or d >= len(ti_m.details[p]):
                    badref.append((p, d))
            refs = {r for r in refs if r not in badref}
            if refs:
                main = max({p for p, d in refs}, key=lambda p: cnt.get(p, 0))
                for p, d in sorted(refs):
                    x, y, w, h = ti_m.details[p][d][2], ti_m.details[p][d][3], ti_m.details[p][d][4] or 256, ti_m.details[p][d][5] or 256
                    if p == main and d < 31:
                        remap[(p, d)] = (PAGE_B, d, x, y, x, y, w, h, w, h)
                    else:
                        a_items.append((p, d))
                pb = pages_m[main]
                if len(pb.cluts) > 31:
                    pb = Page(list(pb.cluts[:31]), pb.texels)
                pb = Page(list(pb.cluts), bytearray(pb.texels))
            else:
                main, pb = -1, Page([], bytearray(128 * 256))

            def twin_ok(p, d):
                x, y, w, h = ti_m.details[p][d][2], ti_m.details[p][d][3], ti_m.details[p][d][4] or 256, ti_m.details[p][d][5] or 256
                return (not player) and x + 128 + w <= 256 and any(any(r) for r in pages_m[p].rect(x + 128, y, w, h))
            airule = D1AIRULE and not player
            used = None
            if airule:                                 # C192: every texture of a damage-zone polygon gets its (wrapped) twin
                dm_rows = c694_rows() if C694 and (tag, m) == ("interview", 0) else \
                    d1_rows_dtl(dtl[tag], player, (m - 5) if player else m + 1)
                zone = set()
                for k in range(6):
                    for v in dm_rows[300 + 70 * k: 370 + 70 * k]:
                        if v == 0xFF:
                            break
                        zone.add(v)
                need, used = set(), {}
                for bl, zoned in ((clean, True), (dmg, False), (low, False)):
                    if not bl:
                        continue
                    for i, (q, t) in enumerate(_polys(bl)):
                        if t not in UVOFF or bl[q + 1] == 0xFF:
                            continue
                        key = (bl[q + 1], bl[q + 2])
                        off, n = UVOFF[t]
                        us = [bl[q + off + 2 * k] for k in range(n)]
                        vs = [bl[q + off + 2 * k + 1] for k in range(n)]
                        b0 = used.get(key, (255, 255, 0, 0))
                        used[key] = (min(b0[0], min(us)), min(b0[1], min(vs)), max(b0[2], max(us)), max(b0[3], max(vs)))
                        if zoned and i in zone and not (C651_PICKUP and (tag, m) in C651_PICKUP_CARS and tname_m(*key) == "UNDER"):
                            need.add(key)
                used = {k: (b[0], b[1], b[2] - b[0] + 1, b[3] - b[1] + 1) for k, b in used.items()}
                twin_ok = lambda p, d: (p, d) in need
            pa, pb, ra, ainfo = page_a_general(a_items, pages_m, ti_m, pb, ti_m.details[main] if main >= 0 else [], twin_ok,
                                               used=used, wrap=airule)
            for p, d in badref + ainfo["left"]:
                remap[(p, d)] = (PAGE_B, 0, 0, 0, 0, 0, 256, 256, 256, 256)
            if badref or ainfo["left"]:
                print("d1 %s m%02d: textures not packed (drawn with B's CLUT 0): bad refs %s, no room %s" % (tag, m, badref, ainfo["left"]))
            remap.update(ra)
            mcln = remap_polys(clean, remap)
            mdmg = remap_polys(dmg, remap) if dmg else None
            mlow = remap_polys(low, remap) if low else None
            cosr = rows[m - 5] if player else rows[5 + m]
            if c701b:                                  # C701: Miami's Buick player row (same body size) + its DTM row on this mesh
                mlev = Lev.parse(levs["miami"])
                mcm = mlev.loadtime.get(28).data
                cosr = cos.exe_rows(0x00)[0]
                c701_rows = c701_buick.rows(clean, pc._model_bytes(mcm, pc._entries(mcm)[5][0]), d1_rows_dtl(dtl["miami"], True, 0))
            # C192: rule word 2 for an AI model = PDMG 2 in a Driver 1 map (plugin C177 row: a Driver 1 pack's rule word 2 ->
            # player cap 1, +128) = Driver 1's own AI rule; word 0 = Driver 1's player rule (+64 per stage, cap 3)
            dmgr = struct.pack("<I", 2 if airule else 0) + (c694_rows() if C694 and (tag, m) == ("interview", 0) else
                                                             c701_rows if c701b else
                                                             d1_rows_dtl(dtl[tag], player, (m - 5) if player else m + 1))
            # LVLR (Driver 2 rule words): player choices 0 = +64 per stage (Driver 1's player rule, stages on the special pages
            # kept), AI models 1 = their +128 twin at level 2 (Driver 1's AI rule); 3 = no damage copy in the pack
            if player:
                staged = {(r[0], r[1]) for k, r in remap.items() if r[0] == PAGE_B and k[0] == main or k in ainfo["twinned"]}
            elif airule:                               # C192: B is verbatim, so its (wrapped) twins are Driver 1's own
                staged = {(r[0], r[1]) for k, r in remap.items() if (r[0] == PAGE_B and k[0] == main) or k in ainfo["twinned"]}
            else:
                staged = {(r[0], r[1]) for k, r in remap.items() if (r[0] == PAGE_B and k[0] == main and twin_ok(*k)) or k in ainfo["twinned"]}
            lvlr = bytearray([0 if player else 1] * 256)
            for i, (q, ty) in enumerate(_polys(mcln)):
                if i < 256 and ty in TEXTURED and (mcln[q + 1], mcln[q + 2]) not in staged:
                    lvlr[i] = 3
            sx, sz = D1_CAR["shadow"]
            shdw = struct.pack("<i", -1) + b"".join(struct.pack("<2i", a, b) for a, b in ((sx, sz), (-sx, sz), (sx, -sz), (-sx, -sz))) + \
                struct.pack("<3i", sx, sz, 4096)
            cbox = struct.pack("<5h", D1_CAR["box_x"], D1_CAR["box_z"], 0, D1_CAR["wall_x"], D1_CAR["box_y"])
            name = font_safe(nm or "%s car %d" % (tag, m))
            flags = (1 if ("police" in name.lower() or m == 0) else 0) | (2 if "taxi" in name.lower() else 0) | \
                (8 if main in {p for p, _ in ti_m.permanent} else 0) | (16 if ainfo["top"] else 0)
            info = struct.pack("<5i", 1, cid, m, flags, -1) + name.encode("latin-1", "replace")[:47].ljust(48, b"\0")
            ch = [chunk("INFO", info), chunk("MCLN", struct.pack("<i", len(mcln)) + mcln)]
            if mdmg:
                ch.append(chunk("MDMG", struct.pack("<i", len(mdmg)) + mdmg))
            if mlow:
                ch.append(chunk("MLOW", struct.pack("<i", len(mlow)) + mlow))
            if (tag, m) == ("interview", 7) and os.environ.get("CHI_POLISH_IV7") == "grey":   # C213 (e): the grey shell
                pa, pb = Page(grey_cluts(pa.cluts), pa.texels), Page(grey_cluts(pb.cluts), pb.texels)
                print("d1 %s m%02d: painted flat grey %s (CHI_POLISH_IV7=grey)" % (tag, m, IV7_GREY))
            blk_a, blk_b = encode_compressed(pa), encode_compressed(pb)
            ch += [chunk("PGA ", blk_a), chunk("PGB ", blk_b), chunk("COSR", cosr), chunk("WHEL", struct.pack("<h", D1_CAR["wheel"])),
                   chunk("CBOX", cbox), chunk("SHDW", shdw), chunk("DMGR", dmgr), chunk("LVLR", bytes(lvlr)), chunk("SNDB", sndb),
                   chunk("HNDL", struct.pack("<2h", 224, 1120))]   # C165: Driver 1 = a regular Driver 2 car (TWST 0)
            data = b"CPK1" + struct.pack("<II", 1, len(ch)) + b"".join(ch)
            fn = "d1_%s_m%02d.cpk" % (tag, m)
            open(os.path.join(outdir, fn), "wb").write(data)
            out.append(fn)
            mm = Model.parse(-1, clean)
            print("%s: %d B, '%s' flags %d | B = page %d (%d CLUTs) | A = %s (%d CLUTs, top %s) | %d v / %d p, dmg %s, low %s | A items %s" % (
                fn, len(data), name, flags, main, len(pb.cluts), ainfo["mode"], len(pa.cluts), ainfo["top"], mm.num_vertices,
                mm.num_polys, "y" if dmg else "-", "y" if low else "-", [tname_m(*it) for it in a_items][:6]))
    return out


def main():
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument("outdir")
    ap.add_argument("--city", default=",".join(CITIES))
    ap.add_argument("--models")
    ap.add_argument("--worker", action="store_true")
    ap.add_argument("--d1", default="", help="Driver 1 cities too (all, or tags: miami,frisco,la,ny,newtown,interview)")
    ap.add_argument("--no-d2", action="store_true")
    a = ap.parse_args()
    os.makedirs(a.outdir, exist_ok=True)
    if a.worker:
        build_city(a.outdir, {int(v) for v in a.models.split(",")} if a.models else None)
        return
    env0 = dict(os.environ)
    for k, v in RECIPE.items():
        env0.setdefault(k, v)
    rc = 0
    if a.d1:
        build_d1(a.outdir, None if a.d1 == "all" else set(a.d1.split(",")))
    for c in ([] if a.no_d2 else a.city.split(",")):
        env = dict(env0, CHI_CITY=c, CHI_D2_LEV="day")
        cmd = [sys.executable, os.path.abspath(__file__), a.outdir, "--worker"] + (["--models", a.models] if a.models else [])
        rc |= subprocess.call(cmd, cwd=HERE, env=env)
    sys.exit(rc)


if __name__ == "__main__":
    main()

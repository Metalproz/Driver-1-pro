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
RECIPE = {"CHI_POLISH_D2CARS": "1", "CHI_POLISH_RIDEEXACT": "1", "CHI_POLISH_LIGHTCOG": "1", "CHI_POLISH_WHEELROAD": "1", "CHI_POLISH_SPCRIDE": "d2wheel",
          "CHI_POLISH_SMOKEFIX": "1", "CHI_POLISH_EXHAUST": "1", "CHI_POLISH_FITLARGE": "1", "CHI_POLISH_CARS_FITANGLE": "5",
          "CHI_POLISH_D2BANKS": "1"}
CITIES = {"CHICAGO": (0, "chicago"), "HAVANA": (1, "havana"), "VEGAS": (2, "vegas"), "RIO": (3, "rio")}
PAGE_A, PAGE_B, PAGE_UNDER = 0xFA, 0xFB, 0xFC
UVOFF = {4: (8, 3), 10: (8, 3), 20: (8, 3), 5: (8, 4), 11: (8, 4), 21: (8, 4), 22: (12, 3), 23: (12, 4)}   # convert.py
PAGE_ONLY = {9, 17}
TEXTURED = {4, 5, 7, 9, 10, 11, 17, 20, 21, 22, 23}
FONT_OK = set("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 !()+,-./:=?"
              "ÀÁÂÃÄÅÇÈÉÊËÌÍÎÏÑÒÓÔÕÖÙÚÛÜÝàáâãäåçèéêëìíîïñòóôõöùúûüýÿß")
BIG_LENGTH = 1500                 # body length (D1 units) above which INFO flag 4 'big vehicle' is set (buses, fire engines)


def chunk(tag: str, data: bytes) -> bytes:
    data = bytes(data)
    return tag.encode("ascii") + struct.pack("<I", len(data)) + data + b"\0" * (-len(data) % 4)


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
    names = json.load(open(os.path.join(HERE, "..", "design", "previews", "car_names.json"), encoding="utf-8"))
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
        cbox = struct.pack("<5h", bx, bz, sh[1], (bx * 169 + 93) // 186, by)   # +8: colBox.vy x 1.32 (C163 camera)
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
               chunk("CBOX", cbox), chunk("SHDW", shdw), chunk("DMGR", dmgr), chunk("LVLR", bytes(lvlr))]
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


def main():
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument("outdir")
    ap.add_argument("--city", default=",".join(CITIES))
    ap.add_argument("--models")
    ap.add_argument("--worker", action="store_true")
    a = ap.parse_args()
    os.makedirs(a.outdir, exist_ok=True)
    if a.worker:
        build_city(a.outdir, {int(v) for v in a.models.split(",")} if a.models else None)
        return
    env0 = dict(os.environ)
    for k, v in RECIPE.items():
        env0.setdefault(k, v)
    rc = 0
    for c in a.city.split(","):
        env = dict(env0, CHI_CITY=c, CHI_D2_LEV="day")
        cmd = [sys.executable, os.path.abspath(__file__), a.outdir, "--worker"] + (["--models", a.models] if a.models else [])
        rc |= subprocess.call(cmd, cwd=HERE, env=env)
    sys.exit(rc)


if __name__ == "__main__":
    main()

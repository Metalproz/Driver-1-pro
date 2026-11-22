"""polish_dmgaudit.py - C192 offline audit (Polish 02.11.): every car pack's damage textures vs its home game.

For each pack polygon in a damage zone (DMGR polygon rows) and each damage level, sample texel colours (CLUT applied) at the
damage-shifted UVs in the PACK pages (the rule the game applies in that context) and at the home game's shifted UVs on the
ORIGINAL pages (home rule). Contexts: 'd1' = a Driver 1 map, 'd2' = a Driver 2 city.
  rules: D1 player = +64 x level (cap 3); D1 AI = +128 (cap 1); D2 = ((X) ^ (X | level)) << 6, X = L ^ 1 (cap 2).
  in-game: D1 map: D1 pack -> PDMG 0 = D1 player rule (LVLR ignored); D2 pack -> LVLR rule, cap 2.
           D2 city: any pack -> LVLR rule, cap 2 (PDMG 1).
python polish_dmgaudit.py d1 PACKDIR OUT.tsv   (Driver 1 packs; AUDIT_RULE=ai: AI models with Driver 1's AI rule in 'd1')
python polish_dmgaudit.py d2 PACKDIR OUT.tsv   (one Driver 2 city: CHI_CITY + CHI_D2_LEV=day + polish_carpack.RECIPE env)
Columns: checks (zone polygon x level pairs), glitch (pack texels differ from the home game's damage stage), glitch_polys,
missing (home shows a stage, the pack stays clean: LVLR 3 / the Driver 2 rule's clean level 1), other_stage (the pack
shows another real stage of the same texture, e.g. cap 2 instead of 3). OUT.tsv needs an absolute path (the tool chdirs)."""
import os, struct, sys
CHI = r"D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago"
sys.path.insert(0, CHI)
os.chdir(CHI)

UVOFF = {4: (8, 3), 10: (8, 3), 20: (8, 3), 5: (8, 4), 11: (8, 4), 21: (8, 4), 22: (12, 3), 23: (12, 4)}
W = [(0.6, 0.2, 0.2), (0.2, 0.6, 0.2), (0.2, 0.2, 0.6), (1 / 3, 1 / 3, 1 / 3), (0.45, 0.45, 0.1), (0.1, 0.45, 0.45), (0.45, 0.1, 0.45)]


def chunks(pk):
    n = struct.unpack_from("<I", pk, 8)[0]; p = 12; out = {}
    for _ in range(n):
        tag, sz = pk[p:p + 4].decode("latin-1"), struct.unpack_from("<I", pk, p + 4)[0]
        out[tag] = pk[p + 8: p + 8 + sz]; p += 8 + ((sz + 3) & ~3)
    return out


def polys(blob):
    from models import Model, POLY_SIZES
    m = Model.parse(-1, blob)
    q = m.poly_block
    out = []
    for _ in range(m.num_polys):
        t = blob[q] & 31
        if t in UVOFF:
            off, n = UVOFF[t]
            out.append((t, blob[q + 1], blob[q + 2], [(blob[q + off + 2 * k], blob[q + off + 2 * k + 1]) for k in range(n)]))
        else:
            out.append((t, None, None, None))
        q += POLY_SIZES[t]
    return out


def samples(uv, du):
    pts = [((u + du) & 255, v) for u, v in uv]
    tris = [(0, 1, 2)] + ([(1, 3, 2)] if len(pts) == 4 else [])
    out = []
    for a, b, c in tris:
        for wa, wb, wc in W:
            out.append((int(pts[a][0] * wa + pts[b][0] * wb + pts[c][0] * wc), int(pts[a][1] * wa + pts[b][1] * wb + pts[c][1] * wc)))
    return out


def colour(page, clut, x, y):
    i = page.get(x, y)
    return struct.unpack_from("<H", clut, 2 * i)[0] if clut and len(clut) >= 32 else -1


def zone_polys(dmgr):
    raw = dmgr[4 + 300: 4 + 720]
    z = set()
    for k in range(6):
        for v in raw[k * 70:(k + 1) * 70]:
            if v == 0xFF:
                break
            z.add(v)
    return z


def off_d1p(level): return 64 * min(level, 3)
def off_d1ai(level): return 128 if level >= 1 else 0
def off_x(x, level):
    level = min(level, 2)
    return ((x ^ (x | level)) << 6) & 0xFF


def compare(name, pk, orig_polys, orig_page, orig_clut, home_off, ctx_offs, rows):
    """orig_polys: list (t, page, detail, uv) in pack polygon order; orig_page(p) -> Page; orig_clut(p, d) -> 32 B;
    home_off(i, level) -> u offset; ctx_offs: {ctx: off(i, level)}."""
    from texpages import decode_compressed
    c = chunks(pk)
    pa, _ = decode_compressed(c["PGA "]); pb, _ = decode_compressed(c["PGB "])
    pp = polys(c["MCLN"][4:])
    zones = zone_polys(c["DMGR"])
    lvlr = c["LVLR"]
    if len(pp) != len(orig_polys):
        rows.append((name, "ALL", "-", "-", "-", "-", "-", "poly count %d vs %d" % (len(pp), len(orig_polys)))); return
    res = {}
    for ctx, fo in ctx_offs.items():
        bad, miss, extra, tot, badp = 0, 0, 0, 0, []
        for i, ((t, pg, dt, uv), (_t2, opg, odt, ouv)) in enumerate(zip(pp, orig_polys)):
            if uv is None or i not in zones or pg not in (0xFA, 0xFB) or ouv is None:
                continue
            page = pa if pg == 0xFA else pb
            clut = page.cluts[dt] if dt < len(page.cluts) else None
            op = orig_page(opg)
            oc = orig_clut(opg, odt)
            if op is None or oc is None:
                continue
            for level in (1, 2, 3):
                ho, po = home_off(i, level), fo(i, level)
                if ho == 0 and po == 0:
                    continue
                tot += 1
                if po == 0:
                    miss += 1; continue                        # the home game shows a damage stage, the pack stays clean
                a = [colour(page, clut, x, y) for x, y in samples(uv, po)]
                b = [colour(op, oc, x, y) for x, y in samples(ouv, ho)]
                nm = sum(1 for x, y in zip(a, b) if x != y)
                if nm * 4 >= len(a):
                    if po != ho:                               # another offset: a real stage of the home page there?
                        b2 = [colour(op, oc, x, y) for x, y in samples(ouv, po)]
                        if sum(1 for x, y in zip(a, b2) if x != y) * 4 < len(a):
                            extra += 1; continue
                    bad += 1; badp.append((i, level, po, ho, nm, len(a)))
        res[ctx] = (tot, bad, miss, extra, badp, len({b[0] for b in badp}))
    for ctx, (tot, bad, miss, extra, badp, npoly) in res.items():
        rows.append((name, ctx, str(tot), str(bad), str(npoly), str(miss), str(extra), " ".join("p%d/L%d(+%d vs +%d %d/%d)" % b for b in badp[:8])))


def run_d1(packdir, out):
    import polish_carpack as pcp, polish_cars as pc
    from levfile import Lev
    from texpages import read_pages
    levs, dtl = pcp.d1_sources()
    rows = []
    for tag, ntag, cid, src, base in pcp.D1_LEVELS:
        lev = Lev.parse(levs[tag]); cm = lev.loadtime.get(28).data
        ti, pages = read_pages(lev)
        ents = pc._entries(cm)
        for m in range(10):
            fn = os.path.join(packdir, "d1_%s_m%02d.cpk" % (tag, m))
            if not os.path.exists(fn) or (tag, m) in pcp.D1_RETEX:
                continue
            pk = open(fn, "rb").read()
            clean = pc._model_bytes(cm, ents[m][0])
            op = polys(clean)
            player = m >= 5
            home = (lambda i, L: off_d1p(L)) if player else (lambda i, L: off_d1ai(L))
            lv = chunks(pk)["LVLR"]
            ctx = {"d1": (lambda i, L: off_d1p(L)) if (player or os.environ.get("AUDIT_RULE") != "ai") else (lambda i, L: off_d1ai(L)), "d2": (lambda lv_: lambda i, L: off_x(lv_[i] & 3, L) if i < 256 else 0)(lv)}
            compare("d1_%s_m%02d%s" % (tag, m, "" if player else " (AI model)"), pk, op,
                    lambda p: pages.get(p), lambda p, d: pages[p].cluts[d] if p in pages and d < len(pages[p].cluts) else None,
                    home, ctx, rows)
    write(out, rows)


def run_d2(packdir, out):
    import inputs, polish_cars as pc
    from levfile import Lev
    from texpages import read_pages
    from cityprofile import P
    import polish_carpack as pcp
    tag = pcp.CITIES[P.name][1]
    lev = Lev.parse(inputs.read(P.lev_day)); cm = lev.loadtime.get(28).data
    ti, pages = read_pages(lev)
    den = inputs.read(P.den)
    rows = []
    for m in range(13):
        fn = os.path.join(packdir, "d2_%s_m%02d.cpk" % (tag, m))
        if not os.path.exists(fn):
            continue
        pk = open(fn, "rb").read()
        clean, dmg, vmap, pmap = pc.fitted(cm, m, True)
        saved = pc.slot_map; pc.slot_map = lambda: {5: m}
        try:
            fits = {m: (vmap, pmap)}
            lv = pc.level_rows(den, fits, fits)
        finally:
            pc.slot_map = saved
        xr = lv[256 * len(pc.AI_SLOTS): 256 * len(pc.AI_SLOTS) + 256]
        op = polys(clean)
        lvlr = chunks(pk)["LVLR"]
        f = (lambda lv_: lambda i, L: off_x(lv_[i] & 3, L) if i < 256 else 0)
        compare("d2_%s_m%02d" % (tag, m), pk, op, lambda p: pages.get(p),
                lambda p, d: pages[p].cluts[d] if p in pages and d < len(pages[p].cluts) else None,
                f(xr), {"d1": f(lvlr), "d2": f(lvlr)}, rows)
    write(out, rows)


def write(out, rows):
    with open(out, "w") as fo:
        fo.write("pack\tctx\tchecks\tglitch\tmissing\tfirst bad (poly/level(pack +u vs home +u, mismatching samples))\n")
        for r in rows:
            fo.write("\t".join(r) + "\n")


if __name__ == "__main__":
    {"d1": run_d1, "d2": run_d2}[sys.argv[1]](sys.argv[2], sys.argv[3])

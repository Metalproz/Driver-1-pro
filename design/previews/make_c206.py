"""C206 (Design, 06.11.): Take-a-Ride selector pictures for all non-D1-original rows, deterministic.

    python make_c206.py [OUT_DIR]          (default design/previews/out)

Inputs (never shipped, read from the player's discs through chicago/inputs.py + psxiso.py):
  * Driver 2 loading screens DRIVER2/GFX/LOAD{CHIC,HAVA,VEGA,RIO}.TIM (8-bit TIM, CLUT at (0,511), image 160 hw x 512
    = 320 x 512 px, anamorphic: ShowLoadingScreen draws it as 2 sprites 256x256 = 512 x 256 on screen) -> CHICAGO, HAVANA, VEGAS, RIO
  * Driver 1 FRNT.B1/B2 + TPDATA.DAT + FECLUT.CLT: the Training screen's DESERT.TIM / GARAGE.TIM pictures -> DESERT, INTERVIEW
    (re-laid out from 184 to 228 rows), and LA2/SF2/MIAMI/NY2 for the contact sheet only
  * chicago/work/design_src/c206/newtown_user_ref.png (user's beta video frame): NEWTOWN, repainted
Recipe (ours): crop, posterise, frame, breakout masks, palette. Outputs: NAME.4bit / .clut / .png / _3x.png (+ contact sheet).
C206 8-bit (Infrastructure #38 06.11.): `--v6 --bpp 8 [OUT]` writes the cities / Newtown / the two covers as NAME.8bit (128 x 228
bytes) + a 256-entry .clut (Desert / Interview stay Driver 1's own 4-bit pictures); `--sheet-bpp` adds c206_sheet_bpp_3x.png
(4-bit vs 8-bit). Pure black is written as 0x8000 in every CLUT (0x0000 = transparent on the PS1).
"""
from __future__ import annotations
import math, struct, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageOps

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent.parent / "chicago"))
import make_previews as mp
import inputs, psxiso

W, H, B, TOPY = mp.W, mp.H, mp.BORDER, mp.TOP
IW = W - 2 * B                      # 120
SEPIA = [(255, 244, 222), (240, 224, 192), (224, 204, 168), (204, 182, 144), (184, 160, 122), (160, 136, 100),
         (136, 112, 80), (108, 86, 60), (80, 62, 42), (52, 38, 26), (26, 18, 12)]
GREY_PAL = list(mp.PALETTE)
SEPIA_PAL = [(0, 0, 0)] + SEPIA + [(216, 160, 8), (208, 152, 0), (144, 120, 72), (240, 208, 96)]
RED_PAL = GREY_PAL[:14] + [(184, 44, 32), (112, 22, 18)]          # Newtown: brown/hilite slots -> crane reds
LEVELS = np.array([mp.PALETTE[i][0] for i in range(1, 12)], np.float32)


# ---------------------------------------------------------------- shared helpers
def to_index(g: np.ndarray) -> np.ndarray:
    return (np.abs(g[..., None].astype(np.float32) - LEVELS[None, None, :]).argmin(-1) + 1).astype(np.uint8)


def save(idx: np.ndarray, pal, out: Path, name: str):
    h = idx.shape[0]
    rgb = np.array(pal, np.uint8)[idx]
    im = Image.fromarray(np.dstack([rgb, (idx != 0).astype(np.uint8) * 255]), "RGBA")
    im.save(out / (name + ".png"))
    im.resize((W * 3, h * 3), Image.Resampling.NEAREST).save(out / (name + "_3x.png"))
    if len(pal) > 16:                                   # C206 8-bit (Infrastructure #38): one byte per pixel + 256-entry CLUT
        (out / (name + ".8bit")).write_bytes(idx.astype(np.uint8).tobytes())
    else:
        (out / (name + ".4bit")).write_bytes((idx[:, 0::2] | (idx[:, 1::2] << 4)).astype(np.uint8).tobytes())
    (out / (name + ".clut")).write_bytes(clut_bytes(pal, 256 if len(pal) > 16 else 16))
    return im


def clut_bytes(pal, n) -> bytes:
    """15-bit CLUT; index 0 = transparent (0x0000). C206 fix (Infrastructure #38 06.11.): a picture colour that rounds to pure
    black would also be 0x0000 = TRANSPARENT on the PS1 GPU (probe 41: D1CITIES' / D2CITIES' black showed the menu's white map
    through Tanner) -> black with the STP bit (0x8000), drawn opaque by the quad (POLY_FT4 code 0x2C, not semi-transparent)."""
    out = []
    for i in range(n):
        r, g, b = pal[i] if i < len(pal) else (0, 0, 0)
        c = (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)
        out.append(0x8000 if (c == 0 and 0 < i < len(pal)) else c)
    return struct.pack("<%dH" % n, *out)


def block(src: Image.Image, box, w, h, gamma=0.8, contrast=1.35, sharp=60) -> np.ndarray:
    """crop box of a grey image, scale to w x h, tone: lifted shadows, autocontrast, unsharp."""
    c = src.crop(box).resize((w, h), Image.Resampling.LANCZOS)
    a = (np.asarray(c, np.float32) / 255.0) ** gamma
    c = Image.fromarray((a * 255).astype(np.uint8))
    c = ImageOps.autocontrast(c, cutoff=1)
    c = c.point(lambda v: int(max(0, min(255, (v - 128) * contrast + 128))))
    return np.asarray(c.filter(ImageFilter.UnsharpMask(1, sharp)))


def collage(top: np.ndarray, bottom: np.ndarray, top_h: int):
    """canvas L: top block rows 0..(TOPY+B+top_h) (the part above the frame is breakout room), a 2 px dark seam, bottom block."""
    canvas = np.full((H, W), 255, np.uint8)
    t = TOPY + B + top_h
    canvas[:t, B:B + IW] = top
    bh = H - B - (t + 2)
    canvas[t + 2:t + 2 + bh, B:B + IW] = bottom
    idx = to_index(canvas)
    idx[t:t + 2, :] = 11
    return idx, t, bh


def poly_mask(pts, S=4):
    im = Image.new("L", (W * S, H * S), 0)
    ImageDraw.Draw(im).polygon([(x * S, y * S) for x, y in pts], fill=255)
    return np.asarray(im.resize((W, H), Image.Resampling.LANCZOS)) > 110


def finish(idx, breakout=None, edge_only=True):
    """gold frame around idx, breakout pixels (bool mask) allowed outside the frame."""
    return mp.compose(idx, breakout)


# ---------------------------------------------------------------- Driver 2 loading screens
def load_screen(key: str) -> Image.Image:
    """LOADxxx.TIM -> grey 512x256 (the shape the game shows). Disc file + the 8-bit CLUT at (0,511)."""
    p = "DRIVER2/GFX/LOAD%s.TIM" % key
    for dk in ("d2_disc1", "d2_disc2"):
        dp = inputs.disc_path(dk, required=False)
        if not dp:
            continue
        with psxiso.Disc(dp) as d:
            if d.exists(p):
                b = d.get(p)
                break
    else:
        raise inputs.InputError("%s not on a registered Driver 2 disc" % p)
    cl = struct.unpack("<I", b[8:12])[0]
    pal = np.frombuffer(b[20:20 + 512], "<u2")
    o = 8 + cl
    w, h = struct.unpack("<HH", b[o + 8:o + 12])
    px = np.frombuffer(b[o + 12:o + 12 + w * 2 * h], np.uint8).reshape(h, w * 2)
    r, g, bl = ((pal & 31) << 3)[px], (((pal >> 5) & 31) << 3)[px], (((pal >> 10) & 31) << 3)[px]
    grey = (0.3 * r + 0.59 * g + 0.11 * bl).astype(np.uint8)
    return Image.fromarray(grey).filter(ImageFilter.GaussianBlur(0.7)).resize((512, 256), Image.Resampling.LANCZOS)


def line_mask(p0, p1, wid, S=4):
    im = Image.new("L", (W * S, H * S), 0)
    ImageDraw.Draw(im).line([(p0[0] * S, p0[1] * S), (p1[0] * S, p1[1] * S)], fill=255, width=int(wid * S))
    return np.asarray(im.resize((W, H), Image.Resampling.LANCZOS)) > 110



def sil_apply(idx, sil, limit_row):
    """cut-out sticker: dark outline + light fill, over the picture and above the frame"""
    inner = np.asarray(Image.fromarray(sil.astype(np.uint8) * 255).filter(ImageFilter.MinFilter(3))) > 0
    idx[sil] = 11
    idx[inner] = 3
    brk = sil.copy()
    brk[limit_row:, :] = False
    return brk


def sil_chicago():
    """Sears Tower (stepped tube bundle + two antennas) and a Hancock-like taper behind it"""
    S = 6
    im = Image.new("L", (W * S, H * S), 0)
    d = ImageDraw.Draw(im)
    def R(x0, y0, x1, y1):
        d.rectangle((x0 * S, y0 * S, x1 * S, y1 * S), fill=255)
    R(80, 20, 96, 56); R(84, 10, 92, 20); R(81, 28, 87, 56); R(89, 14, 95, 56)
    R(85, 4, 87, 10); R(90, 2, 92, 10)                       # twin antennas
    d.polygon([(100 * S, 64 * S), (103 * S, 14 * S), (111 * S, 14 * S), (114 * S, 64 * S)], fill=255)   # Hancock taper
    R(104, 6, 105, 14); R(109, 6, 110, 14)
    return np.asarray(im.resize((W, H), Image.Resampling.LANCZOS)) > 110


def sil_havana():
    import make_havana
    return make_havana.palm(W, H, 100, 8)


def sil_rio():
    import make_vegas_rio as v
    return v.ss_mask(W, H, lambda d, S: v.christ(d, S, cx=64, base=54, h=58))

# per city: (loading key, top box, top_h, bottom box, breakout builder). Boxes in 512x256 display coords below the logo.
def city(key, top_box, bot_box, top_h, brk, gamma=0.8, contrast=1.1):
    g = load_screen(key)
    top = block(g, top_box, IW, TOPY + B + top_h, gamma, contrast)
    bot = block(g, bot_box, IW, H - B - (TOPY + B + top_h) - 2, gamma, contrast)
    idx, t, bh = collage(top, bot, top_h)
    sil = brk()
    mask = sil_apply(idx, sil, TOPY + B + 6)
    return finish(idx, mask), idx, mask


def brk_chicago(idx):
    """the man's head (sunglasses) rises through the top edge: ellipse around the head, dark pixels only"""
    m = poly_mask([(30, 0), (100, 0), (100, 22), (30, 22)])
    m[TOPY + B:, :] = False
    return m & (idx > 6)


def brk_havana(idx):
    """pistol barrel (a light diagonal) rises past the top-right corner"""
    m = poly_mask([(14, 0), (70, 0), (70, 22), (14, 22)])
    m[TOPY + B:, :] = False
    return m & (idx > 6)


def brk_vegas(idx):
    """'Welcome to Fabulous Las Vegas' sign: the diamond top + star drawn over the photo, breaking the frame top"""
    return None


def brk_rio(idx):
    m = poly_mask([(22, 0), (64, 0), (64, 22), (22, 22)])
    m[TOPY + B:, :] = False
    return m & (idx > 6)


def vegas_sign(idx, out):
    """hand drawn sign top (the photo's own sign is hidden behind the logo): diamond plate, 'WELCOME', star, in sepia ramp"""
    S = 6
    im = Image.new("L", (W * S, H * S), 0)
    d = ImageDraw.Draw(im)
    cx, top = 70, 1
    d.polygon([((cx - 20) * S, (top + 24) * S), (cx * S, (top + 4) * S), ((cx + 20) * S, (top + 24) * S), (cx * S, (top + 44) * S)], fill=255)
    d.line([(cx * S, (top + 44) * S), (cx * S, (top + 66) * S)], fill=255, width=3 * S)           # pole
    # star on top
    pts = []
    for k in range(10):
        r = 7 if k % 2 == 0 else 3
        a = math.radians(-90 + 36 * k)
        pts.append(((cx + r * math.cos(a)) * S, (top + 4 + r * 0.5 * math.sin(a) - 2) * S))
    d.polygon(pts, fill=255)
    plate = np.asarray(im.resize((W, H), Image.Resampling.LANCZOS)) > 110
    return plate


def make_vegas(g=None):
    g = load_screen("VEGA")
    top = block(g, (345, 80, 465, 198), IW, TOPY + B + 100, 0.9, 1.1)      # sign face + figures, below the logo
    bot = block(g, (60, 98, 180, 198), IW, H - B - (TOPY + B + 100) - 2, 0.9, 1.1)
    idx, t, bh = collage(top, bot, 100)
    sign = vegas_sign(idx, None)
    # sign plate: light with dark outline, star as the highest point; goes over the frame top
    inner = np.asarray(Image.fromarray(sign.astype(np.uint8) * 255).filter(ImageFilter.MinFilter(5))) > 0
    idx[sign] = 11
    idx[inner] = 2
    # 'text' bars on the plate
    for yy, w2 in ((18, 11), (24, 9), (30, 6)):
        idx[yy, 70 - w2:70 + w2] = 8
    brk = sign.copy()
    brk[TOPY + B + 14:, :] = False
    return finish(idx, brk)


# ---------------------------------------------------------------- Driver 1 Training pictures / contact sheet refs
def d1_files():
    d = psxiso.Disc(inputs.disc_path("d1"))
    pages = []
    for b in ("B1", "B2", "B3"):
        t = d.get("DRIVER/FRNT/FRNT." + b)
        n = len(t) // 32768
        hdr = len(t) - n * 32768
        for k in range(n):
            pages.append(t[hdr + k * 32768:hdr + (k + 1) * 32768])
    clt = d.get("DRIVER/FRNT/FECLUT.CLT")
    d.close()
    return pages, clt


def d1_pic(pages, clt, page, xhw, h, clut):
    """cut a W x h 4-bit picture from a 256x256 page (x in halfwords, 4 px each) -> index array + 16 RGB."""
    a = np.frombuffer(pages[page], np.uint8).reshape(256, 128)
    px = np.empty((256, 256), np.uint8)
    px[:, 0::2], px[:, 1::2] = a & 15, a >> 4
    idx = px[0:h, xhw * 4:xhw * 4 + 128].copy()
    c = np.frombuffer(clt[4 + clut * 32:4 + clut * 32 + 32], "<u2")
    pal = [(int((v & 31) << 3), int(((v >> 5) & 31) << 3), int(((v >> 10) & 31) << 3)) for v in c]
    return idx, pal


# D1 Training pictures: where they live (TPDATA.DAT entries; page = position in FRNT.B1/B2/B3 order B1 0-6, B2 7-13, B3 14-18)
D1_PICS = {            # name: (page, x halfwords, rows, FECLUT index)
    "LA": (3, 0, 228, 17), "SF": (3, 32, 228, 33), "MIAMI": (5, 32, 232, 25), "NY": (5, 0, 232, 26),
    "DESERT": (2, 16, 184, 7), "INTERVIEW": (10, 32, 184, 16),
}


def relayout(idx, pal, rows=228):
    """184-row Training picture -> the 228-row selector quad: frame top/bottom kept 1:1, the middle stretched (nearest rows)."""
    h = idx.shape[0]
    keep = 22
    mid_src = h - 2 * keep
    mid_dst = rows - 2 * keep
    ys = np.concatenate([np.arange(keep), keep + (np.arange(mid_dst) * mid_src // mid_dst), np.arange(h - keep, h)])
    return idx[ys]


# ---------------------------------------------------------------- Newtown
def crane_mask():
    """red lattice crane / gantry (two leaning beams + zig-zag braces + cross chord), top-right, rising out of the frame top"""
    S = 6
    im = Image.new("L", (W * S, H * S), 0)
    d = ImageDraw.Draw(im)
    # beams: lean left going up
    def beam(x0, y0, x1, y1, wd):
        d.line([(x0 * S, y0 * S), (x1 * S, y1 * S)], fill=255, width=int(wd * S))
    bl0, bl1 = (92, 92), (84, -2)
    br0, br1 = (118, 92), (110, -2)
    beam(*bl0, *bl1, 3.2)
    beam(*br0, *br1, 3.2)
    n = 10
    for k in range(n):
        y_a = 92 - k * (94 / n)
        y_b = 92 - (k + 1) * (94 / n)
        xa_l = bl0[0] + (bl1[0] - bl0[0]) * (92 - y_a) / 94
        xa_r = br0[0] + (br1[0] - br0[0]) * (92 - y_a) / 94
        xb_l = bl0[0] + (bl1[0] - bl0[0]) * (92 - y_b) / 94
        xb_r = br0[0] + (br1[0] - br0[0]) * (92 - y_b) / 94
        if k % 2 == 0:
            beam(xa_l, y_a, xb_r, y_b, 2.0)
        else:
            beam(xa_r, y_a, xb_l, y_b, 2.0)
        beam(xa_l, y_a, xa_r, y_a, 1.4)
    # top jib to the right edge
    beam(84, 4, 127, 9, 2.4)
    return np.asarray(im.resize((W, H), Image.Resampling.LANCZOS)) > 100


def make_newtown():
    ref = Image.open(HERE.parent.parent / "chicago/work/design_src/c206/newtown_user_ref.png").convert("L")
    ref = ref.filter(ImageFilter.MedianFilter(3))
    top = block(ref, (90, 0, 300, 165), IW, TOPY + B + 80, 0.9, 1.4)
    bot = block(ref, (150, 128, 310, 276), IW, H - B - (TOPY + B + 80) - 2, 0.8, 1.35)
    idx, t, bh = collage(top, bot, 80)
    cm = crane_mask()
    cm[t - 8:, :] = False
    shade = np.asarray(Image.fromarray(cm.astype(np.uint8) * 255).filter(ImageFilter.MinFilter(3))) > 0
    brk = cm.copy()
    out = finish(idx, brk)
    # crane drawn after the frame: dark red outline, brighter red core, over frame border
    out[cm] = 15
    out[shade] = 14
    # frame top edge over the crane stays gold except where the crane crosses
    return out, idx


def refs_clean(out: Path):
    """4x cleaned-up version of the user's frame (for reference / manual review)."""
    ref = Image.open(HERE.parent.parent / "chicago/work/design_src/c206/newtown_user_ref.png").convert("RGB")
    big = ref.filter(ImageFilter.MedianFilter(3)).resize((ref.width * 4, ref.height * 4), Image.Resampling.LANCZOS)
    big = ImageOps.autocontrast(big, cutoff=0.5).filter(ImageFilter.UnsharpMask(3, 90, 2))
    big.save(out / "NEWTOWN_clean_ref_4x.png")


# ---------------------------------------------------------------- main
def sheet(out: Path, items, d1):
    """items: ordered [(name, idx, pal)] -> all at 3x on one sheet, plus the menu mockup."""
    cw = W * 3 + 16
    img = Image.new("RGB", (cw * len(items) + 16, 232 * 3 + 40), (46, 50, 62))
    dr = ImageDraw.Draw(img)
    for i, (n, idx, pal) in enumerate(items):
        rgb = np.array(pal, np.uint8)[idx]
        im = Image.fromarray(np.dstack([rgb, (idx != 0).astype(np.uint8) * 255]), "RGBA").resize((W * 3, idx.shape[0] * 3), Image.Resampling.NEAREST)
        img.paste(im, (16 + i * cw, 28), im)
        dr.text((16 + i * cw, 8), n, fill=(230, 230, 230))
    img.save(out / "c206_sheet_3x.png")
    menu = HERE.parent.parent / "chicago/work/design_src/menu_page2.png"
    if menu.exists():
        m = Image.open(menu).convert("RGBA")
        for n, idx, pal in items:
            if n in ("CHICAGO",):
                rgb = np.array(pal, np.uint8)[idx]
                im = Image.fromarray(np.dstack([rgb, (idx != 0).astype(np.uint8) * 255]), "RGBA")
                m.paste(im, (160, 190), im)
        m.save(out / "mockup_c206_chicago.png")


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE / "out"
    out.mkdir(parents=True, exist_ok=True)
    res = {}
    # Chicago: sunglasses man (head through the frame top) over the top; the L / street figures below
    res["CHICAGO"] = city("CHIC", (205, 72, 325, 190), (340, 98, 460, 198), 100, sil_chicago, 0.9, 1.1)[0]
    res["HAVANA"] = city("HAVA", (255, 72, 375, 190), (130, 98, 250, 198), 100, sil_havana, 0.9, 1.1)[0]
    res["VEGAS"] = make_vegas()
    res["RIO"] = city("RIO", (300, 72, 420, 190), (170, 98, 290, 198), 100, sil_rio, 0.9, 1.1)[0]
    for n, a in res.items():
        save(a, SEPIA_PAL, out, n)
    nt, _ = make_newtown()
    save(nt, RED_PAL, out, "NEWTOWN")
    refs_clean(out)
    pages, clt = d1_files()
    d1 = {}
    for n, (pg, x, h, cl) in D1_PICS.items():
        idx, pal = d1_pic(pages, clt, pg, x, h, cl)
        d1[n] = (idx, pal)
    for n in ("DESERT", "INTERVIEW"):
        idx, pal = d1[n]
        save(relayout(idx, pal), pal, out, n)
        # the unmodified Training picture (for the 'as is' option), 184 rows
        save(idx, pal, out, n + "_asis184")
    order = [("MIAMI", None), ("SF", None), ("LA", None), ("NY", None), ("NEWTOWN", "n"), ("INTERVIEW", "r"), ("DESERT", "r"),
             ("CHICAGO", "s"), ("HAVANA", "s"), ("VEGAS", "s"), ("RIO", "s")]
    items = []
    for n, kind in order:
        if kind is None:
            items.append((n, d1[n][0], d1[n][1]))
        elif kind == "n":
            items.append((n, nt, RED_PAL))
        elif kind == "r":
            items.append((n, relayout(d1[n][0], d1[n][1]), d1[n][1]))
        else:
            items.append((n, res[n], SEPIA_PAL))
    sheet(out, items, d1)
    print("written to", out)


# =============================================================== v2 (Strategy review 06.11.): city backgrounds, real breakouts
TOPY = 36                     # more room above the frame for the breaking element (D1's NY crown / SF tower rise far above)
mp.TOP = TOPY


def pano(n: int) -> Image.Image:
    """D2 sky panorama n (disc: DRIVER2/DATA/SKYn.RAW, segment 0 = day) as grey 512x252"""
    import polish_sky
    polish_sky.RAW = str(inputs.path("d2_SKY%d.RAW" % n))
    return polish_sky._panorama(0).convert("L")


def crop_pad(im: Image.Image, box):
    """crop that replicates edge pixels outside the image (box may start above / extend below)"""
    a = np.asarray(im)
    x0, y0, x1, y1 = box
    ys = np.clip(np.arange(y0, y1), 0, a.shape[0] - 1)
    xs = np.clip(np.arange(x0, x1), 0, a.shape[1] - 1)
    return Image.fromarray(a[np.ix_(ys, xs)])


def _f(m, n, op):
    return np.asarray(Image.fromarray(m.astype(np.uint8) * 255).filter(op(n))) > 0


def shade(sil: np.ndarray, base=7, light=3, dark=11):
    """posterised shading for a hand-drawn silhouette: dark outline, light rim on the upper-left edge, mid fill banded diagonally"""
    e1 = _f(sil, 3, ImageFilter.MinFilter)
    e2 = _f(sil, 5, ImageFilter.MinFilter)
    out = np.zeros(sil.shape, np.uint8)
    cols = np.arange(sil.shape[1])[None, :]
    rws = np.arange(sil.shape[0])[:, None]
    body = np.clip(base - 2 + ((cols + rws) // 14 % 3), 3, 10).astype(np.uint8)
    out[sil] = dark
    out[e1] = body[e1]
    hl = e1 & ~np.roll(np.roll(e2, 1, 0), 1, 1)
    out[hl] = light
    return out


def hug(out, m):
    """gold outline hugging a breakout silhouette m (2 px ring outside it)"""
    r1, r2 = _f(m, 3, ImageFilter.MaxFilter), _f(m, 5, ImageFilter.MaxFilter)
    out[r2 & ~r1 & (out == 0)] = 13
    out[r1 & ~m & (out == 0)] = 12
    return out


def finish_city(idx, m):
    return hug(mp.compose(idx, m), m)


def clean(m):
    return _f(_f(m, 3, ImageFilter.MinFilter), 3, ImageFilter.MaxFilter)


def sil_sign():
    """Welcome to Fabulous Las Vegas sign: diamond plate, star on top, pole"""
    S = 6
    im = Image.new("L", (W * S, H * S), 0)
    d = ImageDraw.Draw(im)
    cx, top = 66, 2
    d.polygon([((cx - 30) * S, (top + 36) * S), (cx * S, (top + 8) * S), ((cx + 30) * S, (top + 36) * S), (cx * S, (top + 64) * S)], fill=255)
    d.rectangle(((cx - 2) * S, (top + 60) * S, (cx + 2) * S, (top + 92) * S), fill=255)
    pts = []
    for k in range(10):
        r = 9 if k % 2 == 0 else 4
        a = math.radians(-90 + 36 * k)
        pts.append(((cx + r * math.cos(a)) * S, (top + 4 + r * math.sin(a)) * S))
    d.polygon(pts, fill=255)
    return np.asarray(im.resize((W, H), Image.Resampling.LANCZOS)) > 110


def sign_face(idx, sil):
    plate = _f(sil, 9, ImageFilter.MinFilter)
    plate[TOPY + B + 40:, :] = False
    idx[plate] = 2
    cx = 66
    for yy, hw in ((22, 8), (28, 12), (34, 15), (40, 12)):
        idx[yy:yy + 2, cx - hw:cx + hw] = 9


def sil_palm():
    import make_havana
    return make_havana.palm(W, H, 92, 16, S=6)


def sil_corcovado():
    """Corcovado: a smooth rocky peak with Christ the Redeemer on the summit (hand drawn, shaded by shade())"""
    import make_vegas_rio as v
    S = 6
    im = Image.new("L", (W * S, H * S), 0)
    d = ImageDraw.Draw(im)
    pts = [(-4, 119), (-4, 100), (30, 66), (52, 46), (66, 36), (74, 31), (84, 31), (92, 38), (106, 54), (132, 78), (132, 119)]
    d.polygon([(x * S, y * S) for x, y in pts], fill=255)
    m = np.asarray(im.resize((W, H), Image.Resampling.LANCZOS)) > 110
    c = v.ss_mask(W, H, lambda dd, SS: v.christ(dd, SS, cx=79, base=33, h=34))
    return m | c


def sil_christ():
    import make_vegas_rio as v
    return v.ss_mask(W, H, lambda d, S: v.christ(d, S, cx=84, base=34, h=44))


def city2(name):
    t_h = 80
    if name == "CHICAGO":
        t_h = 52
        bh_rows = H - B - (TOPY + B + t_h) - 2
        top = block(crop_pad(pano(0), (128, 171, 228, 252)), (0, 0, 100, 81), IW, TOPY + B + t_h, 1.0, 1.25, 50)
        bot = block(load_screen("CHIC"), (352, 96, 462, 198), IW, bh_rows, 0.9, 1.1)
        idx, t, bh = collage(top, bot, t_h)
        pm = poly_mask([(40, 0), (84, 0), (84, TOPY + B), (40, TOPY + B)])
        pm[TOPY + B:, :] = False
        m = clean(pm & (idx >= 4) & (np.arange(H)[:, None] < TOPY + B))
        return finish_city(idx, m)
    if name == "HAVANA":
        t_h = 52
        bh_rows = H - B - (TOPY + B + t_h) - 2
        top = block(crop_pad(pano(1), (330, 160, 460, 252)), (0, 0, 130, 92), IW, TOPY + B + t_h, 1.0, 1.3, 50)
        bot = block(load_screen("HAVA"), (125, 96, 235, 198), IW, bh_rows, 0.9, 1.1)
        idx, t, bh = collage(top, bot, t_h)
        sil = sil_palm()
        sh = shade(sil, 7)
        idx[sil] = sh[sil]
        m = sil.copy(); m[TOPY + B + 2:, :] = False
        return finish_city(idx, m)
    if name == "VEGAS":
        t_h = 70
        bh_rows = H - B - (TOPY + B + t_h) - 2
        top = block(load_screen("VEGA"), (330, 92, 490, 200), IW, TOPY + B + t_h, 0.9, 1.1)
        bot = block(load_screen("VEGA"), (395, 118, 490, 198), IW, bh_rows, 0.9, 1.1)
        idx, t, bh = collage(top, bot, t_h)
        sil = sil_sign()
        sh = shade(sil, 6)
        idx[sil] = sh[sil]
        sign_face(idx, sil)
        m = sil.copy(); m[TOPY + B + 2:, :] = False
        return finish_city(idx, m)
    if name == "RIO":
        bh_rows = H - B - (TOPY + B + t_h) - 2
        t_h = 55
        bh_rows = H - B - (TOPY + B + t_h) - 2
        top = block(crop_pad(pano(3), (150, 77, 270, 172)), (0, 0, 120, 95), IW, TOPY + B + t_h, 1.0, 1.3, 50)
        bot = block(load_screen("RIO"), (360, 90, 460, 198), IW, bh_rows, 0.9, 1.1)
        idx, t, bh = collage(top, bot, t_h)
        # the real mountain (SKY3.RAW) rises through the frame top; Christ the Redeemer stands on its highest point
        above = np.zeros((H, W), bool)
        above[:TOPY + B, B:B + IW] = True
        dark = clean(above & (idx >= 7))
        ys, xs = np.nonzero(dark)
        y0 = ys.min(); px = int(xs[ys <= y0 + 2].mean())
        import make_vegas_rio as v
        sil = v.ss_mask(W, H, lambda d, S: v.christ(d, S, cx=px, base=y0 + 4, h=y0 + 6 if y0 + 6 > 20 else 20))
        sh = shade(sil, 4, 2, 11)
        idx[sil] = sh[sil]
        m = dark | (sil & (np.arange(H)[:, None] < TOPY + B + 2))
        return finish_city(idx, m)


def newtown2():
    ref = Image.open(HERE.parent.parent / "chicago/work/design_src/c206/newtown_user_ref.png").convert("L").filter(ImageFilter.MedianFilter(3))
    top = block(ref, (90, 0, 300, 158), IW, TOPY + B + 50, 0.9, 1.4)
    bot = block(ref, (150, 122, 290, 276), IW, H - B - (TOPY + B + 50) - 2, 0.8, 1.35)
    idx, t, bh = collage(top, bot, 50)
    cm = crane_mask()
    cm[t - 6:, :] = False
    out = mp.compose(idx, cm)
    edge = _f(cm, 3, ImageFilter.MinFilter)
    out[cm] = 15
    out[edge] = 14
    return hug(out, cm), idx


def main2():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE / "out"
    out.mkdir(parents=True, exist_ok=True)
    res = {}
    for n in ("CHICAGO", "HAVANA", "VEGAS", "RIO"):
        res[n] = city2(n)
        save(res[n], SEPIA_PAL, out, n)
    nt, _ = newtown2()
    save(nt, RED_PAL, out, "NEWTOWN")
    refs_clean(out)
    pages, clt = d1_files()
    d1 = {n: d1_pic(pages, clt, *v_) for n, v_ in D1_PICS.items()}
    for n in ("DESERT", "INTERVIEW"):
        idx, pal = d1[n]
        save(relayout(idx, pal), pal, out, n)
        save(idx, pal, out, n + "_asis184")
    order = [("MIAMI", 0), ("SF", 0), ("LA", 0), ("NY", 0), ("NEWTOWN", 1), ("INTERVIEW", 2), ("DESERT", 2), ("CHICAGO", 3), ("HAVANA", 3), ("VEGAS", 3), ("RIO", 3)]
    items = []
    for n, k in order:
        if k == 0: items.append((n, d1[n][0], d1[n][1]))
        elif k == 1: items.append((n, nt, RED_PAL))
        elif k == 2: items.append((n, relayout(d1[n][0], d1[n][1]), d1[n][1]))
        else: items.append((n, res[n], SEPIA_PAL))
    sheet(out, items, d1)
    (out / "c206_sheet_3x.png").replace(out / "c206_sheet_v3_3x.png")
    print("written to", out)


# =============================================================== v4 (06.11., after the user's probe 39 review)
# Less touched up: a plain crop of the real loading screen (zoomed OUT: the full 256-row height of the 512x256 screen where
# it fits), tone = levels + a small gamma lift only, a proper 13-colour k-means palette (+ gold frame), no repainted
# breakouts. Same names / formats as v3 plus D1CITIES + D2CITIES for the two page-switch rows.
V4_FRAME = [(208, 152, 0), (160, 110, 0)]        # palette index 1 = frame gold (D1's own (208,152,0)), 2 = rim
INH = H - 2 * B - TOPY                            # inner window 120 x 184
ASPECT = IW / INH
LUMA = np.array([0.30, 0.59, 0.11], np.float32)
WGT = np.array([2.0, 2.4, 1.6], np.float32)


def tim_rgb(path: str, discs) -> Image.Image:
    """8-bit TIM from the first disc that has it -> RGB at native size (320 x 512 for the loading screens)."""
    for dk in discs:
        dp = inputs.disc_path(dk, required=False)
        if not dp:
            continue
        with psxiso.Disc(dp) as d:
            if d.exists(path):
                b = d.get(path)
                break
    else:
        raise inputs.InputError("%s not on a registered disc" % path)
    cl = struct.unpack("<I", b[8:12])[0]
    pal = np.frombuffer(b[20:8 + cl], "<u2")
    o = 8 + cl
    w, h = struct.unpack("<HH", b[o + 8:o + 12])
    px = np.frombuffer(b[o + 12:o + 12 + w * 2 * h], np.uint8).reshape(h, w * 2)
    rgb = np.stack([((pal & 31) << 3)[px], (((pal >> 5) & 31) << 3)[px], (((pal >> 10) & 31) << 3)[px]], -1).astype(np.uint8)
    return Image.fromarray(rgb)


def v4_inpaint(im: Image.Image, rects, thr=14):
    """remove the 'Is Loading' text / progress bar: only the pixels that differ from their surroundings (the letter and bar
    strokes) inside rects (512x256 display coordinates) are inpainted at native size; the rest of the picture is untouched."""
    import cv2
    a = np.asarray(im).copy()
    sx, sy = a.shape[1] / 512.0, a.shape[0] / 256.0
    g = cv2.cvtColor(a, cv2.COLOR_RGB2GRAY)
    diff = np.abs(g.astype(np.int16) - cv2.medianBlur(g, 21).astype(np.int16)) > thr
    m = np.zeros(a.shape[:2], np.uint8)
    for x0, y0, x1, y1 in rects:
        r = np.zeros_like(m)
        r[int(y0 * sy):int(y1 * sy), int(x0 * sx):int(x1 * sx)] = 1
        m |= (r & diff).astype(np.uint8) * 255
    m = cv2.dilate(m, np.ones((3, 3), np.uint8), iterations=2)
    return Image.fromarray(cv2.inpaint(a, m, 4, cv2.INPAINT_TELEA))


def v4_crop(im: Image.Image, box, dw=512.0, dh=256.0) -> np.ndarray:
    """box in (dw x dh) display coordinates -> IW x INH RGB float array; resampled straight from the native pixels."""
    sx, sy = im.width / dw, im.height / dh
    c = im.crop((round(box[0] * sx), round(box[1] * sy), round(box[2] * sx), round(box[3] * sy)))
    return np.asarray(c.resize((IW, INH), Image.Resampling.LANCZOS), np.float32)


def v4_tone(a: np.ndarray, lo=0.5, hi=99.0, gamma=0.75, sat=1.0) -> np.ndarray:
    """levels on the luminance (same scale on all channels, so the colours stay) + a small gamma lift."""
    y = a @ LUMA
    l, h = np.percentile(y, [lo, hi])
    a = np.clip((a - l) / max(h - l, 1.0), 0, 1) ** gamma * 255.0
    if sat != 1.0:
        g = (a @ LUMA)[..., None]
        a = np.clip(g + (a - g) * sat, 0, 255)
    return a


def v4_palette(a: np.ndarray, k=13, iters=14) -> np.ndarray:
    """k-means palette on the picture pixels, seeded evenly along the luminance so the pure dark and the highlights survive."""
    px = a.reshape(-1, 3)
    rng = np.random.default_rng(1)
    sub = px[rng.choice(len(px), min(len(px), 12000), replace=False)]
    order = np.argsort(sub @ LUMA)
    cen = sub[order[(np.linspace(0.02, 0.98, k) * (len(sub) - 1)).astype(int)]].copy()
    for _ in range(iters):
        lab = (((sub[:, None, :] - cen[None]) * WGT) ** 2).sum(-1).argmin(1)
        for i in range(k):
            if (lab == i).any():
                cen[i] = sub[lab == i].mean(0)
    return np.clip(cen[np.argsort(cen @ LUMA)], 0, 255)


BAYER4 = (np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], np.float32) + 0.5) / 16.0 - 0.5


def v4_map(a: np.ndarray, pal: np.ndarray, dither=0.0) -> np.ndarray:
    """nearest palette entry (optional 4x4 ordered dither, strength = grey levels) -> indices 0..k-1"""
    if dither:
        t = np.tile(BAYER4, (a.shape[0] // 4 + 1, a.shape[1] // 4 + 1))[:a.shape[0], :a.shape[1]]
        a = a + t[..., None] * dither
    return (((a[:, :, None, :] - pal[None, None]) * WGT) ** 2).sum(-1).argmin(-1).astype(np.uint8)


def v4_frame(pic_idx: np.ndarray) -> np.ndarray:
    """(INH x IW) picture indices 0..12 -> 228x128 picture: 1 = frame gold, 2 = rim, 3..15 = the 13 picture colours."""
    inside, outer, rim = mp.frame_masks()
    out = np.zeros((H, W), np.uint8)
    out[outer] = 1
    out[rim] = 2
    full = np.zeros((H, W), np.uint8)
    full[TOPY + B:TOPY + B + INH, B:B + IW] = pic_idx + 3
    inner_line = inside & ~np.roll(inside, 1, 0) | inside & ~np.roll(inside, -1, 0) | inside & ~np.roll(inside, 1, 1) | inside & ~np.roll(inside, -1, 1)
    out[inside] = full[inside]
    out[inner_line] = 3                               # darkest picture colour = D1's dark inner line
    return out


def v8_palette(a: np.ndarray, k=253, iters=6) -> np.ndarray:
    """C206 8-bit (Infrastructure #38 06.11.): up to k colours for the picture, from the 15-bit colours the PS1 can show:
    median cut on the 5-bit-rounded picture, then a few weighted k-means rounds over all pixels; sorted by luminance (index 0
    of the result = the darkest = the frame's inner line, as the 4-bit path)."""
    q5 = (np.clip(np.round(a / 8.0), 0, 31) * 8).astype(np.uint8)
    uniq = np.unique(q5.reshape(-1, 3), axis=0).astype(np.float32)
    if len(uniq) <= k:                                    # every colour fits: exact
        return uniq[np.argsort(uniq @ LUMA)]
    mc = Image.fromarray(q5).quantize(colors=k, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    cen = np.array(mc.getpalette()[:3 * k], np.float32).reshape(-1, 3)
    px = a.reshape(-1, 3)
    for _ in range(iters):
        lab = np.concatenate([(((px[i:i + 4096, None, :] - cen[None]) * WGT) ** 2).sum(-1).argmin(1) for i in range(0, len(px), 4096)])
        cnt = np.bincount(lab, minlength=len(cen))
        for c in range(3):
            s = np.bincount(lab, weights=px[:, c], minlength=len(cen))
            cen[:, c] = np.where(cnt > 0, s / np.maximum(cnt, 1), cen[:, c])
    return np.clip(cen[np.argsort(cen @ LUMA)], 0, 255)


def v8_map(a: np.ndarray, pal: np.ndarray) -> np.ndarray:
    px = a.reshape(-1, 3)
    lab = np.concatenate([(((px[i:i + 4096, None, :] - pal[None]) * WGT) ** 2).sum(-1).argmin(1) for i in range(0, len(px), 4096)])
    return lab.reshape(a.shape[:2]).astype(np.uint8)


BPP = 4                                                  # main6 --bpp 8: the selector pictures as 8-bit (C206, Infrastructure #38)


def v4_pack(a: np.ndarray, k=13, dither=0.0):
    if BPP == 8:                                          # 3 + 253: transparent, gold, rim, then the picture's own colours
        pal = v8_palette(a, 253)
        q = [tuple(int(min(248, round(v / 8) * 8)) for v in c) for c in pal]
        return v4_frame(v8_map(a, np.array(q, np.float32))), [(0, 0, 0)] + V4_FRAME + q   # mapped to the colours the PS1 shows
    pal = v4_palette(a, k)
    q = [tuple(int(min(248, round(v / 8) * 8)) for v in c) for c in pal]
    return v4_frame(v4_map(a, pal, dither)), [(0, 0, 0)] + V4_FRAME + q


def v4_make(im: Image.Image, box, inpaint=(), tone=None, k=13, dither=9.0):
    """-> (228x128 index picture, 16-entry palette): crop + tone + palette + frame"""
    if inpaint:
        im = v4_inpaint(im, inpaint)
    return v4_pack(v4_tone(v4_crop(im, box), **(tone or {})), k, dither)


# crops (display coordinates 512x256, 120:184 aspect; full height 256 -> 167 wide). Zoomed OUT = the whole height of the screen.
LOADTEXT = [(268, 192, 512, 240)]
V4_CITIES = {
    "CHICAGO": ("CHIC", (188, 0, 355, 256)),
    "HAVANA": ("HAVA", (255, 0, 422, 256)),
    "VEGAS": ("VEGA", (300, 0, 467, 256)),
    "RIO": ("RIO", (140, 0, 307, 256)),
}


def v4_newtown(dither=9.0):
    """the user's frame (456 x 278): the full height, a 181-wide column around the car, median 3 only; no crane repaint"""
    ref = Image.open(HERE.parent.parent / "chicago/work/design_src/c206/newtown_user_ref.png").convert("RGB").filter(ImageFilter.MedianFilter(3))
    x0 = 140
    a = v4_crop(ref, (x0, 6, x0 + 262 * ASPECT, 268), ref.width, ref.height)
    return v4_pack(v4_tone(a), 13, dither)


def v4_pages():
    """the two page-switch rows: D1 cities = Driver 1's own MLOAD loading / cover screen (silhouette + purple car);
    D2 cities = Driver 2's FELOAD loading screen (faces)."""
    m = tim_rgb("DRIVER/GFX/MLOAD.TIM", ("d1",))
    f = tim_rgb("DRIVER2/GFX/FELOAD.TIM", ("d2_disc1", "d2_disc2"))
    m = v4_inpaint(m, [(30, 205, 512, 256)])
    return {"D1CITIES": v4_make(m, (190, 4, 190 + ASPECT * 209, 213), tone=dict(gamma=1.0)),
            "D2CITIES": v4_make(f, (212, 0, 212 + ASPECT * 256, 256), inpaint=LOADTEXT)}


def sheet4(out: Path, rows, name="c206_sheet_v4_3x.png"):
    """rows: list of rows, each [(name, idx, pal)] -> one sheet at 3x"""
    cw = W * 3 + 16
    rh = 232 * 3 + 40
    img = Image.new("RGB", (cw * max(len(r) for r in rows) + 16, rh * len(rows)), (46, 50, 62))
    dr = ImageDraw.Draw(img)
    for ri, items in enumerate(rows):
        for i, (nm, idx, pal) in enumerate(items):
            rgb = np.array(pal, np.uint8)[idx]
            im = Image.fromarray(np.dstack([rgb, (idx != 0).astype(np.uint8) * 255]), "RGBA").resize((W * 3, idx.shape[0] * 3), Image.Resampling.NEAREST)
            y = ri * rh + 28
            img.paste(im, (16 + i * cw, y), im)
            dr.text((16 + i * cw, y - 20), nm, fill=(230, 230, 230))
    img.save(out / name)


def main4():
    # arg = output dir (the package's temp dir); default: pictures in out/v4/, the sheet in out/ (v3 files stay untouched)
    given = len(sys.argv) > 1 and not sys.argv[-1].startswith("--")
    out = Path(sys.argv[-1]) if given else HERE / "out" / "v4"
    out.mkdir(parents=True, exist_ok=True)
    res = {}
    for n, (key, box) in V4_CITIES.items():
        res[n] = v4_make(tim_rgb("DRIVER2/GFX/LOAD%s.TIM" % key, ("d2_disc1", "d2_disc2")), box, inpaint=LOADTEXT)
    res["NEWTOWN"] = v4_newtown()
    res.update(v4_pages())
    for n, (idx, pal) in res.items():
        save(idx, pal, out, n)
    pages, clt = d1_files()
    d1 = {n: d1_pic(pages, clt, *v_) for n, v_ in D1_PICS.items()}
    for n in ("DESERT", "INTERVIEW"):
        idx, pal = d1[n]
        save(relayout(idx, pal), pal, out, n)
        save(idx, pal, out, n + "_asis184")
    row1 = [(n, d1[n][0], d1[n][1]) for n in ("MIAMI", "SF", "LA", "NY")]
    row1 += [(n, relayout(d1[n][0], d1[n][1]), d1[n][1]) for n in ("DESERT", "INTERVIEW")]
    row2 = [(n, res[n][0], res[n][1]) for n in ("CHICAGO", "HAVANA", "VEGAS", "RIO", "NEWTOWN", "D1CITIES", "D2CITIES")]
    sheet4(out if given else HERE / "out", [row1, row2])
    print("v4 written to", out)


# =============================================================== v5 (06.11., after Strategy's review of v4)
# The city must read as the city: a window of the loading screen BELOW the DRIVER 2 logo (no cut letters), placed where the
# screen shows the most city and the fewest faces. Window = 101.7 x 156 display px (y 100..256), i.e. 1.18x at most.
# The two page rows keep their cover whole: the logo as a separate band on top, the figure / faces scene below it.
V5_Y0 = 100
V5_H = 256 - V5_Y0
V5_W = V5_H * ASPECT
V5_CITIES = {                  # key, window left edge (512x256 display coordinates), skyline strip (sky panorama n, crop box) or None
    "CHICAGO": ("CHIC", 360, (0, (150, 190, 300, 252))),
    "HAVANA": ("HAVA", 20, (1, (330, 198, 460, 252))),
    "VEGAS": ("VEGA", 314, (2, (150, 190, 300, 252))),
    "RIO": ("RIO", 360, (3, (150, 100, 270, 150))),
}
LOGOBAND = 22                  # rows of the logo band in the page-row pictures
SEAM = 2


def v5_box(x0):
    return (x0, V5_Y0, x0 + V5_W, 256)


def v5_cover(logo_im, logo_box, scene_arr):
    """page-row picture: logo band (whole logo, width-fit) + 2 seam rows + scene (INH - LOGOBAND - SEAM rows, IW wide) as an RGB array"""
    sx, sy = logo_im.width / 512.0, logo_im.height / 256.0
    lg = logo_im.crop((round(logo_box[0] * sx), round(logo_box[1] * sy), round(logo_box[2] * sx), round(logo_box[3] * sy)))
    lw, lh = IW - 6, LOGOBAND - 2                      # the rounded frame corners must not clip the logo
    import cv2
    small = cv2.resize(np.asarray(lg), (lw, lh), interpolation=cv2.INTER_AREA).astype(np.float32)   # area average: no ringing on 4-5x shrink
    a = np.zeros((INH, IW, 3), np.float32)
    a[:LOGOBAND] = small[:, :1].mean((0, 1))              # band background = the logo crop's own edge colour
    a[1:1 + lh, 3:3 + lw] = small
    a[LOGOBAND + SEAM:] = scene_arr
    return a


def v5_scene(im, boxes, rows, used=None):
    """scene = the vertical stack of boxes (512x256 display coords, same x range) resampled to IW x `used` rows (default all);
    if used < rows the last row is repeated downwards (extends the cover's own dark / white background)"""
    used = used or rows
    sx, sy = im.width / 512.0, im.height / 256.0
    parts = [im.crop((round(b[0] * sx), round(b[1] * sy), round(b[2] * sx), round(b[3] * sy))) for b in boxes]
    h = sum(p.height for p in parts)
    st = Image.new("RGB", (parts[0].width, h))
    y = 0
    for p in parts:
        st.paste(p, (0, y)); y += p.height
    a = np.asarray(st.resize((IW, used), Image.Resampling.LANCZOS), np.float32)
    return np.concatenate([a, np.repeat(a[-1:], rows - used, 0)], 0) if used < rows else a


def v5_pack_cover(a, tone):
    a = v4_tone(a, **tone)
    idx, pal = v4_pack(a, 13, 0.0)
    r0 = TOPY + B + LOGOBAND
    idx[r0:r0 + SEAM, B:B + IW] = 3
    return idx, pal


def v5_pages():
    """D1CITIES: D1's own MLOAD cover art, D2CITIES: D2's FELOAD loading screen. Whole logo on top, scene below."""
    rows = INH - LOGOBAND - SEAM
    m = tim_rgb("DRIVER/GFX/MLOAD.TIM", ("d1",))
    m = v4_inpaint(m, [(30, 205, 512, 256)])
    # figure: the shoulders above the logo + the car below it (the logo-covered torso is skipped); 100 display px wide
    fx0 = 210
    fw = 100                                            # 1.2x: the cover is flat graphic art, it takes the scale
    top_h, car_end = 50, 212                            # shoulders y 8..58, car y 142..212 (the bar below is left out)
    used = round((top_h + car_end - 142) * IW / fw)
    sc = v5_scene(m, [(fx0, 8, fx0 + fw, 8 + top_h), (fx0, 142, fx0 + fw, car_end)], rows, used)
    d1 = v5_pack_cover(v5_cover(m, (8, 56, 502, 144), sc), dict(gamma=1.0, lo=0.2, hi=99.8))
    f = tim_rgb("DRIVER2/GFX/FELOAD.TIM", ("d2_disc1", "d2_disc2"))
    f = v4_inpaint(f, LOADTEXT)
    fh2 = 256 - 100
    fw2 = fh2 * IW / rows
    fx = 222
    sc2 = v5_scene(f, [(fx, 100, fx + fw2, 256)], rows)
    d2 = v5_pack_cover(v5_cover(f, (22, 26, 486, 112), sc2), dict(gamma=0.8, hi=99.5))
    return {"D1CITIES": d1, "D2CITIES": d2}


# ------------------------------------------------- C206 full covers (Infrastructure #45 07.11., user review of probe 42)
# 'the Driver 1 / Driver 2 cities previews look very stretched and zoomed in: show the full picture, not a chunk'. Cause of the
# stretch: v4 / v5 cropped in 512 x 256 'display' coordinates, but Driver 1 shows MLOAD at 320 x 480 interlaced (NOTES S1/S2) and
# Driver 2 shows FELOAD at 320 x 512 (REDRIVER2 loadview.c SetupDefDispEnv 320 x 512), and the Take a Ride frontend runs at
# 320 x 470 interlaced (gpu_state; LA's quad 128 x 228 at 1:1). Same pixel shape on all three -> a picture pixel = a source pixel
# scaled the SAME in x and y (v5: x 1.64, y 0.51 = about 3x too wide). v7: the whole visible screen, one uniform area-average
# scale into the 120 x 184 window, the band that is left filled from the picture's own edge (no stretch, no crop).
# Package switch CHI_C206_COVERS: 'full' = v7 (default since its tests passed, runner c213_menu round 2; D2 = the user's red box
# cover, Strategy 07.11.), 'feload' = v7 with D2's FELOAD screen, 'v5' = probe 42's.
def v7_fit(a: np.ndarray) -> np.ndarray:
    """RGB float (h, w) -> IW x INH: uniform scale (area average) to fit, centred, the band = the edge rows / columns repeated
    and softened (the picture's own background continues)"""
    import cv2
    s = min(IW / a.shape[1], INH / a.shape[0])
    nw, nh = max(1, round(a.shape[1] * s)), max(1, round(a.shape[0] * s))
    sm = cv2.resize(a.astype(np.float32), (nw, nh), interpolation=cv2.INTER_AREA)
    t, l = (INH - nh) // 2, (IW - nw) // 2
    out = cv2.copyMakeBorder(sm, t, INH - nh - t, l, IW - nw - l, cv2.BORDER_REPLICATE)
    if t or l:                                            # soften only the filled band (no hard streaks)
        bl = cv2.GaussianBlur(out, (0, 0), sigmaX=2.0 if not l else 0.1, sigmaY=2.0 if not t else 0.1, borderType=cv2.BORDER_REPLICATE)
        m = np.ones(out.shape[:2], bool)
        m[t:t + nh, l:l + nw] = False
        out[m] = bl[m]
    return out


def v7_mload() -> np.ndarray:
    """Driver 1's MLOAD.TIM as the player sees it while a level loads (rows 0..479 of 320 x 512), without the loading bar's
    empty trough (rows 424..465: white gap, black bar x 32..287, white gap; the art fades to grey next to it): the figure
    there is drawn on in its black from its outline above (row 417) to below (row 472), the rest is the white background"""
    a = np.asarray(tim_rgb("DRIVER/GFX/MLOAD.TIM", ("d1",)), np.float32)[:480].copy()
    r0, r1 = 417, 472                                     # the artwork fades to grey towards the trough: from black to black
    dark = a[r1:r1 + 6, 130:190].reshape(-1, 3).mean(0)          # the figure's own black (below the trough: no car there)
    white = a[r0 + 1:r1, 2:12].reshape(-1, 3).mean(0)
    def span(r):
        d = np.where(a[r].sum(1) < 150)[0]
        return d.min(), d.max()
    (la, ra), (lb, rb) = span(r0), span(r1)
    for r in range(r0 + 1, r1):
        t = (r - r0) / float(r1 - r0)
        lft, rgt = la + t * (lb - la), ra + t * (rb - ra)
        x = np.arange(a.shape[1])
        a[r] = np.where(((x >= round(lft)) & (x <= round(rgt)))[:, None], dark, white)
    return a


PIX_AR = (4 / 320.0) / (3 / 470.0)                       # a menu pixel on a 4:3 screen: 1.96 x as wide as tall
D2_COVER_REF = HERE.parent.parent / "chicago" / "work" / "design_src" / "c206" / "d2_cover_user_ref.png"
# C233 (user 07.11.): the car must sit at the bottom of the D2CITIES picture, nothing under it. The reference is 190 x 281; the
# car's bumper / number plate ends at row ~166, so rows >= D2_CROP_BOTTOM (176) are cut (no stretch: same uniform scale, the
# window's free band is filled with the cover's red). Switch: --d2crop N (CLI) or env CHI_C206_D2CROP=N; N = last row kept + 1,
# 0 / old / full = the whole cover (probe 43's look). Default 176.
D2_CROP_BOTTOM = 176


def d2_crop_bottom() -> int:
    import os
    v = os.environ.get("CHI_C206_D2CROP")
    if "--d2crop" in sys.argv:
        v = sys.argv[sys.argv.index("--d2crop") + 1]
    if v is None or v == "":
        return D2_CROP_BOTTOM
    return int(v) if v.isdigit() else 0


def v7_fit_square(a: np.ndarray) -> np.ndarray:
    """a square-pixel picture (the user's box-cover photo) -> IW x INH menu pixels with the right shape on a 4:3 screen (x
    shrunk by PIX_AR), whole picture, centred; the band left over = the cover's own edge colour (median of its outer columns /
    rows, so the red runs on)"""
    import cv2
    s = min(INH / a.shape[0], IW * PIX_AR / a.shape[1])
    nw, nh = max(1, round(a.shape[1] * s / PIX_AR)), max(1, round(a.shape[0] * s))
    sm = cv2.resize(a.astype(np.float32), (nw, nh), interpolation=cv2.INTER_AREA)
    edge = np.concatenate([a[:, :3].reshape(-1, 3), a[:, -3:].reshape(-1, 3)]) if nw < IW else \
        np.concatenate([a[:3].reshape(-1, 3), a[-3:].reshape(-1, 3)])
    out = np.empty((INH, IW, 3), np.float32)
    out[:] = np.median(edge, 0)
    t, l = (INH - nh) // 2, (IW - nw) // 2
    out[t:t + nh, l:l + nw] = sm
    return out


def v7_pages():
    """D1CITIES = the whole MLOAD screen (logo, figure, purple car, GT and Reflections logos). D2CITIES = the user's red Driver 2
    box cover (d2_cover_user_ref.png, git-ignored, read at package time like Newtown's image; not on the Driver 2 discs) in the
    right shape; without that file, or with CHI_C206_COVERS=feload, the whole FELOAD screen (logo, the two faces, the car;
    'Is Loading' removed). No tone change."""
    d1 = v4_pack(v7_fit(v7_mload()), 13, 0.0)
    if covers_mode() == "full" and D2_COVER_REF.exists():
        c = np.asarray(Image.open(D2_COVER_REF).convert("RGB"), np.float32)
        cb = d2_crop_bottom()
        if 0 < cb < c.shape[0]:
            c = c[:cb]
        d2 = v4_pack(v7_fit_square(c), 13, 0.0)
    else:
        f = v4_inpaint(tim_rgb("DRIVER2/GFX/FELOAD.TIM", ("d2_disc1", "d2_disc2")), LOADTEXT)
        d2 = v4_pack(v7_fit(np.asarray(f, np.float32)), 13, 0.0)
    return {"D1CITIES": d1, "D2CITIES": d2}


def sheet_covers(out: Path, res, name="c206_sheet_covers.png"):
    """one comparison sheet, 4 images: the user's reference cover and our full cover for Driver 1 and Driver 2; ours drawn as a
    4:3 screen shows it (a frontend pixel is twice as wide as tall: 320 x 470 interlaced), at 2x"""
    refs = HERE.parent.parent / "chicago" / "work" / "design_src" / "c206"
    tiles = []
    for ref, n in (("d1_cover_user_ref.png", "D1CITIES"), ("d2_cover_user_ref.png", "D2CITIES")):
        r = Image.open(refs / ref).convert("RGB")
        r = r.resize((round(r.width * 456 / r.height), 456), Image.Resampling.LANCZOS)
        idx, pal = res[n]
        rgb = np.array(pal, np.uint8)[idx]
        bg = np.array([46, 50, 62], np.uint8)
        rgb = np.where((idx == 0)[..., None], bg, rgb)
        o = Image.fromarray(rgb).resize((W * 4, H * 2), Image.Resampling.NEAREST)   # 2x tall, 4x wide = the 4:3 pixel shape
        tiles += [("user reference (%s)" % ref.split("_")[0].upper(), r), ("ours %s, as on a 4:3 screen" % n, o)]
    wd = sum(t.width for _, t in tiles) + 16 * (len(tiles) + 1)
    img = Image.new("RGB", (wd, 456 + 44), (46, 50, 62))
    dr = ImageDraw.Draw(img)
    x = 16
    for lab, t in tiles:
        img.paste(t, (x, 32))
        dr.text((x, 10), lab, fill=(230, 230, 230))
        x += t.width + 16
    img.save(out / name)


def covers_mode() -> str:
    import os
    m = os.environ.get("CHI_C206_COVERS", "full")
    return m if m in ("v5", "feload") else "full"          # full: D2 = the user's red cover (FELOAD if the file is missing)


SKYSTRIP = 50                  # rows of the real sky-panorama skyline (SKYn.RAW from the disc, only tinted) above the loading-screen window
SEPIA_TINT = np.array([1.0, 0.91, 0.74], np.float32)


def v5_city(im, x0, sky=None):
    """the loading-screen window below the logo (hazy in the source: firmer levels + a light unsharp mask, no repaint); with
    sky=(n, box) the disc's own sky panorama n (a skyline strip, tinted like the screen) sits on top so the city reads."""
    im = v4_inpaint(im, LOADTEXT)
    sx, sy = im.width / 512.0, im.height / 256.0
    rows = INH - (SKYSTRIP + SEAM if sky else 0)
    if sky:
        w = V5_H * IW / rows                                    # same display scale for the whole window height
        box = (x0, V5_Y0, x0 + w, 256)
    else:
        box = v5_box(x0)
    c = im.crop((round(box[0] * sx), round(box[1] * sy), round(box[2] * sx), round(box[3] * sy))).resize((IW, rows), Image.Resampling.LANCZOS)
    c = np.asarray(c.filter(ImageFilter.UnsharpMask(1.2, 70, 2)), np.float32)
    if sky:
        pc = np.asarray(crop_pad(pano(sky[0]), sky[1]).resize((IW, SKYSTRIP), Image.Resampling.LANCZOS), np.float32)
        a = np.zeros((INH, IW, 3), np.float32)
        a[:SKYSTRIP] = pc[..., None] * SEPIA_TINT
        a[SKYSTRIP + SEAM:] = c
        a = v4_tone(a, lo=3, hi=99.6, gamma=0.95)
        idx, pal = v4_pack(a, 13, 9.0)
        r0 = TOPY + B + SKYSTRIP
        idx[r0:r0 + SEAM, B:B + IW] = 3
        return idx, pal
    return v4_pack(v4_tone(c, lo=3, hi=99.6, gamma=0.95), 13, 9.0)


def main5():
    given = len(sys.argv) > 1 and not sys.argv[-1].startswith("--")
    out = Path(sys.argv[-1]) if given else HERE / "out" / "v5"
    out.mkdir(parents=True, exist_ok=True)
    res = {}
    for n, (key, x0, sky) in V5_CITIES.items():
        res[n] = v5_city(tim_rgb("DRIVER2/GFX/LOAD%s.TIM" % key, ("d2_disc1", "d2_disc2")), x0, sky)
    res["NEWTOWN"] = v4_newtown()
    res.update(v5_pages())
    for n, (idx, pal) in res.items():
        save(idx, pal, out, n)
    pages, clt = d1_files()
    d1 = {n: d1_pic(pages, clt, *v_) for n, v_ in D1_PICS.items()}
    for n in ("DESERT", "INTERVIEW"):
        idx, pal = d1[n]
        save(relayout(idx, pal), pal, out, n)
        save(idx, pal, out, n + "_asis184")
    row1 = [(n, d1[n][0], d1[n][1]) for n in ("MIAMI", "SF", "LA", "NY")]
    row1 += [(n, relayout(d1[n][0], d1[n][1]), d1[n][1]) for n in ("DESERT", "INTERVIEW")]
    row2 = [(n, res[n][0], res[n][1]) for n in ("CHICAGO", "HAVANA", "VEGAS", "RIO", "NEWTOWN", "D1CITIES", "D2CITIES")]
    sheet4(out if given else HERE / "out", [row1, row2], "c206_sheet_v5_3x.png")
    print("v5 written to", out)


# =============================================================== v6 (06.11.): the real city-select pictures
# Driver 2's front-end city select (REDRIVER2 FEmain.c: LoadBackgroundFile("DATA\CITYBACK.RAW") + SetupExtraPoly("DATA\CITY.RAW", city)):
# DRIVER2/DATA/CITY.RAW block c * 0x8000 = 64 halfwords x 219 rows, 4-bit (256 x 219 px, drawn as a 255 x 219 sprite), CLUT = the first
# 16 entries of CITYBACK.RAW's 512-byte segment at 0x58000 (VRAM (960,256)). Chicago / Havana / Las Vegas / Rio = block 0..3.
V6_TOP = {"CHICAGO": 22, "HAVANA": 22, "VEGAS": 0, "RIO": 0}   # top rows of CITY.RAW left out (the white / dark suit shards of the interface art)
V6_CITIES = {              # name: (block, window left x, window width in CITY.RAW pixels); height follows the frame aspect
    "CHICAGO": (0, 50, 130),
    "HAVANA": (1, 24, 130),
    "VEGAS": (2, 38, 180),
    "RIO": (3, 0, 180),
}


def city_select(block: int) -> Image.Image:
    """CITY.RAW block -> RGB 256 x 219 (4-bit pixels through CITYBACK.RAW's CLUT 0)"""
    cr = cb = None
    for dk in ("d2_disc1", "d2_disc2"):
        dp = inputs.disc_path(dk, required=False)
        if not dp:
            continue
        with psxiso.Disc(dp) as d:
            if d.exists("DRIVER2/DATA/CITY.RAW") and d.exists("DRIVER2/DATA/CITYBACK.RAW"):
                cr, cb = d.get("DRIVER2/DATA/CITY.RAW"), d.get("DRIVER2/DATA/CITYBACK.RAW")
                break
    if cr is None:
        raise inputs.InputError("DATA/CITY.RAW + CITYBACK.RAW not on a registered Driver 2 disc")
    clut = np.frombuffer(cb[0x58000:0x58000 + 32], "<u2")
    pal = np.stack([(clut & 31) << 3, ((clut >> 5) & 31) << 3, ((clut >> 10) & 31) << 3], -1).astype(np.uint8)
    b = np.frombuffer(cr[block * 0x8000:block * 0x8000 + 128 * 219], np.uint8).reshape(219, 128)
    px = np.empty((219, 256), np.uint8)
    px[:, 0::2], px[:, 1::2] = b & 15, b >> 4
    return Image.fromarray(pal[px])


def v6_window(im: Image.Image, x0, w) -> np.ndarray:
    """window of width w (CITY.RAW pixels, full 219 rows centred when taller than the picture: rows beyond it repeat the
    edge row) -> IW x INH; w = 143 is the full height at 0.84x (zoomed out), larger w = more of the picture"""
    h = w * INH / IW
    y0 = (im.height - h) / 2
    a = np.asarray(im, np.float32)
    top, bot = max(0, int(np.ceil(-y0))), max(0, int(np.ceil(y0 + h - im.height)))
    if top or bot:
        DARK = np.array([12, 10, 6], np.float32)         # the pictures' own near-black (D1's Desert / Interview also end in it)

        def fade(row, n, up):                              # n rows from the edge row (softened along x) into the dark, smoothstep
            import cv2
            soft = cv2.GaussianBlur(row[None], (0, 0), sigmaX=10, sigmaY=0.1, borderType=cv2.BORDER_REPLICATE)[0]
            t = (np.arange(1, n + 1) / (n + 1.0)) ** 1.0
            t = t * t * (3 - 2 * t)
            rows = soft[None] * (1 - t[:, None, None]) + DARK * t[:, None, None]
            return rows[::-1] if up else rows
        a = np.concatenate([fade(a[0], top, True) if top else a[:0], a, fade(a[-1], bot, False) if bot else a[:0]], 0)
        y0 += top
    c = Image.fromarray(a.astype(np.uint8)).crop((round(x0), round(y0), round(x0 + w), round(y0 + h)))
    return np.asarray(c.resize((IW, INH), Image.Resampling.LANCZOS), np.float32)


def v6_city(name):
    blk, x0, w = V6_CITIES[name]
    im = city_select(blk)
    if name in ("VEGAS", "RIO"):                       # the suit shards at the top left: inpainted from their neighbours (Telea, small radius)
        import cv2
        a = np.asarray(im).copy()
        g = cv2.cvtColor(a, cv2.COLOR_RGB2GRAY)
        m = np.zeros(a.shape[:2], np.uint8)
        m[0:28, 20:64] = ((g[0:28, 20:64] > 105) * 255).astype(np.uint8)       # only the bright shard pixels in the corner
        m = cv2.dilate(m, np.ones((3, 3), np.uint8), iterations=2)
        im = Image.fromarray(cv2.inpaint(a, m, 3, cv2.INPAINT_TELEA))
    im = im.crop((0, V6_TOP[name], im.width, im.height))
    return v4_pack(v4_tone(v6_window(im, x0, w), lo=1, hi=99.7, gamma=1.05), 13, 0.0)   # levels only (gamma ~1: D1's mid-tones)


def v6_overview(out: Path):
    """the full city-select pictures (2x) with the chosen windows drawn"""
    S = Image.new("RGB", (4 * 520, 440), (46, 50, 62))
    dr = ImageDraw.Draw(S)
    for i, n in enumerate(V6_CITIES):
        blk, x0, w = V6_CITIES[n]
        S.paste(city_select(blk).resize((512, 438), Image.Resampling.NEAREST), (i * 520, 0))
        h = w * INH / IW
        y0 = (219 - h) / 2
        dr.rectangle((i * 520 + x0 * 2, y0 * 2, i * 520 + (x0 + w) * 2, (y0 + h) * 2), outline=(255, 60, 60), width=2)
        dr.text((i * 520 + 6, 4), n, fill=(0, 255, 0))
    S.save(out / "c206_v6_overview.png")


def v6_pics():
    res = {n: v6_city(n) for n in V6_CITIES}
    res["NEWTOWN"] = v4_newtown()
    res.update(v5_pages() if covers_mode() == "v5" else v7_pages())   # C206 full covers (Infrastructure #45)
    return res


def sheet_bpp(out: Path, r4, r8, name="c206_sheet_bpp_3x.png"):
    """C206 (Infrastructure #38): top row = 4-bit (16 colours, black fixed), bottom row = 8-bit (256 colours), same crops"""
    names = [n for n in ("CHICAGO", "HAVANA", "VEGAS", "RIO", "NEWTOWN", "D1CITIES", "D2CITIES") if n in r4 and n in r8]
    sheet4(out, [[(n + " 4-bit", *r4[n]) for n in names], [(n + " 8-bit", *r8[n]) for n in names]], name)


def main6():
    global BPP
    args = [a for i, a in enumerate(sys.argv[1:], 1) if not a.startswith("--") and sys.argv[i - 1] != "--bpp"]
    if "--bpp" in sys.argv:
        BPP = int(sys.argv[sys.argv.index("--bpp") + 1])
    args = [a for a in args if not (a.isdigit() and sys.argv[sys.argv.index(a) - 1] == "--d2crop")]
    given = bool(args)
    out = Path(args[-1]) if given else HERE / "out" / ("v6" if BPP == 4 else "v6_8bit")
    out.mkdir(parents=True, exist_ok=True)
    res = v6_pics()
    if "--sheet-covers" in sys.argv:                    # C206 full covers (Infrastructure #45): references vs ours (one image)
        sheet_covers(out, res)
    if "--sheet-bpp" in sys.argv:                       # the 4-bit vs 8-bit comparison sheet (one image)
        b0 = BPP
        BPP = 12 - b0
        other = v6_pics()
        BPP = b0
        sheet_bpp(out, res if BPP == 4 else other, other if BPP == 4 else res)
    for n, (idx, pal) in res.items():
        save(idx, pal, out, n)
    pages, clt = d1_files()
    d1 = {n: d1_pic(pages, clt, *v_) for n, v_ in D1_PICS.items()}
    for n in ("DESERT", "INTERVIEW"):
        idx, pal = d1[n]
        save(relayout(idx, pal), pal, out, n)
        save(idx, pal, out, n + "_asis184")
    row1 = [(n, d1[n][0], d1[n][1]) for n in ("MIAMI", "SF", "LA", "NY")]
    row1 += [(n, relayout(d1[n][0], d1[n][1]), d1[n][1]) for n in ("DESERT", "INTERVIEW")]
    row2 = [(n, res[n][0], res[n][1]) for n in ("CHICAGO", "HAVANA", "VEGAS", "RIO", "NEWTOWN", "D1CITIES", "D2CITIES")]
    sheet4(out if given else HERE / "out", [row1, row2], "c206_sheet_v6_3x.png" if BPP == 4 else "c206_sheet_v6_8bit_3x.png")
    print("v6 written to", out)


if __name__ == "__main__":
    if "--v6" in sys.argv or "--bpp" in sys.argv:
        main6()
    elif "--v5" in sys.argv:
        main5()
    elif "--v4" in sys.argv:
        main4()
    else:
        main2()

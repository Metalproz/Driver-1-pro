"""beta_discs.py - C702 / C703 (Infrastructure #252, 27.11.): the three OPTIONAL Driver 1 beta discs.

User decisions 27.11. (devtest/_strategy/brief_beta.md): the V4.11 beta, Euro Demo 43 and Euro Demo 44 are optional
launcher inputs. A present disc unlocks its beta content; without it everything works as before and the beta items show
greyed with a hint naming the disc. Nothing beta-derived ships, is committed or pushed: it is read from the player's own
images at Prepare (this module -> <setup cache>/beta/<key>/<cache key>/), like the Driver 2 discs.

The ONE place to ask "is beta disc X present":
  - Python (Prepare / package build): beta_discs.present(KEY) / beta_discs.mask()
  - game / plugins: the package sidecar assets/beta_discs.bin ("BETA" + u32 mask, bit = BIT[KEY]), written by
    build_package (sidecar()); a missing file = mask 0. Runtime readers go through it, never through the images.
KEY = inputs.PROFILES key: d1beta411 (V4.11), d1demo (Euro Demo 43, C173), d1demo44 (Euro Demo 44).

Switches (default OFF until gated): CHI_C702=1 = the new discs count (d1demo keeps its C173 behaviour either way);
CHI_C703=1 (needs CHI_C702 and V4.11) = the cut cutscene RENDER14 at ladder step 110 (c703_manifest()).

    python beta_discs.py status          registered beta discs, mask, cache state
    python beta_discs.py extract         build the setup-cache outputs of every present disc (Prepare does this itself)
"""
from __future__ import annotations

import hashlib
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import inputs  # noqa: E402

BETA_KEYS = ("d1beta411", "d1demo", "d1demo44")
BIT = {"d1beta411": 1, "d1demo": 2, "d1demo44": 4}
# plain-words labels (launcher roster + in-game greyed hints use the same names)
LABEL = {
    "d1beta411": "Driver beta V4.11 (optional): adds a cut cutscene, beta cars, music",
    "d1demo": "Euro Demo 43 (optional): adds a beta Buick and a Miami rain sky",
    "d1demo44": "Euro Demo 44 (optional): adds beta cars with their original paint",
}
HINT = {"d1beta411": "needs the Driver beta V4.11 disc", "d1demo": "needs the Euro Demo 43 disc",
        "d1demo44": "needs the Euro Demo 44 disc"}


def c702_on() -> bool:
    return os.environ.get("CHI_C702") == "1"


def c703_on() -> bool:
    return c702_on() and os.environ.get("CHI_C703") == "1"


def image(key: str):
    """The registered, existing image of a beta disc (None when absent or, for the new discs, when CHI_C702 is off).
    Dev override: CHI_BETA_<KEY>=<cue> (test copies; never written into a game.toml)."""
    if key != "d1demo" and not c702_on():
        return None
    dev = os.environ.get("CHI_BETA_%s" % key.upper())
    if dev:
        return dev if os.path.exists(dev) else None
    try:
        return inputs.disc_path(key, required=False)
    except Exception as e:                              # a broken registry entry = absent (optional input)
        print("C702: %s not usable (%s)" % (inputs.PROFILES[key]["title"], e))
        return None


def present(key: str) -> bool:
    p = image(key)
    if not p:
        return False
    try:
        return inputs.identify(p) == key
    except SystemExit as e:
        print("C702: %s" % e)
        return False


def mask() -> int:
    return sum(BIT[k] for k in BETA_KEYS if present(k))


def stamp() -> str:
    """Part of the Prepare / recipe stamp: '' when no new beta disc counts (so the stamp stays exactly as before)."""
    if not c702_on():
        return ""
    parts = []
    for k in ("d1beta411", "d1demo44"):
        p = image(k)
        if p:
            parts.append("%s=%s|%d|c703=%d" % (k, p, os.path.getsize(psx_bin(p)), int(c703_on())))
    return ";".join(parts)


def psx_bin(p: str) -> str:
    import psxiso
    return psxiso.image_path(p)


def sidecar(assets_dir: str):
    """assets/beta_discs.bin = "BETA" + u32 mask (the runtime's single 'is beta disc X present' source); removed when 0."""
    path = os.path.join(assets_dir, "beta_discs.bin")
    m = mask() if c702_on() else 0
    if m:
        os.makedirs(assets_dir, exist_ok=True)
        open(path, "wb").write(b"BETA" + struct.pack("<I", m))
        print("C702: beta discs present: mask 0x%X (%s)" % (m, ", ".join(inputs.PROFILES[k]["title"] for k in BETA_KEYS
                                                                        if m & BIT[k])))
    elif os.path.exists(path):
        os.remove(path)
    return m


def cache_dir(key: str, img: str, salt: str) -> str:
    """<setup cache>/beta/<key>/<cache key> (key = image path / size / mtime + this tool's md5 + salt), like d1demo."""
    b = psx_bin(img)
    st = os.stat(b)
    k = hashlib.md5(("%s|%d|%d|%s|" % (os.path.abspath(b), st.st_size, int(st.st_mtime), salt)).encode()
                    + open(os.path.abspath(__file__), "rb").read()).hexdigest()[:12]
    return os.path.join(inputs.CACHE, "beta", key, k)


# ---------------------------------------------------------------------------------------------------------------------
# C703: the cut cutscene RENDER14 (V4.11 DRIVER/FMV/1/RENDER14.STR) at ladder step 110.
# Final game: MLADDER.PSX step 109 = FMV 11, step 110 = FMV 14 (identical in V4.11). The exe's PlayMovie 0x8006D610 loads
# NFMV\NFMV.EXE at 0x800FF800 and Exec's it with the render number; NFMV main (0x80100B14) builds
# \DRIVER\NFMV\<n/10>\RENDER<n>.STR;1, CdSearchFile fails on the final disc -> returns at once (the skip).
# Served as a CD file: RENDER14.STR;1 record in DRIVER/NFMV/1 -> the V4.11 sectors (raw, 2352 B, MSF rewritten) past the
# disc end (R14_LBA). NFMV.EXE (final) needs three facts of the beta stream: 320 x 192 (final movies 320 x 176; the
# player ends a movie whose frame size differs from its descriptor), 1710 frames (table entry 14 = 2050 = the never shipped
# NTSC re-encode) and 25 fps (PAL encode; the player is data-driven: one frame per StGetNext, the CD's 150 sectors/s set
# the pace, XA audio 18.9 kHz stereo every 16th sector = same as the final movies -> in sync by construction).
R14_LBA = 690000                      # < 719850 (libcd CdIntToPos BCD minutes < 160); extension files end ~470000 today
R14_SECTORS = 10270
R14_SIZE = 21032960
R14_MD5 = "a39597b1287bb5f91975ca1210d077ba"          # psxiso user-data read of the V4.11 file (2048 B x 10270)
R14_FRAMES = 1710
NFMV_BASE = 0x80100000
NFMV_SIZE = 159744
NFMV_MD5 = None                                        # checked through the expected bytes of every patch


def _bcd(v: int) -> int:
    return ((v // 10) << 4) | (v % 10)


def render14_raw():
    """setup-cache file of RENDER14's 10270 raw sectors with headers at R14_LBA, or None (no V4.11 / wrong file)."""
    img = image("d1beta411")
    if not img or not present("d1beta411"):
        return None
    out = cache_dir("d1beta411", img, "r14@%d" % R14_LBA)
    f_out = os.path.join(out, "RENDER14.STR.raw")
    if os.path.isfile(f_out) and os.path.getsize(f_out) == R14_SECTORS * 2352:
        return f_out
    import psxiso
    with psxiso.Disc(img) as d:
        e = d.entry("DRIVER/FMV/1/RENDER14.STR")
        if e["size"] != R14_SIZE or hashlib.md5(d.get("DRIVER/FMV/1/RENDER14.STR")).hexdigest() != R14_MD5:
            print("C703: V4.11 RENDER14.STR differs (size %d): not used" % e["size"])
            return None
        lba0 = e["lba"]
    os.makedirs(out, exist_ok=True)
    tmp = f_out + ".tmp"
    with open(psx_bin(img), "rb") as src, open(tmp, "wb") as dst:
        src.seek(lba0 * 2352)
        for i in range(R14_SECTORS):
            s = bytearray(src.read(2352))
            a = R14_LBA + i + 150                  # header MSF of the new position (= the runtime's own extension sectors)
            s[12], s[13], s[14] = _bcd(a // 4500), _bcd((a // 75) % 60), _bcd(a % 75)
            dst.write(s)
    os.replace(tmp, f_out)
    print("C703: RENDER14 -> %s" % f_out)
    return f_out


def _d1_sector(lba: int) -> bytes:
    with open(inputs.d1_image(), "rb") as f:
        f.seek(lba * 2352 + 24)
        return f.read(2048)


def _records(sec: bytes):
    out, i = [], 0
    while i < 2048 and sec[i]:
        out.append(bytes(sec[i:i + sec[i]]))
        i += sec[i]
    return out


def nfmv1_dir_patch():
    """(disc_user offset, old 2048 B, new 2048 B) of the D1 disc's DRIVER/NFMV/1 directory with RENDER14.STR;1 inserted
    in name order (record = V4.11's own record: date, flags, CD-XA attributes; extent + size -> R14_LBA)."""
    import psxiso
    with psxiso.Disc(inputs.disc_path("d1", required=False) or inputs.d1_image()) as d:
        dent = d.entry("DRIVER/NFMV/1")
    assert dent["size"] == 2048, dent
    old = _d1_sector(dent["lba"])
    recs = _records(old)
    with psxiso.Disc(image("d1beta411")) as v:
        vdir = v.entry("DRIVER/FMV/1")
        vsec = v.user(vdir["lba"])
    src = [r for r in _records(vsec) if r[33:33 + r[32]] == b"RENDER14.STR;1"]
    assert len(src) == 1, "V4.11 has no RENDER14 record"
    r = bytearray(src[0])
    struct.pack_into("<I", r, 2, R14_LBA); struct.pack_into(">I", r, 6, R14_LBA)
    struct.pack_into("<I", r, 10, R14_SIZE); struct.pack_into(">I", r, 14, R14_SIZE)
    names = [x[33:33 + x[32]] for x in recs]
    assert b"RENDER14.STR;1" not in names
    pos = 2 + sum(1 for n in names[2:] if n < b"RENDER14.STR;1")     # after '.' / '..' + the smaller names
    new = b"".join(recs[:pos]) + bytes(r) + b"".join(recs[pos:])
    assert len(new) <= 2048
    new = new + bytes(2048 - len(new))
    return dent["lba"] * 2048, old, new


# NFMV.EXE (final) word patches: (address, old word, new word, why). File offset = 0x800 + address - 0x80100000.
NFMV_WORDS = [
    # RENDER14 = 1710 frames (table init 0x80100C80 'addiu v1, zero, 0x802' for entry 14 = V4.11's own 0x6AE)
    (0x80100CF8, 0x24030802, 0x240306AE, "frame table entry 14: 2050 -> 1710 (V4.11's value)"),
    # descriptor +4 (24-bit flag) = 1 in the static data (main stores 1 there anyway; its two stores make room below)
    (0x8011286C, 0x00010000, 0x00010001, "descriptor +4 = 1 statically (+6 = 1, +0x1C = 0x7F already)"),
    # main: the stores 'sh 1,4(s1); sh 1,6(s1); li 0x7F; sh 0x1C(s1)' (all now static) -> if render == 14 go to the cave
    (0x80100BCC, 0xA6220004, 0x8F830010, "lw v1, 0x10(gp) = render number"),
    (0x80100BD0, 0xA6220006, 0x2402000E, "li v0, 14"),
    (0x80100BD4, 0x2402007F, 0x1062FD0A, "beq v1, v0, 0x80100000 (cave)"),
    (0x80100BD8, 0xA622001C, 0x00000000, "nop"),
    # cave = the descriptor's unused default name '\DRIVER\FMV\FIN1.STR;1' (main replaces the pointer before any use)
    (0x80100000, 0x4952445C, 0x24020018, "li v0, 24 (y: 192 rows centred in 240)"),
    (0x80100004, 0x5C524556, 0xA622000C, "sh v0, 0xC(s1)"),
    (0x80100008, 0x5C564D46, 0x240200C0, "li v0, 192 (height)"),
    (0x8010000C, 0x314E4946, 0xA6220010, "sh v0, 0x10(s1)"),
    (0x80100010, 0x5254532E, 0x080402F7, "j 0x80100BDC (back into main)"),
    (0x80100014, 0x0000313B, 0x00000000, "nop"),
]


def nfmv_patches():
    """[(disc_user offset, old 4 B, new 4 B, note)] for NFMV.EXE on the D1 disc; checks every old word first."""
    import psxiso
    with psxiso.Disc(inputs.disc_path("d1", required=False) or inputs.d1_image()) as d:
        e = d.entry("DRIVER/NFMV/NFMV.EXE")
        exe = d.get("DRIVER/NFMV/NFMV.EXE")
    assert e["size"] == NFMV_SIZE, e
    out = []
    for a, old, new, why in NFMV_WORDS:
        fo = 0x800 + a - NFMV_BASE
        got = struct.unpack_from("<I", exe, fo)[0]
        assert got == old, "NFMV.EXE %08X = %08X, expected %08X" % (a, got, old)
        out.append((e["lba"] * 2048 + fo, struct.pack("<I", old), struct.pack("<I", new), "%08X %s" % (a, why)))
    return out


# Mods group 'Beta content' (user 27.11.): one feature, five plain toggles; a toggle whose disc is missing is greyed
# ('unavailable', runtime C702 key) with a hint naming the disc. Runtime: chi_beta_on(toggle) (driver_chicago.c) = toggle on
# AND its disc present. (id, label, discs needed as BIT mask (0 = none), description)
TOGGLES = [
    ("beta-skies", "Enable beta skies", 1 | 2, "Uses the skies of the Driver 1 beta discs: New York by day and Miami rain from the beta V4.11, Miami night rain from Euro Demo 43."),
    ("beta-cars", "Enable beta cars", 1 | 2 | 4, "Adds the cars of the Driver 1 beta discs to the car select (a group 'Driver 1 beta cars', each named with its disc)."),
    ("mission-garage", "Enable mission garage", 0, "Undercover: a 'Choose car' message on the answerphone lets you pick your car for the next mission."),
    ("beta-music", "Enable beta music", 1, "Plays the unused music of the Driver beta V4.11: the main menu switches between the final and the beta tune."),
    ("cut-cutscene", "Enable cut cutscene", 1, "Plays the Los Angeles cutscene that was cut from the finished game, after the hospital mission (from the Driver beta V4.11)."),
]
DISC_NAME = {1: "the Driver beta V4.11 disc", 2: "Euro Demo 43", 4: "Euro Demo 44"}


def mods_lines():
    """[[feature]] beta-content + its five [[option]] toggles (CHI_C702=1 packages only)."""
    if not c702_on():
        return []
    m = mask()
    out = ["# C702 (#252): Mods group 'Beta content' (beta_discs.py; chi_beta_on() in driver_chicago.c)",
           "[[feature]]", 'id = "beta-content"', 'name = "Beta content"',
           'description = "Extra content from the Driver 1 beta discs (optional discs you add in the disc setup). Each part can be switched on or off."',
           'group = "Beta content"', "default_enabled = true", ""]
    for tid, label, need, desc in TOGGLES:
        ok = need == 0 or bool(m & need)
        if not ok:
            names = [DISC_NAME[b] for b in (1, 2, 4) if need & b]
            desc += " Needs %s: add %s in the disc setup." % (" or ".join(names), "it" if len(names) == 1 else "one of them")
        out += ["[[option]]", 'feature = "beta-content"', 'id = "%s"' % tid,
                'label = "%s"' % (label if ok else label + " (disc missing)"), 'description = "%s"' % desc,
                'type = "boolean"', 'default = "%s"' % ("true" if ok else "false")]   # Strategy 27.11.: garage ON too
        out += (["unavailable = true"] if not ok else []) + [""]
    return out


def c703_manifest(pkg_dir: str, feature: str = "beta-content"):
    """Manifest lines for C703 (or [] when off / no V4.11): the raw overlay, the directory sector, the NFMV.EXE words."""
    asset = os.path.join(pkg_dir, "assets", "beta_render14.raw")
    raw = render14_raw() if c703_on() else None
    if not raw:
        if os.path.exists(asset):
            os.remove(asset)
        if c703_on():
            print("C703: no V4.11 disc -> FMV 14 skipped as in the final game")
        return []
    os.makedirs(os.path.dirname(asset), exist_ok=True)
    if not (os.path.exists(asset) and os.path.getsize(asset) == os.path.getsize(raw)
            and os.path.getmtime(asset) >= os.path.getmtime(raw)):
        if os.path.exists(asset):
            os.remove(asset)
        try:
            os.link(raw, asset)                        # same volume: no second 24 MB copy
        except OSError:
            import shutil
            shutil.copyfile(raw, asset)
    hx = lambda b: " ".join("%02x" % c for c in b)
    sha = hashlib.sha256(open(asset, "rb").read()).hexdigest()
    off, old, new = nfmv1_dir_patch()
    lines = ["# C703 (#252): cut cutscene RENDER14 from the player's V4.11 beta disc at ladder step 110 (beta_discs.py)",
             "[[overlay]]", 'feature = "%s"' % feature, 'when_option = "cut-cutscene"', 'when_value = "true"',
             'target = "disc_raw"', "offset = %d" % (R14_LBA * 2352),
             'file = "assets/beta_render14.raw"', 'sha256 = "%s"' % sha, "",
             "# DRIVER/NFMV/1 directory: + RENDER14.STR;1 -> LBA %d" % R14_LBA,
             "[[patch]]", 'feature = "%s"' % feature, 'when_option = "cut-cutscene"', 'when_value = "true"',
             'target = "disc_user"', "offset = %d" % off,
             'expected = "%s"' % hx(old), 'replace = "%s"' % hx(new), ""]
    for o, a, b, note in nfmv_patches():
        lines += ["# NFMV.EXE %s" % note, "[[patch]]", 'feature = "%s"' % feature, 'when_option = "cut-cutscene"',
                  'when_value = "true"', 'target = "disc_user"',
                  "offset = %d" % o, 'expected = "%s"' % hx(a), 'replace = "%s"' % hx(b), ""]
    print("C703: RENDER14 served at LBA %d (%d sectors), NFMV.EXE %d words" % (R14_LBA, R14_SECTORS, len(NFMV_WORDS)))
    return lines


# ---------------------------------------------------------------------------------------------------------------------
# C706 (Infrastructure #254, user 27.11.): beta skies under the Mods toggle 'beta-skies' (CHI_C706=1 package switch, needs
# CHI_C702; default OFF). The beta skies are APPENDED to the package's SKY.BIN (chicago_skybin, after Q81's sky, before
# Chicago's dawn / dusk) - an overlay on the retail slots would collide with the chicago-slot SKY.BIN overlay (the mod plan
# refuses differing overlapping writes) - and chosen per Take a Ride map / weather through the C174 sky map: row byte 3 =
# the retail sky + 1 = 'beta row' (the plugin takes the retail sky while chi_beta_on("beta-skies") is 0). Rows: New York
# Day (map 4) = V4.11 NEWYORK (retail 7), Miami Snow (day level) = RAINSKY (V4.11 = Euro Demo 43 / 44; retail 6), Miami
# Rain (night level) = Q81's Euro Demo 43 NRAINSKY (retail 6). Classic missions keep Driver 1's own sky numbers (a
# remap there needs an exe change in LoadSky's SKYCV cave). PS1-native: CD data + C174's host-only sky map (M8 note there).
C706_SKIES = [("beta_ny", "NEWYORK", ("d1beta411",)), ("beta_rain", "RAINSKY", ("d1beta411", "d1demo", "d1demo44"))]


def c706_on() -> bool:
    return c702_on() and os.environ.get("CHI_C706") == "1"


def c706_skies():
    """[(SKY_NUMS key, 12 BMPs, source title)] of the present beta skies ([] when off)."""
    if not c706_on():
        return []
    import psxiso
    out = []
    for k, name, keys in C706_SKIES:
        key = next((x for x in keys if present(x)), None)
        if not key:
            print("C706: %s: no disc with it" % name)
            continue
        with psxiso.Disc(image(key)) as d:
            bmps = [d.get("DRIVER/DATA/%s/SKY%s%s.BMP" % (name, c, r)) for r in "ABC" for c in "1234"]
        bmps = [b + bytes(-len(b) % 4) for b in bmps]          # 4 B padding like the retail SKY.BIN (Q81 rule)
        out.append((k, bmps, "%s (%s)" % (name, inputs.PROFILES[key]["title"])))
    return out

# ---------------------------------------------------------------------------------------------------------------------
# C705 (Infrastructure #254, user 27.11.): beta music (CHI_C705=1 package switch, needs CHI_C702 + V4.11; default OFF).
# Main menu: V4.11's FRONTEND played MV5.XA channel 6 (97.6 s) as its menu music; the final plays MV5 channel 7 (its
# channel 6 is a 17.6 s mission call). The V4.11 MV5.XA is served raw (2352 B sectors, MSF rewritten) past the disc end at
# C705_MV5_LBA with when_option = "beta-music"; assets/c705.bin ("C705", u32 version 1, u32 MV5 LBA) tells the plugin.
# Plugin (c705_music.c): each fresh FRONTEND load alternates final / beta; a beta visit writes the LBA into the unused
# 6th slot of the exe's XA file table (0x800C784C + 5 x 8; MV1..MV5 = slots 0..4, refscan: no reference) and turns the
# three menu-music calls 0x8006F5CC(8, 4, 7) into (8, 5, 6) (two immediates each). Toggle off / no disc = untouched.
C705_MV5_LBA = 640000                 # 14672 sectors -> 654672 (< R14_LBA 690000); MV3 655000 / NC 661000 reserved (garage)
# #256: + V4.11 MV3.XA (5832 sectors -> 660832; channel 3 = the garage music, user 27.11.) at C705_MV3_LBA and NC.XA (2408
# sectors -> 663408; Euro Demo 44 wiring: the flag-8 answerphone row plays NC channel data + 4) at C705_NC_LBA, same
# when_option; assets/c705.bin version 2 = "C705", u32 2, u32 MV5 / MV3 / NC LBA. The plugin (c705_music.c) puts a clip's
# LBA into the exe's free XA file-table slot 6 for Driver 1's own XA_Play(8, 6, channel) (chi_c705_clip_slot).
C705_MV3_LBA = 655000
C705_NC_LBA = 661000


def c705_on() -> bool:
    return c702_on() and os.environ.get("CHI_C705") == "1"


def xa_raw(path: str, lba: int):
    """setup-cache file of a V4.11 XA file's raw sectors re-addressed to lba (None without the disc)."""
    img = image("d1beta411")
    if not img or not present("d1beta411"):
        return None
    out = cache_dir("d1beta411", img, "%s@%d" % (path, lba))
    f_out = os.path.join(out, os.path.basename(path) + ".raw")
    import psxiso
    with psxiso.Disc(img) as d:
        e = d.entry(path)
    n = e["size"] // 2048
    if os.path.isfile(f_out) and os.path.getsize(f_out) == n * 2352:
        return f_out
    os.makedirs(out, exist_ok=True)
    tmp = f_out + ".tmp"
    with open(psx_bin(img), "rb") as src, open(tmp, "wb") as dst:
        src.seek(e["lba"] * 2352)
        for i in range(n):
            s = bytearray(src.read(2352))
            a = lba + i + 150
            s[12], s[13], s[14] = _bcd(a // 4500), _bcd((a // 75) % 60), _bcd(a % 75)
            dst.write(s)
    os.replace(tmp, f_out)
    print("C705: %s -> %s (%d sectors at LBA %d)" % (path, f_out, n, lba))
    return f_out


def _link(src: str, dst: str):
    if os.path.exists(dst) and os.path.getsize(dst) == os.path.getsize(src) and os.path.getmtime(dst) >= os.path.getmtime(src):
        return
    if os.path.exists(dst):
        os.remove(dst)
    try:
        os.link(src, dst)
    except OSError:
        import shutil
        shutil.copyfile(src, dst)


def c705_manifest(pkg_dir: str, feature: str = "beta-content"):
    adir = os.path.join(pkg_dir, "assets")
    info, asset = os.path.join(adir, "c705.bin"), os.path.join(adir, "beta_mv5.raw")
    extra = [("DRIVER/SOUND/MV3.XA", C705_MV3_LBA, os.path.join(adir, "beta_mv3.raw"), "MV3.XA (channel 3 = beta garage music)"),
             ("DRIVER/SOUND/NC.XA", C705_NC_LBA, os.path.join(adir, "beta_nc.raw"), "NC.XA (answerphone messages of the car rows)")]
    raw = xa_raw("DRIVER/SOUND/MV5.XA", C705_MV5_LBA) if c705_on() else None
    if not raw:
        for p in [info, asset] + [e[2] for e in extra]:
            if os.path.exists(p):
                os.remove(p)
        return []
    os.makedirs(adir, exist_ok=True)
    _link(raw, asset)
    open(info, "wb").write(b"C705" + struct.pack("<4I", 2, C705_MV5_LBA, C705_MV3_LBA, C705_NC_LBA))
    sha = hashlib.sha256(open(asset, "rb").read()).hexdigest()
    print("C705: beta menu music (V4.11 MV5 ch 6) at LBA %d" % C705_MV5_LBA)
    lines = ["# C705 (#254): V4.11 MV5.XA (beta main-menu music = channel 6) from the player's V4.11 disc (beta_discs.py)",
             "[[overlay]]", 'feature = "%s"' % feature, 'when_option = "beta-music"', 'when_value = "true"',
             'target = "disc_raw"', "offset = %d" % (C705_MV5_LBA * 2352), 'file = "assets/beta_mv5.raw"',
             'sha256 = "%s"' % sha, ""]
    for path, lba, dst, what in extra:                  # #256: garage music + answerphone clips
        _link(xa_raw(path, lba), dst)
        sha = hashlib.sha256(open(dst, "rb").read()).hexdigest()
        print("C705: V4.11 %s at LBA %d" % (what, lba))
        lines += ["# C705 (#256): V4.11 %s from the player's V4.11 disc" % what,
                  "[[overlay]]", 'feature = "%s"' % feature, 'when_option = "beta-music"', 'when_value = "true"',
                  'target = "disc_raw"', "offset = %d" % (lba * 2352), 'file = "assets/%s"' % os.path.basename(dst),
                  'sha256 = "%s"' % sha, ""]
    return lines


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "status"
    for k in BETA_KEYS:
        p = image(k)
        print("%-10s %-28s %s %s" % (k, inputs.PROFILES[k]["title"], "present" if p and present(k) else "absent", p or ""))
    print("mask 0x%X  (CHI_C702=%s CHI_C703=%s)" % (mask(), os.environ.get("CHI_C702", "0"), os.environ.get("CHI_C703", "0")))
    if cmd == "extract" and c703_on():
        print(render14_raw())

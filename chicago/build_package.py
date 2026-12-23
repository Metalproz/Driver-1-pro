"""build_package.py — write the driver.chicago mod package.

Features:
  model-table    move Driver 1's model table to 2048 entries (patches + plugin)
  chicago-la / chicago-slot   Chicago (see main())

usage: build_package.py --chicago work/chicago_d1.lev [--slot] [--night LEV]
"""
from __future__ import annotations

import argparse
import hashlib
import os
import shutil
import struct
import sys

import exe_patches
import inputs
import worldscale

HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.abspath(os.path.join(HERE, "..", ".."))
# The patches must be computed against the ORIGINAL executable; disc/SLUS_008.42
# itself already carries them (it is the recompiler input).
EXE = inputs.path("d1_SLUS_008.42")   # Option A: the stock exe from the player's D1 image (md5-checked); work mode: disc/SLUS_008.42.orig
DISC_BIN = inputs.d1_image()   # the player's Driver 1 disc (game.toml [game] discs[0], else disc.cfg): every disc patch is made against it
# CHI_PKG_DIR: write the package elsewhere (test copies), never into the preloaded one
PKG = os.environ.get("CHI_PKG_DIR") or os.path.join(APP, "mods", "preloaded", "packages", "driver.chicago", "0.1.0")

# C224 (Infrastructure #55, user 07.11.): one Mods option "Driver 1 Pro" (package switch CHI_C224, default on; =0 = the
# "Full Pro experience" layout of probe 43). The package is named "Driver 1 Pro"; feature chicago-slot (id kept, so every
# state / probe / test keeps working) becomes "Driver 1 Pro" and also owns the on-foot plugin; model-table (the engine
# extensions, required) is hidden = true (the launcher hides it while it is on); the classic-menu options 'city' / 'menu'
# are gone in pages packages (the plugin then plays pages / LA, as these packages always set).
C224 = os.environ.get("CHI_C224", "1") != "0"
PRO_GROUP = "Driver 1 Pro" if C224 else "Full Pro experience"


def onfoot_claim() -> bool:
    """C224: Driver 1 Pro owns the 'driver.on-foot' plugin when the driver.personal manifest next to this package (or
    CHI_PERSONAL_MANIFEST) no longer declares it; two owners of one plugin id would stop the launch. CHI_C224_ONFOOT=0/1
    forces it. No manifest found = no claim (old builds keep their own 'On foot' option)."""
    v = os.environ.get("CHI_C224_ONFOOT")
    if v in ("0", "1"):
        return v == "1"
    for c in (os.environ.get("CHI_PERSONAL_MANIFEST"),
              os.path.join(PKG, os.pardir, os.pardir, "driver.personal", "1.0.0", "manifest.toml")):
        if c and os.path.exists(c):
            return 'id = "driver.on-foot"' not in open(c, encoding="utf-8").read()
    # C224 fix (probe 44, 07.11.: a probe package built in devtest/_probe_pkgs had no sibling manifest -> no claim -> on foot
    # gone): without a manifest to look at, follow the manifest every current build gets (manifest_overlay replace file)
    src = os.path.join(APP, "driver_personal", "manifest_overlay", "driver.personal", "1.0.0", "manifest.replace.toml")
    claim = os.path.exists(src) and 'id = "driver.on-foot"' not in open(src, encoding="utf-8").read()
    print("C224 WARNING: no driver.personal manifest next to %s and no CHI_PERSONAL_MANIFEST; on-foot claim %s from %s"
          % (PKG, claim, src))
    return claim

LEVELS_DIR_LBA = 1026            # DRIVER/LEVELS directory sector
EXTENSION_LBA = 320000           # first sector used past the disc end (317615)
CHICAGO_LBA = 330000             # converted Chicago (after the Miami test)


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def hexbytes(b: bytes) -> str:
    return " ".join("%02x" % c for c in b)


def dir_record(name: bytes):
    """(disc_user offset of the extent field, current 16 bytes) for a LEVELS file."""
    with open(DISC_BIN, "rb") as f:
        f.seek(LEVELS_DIR_LBA * 2352 + 24)
        sec = f.read(2048)
    i = 0
    while i < 2048 and sec[i]:
        n, nl = sec[i], sec[i + 32]
        if sec[i + 33:i + 33 + nl] == name:
            return LEVELS_DIR_LBA * 2048 + i + 2, sec[i + 2:i + 18]
        i += n
    raise KeyError(name)


def iso_record(path: list[bytes]):
    """(disc_user offset of the extent field, current 16 bytes) of a file given by its ISO path,
    e.g. [b"DRIVER", b"DATA", b"SKY.BIN;1"]."""
    def sector(lba):
        with open(DISC_BIN, "rb") as f:
            f.seek(lba * 2352 + 24)
            return f.read(2048)
    pvd = sector(16)
    lba, size = struct.unpack_from("<I", pvd, 156 + 2)[0], struct.unpack_from("<I", pvd, 156 + 10)[0]
    for k, name in enumerate(path):
        found = None
        for s in range((size + 2047) // 2048):
            sec, i = sector(lba + s), 0
            while i < 2048 and sec[i]:
                n, nl = sec[i], sec[i + 32]
                if sec[i + 33:i + 33 + nl] == name:
                    found = ((lba + s) * 2048 + i + 2, sec[i + 2:i + 18])
                    break
                i += n
            if found:
                break
        if not found:
            raise KeyError(name)
        if k == len(path) - 1:
            return found
        lba, size = struct.unpack_from("<I", found[1], 0)[0], struct.unpack_from("<I", found[1], 8)[0]


# C42 r3 (e), user R32 option A3: Driver 2's car engine sounds for Chicago. Driver 2 loads one car bank per resident model
# from SOUND\VOICES2.BLK (gamesnd.c LoadBankFromLump / MapCarIndexToBank; Chicago: civ 1 -> 12, civ 2 and the cop -> 4,
# civ 3 -> 13). Three shared banks replace Driver 1's two engine samples (bank 0 samples 1-2, 71.5 KB of SPU RAM): their
# engine and idle loops (66.3 KB, 16 kHz) go into that space at runtime (plugin, host-only). Horns stay Driver 1's.
CAR_SFX_BANKS = (12, 4, 13)
# R36 (user: horns + Driver 2's exact model -> bank mapping): Driver 2's MapCarIndexToBank for Chicago
# (car_banks[0] = {12, 4, 13, 5, 16, 9, 2, 15, 10}; index = model - 1, model 0 -> 1, > 6 -> -3): D2 model -> bank.
D2_CHICAGO_BANK = dict(__import__("cityprofile").P.car_banks)   # M3 profile (Chicago: car_banks[0])
CAR_SFX_V2 = os.environ.get("CHI_CAR_SFX_V2", "1") != "0"
SIREN_BANK = {"CHICAGO": 69, "HAVANA": 70, "VEGAS": 69, "RIO": 71}   # C137: D2 VOICES2 siren bank per city
CAR_SFX_RATE = int(os.environ.get("CHI_CAR_SFX_RATE", "11025"))   # engine / idle loops resampled (SPU RAM budget)


def car_sfx_v2() -> bytes:
    """R36 assets/car_sfx.bin "CSX2": magic, count, then per sample {bank, kind (0 engine / 1 idle / 2 horn), size, loop,
    rate} (5 x int32); a 28-byte map: bank of Driver 1 resident model 0..7 (8), of player choice 0..3 (4), of the
    special by Driver 2 model 0..15 (16); then the VAG data (each padded to 16). Banks: the civilians' (shared, Driver 2's
    mapping) + the player choices' and the specials' (one of each loaded at a time by the plugin). Engine / idle loops are
    resampled to CAR_SFX_RATE (Driver 1's SPU RAM has no room for 16 kHz), horns (8 kHz) stay."""
    import polish_cars, polish_specials, vag
    v2 = inputs.read("d2_VOICES2.BLK")
    offs = struct.unpack_from("<73I", v2, 0)
    sm = polish_cars.slot_map()
    civ = [0] * 8
    for d1 in range(1, 6):
        d2 = sm.get(d1 - 1)
        if d2 is not None and d1 < 5:
            civ[d1] = D2_CHICAGO_BANK.get(d2, 0)
    nmap = night_civ_map(civ)
    player = [D2_CHICAGO_BANK.get(sm.get(5 + c), 0) if sm.get(5 + c) is not None else 0 for c in range(4)]
    spc = [0] * 16
    for m in polish_specials.SPECIALS:
        spc[m] = D2_CHICAGO_BANK.get(m, 0)
    banks = []
    for b in [civ[k] for k in range(8)] + player + spc + (nmap or []):
        if b and b not in banks:
            banks.append(b)
    hdr, data = [], b""
    for b in banks:
        blk = v2[offs[b]: offs[b + 1]]
        n = struct.unpack_from("<I", blk, 0)[0]
        body = blk[4 + 16 * n:]
        for kind in range(min(n, 3)):
            o, size, loop, rate = struct.unpack_from("<4I", blk, 4 + 16 * kind)
            smp = body[o: o + size]
            if kind < 2 and CAR_SFX_RATE and CAR_SFX_RATE != rate:
                smp, rate = vag.convert(smp, rate, CAR_SFX_RATE, bool(loop)), CAR_SFX_RATE
            hdr.append(struct.pack("<5i", b, kind, len(smp), loop, rate))
            data += smp + bytes((-len(smp)) % 16)
    # C137 (user rule Q71): the city's own D2 siren as kind 3 (bank = its VOICES2 bank; REDRIVER2 gamesnd.c: 69 + GameLevel,
    # cities with level & 2 -> 69 + (level & 1) * 2: Chicago / Las Vegas 69, Havana 70, Rio 71; one 8 kHz loop each). The
    # plugin puts it into Driver 1's horn samples 6-8 (dropped in D2 cities) as bank 0 entry 4 (D1's siren). Older plugins
    # ignore kind 3. CHI_C137_SIREN=0: none.
    sb = SIREN_BANK.get(__import__("cityprofile").P.name)
    if sb and os.environ.get("CHI_C137_SIREN", "1") != "0":
        blk = v2[offs[sb]: offs[sb + 1]]
        o, size, loop, rate = struct.unpack_from("<4I", blk, 4)
        smp = blk[4 + 16 * struct.unpack_from("<I", blk, 0)[0]:][o: o + size]
        hdr.append(struct.pack("<5i", sb, 3, len(smp), loop, rate))
        data += smp + bytes((-len(smp)) % 16)
    mp = bytes(civ) + bytes(player) + bytes(spc)
    global CAR_SFX_NIGHT_MAP
    CAR_SFX_NIGHT_MAP = (bytes(nmap) + bytes(player) + bytes(spc)) if nmap else None
    return struct.pack("<Ii", 0x32585343, len(hdr)) + b"".join(hdr) + mp + data


CAR_SFX_NIGHT_MAP = None


def night_civ_map(civ):
    """C147 (3): Driver 2's night Take a Drive civilians where they differ from the day's (CHI_POLISH_D2TRAFFIC=1,
    cityprofile.C146_TRAFFIC; Las Vegas night {1, 2, 4}): the night bank map of D1 resident models 0..7, else None."""
    if os.environ.get("CHI_POLISH_D2TRAFFIC") != "1":
        return None
    cp_ = __import__("cityprofile")
    tr = cp_.C146_TRAFFIC.get(cp_.P.name, {})
    if not tr or tr.get("night") == tr.get("day"):
        return None
    out = list(civ)
    for slot, d2 in tr["night"].items():          # AI slot (lump slot) s = D1 resident model s + 1
        if 1 <= slot + 1 < 5:
            out[slot + 1] = D2_CHICAGO_BANK.get(d2, 0)
    return out if out != civ else None


def car_sfx() -> bytes:
    """assets/car_sfx.bin: count, then per sample {bank, kind (0 engine / 1 idle), size, loop, rate} (5 x int32), then the
    VAG data of the samples back to back (each padded to 16)."""
    v2 = inputs.read("d2_VOICES2.BLK")
    offs = struct.unpack_from("<73I", v2, 0)
    hdr, data = [], b""
    for b in CAR_SFX_BANKS:
        blk = v2[offs[b]: offs[b + 1]]
        n = struct.unpack_from("<I", blk, 0)[0]
        body = blk[4 + 16 * n:]
        for kind in (0, 1):
            o, size, loop, rate = struct.unpack_from("<4I", blk, 4 + 16 * kind)
            smp = body[o: o + size]
            hdr.append(struct.pack("<5i", b, kind, len(smp), loop, rate))
            data += smp + bytes((-len(smp)) % 16)
    return struct.pack("<i", len(hdr)) + b"".join(hdr) + data


_D1DEMO = None
SKY_NUMS = {}                                          # C174: sky numbers chicago_skybin placed (weather sky map)


def d1demo_outputs():
    """C173 / Q81 (Infrastructure #7 01.11.): (beta Buick pack, Miami night-rain sky) built from the OPTIONAL Euro Demo 43 disc,
    or None each. CHI_D1DEMO_CAR / CHI_D1DEMO_SKY = given files (dev); CHI_D1DEMO=0 = none; else the registered 'd1demo' disc
    (inputs.py register) -> polish_d1demo.py into <setup cache>/d1demo/<key> once (key = image path / size / mtime + the tool's
    md5; exit 2 / 3 / 4 = disc missing / wrong / conversion failed -> none, logged). Install time only, never shipped."""
    global _D1DEMO
    if _D1DEMO is not None:
        return _D1DEMO
    car, sky = os.environ.get("CHI_D1DEMO_CAR"), os.environ.get("CHI_D1DEMO_SKY")
    if car or sky:
        _D1DEMO = (car if car and os.path.isfile(car) else None, sky if sky and os.path.isfile(sky) else None)
        return _D1DEMO
    _D1DEMO = (None, None)
    if os.environ.get("CHI_D1DEMO") == "0":
        return _D1DEMO
    try:
        img = inputs.disc_path("d1demo", required=False)
    except (Exception, SystemExit) as e:
        print("C173: Euro Demo 43 not usable (%s)" % e)
        return _D1DEMO
    if not img:
        print("C173: Euro Demo 43 not registered: beta Buick row greyed, retail Miami rain sky")
        return _D1DEMO
    import hashlib, subprocess
    st = os.stat(img)
    tool = os.path.join(HERE, "polish_d1demo.py")
    key = hashlib.md5(("%s|%d|%d|snd1|" % (os.path.abspath(img), st.st_size, int(st.st_mtime))).encode()
                      + open(tool, "rb").read()).hexdigest()[:12]
    out = os.path.join(inputs.CACHE, "d1demo", key)
    car, sky = os.path.join(out, "d1demo_miami_buick.cpk"), os.path.join(out, "d1demo_miami_nrain.sky")
    if not (os.path.isfile(car) and os.path.isfile(sky)):
        os.makedirs(out, exist_ok=True)
        r = subprocess.run([sys.executable, tool, img, out], cwd=HERE, capture_output=True, text=True,
                           env=dict(os.environ, CHI_POLISH_DEMO_SND="1"))   # C176: the demo Buick's own sound (demo SOUND.SBK s1)
        if r.returncode:
            print("C173: polish_d1demo.py exit %d (%s): no demo car / sky" % (r.returncode, (r.stderr or r.stdout).strip()[-300:]))
            return _D1DEMO
    _D1DEMO = (car if os.path.isfile(car) else None, sky if os.path.isfile(sky) else None)
    print("C173: Euro Demo 43 -> %s" % out)
    return _D1DEMO


def _beta_lines(sky_asset=None, sky_lba=0):
    """C702 / C703 (#252): beta-disc sidecar assets/beta_discs.bin + the RENDER14 overlay lines; [] and no file when
    CHI_C702 is off or no beta disc is present (beta_discs.py = the one place that knows the optional beta discs).
    (sky_asset / sky_lba: unused since C706 appends its skies in chicago_skybin.)"""
    import beta_discs
    beta_discs.sidecar(os.path.join(PKG, "assets"))
    return (beta_discs.mods_lines() + beta_discs.c703_manifest(PKG)
            + beta_discs.c705_manifest(PKG))


def chicago_skybin(la_day: bool = False, extra=None) -> bytes:
    """Driver 1's SKY.BIN with Chicago's skies (Driver 2's SKY0.RAW) appended as 13 day,
    14 night, 15 rain (polish_sky.py, C10); the plugin sets the sky number for Chicago.
    la_day (C63, 17.10.): + Design's LA day sky as 16 (design/la_day_sky.py recipe on the player's D1 sky 10,
    built here at package time, Option A); the plugin's LA by day takes it (sidecar flag 4)."""
    import polish_sky
    data = inputs.read("d1_SKY.BIN")
    skies = polish_sky.read_skybin(data)
    assert len(skies) == polish_sky.NSKY and polish_sky.write_skybin(skies) == data
    for name in ("day", "night", "rain"):
        skies.append(polish_sky.sky_bmps(name))
    if la_day:
        sys.path.insert(0, os.path.join(HERE, "..", "design"))
        import la_day_sky
        skies.append(la_day_sky.la_day_bmps())
    for e in extra or []:                              # M3: another Driver 2 city's skies (Havana: day, night, rain)
        skies.append(e)
    demo_sky = d1demo_outputs()[1]                     # Q81 A (Polish): the Euro Demo 43 night-rain sky (polish_d1demo.py, built at
    if demo_sky and os.path.isfile(demo_sky):          # install from the user's optional disc; never shipped) before Chicago's
        skies.append(polish_sky.read_skybin(open(demo_sky, "rb").read())[0])   # dawn / dusk (those stay the last two)
        print("sky: Miami night rain (Euro Demo 43) = sky %d" % (len(skies) - 1))
        SKY_NUMS["demo_nrain"] = len(skies) - 1
    import beta_discs                                  # C706 (#254, CHI_C706=1): the beta skies (V4.11 NEWYORK, RAINSKY) appended
    for key, bmps, src in beta_discs.c706_skies():     # here; the sky map's beta rows name them (Mods 'beta skies')
        skies.append(bmps)
        SKY_NUMS[key] = len(skies) - 1
        print("sky: C706 beta %s = sky %d" % (src, len(skies) - 1))
    if polish_sky.DAWNDUSK:                            # C174 (Polish, CHI_POLISH_SKY_DAWNDUSK=1): Chicago dawn / dusk = the
        for name in ("dawn", "dusk"):                  # LAST two skies (the extras carry theirs at their base + 3 / + 4)
            skies.append(polish_sky.sky_bmps(name))
        print("sky: Chicago dawn / dusk = skies %d / %d" % (len(skies) - 2, len(skies) - 1))
        SKY_NUMS["chi_dawn"], SKY_NUMS["chi_dusk"] = len(skies) - 2, len(skies) - 1
    if polish_sky.LARAIN:                              # C174 (Design, CHI_POLISH_SKY_LARAIN=1): LA's own rain sky = the LAST sky
        skies.append(polish_sky.sky3_la_rain())        # (D1's sky 3 stays NY's rain copy: classic LA rain missions bit-exact)
        polish_sky.LARAIN_NUMBER = len(skies) - 1
        print("sky: LA rain (own) = sky %d" % polish_sky.LARAIN_NUMBER)
        SKY_NUMS["la_rain"] = polish_sky.LARAIN_NUMBER
    return polish_sky.write_skybin(skies)


def minimap_params(lev_path: str):
    """A level with Driver 2's overhead map (convert.py CHI_POLISH_MAP=1, C12) carries an
    OVERLAYMAP lump that is not LA's: its frame for the exe's CITY 3 minimap entry, else None."""
    from levfile import Lev
    def lump(path):
        lev = Lev.parse(open(path, "rb").read())
        for sec in (lev.loadtime, lev.inmem):
            try:
                return sec.get(24).data
            except Exception:
                pass
    data = lump(lev_path)
    if data == lump(inputs.path("d1_LA.lev")):
        return None
    import polish_map
    stored = polish_map.stored_params(data)            # C12 r2: the frame the level's lump was built with
    if stored:
        return stored
    from d2overlay import Overlay
    # a lump without a stored frame comes from a level converted before 16.10. 19:xx: its tiles were built with the
    # old defaults (F 1.5, no nudge), not with today's C12 defaults; the env still overrides
    if "CHI_POLISH_MAP_F" not in os.environ:
        import importlib
        saved = {k: os.environ.get(k) for k in ("CHI_POLISH_MAP_F", "CHI_POLISH_MAP_NUDGE")}
        os.environ["CHI_POLISH_MAP_F"] = "1.5"
        os.environ.setdefault("CHI_POLISH_MAP_NUDGE", "0,0")
        try:
            importlib.reload(polish_map)
            return polish_map.params(Overlay(inputs.path(__import__("cityprofile").P.lev_day)))
        finally:
            for k, v in saved.items():
                if v is None:
                    os.environ.pop(k, None)
                else:
                    os.environ[k] = v
            importlib.reload(polish_map)
    return polish_map.params(Overlay(inputs.path(__import__("cityprofile").P.lev_day)))


def car_set_city(lev_path: str) -> int:
    """C51: the Driver 1 city whose car set (lump 28) a converted level carries, found by the lump size
    (the converter only renumbers texture pages in it); its CITY index picks the damage zone tables."""
    from levfile import Lev
    size = len(Lev.parse(open(lev_path, "rb").read()).loadtime.get(28).data)
    for name, city in (("LA", 3), ("MIAMI", 0), ("FRISCO", 1), ("NEWYORK", 5)):
        if len(Lev.parse(inputs.read("d1_%s.lev" % name)).loadtime.get(28).data) == size:
            return city
    return 3


def stable_pages_end(lev_path: str) -> int:
    """C45: <lev>.stable.json (Polish, CHI_POLISH_SHAREDPAGES) lists the area pages with one content in
    every area that lists them; they come first. The engine skips a resident page below the returned
    index, so every area page index at or above it must be per-area, and below it stable. 0 = none."""
    import json
    path = lev_path + ".stable.json"
    if not os.path.exists(path):
        return 0
    stable = set(json.load(open(path))["stable_pages"])
    if not stable:
        return 0
    from levfile import Lev
    from mapinfo import SpoolInfo, SPOOLINFO
    lev = Lev.parse(open(lev_path, "rb").read())
    sp = SpoolInfo.parse(lev.inmem.get(SPOOLINFO).data)
    area_pages = {p for tp in sp.area_tpages for p in tp if p != 0xFF}
    end = max(stable) + 1
    bad = sorted(p for p in area_pages if (p < end) != (p in stable))
    if bad:
        raise SystemExit("stable pages %s are not the area pages below %d (mixed: %s)" % (sorted(stable), end, bad))
    return end


def extent_bytes(lba: int, size: int) -> bytes:
    return struct.pack("<I", lba) + struct.pack(">I", lba) + struct.pack("<I", size) + struct.pack(">I", size)


MISSION_BLK_LBA = 63177                         # DRIVER/MISSIONS/MISSION.BLK
LA_START = (376863, -217530)                    # mission opcode 0x13 player start (x, z)
# Driver 2 coordinates (a road tile among the tallest blocks, clear of collision
# boxes); converted to the scaled Driver 1 world with worldscale.to_d1.
_DRIVE = __import__("cityprofile").drive_start(__import__("cityprofile").P)     # C156: Driver 2's Take a Drive start
CHICAGO_START_D2 = (tuple(int(v) for v in os.environ["CHI_START"].split(","))
                    if os.environ.get("CHI_START") else tuple(_DRIVE[0]))
CHICAGO_START = worldscale.to_d1(*CHICAGO_START_D2)
CHICAGO_START_NIGHT = CHICAGO_START if os.environ.get("CHI_START") else worldscale.to_d1(*_DRIVE[1])
CHICAGO_ROT = _DRIVE[2]


FRONTEND_LBA, FRONTEND_BASE = 88, 0x801C0000   # FRONTEND.BIN, loaded at 0x801C0000 (QA-3)
MENU_ADDR = 0x9F082110                          # driver_chicago.c MENU_ADDR: row table (9 rows), labels
MENU_LIST = MENU_ADDR + 0xC0                    # driver_chicago.c MENU_LIST: the drawn struct list (two pages)


def menu_patches():
    """Take a Ride city menu with a 5th row CHICAGO (FRONTEND.BIN, disc user data). The row
    table moves to mod memory (the plugin fills 5 rows there: the overlay's table sits right
    before the cursor and the label/picture lists), the label list too (5 entries), the row
    count 4 -> 5 (table init 0x801C2644, label loop). The 5th row struct goes where the
    struct list ended (0x801CE038, y 370), the terminator into the old table, and the
    label text into the old table's rows."""
    import exe_patches
    with open(DISC_BIN, "rb") as f:
        raw = b""
        for k in range(39):
            f.seek((FRONTEND_LBA + k) * 2352 + 24); raw += f.read(2048)
    word = lambda a: struct.unpack_from("<I", raw, a - FRONTEND_BASE)[0]
    lo = MENU_ADDR & 0xFFFF
    code = [  # (address, expected instruction, new instruction)
        (0x801C41DC, "lui a0, 0x1d", "lui a0, 0x9F08"),
        (0x801C41E0, "addiu a0, a0, -0x1fb8", "addiu a0, a0, %#x" % lo),
        (0x801C41E4, "addiu a1, zero, 4", "addiu a1, zero, 9"),
        (0x801C4238, "lui v1, 0x1d", "lui v1, 0x9F08"),
        (0x801C4240, "addiu a2, v1, -0x1f64", "addiu a2, v1, %#x" % (lo + 0x50)),
        (0x801C4268, "slti v0, a0, 4", "slti v0, a0, 5"),
        (0x801C4374, "lui s2, 0x1d", "lui s2, 0x9F08"),
        (0x801C4384, "addiu a0, s2, -0x1fb8", "addiu a0, s2, %#x" % lo),
        # the drawn struct list (header + rows): base s0 -> mod memory, written by the plugin per page
        (0x801C435C, "lui s0, 0x1d", "lui s0, 0x9F08"),
        (0x801C4368, "addiu a1, s0, -0x2018", "addiu a1, s0, %#x" % (MENU_LIST & 0xFFFF)),
        (0x801C43B0, "addiu a0, s0, -0x2018", "addiu a0, s0, %#x" % (MENU_LIST & 0xFFFF)),
    ]
    words = []
    for a, old, new in code:
        o, n = exe_patches.asm(a, [old])[0], exe_patches.asm(a, [new])[0]
        if word(a) != o:
            raise SystemExit("FRONTEND %08X: %08X, expected %s" % (a, word(a), old))
        words.append((a, struct.pack("<I", o), struct.pack("<I", n), new))
    data = [
        (0x801CE038, struct.pack("<I", 0xFFFFFFFF), struct.pack("<I", 0x0172001A), "5th row struct: y 370, x 26"),
        (0x801CE048, raw[0xE048:0xE058], struct.pack("<4I", 0xFFFFFFFF, 0, 0, 0xFFFFFFFF), "struct list terminator"),
        (0x801CE058, raw[0xE058:0xE060], b"Chicago\0", "5th row label"),
    ]
    out = []
    for a, old, new, note in words + data:
        if raw[a - FRONTEND_BASE: a - FRONTEND_BASE + len(old)] != old:
            raise SystemExit("FRONTEND %08X differs from the expected bytes" % a)
        out += ["# FRONTEND %08X: %s" % (a, note), "[[patch]]", 'feature = "chicago-slot"', 'target = "disc_user"',
                "offset = %d" % (FRONTEND_LBA * 2048 + a - FRONTEND_BASE),
                'expected = "%s"' % hexbytes(old), 'replace = "%s"' % hexbytes(new), ""]
    return out


def c809_textref(img, base):
    """C809 (Infrastructure #328, 06.12.): assets/c809_textref.bin = the C209T text-reference table of the recompiler input this
    package is checked against (CHI_PATCHED_EXE, else disc/SLUS_008.42): 'C809', u32 count, count x (u32 address, u32 word) for
    every text word where that exe differs from the stock Driver 1 exe. The compiled-in c209_textref.inc comes from the SHARED
    disc exe, so probe exes with opt-in groups (probe 74: 68 words in 0x80030000-0x8003B000 + caves) were never blessed in
    end-user installs and every function holding one ran in the interpreter, one instruction per dispatch (laptop S0d Havana
    chase 110-160k interpreted instructions per game frame). The plugin reads this file only with CHI_C809_TR=1."""
    import c209_textref
    try:
        stock, sbase = exe_patches.load_exe(c209_textref.stock_exe())
    except Exception as e:                               # no stock exe on this PC: no table (the plugin keeps the compiled one)
        print("C809 text reference: skipped (%s)" % str(e)[:80])
        return
    if sbase != base:
        print("C809 text reference: skipped (load addresses differ)")
        return
    n = min(len(stock), len(img)) & ~3
    rows = [(base + i, struct.unpack_from("<I", img, i)[0]) for i in range(0, n, 4) if stock[i:i + 4] != img[i:i + 4]]
    os.makedirs(os.path.join(PKG, "assets"), exist_ok=True)
    with open(os.path.join(PKG, "assets", "c809_textref.bin"), "wb") as f:
        f.write(b"C809" + struct.pack("<I", len(rows)) + b"".join(struct.pack("<II", a & 0x1FFFFFFF, w) for a, w in rows))
    print("C809 text reference: %d words (CHI_C809_TR=1 uses them)" % len(rows))


def c709_patches():
    """C709 (Infrastructure #257, 27.11.): the Undercover apartment / answerphone screen was black with overlapping labels.
    Cause: exe_patches moved Driver 1's model pointer table (800 entries at 0x800A0E20) to NEW_BASE (feature model-table),
    but FRONTEND.BIN's own model draw (0x801CCA64 / 0x801CCA6C: lui t0, 0xA; addiu t0, t0, 0xE20; then lw s2, (t0 + 4 x
    model)) still reads the old table, which now holds C42's car rows: the flat's objects (TV, VCR, room) are never drawn,
    the frame is never cleared, so each label stays under the next one. The only old-table reference in FRONTEND.BIN
    (IVIEW.BIN has none). Fix: the two words point at NEW_BASE, in the model-table feature (off = Driver 1's own table and
    FRONTEND, consistent). CHI_C709=1 (package, default OFF). PS1-native (disc user data patch)."""
    if os.environ.get("CHI_C709") != "1":
        return []
    import exe_patches
    with open(DISC_BIN, "rb") as f:
        raw = b""
        for k in range(39):
            f.seek((FRONTEND_LBA + k) * 2352 + 24); raw += f.read(2048)
    nb = exe_patches.NEW_BASE
    code = [(0x801CCA64, 0x3C08000A, 0x3C080000 | ((nb + 0x8000) >> 16) & 0xFFFF, "C709: lui t0, NEW_BASE hi (model table)"),
            (0x801CCA6C, 0x25080E20, 0x25080000 | (nb & 0xFFFF), "C709: addiu t0, t0, NEW_BASE lo")]
    out = []
    for a, old, new, note in code:
        if struct.unpack_from("<I", raw, a - FRONTEND_BASE)[0] != old:
            raise SystemExit("FRONTEND %08X: expected %08X (C709)" % (a, old))
        out += ["# FRONTEND %08X: %s" % (a, note), "[[patch]]", 'feature = "model-table"', 'target = "disc_user"',
                "offset = %d" % (FRONTEND_LBA * 2048 + a - FRONTEND_BASE),
                'expected = "%s"' % hexbytes(struct.pack("<I", old)), 'replace = "%s"' % hexbytes(struct.pack("<I", new)), ""]
    return out


def c710_patches():
    """C710 (Infrastructure #259, 28.11.): Undercover 'Load Saved Game' resumed at Miami's first ladder step. FRONTEND.BIN reads
    the 0x1E00-byte save block from the card to 0x800A083C (0x801C6F94 / 0x801C7E60; word 0 = -1 check 0x801C702C) and Driver 1's
    Undercover start (0x80024C88 / 98) takes the 16-byte ladder state {progress, step, city, counter} from that buffer's start. C48
    moved only the exe's two reads to 0x800A0CF0 (save offset 0x4B4 = {0, 0, 0x7FFFFFFF, 0}) -> ladder step 0 after every load.
    Fix: FRONTEND's three buffer words follow C48 (0x83C -> 0xCF0; buffer 0x800A0CF0..0x800A2AF0: beyond Driver 1's own range only
    shadow quads / tyre tracks, reset at level start by FUN_80029980; no other disc file references the buffer). The card format and
    the save source (0x800868DC, op 6 at 0x801C7FA0) are unchanged, so saves made before the fix load right. Feature model-table
    (off = Driver 1's exe read + FRONTEND, as before). CHI_C710=1 (package, default OFF). PS1-native (disc user data patch)."""
    if os.environ.get("CHI_C710") != "1":
        return []
    import exe_patches
    to = [n for pc, _o, n, _d in exe_patches.ROAD_LIMIT if pc == 0x80024C88][0] & 0xFFFF   # C48's read offset (0x0CF0)
    with open(DISC_BIN, "rb") as f:
        raw = b""
        for k in range(39):
            f.seek((FRONTEND_LBA + k) * 2352 + 24); raw += f.read(2048)
    code = [(0x801C6F94, 0x24A5083C, "C710: card load buffer (addiu a1, a1, 0x83c) -> C48's 0x800A0CF0"),
            (0x801C702C, 0x8C43083C, "C710: its word-0 check (lw v1, 0x83c(v0)) -> 0x800A0CF0"),
            (0x801C7E60, 0x2450083C, "C710: card load buffer (addiu s0, v0, 0x83c) -> 0x800A0CF0")]
    out = []
    for a, old, note in code:
        if struct.unpack_from("<I", raw, a - FRONTEND_BASE)[0] != old:
            raise SystemExit("FRONTEND %08X: expected %08X (C710)" % (a, old))
        new = (old & 0xFFFF0000) | to
        out += ["# FRONTEND %08X: %s" % (a, note), "[[patch]]", 'feature = "model-table"', 'target = "disc_user"',
                "offset = %d" % (FRONTEND_LBA * 2048 + a - FRONTEND_BASE),
                'expected = "%s"' % hexbytes(struct.pack("<I", old)), 'replace = "%s"' % hexbytes(struct.pack("<I", new)), ""]
    return out


def start_patches():
    """Move every LA mission start (opcode 0x13 x z) to downtown Chicago."""
    with open(DISC_BIN, "rb") as f:
        f.seek(MISSION_BLK_LBA * 2352)
        raw = f.read(40 * 2352)
    blk = b"".join(raw[k * 2352 + 24: k * 2352 + 24 + 2048] for k in range(40))
    want = struct.pack("<ii", *LA_START)
    out = []
    at = blk.find(want)
    while at != -1:
        if struct.unpack_from("<i", blk, at - 4)[0] == 0x13:
            out += ["# MISSION.BLK +0x%X: player start (opcode 0x13) LA -> Chicago downtown" % at,
                    "[[patch]]", 'feature = "chicago-la"', 'target = "disc_user"',
                    "offset = %d" % (MISSION_BLK_LBA * 2048 + at),
                    'expected = "%s"' % hexbytes(want),
                    'replace = "%s"' % hexbytes(struct.pack("<ii", *CHICAGO_START)), ""]
        at = blk.find(want, at + 1)
    if not out:
        raise SystemExit("LA start position not found in MISSION.BLK")
    return out


def night_differs(on, args, ext, asset):
    """C147 (3): <night level><ext> as a *_night asset when it differs from the day level's (per-time civilians)."""
    d_, n_ = (args.chicago + ext) if args.chicago else None, (args.night + ext) if args.night else None
    if on and d_ and n_ and os.path.exists(d_) and os.path.exists(n_) and open(d_, "rb").read() != open(n_, "rb").read():
        shutil.copyfile(n_, asset)
        print("d2 civilians: night %s differs -> %s" % (ext, asset))
    elif os.path.exists(asset):
        os.remove(asset)


def c129_roads(adir):
    """C129: the city's Driver 2 road lumps (STRAIGHTS2 / CURVES2 / JUNCTIONS2_NEW as stored, c129/export_roads.py layout)
    for the plugin's civ-AI core: "C129", D1 offset x / z (worldscale: D1 = round(D2 x 1.32) + offset), "D2RD", counts,
    records. Read from the player's D2 disc LEV (inputs). CHI_C129_ROADS=0: none."""
    asset = os.path.join(adir, "c129_roads.bin")
    if os.environ.get("CHI_C129_ROADS", "1") == "0":
        if os.path.exists(asset):
            os.remove(asset)
        return
    import cityprofile as cp_, worldscale as ws
    from levfile import Lev
    lev = Lev.parse(open(inputs.path(cp_.P.lev_day), "rb").read())
    L = {l.type: l.data for sec in (lev.loadtime, lev.inmem) for l in sec.lumps}
    parts = []
    for t, size in ((40, 28), (41, 28), (43, 12)):
        n = struct.unpack_from("<i", L[t], 0)[0]
        parts.append((n, L[t][4: 4 + n * size]))
    blob = b"C129" + struct.pack("<2i", ws.OFFSET_X, ws.OFFSET_Z) + b"D2RD" + struct.pack("<3i", *(n for n, _ in parts))
    blob += b"".join(d for _, d in parts)
    open(asset, "wb").write(blob)
    print("c129: %s roads %d / %d / %d -> %s (%d B)" % (cp_.P.name, parts[0][0], parts[1][0], parts[2][0], asset, len(blob)))


def c274_chairs(adir):
    """C274 (Infrastructure #82 09.11.; package CHI_C274=1): Driver 2's own seats for the seated pedestrians (REDRIVER2
    pedest.c ProcessChairLump / FindSeated: LUMP_CHAIR 33 = SEATED_PEDESTRIANS {int x, z; short rotation; char index, pad},
    ended by rotation 9999 - the same record Driver 1's chair lump uses). The converter copies the base city's (LA's) chair
    lump into the Driver 2 levels, so Driver 1 seated LA's bench sitters into Driver 2's water / buildings. Blob: "C274",
    D1 offset x / z (worldscale), count, the records in Driver 2 units (the plugin converts and points 0x800976CC at them).
    Read from the player's D2 disc LEV (inputs). CHI_C274=0: no file (default on since #82's tests)."""
    asset = os.path.join(adir, "c274_chairs.bin")
    if os.environ.get("CHI_C274", "1") == "0":
        if os.path.exists(asset):
            os.remove(asset)
        return
    import cityprofile as cp_, worldscale as ws
    from levfile import Lev
    lev = Lev.parse(open(inputs.path(cp_.P.lev_day), "rb").read())
    L = {l.type: l.data for sec in (lev.loadtime, lev.inmem) for l in sec.lumps}
    d = L.get(33, b"")
    recs = []
    for o in range(0, len(d) - 11, 12):
        x, z, rot, idx, pad = struct.unpack_from("<iihbb", d, o)
        if rot == 9999:
            break
        recs.append(struct.pack("<iih2x", x, z, rot))
    blob = b"C274" + struct.pack("<3i", ws.OFFSET_X, ws.OFFSET_Z, len(recs)) + b"".join(recs)
    open(asset, "wb").write(blob)
    print("c274: %s seats %d -> %s" % (cp_.P.name, len(recs), asset))


def c911_sea(adir, lev):
    """C911 (Infrastructure #415 23.12., user probe 83: with Extra draw the water must reach the horizon, the sky stays): the
    open water of this city's level as rectangles (asset c911_sea.bin, c911_sea.py, read by the plugin's CHI_C911=1). Package
    CHI_C911=1 only (default off: no file); made from the converted level itself, its Extra draw twin when there is one."""
    asset = os.path.join(adir, "c911_sea.bin")
    if os.path.exists(asset):
        os.remove(asset)
    if os.environ.get("CHI_C911") != "1" or not lev or not os.path.exists(lev):
        return
    import re
    import c911_sea as c911_
    xd = re.sub(r"_(day|night)\.lev$", r"_xd_\1.lev", lev)
    c911_.build(xd if os.path.exists(xd) else lev, asset)


def c786_nofloor(adir):
    """C786 (Infrastructure #304 03.12., user probe 70: peds walking on the sea beside Havana's Malecon wall): Driver 2's
    pavement surface runs past the drawn floor where a promenade meets the water; c786_floor.py lists the 64-unit pavement
    points next to real water without a floor polygon (asset c786_nofloor.bin, read by the plugin's CHI_C786=1). Package
    CHI_C786=1 only (default off: no file); from the player's D2 disc LEV (inputs)."""
    asset = os.path.join(adir, "c786_nofloor.bin")
    if os.path.exists(asset):
        os.remove(asset)
    if os.environ.get("CHI_C786") != "1":
        return
    import cityprofile as cp_
    import c786_floor
    c786_floor.build(inputs.path(cp_.P.lev_day), asset, log=lambda m: print("%s (%s)" % (m, cp_.P.name)))


def c362_shadow(adir):
    """C362 (Infrastructure #117 11.11.): car_shadow.bin = Driver 2's shadow quad (cPoints after FixCarCos x 1.32, physics
    frame) of every model of the 4 Driver 2 cities (chicago/c362/carshadow.py; read from the player's D2 discs). The plugin
    uses it only with CHI_C362=1 (runtime); CHI_C362=0 here: no file."""
    asset = os.path.join(adir, "car_shadow.bin")
    if os.environ.get("CHI_C362") == "0":
        if os.path.exists(asset):
            os.remove(asset)
        return
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "c362"))
    import carshadow
    open(asset, "wb").write(carshadow.blob())


def c291_traffic_thrust(cos_asset, lev_path):
    """C291 (Infrastructure #84 09.11.; package CHI_C291=1): the traffic models' cosmetics rows (file rows 5..9 = runtime rows
    1..5 = resident models 1..5) carry Driver 1's unused 4096 at +96; the player choices carry their Driver 2 thrust there
    (R35, polish_cosmetics.thrust_scale). A car Tanner takes (C204 1b) drives on its model's row (plugin C291 reads +96):
    each traffic row gets its own model's thrust from the city's LCF. The model of each row comes from the level's
    <lev>.cbx.bin (C150, kind 0 = resident model 1..5 -> Driver 2 model); no sidecar = unchanged."""
    import polish_cosmetics
    cbx = lev_path + ".cbx.bin"
    if not os.path.exists(cbx):
        print("C291: %s missing, traffic rows keep 4096" % cbx)
        return
    b = open(cbx, "rb").read()
    magic, ver, n = struct.unpack_from("<3i", b, 0)
    rows = [struct.unpack_from("<7h", b, 12 + 14 * i) for i in range(n)] if magic == 0x31584243 else []
    d2 = polish_cosmetics.d2_models(inputs.read(__import__("cityprofile").P.lcf))
    cos = bytearray(open(cos_asset, "rb").read())
    done = []
    for kind, idx, d2m, *_ in rows:
        r = 4 + idx
        if kind != 0 or not 1 <= idx <= 5 or d2m not in d2 or 100 * r + 98 > len(cos):
            continue
        if struct.unpack_from("<h", cos, 100 * r + 96)[0] != 4096:
            continue
        v = polish_cosmetics.thrust_scale(d2[d2m])
        struct.pack_into("<h", cos, 100 * r + 96, v)
        done.append((idx, d2m, v))
    open(cos_asset, "wb").write(bytes(cos))
    print("C291: traffic rows thrust (model, D2 model, scale) %s -> %s" % (done, os.path.basename(cos_asset)))


def c687_copy(src, dst):
    """C687 (Infrastructure #240): CHI_C687=1 -> the specials' low (far) model floors rebuilt along the near model's UNDER
    layout (c687_lowunder.py; buses / trucks / every ALL BUSES vehicle), else a plain copy (default OFF)"""
    if os.environ.get("CHI_C687") == "1":
        import c687_lowunder
        c687_lowunder.apply_file(src, dst)
    else:
        shutil.copyfile(src, dst)


def city_assets(day, night, adir, xd_src=None):
    """M3: the per-city car / specials / damage / cosmetics assets of one Driver 2 city into adir (assets/ for Chicago,
    assets/havana/ for Havana). Returns (cars, d2ply): the car-set CITY word (day | night << 8 | 0x10000) and whether the
    levels carry Driver 2 player cars. Body moved unchanged from main() (Chicago's package stays byte-identical)."""
    xd_src = xd_src or {}
    import heapcheck                       # C902 (#401): level heap budget (CHI_C902=1, default OFF)
    heapcheck.check([day, night] + list(xd_src.values()))
    args = argparse.Namespace(chicago=day, night=night)
    # C42 step 1: a level with Driver 2 traffic cars carries <lev>.dmg.bin (polish_cars damage blob:
    # civ verts 900 B at 0, civ polys 1260 B at 2100); its civ part goes into the package and the
    # level's car-set city becomes 4 (the exe's table entry 4 points at the plugin-written copy)
    dmg_asset = os.path.join(adir, "dmg_civ.bin")
    # C42 engine step (17.10.): an all-Driver 2 level (CHI_POLISH_D2CARS=1) carries 5040 B = civ 2160 + player rows
    # (verts 4 x 300 + polys 4 x 420) -> assets/dmg_player.bin (the plugin points player table entry 4 at it)
    ply_asset = os.path.join(adir, "dmg_player.bin")
    d2ply = {}
    d2civ = {}
    for tag, lev_path in (("day", args.chicago), ("night", args.night)):
        dmg = [q for q in (lev_path + ".dmg.bin", os.path.splitext(lev_path)[0] + ".dmg.bin")
               if os.path.exists(q)] if lev_path else []
        if dmg:                                  # polish_cars names it <name>.dmg.bin
            blob = open(dmg[0], "rb").read()
            if len(blob) == 2160:                # polish_carmix: the civ rows only (verts 900 + polys 1260)
                d2civ[tag] = blob
            elif len(blob) == 5040:              # convert.py, car set d2: civ 2160 + player 2880
                d2civ[tag], d2ply[tag] = blob[:2160], blob[2160:]
            elif len(blob) == 6480:              # C42 r3 (b), six resident models: civ 5 x (300 + 420) + player 2880
                d2civ[tag], d2ply[tag] = blob[:3600], blob[3600:]
            elif len(blob) >= 3360:
                d2civ[tag] = blob[0:900] + blob[2100:3360]
            else:
                raise SystemExit("%s: unexpected damage blob size %d" % (dmg[0], len(blob)))
    dmgn_asset = os.path.join(adir, "dmg_civ_night.bin")   # C147 (3): the night civilians' table when it differs
    if d2civ:
        open(dmg_asset, "wb").write(d2civ.get("day", next(iter(d2civ.values()))))
        if "day" in d2civ and "night" in d2civ and d2civ["day"] != d2civ["night"]:
            open(dmgn_asset, "wb").write(d2civ["night"])
            print("d2 civilians: night set differs -> %s" % dmgn_asset)
        elif os.path.exists(dmgn_asset):
            os.remove(dmgn_asset)
    else:
        for a_ in (dmg_asset, dmgn_asset):
            if os.path.exists(a_):
                os.remove(a_)
    if d2ply:
        if len(set(d2ply.values())) > 1 or len(d2ply) != len(d2civ):
            raise SystemExit("day and night levels carry different Driver 2 player cars (build both with CHI_POLISH_D2CARS=1)")
        open(ply_asset, "wb").write(next(iter(d2ply.values())))
        print("d2 player cars: player damage rows (2880 B) -> assets/dmg_player.bin")
    elif os.path.exists(ply_asset):
        os.remove(ply_asset)
    box_asset = os.path.join(adir, "car_boxes.bin")   # C42E: player collision boxes (convert .box.bin)
    box_src = [q + ".box.bin" for q in (args.chicago, args.night) if q and os.path.exists(q + ".box.bin")]
    if d2ply and box_src:
        shutil.copyfile(box_src[0], box_asset)
    elif os.path.exists(box_asset):
        os.remove(box_asset)
    cbx_asset = os.path.join(adir, "car_cbx.bin")     # C150: per-model car-car boxes (Polish <lev>.cbx.bin, CBX1)
    cbx_src = [q + ".cbx.bin" for q in (args.chicago, args.night) if q and os.path.exists(q + ".cbx.bin")]
    if d2ply and cbx_src and os.environ.get("CHI_C150_DATA", "1") != "0":
        shutil.copyfile(cbx_src[0], cbx_asset)
    elif os.path.exists(cbx_asset):
        os.remove(cbx_asset)
    night_differs(d2ply and cbx_src and os.environ.get("CHI_C150_DATA", "1") != "0", args, ".cbx.bin",
                  os.path.join(adir, "car_cbx_night.bin"))
    lvl_asset = os.path.join(adir, "dmg_levels.bin")   # C42 r3: D2 per-polygon damage kinds (.lvl.bin)
    lvl_src = [q + ".lvl.bin" for q in (args.chicago, args.night) if q and os.path.exists(q + ".lvl.bin")]
    if d2ply and lvl_src:
        shutil.copyfile(lvl_src[0], lvl_asset)
    elif os.path.exists(lvl_asset):
        os.remove(lvl_asset)
    night_differs(d2ply and lvl_src, args, ".lvl.bin", os.path.join(adir, "dmg_levels_night.bin"))
    if d2ply and lvl_src and os.environ.get("CHI_C790") == "1":   # C790 (#309): player damage rows vs the car pages
        import c790_dmgrows
        for q_, lev_ in ((lvl_asset, lvl_src[0][:-len(".lvl.bin")]), (os.path.join(adir, "dmg_levels_night.bin"), night)):
            if lev_ and os.path.exists(q_):
                c790_dmgrows.apply_file(q_, q_, lev_, c790_dmgrows.d2_source(lev_))
    for tag_, x_ in xd_src.items():                 # C101: the xd levels' specials (area placement differs)
        if d2ply and os.path.exists(x_ + ".spc.bin"):
            c687_copy(x_ + ".spc.bin", os.path.join(adir, "specials_xd_%s.bin" % tag_))
    # C334 (#106): full-size originals of the halved textures (convert CHI_C334_HRT=1 -> <lev>.hrt.bin; disc-derived,
    # package only) for the Mods option 'Full-quality city textures' (PC / Vulkan). No sidecar = no asset.
    for tag_, lev_ in (("day", day), ("night", night), ("xd_day", xd_src.get("day")), ("xd_night", xd_src.get("night"))):
        hrt_asset = os.path.join(adir, "hires_%s.hrt" % tag_)
        if lev_ and os.path.exists(lev_ + ".hrt.bin"):
            shutil.copyfile(lev_ + ".hrt.bin", hrt_asset)
        elif os.path.exists(hrt_asset):
            os.remove(hrt_asset)
    # C147 (2): Driver 2's palette-cycling neon (Polish .cyc.bin "CYC1": texture page / index per level variant)
    for tag_, lev_ in (("day", day), ("night", night), ("xd_day", xd_src.get("day")), ("xd_night", xd_src.get("night"))):
        cyc_asset = os.path.join(adir, "colcycle_%s.bin" % tag_)
        if os.path.exists(cyc_asset):
            os.remove(cyc_asset)
        if lev_ and os.path.exists(lev_) and os.environ.get("CHI_C147_CYCLE", "1") != "0":
            import polish_cycle                       # Polish's table (REDRIVER2 objanim.c) on this level's TEXINFO
            ents = polish_cycle.entries(open(lev_, "rb").read(), __import__("cityprofile").P.name)
            if ents:
                blob = struct.pack("<4sI", b"CYC1", len(ents))
                for name_, p_, k_, par_ in ents:
                    blob += name_.encode("latin-1")[:12].ljust(12, b"\0") + struct.pack("<8h", p_, k_, *par_)
                open(cyc_asset, "wb").write(blob)
        # C746 (#277): the cycling textures' Driver 2 palettes (CHI_C746=1 package; the plugin's CHI_C746=1 finds their CLUT
        # rows by content in every area; default off = no asset = C147 as before)
        c746_asset = os.path.join(adir, "colcycle_%s.c746" % tag_)
        if os.path.exists(c746_asset):
            os.remove(c746_asset)
        if lev_ and os.path.exists(lev_) and os.environ.get("CHI_C746") == "1" and os.environ.get("CHI_C147_CYCLE", "1") != "0":
            import polish_cycle
            polish_cycle.write_c746(c746_asset, __import__("cityprofile").P.name, "night" in tag_)
    if d2ply:
        c129_roads(adir)                            # C129: D2 road lumps for the plugin's traffic core
        c274_chairs(adir)                           # C274: D2 seats for the seated peds (CHI_C274=0: none)
        c786_nofloor(adir)                          # C786: no-floor pavement by the water (package CHI_C786=1 only)
        c911_sea(adir, args.chicago)                # C911: open water for the far sheet (package CHI_C911=1 only)
        c362_shadow(adir)                           # C362: Driver 2's shadow quad per car model (plugin CHI_C362)
    for tag_, lev_ in (("day", args.chicago), ("night", args.night)):   # C42 r3 (c): regional specials per level
        spc_asset = os.path.join(adir, "specials_%s.bin" % tag_)   # (their area-page placement differs)
        if d2ply and lev_ and os.path.exists(lev_ + ".spc.bin"):
            c687_copy(lev_ + ".spc.bin", spc_asset)
        elif os.path.exists(spc_asset):
            os.remove(spc_asset)
        sps_asset = os.path.join(adir, "spcshadow_%s.bin" % tag_)   # C102: the specials' shadow quads (SPS1)
        if d2ply and lev_ and os.path.exists(lev_ + ".sps.bin"):
            shutil.copyfile(lev_ + ".sps.bin", sps_asset)
        elif os.path.exists(sps_asset):
            os.remove(sps_asset)
        pps_asset = os.path.join(adir, "plrshadow_%s.bin" % tag_)  # C138: the player cars' D2 shadow quads (Polish PPS1)
        if d2ply and lev_ and os.path.exists(lev_ + ".pps.bin"):
            shutil.copyfile(lev_ + ".pps.bin", pps_asset)
        elif os.path.exists(pps_asset):
            os.remove(pps_asset)
        spt_asset = os.path.join(adir, "spctwist_%s.bin" % tag_)   # C82: the specials' twistRateY (Polish SPT1)
        if d2ply and lev_ and os.path.exists(lev_ + ".spt.bin"):
            shutil.copyfile(lev_ + ".spt.bin", spt_asset)
        elif os.path.exists(spt_asset):
            os.remove(spt_asset)
        spd_asset = os.path.join(adir, "specdmg_%s.bin" % tag_)   # Q45 B: specials' DentCar level rows
        if d2ply and lev_ and os.path.exists(lev_ + ".spd.bin"):
            shutil.copyfile(lev_ + ".spd.bin", spd_asset)
        elif os.path.exists(spd_asset):
            os.remove(spd_asset)
    sfx_asset = os.path.join(adir, "car_sfx.bin")      # C42 r3 (e): Driver 2 car engine sounds
    if d2ply and os.environ.get("CHI_CAR_SFX", "1") != "0":
        open(sfx_asset, "wb").write(car_sfx_v2() if CAR_SFX_V2 else car_sfx())
        print("car sounds: Driver 2 banks %s -> %s" % (CAR_SFX_BANKS, sfx_asset))
    elif os.path.exists(sfx_asset):
        os.remove(sfx_asset)
    nmap_asset = os.path.join(adir, "car_sfx_night_map.bin")   # C147 (3): night civilians' bank map (28 B)
    if d2ply and CAR_SFX_V2 and CAR_SFX_NIGHT_MAP and os.path.exists(sfx_asset):
        open(nmap_asset, "wb").write(CAR_SFX_NIGHT_MAP)
        print("car sounds: night civilian bank map %s" % list(CAR_SFX_NIGHT_MAP[:8]))
    elif os.path.exists(nmap_asset):
        os.remove(nmap_asset)
    whl_asset = os.path.join(adir, "car_wheels.bin")   # C42 r3: wheel size per car (convert .whl.bin)
    whl_src = [q + ".whl.bin" for q in (args.chicago, args.night) if q and os.path.exists(q + ".whl.bin")]
    if d2ply and whl_src:
        shutil.copyfile(whl_src[0], whl_asset)
    elif os.path.exists(whl_asset):
        os.remove(whl_asset)
    night_differs(d2ply and whl_src, args, ".whl.bin", os.path.join(adir, "car_wheels_night.bin"))
    cday = 4 if "day" in d2civ else car_set_city(args.chicago)
    cnight = 4 if "night" in d2civ else (car_set_city(args.night) if args.night else 3)
    cars = cday | cnight << 8 | 0x10000
    # C42 / C53: a car set 4 level (Driver 2 cars) needs its cosmetics rows (8 x 100 B: wheels, lights;
    # Polish's polish_cosmetics.py), written by the plugin to 0x800A16A0 where the exe's base table points
    for tag, cset in (("day", cday), ("night", cnight)):
        cos_asset = os.path.join(adir, "cosmetics_%s.bin" % tag)
        if cset == 4:
            src = os.environ.get("CHI_COSMETICS_" + tag.upper())
            lev_path = args.chicago if tag == "day" else args.night
            if not src and lev_path and os.path.exists(lev_path + ".cos.bin"):
                src = lev_path + ".cos.bin"          # C42 engine step: the level's own rows (convert.py, car set d2)
            if not src:                      # Option A: made from the player's discs (D2 LCF + LEV, D1 exe)
                import polish_cosmetics
                gen = os.path.join(inputs.CACHE, "package")
                os.makedirs(gen, exist_ok=True)
                src = polish_cosmetics.build(inputs.path(__import__("cityprofile").P.lcf), gen)[0][tag]
            if not os.path.exists(src) or os.path.getsize(src) not in (800, 1000):   # 8 rows, 10 with six resident models (c42m)
                raise SystemExit("car set 4 (%s) needs 800- or 1000-B cosmetics rows: %s" % (tag, src))
            shutil.copyfile(src, cos_asset)
            if os.environ.get("CHI_C291", "1") != "0" and lev_path:   # default ON since #84 10.11.
                c291_traffic_thrust(cos_asset, lev_path)
        elif os.path.exists(cos_asset):
            os.remove(cos_asset)
    print("car sets (CITY of the damage tables): day %d, night %d" % (cars & 0xFF, (cars >> 8) & 0xFF))
    return cars, d2ply


HAVANA_DIR = "havana"                           # M3: assets/havana/ = Havana's per-city assets (plugin: driver_chicago.c)


# C206 (Infrastructure #26, 06.11.): Take a Ride selector pictures for the rows without a Driver 1 picture of their own
# (Chicago, Havana, Las Vegas, Rio, Newtown, Desert, Interview). Design's generator design/previews/make_c206.py makes them
# from the player's discs (D2 loading screens + sky panoramas, D1 Training pictures; deterministic) at package time: no
# pixels ship. NEWTOWN derives from the user's own image chicago/work/design_src/c206/newtown_user_ref.png (git-ignored):
# skipped cleanly when missing (the row keeps LA's picture). Output assets/c206/NAME.bin = 128 x 228 4-bit block (14592 B)
# + 16-colour CLUT (32 B); the plugin uploads one over LA2's VRAM slot while its row is highlighted. CHI_C206=1 (default off
# while in progress): with it on the older per-city preview.bin / chicago_preview.bin are not written (this set replaces them).
# C206 v6 (Infrastructure #29 06.11., design/previews/README 'C206 v4' wiring + 'C206 v6' sources): the four D2 cities from Driver 2's
# own front-end city select (DRIVER2/DATA/CITY.RAW + CITYBACK.RAW, read from the D2 disc through inputs / psxiso), + the two page
# rows' covers D1CITIES (Driver 1's MLOAD.TIM) / D2CITIES (Driver 2's FELOAD.TIM)
C206_NAMES = ("CHICAGO", "HAVANA", "VEGAS", "RIO", "NEWTOWN", "DESERT", "INTERVIEW", "D1CITIES", "D2CITIES",
              "CHICAGO_MP", "HAVANA_MP", "VEGAS_MP", "RIO_MP", "RIO_TRACK")   # #353: the MP maps (only with MP sets)
C206_GEN = os.path.join(HERE, "..", "design", "previews", "make_c206.py")
C206_NT_REF = os.path.join(HERE, "work", "design_src", "c206", "newtown_user_ref.png")


def c206_on() -> bool:
    return os.environ.get("CHI_C206", "0") == "1"


# C206 8-bit (Infrastructure #38 06.11., user review of probe 41: 'colours missing'): CHI_C206_BPP=8 writes the cities, Newtown
# and the two page covers as 8-bit pictures (NAME.bin = 128 x 228 bytes + 256-entry CLUT = 29696 B; the plugin draws them with
# LA's quad in 8-bit mode); Desert / Interview stay Driver 1's own 4-bit pictures. 4 = the 16-colour pictures (14592 + 32 B).
# Default 8 since its tests passed (runner c206_previews / c213_menu, Infrastructure #38 06.11.).
def c206_bpp() -> str:
    return "4" if os.environ.get("CHI_C206_BPP", "8") == "4" else "8"


# runs the generator's own main (main6 / main3 / main2 / main, whichever is newest) into OUT; without the Newtown source image the
# generator's Newtown step is stubbed and its outputs dropped (the generator itself needs the image)
_C206_DRIVER = r"""
import os, sys
from pathlib import Path
out, no_nt, bpp = sys.argv[1], sys.argv[2] == "1", sys.argv[3]
sys.argv = ["make_c206.py"] + (["--bpp", bpp] if bpp != "4" else []) + [out]
import make_c206 as m
if no_nt:
    import numpy as np
    if hasattr(m, "newtown2"): m.newtown2 = lambda *a, **k: (np.zeros((m.H, m.W), np.uint8), None)
    if hasattr(m, "make_newtown"): m.make_newtown = lambda *a, **k: (np.zeros((m.H, m.W), np.uint8), None)
    if hasattr(m, "refs_clean"): m.refs_clean = lambda *a, **k: None
    if hasattr(m, "v4_newtown"): m.v4_newtown = lambda *a, **k: (np.zeros((m.H, m.W), np.uint8), [(0, 0, 0)] * 16)
main = getattr(m, "main6", None) or getattr(m, "main3", None) or getattr(m, "main2", None) or m.main
main()
if no_nt:
    for f in Path(out).glob("NEWTOWN*"): f.unlink()
if os.environ.get("CHI_353_PICS") == "1":   # #353 MAPS: the MP maps = Driver 2's loading screens LOAD<city>.TIM (v5: the window
    # below the logo + the city's own sky strip, probe 42's pictures for the story rows before v6's city select); Rio Track = the
    # left window of LOADRIO (the stadium / bay scene) with Rio's strip
    for n, c in (("CHICAGO_MP", "CHICAGO"), ("HAVANA_MP", "HAVANA"), ("VEGAS_MP", "VEGAS"), ("RIO_MP", "RIO"), ("RIO_TRACK", None)):
        key, x0, sky = m.V5_CITIES[c] if c else ("RIO", 20, m.V5_CITIES["RIO"][2])
        idx, pal = m.v5_city(m.tim_rgb("DRIVER2/GFX/LOAD%s.TIM" % key, ("d2_disc1", "d2_disc2")), x0, sky)
        m.save(idx, pal, Path(out), n)
"""


def c206_assets(adir: str) -> list:
    """C206 pictures -> adir/c206/NAME.bin; returns the names written. Off / generator failure: the folder is removed and
    every row keeps its Driver 1 picture (a menu picture never stops a package build)."""
    import subprocess
    import tempfile
    dst = os.path.join(adir, "c206")
    shutil.rmtree(dst, ignore_errors=True)
    if not c206_on():
        return []
    no_nt = not os.path.exists(C206_NT_REF) or os.environ.get("CHI_C206_NO_NEWTOWN") == "1"   # test: as if the image is missing
    tmp = tempfile.mkdtemp(prefix="c206_", dir=inputs.CACHE if os.path.isdir(inputs.CACHE) else None)
    try:
        env_ = dict(os.environ)
        if any(os.environ.get(k + "_DAY") for _n, _d, k in MP_CITIES):
            env_["CHI_353_PICS"] = "1"                   # #353: + the MP maps' pictures
        r = subprocess.run([sys.executable, "-c", _C206_DRIVER, tmp, "1" if no_nt else "0", c206_bpp()],
                           cwd=os.path.dirname(C206_GEN), capture_output=True, text=True, env=env_)
        if r.returncode:
            print("C206 previews: generator failed, rows keep LA's picture: %s" % (r.stderr or r.stdout).strip()[-400:])
            return []
        os.makedirs(dst, exist_ok=True)
        done = []
        for n in C206_NAMES:
            b, c = os.path.join(tmp, n + ".4bit"), os.path.join(tmp, n + ".clut")
            b8 = os.path.join(tmp, n + ".8bit")                   # C206 8-bit picture (CHI_C206_BPP=8)
            if os.path.exists(b8):
                b = b8
            if not (os.path.exists(b) and os.path.exists(c)):
                continue
            blk, clut = open(b, "rb").read(), open(c, "rb").read()
            if (len(blk), len(clut)) not in ((64 * 228, 32), (128 * 228, 512)):
                print("C206 previews: %s has unexpected sizes %d / %d, skipped" % (n, len(blk), len(clut)))
                continue
            open(os.path.join(dst, n + ".bin"), "wb").write(blk + clut)
            done.append(n)
        print("C206 previews: %s%s" % (" ".join(done) or "none", " (no Newtown source image: Newtown keeps LA's)" if no_nt else ""))
        return done
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


# C909 (Infrastructure #417 23.12.): five cut-out city pictures in Driver 1's style (Chicago, Havana, Las Vegas, Rio, Newtown), made
# here from the player's discs by design/previews/c909/make_c909.py -> assets/c206/C909_NAME.bin (4-bit block 14592 B + CLUT 32 B).
# CHI_C909=1 (default off) here AND at run time. Runs after c206_assets (which empties the folder). No disc 2, a failed or missing
# picture: that file is left out and the row keeps its C206 picture; never stops a package build.
C909_GEN = os.path.join(HERE, "..", "design", "previews", "c909", "make_c909.py")
C909_NAMES = ("CHICAGO", "HAVANA", "VEGAS", "RIO", "NEWTOWN")


def c909_assets(adir: str) -> list:
    import subprocess
    import tempfile
    if os.environ.get("CHI_C909", "0") != "1":
        return []
    done, tmp = [], None
    try:
        tmp = tempfile.mkdtemp(prefix="c909_", dir=inputs.CACHE if os.path.isdir(inputs.CACHE) else None)
        r = subprocess.run([sys.executable, C909_GEN, tmp], cwd=os.path.dirname(C909_GEN), stdin=subprocess.DEVNULL, capture_output=True,
                           text=True, errors="replace", timeout=900)
        print((r.stdout if r.returncode == 0 else r.stderr or r.stdout).strip()[-900:])
        dst = os.path.join(adir, "c206")
        os.makedirs(dst, exist_ok=True)
        for n in C909_NAMES:
            b, c = os.path.join(tmp, n + ".4bit"), os.path.join(tmp, n + ".clut")
            if not (os.path.exists(b) and os.path.exists(c)):
                continue
            data = open(b, "rb").read() + open(c, "rb").read()
            if len(data) == 64 * 228 + 32:
                open(os.path.join(dst, "C909_" + n + ".bin"), "wb").write(data)
                done.append(n)
    except Exception as e:                               # a menu picture never stops a package build
        print("C909 pictures: %s" % e)
    finally:
        if tmp:
            shutil.rmtree(tmp, ignore_errors=True)
    print("C909 pictures: %s%s" % (" ".join(done) or "none", "" if len(done) == 5 else " (the other rows keep their C206 picture)"))
    return done


# C204 1c (Infrastructure #28, 06.11.): Driver 2's 3D Tanner for the 'On foot (Driver 2)' option. CHI_TANNER=1 runs
# tanner_asset.py at package time: it reads the player's Driver 2 disc (inputs.py: d2_CHICAGO.LEV day = the single source,
# identical in every D2 city; d2_VOICES2.BLK) into assets/tanner.tpk (16 parts x1.32, TAN8F / TANFLIP3 block, motion capture
# 0-7, VOICES2 bank 66). Disc-derived: package only, never git. Off / no D2 disc: no file, the plugin keeps Driver 1's
# pedestrian stand-in (1a).
def tanner_on() -> bool:
    return os.environ.get("CHI_TANNER", "0") == "1"


def tanner_assets(adir: str) -> int:
    dst = os.path.join(adir, "tanner.tpk")
    if os.path.exists(dst):
        os.remove(dst)
    if not tanner_on():
        return 0
    try:
        import tanner_asset
        data = tanner_asset.build()
    except (Exception, SystemExit) as e:                # a missing D2 disc never stops a package build
        print("C204 Tanner: not built (%s): on foot keeps the Driver 1 stand-in" % (str(e).strip()[-200:] or type(e).__name__))
        return 0
    with open(dst, "wb") as f:
        f.write(data)
    print("C204 Tanner: tanner.tpk %d bytes" % len(data))
    return len(data)


# C268 U1 (Infrastructure #75): Driver 2's story missions for "Undercover (Driver 2)" (plugin chicago/u2, runtime CHI_U2=1).
# CHI_U2=1 at package time copies MISSIONS.BLK from the player's Driver 2 disc (inputs.py d2_MISSIONS.BLK, identical on both
# discs) into assets/u2_missions.blk. Disc-derived: package only, never git. Off / no D2 disc: no file (the menu row stays away).
U2_BLK_MD5 = "91e5f17917a1e94c46f6733342b42bda"   # 315392 bytes, D2 USA v1.1 discs 1 and 2


def u2_on() -> bool:
    return os.environ.get("CHI_U2", "0") == "1"


def u2_assets(adir: str) -> int:
    dst = os.path.join(adir, "u2_missions.blk")
    for f in (dst, os.path.join(adir, "u2_status.txt"), os.path.join(adir, "u2_path40.bin"), os.path.join(adir, "u2_fmv.exe")):
        if os.path.exists(f):
            os.remove(f)
    for f in os.listdir(adir) if os.path.isdir(adir) else []:   # C372 (#115): an earlier CHI_U2=1 build's palettes
        if f.startswith("u2_pallet") and f.endswith(".bin"):
            os.remove(os.path.join(adir, f))
    for _c, sub in U2_SIM_DIRS:                         # #79: the sim assets of an earlier CHI_U2=1 build
        cdir = os.path.join(adir, sub) if sub else adir
        if os.path.isdir(cdir):
            for f in os.listdir(cdir):
                if f in ("u2_world.bin", "u2_cars.lcf") or (f.startswith("u2_cut") and f.endswith(".R")) or f.startswith("u2_xa_") or f.startswith("u2_cutped_") or f.startswith("u2_cutcar_") or f == "u2_pedpal.bin":
                    os.remove(os.path.join(cdir, f))
    if not u2_on():
        return 0
    try:                                                # read here, not an inputs.INPUTS entry (that list is part of every level key)
        import hashlib
        import psxiso
        data = None
        path40 = None                                   # #89: MISSIONS/PATH40.0 = M40's helicopter path (mission.c LoadMission)
        for k in ("d2_disc1", "d2_disc2"):
            img = inputs.disc_path(k, required=False)
            if img:
                with psxiso.Disc(img) as disc:
                    data = disc.get("DRIVER2/MISSIONS/MISSIONS.BLK")
                    try:
                        path40 = disc.get("DRIVER2/MISSIONS/PATH40.0")
                    except Exception:
                        path40 = None
                break
        if data is None or hashlib.md5(data).hexdigest() != U2_BLK_MD5:
            raise SystemExit("no Driver 2 disc registered" if data is None else "MISSIONS.BLK differs from D2 USA v1.1")
    except (Exception, SystemExit) as e:                # a missing D2 disc never stops a package build
        print("C268 U2: no MISSIONS.BLK (%s)" % (str(e).strip()[-200:] or type(e).__name__))
        return 0
    with open(dst, "wb") as f:
        f.write(data)
    print("C268 U2: u2_missions.blk %d bytes" % len(data))
    if path40 and len(path40) == 640:                   # #89: read by chicago/u2/u2_events2.c (CHI_U2_EVENTS2)
        with open(os.path.join(adir, "u2_path40.bin"), "wb") as f:
            f.write(path40)
    # #114 C355: Driver 2's own FMV player (DRIVER2/FMV/FMV.EXE, the same file on both discs) for the story FMVs
    # (chicago/u2/u2_story2.c, runtime CHI_U2_FMV); the movies themselves stay on the player's Driver 2 disc images (read at
    # runtime through game.toml's disc list). Package switch CHI_U2_FMV=1 (default off). Disc-derived: package only, never git.
    if os.environ.get("CHI_U2_FMV", "0") == "1":
        try:
            img = inputs.disc_path("d2_disc1", required=False)
            with psxiso.Disc(img) as disc:
                fexe = disc.get("DRIVER2/FMV/FMV.EXE")
            if fexe[:8] != b"PS-X EXE":
                raise ValueError("not a PS-X EXE")
            with open(os.path.join(adir, "u2_fmv.exe"), "wb") as f:
                f.write(fexe)
            print("C355 U2: u2_fmv.exe %d bytes" % len(fexe))
        except (Exception, SystemExit) as e:                          # never stops a package build
            print("C355 U2: no FMV.EXE (%s)" % e)
    # the mission select's 'ready' marks: devtools/u2/status.json (written by the runner u2_mission) -> 'n state' lines
    sj = os.path.join(os.path.dirname(os.path.abspath(__file__)), "devtools", "u2", "status.json")
    try:
        import json
        st = json.load(open(sj, encoding="utf-8")) if os.path.exists(sj) else {}
        with open(os.path.join(adir, "u2_status.txt"), "w", encoding="ascii") as f:
            for k in sorted(st, key=lambda v: int(v)):
                f.write("%d %s\n" % (int(k), "verified" if st[k].get("state") == "verified" else "in_progress"))
    except (ValueError, OSError) as e:
        print("C268 U2: status.json not read (%s)" % e)
    # C372 (#115): Driver 2's car palettes of every D2 city (day / night PALLET) for the start car's exact paint (u2_c372.c)
    try:
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "u2"))
        import pallet_asset
        print("C372 U2: %d palette files" % pallet_asset.build(adir))
    except (Exception, SystemExit) as e:                              # never stops a package build
        print("C372 U2: no palettes (%s)" % e)
    u2_sim_assets(adir)
    return len(data)


# C268 #79: the chase stream car's world for the plugin's Driver 2 car sim (chicago/u2/u2_carsim.c + u2_simworld.h), per D2
# city whose asset dir the package carries (Chicago = assets/, the others assets/<dir>/): u2_world.bin (cell objects as our
# levels keep them + collision packets), u2_cars.lcf (LEVELS/<CITY>.LCF cosmetics), u2_cut<n>.R (REPLAYS/CUT<n>.R of the
# city's missions). Made by devtools/u2/simdata.py into chicago/work (cache, reused when present). Disc-derived: package /
# work only, never git.
U2_SIM_DIRS = (("chicago", ""), ("havana", "havana"), ("vegas", "vegas"), ("rio", "rio"))


def u2_sim_assets(adir: str) -> None:
    import shutil, subprocess
    here = os.path.dirname(os.path.abspath(__file__))
    work = os.path.join(here, "work")
    sys.path.insert(0, os.path.join(here, "devtools", "u2"))
    try:
        import simdata
    except Exception as e:                              # never stops a package build
        print("C268 U2: no sim assets (%s)" % e)
        return
    for city, sub in U2_SIM_DIRS:
        cdir = os.path.join(adir, sub) if sub else adir
        if sub and not os.path.isdir(cdir):
            continue
        world = os.path.join(work, "u2_world_%s.bin" % city)
        if not os.path.exists(world):
            r = subprocess.run([sys.executable, os.path.join(here, "devtools", "u2", "simdata.py"), city], capture_output=True, text=True)
            if r.returncode != 0 or not os.path.exists(world):
                print("C268 U2: simdata %s failed: %s" % (city, (r.stdout + r.stderr).strip()[-300:]))
                continue
        shutil.copyfile(world, os.path.join(cdir, "u2_world.bin"))
        shutil.copyfile(os.path.join(work, "u2_%s.lcf" % city), os.path.join(cdir, "u2_cars.lcf"))
        n = 0
        for m in simdata.CUTS[city]:
            src = os.path.join(work, "u2_cut%d.R" % m)
            if os.path.exists(src):
                shutil.copyfile(src, os.path.join(cdir, "u2_cut%d.R" % m)); n += 1
        print("C268 U2: %s sim assets (world %d bytes, %d CUT files)" % (city, os.path.getsize(world), n))
        # C317 (#99): the in-game cutscenes' speech (mc_snd.c xa_data channels of XA/XABNK0n.XA, devtools/u2/xaspeech.py into
        # work/u2_xa_<m>_<cut>.bin, ~10 MB for all 25), read by chicago/u2/u2_cutplay.c (CHI_U2_CUTPLAY). Package switch
        # CHI_U2_XA=1 (default off: the packages stay as they were until the cutscenes are approved)
        if os.environ.get("CHI_U2_XA", "0") == "1":
            if not any(f.startswith("u2_xa_") for f in os.listdir(work)):
                r = subprocess.run([sys.executable, os.path.join(here, "devtools", "u2", "xaspeech.py")], capture_output=True, text=True)
                if r.returncode != 0:
                    print("C317 XA: xaspeech failed: %s" % (r.stdout + r.stderr).strip()[-300:])
            nx = 0
            for m in simdata.CUTS[city]:
                for cut in range(2):
                    src = os.path.join(work, "u2_xa_%d_%d.bin" % (m, cut))
                    if os.path.exists(src):
                        shutil.copyfile(src, os.path.join(cdir, "u2_xa_%d_%d.bin" % (m, cut))); nx += 1
            print("C317 XA: %s %d cutscene speech files" % (city, nx))
        # C378 (#121): the cutscenes' pedestrians recorded from REDRIVER2 (devtools/u2/cutpeds.py -> work/u2_cutped_<m>_<cut>.bin,
        # disc-derived), read by chicago/u2/u2_c378.c (CHI_C378). Package switch CHI_U2_CUTPED=1 (default off)
        if os.environ.get("CHI_U2_CUTPED", "0") == "1":
            npd = 0
            for m in simdata.CUTS[city]:
                for cut in range(2):
                    for kind in ("u2_cutped", "u2_cutcar"):   # (C357: u2_cutcar = devtools/u2/cutcars.py, recorded intro cars)
                        src = os.path.join(work, "%s_%d_%d.bin" % (kind, m, cut))
                        if os.path.exists(src):
                            shutil.copyfile(src, os.path.join(cdir, "%s_%d_%d.bin" % (kind, m, cut))); npd += 1
            if os.path.exists(os.path.join(work, "u2_pedpal.bin")):   # (C378: Driver 2's pedestrian palette variants, cutpeds.py --pedpal)
                shutil.copyfile(os.path.join(work, "u2_pedpal.bin"), os.path.join(cdir, "u2_pedpal.bin")); npd += 1
            print("C378 peds: %s %d cutscene pedestrian files" % (city, npd))


def city_assets_mode(adir: str, day: str, night: str | None, out_json: str) -> None:
    """M3 (Havana slot): run as CHI_CITY=<city> build_package.py --city-assets ADIR --day X [--night Y] --json OUT.
    Writes the city's assets into ADIR (car / specials / damage / cosmetics rows, Driver 2 surface, preview) and a JSON
    with what the Chicago run puts into the city's slot sidecar and the shared SKY.BIN / MUSIC.BIN."""
    import json, pickle, polish_sky
    P = __import__("cityprofile").P
    os.makedirs(adir, exist_ok=True)
    xd_src = {}
    if os.environ.get("CHI_XD_LEVELS") == "1" and night:   # C101 pair of this city (<name>_xd_<day|night>.lev)
        for tag_, lev_ in (("day", day), ("night", night)):
            x = lev_.replace("_%s.lev" % tag_, "_xd_%s.lev" % tag_)
            if x != lev_ and os.path.exists(x):
                xd_src[tag_] = x
        if len(xd_src) != 2:
            xd_src = {}
    for tag_ in ("day", "night"):
        q = os.path.join(adir, "specials_xd_%s.bin" % tag_)
        if os.path.exists(q) and tag_ not in xd_src:
            os.remove(q)
    cars, d2ply = city_assets(day, night, adir, xd_src)
    mm = minimap_params(day) if os.environ.get("CHI_MAP_FRAME", "1") != "0" else None
    import minimap_cal                                 # C154: calibrated frame + <adir>/mapcal.bin (exe c154 words)
    mm = minimap_cal.apply(P.name, mm, adir)
    surf = os.path.join(adir, "d2_surface.bin")
    if os.environ.get("CHI_D2_SURF", "1") != "0":
        import d2surf_asset
        open(surf, "wb").write(d2surf_asset.build(inputs.d2_lev(), d2surf_asset.c486_kill(day)))   # C486 (#170)
    elif os.path.exists(surf):
        os.remove(surf)
    prev_asset = os.path.join(adir, "preview.bin")
    prev_src = os.path.join(HERE, "..", "design", "previews", "out", P.name)
    if not c206_on() and os.environ.get("CHI_PREVIEW", "1") != "0" and os.path.exists(prev_src + ".4bit"):   # C206: its own set
        open(prev_asset, "wb").write(open(prev_src + ".4bit", "rb").read() + open(prev_src + ".clut", "rb").read())
    elif os.path.exists(prev_asset):
        os.remove(prev_asset)
    if os.environ.get("CHI_C380") != "0" and P.sky_raw:   # C380 (#123): sky layout from the packaged levels + marker
        polish_sky.c380_layout([day, night] + list(xd_src.values()), adir, P.name)
    skies = [polish_sky.sky_bmps(n) for n in ("day", "night", "rain") + (("dawn", "dusk") if polish_sky.DAWNDUSK else ())] \
        if P.sky_raw else []                           # C174: + dawn / dusk at base + 3 / + 4 (CHI_POLISH_SKY_DAWNDUSK=1)
    pickle.dump(skies, open(out_json + ".skies", "wb"))
    def _m353_track(p):                                # #353: Rio Track = the first MP track's start in THIS city's D1 frame
        _t = (__import__("cityprofile").MP_349.get(p.name) or {}).get("tracks") if os.environ.get("CHI_349_MP") == "1" else None
        return list(worldscale.to_d1(*_t[0][2])) + [int(_t[0][3])] if _t else None
    drv = __import__("cityprofile").drive_start(P)     # C156: Driver 2's Take a Drive start (day, night, heading)
    start, start_n = worldscale.to_d1(*drv[0]), worldscale.to_d1(*drv[1])
    sv = __import__("cityprofile").survival_start(P)   # C181: Survival start + cop in D1 units (None: no Survival)
    surv = list(worldscale.to_d1(*sv[0])) + [sv[1]] + list(worldscale.to_d1(*sv[2])) + [sv[3]] if sv else None
    json.dump({"city": P.name, "cars": cars, "surv": surv, "d2ply": bool(d2ply), "mm": list(mm) if mm else None,
               "stable_end": stable_pages_end(day), "start": list(start), "start_night": list(start_n), "water": P.water_level, "rot": drv[2],
               "xd": xd_src, **({"track": _m353_track(P)} if _m353_track(P) else {})}, open(out_json, "w"))
    print("%s assets -> %s (cars 0x%X, start %s)" % (P.label, adir, cars, start))


# M3 / Q68 (user 68 B): the other Driver 2 cities, virtual cities in CITY 3 like Chicago, in D2 city id order (plugin
# driver_chicago.c s_d2c: 1 Havana, 2 Las Vegas, 3 Rio). Build switch per city: CHI_<KEY>_DAY (+ CHI_<KEY>_NIGHT) =
# converted levels -> assets/<dir>/ + <dir>.lev / <dir>_night.lev (+ _xd pair with CHI_XD_LEVELS=1) after the last file,
# skies appended to SKY.BIN, D2 songs at the city's fixed song slots (Havana 10 / 11, Las Vegas 12 / 13, Rio 14 / 15).
# Without a city's switch nothing of it is written (byte-identical package).
EXTRA_CITIES = [("HAVANA", HAVANA_DIR, "CHI_HAVANA"), ("VEGAS", "vegas", "CHI_VEGAS"), ("RIO", "rio", "CHI_RIO")]
# #353 MAPS (Infrastructure 09.12.; NOTES '#353'): Driver 2's multiplayer maps (MLEVELS / MNLEVELS, converted with CHI_349_MP=1) as
# their own asset sets after the story cities: CHI_<KEY>_DAY (+ _NIGHT) -> assets/<dir>/ + <dir>.lev / <dir>_night.lev, the
# parent city's skies / songs (no new SKY.BIN entries), set ids 4..7 in the plugin (s_d2c), Rio's set + assets/rio_mp/track.bin
# = Rio Track (set 8: the same levels, the Mountain Track start). Without a key nothing of it is written (byte-identical).
MP_CITIES = [("CHICAGO", "chicago_mp", "CHI_CHIMP"), ("HAVANA", "havana_mp", "CHI_HAVMP"), ("VEGAS", "vegas_mp", "CHI_VEGMP"),
             ("RIO", "rio_mp", "CHI_RIOMP")]


def extra_city_assets(name, dirn, key, mp=False):
    """CHI_<key>_DAY (+ _NIGHT) -> assets/<dirn>/ (a subprocess with CHI_CITY=<name>: the converter modules bind the city
    profile at import). None without the switch. mp (#353): the city's multiplayer level (CHI_349_MP=1 profile)."""
    day = os.environ.get(key + "_DAY")
    if not day:
        return None
    import json, pickle, subprocess
    adir = os.path.join(PKG, "assets", dirn)
    out = os.path.join(adir, "city.json")
    os.makedirs(adir, exist_ok=True)
    env = dict(os.environ, CHI_CITY=name)
    if mp:
        env["CHI_349_MP"] = "1"
    for k in ("CHI_START", "CHI_COSMETICS_DAY", "CHI_COSMETICS_NIGHT", "CHI_LA_DAY_LEV", "CHI_NIGHT", "CHI_C367_SKYB_PKG"):
        env.pop(k, None)
    cmd = [sys.executable, os.path.abspath(__file__), "--city-assets", adir, "--day", day, "--json", out]
    if os.environ.get(key + "_NIGHT"):
        cmd += ["--night", os.environ[key + "_NIGHT"]]
    subprocess.run(cmd, cwd=HERE, env=env, check=True)
    info = json.load(open(out))
    info["skies"] = pickle.load(open(out + ".skies", "rb"))
    os.remove(out + ".skies")
    info["day"], info["night"] = day, os.environ.get(key + "_NIGHT")
    info["name"], info["dir"] = name, dirn
    if mp:
        info["skies"] = []                               # #353: the parent city's skies (slot flags), none appended
        info["mp"] = True
    return info


def extra_cities():
    """[(dirn, info)] of the packaged extra cities in id order; drops the asset folders of the others."""
    got = []
    for name, dirn, key in EXTRA_CITIES:
        info = extra_city_assets(name, dirn, key)
        if info:
            got.append((dirn, info))
        elif os.path.isdir(os.path.join(PKG, "assets", dirn)):
            shutil.rmtree(os.path.join(PKG, "assets", dirn))
    for name, dirn, key in MP_CITIES:                     # #353: the multiplayer maps after the story cities
        info = extra_city_assets(name, dirn, key, mp=True)
        if info:
            got.append((dirn, info))
        elif os.path.isdir(os.path.join(PKG, "assets", dirn)):
            shutil.rmtree(os.path.join(PKG, "assets", dirn))
    return got


# C157 car select (Infrastructure #4 31.10.; NOTES 'C157 design'): CHI_CARPACKS=<dir of CPK1 packs named
# <game>_<city>_m<NN>.cpk> -> assets/cars/*.cpk + assets/cars/index.bin ("CIX1", n, n x {file 32, name 48, game, city,
# model, flags}); menu order Driver 1 Miami, San Francisco, Los Angeles, New York, Newtown, then Driver 2 Chicago, Havana,
# Las Vegas, Rio, by model. Names: design/previews/car_names.json ('<stem>.png' -> name; the user corrects it there),
# made menu-font safe (FONT1: no & ' " < > # % * ; _ @ [ ]), '(body: ...)' notes dropped, at most 30 characters.
CAR_CITY_ORDER = {"d1": ["miami", "frisco", "la", "ny", "newtown", "interview"], "d2": ["chicago", "havana", "vegas", "rio"]}
CAR_NAME_ALIAS = {"d1_frisco_": "d1_sf_"}       # C157 b: car_names.json keys San Francisco as d1_sf_*
CAR_NAME_OVERRIDE = {"d1_interview_m07": "Beta Car (Interview)"}   # user 01.11. (Q77)
CAR_SKIP = {"d1_interview_m06", "d1_interview_m08", "d1_interview_m09"}
# C701 (Infrastructure #251, 27.11., user 2a): CHI_C701=1 (package, default OFF) lists the three unused beta cars again with
# index flags 0x20 = the Undercover answerphone car pick only (the plugin keeps them out of every other car list): Interview
# m06 / m08 (polish_carpack CHI_POLISH_IV68=1) and m09 = the old Miami Buick (CHI_C701_BUICK=1, c701/c701_buick.py)
C701_ROWS = {"d1_interview_m06": "Beta Cutlass (Interview)", "d1_interview_m08": "Beta Charger (Interview)",
             "d1_interview_m09": "Old Buick Skylark (Interview)"}
D1DEMO_STEM = "d1demo_miami_buick"                    # C173: Euro Demo 43 beta Buick (optional disc, index flags 0x40)   # user 01.11.: duplicates of Miami m06 / San Francisco m05, not listed


def car_names_load(path):
    """design/previews/car_names.json ('<stem>.png' -> {name, ..}); C502 (Infrastructure #172, 18.11., research devtest/carnames):
    CHI_C502=1 (package build, default OFF) overlays design/previews/car_names_c502.json (83 slots: stem -> 'proposed', all
    <= 30 characters, menu-font safe) on it - real car names instead of 'Traffic Car N', descriptive names for beta / custom cars."""
    import json
    names = json.load(open(path, encoding="utf-8")) if os.path.isfile(path) else {}
    if os.environ.get("CHI_C502") == "1":
        for x in json.load(open(os.path.join(os.path.dirname(path), "car_names_c502.json"), encoding="utf-8")):
            names.setdefault(x["stem"] + ".png", {})["name"] = x["proposed"]
    return names


def car_menu_name(name, stem):
    import re
    name = re.sub(r"\s*\((body|PC|unsure)[^)]*\)", "", name or stem).replace("&", "and")
    name = "".join(ch for ch in name if ch not in "'\"<>#%*;_@[]")
    name = " ".join(name.split())
    return name if len(name) <= 30 else name[:29].rstrip() + "."



def car_pack_sndb(data, city, model):
    """C157: a pack without an SNDB chunk gets its Driver 2 car bank (VOICES2 bank = cityprofile car_banks[model] of the
    pack's city, CHI_POLISH_D2BANKS rules included): engine / idle resampled to CAR_SFX_RATE, horn as is (CSX2 sample
    conventions). Returns the pack bytes (unchanged when it has sound or no bank is known)."""
    import vag, cityprofile
    n = struct.unpack_from("<I", data, 8)[0]
    p = 12
    for _ in range(n):
        if data[p:p + 4] == b"SNDB":
            return data
        p += 8 + ((struct.unpack_from("<I", data, p + 4)[0] + 3) & ~3)
    prof = cityprofile.PROFILES.get({"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}.get(city, ""))
    bank = prof.car_banks.get(model) if prof else None
    if not bank:
        return data
    try:
        v2 = inputs.read("d2_VOICES2.BLK")
    except (Exception, SystemExit) as e:                 # never stops a package build (as a model without a bank)
        print("car sounds: no VOICES2 (%s)" % e)
        return data
    offs = struct.unpack_from("<73I", v2, 0)
    blk = v2[offs[bank]: offs[bank + 1]]
    cnt = struct.unpack_from("<I", blk, 0)[0]
    body = blk[4 + 16 * cnt:]
    smp = []
    for kind in range(min(cnt, 3)):
        o, size, loop, rate = struct.unpack_from("<4I", blk, 4 + 16 * kind)
        s = body[o: o + size]
        if kind < 2 and CAR_SFX_RATE and CAR_SFX_RATE != rate:
            s, rate = vag.convert(s, rate, CAR_SFX_RATE, bool(loop)), CAR_SFX_RATE
        smp.append(struct.pack("<4I", kind, rate, loop, len(s)) + s + bytes(-len(s) % 4))
    ch = struct.pack("<I", len(smp)) + b"".join(smp)
    out = data[:8] + struct.pack("<I", n + 1) + data[12:] + b"SNDB" + struct.pack("<I", len(ch)) + ch + bytes(-len(ch) % 4)
    return out

_D1_SND2 = None


def d1_snd2() -> bytes:
    """Q83 (user 01.11.): Driver 1's own engine / idle loops (VOICES.BLK lump 0 samples 1 / 2, 57,744 + 15,440 B at 22050 Hz,
    verbatim from the player's Driver 1 disc) as an SND2 chunk for every Driver 1 pack (SNDB layout: u32 n, n x {kind 0 / 1,
    rate, loop, size, VAG, pad 4}). The plugin plays it instead of SNDB's 11 kHz pair where the SPU room of the city allows."""
    global _D1_SND2
    if _D1_SND2 is None:
        import psxiso
        with psxiso.Disc(inputs.disc_path("d1")) as disc:
            v = disc.get("/DRIVER/SOUND/VOICES.BLK")
        offs = struct.unpack_from("<2I", v, 0)
        blk = v[offs[0]:offs[1]]
        cnt = struct.unpack_from("<I", blk, 0)[0]
        body = blk[4 + 16 * cnt:]
        smp = []
        for kind, idx in ((0, 1), (1, 2)):
            o, size, loop, rate = struct.unpack_from("<4I", blk, 4 + 16 * idx)
            data = body[o:o + size]
            smp.append(struct.pack("<4I", kind, rate, loop, len(data)) + data + bytes(-len(data) % 4))
        _D1_SND2 = struct.pack("<I", len(smp)) + b"".join(smp)
    return _D1_SND2


def pack_flags(data: bytes) -> int:
    n, p = struct.unpack_from("<I", data, 8)[0], 12
    for _ in range(n):
        sz = struct.unpack_from("<I", data, p + 4)[0]
        if data[p:p + 4] == b"INFO":
            return struct.unpack_from("<i", data, p + 8 + 12)[0]
        p += 8 + ((sz + 3) & ~3)
    return 0


def drop_chunk(data: bytes, tag: bytes) -> bytes:
    n, p, out, k = struct.unpack_from("<I", data, 8)[0], 12, [], 0
    for _ in range(n):
        sz = struct.unpack_from("<I", data, p + 4)[0]
        end = p + 8 + ((sz + 3) & ~3)
        if data[p:p + 4] != tag:
            out.append(data[p:end]); k += 1
        p = end
    return data[:8] + struct.pack("<I", k) + b"".join(out) + data[p:]


def police_player_sndb(data: bytes, city: str) -> bytes:
    """Q84 B (user 01.11.): a Driver 2 police pack picked as the player's car uses its city's PLAYER car engine / idle / horn
    (the VOICES2 bank of the model the city's player choice is, cityprofile d1_from_d2[5]); AI cops keep Driver 2's
    behaviour. Drops the pack's SNDB so car_pack_sndb rebuilds it from that bank."""
    import cityprofile
    prof = cityprofile.PROFILES.get({"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}.get(city, ""))
    pm = prof.d1_from_d2.get(5) if prof else None
    if pm is None or not prof.car_banks.get(pm):
        return data
    return car_pack_sndb(drop_chunk(data, b"SNDB"), city, pm)


def thunder_asset(pkg):
    """C175 (user 01.11.): Driver 2's thunder (REDRIVER2 DoThunder: SFX bank = VOICES2 lump 1, sample 8, 7,488 B at 5000 Hz)
    as assets/thunder.bin = u32 rate, u32 size, VAG; the plugin uploads it for Take a Ride Rain (CHI_C175=0: none)."""
    dst = os.path.join(pkg, "assets", "thunder.bin")
    if os.environ.get("CHI_C175", "1") == "0":
        if os.path.exists(dst):
            os.remove(dst)
        return
    try:
        v2 = inputs.read("d2_VOICES2.BLK")
    except (Exception, SystemExit) as e:
        print("C175: no VOICES2 (%s): no thunder" % e)
        return
    offs = struct.unpack_from("<73I", v2, 0)
    blk = v2[offs[1]: offs[2]]
    cnt = struct.unpack_from("<I", blk, 0)[0]
    o, size, loop, rate = struct.unpack_from("<4I", blk, 4 + 16 * 8)
    data = blk[4 + 16 * cnt + o: 4 + 16 * cnt + o + size]
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    open(dst, "wb").write(struct.pack("<2I", rate, len(data)) + data)
    print("C175: thunder %d B at %d Hz" % (len(data), rate))


def el_rumble_asset(pkg):
    """C383 (#126, user 12.11.: 'during mission 3, the train sounds are also missing'): Driver 2's El-train rumble (REDRIVER2
    mc_snd.c InitializeMissionSound GameLevel 0: es_mobile = SOUND_BANK_ENVIRONMENT sample 4; gamesnd.c: the environment bank
    = VOICES2 lump 21 + city_night_fx, i.e. lump 21 by day, 22 at night) as assets/el_rumble.bin = "ELR1", u32 2, then day /
    night {u32 rate, u32 size, VAG}. The plugin plays it at the nearest El train (CHI_C383_SND); CHI_C383_SND=0 here: none."""
    dst = os.path.join(pkg, "assets", "el_rumble.bin")
    if os.environ.get("CHI_C383_SND", "1") == "0":
        if os.path.exists(dst):
            os.remove(dst)
        return
    try:
        v2 = inputs.read("d2_VOICES2.BLK")
    except (Exception, SystemExit) as e:
        print("C383: no VOICES2 (%s): no El rumble" % e)
        return
    offs = struct.unpack_from("<73I", v2, 0)
    # C395 (#126): + SBK_ID_FERRY (lump 51) sample 0 (Havana M15 / M16) and SBK_ID_MISSION_22 (lump 53) sample 0 (Las Vegas M22)
    out = [struct.pack("<2I", 0x31524C45, 4)]
    for lump, smp in ((21, 4), (22, 4), (51, 0), (53, 0)):
        blk = v2[offs[lump]: offs[lump + 1]]
        cnt = struct.unpack_from("<I", blk, 0)[0]
        o, size, loop, rate = struct.unpack_from("<4I", blk, 4 + 16 * smp)
        data = blk[4 + 16 * cnt + o: 4 + 16 * cnt + o + size]
        out.append(struct.pack("<2I", rate, len(data)) + data)
        print("C383: El rumble lump %d sample %d: %d B at %d Hz%s" % (lump, smp, len(data), rate, " (loop)" if loop else ""))
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    open(dst, "wb").write(b"".join(out))


def c505_env_asset(pkg):
    """C505 (Infrastructure #175, user probe 54: 'Havana: the church should play its sound near it'): Driver 2's Havana day
    environment sample 2 (REDRIVER2 envsound.c AddEnvSounds GameLevel 1: two type-3 points, the church; gamesnd.c LoadLevelSFX:
    SOUND_BANK_ENVIRONMENT = VOICES2 lump 21 + 2 x city + night = lump 23 by day) as assets/c505_env.bin = "C5E1", u32 1,
    u32 rate, u32 size, VAG. Package switch CHI_C505=1 (default OFF: no file); the plugin plays it with CHI_C505=1 at runtime.
    Disc-derived: package only, never shipped."""
    dst = os.path.join(pkg, "assets", "c505_env.bin")
    if os.environ.get("CHI_C505", "0") != "1":
        if os.path.exists(dst):
            os.remove(dst)
        return
    try:
        v2 = inputs.read("d2_VOICES2.BLK")
    except (Exception, SystemExit) as e:
        print("C505: no VOICES2 (%s): no church sound" % e)
        return
    offs = struct.unpack_from("<73I", v2, 0)
    blk = v2[offs[23]: offs[24]]
    cnt = struct.unpack_from("<I", blk, 0)[0]
    o, size, loop, rate = struct.unpack_from("<4I", blk, 4 + 16 * 2)
    data = blk[4 + 16 * cnt + o: 4 + 16 * cnt + o + size]
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    open(dst, "wb").write(struct.pack("<4I", 0x31453543, 1, rate, len(data)) + data)
    print("C505: Havana church lump 23 sample 2: %d B at %d Hz%s" % (len(data), rate, " (loop)" if loop else ""))


def c528_env_asset(pkg):
    """C528 (Infrastructure #183, user probe 55: 'crowd cheering inside the stadium'): Driver 2's Chicago day environment
    sample 2 (REDRIVER2 envsound.c AddEnvSounds GameLevel 0 by day: two type-1 boxes, the ballparks; gamesnd.c LoadLevelSFX:
    SOUND_BANK_ENVIRONMENT = VOICES2 lump 21 + 2 x city + night = lump 21 by day) as assets/c528_env.bin = "C8E1", u32 1,
    u32 rate, u32 size, VAG. Package switch CHI_C528=1 (default OFF: no file); the plugin plays it with CHI_C528=1 at runtime.
    Disc-derived: package only, never shipped."""
    dst = os.path.join(pkg, "assets", "c528_env.bin")
    if os.environ.get("CHI_C528", "0") != "1":
        if os.path.exists(dst):
            os.remove(dst)
        return
    try:
        v2 = inputs.read("d2_VOICES2.BLK")
    except (Exception, SystemExit) as e:
        print("C528: no VOICES2 (%s): no crowd sound" % e)
        return
    offs = struct.unpack_from("<73I", v2, 0)
    blk = v2[offs[21]: offs[22]]
    cnt = struct.unpack_from("<I", blk, 0)[0]
    o, size, loop, rate = struct.unpack_from("<4I", blk, 4 + 16 * 2)
    data = blk[4 + 16 * cnt + o: 4 + 16 * cnt + o + size]
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    open(dst, "wb").write(struct.pack("<4I", 0x31453843, 1, rate, len(data)) + data)
    print("C528: Chicago crowd lump 21 sample 2: %d B at %d Hz%s" % (len(data), rate, " (loop)" if loop else ""))


def c587_snd_asset(pkg):
    """C587 (Infrastructure #195, user 20.11.: Driver 2's interactive map things in free ride): Driver 2's Take a Ride door sounds
    (REDRIVER2 mc_snd.c DoMissionSound 54..57; gamesnd.c LoadLevelSFX mission banks SBK_ID_VEGAS_TAKEADRIVE = VOICES2 lump 65,
    SBK_ID_MISSION_11 = 49): sample 0 = lump 65 s0 (the Las Vegas 'special garage door', 9,296 B, no loop), sample 1 = lump 65 s1
    (= lump 49 s0, the garage-door motor, 12,432 B, loop) as assets/c587_snd.bin = "C587", u32 2, per sample u32 rate, u32 size,
    u32 loop, VAG. Package switch CHI_C587=1 (default OFF: no file); the plugin plays them with CHI_C587=1 at runtime.
    Disc-derived: package only, never shipped."""
    dst = os.path.join(pkg, "assets", "c587_snd.bin")
    if os.environ.get("CHI_C587", "0") != "1":
        if os.path.exists(dst):
            os.remove(dst)
        return
    try:
        v2 = inputs.read("d2_VOICES2.BLK")
    except (Exception, SystemExit) as e:
        print("C587: no VOICES2 (%s): no door sounds" % e)
        return
    offs = struct.unpack_from("<73I", v2, 0)
    out = struct.pack("<2I", 0x37383543, 3)
    # C590 (#195, user 21.11.): + sample 2 = VOICES2 lump 64 s0 (SBK_ID_HAVANA_TAKEADRIVE, Havana's lift motor, DoMissionSound 52 / 53)
    for lump, i in ((65, 0), (65, 1), (64, 0)):
        blk = v2[offs[lump]: offs[lump + 1]]
        cnt = struct.unpack_from("<I", blk, 0)[0]
        o, size, loop, rate = struct.unpack_from("<4I", blk, 4 + 16 * i)
        data = blk[4 + 16 * cnt + o: 4 + 16 * cnt + o + size]
        out += struct.pack("<3I", rate, len(data), loop) + data
        print("C587: Take a Ride bank lump %d sample %d: %d B at %d Hz%s" % (lump, i, len(data), rate, " (loop)" if loop else ""))
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    open(dst, "wb").write(out)


def c553_bigsky_asset(pkg):
    """C553 (Infrastructure #187, user probe 55: 'Driver 1 maps show a shine / reflection on top of cars while driving; wanted in
    Driver 2 maps too'): Driver 1's car environment picture BIGSKY (texture 0 of the player car's first pair page, 128 x 128
    4-bit + CLUT 0; identical in Miami / LA / San Francisco / New York) from the user's Driver 1 LA level as
    assets/c553_bigsky.bin = "C553", u32 1, CLUT 16 x u16, texels 128 rows x 64 B (low nibble first = VRAM order). Package
    switch CHI_C553=1 (default OFF: no file); the plugin uses it with CHI_C553=1 at runtime. Disc-derived: package only."""
    dst = os.path.join(pkg, "assets", "c553_bigsky.bin")
    if os.environ.get("CHI_C553", "0") != "1":
        if os.path.exists(dst):
            os.remove(dst)
        return
    from levfile import Lev
    from texpages import read_pages
    lev = Lev.parse(open(inputs.path("d1_LA.lev"), "rb").read())
    ti, pages = read_pages(lev)
    names = lev.loadtime.get(5).data
    hit = next(((p, d) for p in range(len(ti.details)) for d in range(len(ti.details[p])) if p in pages and
                names[ti.details[p][d][1]: names.index(b"\0", ti.details[p][d][1])] == b"BIGSKY"), None)
    if hit is None or ti.details[hit[0]][hit[1]][2:6] != (0, 0, 128, 128):
        print("C553: BIGSKY not found in d1_LA.lev: no file")
        return
    pg = pages[hit[0]]
    tex = b"".join(bytes(pg.texels[y * 128: y * 128 + 64]) for y in range(128))
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    open(dst, "wb").write(struct.pack("<2I", 0x33353543, 1) + pg.cluts[0] + tex)
    print("C553: BIGSKY page %d (CLUT %s..) -> %s" % (hit[0], pg.cluts[0][:4].hex(), dst))


def u2_speech_asset(pkg):
    """C396 (#125, Strategy 13.11.: 'D2's mission speech for every mission that uses MissionSay'): Driver 2's mission sound banks
    (REDRIVER2 gamesnd.c LoadLevelSFX: SOUND_BANK_MISSION = VOICES2.BLK lumps 45..65 by mission) from the user's Driver 2 disc as
    assets/u2_speech.bin = "U2SP", u32 count, per lump {u32 lump, u32 samples, per sample {u32 rate, u32 size, u32 loop} + VAG}.
    Only with CHI_U2=1 (the story missions); CHI_C396=0 here: none. Disc-derived: package only, never shipped."""
    dst = os.path.join(pkg, "assets", "u2_speech.bin")
    if os.environ.get("CHI_U2") != "1" or os.environ.get("CHI_C396", "1") == "0":
        if os.path.exists(dst):
            os.remove(dst)
        return
    try:
        v2 = inputs.read("d2_VOICES2.BLK")
    except (Exception, SystemExit) as e:
        print("C396: no VOICES2 (%s): no mission speech" % e)
        return
    offs = struct.unpack_from("<73I", v2, 0)
    lumps = [45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63]
    out = [struct.pack("<2I", 0x50533255, len(lumps))]
    for lump in lumps:
        blk = v2[offs[lump]: offs[lump + 1]]
        cnt = struct.unpack_from("<I", blk, 0)[0]
        out.append(struct.pack("<2I", lump, cnt))
        for smp in range(cnt):
            o, size, loop, rate = struct.unpack_from("<4I", blk, 4 + 16 * smp)
            data = blk[4 + 16 * cnt + o: 4 + 16 * cnt + o + size]
            out.append(struct.pack("<3I", rate, len(data), loop) + data)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    open(dst, "wb").write(b"".join(out))
    print("C396: mission speech %d lumps, %d B" % (len(lumps), sum(len(x) for x in out)))


def cop_speech_asset(pkg):
    """C139 (#198 round 3, user probe 56 F24 / Strategy 22.11.: 'D2 cop speech per city on Driver 1's radio channel'): Driver 2's
    cop phrase banks (REDRIVER2 gamesnd.c LoadLevelSFX: SOUND_BANK_VOICES = VOICES2.BLK SBK_COP_PHRASES_START 29 + city layout:
    Chicago / Las Vegas 29 + 30..33, Havana 34 + 35..38, Rio 39 + 40..43; the second lump = cop_bank = missionNum % 4 + 1) as
    assets/u2_copspeech.bin = "U2CS", u32 count, per lump {u32 lump, u32 samples, per sample {u32 rate, u32 size, u32 loop} + VAG}
    (u2_speech.bin's layout). Only with CHI_C139=1 here (runtime CHI_C139 plays it). Disc-derived: package only, never shipped."""
    dst = os.path.join(pkg, "assets", "u2_copspeech.bin")
    if os.environ.get("CHI_C139") != "1":
        if os.path.exists(dst):
            os.remove(dst)
        return
    try:
        v2 = inputs.read("d2_VOICES2.BLK")
    except (Exception, SystemExit) as e:
        print("C139: no VOICES2 (%s): no cop speech" % e)
        return
    offs = struct.unpack_from("<73I", v2, 0)
    lumps = list(range(29, 44))
    out = [struct.pack("<2I", 0x53433255, len(lumps))]
    for lump in lumps:
        blk = v2[offs[lump]: offs[lump + 1]]
        cnt = struct.unpack_from("<I", blk, 0)[0]
        out.append(struct.pack("<2I", lump, cnt))
        for smp in range(cnt):
            o, size, loop, rate = struct.unpack_from("<4I", blk, 4 + 16 * smp)
            data = blk[4 + 16 * cnt + o: 4 + 16 * cnt + o + size]
            out.append(struct.pack("<3I", rate, len(data), loop) + data)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    open(dst, "wb").write(b"".join(out))
    print("C139: cop speech %d lumps, %d B" % (len(lumps), sum(len(x) for x in out)))


def ambience_asset(pkg):
    """C590 D5 (#198 round 3, user decision 21.11. = B): Driver 2's city ambience banks (REDRIVER2 gamesnd.c LoadLevelSFX:
    SOUND_BANK_ENVIRONMENT = VOICES2.BLK lump 21 + GameLevel x 2 + night (21..28)) as assets/u2_ambience.bin = "U2AM", u32 count,
    per lump {u32 lump, u32 samples, per sample {u32 rate, u32 size, u32 loop} + VAG} (u2_speech.bin's layout); the zones
    (envsound.c AddEnvSounds) are in the plugin. Only with CHI_C590_AMB=1 here. Disc-derived: package only, never shipped."""
    dst = os.path.join(pkg, "assets", "u2_ambience.bin")
    if os.environ.get("CHI_C590_AMB") != "1":
        if os.path.exists(dst):
            os.remove(dst)
        return
    try:
        v2 = inputs.read("d2_VOICES2.BLK")
    except (Exception, SystemExit) as e:
        print("C590 D5: no VOICES2 (%s): no ambience" % e)
        return
    offs = struct.unpack_from("<73I", v2, 0)
    lumps = list(range(21, 29))
    out = [struct.pack("<2I", 0x4D413255, len(lumps))]
    for lump in lumps:
        blk = v2[offs[lump]: offs[lump + 1]]
        cnt = struct.unpack_from("<I", blk, 0)[0]
        out.append(struct.pack("<2I", lump, cnt))
        for smp in range(cnt):
            o, size, loop, rate = struct.unpack_from("<4I", blk, 4 + 16 * smp)
            data = blk[4 + 16 * cnt + o: 4 + 16 * cnt + o + size]
            out.append(struct.pack("<3I", rate, len(data), loop) + data)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    open(dst, "wb").write(b"".join(out))
    print("C590 D5: ambience %d lumps, %d B" % (len(lumps), sum(len(x) for x in out)))


def add_chunk(data: bytes, tag: bytes, body: bytes) -> bytes:
    n = struct.unpack_from("<I", data, 8)[0]
    return data[:8] + struct.pack("<I", n + 1) + data[12:] + tag + struct.pack("<I", len(body)) + body + bytes(-len(body) % 4)


def nt_cop_cached():
    """C181: assets/cars/nt_cop.bin from the registered Driver 1 disc (newtown_cop.build), cached in setup_cache by the disc
    path / size and the script's md5."""
    import hashlib
    d1 = inputs.disc_path("d1")
    src = os.path.join(HERE, "newtown_cop.py")
    key = hashlib.md5(("%s|%d|" % (d1, os.path.getsize(d1))).encode() + open(src, "rb").read()).hexdigest()[:12]
    cache = os.path.join(os.path.dirname(os.path.dirname(HERE)), "setup_cache", "nt_cop")
    out = os.path.join(cache, "nt_cop_%s.bin" % key)
    if not os.path.exists(out):
        os.makedirs(cache, exist_ok=True)
        import newtown_cop
        newtown_cop.build(out + ".tmp")
        os.replace(out + ".tmp", out)
    return out


def car_packs_assets(pkg):
    src = os.environ.get("CHI_CARPACKS")
    if not src:
        return 0
    import glob, json, shutil
    nj = os.path.join(os.path.dirname(HERE), "design", "previews", "car_names.json")
    names = car_names_load(nj)                            # (C502: CHI_C502=1 overlays the researched names)
    rows = []
    for f in glob.glob(os.path.join(src, "*.cpk")):
        stem = os.path.splitext(os.path.basename(f))[0]
        parts = stem.split("_")
        if len(parts) != 3 or parts[0] not in CAR_CITY_ORDER or parts[1] not in CAR_CITY_ORDER[parts[0]] or not parts[2].startswith("m"):
            print("C157: skipped pack %s (name must be <game>_<city>_m<NN>.cpk)" % f)
            continue
        if stem in CAR_SKIP and not (os.environ.get("CHI_C701") == "1" and stem in C701_ROWS):
            continue
        game = 1 if parts[0] == "d1" else 2
        order = (game, CAR_CITY_ORDER[parts[0]].index(parts[1]), int(parts[2][1:]))
        key = stem
        for k, v in CAR_NAME_ALIAS.items():
            if key.startswith(k):
                key = v + key[len(k):]
        nm = CAR_NAME_OVERRIDE.get(stem) or names.get(key + ".png", {}).get("name")
        if stem in C701_ROWS and stem in CAR_SKIP:       # C701: only reached with CHI_C701=1
            nm = C701_ROWS[stem]
        rows.append((order, f, stem, car_menu_name(nm, stem)))
    # C173: the Euro Demo 43 beta Buick, always listed after Miami's cars (index flags 0x40 = optional disc); without the
    # disc the pack file is absent and the menu greys the row ("Euro Demo 43 missing!")
    demo_car = d1demo_outputs()[0] if os.environ.get("CHI_D1DEMO") != "0" else None
    rows.append(((1, 0, 5, 1), demo_car, D1DEMO_STEM, "1970 Buick Skylark (1998 demo)"))
    # C704 (Infrastructure #253, 27.11.): CHI_C704=1 (package, default OFF; V4.11 / Euro Demo 44 also need CHI_C702=1) = the
    # DRIVER 1 BETA CARS group: index rows game 1, city 7, flags 0x40 (greyed '<car>: <disc> missing!' without the disc), packs
    # built at Prepare from the player's beta discs (c704_betacars.py, setup cache); the Euro Demo 43 Buick moves into it
    c704 = set()
    if os.environ.get("CHI_C704") == "1":
        import c704_betacars
        rows = [r for r in rows if r[2] != D1DEMO_STEM] + c704_betacars.rows(demo_car)
        c704 = {r[2] for r in rows if r[0][:2] == (1, 7)}
    rows.sort(key=lambda r: r[0])
    dst = os.path.join(pkg, "assets", "cars")
    os.makedirs(dst, exist_ok=True)
    out = [b"CIX1", struct.pack("<I", len(rows))]
    # C210 (Infrastructure #29 06.11., user Q93 = B, design/C210_CAR_SCALE.md): CHI_C210=1 = every pack also as <stem>_x.cpk
    # scaled for the other game's maps (c210_scale.py), + assets/c210.bin (factor x 1000) = the plugin's switch for Tanner
    c210 = os.environ.get("CHI_C210", "0") == "1"
    c210_n = 0
    if c210:
        import c210_scale
    c210_flag = os.path.join(pkg, "assets", "c210.bin")
    if c210:
        open(c210_flag, "wb").write(struct.pack("<4sI", b"C210", int(round(c210_scale.F * 1000))))
    elif os.path.exists(c210_flag):
        os.remove(c210_flag)
    # C227 (Infrastructure #57 07.11.): CHI_C227_LOWS=1 = every Driver 1 player car gets a low model: assets/c227_lows.bin =
    # the packs' MLOW (Design's slim lows, make_lowpoly.py) moved onto each Driver 1 level's own car (no pack picked), and a
    # pack without MLOW takes it from a pack with the same body (c227_lows.DONORS: the Euro Demo 43 Buick = Miami m05)
    # C309 (Infrastructure #103 11.11.): CHI_C309_TRACKS=<dir> = Driver 2's attract demo tracks attract400..403.trk (made on this
    # PC from the user's Driver 2 disc: devtest/infra103_r2 tools/r2demo.py + chicago/c309/make_tracks.py; disc-derived, never
    # git) into assets/c309/ for the runtime's demo pool (CHI_C309); unset = no tracks (Driver 1's own demos only)
    c309_dir = os.path.join(pkg, "assets", "c309")
    if os.path.isdir(c309_dir):
        shutil.rmtree(c309_dir)
    if os.environ.get("CHI_C309_TRACKS"):
        os.makedirs(c309_dir, exist_ok=True)
        for n in (["attract%d.trk" % k for k in range(400, 404)] + ["pallet0.bin", "pallet1.bin"]   # + C328 car palettes
                  + ["attract%d.%s" % (k, e) for k in range(400, 404) for e in ("fx", "ped")]          # + C328 round 3: particles /
                  + ["fxtex0.bin", "fxtex1.bin"]                                                       # tracks, peds, effect sprites
                  + ["attract%d.c837.trk" % k for k in range(400, 404)]):  # + C837 (#355): REDRIVER2 'clear path' traffic tracks (runtime CHI_C837)
            t = os.path.join(os.environ["CHI_C309_TRACKS"], n)
            if os.path.exists(t):
                shutil.copy2(t, c309_dir)
        # C665 (Infrastructure #226 25.11.): the demos' own replays REPLAYS/ATTRACT.400..403 from the user's Driver 2 disc ->
        # assets/c309/attract40N.rpl (pad stream + PLAYBACKCAMERA records for the rebuilt demos, runtime CHI_C665; disc-derived,
        # never git); never fails the package (no disc: the C309 path plays)
        try:
            import psxiso
            img = inputs.disc_path("d2_disc1", required=False) or inputs.disc_path("d2_disc2", required=False)
            if img:
                with psxiso.Disc(img) as d2disc:
                    for k in range(400, 404):
                        open(os.path.join(c309_dir, "attract%d.rpl" % k), "wb").write(d2disc.get("DRIVER2/REPLAYS/ATTRACT.%d" % k))
        except (Exception, SystemExit) as e:
            print("C665 attract replays not copied: %s" % e)
    # C360 (Infrastructure #116 11.11.): Driver 1's 20 Film Director icons (Los Angeles' first pair page, the player's Driver 1
    # disc) for the Driver 2 cities' director (runtime CHI_C360_ICONS; disc-derived, made here, never git); inert without the switch
    try:
        sys.path.insert(0, os.path.join(HERE, "c360"))
        import c360_icons
        open(os.path.join(pkg, "assets", "c360_icons.bin"), "wb").write(c360_icons.build(open(inputs.path("d1_LA.lev"), "rb").read()))
    except (Exception, SystemExit) as e:                       # never fails the package: the director keeps Driver 1's fallback icon
        print("C360 icons not built: %s" % e)
    c227 = os.environ.get("CHI_C227_LOWS", "0") == "1"
    c227_flag = os.path.join(pkg, "assets", "c227_lows.bin")
    if c227:
        import c227_lows
        open(c227_flag, "wb").write(c227_lows.level_lows(src)[0])
    elif os.path.exists(c227_flag):
        os.remove(c227_flag)
    import cityprofile
    import c715_revlights                      # C715 (#265): reverse lamps (CHI_C715=1, default off)
    c715_packs = {}
    own = {}                                   # C161 (b): flags 0x80 = player choice 0 of its city (the menu's 'own car' name)
    for ci, cn in enumerate(CAR_CITY_ORDER["d2"]):
        prof = cityprofile.PROFILES.get({"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}[cn])
        if prof and prof.d1_from_d2.get(5) is not None:
            own[(2, ci)] = prof.d1_from_d2[5]
    for order, f, stem, nm in rows:
        game, city, model = order[:3]
        flags = 0x40 if stem == D1DEMO_STEM or stem in c704 else 0x80 if own.get((game, city)) == model else 0
        if stem in C701_ROWS:                             # C701: the answerphone car pick only (CHI_C701=1 package)
            flags |= 0x20
        if f:                                          # C173: no file = the optional disc's car is missing (row greyed)
            with open(f, "rb") as fh:
                pk = fh.read()
            if c227 and stem in c227_lows.DONORS and os.path.exists(os.path.join(src, c227_lows.DONORS[stem] + ".cpk")):
                pk = c227_lows.add_low(pk, open(os.path.join(src, c227_lows.DONORS[stem] + ".cpk"), "rb").read())
            if game == 2:
                if pack_flags(pk) & 1 and os.environ.get("CHI_Q84", "1") != "0":
                    pk = police_player_sndb(pk, CAR_CITY_ORDER["d2"][city])   # Q84 B: the city's player car sound
                pk = car_pack_sndb(pk, CAR_CITY_ORDER["d2"][city], model)
            elif stem != D1DEMO_STEM and os.environ.get("CHI_Q83_SND2", "1") != "0":
                pk = add_chunk(pk, b"SND2", d1_snd2())        # Q83: Driver 1's own 22050 Hz engine / idle
            if c715_revlights.on():                           # C715 (#265): the car's own reverse lamp (before the C210 twin)
                c715_packs[stem] = pk
                pk = c715_revlights.fix_pack(pk, stem)
            with open(os.path.join(dst, stem + ".cpk"), "wb") as fh:
                fh.write(pk)
            if c210:                                   # C210: the twin for the other game's maps (x 1.11 / x 1 / 1.11)
                with open(os.path.join(dst, stem + "_x.cpk"), "wb") as fh:
                    fh.write(c210_scale.scale_cpk(pk, c210_scale.factor(game)))
                c210_n += 1
        out.append((stem + ".cpk").encode("ascii").ljust(32, b"\0")[:32] + nm.encode("latin-1", "replace").ljust(48, b"\0")[:47] + b"\0"
                   + bytes([game, city, model, flags]))
    open(os.path.join(dst, "index.bin"), "wb").write(b"".join(out))
    c857_dir = os.path.join(pkg, "assets", "c857")      # C857 (#367, default OFF): carousel pictures rendered from the packs
    if os.path.isdir(c857_dir):                          # (disc-derived, made here on the player's PC, never git)
        shutil.rmtree(c857_dir)
    if os.environ.get("CHI_C857_PICS") == "1":
        try:
            import c857_carpics
            c857_carpics.main([dst, c857_dir])
        except (Exception, SystemExit) as e:                           # never stops a package build (no pictures = names only)
            print("C857: no pictures (%s)" % (str(e).strip()[-200:] or type(e).__name__))
    if os.environ.get("CHI_C833_PAL") == "1":            # C833 / C834 (#350, default OFF): the packs' paint table (disc-derived)
        try:
            sys.path.insert(0, os.path.join(HERE, "c833"))
            import c833_paint
            print("C833: paints for %d packs" % c833_paint.build(dst))
        except (Exception, SystemExit) as e:                           # never stops a package build
            print("C833: no paint table (%s)" % (str(e).strip()[-200:] or type(e).__name__))
    if os.environ.get("CHI_C851_PKG") == "1":            # C851 (#361, default OFF): emergency packs' siren + lamp points (disc-derived)
        try:
            sys.path.insert(0, os.path.join(HERE, "c851"))
            import c851_data
            print("C851: lamp points for %d packs + special sirens" % c851_data.build(dst))
        except (Exception, SystemExit) as e:                           # never stops a package build
            print("C851: no siren / lamp table (%s)" % (str(e).strip()[-200:] or type(e).__name__))
    c873_dir = os.path.join(pkg, "assets", "c873")      # C873 (#372, default OFF): start-point map cards (disc-derived, made here
    if os.path.isdir(c873_dir):                          # on the player's PC from the player's discs, never git)
        shutil.rmtree(c873_dir)
    if os.environ.get("CHI_C873_PKG") == "1":
        try:
            sys.path.insert(0, os.path.join(HERE, "c873"))
            import c873_cards
            res = c873_cards.build(c873_dir)
            bad = [r for r in res if "FAILED" in r]
            print("C873: %d map cards%s" % (len(res) - len(bad), (" (" + "; ".join(bad) + ")") if bad else ""))
        except (Exception, SystemExit) as e:             # (inputs.InputError is a SystemExit) never stops a package build (no card = the start-point list)
            print("C873: no map cards (%s)" % (str(e).strip()[-200:] or type(e).__name__))
    c715_flag = os.path.join(pkg, "assets", "c715_rows.bin")   # C715 (#265, CHI_C715=1): the exe / cosmetics-bin rows
    if c715_revlights.on():
        blob = c715_revlights.rows_blob(c715_packs)
        open(c715_flag, "wb").write(blob)
        print("C715: reverse lamps in %d packs, %d row entries" % (sum(1 for s in c715_packs if s in c715_revlights.FIX), struct.unpack_from("<I", blob, 4)[0]))
    elif os.path.exists(c715_flag):
        os.remove(c715_flag)
    print("C157: %d car packs -> %s%s" % (len(rows), dst, " (+ %d C210 twins)" % c210_n if c210 else ""))
    return len(rows)


def main():
    if not os.path.isfile(EXE):
        raise SystemExit("missing %s (copy of the stock boot EXE)" % EXE)
    ap = argparse.ArgumentParser()
    ap.add_argument("--chicago", help="converted Chicago LEV (replaces Los Angeles)")
    ap.add_argument("--slot", action="store_true", help="Chicago as its own city (LA restored); also CHI_SLOT=1")
    ap.add_argument("--night", default=os.environ.get("CHI_NIGHT"), help="with --slot: converted NIGHT Chicago LEV (Day/Night screen picks it); also CHI_NIGHT")
    ap.add_argument("--city-assets", help="M3: (with CHI_CITY) write one Driver 2 city's assets into this dir and exit")
    ap.add_argument("--day", help="--city-assets: the city's converted day LEV")
    ap.add_argument("--json", help="--city-assets: info file for the Chicago run")
    ap.add_argument("--install", action="store_true",
                    help="write the dev client's package source mods/preloaded (build-dev installs only); "
                         "without it a CHI_PKG_DIR target is required")
    args = ap.parse_args()
    if args.city_assets:
        city_assets_mode(args.city_assets, args.day, args.night, args.json)
        return
    # 13.10.: a test script without CHI_PKG_DIR overwrote the preloaded package (the source every
    # rebuild copies into its build dir): writing there now needs --install
    if not os.environ.get("CHI_PKG_DIR") and not args.install:
        raise SystemExit("build_package: no CHI_PKG_DIR (test copy) and no --install: refusing to write %s" % PKG)

    os.makedirs(PKG, exist_ok=True)
    car_packs_assets(PKG)                             # C157: CHI_CARPACKS
    nt = os.environ.get("CHI_NT_COP")                 # C181: Newtown's police car for Newtown Survival (newtown_cop.py)
    ntd = os.path.join(PKG, "assets", "cars", "nt_cop.bin")
    if nt is None and os.environ.get("CHI_CARPACKS"):  # default with car packs: built from the player's Driver 1 disc
        nt = nt_cop_cached()                          # (cached by disc + script; disc-derived, never shipped)
    if nt and nt != "0":
        os.makedirs(os.path.dirname(ntd), exist_ok=True)
        ntb = open(nt, "rb").read()
        import c715_revlights                         # C715 (#265, CHI_C715=1): Miami's cop row -> its reverse default
        open(ntd, "wb").write(c715_revlights.fix_pack(ntb, "nt_cop") if c715_revlights.on() else ntb)
    elif os.path.exists(ntd):
        os.remove(ntd)
    thunder_asset(PKG)                                # C175: Driver 2's thunder for every rain map
    el_rumble_asset(PKG)                             # C383 (#126): Driver 2's El-train rumble (Chicago)
    c505_env_asset(PKG)                              # C505 (#175): Driver 2's Havana church sound (CHI_C505=1)
    c528_env_asset(PKG)                              # C528 (#183): Driver 2's Chicago ballpark crowd (CHI_C528=1)
    c587_snd_asset(PKG)                              # C587 (#195): Driver 2's Take a Ride door sounds (CHI_C587=1)
    c553_bigsky_asset(PKG)                           # C553 (#187): Driver 1's BIGSKY car env picture (CHI_C553=1)
    u2_speech_asset(PKG)                             # C396 (#125): Driver 2's mission speech (MissionSay; CHI_U2=1)
    cop_speech_asset(PKG)                            # C139 (#198 r3): Driver 2's cop phrase banks per city (CHI_C139=1)
    ambience_asset(PKG)                              # C590 D5 (#198 r3): Driver 2's city ambience banks (CHI_C590_AMB=1)
    out = [
        "format_version = 5",
        'id = "driver.chicago"',
        'version = "0.1.0"',
        'channel = "developer"',
        'name = "%s"' % PRO_GROUP,   # C131 (user R65): was "Driver - Chicago (work in progress)" (id driver.chicago kept)
        'author = "local"',
        ('description = "Brings Driver 2 to Driver 1: the Driver 2 cities, walking on foot and more. Built from your own Driver 1 and Driver 2 discs."'
         if C224 else
         'description = "WARNING: required for ALL custom Driver 2 maps (Chicago, Havana, Las Vegas, Rio) and for the custom map changes (Newtown, Los Angeles by day, Interview and Desert in Take a Ride, ...). Keep Engine Extensions on. Local-only: engine support and the Driver 2 cities built from your own Driver 2 discs."'),
        'resolver = "declarative"',
        'save_compatibility = "shared"',
        "",
        "[[target]]",
        'game_id = "SLUS-00842"',
        'disc_sha256 = "%s"' % sha256_file(DISC_BIN),
        "",
        "[[feature]]",
        'id = "model-table"',
    ] + ([
        'name = "Driver 1 Pro engine (keep on)"',
        'description = "Needed by Driver 1 Pro and normally hidden. If you can see this, it was switched off: switch it back on."',
        'group = "Driver 1 Pro"',
        "hidden = true",   # C224: the launcher hides it while it is on (always); "Disable all" leaves it alone
    ] if C224 else [
        'name = "Engine Extensions (required)"',
        'description = "WARNING: required for ALL custom Driver 2 maps (Chicago, Havana, Las Vegas, Rio) and for the custom map changes (Newtown, Los Angeles by day, Interview and Desert in Take a Ride, ...). Turning it off breaks them. Lets levels use up to 2048 models (Driver 1 allows 800) and keeps the city object buffer in extra memory; harmless for the original cities. The game code is compiled with it, so turning it off also runs those parts slower."',
        'group = "Full Pro experience"',   # C131 (user R65): was "Chicago" (display only; state keys on feature ids)
    ]) + [
        "default_enabled = true",
        "",
        "[[plugin]]",
        'feature = "model-table"',
        'id = "driver.model-table"',
        "",
        exe_patches.toml(EXE, "model-table"),
    ] + c709_patches() + c710_patches()                  # C709 (#257): FRONTEND's model table; C710 (#259): its card load buffer (default OFF)
    # The package's engine patches must be the ones the native code was generated from:
    # every patched word must already be in disc/SLUS_008.42 (exe_patches --apply, then
    # psxrecomp generate + rebuild). A stale disc exe means a package/engine mismatch.
    plist = exe_patches.all_patches(EXE)
    # CHI_PATCHED_EXE: the recompiler input of an isolated root (opt-in patch groups such as
    # CHI_C45_SKIP=1 must be checked against that exe, not the shared disc/SLUS_008.42)
    patched = os.environ.get("CHI_PATCHED_EXE") or os.path.join(APP, "disc", "SLUS_008.42")
    img, base = exe_patches.load_exe(patched)
    stale = [pc for pc, _old, new, _n in plist
             if struct.unpack_from("<I", img, pc - base)[0] != new]
    if stale:
        raise SystemExit("%s lacks %d of the %d current engine patches (first at %08X): run "
                         "exe_patches.py --apply, then psxrecomp generate and rebuild"
                         % (patched, len(stale), len(plist), stale[0]))
    print("engine patches: %d (disc exe matches)" % len(plist))
    c809_textref(img, base)                              # C809 (#328): text reference of THIS recompiler input (inert unless CHI_C809_TR=1)

    if args.chicago and (args.slot or os.environ.get("CHI_SLOT")):
        extras = extra_cities()                          # M3: Havana / Las Vegas / Rio (build switches CHI_<CITY>_DAY / _NIGHT)
        # Chicago as its own city (2026-10-13): LA.LEV and LA's starts stay original; the
        # plugin (driver.chicago-slot) puts Chicago's disc position into the game's level
        # table entry 3 (0x800BE0A4 + 96: 4 x (byte position, size) from the LEV header,
        # as the boot scan 0x800503xx computes them) when Chicago is chosen, and moves the
        # Take a Ride start in the mission script. Sidecar: 8 + 4 little-endian ints.
        asset = os.path.join(PKG, "assets", "chicago.lev")
        os.makedirs(os.path.dirname(asset), exist_ok=True)
        shutil.copyfile(args.chicago, asset)
        hdr = struct.unpack_from("<8I", open(asset, "rb").read(40), 8)
        entry = []
        for k in range(4):
            entry += [CHICAGO_LBA * 2048 + hdr[2 * k], hdr[2 * k + 1]]
        # night Chicago (optional): right after the day file, on a 1000-sector boundary;
        # the sidecar then carries its 8 entry words too (20 ints)
        night_asset = os.path.join(PKG, "assets", "chicago_night.lev")
        night_lba = CHICAGO_LBA + (os.path.getsize(asset) // 2048 // 1000 + 1) * 1000
        night = []
        if args.night:
            shutil.copyfile(args.night, night_asset)
            nh = struct.unpack_from("<8I", open(night_asset, "rb").read(40), 8)
            for k in range(4):
                night += [night_lba * 2048 + nh[2 * k], nh[2 * k + 1]]
        elif os.path.exists(night_asset):
            os.remove(night_asset)
        # minimap frame (C12) and Chicago's skies (C10, a relocated SKY.BIN with 3 more skies:
        # Driver 1's 13 stay byte-identical; CHI_SKY=0 keeps the original)
        mm = minimap_params(args.chicago) if os.environ.get("CHI_MAP_FRAME", "1") != "0" else None
        import minimap_cal                             # C154: calibrated frame + assets/mapcal.bin (exe c154 words)
        mm = minimap_cal.apply(__import__("cityprofile").P.name, mm, os.path.join(PKG, "assets"))
        print("minimap: %s" % ("Driver 2's map, CITY 3 frame %s" % (mm,) if mm else "LA's (level has LA's overlay)"))
        sky_asset = os.path.join(PKG, "assets", "sky.bin")
        sky = os.environ.get("CHI_SKY", "1") != "0"
        last = night_lba if night else CHICAGO_LBA
        last_size = os.path.getsize(night_asset if night else asset)
        sky_lba = last + (last_size // 2048 // 1000 + 1) * 1000
        if sky and os.environ.get("CHI_C380") != "0":   # C380 (#123): Chicago's sky layout from its packaged levels + marker
            import polish_sky as _ps
            _c380_lv = [args.chicago, args.night]
            if os.environ.get("CHI_XD_LEVELS") == "1":
                _c380_lv += [q.replace("_%s.lev" % t, "_xd_%s.lev" % t) for q, t in ((args.chicago, "day"), (args.night, "night")) if q]
            _c380_old = os.environ.get("CHI_C367_SKYB_PKG")
            _ps.c380_layout(_c380_lv, os.path.join(PKG, "assets"), "CHICAGO")
        if sky:
            open(sky_asset, "wb").write(chicago_skybin(la_day=bool(os.environ.get("CHI_LA_DAY_LEV")),
                                                       extra=[sk for _d, e in extras for sk in e["skies"]] or None))
            if os.environ.get("CHI_C380") != "0":
                if _c380_old is None:
                    os.environ.pop("CHI_C367_SKYB_PKG", None)
                else:
                    os.environ["CHI_C367_SKYB_PKG"] = _c380_old
            sky_off, sky_old = iso_record([b"DRIVER", b"DATA", b"SKY.BIN;1"])
        elif os.path.exists(sky_asset):
            os.remove(sky_asset)
        fill_asset = os.path.join(PKG, "assets", "sky_fill.bin")   # C174 (Polish, CHI_POLISH_SKY_FILL=1, default off): per-sky
        if sky and os.environ.get("CHI_POLISH_SKY_FILL") == "1":  # dome fill colours {r, g, b, 0} (polish_sky.fill_table)
            import polish_sky
            open(fill_asset, "wb").write(polish_sky.fill_table(open(sky_asset, "rb").read()))
        elif os.path.exists(fill_asset):
            os.remove(fill_asset)
        # C174 (Infrastructure #7): the ONE weather sky map (no sky numbers in the plugin): "SKM1", nsky, nmap, fill colours
        # {r, g, b, 0} x nsky (polish_sky.fill_table: Driver 1's 13, then each sky's zenith; the exe's moved table FILP), then
        # nmap x {map, weather, sky, 0}. Maps 0 Miami, 1 San Francisco, 2 Los Angeles (night level), 3 LA by day, 4 New York,
        # 5 Chicago, 6 Havana, 7 Las Vegas, 8 Rio; weathers 0 day, 1 night, 2 rain, 3 dawn, 4 dusk, 5 snow. Only weathers a map
        # offers are listed (the plugin's menu rows follow the map). Driver 1 cities: Driver 1's own numbers (rain / snow =
        # the overcast sky, dawn / dusk = the day sky tinted by the engine); Miami rain = Euro Demo 43's night-rain sky
        # when that optional disc built it (Q81); LA rain = LA's own rain sky (Q80, CHI_POLISH_SKY_LARAIN). Driver 2 cities
        # (Driver 2's rule): rain at night = the night image; dawn / dusk = their images (CHI_POLISH_SKY_DAWNDUSK).
        map_asset = os.path.join(PKG, "assets", "sky_map.bin")
        if sky:
            import polish_sky
            skyb = open(sky_asset, "rb").read()
            fills = polish_sky.fill_table(skyb)
            nsk = len(fills) // 4
            m = {0: {0: 4, 1: 5, 2: SKY_NUMS.get("demo_nrain", 6), 3: 4, 4: 4, 5: 6},
                 1: {0: 10, 1: 11, 2: 12, 3: 10, 4: 10, 5: 12},
                 2: {1: 2, 2: SKY_NUMS.get("la_rain", 3)},
                 4: {0: 7, 1: 8, 2: 9, 3: 7, 4: 7, 5: 9}}
            laday_sky = 16 if os.environ.get("CHI_LA_DAY_LEV") else None
            if laday_sky is not None:
                m[3] = {0: laday_sky, 3: laday_sky, 4: laday_sky, 5: SKY_NUMS.get("la_rain", 3)}
            m[5] = {0: 13, 1: 14, 2: 14}
            if "chi_dawn" in SKY_NUMS:
                m[5].update({3: SKY_NUMS["chi_dawn"], 4: SKY_NUMS["chi_dusk"]})
            base = 13 + 3 + (1 if laday_sky is not None else 0)
            for _d, e in extras:
                mid = {"HAVANA": 6, "VEGAS": 7, "RIO": 8}.get(e["name"].upper())
                k = len(e["skies"])
                if mid is not None and k >= 3:
                    m[mid] = {0: base, 1: base + 1, 2: base + 1}
                    if k >= 5:
                        m[mid].update({3: base + 3, 4: base + 4})
                base += k
            rows = [(mp, w, sk) for mp in sorted(m) for w, sk in sorted(m[mp].items()) if sk < nsk]
            if fills[:52] != b"".join(bytes(c) + b"\0" for c in polish_sky.D1_FILL):
                raise SystemExit("sky map: the first 13 fill colours are not Driver 1's")
            import beta_discs                      # C706 (#254): Q81's Miami night-rain row under Mods 'beta skies'
            if "beta_ny" in SKY_NUMS:
                m[4][0] = SKY_NUMS["beta_ny"]
            if "beta_rain" in SKY_NUMS:
                m[0][5] = SKY_NUMS["beta_rain"]
            rows = [(mp, w, sk) for mp in sorted(m) for w, sk in sorted(m[mp].items()) if sk < nsk]   # C706: again with the beta rows
            c706_beta = {(0, 2): ("demo_nrain", 6), (4, 0): ("beta_ny", 7), (0, 5): ("beta_rain", 6)}
            c706_alt = lambda mp, w, sk: (c706_beta[(mp, w)][1] + 1 if beta_discs.c706_on() and (mp, w) in c706_beta
                                          and sk == SKY_NUMS.get(c706_beta[(mp, w)][0]) else 0)
            open(map_asset, "wb").write(b"SKM1" + struct.pack("<2I", nsk, len(rows)) + fills
                                        + b"".join(bytes([mp, w, sk, c706_alt(mp, w, sk)]) for mp, w, sk in rows))
            print("sky map: %d skies, %d map / weather rows" % (nsk, len(rows)))
        elif os.path.exists(map_asset):
            os.remove(map_asset)
        # Chicago music (milestone 2, Polish): a relocated MUSIC.BIN with D1's songs 0-7 byte-identical and
        # D2 Chicago day / night as songs 8 / 9 (the song-select stub plays them for Chicago only)
        music_asset = os.path.join(PKG, "assets", "music.bin")
        music = os.environ.get("CHI_POLISH_MUSIC", "1") != "0"   # C60 (16.10.): default on (user R23); 0 = off
        music_lba = sky_lba + ((os.path.getsize(sky_asset) // 2048 // 1000 + 1) * 1000 if sky else 0)
        if music:
            # Option A: built here from the player's discs (polish_music: D1 songs 0-7 + D2 Chicago day/night);
            # CHI_MUSIC_BIN = a ready file instead (experiments)
            if os.environ.get("CHI_MUSIC_BIN"):
                shutil.copyfile(os.environ["CHI_MUSIC_BIN"], music_asset)
            else:
                import polish_music
                d2m = inputs.read("d2_MUSIC.BIN")
                mus = polish_music.chicago_music(inputs.read("d1_MUSIC.BIN"), d2m)
                if extras:                               # M3: + the D2 cities' songs at fixed slots: Havana 10 / 11,
                    import cityprofile as cp_            # Las Vegas 12 / 13, Rio 14 / 15 (up to the last packaged city)
                    s1_, s2_ = polish_music.songs(inputs.read("d1_MUSIC.BIN")), polish_music.songs(d2m)
                    last_ = max(k for k, (n_, _d, _k) in enumerate(EXTRA_CITIES) if any(e["name"] == n_ for _x, e in extras))
                    add_ = [s2_[2], s2_[6]]               # Chicago 8 / 9 (as chicago_music)
                    for n_, _d, _k in EXTRA_CITIES[:last_ + 1]:
                        add_ += [s2_[cp_.PROFILES[n_].songs[0]], s2_[cp_.PROFILES[n_].songs[1]]]
                    mus = polish_music.pack(s1_ + add_)
                open(music_asset, "wb").write(mus)
            music_off, music_old = iso_record([b"DRIVER", b"SOUND", b"MUSIC.BIN;1"])
            print("music: Chicago songs 8/9 (MUSIC.BIN relocated to LBA %d)" % music_lba)
        elif os.path.exists(music_asset):
            os.remove(music_asset)
        # C63 LA by Day (17.10.): an LA day level (Polish's polish_laday: LA.LEV with day textures), right after the
        # last relocated file on a 1000-sector boundary; the sidecar carries its 8 entry words (words 29-36) and the
        # plugin points level table entry 3 at it when "Los Angeles - Day" is chosen. CHI_LA_DAY_LEV=path (opt-in)
        laday_asset = os.path.join(PKG, "assets", "la_day.lev")
        tail_lba, tail_file = ((music_lba, music_asset) if music else (sky_lba, sky_asset) if sky
                               else (last, night_asset if night else asset))
        laday_lba = tail_lba + (os.path.getsize(tail_file) // 2048 // 1000 + 1) * 1000
        laday = []
        if os.environ.get("CHI_LA_DAY_LEV"):
            shutil.copyfile(os.environ["CHI_LA_DAY_LEV"], laday_asset)
            lh = struct.unpack_from("<8I", open(laday_asset, "rb").read(40), 8)
            for k in range(4):
                laday += [laday_lba * 2048 + lh[2 * k], lh[2 * k + 1]]
            print("LA day: %s at LBA %d" % (os.path.basename(os.environ["CHI_LA_DAY_LEV"]), laday_lba))
        elif os.path.exists(laday_asset):
            os.remove(laday_asset)
        # C101 (25.10.): the 'Extra draw distance' level pair (Polish CHI_POLISH_XDRAW: native 27 x 27 PVS, wider area
        # sets; only .lev and .spc.bin differ). CHI_XD_LEVELS=1: <name>_xd_<day|night>.lev next to the given levels go
        # into the package after the last relocated file; the sidecar carries their 16 entry words (words 37-52) and the
        # plugin loads them while the feature is on. Off (default): package unchanged.
        xd_assets, xd_entries, xd_src = [], [], {}
        if os.environ.get("CHI_XD_LEVELS") == "1" and args.night:
            for tag_, lev_ in (("day", args.chicago), ("night", args.night)):
                x = lev_.replace("_%s.lev" % tag_, "_xd_%s.lev" % tag_)
                if x == lev_ or not os.path.exists(x):
                    raise SystemExit("CHI_XD_LEVELS: %s not found" % x)
                xd_src[tag_] = x
            prev_lba, prev_file = (laday_lba, laday_asset) if laday else (tail_lba, tail_file)
            for tag_ in ("day", "night"):
                xa = os.path.join(PKG, "assets", "chicago_xd_%s.lev" % tag_)
                shutil.copyfile(xd_src[tag_], xa)
                xl = prev_lba + (os.path.getsize(prev_file) // 2048 // 1000 + 1) * 1000
                xh = struct.unpack_from("<8I", open(xa, "rb").read(40), 8)
                for k in range(4):
                    xd_entries += [xl * 2048 + xh[2 * k], xh[2 * k + 1]]
                xd_assets.append((xl, xa))
                prev_lba, prev_file = xl, xa
                print("extra-draw level %s: %s at LBA %d" % (tag_, os.path.basename(xd_src[tag_]), xl))
        else:
            for tag_ in ("day", "night"):
                for xa in (os.path.join(PKG, "assets", "chicago_xd_%s.lev" % tag_),
                           os.path.join(PKG, "assets", "specials_xd_%s.bin" % tag_)):
                    if os.path.exists(xa):
                        os.remove(xa)
        # M3: each extra city's day / night levels (+ C101 extra-draw pair) after the last relocated file, on 1000-sector
        # boundaries (their 8 entry words each go into assets/<dir>/slot.bin)
        city_levels = {}                                  # dirn -> (entry, night, xd)
        if xd_assets:
            prev_lba, prev_file = xd_assets[-1][0], xd_assets[-1][1]
        else:
            prev_lba, prev_file = (laday_lba, laday_asset) if laday else (tail_lba, tail_file)
        hav_assets = []                                   # (lba, file) of every extra city's level (overlays below)
        for dirn, hav in extras:
            hav_entry, hav_night, hav_xd = [], [], []
            for tag_, src_ in (("day", hav["day"]), ("night", hav["night"])):
                if not src_:
                    continue
                ha = os.path.join(PKG, "assets", "%s%s.lev" % (dirn, "" if tag_ == "day" else "_night"))
                shutil.copyfile(src_, ha)
                hl = prev_lba + (os.path.getsize(prev_file) // 2048 // 1000 + 1) * 1000
                hh = struct.unpack_from("<8I", open(ha, "rb").read(40), 8)
                ent = []
                for k in range(4):
                    ent += [hl * 2048 + hh[2 * k], hh[2 * k + 1]]
                (hav_entry if tag_ == "day" else hav_night).extend(ent)
                hav_assets.append((hl, ha))
                prev_lba, prev_file = hl, ha
                print("%s %s: %s at LBA %d" % (hav["name"].capitalize(), tag_, os.path.basename(src_), hl))
            for tag_ in ("day", "night") if hav.get("xd") else ():   # its C101 extra-draw pair (slot words 37-52)
                ha = os.path.join(PKG, "assets", "%s_xd_%s.lev" % (dirn, tag_))
                shutil.copyfile(hav["xd"][tag_], ha)
                hl = prev_lba + (os.path.getsize(prev_file) // 2048 // 1000 + 1) * 1000
                hh = struct.unpack_from("<8I", open(ha, "rb").read(40), 8)
                for k in range(4):
                    hav_xd.extend([hl * 2048 + hh[2 * k], hh[2 * k + 1]])
                hav_assets.append((hl, ha))
                prev_lba, prev_file = hl, ha
                print("%s extra-draw %s: %s at LBA %d" % (hav["name"].capitalize(), tag_, os.path.basename(hav["xd"][tag_]), hl))
            city_levels[dirn] = (hav_entry, hav_night, hav_xd)
        for _n, dirn, _k in EXTRA_CITIES + MP_CITIES:
            if dirn in city_levels:
                continue
            for ha in ("%s.lev" % dirn, "%s_night.lev" % dirn, "%s_xd_day.lev" % dirn, "%s_xd_night.lev" % dirn):
                if os.path.exists(os.path.join(PKG, "assets", ha)):
                    os.remove(os.path.join(PKG, "assets", ha))
        # C277 (Infrastructure #88 10.11.): the Pro Miami level with drivable overpass decks (c277_decks.py) after the last
        # relocated file; assets/c277_miami.bin = 'C277', 1, its 8 level-table entry words, n, the deck quads (<lev>.bin next to
        # it, or CHI_C277_BIN). The plugin (CHI_C277=1) points entry 0 at it in Pro Take a Ride Miami. CHI_C277_LEV=path (opt-in)
        c277_lev, c277_bin = os.path.join(PKG, "assets", "miami_decks.lev"), os.path.join(PKG, "assets", "c277_miami.bin")
        if os.environ.get("CHI_C277_LEV"):
            src_ = os.environ["CHI_C277_LEV"]
            tab_ = os.environ.get("CHI_C277_BIN") or os.path.join(os.path.dirname(src_), "c277_decks_v1.bin")
            tb = open(tab_, "rb").read()
            if tb[:4] != b"C277" or len(tb) != 8 + 56 * struct.unpack_from("<I", tb, 4)[0]:
                raise SystemExit("CHI_C277: %s is not a deck table" % tab_)
            shutil.copyfile(src_, c277_lev)
            cl = prev_lba + (os.path.getsize(prev_file) // 2048 // 1000 + 1) * 1000
            ch = struct.unpack_from("<8I", open(c277_lev, "rb").read(40), 8)
            ent = sum(([cl * 2048 + ch[2 * k], ch[2 * k + 1]] for k in range(4)), [])
            # C343 (#110): a table with sloped ramp quads (record word 13 = K != 0, c343_ramps.py) is asset version 2 (plugins
            # before C343 refuse it: no flat-only reading of a ramp)
            ver_ = 2 if any(struct.unpack_from("<i", tb, 8 + 56 * i + 52)[0] for i in range(struct.unpack_from("<I", tb, 4)[0])) else 1
            open(c277_bin, "wb").write(b"C277" + struct.pack("<9I", ver_, *ent) + tb[4:])
            hav_assets.append((cl, c277_lev))
            prev_lba, prev_file = cl, c277_lev
            print("C277 Pro Miami decks: %s at LBA %d (%d quads)" % (os.path.basename(src_), cl, struct.unpack_from("<I", tb, 4)[0]))
        else:
            for f_ in (c277_lev, c277_bin):
                if os.path.exists(f_):
                    os.remove(f_)
        # C667 (Infrastructure #227, 25.11.): LA airport traffic roads (c667_la_airport.py: 7 roads / 7 junctions, Driver 1's
        # formats; beyond the original). CHI_C667_LEV=1 (opt-in): the player's LA.LEV and the LA day level (CHI_LA_DAY_LEV)
        # patched -> assets/la_c667_night.lev / la_c667_day.lev after the last relocated file; assets/c667_la.bin = 'C667', 1,
        # the night level's 8 entry words, the day level's 8 (0 = none). The plugin (CHI_C667=1) points entry 3 at them in
        # LA's non-classic Take a Ride / Driving Games. Off: package unchanged.
        c667_bin = os.path.join(PKG, "assets", "c667_la.bin")
        c667_files = [os.path.join(PKG, "assets", "la_c667_%s.lev" % t_) for t_ in ("night", "day")]
        if os.environ.get("CHI_C667_LEV") == "1":
            import c667_la_airport
            ents_ = []
            for t_, src_ in (("night", inputs.path("d1_LA.lev")), ("day", os.environ.get("CHI_LA_DAY_LEV"))):
                if not src_:
                    ents_.append([0] * 8)
                    continue
                dst_ = os.path.join(PKG, "assets", "la_c667_%s.lev" % t_)
                open(dst_, "wb").write(c667_la_airport.patch(open(src_, "rb").read()))
                cl = prev_lba + (os.path.getsize(prev_file) // 2048 // 1000 + 1) * 1000
                ch = struct.unpack_from("<8I", open(dst_, "rb").read(40), 8)
                ents_.append(sum(([cl * 2048 + ch[2 * k], ch[2 * k + 1]] for k in range(4)), []))
                hav_assets.append((cl, dst_))
                prev_lba, prev_file = cl, dst_
                print("C667 LA airport traffic %s: %s at LBA %d" % (t_, os.path.basename(src_), cl))
            open(c667_bin, "wb").write(b"C667" + struct.pack("<17I", 1, *ents_[0], *ents_[1]))
        else:
            for f_ in c667_files + [c667_bin]:
                if os.path.exists(f_):
                    os.remove(f_)
        # C37 phase 1 (17.10.): Driver 2's own road surface blocks for the plugin's MapHeight / FindSurfaceD2 hook
        # (d2surf_asset.py; host-only, ~2.2 MB). Default since the user's 'slopes 3' verdict (R31, 18.10.); CHI_D2_SURF=0 = off
        surf_asset = os.path.join(PKG, "assets", "d2_surface.bin")
        if os.environ.get("CHI_D2_SURF", "1") != "0" and args.chicago:
            import d2surf_asset
            open(surf_asset, "wb").write(d2surf_asset.build(inputs.d2_lev(), d2surf_asset.c486_kill(args.chicago)))   # C486 (#170)
            print("d2 surface: %d bytes" % os.path.getsize(surf_asset))
        elif os.path.exists(surf_asset):
            os.remove(surf_asset)
        # Chicago's own Take a Ride picture (Design, design/previews/out): 4-bit 128 x 232 + 16-colour CLUT; the
        # plugin shows it over LA2 while the Chicago row is highlighted (CHI_PREVIEW=0 keeps LA's picture)
        prev_asset = os.path.join(PKG, "assets", "chicago_preview.bin")
        prev_src = os.path.join(HERE, "..", "design", "previews", "out", __import__("cityprofile").P.name)
        if not c206_on() and os.environ.get("CHI_PREVIEW", "1") != "0" and os.path.exists(prev_src + ".4bit"):   # C206: below
            blk, clut = open(prev_src + ".4bit", "rb").read(), open(prev_src + ".clut", "rb").read()
            if len(blk) not in (64 * 228, 64 * 232) or len(clut) != 32:   # 228 rows = LA2's quad; 232 cropped
                raise SystemExit("preview: unexpected sizes %d / %d" % (len(blk), len(clut)))
            open(prev_asset, "wb").write(blk + clut)
        elif os.path.exists(prev_asset):
            os.remove(prev_asset)
        c206_assets(os.path.join(PKG, "assets"))
        c909_assets(os.path.join(PKG, "assets"))     # C909: after c206_assets
        tanner_assets(os.path.join(PKG, "assets"))   # C204 1c
        u2_assets(os.path.join(PKG, "assets"))       # C268 U1
        stable_end = stable_pages_end(args.chicago)
        print("stable pages: below index %d (C45 skip-resident)" % stable_end if stable_end else "stable pages: none")
        # sidecar: entry 8, starts 4, night entry 8 (zeros: none), minimap 6 (zeros: LA's), flags (1 = sky),
        # stable-page end (C45: area pages below it have one content everywhere and may be skipped when resident)
        cars, d2ply = city_assets(args.chicago, args.night, os.path.join(PKG, "assets"), xd_src)
        with open(os.path.join(PKG, "assets", "chicago_slot.bin"), "wb") as f:
            f.write(struct.pack("<8I4i8I6I3I", *entry, *LA_START, *CHICAGO_START, *(night or [0] * 8),
                                *(mm or [0] * 6), (1 if sky else 0) | (2 if music else 0)
                                | (4 if sky and laday else 0), stable_end, cars))
            f.write(struct.pack("<8I", *(laday or [0] * 8)))   # C63: + LA day's 8 entry words (37 ints; zeros: none)
            f.write(struct.pack("<16I", *(xd_entries or [0] * 16)))   # C101: + the extra-draw entries (53 ints; zeros: none)
            f.write(struct.pack("<i", -int(__import__("cityprofile").P.water_level)))   # word 53: water surface (y up)
            f.write(struct.pack("<i", int(CHICAGO_ROT)))   # word 54: the start heading (C156: D2's, Chicago 0)
            f.write(struct.pack("<2i", *CHICAGO_START_NIGHT))   # words 55-56: the night start (C156; = day for Chicago)
        # C181: assets/survival.bin "SRV1" + 4 rows (city id 0 Chicago .. 3 Rio) {flag, x, z, heading, cop x, cop z, cop heading}
        # (D1 units; flag 0 = the city has no Survival -> its row stays grey in Survival)
        sv_rows = [[0] * 7 for _ in range(9 if any(h.get("mp") for _d, h in extras) else 4)]   # #353: + sets 4..8
        _sv = __import__("cityprofile").survival_start(__import__("cityprofile").P)
        if _sv:
            sv_rows[0] = [1, *worldscale.to_d1(*_sv[0]), _sv[1], *worldscale.to_d1(*_sv[2]), _sv[3]]
        for dirn, hav in extras:
            cid = (4 + [d for _n, d, _k in MP_CITIES].index(dirn)) if hav.get("mp") else 1 + [d for _n, d, _k in EXTRA_CITIES].index(dirn)
            if hav.get("surv"):
                sv_rows[cid] = [1] + list(hav["surv"])
        with open(os.path.join(PKG, "assets", "survival.bin"), "wb") as f:
            f.write(b"SRV1" + b"".join(struct.pack("<7i", *r) for r in sv_rows))
        nsky = 13 + 3 + (1 if laday else 0)              # the first sky number after Chicago's (and LA day's)
        sky_base = {"CHICAGO": 13 if sky else 0}          # #353: city -> its first sky (the MP sets reuse the parent's)
        for dirn, hav in extras:                         # M3: each extra city's sidecar, chicago_slot.bin's layout (55 ints);
            hav_entry, hav_night, hav_xd = city_levels[dirn]   # flags: bit 0 sky, bit 1 music, bits 8-15 its first sky
            hflags = (1 | nsky << 8 if sky and hav["skies"] else 0) | (2 if music else 0)   # number (day, +1 night, +2 rain)
            if hav.get("mp"):
                hflags = (1 | sky_base[hav["name"]] << 8 if sky_base.get(hav["name"]) else 0) | (2 if music else 0)
            elif sky and hav["skies"]:
                sky_base[hav["name"]] = nsky
            with open(os.path.join(PKG, "assets", dirn, "slot.bin"), "wb") as f:
                f.write(struct.pack("<8I4i8I6I3I", *hav_entry, *LA_START, *hav["start"], *(hav_night or [0] * 8),
                                    *(hav["mm"] or [0] * 6), hflags, hav["stable_end"], hav["cars"]))
                f.write(struct.pack("<8I16I", *([0] * 8), *(hav_xd or [0] * 16)))
                f.write(struct.pack("<i", -int(hav["water"])))   # word 53: the city's water surface (y up)
                f.write(struct.pack("<i", int(hav.get("rot", 0))))   # word 54: the start heading (4096 = full turn)
                f.write(struct.pack("<2i", *hav.get("start_night", hav["start"])))   # words 55-56: the night start (C156)
            if hav.get("mp") and hav["name"] == "RIO":   # #353: Rio Track = Rio's MP set with the Mountain Track start
                _t = hav["track"]                    # computed in the city's own process (its D1 offsets)
                _tw = list(struct.unpack("<57i", open(os.path.join(PKG, "assets", dirn, "slot.bin"), "rb").read()))
                _tw[10:12] = _t[:2]; _tw[54] = _t[2]; _tw[55:57] = _tw[10:12]
                open(os.path.join(PKG, "assets", dirn, "track.bin"), "wb").write(struct.pack("<57i", *_tw))
                print("Rio Track slot: start %s heading %d" % (_tw[10:12], _t[2]))
            print("%s slot: skies from %d, cars 0x%X" % (hav["name"].capitalize() + (" MP" if hav.get("mp") else ""),
                                                         (hflags >> 8) & 0xFF, hav["cars"]))
            nsky += len(hav["skies"]) if sky else 0
        c224_pages = C224 and os.environ.get("CHI_MENU_PAGES") == "1"   # C224: no classic-menu options in pages packages
        claim = onfoot_claim()
        print("C224: %s, on-foot plugin %s" % ("on" if C224 else "off (CHI_C224=0)",
                                               "in Driver 1 Pro" if claim else "left to driver.personal"))
        out += [
            "[[feature]]",
            'id = "chicago-slot"',
        ] + ([
            'name = "Driver 1 Pro"',
            'description = "Everything new in one switch: the Driver 2 cities Chicago, Havana, Las Vegas and Rio (page 2 of Take a Ride), Newtown, Los Angeles by day, the Interview and the Desert, a weather and car choice before you drive, and getting out of the car to walk like in Driver 2 (stop, then hold Up + Triangle). Off = the original Driver 1."',
        ] if C224 else [
            'name = "Driver 2 cities (own Take a Ride rows, Los Angeles restored)"',
            'description = "Adds the Driver 2 cities (Chicago, Havana, Las Vegas, Rio, as far as this package carries them) as their own Take a Ride rows on page 2, a weather choice after picking a city (Day, Night, Rain, Dawn, Dusk; the Driver 1 cities also Snow) and a car select in the Driver 2 cities (any Driver 1 or Driver 2 car). Los Angeles stays the original, plus Los Angeles by day. Needs Engine Extensions (required)."',
        ]) + [
            'group = "%s"' % PRO_GROUP,   # C131 (user R65): was "Chicago" (display only; state keys on feature ids)
            # C224 r2 (user 07.11. Q97): Driver 1 Pro is on in a fresh install; a state that names chicago-slot keeps its value
            "default_enabled = %s" % ("true" if C224 else "false"),
            "",
            "[[plugin]]",
            'feature = "chicago-slot"',
            'id = "driver.chicago-slot"',
            "",
        ] + ([
            "[[plugin]]",                 # C224: on foot (Driver 2) is part of Driver 1 Pro
            'feature = "chicago-slot"',
            'id = "driver.on-foot"',
            "",
        ] if claim else []) + ([] if c224_pages else [
            "[[option]]",
            'feature = "chicago-slot"',
            'id = "city"',
            'label = "Classic menu only: the Los Angeles row starts"',
            'type = "choice"',
            'default = "chicago"',
            "",
            "[[option.choice]]",
            'value = "chicago"',
            'label = "Chicago"',
            "",
            "[[option.choice]]",
            'value = "la"',
            'label = "Los Angeles (original)"',
            "",
            "[[option]]",
            'feature = "chicago-slot"',
            'id = "menu"',
            'label = "Take a Ride city menu"',
            'type = "choice"',
            'default = "%s"' % ("pages" if os.environ.get("CHI_MENU_PAGES") == "1" else "classic"),
            "",
            "[[option.choice]]",
            'value = "classic"',
            'label = "Classic (Chicago as the 5th row)"',
            "",
            "[[option.choice]]",
            'value = "pages"',
            'label = "Two pages (Driver 1 / Driver 2 cities)"',
            "",
        ]) + [
            "[[overlay]]",
            'feature = "chicago-slot"',
            'target = "disc_user"',
            "offset = %d" % (CHICAGO_LBA * 2048),
            'file = "assets/chicago.lev"',
            'sha256 = "%s"' % sha256_file(asset),
            "",
        ] + ([
            "[[overlay]]",
            'feature = "chicago-slot"',
            'target = "disc_user"',
            "offset = %d" % (night_lba * 2048),
            'file = "assets/chicago_night.lev"',
            'sha256 = "%s"' % sha256_file(night_asset),
            "",
        ] if night else []) + ([
            "[[overlay]]",
            'feature = "chicago-slot"',
            'target = "disc_user"',
            "offset = %d" % (sky_lba * 2048),
            'file = "assets/sky.bin"',
            'sha256 = "%s"' % sha256_file(sky_asset),
            "",
            "# DRIVER/DATA/SKY.BIN directory record -> the copy with Chicago's skies",
            "[[patch]]",
            'feature = "chicago-slot"',
            'target = "disc_user"',
            "offset = %d" % sky_off,
            'expected = "%s"' % hexbytes(sky_old),
            'replace = "%s"' % hexbytes(extent_bytes(sky_lba, os.path.getsize(sky_asset))),
            "",
        ] if sky else []) + ([
            "[[overlay]]",
            'feature = "chicago-slot"',
            'target = "disc_user"',
            "offset = %d" % (music_lba * 2048),
            'file = "assets/music.bin"',
            'sha256 = "%s"' % sha256_file(music_asset),
            "",
            "# DRIVER/SOUND/MUSIC.BIN directory record -> the copy with Chicago's songs 8 / 9",
            "[[patch]]",
            'feature = "chicago-slot"',
            'target = "disc_user"',
            "offset = %d" % music_off,
            'expected = "%s"' % hexbytes(music_old),
            'replace = "%s"' % hexbytes(extent_bytes(music_lba, os.path.getsize(music_asset))),
            "",
        ] if music else []) + ([
            "[[overlay]]",
            'feature = "chicago-slot"',
            'target = "disc_user"',
            "offset = %d" % (laday_lba * 2048),
            'file = "assets/la_day.lev"',
            'sha256 = "%s"' % sha256_file(laday_asset),
            "",
        ] if laday else []) + sum(([
            "[[overlay]]",
            'feature = "chicago-slot"',
            'target = "disc_user"',
            "offset = %d" % (xl * 2048),
            'file = "assets/%s"' % os.path.basename(xa),
            'sha256 = "%s"' % sha256_file(xa),
            "",
        ] for xl, xa in xd_assets + hav_assets), []) + menu_patches() + _beta_lines(sky_asset if sky else None, sky_lba)
    elif args.chicago:
        asset = os.path.join(PKG, "assets", "chicago.lev")
        os.makedirs(os.path.dirname(asset), exist_ok=True)
        shutil.copyfile(args.chicago, asset)
        size = os.path.getsize(asset)
        rec_off, rec_old = dir_record(b"LA.LEV;1")
        out += [
            "[[feature]]",
            'id = "chicago-la"',
            'name = "Chicago (replaces Los Angeles)"',
            'description = "Old test mode: Chicago loaded in place of Los Angeles (no own Take a Ride row). Use Driver 2 cities instead. Needs Engine Extensions (required)."',
            'group = "%s"' % PRO_GROUP,   # C131 (user R65): was "Chicago" (display only; state keys on feature ids)
            "default_enabled = false",
            "",
            "[[overlay]]",
            'feature = "chicago-la"',
            'target = "disc_user"',
            "offset = %d" % (CHICAGO_LBA * 2048),
            'file = "assets/chicago.lev"',
            'sha256 = "%s"' % sha256_file(asset),
            "",
        ] + start_patches() + [
            "# DRIVER/LEVELS/LA.LEV directory record: extent (LE+BE) and size (LE+BE)",
            "[[patch]]",
            'feature = "chicago-la"',
            'target = "disc_user"',
            "offset = %d" % rec_off,
            'expected = "%s"' % hexbytes(rec_old),
            'replace = "%s"' % hexbytes(extent_bytes(CHICAGO_LBA, size)),
            "",
        ]

    path = os.path.join(PKG, "manifest.toml")
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    print("wrote", path)


if __name__ == "__main__":
    main()

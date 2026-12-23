"""setup_chicago.py - Option A (R25): build the Chicago package from the player's disc images, one command.

    python setup_chicago.py --build build-test        convert day + night from the discs, package, install
    python setup_chicago.py --pkg DIR                 package into DIR (a driver.chicago/0.1.0 folder)
    python setup_chicago.py --levels-only             only the two converted levels (printed paths)
    python setup_chicago.py --recipe NAME --out ROOT  C671: an approved probe's package (recipe.py, chicago/recipes/<slug>.json)
                                                      into ROOT/driver.chicago/0.1.0, '@@' progress lines; --auto uses a recipe
                                                      when CHI_PLAYER_RECIPE names one (or the installed package was built from one)

Reads ONLY the registered discs (inputs.py; CHI_INPUTS=disc unless --inputs work), converts Chicago day
(Driver 2 LEVELS/CHICAGO.LEV) and night (NLEVELS/CHICAGO.LEV), then runs build_package.py (sky, music,
disc patches against the player's Driver 1 disc). Deterministic: the same discs, code and switches give
byte-identical files. Cache: <setup cache>/out/chicago_<day|night>_<key>.lev, key = md5 of the converter
sources + every CHI_* switch + the input md5s, so a rebuild only converts again when something changed
(--force: always). Release recipe = RECIPE below (switches every release build uses); CHI_* switches in
the environment override or extend it (experiments). Never installs into build-release; build-dev needs
--dev (only on the user's go, and only while no build-dev exe runs).
"""
from __future__ import annotations

import argparse
import glob
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time

import inputs

HERE = inputs.HERE
APP = inputs.APP
OUT = os.path.join(inputs.CACHE, "out")
LOGS = os.path.join(inputs.CACHE, "logs")

# switches of the current Chicago release build (b16b recipe: D1 road network for traffic; the rest are
# convert.py defaults). Package: Chicago as its own city with the two-page menu.
# 23.10. (user 52, Polish + Strategy): the player build = probe "special damage 2" (var_polish_specdmg2): RECIPE only, the
# converter defaults stay (QA / EXP / var_* builds unchanged). CHI_NIGHT_MOON acts on night only; CHI_D2_LEV is per level.
# 27.10. (Strategy, after the 'havana 1' ship): the recipe follows the SHIPPED package = Polish's cheats6 levels (+ d2wheel ride,
# shadow sidecar) for every city; CHI_NIGHT_MOON only on night conversions (as Polish ran them); the Extra-draw pair of
# each city adds CHI_POLISH_XDRAW=1. CITIES lists every shipped city (Chicago, Havana; Las Vegas / Rio join here).
# 30.10. (ship of probe 'd2 cities 7', user go via Strategy): + Polish's chi8 / hav10 / vegas7 / rio6 switches: player
# shadow sidecar (C138), light rows with the cog shift (C145), D2 ride rows (C144), Las Vegas' day civilians for both
# times (C146 'day' until per-time civilian assets ship); Las Vegas converts with CHI_CLUT_MARGIN=3 (vegas4..7).
# 02.11. (ship of probe 'd2 cities 25', Infrastructure #15): + Polish's chi9..chi13 / hav11..hav15 / vegas8..vegas12 /
# rio7..rio11 switches: C152 SMOKEFIX, C147 CARHDR=day, D2TRAFFIC=1 (per-time civilians), C151 FITLARGE + player FITANGLE 5,
# C159 EXHAUST, C162 RIDEEXACT, C165 SPTZ, C150 CARBOX, C146 CYCLE; package side: C174 dawn/dusk + LA rain skies, C157 car packs (car_packs()).
RECIPE = {"CHI_ROADS": "1", "CHI_S4": "1", "CHI_POLISH_D2CARS": "1", "CHI_POLISH_CARMIX_HALF": "1",
          "CHI_POLISH_S1_SLOT15": "1", "CHI_POLISH_STREAM_INMEM": "1", "CHI_POLISH_SPECDMG": "1",
          "CHI_POLISH_SPCRIDE": "d2wheel", "CHI_POLISH_SPCSHADOW": "1", "CHI_POLISH_PLAYERSHADOW": "1",
          "CHI_POLISH_LIGHTCOG": "1", "CHI_POLISH_WHEELROAD": "1", "CHI_POLISH_D2TRAFFIC": "1",
          "CHI_POLISH_SMOKEFIX": "1", "CHI_POLISH_CARHDR": "day", "CHI_POLISH_FITLARGE": "1", "CHI_POLISH_CARS_FITANGLE": "5",
          "CHI_POLISH_EXHAUST": "1", "CHI_POLISH_RIDEEXACT": "1", "CHI_POLISH_SPTZ": "1",
          "CHI_POLISH_CARBOX": "1", "CHI_POLISH_CYCLE": "1",   # C150 .cbx.bin / C146 .cyc.bin sidecars (chi8 / chi9 on)
          # 08.11. (ship of probe 'd2 cities 44', Infrastructure #70): + C234 (#59) = the chi16 / hav16 / vegas13 / rio12 set:
          # tile shape flag fix, level-100 gates dropped, Chicago bridge roads (BRIDGEROADS acts on Chicago only)
          "CHI_C234_TILEFLAG": "1", "CHI_C234_LEVEL100": "1", "CHI_C234_BRIDGEROADS": "1",
          # 09.11. (ship of probe 'd2 cities 45', Infrastructure #80): + the var_m45_* set (#73's conv45) for all 4 cities:
          # C261 D2 lane roads, C258 collision spheres, C259 water tiles in their own cell + hidden land-gap water dropped
          # (Chicago / Rio extras in CITIES below)
          "CHI_C261_ROADS": "1", "CHI_C258_SPHERE": "1", "CHI_C259_SPAN": "1", "CHI_C259": "1"}
NIGHT_RECIPE = {"CHI_NIGHT_MOON": "1"}
XD_RECIPE = {"CHI_POLISH_XDRAW": "1"}
PACKAGE_RECIPE = {"CHI_SLOT": "1", "CHI_MENU_PAGES": "1", "CHI_XD_LEVELS": "1"}
# shipped cities: tag (level / staging name), extra converter env, the build_package switches for its day / night level
# (None = the main --chicago / --night arguments), the inputs it needs
CITIES = [
    # 45 ship (#80): Chicago = C240 event textures, C253 piers + deck textures, long-polygon subdivision 6000 (var_m45_chi)
    dict(tag="chicago", env={"CHI_C240_EVTEX": "1", "CHI_C253_PIERS": "1", "CHI_C253_DECKTEX": "1",
                             "CHI_POLISH_SUBDIV_LONG": "6000"}, pkg=None, needs=("d2_CHICAGO.LEV", "d2_CHICAGO_night.lev")),
    dict(tag="havana", env={"CHI_CITY": "HAVANA"}, pkg=("CHI_HAVANA_DAY", "CHI_HAVANA_NIGHT"),
         needs=("d2_HAVANA.LEV", "d2_HAVANA_night.lev")),
    # #89 r2: CHI_U2_EVTEX = the D2 mission event models' textures resident (TRAIN, DETONATOR, CHOPPER*, FOAM, ROTOR)
    dict(tag="vegas", env={"CHI_CITY": "VEGAS", "CHI_CLUT_MARGIN": "3", "CHI_U2_EVTEX": "1"}, pkg=("CHI_VEGAS_DAY", "CHI_VEGAS_NIGHT"),
         needs=("d2_VEGAS.LEV", "d2_VEGAS_night.lev")),
    dict(tag="rio", env={"CHI_CITY": "RIO", "CHI_C254_RIOSEA": "1", "CHI_U2_EVTEX": "1", "CHI_U2_KEEPDET": "1"}, pkg=("CHI_RIO_DAY", "CHI_RIO_NIGHT"),
         needs=("d2_RIO.LEV", "d2_RIO_night.lev")),
]
# switches that do not change a converted level (package/test plumbing)
NOT_LEVEL = {"CHI_PKG_DIR", "CHI_START", "CHI_TEST_BUILD", "CHI_SETUP_CACHE", "CHI_SLOT", "CHI_NIGHT", "CHI_MENU_PAGES",
             "CHI_LEV", "CHI_SKY", "CHI_PREVIEW", "CHI_MAP_FRAME", "CHI_PATCHED_EXE", "CHI_COSMETICS_DAY",
             "CHI_COSMETICS_NIGHT", "CHI_POLISH_MUSIC", "CHI_D2_LEV", "CHI_INPUTS", "CHI_C206", "CHI_C206_NO_NEWTOWN", "CHI_C206_BPP", "CHI_C206_COVERS", "CHI_C909", "CHI_TANNER", "CHI_C210", "CHI_U2"}


def converter_sources():
    """The chicago/*.py files convert.py imports (directly or inside functions), found statically."""
    from modulefinder import ModuleFinder
    mf = ModuleFinder(path=[HERE])
    mf.run_script(os.path.join(HERE, "convert.py"))
    here = os.path.normcase(HERE)
    return sorted(m.__file__ for m in mf.modules.values()
                  if m.__file__ and os.path.normcase(os.path.dirname(os.path.abspath(m.__file__))) == here)


def level_key(env: dict, tod: str) -> str:
    h = hashlib.md5()
    for f in converter_sources():                 # only what convert.py imports: tool/package edits keep the levels
        h.update(os.path.basename(f).encode() + b"\0" + open(f, "rb").read())
    for k in sorted(env):
        if k.startswith("CHI_") and k not in NOT_LEVEL:
            h.update(("%s=%s\n" % (k, env[k])).encode())
    for name in sorted(inputs.INPUTS):
        h.update(inputs.INPUTS[name][3].encode())
    h.update(tod.encode())
    return h.hexdigest()[:10]


def convert(env: dict, tod: str, force: bool, stream: bool = False, tag: str = "chicago") -> str:
    if tod == "night":
        env = dict(env, **NIGHT_RECIPE)
    key = level_key(env, tod)
    out = os.path.join(OUT, "%s_%s_%s.lev" % (tag, tod, key))
    if os.path.exists(out) and not force:
        print("%s %s: cached %s" % (tag, tod, out))
        return out
    os.makedirs(OUT, exist_ok=True)
    os.makedirs(LOGS, exist_ok=True)
    log = os.path.join(LOGS, "%s-convert-%s-%s.log" % (time.strftime("%m%d-%H%M%S"), tag, tod))
    e = dict(env, CHI_D2_LEV=tod)
    t0 = time.time()
    print("%s %s: converting (log %s) ..." % (tag, tod, log), flush=True)
    with open(log, "w", encoding="utf-8", errors="replace") as f:
        if stream:                                   # --auto: the player watches the progress in the console
            p = subprocess.Popen([sys.executable, "-u", "convert.py", out], cwd=HERE, env=e, stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
            for line in p.stdout:
                f.write(line)
                print("   [%3.0f s] %s" % (time.time() - t0, line.rstrip()[:110]), flush=True)
            r = subprocess.CompletedProcess(p.args, p.wait())
        else:
            r = subprocess.run([sys.executable, "convert.py", out], cwd=HERE, env=e, stdout=f, stderr=subprocess.STDOUT)
    if r.returncode:
        tail = open(log, encoding="utf-8", errors="replace").read().splitlines()[-8:]
        raise SystemExit("%s conversion failed (exit %d):\n  %s" % (tod, r.returncode, "\n  ".join(tail)))
    print("%s %s: %s (%.0f s)" % (tag, tod, out, time.time() - t0))
    # keep the cache lean: older outputs of the same city / variant / time of day go (with their sidecars)
    for old in glob.glob(os.path.join(OUT, "%s_%s_*.lev" % (tag, tod))):
        if old != out:
            for f in [old] + glob.glob(old + ".*"):
                os.remove(f)
    return out


# R36 (user approved 'la day 6' = var_polish_la_day_15): LA by Day is built from the player's Driver 1 disc with Polish's
# polish_laday.py (mode v15: the frozen design/la_day_v11_cluts.json buildings + the v14 vegetation / props) and passed to
# build_package as CHI_LA_DAY_LEV. CHI_LA_DAY=0: no LA day (the LA row stays night only).
LA_DAY = os.environ.get("CHI_LA_DAY", "1") != "0"


def la_day_sources():
    from modulefinder import ModuleFinder
    mf = ModuleFinder(path=[HERE])
    mf.run_script(os.path.join(HERE, "polish_laday.py"))
    here = os.path.normcase(HERE)
    mods = sorted(m.__file__ for m in mf.modules.values()
                  if m.__file__ and os.path.normcase(os.path.dirname(os.path.abspath(m.__file__))) == here)
    design = os.path.join(HERE, "..", "design")
    return mods + sorted(glob.glob(os.path.join(design, "la_day_*.py")) + glob.glob(os.path.join(design, "la_day_*.json")))


def la_day_key(env: dict) -> str:
    h = hashlib.md5()
    for f in la_day_sources():
        h.update(os.path.basename(f).encode() + b"\0" + open(f, "rb").read())
    for k in sorted(env):
        if k.startswith("CHI_POLISH_LA_DAY"):
            h.update(("%s=%s\n" % (k, env[k])).encode())
    for name in sorted(inputs.INPUTS):
        if name.startswith("d1_"):
            h.update(inputs.INPUTS[name][3].encode())
    return h.hexdigest()[:10]


def la_day(env: dict, force: bool, stream: bool = False) -> str:
    """The LA day level (cached like the Chicago levels): <setup cache>/out/la_day_<key>.lev."""
    key = la_day_key(env)
    out = os.path.join(OUT, "la_day_%s.lev" % key)
    if os.path.exists(out) and not force:
        print("LA day: cached %s" % out)
        return out
    os.makedirs(OUT, exist_ok=True)
    os.makedirs(LOGS, exist_ok=True)
    log = os.path.join(LOGS, "%s-la-day.log" % time.strftime("%m%d-%H%M%S"))
    t0 = time.time()
    print("LA day: building (log %s) ..." % log, flush=True)
    with open(log, "w", encoding="utf-8", errors="replace") as f:
        r = subprocess.run([sys.executable, "polish_laday.py", out], cwd=HERE, env=env, stdout=f, stderr=subprocess.STDOUT)
    if r.returncode or not os.path.exists(out):
        tail = open(log, encoding="utf-8", errors="replace").read().splitlines()[-8:]
        raise SystemExit("LA day build failed (exit %d):\n  %s" % (r.returncode, "\n  ".join(tail)))
    print("LA day: %s (%.0f s)" % (out, time.time() - t0), flush=True)
    for old in glob.glob(os.path.join(OUT, "la_day_*.lev")):
        if old != out:
            os.remove(old)
    return out


# C157 car select (02.11. ship of probe 'd2 cities 25'): the package's car packs (CHI_CARPACKS) are built from the player's
# Driver 1 + Driver 2 discs with Polish's polish_carpack.py (= work/polish_carpacks_6: D1 cities --d1 all + the 39 Driver 2
# models, Interview m07 with New York m08's '8' paint; its own RECIPE fills the level switches), cached like the levels:
# <setup cache>/out/carpacks_<key>/. The Euro Demo 43 Buick comes from build_package (optional disc), not from here.
# 03.11. (ship of probe 'd2 cities 29', Infrastructure #18): + CHI_POLISH_D1AIRULE=1 (C192: Driver 1 packs carry the
# DMGR rule word 2 = packs_7 / packs_8 recipe; Design's car names come from CAR_NAMES).
# C213 (e) (Infrastructure #38 06.11., user review of probe 41): Interview m07 back to its original grey (CHI_POLISH_IV7=grey =
# ny8's geometry, one flat grey paint; = work/polish_carpacks_9).
CARPACK_RECIPE = {"CHI_POLISH_IV7": "grey", "CHI_POLISH_D1AIRULE": "1"}
# C227 (Infrastructure #57 07.11.): "1" = after polish_carpack.py, Design's slim low models (design/lowpoly/make_lowpoly.py
# --slim --inplace) go into every Driver 1 player-car pack without an MLOW (= work/polish_carpacks_10 from packs_9)
C227_LOWS = "1"                                  # 08.11. (ship of probe 44, #70): flipped = work/polish_carpacks_10
LOWPOLY = os.path.join(HERE, "..", "design", "lowpoly")
CAR_NAMES =os.path.join(HERE, "..", "design", "previews", "car_names.json")


def car_packs_key() -> str:
    from modulefinder import ModuleFinder
    mf = ModuleFinder(path=[HERE])
    mf.run_script(os.path.join(HERE, "polish_carpack.py"))
    here = os.path.normcase(HERE)
    h = hashlib.md5()
    for f in sorted(m.__file__ for m in mf.modules.values()
                    if m.__file__ and os.path.normcase(os.path.dirname(os.path.abspath(m.__file__))) == here) + [CAR_NAMES]:
        if os.path.exists(f):
            h.update(os.path.basename(f).encode() + b"\0" + open(f, "rb").read())
    h.update(repr(sorted(CARPACK_RECIPE.items())).encode())
    if C227_LOWS == "1":                         # C227: the low-model generator is part of the packs
        for f in sorted(glob.glob(os.path.join(LOWPOLY, "*.py"))):
            h.update(os.path.basename(f).encode() + b"\0" + open(f, "rb").read())
    for name in sorted(inputs.INPUTS):
        h.update(inputs.INPUTS[name][3].encode())
    return h.hexdigest()[:10]


def car_packs(force: bool, stream: bool = False) -> str:
    out = os.path.join(OUT, "carpacks_%s" % car_packs_key())
    if os.path.isdir(out) and os.path.exists(os.path.join(out, ".done")) and not force:
        print("car packs: cached %s" % out)
        return out
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(LOGS, exist_ok=True)
    log = os.path.join(LOGS, "%s-carpacks.log" % time.strftime("%m%d-%H%M%S"))
    e = {k: v for k, v in os.environ.items() if not k.startswith("CHI_")}
    e.update(CARPACK_RECIPE, CHI_INPUTS=os.environ.get("CHI_INPUTS", "disc"))
    t0 = time.time()
    print("car packs: building (log %s) ..." % log, flush=True)
    with open(log, "w", encoding="utf-8", errors="replace") as f:
        r = subprocess.run([sys.executable, "polish_carpack.py", out, "--d1", "all"], cwd=HERE, env=e,
                           stdout=f, stderr=subprocess.STDOUT)
    if r.returncode:
        tail = open(log, encoding="utf-8", errors="replace").read().splitlines()[-8:]
        raise SystemExit("car packs failed (exit %d):\n  %s" % (r.returncode, "\n  ".join(tail)))
    if C227_LOWS == "1":                         # C227: Design's slim low models into the packs without one
        with open(log, "a", encoding="utf-8", errors="replace") as f:
            r = subprocess.run([sys.executable, os.path.join(LOWPOLY, "make_lowpoly.py"), "--slim", "--inplace"], cwd=LOWPOLY,
                               env=dict(e, CHI_LOWPOLY_PACKS=out), stdout=f, stderr=subprocess.STDOUT)
        if r.returncode:
            raise SystemExit("car packs: make_lowpoly.py failed (exit %d), log %s" % (r.returncode, log))
    open(os.path.join(out, ".done"), "w").write("ok\n")
    print("car packs: %s (%.0f s)" % (out, time.time() - t0), flush=True)
    for old in glob.glob(os.path.join(OUT, "carpacks_*")):
        if os.path.normcase(old) != os.path.normcase(out):
            shutil.rmtree(old, ignore_errors=True)
    return out


def md5(path: str) -> str:
    return inputs._md5(path)

def stage(src: str, name: str) -> str:
    """Copy a cached level + its sidecars to OUT/stage/<name> (build_package finds <city>_xd_<tod>.lev next to
    <city>_<tod>.lev by name)."""
    d = os.path.join(OUT, "stage")
    os.makedirs(d, exist_ok=True)
    dst = os.path.join(d, name)
    for f in glob.glob(dst + "*"):
        os.remove(f)
    for f in [src] + glob.glob(src + ".*"):
        shutil.copyfile(f, dst + f[len(src):])
    return dst


def build_levels(env: dict, force: bool, stream: bool = False, night: bool = True, log=print) -> dict:
    """Every shipped city's levels (day, night, Extra-draw day / night), staged under their package names.
    Returns {tag: {"day": path, "night": path}}. A city whose inputs are missing fails loudly (never a smaller package)."""
    out = {}
    steps = [(c, x, tod) for c in CITIES for x in (False, True) for tod in (("day", "night") if night else ("day",))]
    for i, (c, xd, tod) in enumerate(steps):
        for name in c["needs"]:
            inputs.path(name)                        # SystemExit with the registry message when a disc is missing
        e = dict(env, **c["env"], **(XD_RECIPE if xd else {}))
        tag = c["tag"] + ("_xd" if xd else "")
        if stream:
            print("\n[%d/%d] %s %s%s" % (i + 1, len(steps), c["tag"].capitalize(), "by " + tod, " (Extra draw)" if xd else ""),
                  flush=True)
        lev = convert(e, tod, force, stream=stream, tag=tag)
        p = stage(lev, "%s_%s.lev" % (tag, tod))
        if not xd:
            out.setdefault(c["tag"], {})[tod] = p
    return out


def package_cmd_env(levels: dict, penv: dict):
    """build_package command + env for the staged levels (Chicago = main arguments, others = their switches)."""
    ch = levels["chicago"]
    cmd = [sys.executable, "build_package.py", "--chicago", ch["day"], "--slot"] + (["--night", ch["night"]] if "night" in ch else [])
    penv = dict(penv)
    for c in CITIES:
        if c["pkg"]:
            penv[c["pkg"][0]] = levels[c["tag"]]["day"]
            if "night" in levels[c["tag"]]:
                penv[c["pkg"][1]] = levels[c["tag"]]["night"]
    return cmd, penv


def package_features(pkg: str) -> set:
    """What a package offers: its levels / city asset folders and its manifest's feature ids."""
    f = set()
    a = os.path.join(pkg, "assets")
    for root, dirs, files in os.walk(a):
        rel = os.path.relpath(root, a).replace(os.sep, "/")
        for n in files:
            if n.endswith(".lev"):
                f.add("level " + (n if rel == "." else rel + "/" + n))
        for n in dirs:
            f.add("folder " + (n if rel == "." else rel + "/" + n))
    m = os.path.join(pkg, "manifest.toml")
    if os.path.exists(m):
        import re
        f |= {"feature " + x for x in re.findall(r'(?m)^id\s*=\s*"([^"]+)"', open(m, encoding="utf-8").read())}
    return f


def feature_guard(old_pkg: str, new_pkg: str):
    """A rebuild never ships less than the installed package: missing levels / cities / features fail loudly."""
    if not os.path.isdir(old_pkg):
        return
    # C224 (Infrastructure #55): Driver 1 Pro packages drop the classic-menu options 'city' / 'menu' on purpose
    lost = sorted(package_features(old_pkg) - package_features(new_pkg) - {"feature city", "feature menu"})
    if lost:
        raise SystemExit("the new package would drop %d item(s) the installed one has: %s (installed package kept)"
                         % (len(lost), ", ".join(lost[:12])))


# --- automatic pre-launch step (Option A r3, 16.10.) ------------------------------------------------------------------
# The game's runtime (main.cpp, game.toml [game] prelaunch) runs "setup_chicago.py --auto --build-dir EXE_DIR --check"
# hidden before it loads the mods: exit 0 = the build's Chicago package is current (boot at once), 10 = it must be
# (re)built; then it runs the same command without --check in a visible console and boots afterwards.
AUTO_RECIPE = dict(RECIPE, CHI_POLISH_MUSIC="1",         # user 16.10.: Chicago music on in the player's build
                   CHI_POLISH_D2BANKS="1",               # C143 (30.10. ship): Driver 2's model -> bank map (package time)
                   CHI_POLISH_SKY_DAWNDUSK="1",          # C174 (02.11. ship): Driver 2 dawn / dusk skies (package time)
                   CHI_POLISH_SKY_LARAIN="1")            # C174 (02.11. ship): LA's own rain sky (package time)
# 06.11. (ship of probe 'd2 cities 39', Infrastructure #29): + C206 selector pictures and C204 1c Driver 2 Tanner
# (tanner.tpk) in the player's package, as in the probe env
# 06.11. (candidate 'd2 cities 41', Infrastructure #35): + C210 car-pack twins (<stem>_x.cpk) + assets/c210.bin
# 08.11. (ship of probe 'd2 cities 44', Infrastructure #70): + C227 level-car lows (assets/c227_lows.bin)
AUTO_PACKAGE = dict(PACKAGE_RECIPE, CHI_C206="1", CHI_TANNER="1", CHI_C210="1", CHI_C227_LOWS="1")
STAMP = "setup_stamp.txt"


def auto_log(msg: str):
    os.makedirs(LOGS, exist_ok=True)
    line = "%s | %s" % (time.strftime("%Y-%m-%d %H:%M:%S"), msg)
    with open(os.path.join(LOGS, "auto.log"), "a", encoding="utf-8") as f:
        f.write(line + "\n")
    print(line, flush=True)


def auto_state():
    """(chicago possible?, problem text, stamp) for the registered discs and the current code/switches."""
    problems = []
    reg = inputs.registry()
    for key in ("d1", "d2_disc1"):
        p = reg.get(key)
        if not p or not os.path.exists(p):
            problems.append("%s is %s" % (inputs.PROFILES[key]["title"], "not registered" if not p else "missing (%s)" % p))
            continue
        try:
            if inputs.identify(p) != key:
                problems.append("%s: not %s" % (p, inputs.PROFILES[key]["title"]))
        except SystemExit as e:
            problems.append(str(e))
    demo = reg.get("d1demo")                         # C173: the optional Euro Demo 43 disc (added / removed -> rebuild)
    demo = "%s|%d" % (demo, os.path.getsize(demo)) if demo and os.path.exists(demo) else "-"
    h = hashlib.md5((code_key() + "\0" + inputs.d1_image() + "\0" + demo).encode())
    chicago = not problems
    return chicago, "; ".join(problems), ("chicago:" if chicago else "no-chicago:") + h.hexdigest()


def code_key() -> str:
    """Hash of everything a package is built from on the code side: converter sources + recipe (level_key),
    the package-side scripts, the patched recompiler input disc/SLUS_008.42 and the menu picture."""
    env = dict(AUTO_RECIPE, CHI_INPUTS="disc")
    h = hashlib.md5()
    keys = [level_key(dict(env, **c["env"], **(XD_RECIPE if xd else {}), **(NIGHT_RECIPE if tod == "night" else {})), tod)
            for c in CITIES for xd in (False, True) for tod in ("day", "night")]
    for part in tuple(keys) + (repr(sorted(AUTO_PACKAGE.items())), repr(sorted(AUTO_RECIPE.items())),
                               repr([(c["tag"], sorted(c["env"].items()), c["pkg"]) for c in CITIES])) + \
            ((la_day_key(env),) if LA_DAY else ()) + (car_packs_key(),):
        h.update(part.encode() + b"\0")
    package_side = [os.path.join(HERE, f) for f in ("build_package.py", "exe_patches.py", "polish_music.py", "polish_sky.py",
                                                    "polish_map.py", "polish_cosmetics.py", "inputs.py", "psxiso.py", "polish_d1demo.py",
                                                    "worldscale.py", "levfile.py", "mapinfo.py", "d2overlay.py", "newtown_cop.py",
                                                    "c210_scale.py", "c227_lows.py")]   # c227_lows: 44 ship (#70)
    # C206 (Infrastructure #26): with CHI_C206=1 in AUTO_PACKAGE the selector pictures come from Design's generator at
    # package time: its scripts + the user's Newtown source image (present or not) key the package instead of the local
    # design/previews/out/CHICAGO.* (with the switch off the key is unchanged)
    if AUTO_PACKAGE.get("CHI_C206") == "1":
        prev = [os.path.join(HERE, "..", "design", "previews", f) for f in ("make_c206.py", "make_previews.py")] +                [os.path.join(HERE, "work", "design_src", "c206", f) for f in ("newtown_user_ref.png", "d2_cover_user_ref.png")]
        h.update(b"c206\0" + bytes(int(os.path.exists(f)) for f in prev))
    else:
        prev = sorted(glob.glob(os.path.join(HERE, "..", "design", "previews", "out", "CHICAGO.*")))
    if AUTO_PACKAGE.get("CHI_C909") == "1":              # C909: the picture scripts key the package (off: the key is unchanged)
        h.update(b"c909\0")
        prev = prev + sorted(glob.glob(os.path.join(HERE, "..", "design", "previews", "c909", "*.py")))
    # C204 1c (Infrastructure #28): with CHI_TANNER=1 in AUTO_PACKAGE the package carries assets/tanner.tpk from the D2
    # disc: its extractor (+ the model / texture readers it uses) keys the package (with the switch off the key is unchanged)
    if AUTO_PACKAGE.get("CHI_TANNER") == "1":
        h.update(b"c204t\0")
        prev = prev + [os.path.join(HERE, f) for f in ("tanner_asset.py", "models.py", "texpages.py")]
    for f in package_side + [os.path.join(APP, "disc", "SLUS_008.42")] + prev:
        if os.path.exists(f):
            h.update(open(f, "rb").read())
    return h.hexdigest()


# --- exe binding (16.10., after an unfinished 15:27 build-dev run): a build's package is only (re)built for the
# code state its exe was generated from. <build>/chicago_exe.json holds the exe md5 and the code_key() of that
# state; "setup_chicago.py --mark BUILD" writes it when a freshly generated exe is installed (build-test after each
# regenerate, build-dev on a ship, --dev). auto() skips (logs, boots with the package as is) when the marker is
# missing, the exe is not the marked one or the shared code moved on: never a half-updated package.
MARKER = "chicago_exe.json"


def mark(build_dir: str) -> dict:
    exe = os.path.join(build_dir, "Driver_Recompiled.exe")
    if not os.path.exists(exe):
        raise SystemExit("no exe in %s" % build_dir)
    import exe_patches
    rec = {"exe_md5": md5(exe), "code_key": code_key(), "slus_md5": md5(os.path.join(APP, "disc", "SLUS_008.42")),
           "patches": len(exe_patches.all_patches(inputs.path("d1_SLUS_008.42"))),
           "marked": time.strftime("%Y-%m-%d %H:%M:%S")}
    with open(os.path.join(build_dir, MARKER), "w", encoding="utf-8") as f:
        json.dump(rec, f, indent=1)
    return rec


def binding_problem(build_dir: str) -> str:
    """'' when build_dir's exe is the one marked for the current code state, else why not."""
    mp = os.path.join(build_dir, MARKER)
    if not os.path.exists(mp):
        return "no %s (exe not marked for any code state)" % MARKER
    try:
        rec = json.load(open(mp, encoding="utf-8"))
    except (OSError, ValueError) as e:
        return "unreadable %s: %s" % (MARKER, e)
    exe = os.path.join(build_dir, "Driver_Recompiled.exe")
    if not os.path.exists(exe) or md5(exe) != rec.get("exe_md5"):
        return "exe differs from the marked one (marked %s)" % rec.get("marked")
    if rec.get("code_key") != code_key():
        return "shared code/patches changed since the exe was marked (%s, %s patches)" % (rec.get("marked"), rec.get("patches"))
    return ""


def auto(build_dir: str, check: bool) -> int:
    pkg = os.path.join(os.path.abspath(build_dir), "mods", "packages", "driver.chicago", "0.1.0")
    stamp_file = os.path.join(pkg, STAMP)
    bound = binding_problem(os.path.abspath(build_dir))
    if bound:                                        # never build a package for another exe / code state
        auto_log("auto %s: skipped, package left as is: %s" % (build_dir, bound))
        # C820 R7 (#337): an installed copy's Prepare check (CHI_PLAYER_RECIPE = backend.py only) must not call a stale
        # binding 'ready': 10 = due, the backend's Prepare re-binds its current exe (backend.remark_if_stale) and builds
        return 10 if (check and os.environ.get("CHI_PLAYER_RECIPE")) else 0
    # C671 (Infrastructure #233): the player's recipe = an approved probe (recipe.py). CHI_PLAYER_RECIPE (backend.py's Prepare)
    # names it; a package built from a recipe keeps it (its recipe_stamp.txt), so the game's prelaunch never falls back to
    # AUTO_RECIPE. Neither = the unchanged AUTO_RECIPE path below.
    import recipe
    rp = os.environ.get("CHI_PLAYER_RECIPE") or recipe.installed_recipe(pkg)
    if rp:
        return auto_recipe(build_dir, pkg, recipe.resolve(rp), check)
    chicago, problem, stamp = auto_state()
    stamp += ":" + md5(os.path.join(os.path.abspath(build_dir), "Driver_Recompiled.exe"))[:10]
    # C224 fix (#55): the package's on-foot claim depends on the build's driver.personal manifest -> part of the stamp
    pm = os.path.join(os.path.abspath(build_dir), "mods", "packages", "driver.personal", "1.0.0", "manifest.toml")
    # (only for a manifest WITHOUT on-foot, so an installed package of an older build keeps its stamp and is not rebuilt)
    if os.path.exists(pm) and 'id = "driver.on-foot"' not in open(pm, encoding="utf-8").read():
        stamp += ":of0"
    have = open(stamp_file, encoding="utf-8").read().strip() if os.path.exists(stamp_file) else ""
    if have == stamp:
        return 0
    if check:
        return 10
    os.system("title Building Chicago from your Driver 2 discs")
    t0 = time.time()
    if chicago:
        print("=" * 78 + "\n  Building Chicago from your Driver 2 discs...\n  (first time / after an update: about 30 minutes;"
              " the game starts by itself afterwards)\n" + "=" * 78, flush=True)
        auto_log("auto %s: building Chicago (stamp %s, was %s)" % (build_dir, stamp[-10:], have[-10:] or "none"))
    else:
        print("=" * 78 + "\n  Chicago is not available: %s\n  Driver 1's cities work as usual. Register the disc(s)"
              " (python driver_personal/chicago/inputs.py register IMAGE.cue)\n  and start the game again to build"
              " Chicago.\n" % problem + "=" * 78, flush=True)
        auto_log("auto %s: no Chicago (%s)" % (build_dir, problem))
    env = {k: v for k, v in os.environ.items() if not k.startswith("CHI_")}
    env.update(AUTO_RECIPE, CHI_INPUTS="disc")
    os.environ["CHI_INPUTS"] = "disc"
    try:
        tmp = pkg + ".new"
        shutil.rmtree(tmp, ignore_errors=True)
        penv = dict(env, CHI_PKG_DIR=tmp, **AUTO_PACKAGE)
        if chicago:
            levels = build_levels(env, False, stream=True)
            if LA_DAY:
                print("\nLos Angeles by day", flush=True)
                penv["CHI_LA_DAY_LEV"] = la_day(env, False, stream=True)
            print("\ncar packs", flush=True)
            penv["CHI_CARPACKS"] = car_packs(False, stream=True)
            print("\ninstalling the package", flush=True)
            cmd, penv = package_cmd_env(levels, penv)
        else:
            cmd = [sys.executable, "build_package.py"]       # engine extensions only (the guard below refuses to
                                                             # replace a package that has cities)
        r = subprocess.run(cmd, cwd=HERE, env=penv, capture_output=True, text=True)
        if r.returncode:
            raise SystemExit("build_package failed: " + (r.stderr or r.stdout)[-1500:])
        open(os.path.join(tmp, STAMP), "w", encoding="utf-8").write(stamp + "\n")
        feature_guard(pkg, tmp)
        old = pkg + ".old"
        shutil.rmtree(old, ignore_errors=True)
        if os.path.exists(pkg):
            os.replace(pkg, old)
        os.replace(tmp, pkg)
        shutil.rmtree(old, ignore_errors=True)
    except BaseException as e:
        auto_log("auto %s: FAILED after %.0f s: %s" % (build_dir, time.time() - t0, str(e)[-300:]))
        print("\nChicago could not be built; Driver 1's cities still work. Details: %s" % os.path.join(LOGS, "auto.log"))
        time.sleep(8)
        return 1
    auto_log("auto %s: done in %.0f s (%s)" % (build_dir, time.time() - t0, "Chicago installed" if chicago else "no Chicago"))
    time.sleep(2 if chicago else 6)
    return 0


def auto_recipe(build_dir: str, pkg: str, rp: str, check: bool) -> int:
    """C671: --auto with a recipe: rebuild when the recipe stamp (recipe file + code + discs + this exe) changed."""
    import recipe
    chicago, problem, _stamp = auto_state()
    exe = os.path.join(os.path.abspath(build_dir), "Driver_Recompiled.exe")
    os.environ["CHI_INPUTS"] = "disc"
    extra = ":" + md5(exe)[:10] if os.path.exists(exe) else ""
    stamp = recipe.stamp_of(rp, recipe.load(rp)) + extra
    sf = os.path.join(pkg, recipe.STAMP)
    have = open(sf, encoding="utf-8").read().strip() if os.path.exists(sf) else ""
    if have == stamp:
        return 0
    if check:
        return 10
    if not chicago:
        print("=" * 78 + "\n  The Driver 2 cities are not available: %s\n  Driver 1's cities work as usual.\n" % problem + "=" * 78,
              flush=True)
        auto_log("auto %s: recipe %s, no Driver 2 discs (%s)" % (build_dir, os.path.basename(rp), problem))
        return 0
    os.system("title Building the Driver 2 cities from your Driver 2 discs")
    print("=" * 78 + "\n  Building the Driver 2 cities from your Driver 2 discs...\n  (first time / after an update: up to an hour;"
          " the game starts by itself afterwards)\n" + "=" * 78, flush=True)
    auto_log("auto %s: recipe %s (stamp %s, was %s)" % (build_dir, os.path.basename(rp), stamp[-10:], have[-10:] or "none"))
    t0 = time.time()
    try:
        r = recipe.build(rp, pkg, None, 0, False, mode="legacy", stamp_extra=extra)
    except BaseException as e:
        auto_log("auto %s: recipe FAILED after %.0f s: %s" % (build_dir, time.time() - t0, str(e)[-300:]))
        print("\nThe Driver 2 cities could not be built; Driver 1's cities still work. Details: %s" % os.path.join(LOGS, "auto.log"))
        time.sleep(8)
        return 1
    auto_log("auto %s: recipe %s done in %.0f s (%d / %d files = the probe's)" % (build_dir, os.path.basename(rp), time.time() - t0,
                                                                              r["same"], r["expect"]))
    time.sleep(2)
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--build", help="install into <app>/BUILD/mods/packages/driver.chicago/0.1.0")
    ap.add_argument("--pkg", help="package directory (driver.chicago/0.1.0)")
    ap.add_argument("--dev", action="store_true", help="allow --build build-dev (user's go only)")
    ap.add_argument("--levels-only", action="store_true")
    ap.add_argument("--no-night", action="store_true")
    ap.add_argument("--force", action="store_true", help="convert again even if cached")
    ap.add_argument("--auto", action="store_true", help="pre-launch step for --build-dir (runtime hook)")
    ap.add_argument("--build-dir", help="with --auto: the game's exe folder")
    ap.add_argument("--check", action="store_true", help="with --auto: exit 0 when current, 10 when a build is due")
    ap.add_argument("--mark", metavar="BUILD", help="bind BUILD's exe to the current code/patch state (after installing a "
                    "freshly generated exe there); build-dev needs --dev")
    ap.add_argument("--check-exe", action="store_true",
                    help="build the patched recompiler input (exe_patches --apply) from the D1 image's exe and compare "
                         "it with disc/SLUS_008.42, then exit")
    ap.add_argument("--inputs", default="disc", choices=("disc", "work", "auto"),
                    help="where the D1/D2 inputs come from (default: the registered discs only)")
    # C671 (Infrastructure #233): the package of an approved probe from the player's discs (recipe.py; '@@' progress lines)
    ap.add_argument("--recipe", help="recipe file or probe name (chicago/recipes/<slug>.json): build that probe's package; "
                    "needs --out")
    ap.add_argument("--out", help="with --recipe: ROOT, the package goes to ROOT/driver.chicago/0.1.0")
    ap.add_argument("--personal", help="with --recipe: the game build's driver.personal manifest (on-foot claim)")
    ap.add_argument("--jobs", type=int, default=0, help="with --recipe: parallel conversions (default: by free memory)")
    a = ap.parse_args()
    if a.recipe:
        import recipe
        if not a.out:
            raise SystemExit("--recipe needs --out ROOT")
        recipe.build(recipe.resolve(a.recipe), os.path.join(os.path.abspath(a.out), "driver.chicago", "0.1.0"), a.personal,
                     a.jobs, a.force)
        return
    if a.mark:
        bd = a.mark if os.path.isabs(a.mark) else os.path.join(APP, a.mark)
        if os.path.basename(os.path.normpath(bd)) == "build-release":
            raise SystemExit("build-release is frozen")
        if os.path.basename(os.path.normpath(bd)) == "build-dev" and not a.dev:
            raise SystemExit("build-dev changes only on the user's go: add --dev")
        print(json.dumps(mark(bd)))
        return
    if a.auto:
        if not a.build_dir:
            raise SystemExit("--auto needs --build-dir")
        sys.exit(auto(a.build_dir, a.check))

    env = dict(os.environ)
    env["CHI_INPUTS"] = a.inputs
    for k, v in AUTO_RECIPE.items():       # = the shipped package (music on)
        env.setdefault(k, v)
    os.environ.update({"CHI_INPUTS": a.inputs})
    # fail early with the registry message, before minutes of converting
    for name in inputs.INPUTS:
        if name != "d2_CITY.RAW":
            inputs.path(name)
    if a.check_exe:
        out = os.path.join(inputs.CACHE, "package", "SLUS_008.42.patched")
        os.makedirs(os.path.dirname(out), exist_ok=True)
        r = subprocess.run([sys.executable, "exe_patches.py", inputs.path("d1_SLUS_008.42"), "--apply", out],
                           cwd=HERE, capture_output=True, text=True)
        if r.returncode:
            raise SystemExit("exe_patches failed:" + chr(10) + r.stdout[-1500:] + r.stderr[-1500:])
        ref = os.path.join(APP, "disc", "SLUS_008.42")
        same = md5(out) == md5(ref)
        print("patched exe from the D1 image: %s md5 %s -> %s disc/SLUS_008.42" % (out, md5(out), "IDENTICAL to" if same else "DIFFERS from"))
        sys.exit(0 if same else 1)
    print("inputs: %s (%s)" % (a.inputs, ", ".join("%s=%s" % (k, v) for k, v in sorted(env.items())
                                                   if k.startswith("CHI_") and k not in ("CHI_INPUTS",))))

    levels = build_levels(env, a.force, night=not a.no_night)
    if a.levels_only:
        for t, v in levels.items():
            print(t, " ".join(v.values()))
        return

    if a.build:
        if a.build == "build-release":
            raise SystemExit("build-release is frozen")
        if a.build == "build-dev" and not a.dev:
            raise SystemExit("build-dev changes only on the user's go: add --dev")
        pkg = os.path.join(APP, a.build, "mods", "packages", "driver.chicago", "0.1.0")
    elif a.pkg:
        pkg = os.path.abspath(a.pkg)
    else:
        raise SystemExit("--build NAME or --pkg DIR (or --levels-only)")
    penv = dict(env, CHI_PKG_DIR=pkg)
    for k, v in PACKAGE_RECIPE.items():
        penv.setdefault(k, v)
    if LA_DAY and "CHI_LA_DAY_LEV" not in penv:
        penv["CHI_LA_DAY_LEV"] = la_day(env, a.force)
    if "CHI_CARPACKS" not in penv:
        penv["CHI_CARPACKS"] = car_packs(a.force)
    cmd, penv = package_cmd_env(levels, penv)
    r = subprocess.run(cmd, cwd=HERE, env=penv, capture_output=True, text=True)
    sys.stdout.write("".join("  package: %s\n" % l for l in r.stdout.splitlines()))
    if r.returncode:
        raise SystemExit("build_package failed:\n%s" % r.stderr[-2000:])
    for f in ("chicago.lev", "chicago_night.lev", "la_day.lev", "sky.bin", "music.bin", "chicago_preview.bin", "chicago_slot.bin"):
        p = os.path.join(pkg, "assets", f)
        if os.path.exists(p):
            print("  %-20s %9d  md5 %s" % (f, os.path.getsize(p), md5(p)))


if __name__ == "__main__":
    main()

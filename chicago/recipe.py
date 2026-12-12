"""recipe.py - C671 (Infrastructure #233, 26.11.): the player's Driver 2 cities package = the approved probe's package, rebuilt
from the player's own discs only (no file of chicago/work, which players do not have).

Dev PC (after the user approved a probe):
    python recipe.py gen "d2 cities 61"        -> recipes/d2_cities_61.json from probes.json + the conversion logs
                                                  (devtest/_out/logs) + the probe's published package (devtest/_probe_pkgs)
Player PC (#232's Prepare; also the game's prelaunch via setup_chicago --auto when CHI_PLAYER_RECIPE names a recipe):
    python setup_chicago.py --recipe recipes/d2_cities_61.json --out ROOT [--personal MANIFEST] [--jobs N]
        ROOT/driver.chicago/0.1.0 = the package. '@@STEP i/N text', '@@PCT n', '@@INFO text', '@@DONE', '@@FAIL text' on
        stdout (backend.py's protocol); details in <setup cache>/logs.

A recipe file (recipes/*.json) holds everything the probe's package was made of:
  levels    every converted level (probe basename -> the exact converter env of its conversion log, expected md5)
  products  the other prebuilt inputs (LA day, car packs, Miami decks, ...) as script steps on the player's discs
            (PRODUCT_RULES below: a probe input without a rule fails `gen` loudly, so a new kind of input gets a rule
            before its probe can become the player's recipe)
  work      files build_package reads from chicago/work by fixed name (U2 sim / speech data, pedestrian palettes, the
            Interview lows), made by their generators when missing
  external  inputs no disc holds (REDRIVER2 recordings, the user's own reference pictures): left out on a player's PC;
            each with what the player's package lacks then
  package   build_package's env (paths as '@level/NAME', '@<product>[/NAME]'), the main level, night, slot, menu
  expect    md5 of every file of the probe's published package (the self-check at the end; report only)
Everything is cached in <setup cache>/out/recipe/ by content keys (sources + env + disc input md5s): a re-run converts
only what changed. Deterministic: same discs + same code = byte-identical package (proof: NOTES #233).
Host-only (setup time on the player's PC), like setup_chicago.py; M8's disc builder takes the same recipe.
"""
from __future__ import annotations

import glob
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time

import inputs

HERE = inputs.HERE
APP = inputs.APP
DP = os.path.dirname(HERE)                                   # driver_personal
RECIPES = os.path.join(HERE, "recipes")
OUT = os.path.join(inputs.CACHE, "out", "recipe")
LOGS = os.path.join(inputs.CACHE, "logs")
NOWIN = getattr(subprocess, "CREATE_NO_WINDOW", 0) | (0x00004000 if os.name == "nt" else 0)   # + BELOW_NORMAL_PRIORITY_CLASS
FORMAT = 1

# ------------------------------------------------------------------------------------------------------ rules (dev side)
# A converted level of a probe: work/var_<tag>_<city>[_xd]_<day|night>.lev; its env = the ENV line of the conversion log
# that wrote it (or wrote a byte-identical file: var_m61_hav_* are copies of var_infra217_on_hav_*).
LEVEL_RE = re.compile(r"^var_[a-z0-9]+(?:_[a-z0-9]+)*?_(chi|hav|vegas|rio|chimp|havmp|vegmp|riomp)(?:_e\d+)?(_xd)?_(day|night)\.lev$")
# #365 (probe 77+): the Driver 2 MP levels (#353 var_353_<city>mp_e4_<tod>.lev, package keys CHI_CHIMP_DAY ...); their converter
# env is recipes/mp_353.json (no ENV log in devtest/_out/logs). MP_BASE = the story city whose converter caches they share.
MP_BASE = {"chimp": "chi", "havmp": "hav", "vegmp": "vegas", "riomp": "rio"}
MP_RECIPE = "mp_353.json"
DECKS_CHAIN = [   # C277 / C311 / C343 / C377: Driver 1's MIAMI.LEV -> the Pro Miami level v6 + deck table v3 (NOTES #88 / #100 / #110)
    {"cwd": "chicago", "cmd": ["c277_decks.py", "--resident", "--out-lev", "{tmp}/v3.lev", "--out-json", "{tmp}/v3.json",
                               "--out-bin", "{tmp}/c277_decks_v1.bin"]},
    {"cwd": "chicago", "cmd": ["c311/c311_walls.py", "{tmp}/v3.lev", "{tmp}/v4.lev"]},
    {"cwd": "chicago", "cmd": ["c343/c343_level.py", "{tmp}/v4.lev", "{tmp}/v5.lev"]},
    {"cwd": "chicago", "cmd": ["c377/c377_boxes.py", "{tmp}/v5.lev", "{out}/var_infra110_miami_decks_v6.lev"]},
    {"cwd": "chicago", "cmd": ["c343/c343_ramps.py", "{tmp}/v5.lev", "{tmp}/c277_decks_v1.bin", "{out}/c377_decks_v3.bin"],
     "env": {"C377_GROW": "500", "C377_RAMP_W": "1900"}},
]
# basename of a probe env path -> (product, path inside the product ('' = the product folder itself), product definition)
PRODUCT_RULES = [
    (r"^var_design_la_day_15\.lev$", "la_day", {    # C501 (Design 18.11.): LA by day v15 + the C501 overlay
        "steps": [{"cwd": "chicago", "cmd": ["polish_laday.py", "{out}/var_design_la_day_15.lev"], "env": {"CHI_C501_LADAY": "1"}}]}),
    (r"^var_infra217_carpacks$", "carpacks", {      # C157 packs_10 recipe (setup_chicago CARPACK_RECIPE + C227 lows) + C651_PICKUP
        "dir": True,
        "steps": [{"cwd": "chicago", "cmd": ["polish_carpack.py", "{out}", "--d1", "all"],
                   "env": {"CHI_POLISH_IV7": "grey", "CHI_POLISH_D1AIRULE": "1", "CHI_C651_PICKUP": "1"}},
                  {"cwd": "design/lowpoly", "cmd": ["make_lowpoly.py", "--slim", "--inplace"],
                   "env": {"CHI_POLISH_IV7": "grey", "CHI_POLISH_D1AIRULE": "1", "CHI_LOWPOLY_PACKS": "{out}"}}]}),
    (r"^var_infra244_carpacks$", "carpacks_c694", {   # #244 C694 (probe 62): the var_infra217 packs + the Interview cop's damage rows
        "dir": True,
        "steps": [{"cwd": "chicago", "cmd": ["polish_carpack.py", "{out}", "--d1", "all"],
                   "env": {"CHI_POLISH_IV7": "grey", "CHI_POLISH_D1AIRULE": "1", "CHI_C651_PICKUP": "1", "CHI_C694": "1"}},
                  {"cwd": "design/lowpoly", "cmd": ["make_lowpoly.py", "--slim", "--inplace"],
                   "env": {"CHI_POLISH_IV7": "grey", "CHI_POLISH_D1AIRULE": "1", "CHI_C694": "1", "CHI_LOWPOLY_PACKS": "{out}"}}]}),
    (r"^var_infra251_carpacks$", "carpacks_c701", {   # #251 C701 (probe 64+): the var_infra244 packs (+ their lows) and the
        "dir": True,      # beta Interview cars m06 / m08 (CHI_POLISH_IV68) + m09 = the old Miami Buick (CHI_C701_BUICK), which
        "steps": [        # #251 added WITHOUT a low (no make_lowpoly pass over them): #279 proved 77 / 77 files identical
                  {"cwd": "chicago", "cmd": ["polish_carpack.py", "{out}", "--d1", "all"],
                   "env": {"CHI_POLISH_IV7": "grey", "CHI_POLISH_D1AIRULE": "1", "CHI_C651_PICKUP": "1", "CHI_C694": "1"}},
                  {"cwd": "design/lowpoly", "cmd": ["make_lowpoly.py", "--slim", "--inplace"],
                   "env": {"CHI_POLISH_IV7": "grey", "CHI_POLISH_D1AIRULE": "1", "CHI_C694": "1", "CHI_LOWPOLY_PACKS": "{out}"}},
                  {"cwd": "chicago", "cmd": ["polish_carpack.py", "{tmp}", "--d1", "all"],
                   "env": {"CHI_POLISH_IV7": "grey", "CHI_POLISH_D1AIRULE": "1", "CHI_C651_PICKUP": "1", "CHI_C694": "1",
                           "CHI_POLISH_IV68": "1", "CHI_C701_BUICK": "1"}},
                  {"cwd": "chicago", "cmd": ["-c", "import shutil, sys; [shutil.copyfile(sys.argv[1] + '/' + f, sys.argv[2] + '/' + f) "
                                                   "for f in ('d1_interview_m06.cpk', 'd1_interview_m08.cpk', 'd1_interview_m09.cpk')]",
                                             "{tmp}", "{out}"]}]}),
    (r"^var_infra110_miami_decks_v6\.lev$", "miami_decks", {"steps": DECKS_CHAIN}),
    (r"^c377_decks_v3\.bin$", "miami_decks", {"steps": DECKS_CHAIN}),
    (r"^c309_p(49|77)$", "c309_tracks", {          # C309 / C328 / C665 Driver 2 attract demos (#365: c309_p77 = p49 + C837's
        #                                              attract40N.c837.trk 'clear path' traffic tracks, also REDRIVER2 recordings)
        "external": "REDRIVER2 recordings: attract400..403 .trk / .fx / .ped (+ C837 .c837.trk) were recorded by a private REDRIVER2 trace build "
                    "playing the user's Driver 2 demos (devtest/infra103_r2 tools/r2demo.py + c309/make_tracks.py); no disc "
                    "holds them",
        "without": "no assets/c309 (the 12 tracks, 2 pallets, 2 effect textures and the 4 C665 .rpl): the attract mode "
                   "plays Driver 1's own demos only"}),
]
# files build_package reads from chicago/work by fixed name, per package switch: generator steps (skipped when every listed
# output exists) or external (made by a REDRIVER2 recording / the user's own pictures)
U2_CITIES = ("chicago", "havana", "vegas", "rio")
WORK_RULES = [
    ("CHI_U2", "1", {"name": "u2_sim", "outs": ["u2_world_%s.bin" % c for c in U2_CITIES] + ["u2_%s.lcf" % c for c in U2_CITIES],
                     "steps": [{"cwd": "chicago", "cmd": ["devtools/u2/simdata.py", c]} for c in U2_CITIES]}),
    ("CHI_U2_XA", "1", {"name": "u2_xa", "outs": ["u2_xa_1_0.bin"], "steps": [{"cwd": "chicago", "cmd": ["devtools/u2/xaspeech.py"]}]}),
    ("CHI_U2_CUTPED", "1", {"name": "u2_pedpal", "outs": ["u2_pedpal.bin"],
                            "steps": [{"cwd": "chicago", "cmd": ["devtools/u2/cutpeds.py", "--pedpal"]}]}),
    ("CHI_C227_LOWS", "1", {"name": "iview_lows", "outs": ["design_src/lowpoly/interview/c227_iview_lows.bin"],
                            "steps": [{"cwd": "", "cmd": ["design/lowpoly/make_interview.py"]}]}),
    ("CHI_U2_CUTPED", "1", {"name": "u2_cutped", "glob": ["u2_cutped_*.bin", "u2_cutcar_*.bin"],
                            "external": "REDRIVER2 recordings: the cutscenes' pedestrians (devtools/u2/cutpeds.py) and mission 23's "
                                        "intro car streams (cutcars.py) come from a private REDRIVER2 trace build",
                            "without": "the Driver 2 cutscenes play without their recorded pedestrians; M23's intro cars run on "
                                       "u2_carsim (about 1 % drift)"}),
    ("CHI_C206", "1", {"name": "c206_refs", "glob": ["design_src/c206/newtown_user_ref.png", "design_src/c206/d2_cover_user_ref.png"],
                       "external": "the user's own reference pictures (a Driver beta video frame, the Driver 2 box cover); not on "
                                   "any disc",
                       "without": "Take a Ride shows LA's picture on the Newtown row and Driver 2's front-end picture (or none) "
                                  "for the Driver 2 page cover"}),
]


# before the conversions: files the converter reads by fixed name (switch in a level's env -> generator or frozen data)
PRE_RULES = [   # (level switch, value, spec); outs relative to driver_personal
    ("CHI_NIGHT_MOON", "1", {"name": "sky_moon", "outs": ["design/out/SKYMOON_24.png"],
                             "steps": [{"cwd": "chicago", "cmd": ["recipe.py", "moon"]}]}),
]
FROZEN_RULES = []  # (level switch, value, file, why): recorded small data. Strategy 26.11. (C671 Q1): disc-derived data never
#                    ships, not even as coordinates -> empty; C557's wall list is made on the player's PC (C557_RULE)
# C671 Q1 (#233): Rio's C557 wall list (work/c557_walls_rio.json, read by levels with CHI_C557_WALL=1) = c557_walls.py on a Rio day
# level converted with the same env, without walls and with CHI_C557_PRE_R6=1 (the road map #188 listed it from): the 549 edges
# are identical to #188's recorded list (26.11.), so the Rio levels stay byte-identical. A conversion job of its own ('@c557',
# before Rio day); the Rio conversions read its output through CHI_C557_WALL=<path> (dev PC work/ untouched).
C557_RULE = ("CHI_C557_WALL", "1", "var_m61_rio_day.lev")


def moon(out_dir: str | None = None):
    """design/out/SKYMOON_32.png + SKYMOON_24.png (polish_moon's night moon) from the player's Driver 2 disc: Driver 2
    Chicago's SKYMOON texture (page 2, 224,0, 32 x 32) and its LANCZOS 24 x 24 (= Design's 14.10. files, pixel-identical)."""
    import struct
    from PIL import Image
    from levfile import Lev
    from texpages import read_pages
    out_dir = out_dir or os.path.join(DP, "design", "out")
    lev = Lev.parse(inputs.read("d2_CHICAGO.LEV"))
    ti, pages = read_pages(lev)
    names = lev.loadtime.get(5).data
    for p, dl in enumerate(ti.details):
        for k, d in enumerate(dl):
            if p in pages and names[d[1]:names.index(b"\0", d[1])] == b"SKYMOON":
                _i, _n, x, y, w, h = d
                cw = struct.unpack("<16H", pages[p].cluts[k][:32])
                im = Image.new("RGBA", (w, h))
                im.putdata([((c & 31) << 3, (c >> 5 & 31) << 3, (c >> 10 & 31) << 3, 255) for r in pages[p].rect(x, y, w, h)
                            for c in (cw[v] for v in r)])
                os.makedirs(out_dir, exist_ok=True)
                im.save(os.path.join(out_dir, "SKYMOON_32.png"))
                im.resize((24, 24), Image.LANCZOS).save(os.path.join(out_dir, "SKYMOON_24.png"))
                print("moon -> %s" % out_dir)
                return
    raise SystemExit("no SKYMOON texture in Driver 2's CHICAGO.LEV")


def _md5(path: str) -> str:
    return inputs._md5(path)


def pkg_md5(path: str) -> str:
    """md5 of a package file; build_package's city.json (not read by the game) records the source paths of the Extra-draw
    levels: those count by file name only ('norm:' md5), so a different setup folder is no difference."""
    if os.path.basename(path) == "city.json":
        d = json.load(open(path, encoding="utf-8"))
        d["xd"] = {k: os.path.basename(v.replace("\\", "/")) for k, v in (d.get("xd") or {}).items()}
        return "norm:" + hashlib.md5(json.dumps(d, sort_keys=True).encode()).hexdigest()
    return _md5(path)


def slug(name: str) -> str:
    return re.sub(r"[^a-z0-9]+", "_", name.lower()).strip("_")


def _conv_logs(log_dir: str):
    """{written basename: [(log path, env, size, mtime)]} of every conversion log with an ENV first line."""
    out = {}
    for f in glob.glob(os.path.join(log_dir, "*.log")):
        try:
            with open(f, encoding="utf-8", errors="replace") as fh:
                first = fh.readline()
                if not first.startswith("ENV "):
                    continue
                fh.seek(max(0, os.path.getsize(f) - 4096))
                tail = fh.read()
        except OSError:
            continue
        m = re.findall(r"wrote (.+?\.lev): (\d+) bytes", tail)
        if not m:
            continue
        path, size = m[-1]
        env = dict(kv.partition("=")[::2] for kv in first[4:].split())
        out.setdefault(os.path.basename(path).lower(), []).append((f, env, int(size), os.path.getmtime(f), path))
    return out


def _sidecars_equal(a: str, b: str) -> bool:
    """#337: the converter's sidecar files (<lev>.spc.bin, .cbx.bin, ...) of a and b are byte-identical. A converter switch
    may change only them (C793: Vegas specials; the .lev of #311's levels = var_p70's byte for byte), so a .lev md5 match
    alone picked the wrong log (recipe 75 first draft lacked CHI_C793 -> the ambulance came back in Vegas)."""
    skip = (".ok", ".pkl")
    sa = {x[len(a):] for x in glob.glob(glob.escape(a) + ".*") if not x.endswith(skip)}
    sb = {x[len(b):] for x in glob.glob(glob.escape(b) + ".*") if not x.endswith(skip)}
    return sa == sb and all(_md5(a + s) == _md5(b + s) for s in sa)


def level_source(path: str, logs: dict):
    """(log path, env) of the conversion that made `path`: a log that wrote this file, else one that wrote a file with the
    same role and size that is byte-identical (or, deleted since, the latest one before this file's time)."""
    base = os.path.basename(path).lower()
    size, mt, md = os.path.getsize(path), os.path.getmtime(path), _md5(path)
    role = LEVEL_RE.match(os.path.basename(path)).groups()
    cands = [c for c in logs.get(base, []) if c[2] == size]
    if not cands:
        for b, lst in logs.items():
            mm = LEVEL_RE.match(b)
            if mm and mm.groups() == role:
                cands += [c for c in lst if c[2] == size and c[3] <= mt + 60]
        same = [c for c in cands if os.path.exists(c[4]) and _md5(c[4]) == md and _sidecars_equal(c[4], path)]
        cands = same or [c for c in cands if not os.path.exists(c[4])]
    if not cands:
        raise SystemExit("no conversion log for %s (size %d): add its ENV log to devtest/_out/logs" % (path, size))
    f, env, _s, _m, _p = max(cands, key=lambda c: c[3])
    return f, env


def gen(probe: str, out: str | None = None, log_dir: str | None = None, pkg_dir: str | None = None) -> str:
    """Write the recipe of probes.json entry `probe` (dev PC only: reads chicago/work, the logs and the published package)."""
    pr = json.load(open(os.path.join(DP, "probes.json"), encoding="utf-8"))[probe]
    log_dir = log_dir or os.path.join(APP, "devtest", "_out", "logs")
    pkg_dir = pkg_dir or os.path.join(APP, "devtest", "_probe_pkgs", "probe_" + slug(probe), "driver.chicago", "0.1.0")
    logs = _conv_logs(log_dir)
    rec = {"format": FORMAT, "probe": probe, "made": time.strftime("%Y-%m-%d %H:%M"), "exe_md5": pr.get("exe_md5", ""),
           "levels": {}, "products": {}, "work": [], "external": {}, "package": {}, "expect": {}}
    lev_paths = {}

    def token(v: str) -> str:
        p = v if os.path.isabs(v) else os.path.join(HERE, v)
        b = os.path.basename(os.path.normpath(p))
        if LEVEL_RE.match(b):
            lev_paths[b] = p
            return "@level/" + b
        for rx, name, spec in PRODUCT_RULES:
            if re.match(rx, b):
                if spec.get("external"):
                    rec["external"][name] = {"why": spec["external"], "without": spec["without"]}
                    return "@external/" + name
                pd = rec["products"].setdefault(name, {"steps": spec["steps"], "files": {}})
                if spec.get("dir"):
                    pd["dir"] = True
                    pd["files"] = {os.path.relpath(f, p).replace(os.sep, "/"): _md5(f)
                                   for f in glob.glob(os.path.join(p, "**", "*"), recursive=True) if os.path.isfile(f)}
                    return "@" + name
                pd["files"][b] = _md5(p)
                side = os.path.splitext(p)[0] + ".json"           # the deck table's json travels with it
                if b.endswith(".bin") and os.path.exists(side):
                    pd["files"][os.path.basename(side)] = _md5(side)
                return "@%s/%s" % (name, b)
        raise SystemExit("no producer rule for %s (probe env path): add one to recipe.PRODUCT_RULES" % v)

    env = {}
    for k, v in pr.get("env", {}).items():
        v = str(v)
        if k == "CHI_PATCHED_EXE":   # #293 (probe 69+): the probe's private recompiler input, not a package input; the
            rec["exe_input_md5"] = _md5(v)   # player's = disc/SLUS_008.42 from exe_patches + install/exe_env.txt
            continue
        env[k] = token(v) if re.match(r"^[A-Za-z]:[/\\]|^work/", v) else v
    pk = {"chicago": token(pr["lev"]), "env": env, "slot": bool(pr.get("slot")), "menu": pr.get("menu")}
    if pr.get("night"):
        pk["night"] = token(pr["night"])
    rec["package"] = pk
    # Extra-draw pairs: build_package finds <x>_xd_<tod>.lev next to every <x>_<tod>.lev (CHI_XD_LEVELS=1)
    if env.get("CHI_XD_LEVELS") == "1":
        for b, p in list(lev_paths.items()):
            for tod in ("day", "night"):
                x = p.replace("_%s.lev" % tod, "_xd_%s.lev" % tod)
                if x != p and "_xd_" not in b and os.path.exists(x):
                    lev_paths[os.path.basename(x)] = x
    mp = {}
    if any(LEVEL_RE.match(b).group(1) in MP_BASE for b in lev_paths):        # #365: the MP levels' envs
        mp = json.load(open(os.path.join(RECIPES, MP_RECIPE), encoding="utf-8"))["levels"]
    for b, p in sorted(lev_paths.items()):
        if LEVEL_RE.match(b).group(1) in MP_BASE:
            if b not in mp:
                raise SystemExit("MP level %s is not in recipes/%s" % (b, MP_RECIPE))
            f, lenv = MP_RECIPE, dict(mp[b]["env"])
        else:
            f, lenv = level_source(p, logs)
        # C854 (#366): the registry / cache keys belong to the player's setup (_env passes its own values through); a dev
        # path here stopped every player build at the first MP level (v0.4.0 RC, mp_353.json CHI_GAME_TOML=D:/...)
        lenv = {k: v for k, v in lenv.items() if k not in ("CHI_GAME_TOML", "CHI_SETUP_CACHE")}
        rec["levels"][b] = {"env": {k: lenv[k] for k in sorted(lenv)}, "tod": LEVEL_RE.match(b).group(3),
                            "md5": _md5(p), "size": os.path.getsize(p), "log": os.path.basename(f)}
    lenvs = [v["env"] for v in rec["levels"].values()]
    rec["pre"], rec["frozen"] = [], {}
    for key, val, spec in PRE_RULES:
        if any(e.get(key) == val for e in lenvs):
            rec["pre"].append(spec)
    for key, val, rel, why in FROZEN_RULES:
        if any(e.get(key) == val for e in lenvs):
            f = os.path.join(DP, rel)
            rec["frozen"][rel] = {"why": why, "md5": _md5(f), "text": open(f, encoding="utf-8", newline="").read()}
    walls = [b for b, v in rec["levels"].items() if v["env"].get(C557_RULE[0]) == C557_RULE[1]]
    if walls:                                    # C671 Q1: the wall list from today's converter (see C557_RULE)
        src = next((b for b in walls if LEVEL_RE.match(b).groups()[1:] == (None, "day")), walls[0])
        e = {k: v for k, v in rec["levels"][src]["env"].items() if k != C557_RULE[0]}
        e["CHI_C557_PRE_R6"] = "1"
        rec["c557"] = {"env": e, "from": src, "for": sorted(walls)}
    for key, val, spec in WORK_RULES:
        if env.get(key) != val:
            continue
        if spec.get("external"):
            have = [g for pat in spec["glob"] for g in glob.glob(os.path.join(HERE, "work", pat))]
            if have:
                rec["external"][spec["name"]] = {"why": spec["external"], "without": spec["without"],
                                                 "files": sorted(os.path.relpath(g, os.path.join(HERE, "work")).replace(os.sep, "/") for g in have)}
        else:
            rec["work"].append({k: spec[k] for k in ("name", "outs", "steps")})
    if os.path.isdir(pkg_dir):
        rec["expect"] = {os.path.relpath(f, pkg_dir).replace(os.sep, "/"): pkg_md5(f)
                         for f in sorted(glob.glob(os.path.join(pkg_dir, "**", "*"), recursive=True)) if os.path.isfile(f)}
    out = out or os.path.join(RECIPES, slug(probe) + ".json")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    tmp = out + ".tmp"
    with open(tmp, "w", encoding="utf-8", newline="\n") as fh:
        json.dump(rec, fh, indent=1)
        fh.write("\n")
    os.replace(tmp, out)
    print("recipe %s: %d levels, products %s, work %s, external %s, expect %d files -> %s"
          % (probe, len(rec["levels"]), sorted(rec["products"]), [w["name"] for w in rec["work"]], sorted(rec["external"]),
             len(rec["expect"]), out))
    return out


# ------------------------------------------------------------------------------------------------------ build (player side)
class Progress:
    """'@@' lines (backend.py's protocol) or the legacy lines setup_chicago --auto prints (backend.cities relays those)."""

    def __init__(self, mode: str, n: int):
        self.mode, self.n, self.i, self.lock, self.last = mode, n, 0, threading.Lock(), -1

    def step(self, text: str, legacy: str | None = None):
        self.i += 1
        if self.mode == "@@":
            print("@@STEP %d/%d %s" % (self.i, self.n, text), flush=True)
            self.pct(0)
        elif legacy:
            print(legacy, flush=True)

    def pct(self, frac: float):
        v = int(100.0 * (self.i - 1 + min(1.0, max(0.0, frac))) / self.n)
        if self.mode == "@@" and v != self.last:
            self.last = v
            print("@@PCT %d" % v, flush=True)

    def info(self, text: str):
        with self.lock:
            print(("@@INFO " if self.mode == "@@" else "  ") + text, flush=True)


def resolve(name: str) -> str:
    """A recipe file path, or a probe name / slug -> recipes/<slug>.json."""
    if os.path.isfile(name):
        return os.path.abspath(name)
    p = os.path.join(RECIPES, slug(os.path.splitext(os.path.basename(name))[0]) + ".json")
    if os.path.isfile(p):
        return p
    raise SystemExit("no recipe %s (looked for %s)" % (name, p))


def load(path: str) -> dict:
    rec = json.load(open(path, encoding="utf-8"))
    if rec.get("format") != FORMAT:
        raise SystemExit("%s: recipe format %r, this setup reads %d" % (path, rec.get("format"), FORMAT))
    return rec


def _inputs_key() -> str:
    return "".join(inputs.INPUTS[n][3] for n in sorted(inputs.INPUTS))


def _file_key(paths) -> str:
    h = hashlib.md5()
    for f in sorted(set(paths)):
        if os.path.isfile(f):
            h.update(os.path.relpath(f, DP).replace(os.sep, "/").encode() + b"\0" + open(f, "rb").read())
    return h.hexdigest()


_conv_src = []


def level_key(env: dict) -> str:
    if not _conv_src:
        import setup_chicago
        _conv_src.append(_file_key(setup_chicago.converter_sources()))
    h = hashlib.md5((_conv_src[0] + _inputs_key()).encode())
    for k in sorted(env):
        if k.startswith("CHI_") and k != "CHI_INPUTS":
            h.update(("%s=%s\n" % (k, env[k])).encode())
    return h.hexdigest()[:12]


def _step_scripts(steps) -> list:
    """The scripts a product / work step runs plus the chicago / design modules next to them (over-inclusive on purpose:
    a changed helper re-runs the step)."""
    fs = set()
    for s in steps:
        d = os.path.join(DP, s["cwd"]) if s["cwd"] else DP
        sc = os.path.normpath(os.path.join(d, s["cmd"][0]))
        fs.add(sc)
        for folder in {os.path.dirname(sc), HERE}:
            fs.update(glob.glob(os.path.join(folder, "*.py")))
        fs.update(glob.glob(os.path.join(DP, "design", "lowpoly", "*.py")))
        fs.update(glob.glob(os.path.join(DP, "design", "la_day_*.*")))
    return sorted(fs)


def product_key(name: str, spec: dict) -> str:
    h = hashlib.md5((name + json.dumps(spec["steps"], sort_keys=True) + _file_key(_step_scripts(spec["steps"])) +
                     _inputs_key()).encode())
    return h.hexdigest()[:12]


def _env(extra: dict) -> dict:
    e = {k: v for k, v in os.environ.items() if not k.startswith("CHI_")}
    for k in ("CHI_SETUP_CACHE", "CHI_GAME_TOML"):                 # the registry / cache the setup was started with
        if os.environ.get(k):
            e[k] = os.environ[k]
    e["CHI_INPUTS"] = "disc"
    # C673 (#233): the converter's byte-identical fast paths (texrepack free spot, polish_areas ping-pong count, day / night
    # shared caches); CHI_C673=0 in the caller's env = the old code paths (comparisons)
    e["CHI_C673"] = "0" if os.environ.get("CHI_C673") == "0" else "1"
    e.update(extra)
    return e


def _run(cmd, cwd, env, log, what):
    with open(log, "a", encoding="utf-8", errors="replace") as f:
        f.write("\n$ %s  (cwd %s)\n" % (subprocess.list2cmdline(cmd), cwd))
        f.flush()
        r = subprocess.run(cmd, cwd=cwd, env=env, stdin=subprocess.DEVNULL, stdout=f, stderr=subprocess.STDOUT,
                           creationflags=NOWIN)
    if r.returncode:
        tail = open(log, encoding="utf-8", errors="replace").read().splitlines()[-6:]
        raise SystemExit("%s failed (exit %d), log %s:\n  %s" % (what, r.returncode, log, "\n  ".join(tail)))


def _steps(steps, out, tmp, log, what):
    for s in steps:
        sub = lambda v: v.replace("{out}", out).replace("{tmp}", tmp)
        cwd = os.path.join(DP, s["cwd"]) if s["cwd"] else DP
        _run([sys.executable] + [sub(a) for a in s["cmd"]], cwd, _env({k: sub(v) for k, v in s.get("env", {}).items()}),
             log, what)


def c557_key(spec: dict) -> str:
    return hashlib.md5((level_key(spec["env"]) + _file_key([os.path.join(HERE, "c557_walls.py")])).encode()).hexdigest()[:12]


def run_c557(spec: dict, force: bool, key: str) -> tuple:
    """C671 Q1: Rio's wall list from today's converter (see C557_RULE): OUT/levels/c557_<key>.json; (path, seconds, cached)."""
    d = os.path.join(OUT, "levels")
    out = os.path.join(d, "c557_%s.json" % key)
    if os.path.exists(out) and not force:
        return out, 0.0, True
    os.makedirs(d, exist_ok=True)
    os.makedirs(LOGS, exist_ok=True)
    log = os.path.join(LOGS, "%s-recipe-c557.log" % time.strftime("%m%d-%H%M%S"))
    t0 = time.time()
    # C673 r2: the converter's heights-only road map (CHI_C557_LIST) instead of a whole Rio conversion + c557_walls.py on it
    # (same 549 edges, 27.11.); its road / sea caches are the ones Rio day reads next
    _run([sys.executable, "convert.py", "-"], HERE, _env(dict(spec["env"], CHI_C557_LIST=out + ".tmp")), log, "listing the C557 walls")
    os.replace(out + ".tmp", out)
    return out, time.time() - t0, False


def convert_level(name: str, spec: dict, force: bool, key: str, extra_env: dict | None = None) -> tuple:
    """One converted level (+ sidecars) in OUT/levels/<stem>_<key>.lev (key = level_key, computed in the main thread:
    modulefinder is not thread-safe); (path, seconds, cached). The stem is the role (city, Extra draw, time of day), not the
    probe's file name: two recipes with the same conversion share the cached level."""
    city, xd, tod = LEVEL_RE.match(name).groups()
    d = os.path.join(OUT, "levels")
    out = os.path.join(d, "%s%s_%s_%s.lev" % (city, xd or "", tod, key))
    ok = out + ".ok"
    if os.path.exists(ok) and os.path.exists(out) and not force:
        return out, 0.0, True
    os.makedirs(d, exist_ok=True)
    os.makedirs(LOGS, exist_ok=True)
    for f in glob.glob(out + "*"):
        os.remove(f)
    log = os.path.join(LOGS, "%s-recipe-%s.log" % (time.strftime("%m%d-%H%M%S"), name[:-4]))
    t0 = time.time()
    env = _env(dict(spec["env"], **(extra_env or {})))
    for attempt in (1, 2):                    # a converter cache read while another job writes it fails once: retry
        try:
            _run([sys.executable, "convert.py", out], HERE, env, log, "converting %s" % name)
            break
        except SystemExit:
            if attempt == 2:
                raise
            for f in glob.glob(out + "*"):
                os.remove(f)
    open(ok, "w").write("%s\n" % _md5(out))
    return out, time.time() - t0, False


def build_product(name: str, spec: dict, force: bool) -> str:
    out = os.path.join(OUT, "products", "%s_%s" % (name, product_key(name, spec)))
    if os.path.exists(os.path.join(out, ".ok")) and not force:
        return out
    shutil.rmtree(out, ignore_errors=True)
    tmp = out + ".tmp"
    shutil.rmtree(tmp, ignore_errors=True)
    os.makedirs(tmp)
    if not spec.get("dir"):
        os.makedirs(out)
    os.makedirs(LOGS, exist_ok=True)
    log = os.path.join(LOGS, "%s-recipe-%s.log" % (time.strftime("%m%d-%H%M%S"), name))
    _steps(spec["steps"], out, tmp, log, name)
    shutil.rmtree(tmp, ignore_errors=True)
    open(os.path.join(out, ".ok"), "w").write("ok\n")
    for old in glob.glob(os.path.join(OUT, "products", "%s_*" % name)):     # lean cache: older builds of this product go
        if os.path.normcase(old) != os.path.normcase(out) and not old.endswith(".tmp"):
            shutil.rmtree(old, ignore_errors=True)
    return out


def _link_or_copy(src: str, dst: str):
    try:
        os.link(src, dst)
    except OSError:
        shutil.copyfile(src, dst)


def _schedule(levels: dict):
    """Run order with the converter caches in mind (they are written without locking): per city day first, then its night
    and Extra-draw day, the Extra-draw night after the night. -> list of (name, [names it waits for])."""
    out = []
    for b in levels:
        city, xd, tod = LEVEL_RE.match(b).groups()
        dep = []
        sib = lambda x, t: next((n for n in levels if LEVEL_RE.match(n).groups() == (city, x, t)), None)
        if (xd, tod) != (None, "day"):
            dep.append(sib(None, "day"))
        if xd and tod == "night":
            dep.append(sib(None, "night"))
        if city in MP_BASE and tod == "day":   # #365: an MP level after its story city's day (shared converter caches)
            dep.append(next((n for n in levels if LEVEL_RE.match(n).groups() == (MP_BASE[city], None, "day")), None))
        out.append((b, [d for d in dep if d and d != b]))
    order = {"chi": 0, "rio": 1, "hav": 2, "vegas": 3}         # the biggest cities first
    out.sort(key=lambda e: (len(e[1]), order.get(LEVEL_RE.match(e[0]).group(1), 9)))
    return out


# C673 (#233): the time a player is shown. COST = seconds per conversion measured on the reference PC (filled from the timed
# clean build, recipe.py cost); REF_BENCH = bench() there. Estimate = this PC's bench / REF_BENCH x the list-scheduled
# conversions (their real dependencies, `jobs` at a time) + products / package. Host-only.
REF_BENCH = 0.207   # 27.11. reference PC (20 threads), QUIET (13:05), with the recipe-61 cost table of that 2-job run


def bench() -> float:
    """~1 s of the converter's kind of work (Python loops + numpy) on the reference PC; median of 3."""
    import numpy as np
    ts = []
    for _ in range(3):
        t0 = time.perf_counter()
        d, s = {}, 0
        for i in range(400000):
            d[i & 4095] = d.get(i & 4095, 0) + (i ^ (i >> 3))
            s += i & 7
        a = np.random.default_rng(0).random((256, 256)) > 0.5
        for _ in range(300):
            a.cumsum(0, dtype=np.int32).cumsum(1)
        ts.append(time.perf_counter() - t0)
    return sorted(ts)[1]


def estimate(rec: dict, jobs: int, speed: float = 1.0) -> float:
    """Seconds for a clean build of `rec` at `jobs` parallel conversions; speed = this PC's bench / REF_BENCH."""
    cost = rec.get("cost") or {}
    if not cost:
        return 0.0
    sched = _schedule(rec["levels"])
    if rec.get("c557"):
        sched = [("@c557", [])] + [(n, d + (["@c557"] if n in rec["c557"]["for"] else [])) for n, d in sched]
    finish, free, t = {}, [0.0] * max(1, jobs), 0.0
    todo = list(sched)
    while todo:
        ready = [e for e in todo if all(d in finish for d in e[1])]
        e = min(ready, key=lambda e: max([finish[d] for d in e[1]] + [0.0]))
        todo.remove(e)
        k = min(range(len(free)), key=lambda i: free[i])
        start = max([free[k]] + [finish[d] for d in e[1]])
        finish[e[0]] = free[k] = start + cost.get(e[0], max(cost.values()))
    return (max(finish.values()) + cost.get("@rest", 120.0)) * speed


def default_jobs() -> int:
    """Parallel conversions: about 2.5 GB of free memory each, half the cores, at most 4."""
    env = os.environ.get("CHI_RECIPE_JOBS", "")   # #232 (resource policy 26.11.): a cap set by the caller (backend.py / dev runs)
    if env.isdigit() and int(env) > 0:
        return int(env)
    free = 8 << 30
    if os.name == "nt":
        import ctypes

        class MS(ctypes.Structure):
            _fields_ = [("l", ctypes.c_ulong), ("load", ctypes.c_ulong), ("total", ctypes.c_ulonglong),
                        ("avail", ctypes.c_ulonglong), ("tp", ctypes.c_ulonglong), ("ap", ctypes.c_ulonglong),
                        ("tv", ctypes.c_ulonglong), ("av", ctypes.c_ulonglong), ("x", ctypes.c_ulonglong)]
        m = MS()
        m.l = ctypes.sizeof(MS)
        if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m)):
            free = m.avail
    return max(1, min(4, (os.cpu_count() or 2) // 2, int(free // (2560 << 20))))


CITY_NAMES = {"chi": "Chicago", "hav": "Havana", "vegas": "Vegas", "rio": "Rio",
              "chimp": "Chicago MP map", "havmp": "Havana MP map", "vegmp": "Vegas MP map", "riomp": "Rio MP map"}   # #365


def pretty(name: str) -> str:
    city, xd, tod = LEVEL_RE.match(name).groups()
    return "%s by %s%s" % (CITY_NAMES[city], tod, " (Extra draw)" if xd else "")


def convert_all(levels: dict, jobs: int, force: bool, prog: Progress, legacy: bool = False, c557: dict | None = None) -> dict:
    sched = _schedule(levels)
    keys = {n: level_key(levels[n]["env"]) for n in levels}
    extra = {}
    if c557:                                     # C671 Q1: the wall list job first; the levels that read it wait for it
        ck = c557_key(c557)
        keys["@c557"] = ck
        for i, (n, dep) in enumerate(sched):
            if n in c557["for"]:
                sched[i] = (n, dep + ["@c557"])
                keys[n] = hashlib.md5((keys[n] + ck).encode()).hexdigest()[:12]
        sched.insert(0, ("@c557", []))
    done, failed, res = {}, [], {}
    cv = threading.Condition()
    total = len(levels)

    def worker():
        while True:
            with cv:
                while True:
                    if failed:
                        return
                    ready = [e for e in sched if all(d in done for d in e[1])]
                    if ready:
                        name, _ = ready[0]
                        sched.remove(ready[0])
                        break
                    if not sched:
                        return
                    cv.wait()
            try:
                if name == "@c557":
                    path, secs, cached = run_c557(c557, force, keys[name])
                    with cv:
                        done[name] = path
                        extra["CHI_C557_WALL"] = path
                        cv.notify_all()
                    prog.info("C557 wall list %s" % ("cached" if cached else "made in %.0f s" % secs))
                    continue
                path, secs, cached = convert_level(name, levels[name], force, keys[name],
                                                   {"CHI_C557_WALL": extra["CHI_C557_WALL"]} if c557 and name in c557["for"] else None)
                with cv:
                    res[name] = path
                    if legacy:                      # setup_chicago --auto's line, relayed by backend.py's cities()
                        print("[%d/%d] %s" % (len(res), total, pretty(name)), flush=True)
                prog.info("%s %s (%d of %d)" % (name, "cached" if cached else "converted in %.0f s" % secs, len(res), total))
            except BaseException as e:          # noqa: B036 - reported and re-raised in the main thread
                with cv:
                    failed.append((name, e))
                    cv.notify_all()
                return
            with cv:
                done[name] = path
                prog.pct(len(res) / total)
                cv.notify_all()

    ts = [threading.Thread(target=worker, daemon=True) for _ in range(max(1, jobs))]
    for t in ts:
        t.start()
    for t in ts:
        t.join()
    if failed:
        raise SystemExit("%s: %s" % (failed[0][0], failed[0][1]))
    return res


def ensure_exe_files():
    """disc/SLUS_008.42.orig (polish_carpack reads Driver 1's boot exe there) and the patched disc/SLUS_008.42 (the
    package's patch list): made from the player's Driver 1 disc when missing (backend build-game makes both too)."""
    d = os.path.join(APP, "disc")
    os.makedirs(d, exist_ok=True)
    orig = os.path.join(d, "SLUS_008.42.orig")
    if not os.path.exists(orig):
        shutil.copyfile(inputs.path("d1_SLUS_008.42"), orig)
    pat = os.path.join(d, "SLUS_008.42")
    if not os.path.exists(pat):
        os.makedirs(LOGS, exist_ok=True)
        xenv = {}                # #293: the released probe's exe switches (install/exe_env.txt, = backend build-game's)
        xfile = os.path.join(DP, "install", "exe_env.txt")
        if os.path.isfile(xfile):
            for line in open(xfile, encoding="utf-8-sig"):
                line = line.strip()
                if line and not line.startswith("#") and "=" in line:
                    k, v = line.split("=", 1)
                    xenv[k.strip()] = v.strip()
        _run([sys.executable, "exe_patches.py", inputs.path("d1_SLUS_008.42"), "--apply", pat], HERE, _env(xenv),
             os.path.join(LOGS, "%s-recipe-exe.log" % time.strftime("%m%d-%H%M%S")), "exe patches")


def package_env(rec: dict, stage: str, products: dict) -> tuple:
    """(main level, env) for build_package: '@' references -> files of this setup."""
    def res(v: str):
        if not v.startswith("@"):
            return v
        kind, _, rest = v[1:].partition("/")
        if kind == "level":
            return os.path.join(stage, rest)
        if kind == "external":
            return None
        return os.path.join(products[kind], rest) if rest else products[kind]
    pk = rec["package"]
    env = {}
    for k, v in pk["env"].items():
        r = res(v)
        if r is not None:
            env[k] = r
    if pk.get("slot"):
        env["CHI_SLOT"] = "1"
        if pk.get("night"):
            env["CHI_NIGHT"] = res(pk["night"])
        if pk.get("menu") == "pages":
            env["CHI_MENU_PAGES"] = "1"
    return res(pk["chicago"]), env


def compare(pkg: str, expect: dict) -> tuple:
    """(identical, differing, missing, extra) vs the probe's package. city.json files hold build-time source paths
    (not read by the game): compared without their 'xd' paths."""
    got = {os.path.relpath(f, pkg).replace(os.sep, "/"): f for f in glob.glob(os.path.join(pkg, "**", "*"), recursive=True)
           if os.path.isfile(f) and os.path.basename(f) != "recipe_stamp.txt"}
    same, diff = [], []
    for r, m in expect.items():
        if r in got:
            (same if pkg_md5(got[r]) == m else diff).append(r)
    return same, diff, sorted(set(expect) - set(got)), sorted(set(got) - set(expect))


STAMP = "recipe_stamp.txt"


def stamp_of(rec_path: str, rec: dict) -> str:
    """The recipe + everything the package is built from (code side and disc inputs)."""
    sc = set()
    for p in rec["products"].values():
        sc.update(_step_scripts(p["steps"]))
    for w in rec["work"]:
        sc.update(_step_scripts(w["steps"]))
    sc.update(glob.glob(os.path.join(HERE, "*.py")))
    sc.update(glob.glob(os.path.join(DP, "design", "previews", "*.py")) + glob.glob(os.path.join(DP, "design", "previews", "*.json")))
    h = hashlib.md5(open(rec_path, "rb").read() + _file_key(sc).encode() + _inputs_key().encode())
    for k in ("d1", "d1demo"):                                   # the optional Euro Demo 43 disc adds / removes items
        p = inputs.disc_path(k, required=False)
        h.update(("%s=%s|%d\n" % (k, p, os.path.getsize(p)) if p else "%s=-\n" % k).encode())
    for f in (os.path.join(APP, "disc", "SLUS_008.42"),):
        if os.path.exists(f):
            h.update(open(f, "rb").read())
    return "recipe:%s:%s" % (os.path.basename(rec_path), h.hexdigest())


def build(rec_path: str, pkg: str, personal: str | None = None, jobs: int = 0, force: bool = False, mode: str = "@@",
          stamp_extra: str = "") -> dict:
    """Build the recipe's package into `pkg` (= .../driver.chicago/0.1.0, replaced atomically). Returns a summary."""
    rec = load(rec_path)
    os.environ["CHI_INPUTS"] = "disc"
    t_all = time.time()
    times = {}
    prog = Progress(mode, 5)
    try:
        # 1 discs
        t0 = time.time()
        prog.step("Reading your Driver and Driver 2 discs")
        names = [n for n in inputs.INPUTS if n != "d2_CITY.RAW"]   # (as setup_chicago's early check)
        for i, n in enumerate(names):
            inputs.path(n)                                     # extract + md5-verify (registry message when a disc is missing)
            prog.pct((i + 1) / len(names))
        ensure_exe_files()
        for rel, fz in rec.get("frozen", {}).items():           # recorded small data the converter reads by name
            f = os.path.join(DP, rel)
            if not os.path.exists(f):
                os.makedirs(os.path.dirname(f), exist_ok=True)
                open(f + ".tmp", "w", encoding="utf-8", newline="").write(fz["text"])
                os.replace(f + ".tmp", f)
            prog.info("%s %s" % (rel, "= the recorded data" if _md5(f) == fz["md5"] else "present (differs from the recorded data)"))
        for w in rec.get("pre", []):
            if force or not all(os.path.exists(os.path.join(DP, o)) for o in w["outs"]):
                os.makedirs(LOGS, exist_ok=True)
                _steps(w["steps"], DP, DP, os.path.join(LOGS, "%s-recipe-%s.log" % (time.strftime("%m%d-%H%M%S"), w["name"])), w["name"])
            prog.info("%s ready" % w["name"])
        times["discs"] = time.time() - t0
        # 2 levels
        t0 = time.time()
        jobs = jobs or default_jobs()
        prog.step("Converting the Driver 2 cities (%d levels, %d at a time)" % (len(rec["levels"]), jobs))
        lev = convert_all(rec["levels"], jobs, force, prog, legacy=mode != "@@", c557=rec.get("c557"))
        times["levels"] = time.time() - t0
        # 3 products + work inputs
        t0 = time.time()
        prog.step("Preparing Los Angeles by day, the cars and Miami's decks", "Los Angeles by day")
        products = {}
        allp = list(rec["products"].items())
        for i, (name, spec) in enumerate(allp):
            if name == "carpacks" and mode != "@@":
                print("car packs", flush=True)
            products[name] = build_product(name, spec, force)
            prog.info("%s ready" % name)
            prog.pct((i + 1) / (len(allp) + len(rec["work"])))
        work = os.path.join(HERE, "work")
        os.makedirs(work, exist_ok=True)
        for j, w in enumerate(rec["work"]):
            if force or not all(os.path.exists(os.path.join(work, o)) for o in w["outs"]):
                os.makedirs(LOGS, exist_ok=True)
                _steps(w["steps"], work, work, os.path.join(LOGS, "%s-recipe-%s.log" % (time.strftime("%m%d-%H%M%S"), w["name"])),
                       w["name"])
                missing = [o for o in w["outs"] if not os.path.exists(os.path.join(work, o))]
                if missing:
                    raise SystemExit("%s: %s not made" % (w["name"], ", ".join(missing)))
            prog.info("%s ready" % w["name"])
            prog.pct((len(allp) + j + 1) / (len(allp) + len(rec["work"])))
        for name, x in rec["external"].items():
            prog.info("not on any disc, left out: %s -> %s" % (name, x["without"]))
        times["products"] = time.time() - t0
        # 4 package
        t0 = time.time()
        prog.step("Building the cities package", "installing the package")
        stage = os.path.join(OUT, "stage", slug(rec["probe"]))
        shutil.rmtree(stage, ignore_errors=True)
        os.makedirs(stage)
        for b, p in lev.items():
            for f in [p] + glob.glob(p + ".*"):
                if not f.endswith(".ok"):
                    _link_or_copy(f, os.path.join(stage, b + f[len(p):]))
        main, penv = package_env(rec, stage, products)
        tmp = pkg + ".new"
        shutil.rmtree(tmp, ignore_errors=True)
        env = _env(penv)
        env["CHI_PKG_DIR"] = tmp
        if personal:
            env["CHI_PERSONAL_MANIFEST"] = personal
        os.makedirs(LOGS, exist_ok=True)
        _run([sys.executable, "build_package.py", "--chicago", main], HERE, env,
             os.path.join(LOGS, "%s-recipe-package.log" % time.strftime("%m%d-%H%M%S")), "build_package")
        stamp = stamp_of(rec_path, rec) + stamp_extra
        open(os.path.join(tmp, STAMP), "w", encoding="utf-8").write(stamp + "\n")
        old = pkg + ".old"
        shutil.rmtree(old, ignore_errors=True)
        if os.path.exists(pkg):
            os.replace(pkg, old)
        os.makedirs(os.path.dirname(pkg), exist_ok=True)
        os.replace(tmp, pkg)
        shutil.rmtree(old, ignore_errors=True)
        shutil.rmtree(stage, ignore_errors=True)
        times["package"] = time.time() - t0
        # 5 self-check
        prog.step("Checking the package")
        same, diff, miss, extra = compare(pkg, rec.get("expect", {}))
        n = len(rec.get("expect", {}))
        prog.info("package vs the approved probe '%s': %d of %d files identical%s" % (
            rec["probe"], len(same), n, "" if len(same) == n and not extra else
            " (differ %d: %s; missing %d: %s; extra %d: %s)" % (len(diff), ", ".join(diff[:8]), len(miss), ", ".join(miss[:8]),
                                                              len(extra), ", ".join(extra[:8]))))
        times["total"] = time.time() - t_all
        prog.info("times: " + ", ".join("%s %.0f s" % kv for kv in times.items()))
        if mode == "@@":
            print("@@PCT 100\n@@DONE", flush=True)
        return {"same": len(same), "expect": n, "differ": diff, "missing": miss, "extra": extra, "times": times, "pkg": pkg}
    except SystemExit as e:
        if mode == "@@":
            print("@@FAIL The Driver 2 cities could not be built: %s" % str(e).splitlines()[0][:300], flush=True)
        raise


def installed_recipe(pkg: str):
    """The recipe a package was built from (its stamp names it), else None."""
    s = os.path.join(pkg, STAMP)
    if os.path.exists(s):
        m = re.match(r"recipe:([^:]+):", open(s, encoding="utf-8").read().strip())
        if m and os.path.isfile(os.path.join(RECIPES, m.group(1))):
            return os.path.join(RECIPES, m.group(1))
    return None


def main():
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    g = sub.add_parser("gen", help="write the recipe of a probes.json entry (dev PC)")
    g.add_argument("probe")
    g.add_argument("--out")
    g.add_argument("--logs")
    g.add_argument("--pkg", help="the probe's published package (default devtest/_probe_pkgs/probe_<slug>/driver.chicago/0.1.0)")
    b = sub.add_parser("build", help="= setup_chicago.py --recipe FILE --out ROOT")
    b.add_argument("recipe")
    b.add_argument("--out", required=True, help="ROOT: the package goes to ROOT/driver.chicago/0.1.0")
    b.add_argument("--personal")
    b.add_argument("--jobs", type=int, default=0)
    b.add_argument("--force", action="store_true")
    sub.add_parser("moon", help="design/out/SKYMOON_24.png from the Driver 2 disc (a recipe pre step)")
    es = sub.add_parser("estimate", help="C673: '@@INFO This takes about N minutes on your PC' for a clean build")
    es.add_argument("recipe")
    es.add_argument("--jobs", type=int, default=0)
    sub.add_parser("bench", help="C673: print this PC's bench() seconds (REF_BENCH on the reference PC)")
    co = sub.add_parser("cost", help="C673 (dev PC): fill RECIPE's 'cost' from a clean build's '@@' output (converted in N s)")
    co.add_argument("recipe")
    co.add_argument("log")
    a = ap.parse_args()
    if a.cmd == "cost":
        p = resolve(a.recipe)
        rec = load(p)
        txt = open(a.log, encoding="utf-8", errors="replace").read()
        cost = {m.group(1): float(m.group(2)) for m in re.finditer(r"@@INFO (\S+\.lev) converted in (\d+) s", txt)}
        m = re.search(r"C557 wall list made in (\d+) s", txt)
        if m:
            cost["@c557"] = float(m.group(1))
        m = re.search(r"times: discs (\d+) s, levels \d+ s, products (\d+) s, package (\d+) s", txt)
        cost["@rest"] = float(sum(map(int, m.groups()))) if m else 120.0
        missing = [n for n in rec["levels"] if n not in cost]
        if missing:
            raise SystemExit("cost: %s not converted in %s (cached?): use a clean build's log" % (missing, a.log))
        rec["cost"] = cost
        with open(p + ".tmp", "w", encoding="utf-8", newline="\n") as fh:
            json.dump(rec, fh, indent=1)
            fh.write("\n")
        os.replace(p + ".tmp", p)
        return print("cost: %d entries, sum %.0f s -> %s" % (len(cost), sum(cost.values()), p))
    if a.cmd == "bench":
        return print("%.3f" % bench())
    if a.cmd == "estimate":
        rec = load(resolve(a.recipe))
        j = a.jobs or default_jobs()
        sp = bench() / REF_BENCH if REF_BENCH else 1.0
        if not rec.get("cost"):
            return print("@@INFO This takes a while (about an hour or more, depending on your PC)", flush=True)
        m = max(1, int(round(estimate(rec, j, sp) / 60.0)))
        return print("@@INFO This takes about %d minutes on your PC (%d at a time, speed factor %.2f)" % (m, j, sp), flush=True)
    if a.cmd == "moon":
        os.environ["CHI_INPUTS"] = "disc"
        return moon()
    if a.cmd == "gen":
        gen(a.probe, a.out, a.logs, a.pkg)
    else:
        build(resolve(a.recipe), os.path.join(os.path.abspath(a.out), "driver.chicago", "0.1.0"), a.personal, a.jobs, a.force)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""C897 (#394): split driver_personal/driver_chicago.c into readable parts; pure move, no change of behaviour.

  python split_chicago.py check  --src FILE                 find the cut points only, write nothing
  python split_chicago.py split  --src FILE --out DIR       write master + parts to DIR (DIR must not hold FILE)
  python split_chicago.py apply  --src FILE --backup DIR    the same, in place next to FILE (one-file original kept in DIR)
  python split_chicago.py join   --src MASTER --out FILE    the one-file text again from master + parts
  python split_chicago.py update --src MASTER --one FILE --backup DIR
                          write a changed one-file text back into the parts: for a diff made against the old driver_chicago.c do
                          join, patch the joined file, update
  python split_chicago.py verify --src MASTER [--orig FILE] master / parts are well formed; with --orig: join == FILE, byte for byte

The parts (driver_chicago_NN_topic.c) are #included by driver_chicago.c in the original order, so the compiler still sees one
translation unit with the same tokens. They sit NEXT TO driver_chicago.c on purpose: the feature files are included as
"chicago/cNNN/..." and the quote form searches the including file's own folder; driver_personal is on no -I path.
Cut points are found by the text a line starts with (PARTS below), never by line number. Each must match exactly once, at the
top level of the file (outside every comment, string, brace and #if) and in the listed order. All work is done on bytes: line
endings, the UTF-8 dash in line 1 and the two NUL bytes in the C642 comment ('OR^@^@') stay as they are.
"""
import argparse, os, re, sys

MASTER = "driver_chicago.c"
TAG = b"C897"                                    # in the generated text of the master and of every part
END = b" ==== C897 end of the part header ==== */"     # last header line of a part; the original bytes start on the next line
TOC = b"/* ==== C897 parts of this file (pure move, one translation unit) ===="
PART_RE = re.compile(rb'^#include "(driver_chicago_\d\d_\w+\.c)"[^\n]*$', re.M)

# (file name part, text the first line starts with, what the part holds)
PARTS = [
    ("surface", "/* M3 (Havana slot): each Driver 2 city has its own asset set",
     ["asset sets per Driver 2 city, beta disc check (C702), model table + empty model, mod memory layout (C297)",
      "Driver 2's road surface lookup d2sf_* (C37), RoadInCell (C261), water (C236)",
      "Chicago's lifting bridges: leaves, their drawing and tiles (C235), Driver 2 events (C240), depth bias (C481)"]),
    ("bridge_physics", "/* ---- C253 (Infrastructure #65 08.11., user probe 44): bridge round 2 + deep water",
     ["bridge contact and deep water (C253, C421, C433, C515), Las Vegas Lakes / tunnels (C867, C889)",
      "cop pathing + car barriers (C237, C492), the bridge at full speed (C493)",
      "debris (C249, C606), Driver 2 gravity (C267), cop speed (C294, C755), slope force (C321)"]),
    ("ground_query", "/* C188 test aid: CHI_D2SF_TRACE=from:to (game frames) logs every MapHeight / FindSurfaceD2 query",
     ["the MapHeight / FindSurfaceD2 hook d2sf_entry: deck shadow (C311), grass (C332), long cars (C638, C666)",
      "Tanner's ground and deep-water test (C204, C770, C889)",
      "road surface choice per cell every vblank (C17), spool entries -> empty model"]),
    ("slot_carpacks", "/* --- Chicago's own city slot (chicago-slot feature, 2026-10-13) ---",
     ["the Driver 2 city slot: level table, city assets, day / night sets (C147), damage and shadow tables",
      "car packs CPK1 (C157, C177, C715, C790), Newtown's cop (C181), low-poly cars (C227)"]),
    ("menu_cities", "/* Chicago is the loaded city: index 3 and (with its own slot) Chicago chosen; with the",
     ["which city runs (chicago_active, d2_city, select_virtual), ground tile depth bias (C255)",
      "Take a Ride city pages, Undercover pages, Driving Games / Survival / Dirt Track (C181), MP maps page (#353)",
      "city pictures (C206, C843)"]),
    ("cheats_variants_weather", '#include "chicago/c569/c569_cheats.c"',
     ["cheat files (C569, C627, C684, C691, C861, C876, C642, C695) and the Cheats screen pages (C88, C252, C641, C662)",
      "level table entry of the chosen city, day / night variants, the mission parse of a variant",
      "weather per map (C174, C689), Pro Miami decks (C342, C343)"]),
    ("car_select", "/* ---- C157 car select screen (FRONTEND option B, Infrastructure #4 31.10.;",
     ["car select screen, groups by city, names (C157, C172, C177, C210, C213, C704)",
      "race and Survival menu patches, own score tables (C181), chicago_slot_vblank = the frontend's per-vblank step"]),
    ("map_camera_sky", "/* Traffic light glows (2026-10-13): LA's city code (CITY 3, shared with Chicago) draws them at",
     ["traffic light glows (C185), day words of CITY 3, minimap and map screen (C12, C483, C494, C510, C511, C565)",
      "chase camera (C163, C478, C509), turning (C165), car boxes (C150)",
      "sky, music per weather, rain / snow / night look (C10, C132, C174, C301, C689), neon colour cycles (C147)"]),
    ("specials", "/* C42 r3 (c) (Infrastructure 18.10.): Driver 2's regional special vehicles",
     ["Driver 2's special vehicles: slot swap, spawn table, damage (C42, C200, C316, C578)",
      "ALL BUSES (C628, C637)"]),
    ("sound", "/* C42 r3 (e) (Infrastructure 18.10., user R32 option A3): Driver 2's car engine sounds.",
     ["engine and horn banks in SPU memory (C42, C121, C137, C177, C583), thunder (C175), horns (C143, C191, C440)",
      "gears / burnout / revs (C664, C688, C692, C718, C787), crash samples (C581, C669, C731)"]),
    ("draw_cops_shadows", "/* C40 lever 3 (24.10.): Driver 2's car LOD distance in a Driver 2 city.",
     ["car LOD and draw distance words (C40, C94, C113), the 24 cop slots, NIGHTMARE chasers (C88)",
      "car shadows and wheel positions (C102, C138, C250, C313, C362, C363, C503, C839)"]),
    ("lights_reflections", "/* C107 (rewind / state loads, user decision B):",
     ["state load step (C107), light glows (C138, C148), head beams and pools (C281, C414, C500, C678, C891), tracks (C696)",
      "score card cleanup (C183), MINIS (C252), car reflections (C273, C455, C472, C553, C777)"]),
    ("loading", "static void c383_vblank(void);",
     ["the always-on vblank area_switch_guard_vblank, area switch and carried models (C30, C33), wheel sizes (C42)",
      "the mission parse hook and its script rewrites (C50, C181, C360)"]),
    ("traffic", '/* C129 phase 2 (user: Driver 2\'s traffic lanes, a "perfect replica";',
     ["Driver 2 traffic: lanes and controller (C129), ping-in / ping-out, placement and parking (C284, C285, C507)",
      "PING PONG (C180), test aids C193 / C197 / C278, taken cars (C204), traffic options (C300, C782, C860)"]),
    ("peds_frame_register", "/* C129 phase 3 spawns: entry of Driver 1's spawn picker FUN_80016B24",
     ["pedestrians on Driver 2's pavements (C274, C479, C786)",
      "C129's spawn picker and its game-frame step, stream chases (C436), level-change resets (C419)",
      "the feature files that need everything above (Driver 2 missions u2, demos C309, menus C857 / C869 / C873, lights C335 ...)",
      "PSX_MOD_CONSTRUCTOR(driver_chicago_register): every hook and vblank registration"]),
]


class SplitError(Exception):
    pass


def top_level_lines(b: bytes) -> dict:
    """{offset of a line start: True when that line starts at the top level}: outside comments, literals, braces and #if."""
    top, i, n, depth, cond = {0: True}, 0, len(b), 0, 0
    line_start = True
    stack = []                                   # brace depth at each #if: the #else branch starts from it again
    while i < n:
        if line_start:
            top[i] = depth == 0 and cond == 0
            line_start = False
            m = re.compile(rb"[ \t]*#[ \t]*(\w+)").match(b, i)
            if m:
                w = m.group(1)
                if w in (b"if", b"ifdef", b"ifndef"):
                    cond += 1; stack.append(depth)
                elif w in (b"else", b"elif") and stack:
                    depth = stack[-1]
                elif w == b"endif" and stack:
                    cond -= 1; stack.pop()
                if w == b"define":               # a macro body may hold unbalanced braces: skip it with its continuation lines
                    while True:
                        e = b.find(b"\n", i)
                        c = b.find(b"/*", i, e if e >= 0 else n)
                        if c >= 0:               # comment inside the define line: let the scanner below close it
                            i = c
                            break
                        if e < 0:
                            i = n
                            break
                        cont = b[i:e].rstrip(b"\r").endswith(b"\\")
                        i = e if not cont else e + 1
                        if not cont:
                            break
                    if i >= n:
                        break
        c = b[i:i + 1]
        if c == b"\n":
            line_start = True; i += 1
        elif c == b"/" and b[i + 1:i + 2] == b"*":
            e = b.find(b"*/", i + 2)
            if e < 0:
                raise SplitError("comment without an end at line %d" % (b.count(b"\n", 0, i) + 1))
            for m in re.finditer(rb"\n", b[i:e]):
                top[i + m.end()] = False
            i = e + 2
        elif c == b"/" and b[i + 1:i + 2] == b"/":
            e = b.find(b"\n", i); i = n if e < 0 else e
        elif c in (b'"', b"'"):
            m = re.compile(rb'"(?:\\.|[^"\\\n])*"' if c == b'"' else rb"'(?:\\.|[^'\\\n])*'", re.S).match(b, i)
            if not m:
                raise SplitError("open string / character at line %d" % (b.count(b"\n", 0, i) + 1))
            i = m.end()
        else:
            depth += (c == b"{") - (c == b"}"); i += 1
    if depth or cond:
        raise SplitError("braces / #if do not balance at the end of the file (%d / %d)" % (depth, cond))
    return top


def is_split(b: bytes) -> bool:
    return TOC in b


def cuts(b: bytes) -> list:
    """offsets of the first byte of every part"""
    if is_split(b):
        raise SplitError("this %s is already the short master file (C897)" % MASTER)
    if TAG + b" end of the part header" in b or PART_RE.search(b):
        raise SplitError("the source already holds C897 part text")
    top, out, bad = top_level_lines(b), [], []
    for name, anchor, _ in PARTS:
        a = anchor.encode("utf-8")
        hits = [m.start() for m in re.finditer(rb"^" + re.escape(a), b, re.M)]
        lines = [b.count(b"\n", 0, h) + 1 for h in hits]
        if len(hits) != 1:
            bad.append("part %-24s anchor %s: %r" % (name, "is missing" if not hits else "matches %d lines %s" % (len(hits), lines), anchor))
        elif not top.get(hits[0]):
            bad.append("part %-24s anchor at line %d is inside a comment, a function or an #if: %r" % (name, lines[0], anchor))
        else:
            out.append(hits[0])
    if bad:
        raise SplitError("cut points not usable, nothing written:\n  " + "\n  ".join(bad))
    for k in range(1, len(out)):
        if out[k] <= out[k - 1]:
            raise SplitError("part order changed: %s now starts before %s" % (PARTS[k][0], PARTS[k - 1][0]))
    return out


def fname(k: int) -> str:
    return "driver_chicago_%02d_%s.c" % (k + 1, PARTS[k][0])


def build(b: bytes) -> dict:
    """{file name: bytes}: the master and its parts"""
    at = cuts(b) + [len(b)]
    if not b.endswith(b"\n"):
        raise SplitError("the file does not end with a line end")
    nl = b"\r\n" if b.count(b"\r\n") * 2 > b.count(b"\n") else b"\n"
    t = lambda lines: b"".join(x.encode("ascii") + nl for x in lines)
    files, n = {}, len(PARTS)
    toc = [TOC.decode(),
           " * Everything below was cut out of this file word for word. The order matters (later parts use the statics of earlier",
           " * ones): keep it, and add new code to the part it belongs to. None of the parts compiles alone; CMake lists only",
           " * this file. A compiler message names the part and the line in it. Join / check: chicago/split_chicago.py.",
           " *"]
    for k, (_, _, holds) in enumerate(PARTS):
        toc += [" * %s" % fname(k)] + [" *     %s" % h for h in holds]
    toc += [" */"]
    files[MASTER] = b[:at[0]] + t(toc) + t(['#include "%s"' % fname(k) for k in range(n)])
    for k, (name, _, holds) in enumerate(PARTS):
        body = b[at[k]:at[k + 1]]
        head = ["/* %s: part %d of %d of driver_chicago.c (C897)." % (fname(k), k + 1, n),
                " * #included by driver_chicago.c in this order, not compiled alone; it uses the statics of the parts before it.",
                " * Holds:"] + [" *   - %s" % h for h in holds] + [END.decode()]
        files[fname(k)] = t(head) + body
    if join(files) != b:
        raise SplitError("internal check failed: the joined parts differ from the source; nothing written")
    return files


def join(files: dict) -> bytes:
    """the one-file text from {name: bytes}"""
    m = files[MASTER]
    if m.count(TOC) != 1:
        raise SplitError("%s holds no C897 table of contents" % MASTER)
    head, rest = m.split(TOC)
    names = [x.decode() for x in PART_RE.findall(rest)]
    after = PART_RE.sub(b"", rest.split(b"*/", 1)[1]).strip()
    if after:
        raise SplitError("%s holds more than #include lines after the table of contents: %r" % (MASTER, after[:80]))
    if len(set(names)) != len(names) or not names:
        raise SplitError("part list of %s is empty or has doubles" % MASTER)
    out = [head]
    for x in names:
        if x not in files:
            raise SplitError("part %s is missing" % x)
        if files[x].count(END) != 1:
            raise SplitError("part %s: the C897 header end line is missing or not unique" % x)
        body = files[x].split(END, 1)[1]
        out.append(body[2:] if body[:2] == b"\r\n" else body[1:])
    return b"".join(out)


def read(p):
    with open(p, "rb") as f:
        return f.read()


def read_split(master: str) -> dict:
    d = os.path.dirname(os.path.abspath(master))
    files = {MASTER: read(master)}
    for x in PART_RE.findall(files[MASTER]):
        p = os.path.join(d, x.decode())
        if os.path.isfile(p):
            files[x.decode()] = read(p)
    return files


def write_all(files: dict, out: str):
    """parts first, the master last (a stopped run leaves the old master working); each through a temporary file"""
    for x in [k for k in files if k != MASTER] + [MASTER]:
        p = os.path.join(out, x)
        with open(p + ".tmp", "wb") as f:
            f.write(files[x])
        os.replace(p + ".tmp", p)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("mode", choices=["check", "split", "apply", "join", "update", "verify"])
    ap.add_argument("--src", required=True)
    ap.add_argument("--out"); ap.add_argument("--backup"); ap.add_argument("--orig"); ap.add_argument("--one")
    a = ap.parse_args()
    b = read(a.src)
    if a.mode == "update":
        old, out = read_split(a.src), os.path.dirname(os.path.abspath(a.src))
        if not a.one or not a.backup or os.path.abspath(a.backup) == out or os.path.exists(os.path.join(a.backup, MASTER)):
            raise SplitError("update needs --one FILE and --backup with another folder that holds no %s yet" % MASTER)
        if build(join(old)) != old:
            raise SplitError("the table of contents, a part header or a cut was edited by hand: update would undo that; "
                             "change PARTS in this script first")
        new = build(read(a.one))
        write_dir = os.path.abspath(a.backup)
        os.makedirs(write_dir, exist_ok=True)
        write_all(old, write_dir)
        write_all({k: v for k, v in new.items() if v != old.get(k)} | {MASTER: new[MASTER]}, out)
        if join(read_split(a.src)) != read(a.one):
            raise SplitError("written files do not join to %s" % a.one)
        print("update ok, changed: %s" % (", ".join(k for k in new if new[k] != old.get(k)) or "nothing"))
        return 0
    if a.mode in ("join", "verify"):
        files = read_split(a.src)
        j = join(files)
        if a.mode == "join":
            if not a.out or os.path.exists(a.out):
                raise SplitError("join needs --out with a file name that does not exist yet")
            with open(a.out, "wb") as f:
                f.write(j)
        elif a.orig and j != read(a.orig):
            o = read(a.orig)
            k = next((i for i, (x, y) in enumerate(zip(j, o)) if x != y), min(len(j), len(o)))
            raise SplitError("join differs from %s at byte %d (line %d)" % (a.orig, k, o.count(b"\n", 0, k) + 1))
        print("%s ok: %d parts, %d lines, %d bytes%s" % (a.mode, len(files) - 1, j.count(b"\n"), len(j),
                                                       ", equal to %s" % a.orig if a.orig else ""))
        return 0
    files = build(b)
    if a.mode == "split":
        if not a.out or os.path.abspath(a.out) == os.path.dirname(os.path.abspath(a.src)):
            raise SplitError("split needs --out with another folder (in place: apply)")
        os.makedirs(a.out, exist_ok=True)
        out = a.out
    elif a.mode == "apply":
        out = os.path.dirname(os.path.abspath(a.src))
        if os.path.basename(a.src) != MASTER:
            raise SplitError("apply works on %s only" % MASTER)
        if not a.backup or os.path.abspath(a.backup) == out or os.path.exists(os.path.join(a.backup, MASTER)):
            raise SplitError("apply needs --backup with another folder that holds no %s yet" % MASTER)
        old = [x for x in os.listdir(out) if re.fullmatch(r"driver_chicago_\d\d_\w+\.c", x)]
        if old:
            raise SplitError("parts already exist next to the source: %s" % old[:3])
        os.makedirs(a.backup, exist_ok=True)
        with open(os.path.join(a.backup, MASTER), "wb") as f:
            f.write(b)
    if a.mode != "check":
        if read(a.src) != b:
            raise SplitError("the source changed while this ran; nothing written")
        write_all(files, out)
        if join(read_split(os.path.join(out, MASTER))) != b:
            raise SplitError("written files do not join to the source")
    at = cuts(b)
    print("%s ok: %d lines, %d bytes -> master %d lines + %d parts" % (a.mode, b.count(b"\n"), len(b), files[MASTER].count(b"\n"), len(PARTS)))
    for k, o in enumerate(at):
        e = at[k + 1] if k + 1 < len(at) else len(b)
        ctl = len(re.findall(rb"[\x00-\x08\x0b\x0c\x0e-\x1f\x7f-\xff]", b[o:e]))
        print("  %-46s from line %6d  %5d lines%s" % (fname(k), b.count(b"\n", 0, o) + 1, b.count(b"\n", o, e),
                                                     "  (%d non-ASCII / control bytes, unchanged)" % ctl if ctl else ""))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except SplitError as e:
        print("STOP: %s" % e)
        sys.exit(2)

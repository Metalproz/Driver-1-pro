"""gen_defaults.py - C670 (Infrastructure #232): the shipped default switches of an installed Driver 1 Pro.

A probe's runtime switches (probes.json "run_env", the `set` lines of its bats) become the installed game's defaults:
install/defaults.env (KEY=VALUE lines). backend.py copies it next to the built exe as driver1pro_defaults.env; the
runtime (main.cpp, C670 block) sets every key that is not already in the environment at start. No file = no change.

    python gen_defaults.py [--probe "d2 cities NN"] [--check]

--check: exit 1 when install/defaults.env differs from the probe's run_env (stale after a ship).
"""
from __future__ import annotations

import argparse
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROBES = os.path.join(HERE, "..", "probes.json")
OUT = os.path.join(HERE, "defaults.env")
DEFAULT_PROBE = "d2 cities 85"   # #391 24.12.: release 0.6.0 (probe 85); before: 81 (draft, never released), #369 "d2 cities 78" = 0.5.0, #365 "d2 cities 77b" = 0.4.0,
#                                  #337 "d2 cities 75" (prepared, never released), 0.3.0 / 0.3.1 = "d2 cities 70" (#293),
#                                  0.2.0 = "d2 cities 67" (#279)
# in the probe's run_env, but not for players: CHI_C902 only writes a log (the guards themselves are the exe patch CHI_C902_EXE)
DROP = ("CHI_C902",)
# test / review aids that never ship (they also stay out of probes' run_env; listed as a guard)
NEVER = ("CHI_C653_FRESH", "CHI_C653_TEST_PRELAUNCH", "CHI_C653_DIAG", "CHI_C653_SAFE", "CHI_C642_FORCE", "CHI_C642_LOG",
         "CHI_C650_PICK", "CHI_C650_LOG", "CHI_START", "CHI_TEST_BUILD", "PSX_NO_LAUNCHER",
         # #337 (C815, review #334 R1.3): more aids that must never become a player default
         "CHI_U2_TEST", "CHI_TEST_POSE", "CHI_C363_SHOW", "PSX_RECORDERS_OFF", "PSX_RECORD_FRAME", "PSX_PC_PROBE")
# #337: name patterns of test / diagnostic aids (logs, traces, dumps, A/B files, forced test paths). A defaults file holding
# one of them is refused here and by make_release.py (never_ship_hits); probe 70 / 75 run_env: 0 hits; of the 2106 CHI_ / PSX_
# names in the code (devtest/infra334/envrefs.json) it flags 177, all aids (*LOG, *DUMP, *_TEST*, *_FORCE, *_DIAG ...).
# ^CHI_MP_ = the online mode's development switches (C900), not part of any release yet
NEVER_RE = re.compile(r"^CHI_MP_|(LOG|TRACE|DUMP|ABFILE)$|_(DIAG|TEST|SHOW|FORCE)$|^CHI_TEST|^D1P_TEST|^PSX_TEST|_TEST_")


# named like an aid but a product switch: PSX_C895_CALLTRACE=1 (#392) skips the call-trace bookkeeping nobody reads (speed)
SHIPS = ("PSX_C895_CALLTRACE",)


def never_ship_hits(keys) -> list:
    """the keys of `keys` that are test / review aids (NEVER list or NEVER_RE), sorted"""
    return sorted(k for k in keys if k in NEVER or (NEVER_RE.search(k) and k not in SHIPS))
# installer-owned: an installed copy always uses the C653 launcher (its first-run guide does the discs + Prepare); probe 60's
# bats carried CHI_C653=0 only because of the remote-desktop black-window report (#219)
INSTALLER_OWNED = ("CHI_C653", "CHI_C661")
# proven fixes the installed copy carries on top of the probe's run_env (Strategy decisions; drop an entry once the
# approved probe has it)
# (#337: CHI_C634 dropped - #230's replay fix is in the probes' run_env since probe 70. CHI_C674 / CHI_C702 stay: review #334
# called them dead, but the launcher reads both - launcher_c653.inl c674_on() round-3 pages, c702_on() bonus-disc rows)
EXTRA = {# 02.12. (#293): the easier first setup ships ON in the release (user: fixes + new setup go out)
         "CHI_C762": "1", "CHI_C762_FIX": "1",
         # 07.12. Strategy (#336 fault fixes, devtest/infra336/report.md): C810 = UTF-8 code page manifest on the game + shell
         # builds (backend c810_cmake), C821 = 'move the folder' message for a non-ASCII install path (message only),
         # C822 = read-only folder message (stub d1p_start.c). C823 (Quiver defaults file) is always on in make_release (#337).
         "CHI_C810": "1", "CHI_C821": "1", "CHI_C822": "1",
         # 11.12. (#365, release 0.4.0): C832 = 'Bug report recording' starts OFF for NEW players (backend c832_new_player_mods;
         # Strategy 08.12., probe77_plan); C837 = Driver 2 demo traffic tracks are REDRIVER2 recordings (recipe external
         # c309_tracks, no install-time step makes them; without assets/c309 the attract mode plays Driver 1's own demos) ->
         # OFF in the release even though probe 77's run_env has it ON (inert without the tracks; explicit for clarity)
         "CHI_C832": "1", "CHI_C837": "0",
         # C763 (#405; user 02.12. / 03.12.): new players start with settings chosen by PC strength
         "CHI_C763": "1", "CHI_C763_PAD": "1",
         # 0.6.1 (#412): 0.6.0 plus three safety fixes: Extra draw writing into wrong memory on the Driver 2 multiplayer maps (C999), a broken picture list costs one picture (C976), graphics faults (C1010)
         "CHI_C999": "1", "PSX_C999": "1", "PSX_C976": "1", "PSX_C1010": "1"}


def render(probe: str, entry: str = "") -> str:
    d = json.load(open(entry or PROBES, encoding="utf-8-sig"))      # entry: a staged {name: entry} file before the probe is published
    if probe not in d:
        raise SystemExit("no probe %r in probes.json" % probe)
    run = {k: v for k, v in (d[probe].get("run_env") or {}).items() if k not in INSTALLER_OWNED + DROP}
    run.update(EXTRA)
    bad = never_ship_hits(run) + [k for k in run if not (k.startswith("CHI_") or k.startswith("PSX_"))]
    if bad:
        raise SystemExit("run_env of %r holds test aids / foreign keys: %s" % (probe, bad))
    for k, v in run.items():
        if "\n" in v or "\r" in v or "=" in k:
            raise SystemExit("unusable run_env entry %r=%r" % (k, v))
    lines = ["# Driver 1 Pro default switches = probes.json %r run_env + %s (%d keys; exe %s)." % (
                 probe, ", ".join("%s=%s" % kv for kv in sorted(EXTRA.items())), len(run),
                 d[probe].get("exe_md5", "?")[:8]),
             "# Generated by driver_personal/install/gen_defaults.py; a variable already set in the environment wins."]
    lines += ["%s=%s" % (k, run[k]) for k in sorted(run)]
    return "\n".join(lines) + "\n"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--probe", default=DEFAULT_PROBE)
    ap.add_argument("--entry", default="", help="staged probe entry file ({name: entry}) instead of probes.json")
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    text = render(a.probe, a.entry)
    have = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
    if a.check:
        print("defaults.env", "current" if have == text else "STALE")
        return 0 if have == text else 1
    open(OUT, "w", encoding="utf-8", newline="\n").write(text)
    print("wrote", OUT, text.count("\n") - 2, "switches")
    return 0


if __name__ == "__main__":
    sys.exit(main())

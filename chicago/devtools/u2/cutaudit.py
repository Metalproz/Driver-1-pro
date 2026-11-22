r"""C268 #87: what Driver 2's skipped in-game cutscenes leave behind, per mission (offline; disc-derived, never commit output).

For every mission: the script's PlayCutscene(n) calls (pushed constant), TriggerEvent / MultiCarEvent calls, and for each
cutscene sub n of REPLAYS\CUT<mission>.R (work/u2_cut<m>.R): REPLAY_SAVE_HEADER NumReplayStreams / CutsceneEvent and every
stream's STREAM_SOURCE (type 1 car / 2 ped, model, controlType, flags, position) + length, and the car streams' END
position (out/u2_simtest.exe = the plugin's sim). cutscene.c rules (REDRIVER2):
  TriggerInGameCutsceneSystem: CutsceneEvent != 0 -> TriggerEvent(CutsceneEvent); a stream with flags & 4 = the player after
  the cutscene (gCSDestroyPlayer: the old player is destroyed); flags & 1 (car) -> CreateStationaryCivCar, else InitPlayer.
  ReleaseInGameCutscene: PingOutAllCivCarsAndCopCars; flags & 4 -> MainPlayer (at the stream's end); else DestroyPlayer(i, 1):
  flags & 2 -> SetNullPlayerDontKill (the car STAYS, cutscene-controlled), else the car is pinged out.
Usage: python cutaudit.py [N ...] [--json OUT]"""
import json, os, re, struct, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
_argv, sys.argv = sys.argv, sys.argv[:1]
import disasm                                        # (it disassembles its argv at import)
sys.argv = _argv
U2 = os.path.normpath(os.path.join(HERE, "..", "..", "u2"))
WORK = os.path.normpath(os.path.join(U2, "..", "work"))
EXE = os.path.join(U2, "out", "u2_simtest.exe")
DISC = os.path.normpath(os.path.join(U2, "..", "..", "..", "disc", "SLUS_008.42.orig"))
LADDER = [1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33,
          34, 35, 37, 38, 39, 40]
CITY = {0: "chicago", 1: "havana", 2: "vegas", 3: "rio"}


def script_calls(m):
    d = disasm.load(m)
    h = struct.unpack_from("<33i", d, 0)
    size, nstr = h[1], h[10]
    sc = struct.unpack_from("<%dI" % nstr, d, size + 16 * 64)
    calls = []
    for pc, v in enumerate(sc):
        if v in (0x1000051, 0x1000070, 0x1000022) and pc > 0 and (sc[pc - 1] & 0xFF000000) in (0, 0xFF000000):
            kind = {0x1000051: "cut", 0x1000070: "event", 0x1000022: "multicar"}[v]
            if kind == "cut" and 0x1001001 in sc[pc + 1:pc + 5]:
                kind = "endcut"                      # followed by SetMissionComplete: the mission is over
            elif kind == "event" and 0x1000051 in sc[pc + 1:pc + 4] and 0x1001001 in sc[pc + 1:pc + 7]:
                kind = "endevent"
            calls.append((kind, struct.unpack("<i", struct.pack("<I", sc[pc - 1]))[0], pc))
    targets = []
    for i in range(16):
        t = struct.unpack_from("<16i", d, size + 64 * i)
        if t[0] == 3:
            targets.append(("event target", i, t[3], t[14]))
    return h, calls, targets


def streams(m, sub, city):
    p = os.path.join(WORK, "u2_cut%d.R" % m)
    if not os.path.exists(p):
        return None
    b = open(p, "rb").read()
    off, size = struct.unpack_from("<H", b, 4 + 4 * sub)[0] * 4, struct.unpack_from("<H", b, 6 + 4 * sub)[0]
    if off == 0xFFFF * 4 or not size:
        return None
    h = b[off:off + size]
    out = dict(n=h[7], players=h[8], event=h[10], streams=[])
    q, maxlen, raw = 284, 0, []
    for k in range(h[7]):
        typ, model, pal, ct = h[q], h[q + 1], h[q + 2], struct.unpack_from("<b", h, q + 3)[0]
        fl, rot = struct.unpack_from("<HH", h, q + 4)
        x, y, z = struct.unpack_from("<3i", h, q + 8)
        sz, ln = struct.unpack_from("<ii", h, q + 48)
        raw.append(dict(k=k, type=typ, model=model, pal=pal, ct=ct, flags=fl, rot=rot, pos=(x, z), len=ln))
        maxlen = max(maxlen, ln)
        q += 56 + ((sz + 3) & ~3)
    out["length"] = maxlen                          # CutsceneLength: the release frame for every stream
    for st in raw:
        if st["type"] == 1:                         # the car at the cutscene's end (step CutsceneLength)
            o = subprocess.run([EXE, DISC, WORK, city, str(m), str(sub), str(st["k"]), "-trace", "1"] + (["-evc0", "0"] if city == "chicago" else []),
                               capture_output=True, text=True).stdout
            mm = re.search(r"^f\s*%d \(\s*(-?\d+),\s*-?\d+,\s*(-?\d+)\) dir\s*(\d+)" % (maxlen - 1), o, re.M)
            st["end"] = (int(mm.group(1)), int(mm.group(2))) if mm else None
        out["streams"].append(st)
    return out


def audit(m):
    h, calls, evt = script_calls(m)
    city = CITY.get(h[2], "chicago")
    res = dict(mission=m, city=city, start=(h[5], h[6]), on_foot=bool(h[8] & 2), calls=calls, event_targets=evt, cuts={})
    for kind, n, pc in calls:
        if kind == "cut" and n not in res["cuts"]:
            res["cuts"][n] = streams(m, n, city)
    return res


def lost(r):
    """what the skipped cutscenes leave in Driver 2 that our start lacks"""
    out = []
    for n, c in sorted(r["cuts"].items()):
        if not c:
            continue
        first = min(pc for kind, a, pc in r["calls"] if kind == "cut" and a == n)
        tag = "cut %d @pc%d" % (n, first)
        if c["event"]:
            out.append("%s: TriggerEvent(%d)" % (tag, c["event"]))
        for s in c["streams"]:
            end = s.get("end") or s["pos"]
            if s["flags"] & 4:
                d = ((end[0] - r["start"][0]) ** 2 + (end[1] - r["start"][1]) ** 2) ** 0.5
                out.append("%s: player = stream %d (%s) ends at %s, %.0f from the header start" % (tag, s["k"], "on foot" if s["type"] == 2 else "car model %d" % s["model"], end, d))
            elif s["flags"] & 2:
                out.append("%s: stream %d %s model %d STAYS at %s" % (tag, s["k"], "car" if s["type"] == 1 else "ped", s["model"], end))
    return out


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if not a.startswith("--") and a.lstrip("-").isdigit()]
    ms = [int(a) for a in args] or LADDER
    js = sys.argv[sys.argv.index("--json") + 1] if "--json" in sys.argv else None
    allr = []
    for m in ms:
        r = audit(m)
        allr.append(r)
        print("M%d %s start %s%s | calls %s | event targets %s" % (m, r["city"], r["start"], " (foot)" if r["on_foot"] else "",
              ["%s(%d)" % (k, a) for k, a, _ in r["calls"]], [(i, e) for _t, i, e, _l in r["event_targets"]]))
        for n, c in sorted(r["cuts"].items()):
            if not c:
                print("   cut %d: not in the CUT file" % n); continue
            print("   cut %d: %d streams, CutsceneEvent %d" % (n, c["n"], c["event"]))
            for s in c["streams"]:
                print("      s%d type %d model %d ct %d flags %#x pos %s len %d end %s" % (s["k"], s["type"], s["model"], s["ct"], s["flags"], s["pos"], s["len"], s.get("end")))
        for l in lost(r):
            print("   LOST:", l)
    if js:
        json.dump(allr, open(js, "w"), indent=1, default=list)

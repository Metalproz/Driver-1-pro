"""Planner U2 (C268): summarise Driver 2's story missions straight from the user's D2 disc images.
Reads MISSIONS.BLK + REPLAYS/CUT*.R via chicago/psxiso.py (read-only; optional --json OUT).
Formats: REDRIVER2 dr2types.h (MS_MISSION, MS_TARGET, REPLAY_SAVE_HEADER), mission.c LoadMission / MRCommand,
cutscene.c LoadCutsceneToBuffer / LoadCutsceneToReplayBuffer, glaunch.c MissionLadder.
Usage: python d2_missions.py [--json OUT.json]
"""
import struct, sys, os, json, hashlib, collections

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
import psxiso  # noqa: E402

DISC1 = "D:/recomps/games/Driver 2 (USA) (Disc 1) (v1.1).cue"
DISC2 = "D:/recomps/games/Driver 2 (USA) (Disc 2) (v1.1).cue"
CITY = ["Chicago", "Havana", "Las Vegas", "Rio"]
TIME = {0: "dawn", 1: "day", 2: "dusk", 3: "night"}
WEATHER = {0: "clear", 1: "rain", 2: "wet"}
CMDS = {0x1000051: "PlayCutscene", 0x1000021: "CompleteAllActiveTargets", 0x1000010: "SetVariable",
        0x1000011: "Jump", 0x1000001: "BranchIf", 0x1000022: "MultiCarEvent", 0x1000030: "SetPlayerFelony",
        0x1000050: "ShowPlayerMessage", 0x1000070: "TriggerEvent", 0x1000080: "SetDoorsLocked",
        0x1000054: "SetStealMessage", 0x1000055: "ShowOutOfTimeMessage", 0x1001000: "StopThread",
        0x1001002: "StartThreadForPlayer", 0x1001003: "StartThread2", 0x1000100: "SetCameraEvent",
        0x1000071: "AwardPlayerCheat", 0x1000090: "SetRaining", 0x1000040: "TimerCounterOn",
        0x1000042: "BombTimer", 0x1000041: "TimerCounterOff", 0x1001001: "SetMissionComplete"}
# glaunch.c MissionLadder (DML_MISSION entries, in order)
LADDER = [1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30,
          31, 32, 33, 34, 35, 37, 38, 39, 40]
HDR_FMT = "<5i2iii2hi4i3iiii3i5iii2i"


def car_kind(tf):
    return {0x10: "proximity", 0x20: "chase", 0x30: "steal", 0x40: "escape", 0x50: "cnr", 0: "plain"}.get(
        tf & 0xF0, hex(tf & 0xF0))


def parse_mission(blk, n):
    hdr = struct.unpack_from("<I", blk, n * 4)[0]
    if hdr == 0:
        return None
    off, ln = hdr & 0x7FFFF, hdr >> 19
    m = blk[off:off + ln]
    f = struct.unpack_from(HDR_FMT, m, 0)
    (ident, size, city, time, weather, sx, sz, rot, typ, timer, tflags, strings,
     cspeed, cpower, cmin, cmax, mwreck, mtime, mcomp, region, route, mdrown,
     pmodel, pcol, maxdmg, r0, r1, r2, r3, r4, ncut, title, mpol, mdoor) = f
    targets = []
    for i in range(16):
        t = struct.unpack_from("<16i", m, size + i * 64)
        if t[0] == 0:
            continue
        d = {"i": i, "type": {1: "point", 2: "car", 3: "event", 4: "p2start", 5: "multicar"}.get(t[0], t[0])}
        if t[0] == 2:
            d.update(kind=car_kind(t[1]), model=t[7], cartype=t[9], flags=hex(t[10]), cutscene=t[11],
                     bombs=bool(t[10] & 4), cop=bool(t[10] & 8), ped_escapes=bool(t[10] & 0x100000),
                     detonator=bool(t[10] & 0x200000))
        elif t[0] == 1:
            d.update(boat=bool(t[1] & 0x100000), stopcops=bool(t[1] & 0x200000),
                     musthavecar=bool(t[1] & 0x800000))
        elif t[0] == 3:
            d.update(event=t[3])
        targets.append(d)
    script_off = size + 16 * 64
    str_off = script_off + strings * 4
    words = struct.unpack_from("<%dI" % strings, m, script_off) if strings > 0 else ()
    cmdc = collections.Counter()
    cuts, events, last = [], [], None
    for w in words:
        top = w & 0xFF000000
        if top == 0x01000000:
            cmdc[CMDS.get(w, hex(w))] += 1
            if w == 0x1000051 and last is not None:
                cuts.append(last)
            if w == 0x1000070 and last is not None:
                events.append(last)
            last = None
        elif top == 0:
            last = w
        elif top == 0x04000000:
            cmdc["ProcessTarget"] += 1
            last = None
        else:
            last = None
    sblob = m[str_off:str_off + route] if route else m[str_off:]
    msgs = [s.decode("latin1") for s in sblob.split(b"\0") if 2 < len(s) < 90 and all(32 <= c < 127 for c in s)]
    lead = struct.unpack_from("<i", m, str_off + route)[0] if route else None
    return dict(n=n, size=ln, city=CITY[city] if 0 <= city < 4 else city, time=TIME.get(time, time),
                weather=WEATHER.get(weather, weather), start=(sx, sz), rot=rot, type=typ,
                on_foot_start=bool(typ & 2), timer_s=timer, timer_flags=hex(tflags),
                cops=dict(min=cmin, max=cmax, speed=cspeed, power=cpower), region=region,
                lead_route_junctions=lead, player_model=pmodel, player_colour=pcol, max_damage=maxdmg,
                resident=[r0, r1, r2, r3, r4], n_cutscenes=ncut, script_words=strings, cmds=dict(cmdc),
                cutscene_calls=cuts, events=events, targets=targets, msgs=msgs)


def parse_cut(data):
    hdr = struct.unpack_from("<i30H", data, 0)
    out = []
    hsz = 12 + (36 + 6 * 32) + 4 + 8 + 4 + 4 + 24  # REPLAY_SAVE_HEADER = 284
    for i in range(15):
        o, s = hdr[1 + 2 * i], hdr[2 + 2 * i]
        if o == 0xFFFF or s == 0:
            continue
        b = data[o * 4:o * 4 + s]
        if len(b) < hsz:
            out.append(dict(sub=i, size=s, err="short"))
            continue
        magic, lvl, gt, r1, nstreams = struct.unpack_from("<I4B", b, 0)
        ev = b[10]
        p, streams = hsz, []
        for _ in range(nstreams):
            if p + 56 > len(b):
                break
            src = struct.unpack_from("<4BHH3i7i", b, p)  # STREAM_SOURCE 48 bytes
            size_, length = struct.unpack_from("<2i", b, p + 48)
            streams.append(dict(type=src[0], model=src[1], frames=length))
            p += 56 + ((max(size_, 0) + 3) & ~3)  # PADRECORD 3 bytes, (Size + sizeof(PADRECORD)) & -4
        out.append(dict(sub=i, size=s, magic_ok=magic == 0x14793209, level=lvl, streams=len(streams),
                        event=ev, frames=max([x["frames"] for x in streams] or [0]),
                        types=dict(collections.Counter(x["type"] for x in streams))))
    return out


def main():
    res = {}
    with psxiso.Disc(DISC1) as a, psxiso.Disc(DISC2) as b:
        blk1 = a.get("/DRIVER2/MISSIONS/MISSIONS.BLK")
        blk2 = b.get("/DRIVER2/MISSIONS/MISSIONS.BLK")
        res["blk_same_on_both_discs"] = hashlib.md5(blk1).hexdigest() == hashlib.md5(blk2).hexdigest()
        ms = {n: r for n in range(1, 41) for r in [parse_mission(blk1, n)] if r}
        cuts = {}
        for n in range(1, 41):
            path = "/DRIVER2/REPLAYS/CUT%d.R" % n if n < 21 else "/DRIVER2/REPLAYS/A/CUT%d.R" % n
            if a.exists(path):
                cuts[n] = parse_cut(a.get(path))
    for n in sorted(ms):
        m = ms[n]
        cu = cuts.get(n, [])
        cm = {k: v for k, v in m["cmds"].items() if k not in ("Jump", "BranchIf", "SetVariable", "ProcessTarget",
                                                              "StopThread", "StartThread2", "StartThreadForPlayer")}
        print("M%02d %-9s %-5s %-5s lad=%d foot=%d tmr=%d/%s cops=%d-%d lead=%s pcar=%d dmg=%d ncut=%d calls=%s ev=%s"
              % (n, m["city"], m["time"], m["weather"], n in LADDER, m["on_foot_start"], m["timer_s"],
                 m["timer_flags"], m["cops"]["min"], m["cops"]["max"], m["lead_route_junctions"],
                 m["player_model"], m["max_damage"], m["n_cutscenes"], m["cutscene_calls"], m["events"]))
        print("     tg=%s" % [t["type"][0] + ((":" + t["kind"] + ("B" if t["bombs"] else "") + ("C" if t["cop"] else "")
                                               + ("P" if t["ped_escapes"] else "")) if t["type"] == "car" else
                                              (":boat" if t.get("boat") else "") + (":ev%d" % t["event"] if t["type"] == "event" else ""))
                                for t in m["targets"]])
        print("     cut=%s" % [(c["sub"], c.get("streams"), c.get("frames"), c.get("types")) for c in cu])
        print("     cmds=%s" % cm)
        print("     msg=%s" % " | ".join(m["msgs"][:4])[:220])
    print("BLK identical on both discs:", res["blk_same_on_both_discs"], "| missions 1-40 with a header:", len(ms),
          "| CUT files:", len(cuts), "| cut entries:", sum(len(v) for v in cuts.values()),
          "| total frames:", sum(c.get("frames", 0) for v in cuts.values() for c in v))
    res["missions"] = ms
    res["cuts"] = cuts
    if "--json" in sys.argv:
        with open(sys.argv[sys.argv.index("--json") + 1], "w") as fh:
            json.dump(res, fh, indent=1, default=str)


if __name__ == "__main__":
    main()

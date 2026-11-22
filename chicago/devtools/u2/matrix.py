"""#77 (C268): the per-mission matrix of Driver 2's story missions (works / broken / missing feature).

Combines: the mission data (work/u2_missions.blk: header, targets, script commands), the offline objective chain
(chicago/u2/out/u2_host_test.exe BLK auto: the 'ideal player' through the mission core), the in-game load sweep
(devtools/u2/sweep.json, runner u2_sweep) and the runner tiers (devtools/u2/status.json). Writes status.json[n]["matrix"]
and prints a Markdown table (NOTES). Usage: python matrix.py [--md]"""
import json, os, re, struct, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
BLK = os.path.join(HERE, "..", "..", "work", "u2_missions.blk")
EXE = os.path.join(HERE, "..", "..", "u2", "out", "u2_host_test.exe")
STATUS = os.path.join(HERE, "status.json")
SWEEP = os.path.join(HERE, "sweep.json")
LADDER = [1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33,
          34, 35, 37, 38, 39, 40]
CITY = ["Chicago", "Havana", "Las Vegas", "Rio"]
TIME = {0: "dawn", 1: "day", 2: "dusk", 3: "night"}
CMD = {0x1000051: "cut", 0x1000070: "event", 0x1000022: "multicar", 0x1000030: "felony", 0x1000080: "doors",
       0x1000100: "camera", 0x1000042: "bombtimer", 0x1000081: "cmd81", 0x1000082: "cmd82"}
# feature -> (state, Driver 2 function)
FEAT = {
    "chase stream": ("MISSING", "cutscene.c TriggerChase + replays.c stream car on D2 physics (#78: sim core chicago/u2/u2_carsim.c ported, offline harness, not yet faithful; not in the plugin)"),
    "tail bar": ("PARTIAL", "mission.c proximity rules ported (#77), overlay.c DrawProximityBar not drawn; needs the chase car"),
    "lead AI": ("OK", "leadai.c FreeRoamer ported (#90: chicago/c129/d2lead.cpp on Driver 1's physics, CHI_U2_LEADAI; runner u2_lead)"),
    "mission event": ("MISSING", "event.c (trains / gates / ferry / chopper / ship / doors); TriggerEvent = note only"),
    "multicar": ("MISSING", "mission.c MultiCarEvent"),
    "vans drive": ("MISSING", "CreateCivCarWotDrivesABitThenStops (parked instead)"),
    "Tanner action": ("PARTIAL", "TannerActionHappening: standing 1 s counts"),
    "boat point": ("MISSING", "OffsetTarget (point on a moving boat)"),
    "stop cops zone": ("MISSING", "gStopCops zone"),
    "bombs": ("PARTIAL", "bomberman.c thrown bombs + explosion push / damage + BombThePlayerToHellAndBack (#90, CHI_U2_BOMBS), DetonatorTimer (#89); no bomb / explosion drawing"),
    "escaping driver": ("MISSING", "CreatePedAtLocation (driver runs off)"),
    "cop targets": ("PARTIAL", "CreateStationaryCivCar(isCop): a parked cop-model car, not a D2 cop (Driver 1's cops chase)"),
    "limo ping": ("PARTIAL", "PingInCivCar(666): created parked at the target"),
    "height point": ("PARTIAL", "point at height (platform): Tanner cannot climb to it in our world (posed only)"),
    "cutscene": ("MISSING", "in-engine cutscenes (U3), PlayCutscene = no-op"),
    "camera event": ("MISSING", "SetCameraEvent"),
    "felony": ("OK", "SetPlayerFelony -> Driver 1's felony word (#77)"),
    "doors locked": ("OK", "SetDoorsLocked -> C204 TannerStuckInCar (#77)"),
    "player car": ("OK", "mission's own car via its C157 pack (#77); palette not applied"),
}
# blocking = the objective cannot be met as Driver 2 means it (events / gates / trains missing = cosmetic or a changed
# route, the script still completes; height point = posed only)
BLOCKING = {"chase stream", "lead AI", "bombs", "boat point"}


def missions():
    blk = open(BLK, "rb").read()
    out = {}
    for n in LADDER:
        hdr = struct.unpack_from("<I", blk, 4 * n)[0]
        off, ln = hdr & 0x7FFFF, hdr >> 19
        d = blk[off:off + ln]
        h = struct.unpack_from("<33i", d, 0)
        size, nstr = h[1], h[10]
        tg = [struct.unpack_from("<16i", d, size + 64 * i) for i in range(16)]
        sc = struct.unpack_from("<%dI" % nstr, d, size + 1024)
        feats = set()
        cmds = [CMD[v] for v in sc if v in CMD]
        if "cut" in cmds: feats.add("cutscene")
        if "event" in cmds: feats.add("mission event")
        if "multicar" in cmds: feats.add("multicar")
        if "felony" in cmds: feats.add("felony")
        if "doors" in cmds: feats.add("doors locked")
        if "camera" in cmds: feats.add("camera event")
        if "bombtimer" in cmds: feats.add("bombs")
        for t in tg:
            if t[0] == 3: feats.add("mission event")
            if t[0] == 1:
                if t[1] & 0x100000: feats.add("boat point")
                if t[1] & 0x200000: feats.add("stop cops zone")
                if t[9] & 0xF: feats.add("Tanner action")
                if t[7]: feats.add("height point")
            if t[0] == 2:
                cf, ty = t[10], t[9]
                if ty == 3 and cf & 1: feats.add("chase stream")
                if ty == 3 and not cf & 1: feats.add("lead AI")
                if cf & 0xF0 == 0x10: feats.add("tail bar")
                if ty == 1 and t[12]: feats.add("vans drive")
                if cf & 4 or cf & 0x200000: feats.add("bombs")
                if cf & 0x100000: feats.add("escaping driver")
                if cf & 8: feats.add("cop targets")
                if ty == 2: feats.add("limo ping")
        tw = h[9] & 0xFFFF
        out[n] = dict(city=CITY[h[2]], time=TIME.get(h[3], h[3]), weather={0: "clear", 1: "rain", 2: "wet"}.get(h[4], h[4]),
                      foot=bool(h[8] & 2), timer=(tw ^ 0x8000) - 0x8000, cops=h[14], feats=sorted(feats))
    return out


def offline():
    r = subprocess.run([EXE, BLK, "auto"], capture_output=True, text=True)
    res = {}
    for l in r.stdout.splitlines():
        m = re.match(r"M(\d+) (\w+)", l)
        if m:
            res[int(m.group(1))] = m.group(2)
    return res


def main():
    ms, off = missions(), offline()
    sw = json.load(open(SWEEP)) if os.path.exists(SWEEP) else {}
    st = json.load(open(STATUS)) if os.path.exists(STATUS) else {}
    rows = []
    for n in LADDER:
        m = ms[n]
        s = sw.get(str(n), {})
        # (cops_ok = the cap equals the header's max: the script may set copMax at once - M21 / 23 / 32 / 37 - so not a check)
        bad = [k[:-3] for k, v in s.items() if k.endswith("_ok") and not v and k != "cops_ok"]
        load = "n/a" if not s else ("OK" if s.get("mission") and not s.get("error") and not bad else "FAIL " + ",".join(bad) + (" error" if s.get("error") else ""))
        miss = [f for f in m["feats"] if FEAT[f][0] == "MISSING"]
        block = [f for f in miss if f in BLOCKING] + (["chase stream"] if "tail bar" in m["feats"] and "chase stream" not in miss else [])
        state = st.get(str(n), {}).get("state", "untested")
        verdict = ("not finishable: needs " + ", ".join(sorted(set(block)))) if block else \
                  ("logic chain completes" if off.get(n) == "COMPLETE" else "chain: " + off.get(n, "?"))
        mx = dict(load=load, offline=off.get(n, "?"), missing=miss, partial=[f for f in m["feats"] if FEAT[f][0] == "PARTIAL"],
                  ok=[f for f in m["feats"] if FEAT[f][0] == "OK"], verdict=verdict)
        st.setdefault(str(n), {"state": "in progress", "tiers": {}})["matrix"] = mx
        rows.append((n, m, mx, state))
    if "--dry" not in sys.argv:                  # U2-A: locked merge of only the matrix entries (other agents write runs)
        import statusdb
        mxs = {k: v["matrix"] for k, v in st.items() if isinstance(v, dict) and "matrix" in v}
        statusdb.update(lambda d: [d.setdefault(k, {"state": "in progress", "tiers": {}}).__setitem__("matrix", v)
                                   for k, v in mxs.items()], STATUS)
    if "--md" in sys.argv:
        print("| M | city / time | start | timer | load (in game) | offline chain | missing | partial | state |")
        print("|---|---|---|---|---|---|---|---|---|")
        for n, m, mx, state in rows:
            print("| %d | %s %s%s | %s | %s | %s | %s | %s | %s | %s |" % (
                n, m["city"], m["time"], " " + m["weather"] if m["weather"] != "clear" else "", "foot" if m["foot"] else "car",
                m["timer"] or "-", mx["load"], mx["offline"], ", ".join(mx["missing"]) or "-", ", ".join(mx["partial"]) or "-", state))
    else:
        for n, m, mx, state in rows:
            print("M%-2d %-9s %-5s %-4s load %-14s chain %-8s %s | %s" % (n, m["city"], m["time"], "foot" if m["foot"] else "car",
                  mx["load"][:14], mx["offline"], mx["verdict"], state))


if __name__ == "__main__":
    main()

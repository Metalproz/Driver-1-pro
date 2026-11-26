"""#221 (C655-C657 25.11.; copy of i201_spot on devtest/infra221 / 4461, probe-60 env). Was #201 (P2 world geometry 22.11.; copy of i200_spot on devtest/infra201 / 4466). Was #200 (P1 sky / renderer / shadows 21.11.; copy of i186_spot on infra200a / 4465, probe-56 env; D1POSE=1: POSES in Driver 1 coordinates). Was #186 (C545-C547 20.11.; copy of i180_spot on infra186a / 4465, probe-55 env). Was #180 (C481 / C520-C525, 19.11.; copy of #177's i177_spot + GPU frames with the primitive-pointer write trace (GPU=1: frames/<tag>.json keeps c344_trace for c344_cover attribution: tile near / mid / far, objects, shadows, cars).
#177 (C480 / C481 / C484 / C495 / C508 / C512, 18.11.): world-visual spots in a Driver 2 city. Take a Ride CITY
(rio | chicago | havana | vegas, TOD day | night), then for each POSES entry "d2x,d2z,hdg1/hdg2/..[,y][,secs]" (Driver 2
coordinates of the city, headings in degrees, ';'-separated): for every heading pose there (held until the world is drawn),
FRAMES screenshots DT s apart (motion / flashing series), a log of the car's position + body angles, then throttle for secs
(default 0 = still shots only) with 3 screenshots and a position log every 0.25 s (stops = blocked). Checks only record;
the verdict is read from the log + shots (sheet177)."""
import os, time, math, struct
from runner import session as _session
ENV = _session.probe_env("d2 cities 60")
for kv in os.environ.get("I177_ENV", "").split(","):     # extra runtime switches (K=V,...) for the game
    if "=" in kv:
        k, v = kv.split("=", 1); ENV[k] = v
SESSION = dict(day="var_m60_chi_day.lev", night="var_m60_chi_night.lev", s4=True, dev_mode=True, env=ENV,
               copy="infra221", port=4461, build="build-test")
CITY = os.environ.get("CITY", "rio")
if os.environ.get("START"):           # D2 "x,z,rot": the level STARTS there (package start, cityprofile CHI_START_<CITY>)
    os.environ["CHI_START_%s" % CITY.upper()] = os.environ["START"]
    if CITY == "chicago":             # Chicago's package start reads CHI_START (build_package CHICAGO_START_D2)
        os.environ["CHI_START"] = ",".join(os.environ["START"].split(",")[:2])
TOD = os.environ.get("TOD", "day")
POSES = [p for p in os.environ.get("POSES", "").split(";") if p.strip()]
FRAMES = int(os.environ.get("FRAMES", "1"))
DT = float(os.environ.get("DT", "0.5"))
CENTRE = {"chicago": (-119488, 65984), "havana": (-11158, -90171), "vegas": (-74208, 380413), "rio": (-21067, -62344)}
CAR = 0x8009B0A4


def d1(x, z):
    if os.environ.get("D1POSE") == "1":
        return x, z
    c = CENTRE[CITY]
    return int(round(x * 1.32)) - int(round(c[0] * 1.32)), int(round(z * 1.32)) - int(round(c[1] * 1.32))


def body(s):
    b = s.ram(CAR, 0x40)
    m = struct.unpack_from("<9h", b, 4)
    # car matrix columns (4096 = 1): 0 = right, 1 = up, 2 = forward (heading = atan2(m2, m8)); row 1 = the y parts:
    # roll = the right axis' y part, pitch = the forward axis' y part
    roll = math.degrees(math.asin(max(-1, min(1, m[3] / 4096.0))))
    pitch = math.degrees(math.asin(max(-1, min(1, m[5] / 4096.0))))
    return roll, pitch


_STRUCTS = []


def grab_traced(s, tag):
    import sys, json as _json
    from pathlib import Path
    sys.path.insert(0, r"D:/recomps/Apps/Driver-DriverRecompiled/psxrecomp/tools")
    import psx_gpu_frame as g
    if not _STRUCTS:
        st = set()
        for _ in range(6):                    # the two primitive-buffer structs (*0x80097530 alternates per frame)
            st.add(s.word(0x80097530) & 0x1FFFFFFF)
            f0 = s.word(0x800970D8); t = time.time()
            while s.word(0x800970D8) < f0 + 1 and time.time() - t < 5:
                time.sleep(0.005)
        _STRUCTS.extend(sorted(st))
        s.d.cmd("wtrace_range", lo="0x%08X" % _STRUCTS[0], hi="0x%08X" % (_STRUCTS[0] + 4))
        for a in _STRUCTS[1:]:
            s.d.cmd("wtrace_add", lo="0x%08X" % a, hi="0x%08X" % (a + 4))
        time.sleep(0.3)
    try:
        with g.DebugConn(port=s.port) as cn:
            sp = cn.ring_span()                   # the newest frame can still be in progress: the fullest of the 4 before
            dump = None
            for fr_ in range(sp["newest"] - 1, sp["newest"] - 5, -1):
                d_ = g.capture(cn, frame=fr_, verify_ring=False)
                if dump is None or len(d_.get("prims") or []) > len(dump.get("prims") or []):
                    dump = d_
    except Exception as ex:
        s.record("gpu", ok=False, detail=str(ex)[:160]); return
    f1 = int(dump.get("frame") or 0)
    try:
        dump["c344_trace"] = s.d.cmd("wtrace_dump", count=4096, frame_lo=f1 - 16, frame_hi=f1, newest=1,
                                     addr_lo="0x%08X" % _STRUCTS[0], addr_hi="0x%08X" % (_STRUCTS[-1] + 4)).get("entries", [])
    except Exception as ex:
        s.record("trace", ok=False, detail=str(ex)[:120])
    import struct as _st
    dump["cam180"] = dict(m=list(_st.unpack("<9h", s.ram(0x800BBE84, 18))), t=list(_st.unpack("<3i", s.ram(0x800BBE84 + 20, 12))),
                          pos=list(_st.unpack("<3i", s.ram(0x8008A8F0, 12))), car=list(_st.unpack("<3i", s.ram(0x8009B0BC, 12))))
    fr = Path(s.dir) / "frames"; fr.mkdir(exist_ok=True)
    (fr / (tag + ".json")).write_text(_json.dumps(dump))
    s.record("gpu", detail="%s prims %d trace %d" % (tag, len(dump.get("prims") or []), len(dump.get("c344_trace") or [])))


def run(s):
    if os.environ.get("WX"):                  # #180: weather row (0 day, 1 night, 2 rain, 3 dawn, 4 dusk)
        s.menu("take_a_ride/%s/wx=%s/car=%s" % (CITY, os.environ["WX"], os.environ.get("CARN", "0")))
    else:
        s.menu("take_a_ride/%s%s/car=%s" % (CITY, "/night" if TOD == "night" else "", os.environ.get("CARN", "0")))
    s.wait_world(what="start %s" % CITY); time.sleep(2)
    s.check_city(CITY, "level")
    if os.environ.get("INV") == "1":          # invincibility: no wreck / game over while posed (c344_tiles' word)
        s.poke32(0x8009681C, 1)
    for k, p in enumerate(POSES):
        v = p.split(",")
        here = v[0] == "here"                  # #180: no pose (the level start; Driver 1 cities)
        x, z = d1(int(v[0]), int(v[1])) if not here else (0, 0)
        hds = [float(h) for h in v[2].split("/")]
        y = int(v[3]) if len(v) > 3 and v[3] not in ("", "0") else None
        secs = float(v[4]) if len(v) > 4 else 0.0
        for j, hd in enumerate(hds):
            if not here:
                s.unsink()
                try:
                    s.pose(x, z, math.radians(hd), y=y, ground=y is None)
                except Exception as e:
                    s.record("pose_fail", ok=False, detail="%d/%d: %s" % (k, j, e)); continue
            time.sleep(1.0)
            if os.environ.get("CAM"):           # #221: Driver 1 camera mode byte (2 = in-car), per pose 'CAM' or CAMS list
                cams = os.environ["CAM"].split("/")
                s.d.cmd("write_ram", addr="0x80096897", val=int(cams[k % len(cams)])); time.sleep(0.8)
            for m_ in [x for x in os.environ.get("NOCULLRAM", "").split(",") if x]:   # #186: model's group planes -> always (RAM)
                mp = 0x80000000 | (s.word(0x80115600 + 4 * int(m_)) & 0x1FFFFFFF)
                pn = s.word(mp + 0x1C)                # resolved to an absolute pointer at load
                pn = (0x80000000 | (pn & 0x1FFFFFFF)) if pn & 0x1FFFFFFF >= 0x10000 else mp + pn
                hdr = s.word(pn); nmb = hdr >> 16
                if nmb > 24 * 64:
                    s.record("nocullram", ok=False, detail="model %s implausible group header %08X" % (m_, hdr)); continue
                for q_ in range(nmb // 24):
                    o_ = pn + 4 + 24 * q_
                    for w_ in range(4): s.poke32(o_ + 4 * w_, 0)
                    bkv = int(os.environ.get("NOCULLBK", "7FFF"), 16) & 0xFFFF
                    s.poke32(o_ + 16, bkv << 16); s.poke32(o_ + 20, bkv << 16 | bkv)
                s.record("nocullram", detail="model %s at %08X groups hdr %08X rows %d" % (m_, mp, hdr, nmb // 24))
            for kv in [x for x in os.environ.get("BSRAM", "").split(",") if x]:   # #186: model:bs -> bounding sphere halfword (+8)
                m_, bs_ = kv.split(":"); mp = 0x80000000 | (s.word(0x80115600 + 4 * int(m_)) & 0x1FFFFFFF)
                w_ = s.word(mp + 8); s.poke32(mp + 8, (w_ & 0xFFFF0000) | (int(bs_) & 0xFFFF))
                s.record("bsram", detail="model %s bs %d -> %s" % (m_, w_ & 0xFFFF, bs_))
            if os.environ.get("PEEK"):                 # #201: RAM words "addr[:n]" -> record
                for q_ in os.environ["PEEK"].split(","):
                    a_, n_ = (q_.split(":") + ["1"])[:2]
                    ad_ = int(a_.lstrip("*"), 16)
                    if a_.startswith("*"):
                        ad_ = 0x80000000 | (s.word(ad_) & 0x1FFFFFFF) if (s.word(ad_) >> 28) != 0x9 else s.word(ad_)
                    s.record("peek", detail="%s (%08X): %s" % (a_, ad_, " ".join("%08X" % s.word(ad_ + 4 * i_) for i_ in range(int(n_)))))
            for kv in [x for x in os.environ.get("ZBRAM", "").split(",") if x]:   # #201: model:zbias -> header byte +7 (C481 reads it per frame)
                m_, zb_ = kv.split(":"); mp = 0x80000000 | (s.word(0x80115600 + 4 * int(m_)) & 0x1FFFFFFF)
                w_ = s.word(mp + 4); s.poke32(mp + 4, (w_ & 0x00FFFFFF) | ((int(zb_) & 0xFF) << 24))
                s.record("zbram", detail="model %s zbias %d -> %s" % (m_, w_ >> 24, zb_))
            for kv in [x for x in os.environ.get("POKE", "").split(";") if x]:   # #186: test pokes "addr:val" (32-bit)
                a_, v_ = kv.split(":"); s.poke32(int(a_, 16), int(v_, 16))
            if os.environ.get("POKE"):
                time.sleep(0.5)
                s.record("poke_rb", detail=" ".join("%s=%08X" % (kv.split(":")[0], s.word(int(kv.split(":")[0], 16)))
                                                   for kv in os.environ["POKE"].split(";") if kv))
            if os.environ.get("DMG"):          # #180 C522: front damage zones (car +0x114 / +0x118) -> Driver 1's damage smoke
                for _ in range(int(os.environ.get("DMGSECS", "4")) * 10):
                    s.poke32(CAR + 0x114, int(os.environ["DMG"])); s.poke32(CAR + 0x118, int(os.environ["DMG"])); time.sleep(0.1)
            for f in range(FRAMES):
                if os.environ.get("DMG"):
                    s.poke32(CAR + 0x114, int(os.environ["DMG"])); s.poke32(CAR + 0x118, int(os.environ["DMG"]))
                x1, y1, z1, h1, _ = s.car(0)
                r, pt = body(s)
                s.record("spot%d_%d_f%d" % (k, j, f), detail="pos (%d, %d, %d) hdg %.0f roll %.1f pitch %.1f" % (
                    x1, y1, z1, math.degrees(h1), r, pt))
                s.screenshot("p%d_h%d_f%d" % (k, j, f))
                if os.environ.get("OBJSCAN"):          # #186: cell objects of these models: position + frame stamp vs 0x8009707C
                    want = {int(m_) for m_ in os.environ["OBJSCAN"].split(",")}
                    base = s.word(0x80097108) & 0x1FFFFFFF
                    blob = s.ram(0x80000000 | base, int(os.environ.get("OBJN", "40000")) * 16)
                    stamp = s.word(0x8009707C) & 0xFF
                    hits = []
                    for o_ in range(0, len(blob) - 15, 16):
                        mdl_ = struct.unpack_from("<H", blob, o_ + 14)[0]
                        if mdl_ in want:
                            x_, y_, z_ = struct.unpack_from("<3i", blob, o_)
                            hits.append("%d@%d:(%d,%d,%d)st%d" % (mdl_, o_ // 16, x_, y_, z_, blob[o_ + 12]))
                    s.record("obj%d_%d" % (k, j), detail="stamp %d base %08X %s" % (stamp, base, " ".join(hits[:12])))
                    for _r in range(5):                # stamps again (a read can fall between the loop start and the visit)
                        time.sleep(0.07)
                        b2 = s.ram(0x80000000 | base, len(blob)); st2 = s.word(0x8009707C) & 0xFF
                        s.record("objst%d_%d" % (k, j), detail="frame %d objs %s" % (st2, [b2[int(h_.split("@")[1].split(":")[0]) * 16 + 12] for h_ in hits[:6]]))
                if os.environ.get("FNTRACE") and os.environ.get("OBJSCAN"):   # #186: calls whose a0 is one of those cell objects
                    objs = {}
                    for h_ in hits:
                        ix = int(h_.split("@")[1].split(":")[0]); objs[(0x9F000000 | base) + 16 * ix] = h_.split(":")[0]
                    tg = [int(t_, 16) for t_ in os.environ["FNTRACE"].split(",")]
                    s.d.cmd("fntrace_arm", target="0x0"); s.d.cmd("fntrace_clear")
                    for m_ in [x for x in os.environ.get("NOCULLRAM", "").split(",") if x]:   # again, right before the trace
                        mp = 0x80000000 | (s.word(0x80115600 + 4 * int(m_)) & 0x1FFFFFFF)
                        pn = 0x80000000 | (s.word(mp + 0x1C) & 0x1FFFFFFF); nmb = s.word(pn) >> 16
                        rows_ = []
                        for q_ in range(min(nmb // 24, 64)):
                            o_ = pn + 4 + 24 * q_
                            rows_.append(struct.unpack("<12h", s.ram(o_, 24)))
                            for w_ in range(4): s.poke32(o_ + 4 * w_, 0)
                            s.poke32(o_ + 16, 0x7FFF0000); s.poke32(o_ + 20, 0x7FFF7FFF)
                        s.record("planes%s" % m_, detail=str(rows_[:6]))
                    for t_ in tg:
                        s.d.cmd("fntrace_arm", target="0x%08X" % t_)
                    time.sleep(0.4)
                    for t_ in tg:
                        es = s.d.cmd("fntrace_dump", target_lo="0x%08X" % t_, target_hi="0x%08X" % (t_ + 1), count=20000).get("entries", [])
                        fr = {e_["frame"] for e_ in es}
                        hit_ = {}
                        for e_ in es:
                            a0_ = int(e_["a0"], 16)
                            for oa, nm in objs.items():
                                if (a0_ & 0x1FFFFFFF) == (oa & 0x1FFFFFFF):
                                    hit_[nm + "@%X" % oa] = hit_.get(nm + "@%X" % oa, 0) + 1
                        if os.environ.get("MRANGE"):     # handler calls whose a1 (polygon pointer) lies inside these models
                            mr = {}
                            for m_ in os.environ["MRANGE"].split(","):
                                mp = s.word(0x80115600 + 4 * int(m_)) & 0x1FFFFFFF
                                n_ = sum(1 for e_ in es if mp and any(mp <= (int(e_[r_], 16) & 0x1FFFFFFF) < mp + 0x2000
                                                                     for r_ in ("a0", "a1", "a2", "a3")))
                                mr[m_] = n_
                            s.record("fnm%d_%d" % (k, j), detail="%08X a1-in-model %s" % (t_, mr))
                        if t_ == 0x800307FC:             # bytes each pyramid object added = next call's a1 - this call's a1
                            es2 = sorted(es, key=lambda e_: int(e_.get("seq", 0)))
                            dl = {}
                            for e_, n2 in zip(es2, es2[1:]):
                                a0_ = int(e_["a0"], 16) & 0x1FFFFFFF
                                for oa, nm in objs.items():
                                    if a0_ == (oa & 0x1FFFFFFF) and n2["frame"] == e_["frame"]:
                                        dl.setdefault(nm + "@%X" % oa, []).append(((int(n2["a1"], 16) - int(e_["a1"], 16)) & 0xFFFFFFFF, e_["a1"], e_["a2"]))
                            if os.environ.get("OTTRACE") == "1" and dl:   # who links / unlinks the pyramid's prims in the OT
                                prs = [(int(v_[1], 16) & 0x1FFFFF, int(v_[1], 16) & 0x1FFFFF) for vv in dl.values() for v_ in vv if v_[0]]
                                s.d.cmd("wtrace_range", lo="0x%08X" % 0x000D0200, hi="0x%08X" % 0x000D8600)
                                time.sleep(0.3)
                                f1 = s.word(0x800970D8)
                                ents = s.d.cmd("wtrace_dump", count=200000, addr_lo="0x000D0200", addr_hi="0x000D8600").get("entries", [])
                                lo_hi = [(int(v_[1], 16) & 0x1FFFFF, (int(v_[1], 16) & 0x1FFFFF) + v_[0]) for vv in dl.values() for v_ in vv if v_[0]]
                                def inpyr(v):
                                    v &= 0x1FFFFF
                                    return any(a <= v < b for a, b in lo_hi)
                                links = [e_ for e_ in ents if inpyr(int(e_["new"], 16))]
                                unl = [e_ for e_ in ents if inpyr(int(e_["old"], 16)) and not inpyr(int(e_["new"], 16))]
                                s.record("ot%d_%d" % (k, j), detail="writes %d, pyramid links %d e.g. %s | overwritten %d e.g. %s" % (
                                    len(ents), len(links), [(e_["addr"], e_["old"], e_["new"], e_["pc"], e_["ra"]) for e_ in links[:3]],
                                    len(unl), [(e_["addr"], e_["old"], e_["new"], e_["pc"], e_["ra"]) for e_ in unl[:4]]))
                                s.d.cmd("wtrace_clear")
                            db = s.word(0x80097530); s.record("fnbuf%d_%d" % (k, j), detail="draw buffer %08X words %s" % (db, [hex(s.word((db & 0x1FFFFFFF | 0x80000000) + 4 * q)) for q in range(6)]))
                            s.record("fnb%d_%d" % (k, j), detail="prim bytes per call %s" % {kk: vv[:3] for kk, vv in dl.items()})
                        s.record("fn%d_%d" % (k, j), detail="%08X calls %d frames %d obj hits %s (objs %s)" % (
                            t_, len(es), len(fr), hit_, {"%X" % a: n for a, n in objs.items()}))
                    s.d.cmd("fntrace_arm", target="0x0")
                if os.environ.get("MDL"):              # #186: model table pointers (0 = not loaded / area not spooled)
                    s.record("mdl%d_%d" % (k, j), detail=" ".join("%s:%08X" % (m_, s.word(0x80115600 + 4 * int(m_)))
                                                                   for m_ in os.environ["MDL"].split(",")))
                for q_ in [x for x in os.environ.get("VRAMRD", "").split(";") if x]:   # #201: VRAM rects -> vram_<x>_<y>.json
                    vx, vy, vw, vh = [int(t_) for t_ in q_.split(",")]
                    try:
                        r_ = s.d.cmd("vram_peek", x=vx, y=vy, w=vw, h=vh)
                        import json as _j
                        (s.dir / ("vram_p%d_%d_%d.json" % (k, vx, vy))).write_text(_j.dumps(r_))
                    except Exception as ex:
                        s.record("vram", ok=False, detail=str(ex)[:160])
                if os.environ.get("HIRES") == "1":    # #186: the renderer's own hi-res output (Vulkan / GL at the user's scale)
                    try:                              # present_shot = what the player sees (the user's snapshot screen.png)
                        q0 = s.d.cmd("present_shot_seq").get("seq", 0)
                        s.d.cmd("present_shot", path=str(s.dir / ("p%d_h%d_f%d_hi.png" % (k, j, f))))
                        t_ = time.time()
                        while s.d.cmd("present_shot_seq").get("seq", 0) == q0 and time.time() - t_ < 5:
                            time.sleep(0.05)
                    except Exception as ex:
                        s.record("hires", ok=False, detail=str(ex)[:120])
                if os.environ.get("GPU") == "1" and f == 0:   # one GPU frame + the primitive-pointer trace of its build
                    grab_traced(s, "g%d_h%d" % (k, j))
                    for q_ in [x for x in os.environ.get("RAMD", "").split(";") if x]:   # #221: RAM ranges addr:len -> ram_<addr>.bin
                        a_, n_ = q_.split(":"); (s.dir / ("ram_%s_p%d.bin" % (a_, k))).write_bytes(s.ram(int(a_, 16), int(n_, 16)))
                    if os.environ.get("MTAB") == "1":    # #221: model pointer table (index -> address) for the trace a0 attribution
                        (s.dir / ("mtab_%d_%d.bin" % (k, j))).write_bytes(s.ram(0x80115600, 4 * 1600))
                if f + 1 < FRAMES:
                    time.sleep(DT)
            if os.environ.get("PERF") == "1":       # #180 C521: EMU % / guest FPS / interpreted insns per frame (c178_split's way)
                time.sleep(3.0)
                win = float(os.environ.get("WIN", "8"))
                d0 = s.d.cmd("dirty_ram_stats"); p0, v0, t0 = s.word(0x800970D8), s.word(0x80095250), time.time()
                time.sleep(win)
                d1_ = s.d.cmd("dirty_ram_stats"); p1, v1, t1 = s.word(0x800970D8), s.word(0x80095250), time.time()
                vb = (v1 - v0) & 0xFFFFFFFF; fr = (p1 - p0) & 0xFFFFFFFF
                s.record("perf%d_%d" % (k, j), detail="EMU %.0f %%, guest FPS %.1f, real FPS %.1f, interpreted %d insns/frame" % (
                    vb / (t1 - t0) / 59.94 * 100, fr / max(vb, 1) * 59.94, fr / (t1 - t0),
                    (d1_.get("insns_run", 0) - d0.get("insns_run", 0)) / max(fr, 1)))
            if secs > 0:
                m = 0xFFFF & ~(1 << 14)
                t0 = time.time(); n = 0; shots = 0
                while time.time() - t0 < secs:
                    s.d.cmd("set_input", buttons="0x%04X" % m)
                    x2, y2, z2, h2, _ = s.car(0)
                    r, pt = body(s)
                    s.record("t%d_%d" % (k, j), detail="%.2f pos (%d, %d, %d) roll %.1f pitch %.1f dmg %d" % (
                        time.time() - t0, x2, y2, z2, r, pt, s.word(CAR + 0x17C) & 0xFFFF))
                    n += 1
                    nds = int(os.environ.get("DSHOTS", "3"))          # #200: N drive shots (frame series while approaching)
                    if n % max(1, int(secs * 4 / nds)) == 0 and shots < nds:
                        shots += 1; s.screenshot("p%d_h%d_d%d" % (k, j, shots))
                        if os.environ.get("HIRES") == "1":
                            try:
                                s.d.cmd("present_shot", path=str(s.dir / ("p%d_h%d_d%d_hi.png" % (k, j, shots))))
                            except Exception as ex:
                                s.record("hires", ok=False, detail=str(ex)[:120])
                    time.sleep(0.25)
                s.release()
                s.screenshot("p%d_h%d_end" % (k, j))

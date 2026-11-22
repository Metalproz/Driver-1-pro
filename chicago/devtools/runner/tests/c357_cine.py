"""C357 (Infrastructure #121): cinematics sweep - one D2 mission's played cutscenes (CHI_U2_CUTPLAY=1) recorded frame by
frame for the comparison with REDRIVER2 (devtest/infra121_tools: r2cam.py traces + c357_cmp.py).

MISSION=n. KIND (default intro):
  intro  the mission's intro cutscene from the Select Mission row; then the hand-over (C349: in a car the follow camera on
         car 0; on foot the first car target's door (test aid +0xE0) -> in the car -> the follow camera), the mission runs on.
  mid    M21 / M25 / M33: the intro, then c317_cut's way into the mid-mission cutscene (sub 1), then its hand-over.
  end    the mission FINISHED by its functional script (devtools/u2/fin_<city>.py, U2 helpers; never writes mission state)
         with CUTPLAY on: the end cutscene (sub 1) before 'Mission Complete'.
Recording: the runtime's per-vblank RAM snapshots (debug server set_snapshot / read_frame_ram, ring of 36000 vblanks):
slot 0 camera position 0x8008A8F0, slot 1 camera angle 0x80096C48, slot 2 0x80096870.. (pad-off word 0x80096878, follow car
0x80096888, in-car 0x8009688C, HUD byte 0x80096896, camera mode 0x80096897), slot 3 the plugin status +0xA8 (cutscene state |
sub << 8 | frame << 16). Speech: the SPU CD-input tap (tap 1) over the cutscene + 4 s -> WAV, onset vblank. Bars: the plugin's
CHI_U2_CUTDIAG 'U2 C350 bars' lines. Output: cut_<sub>.json in the run dir (rows vb, a8, cam, ang, w78, follow, incar, hud,
mode; speech onset; log lines) for c357_cmp.py. Env: probe-49 package + run_env, CHI_U2_TEST=1, CHI_C374_SPOOL=1 (#119's
fix, until it is ON in build-wip)."""
import os, re, time, json, struct, math, glob
import importlib.util
from pathlib import Path

_E = os.environ
KIND = _E.get("KIND", "intro")
_E.setdefault("MISSION", "1"); _E.setdefault("MENU", "1")
if KIND == "end":
    _E["MODE"] = "functional"
_sp = importlib.util.spec_from_file_location("u2_mission_c357", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(_E.get("PROBE", "d2 cities 49")), **UM.ENV)
ENV.update({"CHI_U2_CUTPLAY": "1", "CHI_U2_CUTDIAG": "1", "CHI_C374_SPOOL": _E.get("CHI_C374_SPOOL", "1"),
            "PSX_C374": _E.get("PSX_C374", "1")})
if KIND == "end":
    ENV["CHI_U2_BRIDGES"] = _E.get("CHI_U2_BRIDGES", "1")
for k in [k for k in _E if k.startswith("CHI_")]:
    ENV[k] = _E[k]
SESSION = dict(day=_E.get("U2_DAY", "var_m49_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m49_chi_night.lev"), s4=True, env=ENV)

CAM_POS, CAM_ANG, W78 = 0x8008A8F0, 0x80096C48, 0x80096870
CAR0 = UM.CAR0
SPV = 44100 / 59.94                                  # SPU samples per NTSC vblank


def all_log(s):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return [l.strip() for l in open(src, encoding="latin1")]
    except OSError:
        return []


def snap(s, slot, addr):
    r = s.d.cmd("set_snapshot", slot=slot, addr="0x%08X" % addr)
    s.record("snapshot slot %d" % slot, ok=bool(r.get("ok")), detail="0x%08X" % addr)


def fr(s, addr, n, vb):
    r = s.d.cmd("read_frame_ram", addr="0x%08X" % addr, len=n, frame=vb)
    return bytes.fromhex(r["hex"]) if r.get("ok") else None


def a8_at(s, base, vb):
    b = fr(s, base + 0xA8, 4, vb)
    return None if b is None else struct.unpack("<I", b)[0]


def find_cut(s, base, sub, vb_now, back=36000):
    """the newest vblank range where status +0xA8 = state 2 (played) of `sub`: a coarse scan back (30 vblanks), then exact"""
    hit = None
    lo_lim = max(0, vb_now - back)
    vb = vb_now
    while vb > lo_lim:
        w = a8_at(s, base, vb)
        if w is not None and (w & 0xFF) == 2 and ((w >> 8) & 0xFF) == sub:
            hit = vb; break
        vb -= 30
    if hit is None:
        return None
    a, b = hit, hit
    gap, k = 0, hit
    while k > lo_lim and gap < 40:                  # back to the first vblank of the cutscene (state 1 = delay counts too;
        k -= 1                                      #  up to 40 vblanks without a matching row are bridged)
        w = a8_at(s, base, k)
        if w is None or (w & 0xFF) not in (1, 2) or ((w >> 8) & 0xFF) != sub:
            gap += 1
        else:
            gap, a = 0, k
    while b < vb_now:
        w = a8_at(s, base, b + 1)
        if w is None or (w & 0xFF) not in (1, 2):
            break
        b += 1
    return a, b


def rows(s, base, a, b, step=1):
    out = []
    for vb in range(a, b + 1, step):
        p, g, w, x = fr(s, CAM_POS, 12, vb), fr(s, CAM_ANG, 6, vb), fr(s, W78, 40, vb), fr(s, base + 0xA8, 4, vb)
        if p is None or g is None or w is None or x is None:
            continue
        a8 = struct.unpack("<I", x)[0]
        out.append(dict(vb=vb, st=a8 & 0xFF, sub=(a8 >> 8) & 0xFF, f=a8 >> 16, pos=list(struct.unpack("<3i", p)),
                        ang=list(struct.unpack("<3h", g)), w78=struct.unpack_from("<I", w, 8)[0],
                        follow=struct.unpack_from("<i", w, 0x18)[0], incar=struct.unpack_from("<i", w, 0x1C)[0],
                        hud=w[0x26], mode=w[0x27]))
    return out


def grab(s, name, secs):
    """the last `secs` of the SPU output tap (0; the CD-input tap 1 only advances while the CD input runs) -> WAV; returns
    (path, vblank now, tap head now, samples) for the alignment"""
    st = s.d.cmd("audio_stats"); vb_now = s.d.frame()
    n_now = int(st["taps"][0]["frames"])
    cnt = min(int(secs * 44100), (1 << 22) - 44100, n_now)
    p = s.dir / ("%s.wav" % name)
    s.d.cmd("audio_wav", path=str(p), tap=0, start=str(n_now - cnt), count=str(cnt))
    return dict(wav=str(p), vb=vb_now, head=n_now, cnt=cnt)


def speech(s, g, vb_a):
    """speech clip position in the grabbed WAV (cross-correlation with the decoded clip: devtest/infra121_tools/c357_xa.py)"""
    import sys as _s
    _s.path.insert(0, r"D:/recomps/Apps/Driver-DriverRecompiled/devtest/infra121_tools")
    import c357_xa
    st = s.d.cmd("audio_stats"); vb2 = s.d.frame()
    h2 = int(st["taps"][0]["frames"])
    rate = (h2 - BASE0[1]) / max(1, vb2 - BASE0[0]) if BASE0 else (h2 - g["head"]) / max(1, vb2 - g["vb"])   # (samples per vblank over the session)
    g["spv"] = round(rate, 3)
    m = re.findall(r"speech: u2_xa_(\d+)_(\d+)\.bin", " ".join(l for l in all_log(s) if "speech" in l))
    if not m:
        return dict(g, clip=None)
    mm, cc = int(m[-1][0]), int(m[-1][1])
    lag, score, delay = c357_xa.find(g["wav"], mm, cc)
    if lag is None:
        return dict(g, clip="%d_%d" % (mm, cc), err="capture shorter than the clip")
    spv = rate if 600 < rate < 900 else SPV
    onset_vb = g["vb"] - (g["cnt"] - lag * 44100) / spv
    return dict(g, clip="%d_%d" % (mm, cc), lag=round(lag, 3), score=round(score, 1), delay=delay, onset_vb=round(onset_vb, 1),
                onset_after_start_vb=round(onset_vb - vb_a, 1))


def handover(s, what):
    """C349: the player's camera after the cutscene (c349_cam's checks)"""
    _c = importlib.util.spec_from_file_location("c349_c357", Path(__file__).with_name("c349_cam.py"))
    C = importlib.util.module_from_spec(_c); _c.loader.exec_module(C)
    after = C.sample(s, "after the %s" % what, secs=1.5)
    st = UM.status(s)
    s.check("%s: tracking code word restored" % what, all(c["trk"] == 0xA0307658 for c in after), "%08x" % after[-1]["trk"])
    st = UM.status(s)
    lost = st is not None and st["state"] in (2, 4)
    s.check("%s: no cutscene camera / pad lock left" % what, all(c["mode"] != 5 for c in after) and (s.word(UM.OVERW) == 0 or lost),
            "modes %s overw %d" % (sorted({c["mode"] for c in after}), s.word(UM.OVERW)))
    if st and st["ptype"] == 2 and what == "intro":
        k = 0
        gi = [x[1] for x in UM.LOGIC.get(UM.MISSION, []) if x[0] == "getin"]
        if gi:
            UM.wait_state(s, lambda st: UM.target(s, st, gi[0])[6] > 0, 30, "car target %d" % gi[0])
            k = UM.target(s, UM.status(s), gi[0])[6]
        for i in ([] if k else range(16)):
            t = UM.target(s, st, i)
            if t[0] == 2 and t[6] > 0:
                k = t[6]; break
        if not k:
            s.record("hand-over on foot", detail="no car target yet (on foot: Tanner's camera only)")
            return
        UM.poke(s, UM.status(s)["base"] + 0xE4, 260)
        UM.poke(s, UM.status(s)["base"] + 0xE0, k)
        if not s.wait_for(lambda: s.word(UM.status(s)["base"] + 0xE0) == 0, 30, "Tanner at car %d's door" % k, fail=False):
            st2 = UM.status(s)
            s.check("%s: door aid (test harness) reached car %d" % (what, k), st2["state"] != 1, "aid +0xE0 not taken in 30 s (mission state %d reason %d: a lost / over mission skips the aid)" % (st2["state"], st2["reason"]))
            return
        time.sleep(0.3)
        s.press("triangle", gap=3.0)
        if s.wait_for(lambda: (UM.status(s) or {}).get("ptype") == 1, 15, "in the car", fail=False):
            time.sleep(1.5)
            inc = C.sample(s, "in the car")
            s.check("%s: in the car = follow camera on car 0" % what, all(c["mode"] == 0 and c["follow"] == 0 for c in inc),
                    str(sorted({(c["mode"], c["follow"]) for c in inc})))
            s.check("%s: camera near the car" % what, max(c["dist"] for c in inc) < 4000, "max %d" % max(c["dist"] for c in inc))
    else:
        s.check("%s: player camera (follow / in-car / Tanner)" % what, all(c["mode"] in (0, 2) for c in after),
                str(sorted({c["mode"] for c in after})))
        if st and st["ptype"] == 1:
            s.check("%s: camera near the car" % what, max(c["dist"] for c in after) < 4000, "max %d" % max(c["dist"] for c in after))


def collect(s, base, sub, tag, g=None):
    try:
        return _collect(s, base, sub, tag, g)
    except Exception:
        import traceback
        s.record("collect", ok=False, detail=traceback.format_exc()[-600:])
        raise


def _collect(s, base, sub, tag, g=None):
    vb_now = s.d.frame()
    rg = find_cut(s, base, sub, vb_now)
    if not rg:
        s.check("cutscene %d found in the vblank ring" % sub, False, "no state-2 rows for sub %d" % sub)
        return None
    a, b = rg
    sp = speech(s, g, a) if g else None
    rr = rows(s, base, max(0, a - 20), min(vb_now, b + 150))
    lines = [l[l.find("U2 "):][:220] for l in all_log(s) if "driver.chicago: U2 " in l and
             ("cutscene" in l or "C350 bars" in l or "speech" in l or "C349" in l or "on-foot start" in l)]
    out = dict(mission=UM.MISSION, kind=KIND, sub=sub, vb=[a, b], speech=sp, rows=rr, log=lines)
    (s.dir / ("cut_%s.json" % tag)).write_text(json.dumps(out), encoding="utf-8")
    fmax = max([r["f"] for r in rr if r["st"] == 2] or [0])
    s.record("cutscene %d recorded" % sub, detail="vblanks %d..%d (%d), frames to %d, %d rows, speech %s" % (a, b, b - a + 1, fmax, len(rr), sp))
    return out


BASE0 = []


def c357_base():
    """the plugin status block's address (fixed per build and city: C357_BASE="chicago/havana/vegas,rio" hex)"""
    b = _E["C357_BASE"].split(",")
    return int(b[1] if len(b) > 1 and UM.MISSION >= 31 else b[0], 16)


def run(s):
    snap(s, 0, CAM_POS); snap(s, 1, CAM_ANG); snap(s, 2, W78)
    BASE0[:] = [s.d.frame(), int(s.d.cmd("audio_stats")["taps"][0]["frames"])]
    base = None
    if KIND == "end":
        import sys as _sys, types as _types
        _sys.path.insert(0, str(UM.STATUS_JSON.parent))
        import finish
        finish.bind(_sys.modules.get(UM.__name__) or _types.SimpleNamespace(**{k: getattr(UM, k) for k in dir(UM)}))
        b0 = s.word(UM.U2_PTR)
        if b0 >> 24 in (0x80, 0x9F) and s.word(b0) == UM.MARK:
            base = b0; snap(s, 3, base + 0xA8)
        elif _E.get("C357_BASE"):
            base = c357_base(); snap(s, 3, base + 0xA8)
        import threading
        seen = {}

        def watch():
            t0 = time.time()
            while time.time() - t0 < 600 and "b" not in seen:
                try:
                    b1 = s.word(UM.U2_PTR)
                    if b1 >> 24 in (0x80, 0x9F) and s.word(b1) == UM.MARK:
                        if b1 != base:
                            snap(s, 3, b1 + 0xA8)
                        seen["b"] = b1; break
                except Exception:
                    pass
                time.sleep(0.02)
        threading.Thread(target=watch, daemon=True).start()
        shots_end = [int(x) for x in _E.get("SHOTS_END", "").split(",") if x.strip()]

        def shoot():                                 # SHOTS_END="f,f": screenshots of the end / mid cutscene (sub 1) at its frames
            t0 = time.time()
            while shots_end and time.time() - t0 < 1500:
                b1 = seen.get("b")
                if b1:
                    try:
                        w = s.word(b1 + 0xA8)
                        if (w & 0xFF) in (1, 2) and ((w >> 8) & 0xFF) == 1 and s.word(b1 + 0xAC) == 0:
                            UM.poke(s, b1 + 0xAC, shots_end[0] + 1)     # (test aid: hold the cutscene at that frame)
                        if (w & 0xFF) == 2 and ((w >> 8) & 0xFF) == 1 and (w >> 16) == shots_end[0]:
                            time.sleep(1.5)
                            try:                             # (C392: the render matrix + angle / position words at the hold)
                                mw = [s.word(0x800BBE84 + 4 * i) for i in range(5)]
                                ms = [((x >> sh) & 0xFFFF) - (0x10000 if (x >> sh) & 0x8000 else 0) for x in mw for sh in (0, 16)][:9]
                                aw = [s.word(0x80096C48 + 4 * i) for i in range(2)]
                                pw = [s.word(0x8008A8F0 + 4 * i) for i in range(3)]
                                s.record("hold camera f%d" % (w >> 16), ok=True,
                                         detail="matrix %s ang %08x %08x pos %s" % (ms, aw[0], aw[1], [p - (1 << 32) if p >> 31 else p for p in pw]))
                            except Exception as ex:
                                s.record("hold camera", ok=False, detail=str(ex))
                            s.screenshot("m%d_c1_f%04d" % (UM.MISSION, w >> 16)); shots_end.pop(0)
                            UM.poke(s, b1 + 0xAC, (shots_end[0] + 1) if shots_end else 0)
                        elif (w & 0xFF) == 2 and ((w >> 8) & 0xFF) == 1 and (w >> 16) > shots_end[0]:   # (#162: sub 1 only, else the intro got held)
                            shots_end.pop(0); UM.poke(s, b1 + 0xAC, (shots_end[0] + 1) if shots_end else 0)
                    except Exception:
                        pass
                time.sleep(0.05)
        if shots_end:
            threading.Thread(target=shoot, daemon=True).start()
        finish.run_functional(s, UM.MISSION)
        if seen.get("b"):
            base = seen["b"]
        st = UM.status(s)
        if st and base is not None and st["base"] != base:
            s.record("status block", ok=False, detail="%08x != C357_BASE: no +0xA8 rows" % st["base"]); base = None
        if base is None and st:
            base = st["base"]; snap(s, 3, base + 0xA8)
            s.record("status block", ok=False, detail="found only after the run: no snapshot of +0xA8 (late)")
        s.check("mission complete", st is not None and st["state"] in (3, 5), str(st and {k: st[k] for k in ("state", "reason", "msg")}))
        if base:
            g = grab(s, "speech_m%d_end" % UM.MISSION, 90)
            collect(s, base, 1, "m%d_end" % UM.MISSION, g)
        return
    b0 = s.word(UM.U2_PTR)
    s.record("status ptr at the menu", detail="%08x" % b0)
    if b0 >> 24 in (0x80, 0x9F) and s.word(b0) == UM.MARK:
        base = b0; snap(s, 3, base + 0xA8)
    elif _E.get("C357_BASE"):                          # (the block's address is fixed per build: set before the load)
        base = c357_base(); snap(s, 3, base + 0xA8)
    import threading
    seen = {}

    def watch():                                     # the status block is allocated at the mission load: snapshot its +0xA8
        t0 = time.time()                             # as soon as it exists (its address varies with the allocation order)
        while time.time() - t0 < 240 and "b" not in seen:
            try:
                b1 = s.word(UM.U2_PTR)
                if b1 >> 24 in (0x80, 0x9F) and s.word(b1) == UM.MARK:
                    if b1 != base:
                        snap(s, 3, b1 + 0xA8)
                    seen["b"] = b1; break
            except Exception:
                pass
            time.sleep(0.02)
    th = threading.Thread(target=watch, daemon=True); th.start()
    UM.menu_mission(s, UM.MISSION)
    th.join(5)
    if seen.get("b"):
        base = seen["b"]
    s.wait_for(lambda: UM.status(s) is not None, 120, "the mission's status block", poll=0.05)
    if UM.status(s)["base"] != base:
        base = UM.status(s)["base"]; snap(s, 3, base + 0xA8)
        s.record("status block", ok=False, detail="%08x only after the load: the first frames have no +0xA8 rows" % base)
    s.wait_for(lambda: UM.status(s)["mission"] == UM.MISSION, 60, "mission %d" % UM.MISSION)
    s.wait_for(lambda: any("cutscene 0 starts" in l or "cutscene 0: no data" in l for l in UM.u2_log(s)), 60, "the intro starts")
    shots, n0 = [0.2, 0.5, 0.8], 0                    # (a short intro can be over before the menu helper returns)
    ln = [int(m.group(1)) for l in UM.u2_log(s) for m in [re.search(r"cutscene 0 starts \(\w+, (\d+) frames", l)] if m]
    L = ln[-1] if ln else 300
    t_end = time.time() + 30 + L / 10
    while time.time() < t_end and sum("released" in l for l in UM.u2_log(s)) == n0:
        w = s.word(base + 0xA8)
        if shots and (w & 0xFF) == 2 and (w >> 16) >= shots[0] * L:
            s.screenshot("m%d_intro_f%04d" % (UM.MISSION, w >> 16)); shots.pop(0)
        time.sleep(0.1)
    s.check("intro released", sum("released" in l for l in UM.u2_log(s)) > n0, "")
    time.sleep(4.5)                                   # (xa_timeout: speech up to 120 frames after the end)
    g = grab(s, "speech_m%d_intro" % UM.MISSION, L / 29.0 + 40)
    if KIND == "intro":
        s.screenshot("m%d_after" % UM.MISSION)
        handover(s, "intro")                           # (first: a chase is lost a few seconds after an idle hand-over)
        collect(s, base, 0, "m%d_intro" % UM.MISSION, g)
    else:
        collect(s, base, 0, "m%d_intro" % UM.MISSION, g)
        _c = importlib.util.spec_from_file_location("c317_c357", Path(__file__).with_name("c317_cut.py"))
        C3 = importlib.util.module_from_spec(_c); _c.loader.exec_module(C3)
        n1 = sum("released" in l for l in UM.u2_log(s))
        C3.to_midcut(s)
        s.wait_for(lambda: sum("released" in l for l in UM.u2_log(s)) > n1, 180, "the mid-mission cutscene ends")
        time.sleep(4.5)
        g = grab(s, "speech_m%d_mid" % UM.MISSION, 60)
        collect(s, base, 1, "m%d_mid" % UM.MISSION, g)
        s.screenshot("m%d_after_mid" % UM.MISSION)
        handover(s, "mid")
    time.sleep(5.0)
    st = UM.status(s)
    lost = st["state"] in (2, 4)                       # (an idle player loses a chase / a timed run: Driver 2's own rule)
    s.check("mission runs on", st["state"] in (1, 3, 5) or lost, "state %d reason %d%s" % (st["state"], st["reason"], " (lost: idle player)" if lost else ""))

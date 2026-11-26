"""C663 (Infrastructure #225, 25.11., user probe-60 feedback): MIRROR look left / right + replay playback + every Film Director control
in its expected direction. Needs CHI_C642=1 (+ CHI_C663=1 = the fix; CHI_C663=0 = the probe-60 state for the before run).
One session, Take a Ride CITY (default chicago), MIRR poked in the frontend (MIRROR=1, as c642_mirror); live MIRR toggles compare
ON with OFF at the same spot (the code-word groups follow the flag at the next vblank).
PART=look (or all): per player camera type CAMS (0x80096897: 0 = the default chase camera FUN_8003CFE8, 2 / 3 / 4 = FUN_8003D810,
  8 = FUN_8003DC00) hold L2 / R2: look target gp+0x304 (0x80096A74) and the camera yaw 0x80096C4A minus the car's; ON must give
  for L2 what OFF gives for R2 (and back) = the picture turns to the screen side the button names. Shots look_<cam>_<on|off>_<l2|r2>;
  picture check (camera 0): flip(ON L2) is closer to OFF R2 than to OFF L2 (central crop, HUD out).
PART=director (or all): drive DRIVE s (car 0 x / z per game frame recorded), pause -> Film Director (c360's path) -> play: replay
  positions = live positions at the same game frames (MIRROR on) + frames advance; then the controls, each ON and OFF at the same
  spot: icon bar LEFT / RIGHT (cursor 0x80097624), chase-camera orbit edit (DA8 2: LEFT / RIGHT angle 0x80096A6C, UP / DOWN
  distance 0x80096A60, L1 / L2 height 0x8008A1E0), tripod move (DA8 3: camera x / y / z 0x8008A8F0..F8), tripod rotate (DA8 4:
  yaw 0x80096C4A, pitch 0x80096C48), tripod zoom toggle (camera type 1 <-> 5), cut add + its frame edit (DA8 1: cut frame +/-),
  rewind + play through the cut. Horizontal controls: RAM delta ON = -OFF (the world is flipped) and the picture's horizontal shift
  (phase correlation) has the SAME sign ON and OFF = the control acts in the screen direction it names; vertical / distance /
  timeline controls: identical ON and OFF.
Env: CITY, NIGHT=1, MIRROR (1), PART (all | look | director), CAMS (0,2,3,4,8), DRIVE (6), HOLD (0.7 s per directional press)."""
import math, os, struct, time
from pathlib import Path

import numpy as np
from PIL import Image

_E = os.environ
CITY = _E.get("CITY", "chicago")
NIGHT = _E.get("NIGHT", "0") == "1"
PART = _E.get("PART", "all")
CAMS = [int(c) for c in _E.get("CAMS", "0,2,3,4,8").split(",") if c]
DRIVE = float(_E.get("DRIVE", "6"))
HOLD = float(_E.get("HOLD", "0.7"))
HOLDH = float(_E.get("HOLDH", "0.15"))          # horizontal director controls: a short move (picture shift)
SESSION = dict(day=_E.get("DAY", "var_m60_chi_day.lev"), night=_E.get("NIGHTLEV", "var_m60_chi_night.lev"), s4=True)
MIRR, ANTI, FC = 0x8009D8F0, 0x8009D8EC, 0x800970D8
CAMTYPE, LOOKT, LOOKS, CAMYAW = 0x80096897, 0x80096A74, 0x80096A78, 0x80096C4A
END, REPLAY, INF, CUR, CUR2, DMODE, DA8, LOCK = 0x8009709C, 0x80096899, 0x800967C8, 0x80097624, 0x80097628, 0x8009761C, 0x80096DA8, 0x80097658
ORB_A, ORB_D, ORB_H = 0x80096A6C, 0x80096A60, 0x8008A1E0
CAMX, CAMY, CAMZ, PITCH = 0x8008A8F0, 0x8008A8F4, 0x8008A8F8, 0x80096C48
GROUPS = {"input": (0x800237D8, 0x3C030009, 0x97830DBC), "director": (0x8005A148, 0x30428000, 0x30422000),
          "look0": (0x8003D064, 0x3C020400, 0x3C02FC00), "dirrot": (0x8005A780, 0x30428000, 0x30422000)}


def sgn(v): return v - (1 << 32) if v >> 31 else v
def byte(s, a): return s.word(a & ~3) >> (8 * (a & 3)) & 0xFF
def half(s, a): return s.word(a & ~3) >> (16 * ((a >> 1) & 1)) & 0xFFFF
def shalf(s, a): v = half(s, a); return v - 0x10000 if v & 0x8000 else v
def ang(d): return ((d + 2048) % 4096) - 2048          # 12-bit angle difference -> -2048..2047


def groups(s):
    out = {}
    for k, (a, o, n) in GROUPS.items():
        w = s.word(a)
        out[k] = "on" if w == n else "off" if w == o else "%08X" % w
    return out


def set_mirr(s, v):
    s.poke32(MIRR, v)
    v0 = s.word(0x80095250)
    s.wait_for(lambda: (s.word(0x80095250) - v0) & 0xFFFFFFFF >= 6, 10, "6 vblanks", poll=0.03)
    time.sleep(0.3)


def frames(s, n, timeout=10):
    f0 = s.word(FC); t = time.time()
    while ((s.word(FC) - f0) & 0xFFFFFFFF) < n and time.time() - t < timeout:
        time.sleep(0.005)


def vbl(s, n):
    v0 = s.word(0x80095250)
    s.wait_for(lambda: (s.word(0x80095250) - v0) & 0xFFFFFFFF >= n, 20, "%d vblanks" % n, poll=0.02)


def gray(p):
    im = Image.open(p).convert("L")
    w, h = im.size
    im = im.crop((int(w * 0.12), int(h * 0.22), int(w * 0.88), int(h * 0.80)))   # HUD (minimap, bars, icon bar) out
    return np.asarray(im.resize((256, 128)), dtype=np.float32)


def shift(p0, p1, director=False):
    """horizontal / vertical picture shift p0 -> p1 by phase correlation (+x = the content moved right on screen). director=True:
    the icon bar (top) and the centre menu column are masked (static overlay would pull the peak to 0)"""
    a, b = gray(p0), gray(p1)
    m = np.ones_like(a)
    if director:
        m[:, int(a.shape[1] * 0.38):int(a.shape[1] * 0.64)] = 0
    a = (a - a.mean()) * m; b = (b - b.mean()) * m
    win = np.outer(np.hanning(a.shape[0]), np.hanning(a.shape[1]))
    A, Bf = np.fft.fft2(a * win), np.fft.fft2(b * win)
    r = np.conj(A) * Bf
    r /= np.abs(r) + 1e-6
    c = np.abs(np.fft.ifft2(r))
    c[0, 0] = 0 if director else c[0, 0]                # the masked overlay's own zero peak
    y, x = np.unravel_index(np.argmax(c), c.shape)
    if x > a.shape[1] // 2: x -= a.shape[1]
    if y > a.shape[0] // 2: y -= a.shape[0]
    return int(x), int(y), float(c.max())


def shift_h(p0, p1, maxd=140):
    """horizontal picture shift p0 -> p1 (+ = content moved right), brute force over a middle band at full width; the director's
    static overlay (icon bar = top rows out, menu column + its text masked) does not vote"""
    a = np.asarray(Image.open(p0).convert("L"), dtype=np.float32); b = np.asarray(Image.open(p1).convert("L"), dtype=np.float32)
    h, w = a.shape
    a, b = a[int(h * 0.30):int(h * 0.78)], b[int(h * 0.30):int(h * 0.78)]
    ok = np.ones(w, bool); ok[int(w * 0.44):int(w * 0.70)] = False
    best = []
    for dx in range(-maxd, maxd + 1, 2):
        xa = np.arange(max(0, -dx), w - max(0, dx)); xb = xa + dx
        m = ok[xa] & ok[xb]
        if m.sum() < w // 4: continue
        best.append((float(np.abs(a[:, xa[m]] - b[:, xb[m]]).mean()), dx))
    best.sort()
    return best[0][1], round(best[0][0], 1), round(next(v for v, d in best if d == 0), 1)


def mad(a, b):
    return float(np.abs(a - b).mean())


def sheet(s, paths, name, cols=4, labels=None):
    ims = [Image.open(p).convert("RGB") for p in paths if p and Path(p).exists()]
    if not ims: return
    w, h = ims[0].width // 2, ims[0].height // 2
    rows = (len(ims) + cols - 1) // cols
    sh = Image.new("RGB", (w * min(cols, len(ims)), h * rows))
    for k, im in enumerate(ims): sh.paste(im.resize((w, h)), ((k % cols) * w, (k // cols) * h))
    sh.save(str(s.dir / name))


# ---- look ---------------------------------------------------------------------------------------------------------------------
def look_once(s, cam, btn, tag):
    s.hold(btn); time.sleep(0.25); frames(s, 6)
    tgt, cy = sgn(s.word(LOOKT)), half(s, CAMYAW) & 0xFFF
    hy = int(round(s.car(0)[3] / (2 * math.pi) * 4096)) & 0xFFF
    p = s.screenshot("look_%d_%s_%s" % (cam, tag, btn))
    s.release(); time.sleep(0.4); frames(s, 6)
    return tgt, cy, p


def part_look(s):
    res, shots = {}, []
    for cam in CAMS:
        s.poke32(CAMTYPE & ~3, (s.word(CAMTYPE & ~3) & ~(0xFF << 8 * (CAMTYPE & 3))) | (cam << 8 * (CAMTYPE & 3)))
        time.sleep(0.6); frames(s, 4)
        got = byte(s, CAMTYPE)
        for on in (1, 0):
            set_mirr(s, on)
            tag = "on" if on else "off"
            p_fwd = s.screenshot("look_%d_%s_fwd" % (cam, tag)); cy0 = half(s, CAMYAW) & 0xFFF
            for btn in ("l2", "r2"):
                tgt, cy, p = look_once(s, cam, btn, tag)
                res[(cam, on, btn)] = (tgt, ang(cy - cy0), p)
                if cam == 0: shots.append(p)
            if cam == 0: shots.insert(len(shots) - 2, p_fwd)
        s.record("look camera %d (type now %d)" % (cam, got), detail=" ".join("%s %s: target %08X yaw %+d" % (
            "ON" if on else "OFF", b, res[(cam, on, b)][0] & 0xFFFFFFFF, res[(cam, on, b)][1]) for on in (1, 0) for b in ("l2", "r2"))
            + " | groups %s" % groups(s))
        set_mirr(s, 1)
        ok = (res[(cam, 1, "l2")][0] == res[(cam, 0, "r2")][0] and res[(cam, 1, "r2")][0] == res[(cam, 0, "l2")][0]
              and res[(cam, 0, "l2")][0] != res[(cam, 0, "r2")][0])
        s.check("camera %d: MIRROR L2 looks where Driver 1's R2 looks (and R2 where L2) = screen left / right" % cam, ok,
                "ON l2 %08X r2 %08X / OFF l2 %08X r2 %08X" % tuple(res[(cam, o, b)][0] & 0xFFFFFFFF for o in (1, 0) for b in ("l2", "r2")))
    if 0 in CAMS:                                    # picture: ON L2 = the mirror image of OFF R2
        on_l2, off_l2, off_r2 = gray(res[(0, 1, "l2")][2]), gray(res[(0, 0, "l2")][2]), gray(res[(0, 0, "r2")][2])
        f = on_l2[:, ::-1]
        d_r2, d_l2 = mad(f, off_r2), mad(f, off_l2)
        s.check("camera 0 picture: flipped ON-L2 frame matches OFF-R2 (%.1f) better than OFF-L2 (%.1f)" % (d_r2, d_l2), d_r2 < d_l2 * 0.85,
                "mean abs diff %.1f vs %.1f" % (d_r2, d_l2))
    sheet(s, shots, "look_sheet.png", cols=3)
    s.poke32(CAMTYPE & ~3, s.word(CAMTYPE & ~3) & ~(0xFF << 8 * (CAMTYPE & 3)))
    time.sleep(0.5)


# ---- director -----------------------------------------------------------------------------------------------------------------
DB4 = 0x80096DB4                                         # the selected cut record (+0x14 = its frame; a KUSEG pointer)


def kseg(p):
    p &= 0x1FFFFFFF
    return (p | 0x80000000) if 0x10000 <= p < 0x200000 else 0


def da8(s): return sgn(s.word(DA8))
def dmode(s): return sgn(s.word(DMODE))


def cursor(s, n, timeout=20):
    """icon cursor 0x80097624 to n (LEFT / RIGHT; only with no edit mode: DA8 0, else the d-pad edits the camera)"""
    t0 = time.time()
    while time.time() - t0 < timeout and da8(s) == 0:
        c = sgn(s.word(CUR))
        if c == n:
            return True
        s.press("right" if c < n else "left", hold=0.15, gap=0.35); vbl(s, 3)
    return sgn(s.word(CUR)) == n


def cursor2(s, n, timeout=15):
    """camera-menu cursor 0x80097628 to n (UP / DOWN)"""
    t0 = time.time()
    while time.time() - t0 < timeout:
        c = sgn(s.word(CUR2))
        if c == n:
            return True
        s.press("down" if c < n else "up", hold=0.15, gap=0.35); vbl(s, 3)
    return sgn(s.word(CUR2)) == n


def xpress(s, cond, what, tries=4):
    """cross until cond() holds (a short press can fall between two slow frames); recorded"""
    for _ in range(tries):
        s.press("cross", hold=0.2, gap=0.45); vbl(s, 6)
        if cond():
            s.record("director: " + what, detail=dstate(s))
            return True
    s.record("director: " + what, ok=False, detail="not reached: " + dstate(s))
    return False


def wait_loaded(s, what, timeout=90):
    s.wait_for(lambda: byte(s, REPLAY) == 1 and s.word(END) == 0 and s.word(INF) == 0, timeout, what)
    s.wait_world(what=what)
    time.sleep(1.5)


def dstate(s):
    return "dmode %d cur %d cur2 %d da8 %d cam %d lock %d fc %d db4 %08X 97650 %d" % (
        dmode(s), sgn(s.word(CUR)), sgn(s.word(CUR2)), da8(s), byte(s, CAMTYPE), byte(s, LOCK), s.word(FC), s.word(DB4),
        sgn(s.word(0x80097650)))


def cam_words(s):
    w = {"orbit": sgn(s.word(ORB_A)), "dist": sgn(s.word(ORB_D)), "height": sgn(s.word(ORB_H)), "x": sgn(s.word(CAMX)),
         "y": sgn(s.word(CAMY)), "z": sgn(s.word(CAMZ)), "yaw": half(s, CAMYAW) & 0xFFF, "pitch": half(s, PITCH) & 0xFFF,
         "cur": sgn(s.word(CUR))}
    db = kseg(s.word(DB4))
    if db:
        w["cut"] = sgn(s.word(db + 0x14))
    return w


def press_for(s, btn, hold):
    """hold a button: hold < 0 = -hold vblanks (a small, picture-measurable step), else seconds"""
    s.hold(btn)
    if hold < 0: vbl(s, int(-hold))
    else: time.sleep(hold)
    s.release(); time.sleep(0.3); vbl(s, 4)


def control(s, name, btn, tag, hold):
    """hold one d-pad / shoulder button: RAM deltas + picture shift"""
    if name == "orbit" and btn in ("l1", "l2"):        # height starts mid-range (both ends clamp: -0x4B0 .. -0x50)
        s.poke32(ORB_H, (-0x17C) & 0xFFFFFFFF); vbl(s, 4)
    w0 = cam_words(s); p0 = s.screenshot("%s_%s_%s_a" % (name, tag, btn))
    press_for(s, btn, hold)
    w1 = cam_words(s); p1 = s.screenshot("%s_%s_%s_b" % (name, tag, btn))
    d = {k: (ang(w1[k] - w0[k]) if k in ("yaw", "pitch") else w1[k] - w0[k]) for k in w0 if k in w1}
    return {k: v for k, v in d.items() if v}, shift_h(p0, p1), (p0, p1)


BACK = {"left": "right", "right": "left", "up": "down", "down": "up", "l1": "l2", "l2": "l1"}


def compare(s, name, btns, horiz, hold=None):
    """each button ON then OFF from the same state (the opposite button puts it back); horizontal ones: RAM world move ON = -OFF
    and the picture shift the same screen way; the others identical ON / OFF"""
    hold = hold or HOLD
    out, shots = {}, []
    for on in (1, 0):
        set_mirr(s, on)
        tag = "on" if on else "off"
        for b in btns:
            d, sh, ps = control(s, name, b, tag, hold)
            out[(on, b)] = (d, sh)
            if b in horiz: shots += list(ps)
            press_for(s, BACK[b], hold)
    s.record("director %s" % name, detail=" | ".join("%s %s: %s shift %s" % ("ON" if o else "OFF", b, out[(o, b)][0], out[(o, b)][1][:2])
                                                     for o in (1, 0) for b in btns) + " | groups %s | %s" % (groups(s), dstate(s)))
    for b in btns:
        don, doff = out[(1, b)][0], out[(0, b)][0]
        son, soff = out[(1, b)][1], out[(0, b)][1]
        if not doff:
            s.check("director %s %s: the control moves something (OFF)" % (name, b), False, "no change"); continue
        if b in horiz:
            moved = sorted([k for k in horiz[b] if k in doff], key=lambda k: -abs(doff[k]))[:1]   # the dominant world axis
            ram = bool(moved) and all(k in don and (don[k] > 0) != (doff[k] > 0) for k in moved)
            pic = son[0] != 0 and soff[0] != 0 and (son[0] > 0) == (soff[0] > 0)
            s.check("director %s %s: MIRROR flips the world move (%s) and the picture moves the same screen way (%+d / %+d px)" % (
                name, b, "/".join(moved), son[0], soff[0]), ram and pic, "ON %s %s / OFF %s %s" % (don, son[:2], doff, soff[:2]))
        else:
            sg = lambda d: {k: v > 0 for k, v in d.items()}
            s.check("director %s %s: same as without MIRROR" % (name, b), sg(don) == sg(doff), "ON %s / OFF %s" % (don, doff))
    set_mirr(s, 1)
    return shots


def camera_menu(s):
    """the camera menu (DMODE 2): from the icon bar (DMODE 1) cursor 5 + cross; from a camera's page (DMODE 3 / 4 / 5) the cursor
    on icon 5 alone goes back (ControlReplay: 'if cursor == 5 -> mode 2')"""
    if dmode(s) == 2:
        return True
    if da8(s) != 0:
        xpress(s, lambda: da8(s) == 0, "edit off")
    if dmode(s) == 1:
        cursor(s, 5); return xpress(s, lambda: dmode(s) == 2, "camera menu")
    t0 = time.time()
    while dmode(s) != 2 and time.time() - t0 < 15:
        s.press("left", hold=0.15, gap=0.35); vbl(s, 3)
    s.record("director: camera menu", ok=dmode(s) == 2, detail=dstate(s))
    return dmode(s) == 2


def part_director(s):
    live = {}
    f_start = s.word(FC)
    s.hold("cross")
    t0 = time.time()
    while time.time() - t0 < DRIVE:
        fc = s.word(FC); x, y, z, h, _ = s.car(0)
        if s.word(FC) == fc: live[fc] = (x, z)        # both reads in one game frame
        el = (time.time() - t0) / DRIVE
        if _E.get("LOOKDRIVE") == "1" and 0.2 < el < 0.3:     # look + a camera change in the recording (a player's own use)
            s.hold("cross", "l2")
        elif _E.get("LOOKDRIVE") == "1" and 0.5 < el < 0.7:
            if byte(s, CAMTYPE) != 3: s.poke32(CAMTYPE & ~3, (s.word(CAMTYPE & ~3) & ~(0xFF << 8 * (CAMTYPE & 3))) | (3 << 8 * (CAMTYPE & 3)))
            s.hold("cross", "left")
        elif el > 0.4: s.hold("cross", "left")
        else: s.hold("cross")
        if _E.get("LOOKDRIVE") == "1" and el > 0.7 and byte(s, CAMTYPE) != 0:
            s.poke32(CAMTYPE & ~3, s.word(CAMTYPE & ~3) & ~(0xFF << 8 * (CAMTYPE & 3)))
        time.sleep(0.02)
    s.release(); s.hold("square"); time.sleep(1.5); s.release(); time.sleep(2.5)
    end_pos, f_end = s.car(0)[:3:2], s.word(FC)
    s.record("live drive", detail="frames %d..%d (%d samples), start frame %d; standing at the end %s (frame %d)" % (
        min(live), max(live), len(live), f_start, end_pos, f_end))
    s.press("start", hold=0.25, gap=1.2)
    end_pos, f_end = s.car(0)[:3:2], s.word(FC)                # paused: the recording's last frame, stable
    s.record("paused", detail="frame %d car %s" % (f_end, end_pos))
    for _ in range(4):
        s.press("down", hold=0.25, gap=0.5)
    s.press("cross", hold=0.25, gap=1.0)
    s.press("left", hold=0.25, gap=0.6); s.press("cross", hold=0.25, gap=0.3)
    wait_loaded(s, "director entered")
    s.record("director entered", detail="%s groups %s mirr %d" % (dstate(s), groups(s), s.word(MIRR)))
    s.check("MIRROR still on in the director (header bit 31 -> flag)", s.word(MIRR) == 1 and groups(s)["director"] == "on", "%s" % groups(s))
    shots = [s.screenshot("dir_f0")]
    # replay playback: the recorded drive again, mirrored: played to its end, the car stands where the live drive left it
    # (exact: the live car stood still for its last ~3 s), the frames advance; then rewind (icon 4) + play + pause mid-way
    cursor(s, 0)
    f0 = s.word(FC)
    xpress(s, lambda: s.word(FC) != f0, "play")
    t0, last, still = time.time(), -1, 0
    while time.time() - t0 < 90:
        f = s.word(FC)
        still = still + 1 if f == last else 0
        last = f
        if still > 25 and f > 100: break
        time.sleep(0.05)
    rp = s.car(0)[:3:2]
    shots.append(s.screenshot("dir_end"))
    s.record("replay end", detail="frame %d (live paused at %d), car %s (live %s)" % (last, f_end, rp, end_pos))
    s.check("replay with MIRROR plays to the end: the car stands where the live drive left it (one frame's roll)",
            abs(last - f_end) <= 2 and abs(rp[0] - end_pos[0]) <= 64 and abs(rp[1] - end_pos[1]) <= 64,
            "frame %d / %d, car %s / %s" % (last, f_end, rp, end_pos))
    cursor(s, 4)
    s.press("cross", hold=0.25, gap=1.0)
    wait_loaded(s, "rewound")
    cursor(s, 0); f0 = s.word(FC)
    xpress(s, lambda: s.word(FC) != f0, "play after rewind")
    s.wait_for(lambda: s.word(FC) >= min(f_end - 60, f_start + 150), 60, "mid-way", poll=0.05, fail=False)
    shots.append(s.screenshot("dir_play"))
    def stopped():
        a = s.word(FC); vbl(s, 6); return s.word(FC) == a
    xpress(s, stopped, "pause")
    # icon bar LEFT / RIGHT (2D: unchanged)
    cursor(s, 2)
    compare(s, "iconbar", ["right", "left"], {})
    # camera menu -> chase camera -> orbit edit (DA8 2)
    camera_menu(s)
    cursor2(s, 2); xpress(s, lambda: dmode(s) == 4, "chase camera")
    if sgn(s.word(CUR)) != 6: cursor(s, 6)
    if xpress(s, lambda: da8(s) == 2, "orbit edit (DA8 2)"):
        shots += compare(s, "orbit", ["left", "right"], {"left": ["orbit"], "right": ["orbit"]}, hold=-6)
        compare(s, "orbit", ["up", "down", "l1", "l2"], {})
    else:
        s.check("orbit edit mode reached", False, dstate(s))
    xpress(s, lambda: da8(s) == 0, "orbit edit off")
    # tripod: camera menu -> tripod -> move (DA8 3) / rotate (DA8 4) / zoom (type 1 <-> 5 when locked on the car)
    camera_menu(s)
    cursor2(s, 3); xpress(s, lambda: dmode(s) == 5, "tripod camera")
    if sgn(s.word(CUR)) != 6: cursor(s, 6)
    if xpress(s, lambda: da8(s) == 3, "tripod move (DA8 3)"):
        shots += compare(s, "move", ["left", "right"], {"left": ["x", "z"], "right": ["x", "z"]}, hold=-8)
        compare(s, "move", ["up", "down", "l1", "l2"], {})
    else:
        s.check("tripod move mode reached", False, dstate(s))
    xpress(s, lambda: da8(s) == 0, "tripod move off")
    cursor(s, 8)
    if xpress(s, lambda: da8(s) == 4, "tripod rotate (DA8 4)"):
        shots += compare(s, "rotate", ["left", "right"], {"left": ["yaw"], "right": ["yaw"]}, hold=-16)
        compare(s, "rotate", ["up", "down"], {})
    else:
        s.check("tripod rotate mode reached", False, dstate(s))
    xpress(s, lambda: da8(s) == 0, "tripod rotate off")
    cursor(s, 7); xpress(s, lambda: byte(s, LOCK) == 1, "tripod locked on the car")
    zs = []
    for on in (1, 0):
        set_mirr(s, on)
        if cursor(s, 9):
            c0 = byte(s, CAMTYPE)
            xpress(s, lambda: byte(s, CAMTYPE) != c0, "zoom toggle %s" % ("ON" if on else "OFF"))
            c1 = byte(s, CAMTYPE); shots.append(s.screenshot("zoom_%d" % on))
            xpress(s, lambda: byte(s, CAMTYPE) == c0, "zoom back")
            zs.append((on, c0, c1))
    s.record("zoom", detail=str(zs))
    s.check("tripod zoom toggles the same ON and OFF", len(zs) == 2 and zs[0][1:] == zs[1][1:] and zs[0][1] != zs[0][2], str(zs))
    set_mirr(s, 1)
    # cuts: add a cut at the paused frame (camera menu row 4), then its frame edit (DA8 1): RIGHT = later, LEFT = earlier
    camera_menu(s)
    cursor2(s, 4)
    db0, n0 = s.word(DB4), sgn(s.word(0x80097650))
    s.press("cross", hold=0.2, gap=0.6); vbl(s, 8)
    db1, fnow = kseg(s.word(DB4)), s.word(FC)
    s.record("cut added?", detail="db4 %08X -> %08X, 97650 %d -> %d | %s" % (db0, db1, n0, sgn(s.word(0x80097650)), dstate(s)))
    s.check("a cut added at the paused frame (MIRROR on)", db1 and db1 != kseg(db0) and sgn(s.word(db1 + 0x14)) == fnow,
            "db4 %08X -> %08X, cut frame %d, frame %d" % (db0, db1, sgn(s.word(db1 + 0x14)) if db1 else -1, fnow))
    # the cut's frame edit: icon bar 'EDIT' (cursor 6, mode 2 with 0x80097650 = 40) -> row 4 -> DA8 1; LEFT = earlier, RIGHT = later
    if dmode(s) == 2: cursor2(s, 0); vbl(s, 6)
    if dmode(s) == 1:
        cursor(s, 6); xpress(s, lambda: dmode(s) == 2, "edit cameras")
    cursor2(s, 4)
    if xpress(s, lambda: da8(s) == 1, "cut frame edit (DA8 1)"):
        press_for(s, "left", 1.0)                     # room for RIGHT (a cut never goes past the paused frame)
        compare(s, "cut", ["right", "left"], {}, hold=0.4)
        xpress(s, lambda: da8(s) == 0, "cut frame edit off")
    else:
        s.check("cut frame edit reachable", False, dstate(s))
    sheet(s, shots, "director_sheet.png", cols=4)


def run(s):
    if _E.get("MIRROR", "1") == "1":
        s.poke32(MIRR, 1); time.sleep(0.5)
    if CITY in ("chicago", "havana", "vegas", "rio"):
        s.menu("take_a_ride/%s%s/car=0" % (CITY, "/night" if NIGHT else ""))
    else:
        s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what=CITY); s.release(); time.sleep(2.0)
    s.record("start", detail="camera type %d groups %s mirr %d" % (byte(s, CAMTYPE), groups(s), s.word(MIRR)))
    if PART in ("all", "look"):
        part_look(s)
    if PART in ("all", "director"):
        part_director(s)

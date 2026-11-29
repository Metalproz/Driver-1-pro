"""C720 (Infrastructure #270 28.11., user probe 64 snapshot 223138: 'cars really close to the camera that I pass are not
drawn, there's supposed to be a car next to me'): a car RIGHT BESIDE the camera must be drawn; only a car whose body really
contains the camera may be hidden (C678 / C720 in driver_gameplay.c c678_hide).
Take a Ride CITY (default miami), START pause (the pause frames redraw the frozen world from the frozen camera, C214; menu
items moved off screen), then one AI car (CARK, default: the first live AI slot) is POSED in the camera's ground frame for
each pose 'lat,dep[,yaw[,dy]]' (lat right of the camera, dep forward of it, yaw 0 = same heading as the player car / 180 =
oncoming, dy = camera height above the car origin; default = the car on the road). Its orientation is the player's record
matrix (rotated 180 for yaw 180), written in record form (DrawCar's ~ / ^ transform). Per pose: draw matrix 0x800AF6A0 + 32 x
car zeroed, wait, matrix back = DrawCar passed its cull = drawn; screenshot (+ HIRES present shot). Then on foot: the same
with car 24 (the parked own car) beside Tanner's camera.
Checks: every pose IN FRONT of the camera (dep >= MINDEP 300) whose camera is outside the car body (C720's box: the car-car
box words + road .. roof, computed here from RAM like the plugin) is drawn; the 'inside' pose (camera 100 above the car origin,
inside the body) is hidden when CHI_C678=1 and CHI_C720=1. Each phase must actually pose >= 6 beside-the-camera cars (no
vacuous pass). With CHI_C678=1 and no CHI_C720 the beside poses fail (the user's bug) = proof the test sees it.
SNAP=<dump dir> first replays a user snapshot (pose at its car 0, pause, its car records SNAPCARS + camera words) and
records whether each near car is drawn."""
import importlib.util, math, os, struct, time
from pathlib import Path
from runner import session as _session

E = os.environ
ENV = {} if E.get("RUNNER_NO_PROBE_ENV") == "1" else dict(_session.probe_env())
for k, v in E.items():
    if k.startswith(("CHI_", "PSX_")):
        ENV[k] = v
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
CITY = E.get("CITY", "miami")
MINDEP = int(E.get("MINDEP", "300"))
_spec = importlib.util.spec_from_file_location("c204_getin_mod", Path(__file__).with_name("c204_getin.py"))
gi = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(gi)
CB0, CSZ, MAT, CAM, CAMM, CAMA = 0x8009B0A4, 0x18C, 0x800AF6A0, 0x8008A8F0, 0x800BBE84, 0x80096C48

CAR_POSES = [("%d,%d,0" % (l, d)) for l in (380, -380) for d in (1800, 1200, 800, 550, 350, 150, -150)] + \
            [("%d,%d,180" % (l, d)) for l in (420, -420) for d in (900, 450)] + \
            ["250,600,0", "-250,600,0", "0,0,0,100", "0,0,0"]
FOOT_POSES = [("%d,%d,%d" % (l, d, y)) for l, d, y in ((330, 350, 0), (-330, 350, 0), (330, 700, 0), (-330, 700, 0), (450, 300, 90),
                                                     (-450, 300, 90), (300, 1000, 0), (-300, 1000, 0), (330, 100, 0),
                                                     (-330, 100, 0))] + ["0,0,0,100"]


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def rec_to_mat(w):
    """car record +4..+0x14 (5 words) -> DrawCar's matrix (9 int16)."""
    w = list(w); w[0] ^= 0xFFFFFFFF; w[1] ^= 0xFFFF; w[3] ^= 0xFFFFFFFF; w[4] ^= 0xFFFF
    return [s16((w[i >> 1] >> (16 * (i & 1))) & 0xFFFF) for i in range(9)]


def mat_to_rec(m, pad):
    """inverse (the transform is an involution): 9 int16 -> 5 record words (w4 high half = pad)."""
    hw = [v & 0xFFFF for v in m] + [pad & 0xFFFF]
    w = [hw[2 * i] | (hw[2 * i + 1] << 16) for i in range(5)]
    w[0] ^= 0xFFFFFFFF; w[1] ^= 0xFFFF; w[3] ^= 0xFFFFFFFF; w[4] ^= 0xFFFF
    return w


def body_box(s, k):
    """driver_gameplay.c c720_box (MINIS off): half x, road (rest), roof, half z, cz."""
    raw = s.ram(CB0 + CSZ * k, 4); m = raw[2] & 7
    h = lambda a: struct.unpack("<h", s.ram(a, 2))[0]
    wd = lambda a: struct.unpack("<i", s.ram(a, 4))[0]
    w = l = c = 0
    if 1 <= m <= 4:
        w, l, c = h(0x80093770 + 8 * m), h(0x80093772 + 8 * m), h(0x80093774 + 8 * m)
    elif m == 5:
        w, l, c = wd(0x800933AC), wd(0x800933B0) & 0xFFFF, -wd(0x800933B4)
    elif m == 0:
        w, l, c = h(0x80093770), h(0x80093772), h(0x80093774)
        if w <= 0:
            w, l = wd(0x80093384), wd(0x80093388)
    hx = w if 40 < w < 1600 else 186
    hz = l if 40 < l < 3200 else 520
    cz = c if -800 < c < 800 else 0
    r = abs(h(0x800A0E20 + 100 * m + 66)); r = min(800, max(90, r))
    return hx, r, max(r, int(E.get("CHI_C720_TOP") or 200)), hz, cz


def cam_local(s, k):
    """camera position in car k's frame (record matrix, unscaled) = c678_hide's l[]."""
    cb = CB0 + CSZ * k
    mm = rec_to_mat(struct.unpack("<5I", s.ram(cb + 4, 20)))
    x, y, z = struct.unpack("<3i", s.ram(cb + 0xC8, 12))
    cam = struct.unpack("<3i", s.ram(CAM, 12))
    v = (cam[0] - x, cam[1] + y, cam[2] - z)
    return [sum(mm[3 * i + j] * v[i] for i in range(3)) >> 12 for j in range(3)]


def inside_body(s, k):
    l = cam_local(s, k)
    hx, road, roof, hz, cz = body_box(s, k)
    return (abs(l[0]) < hx and abs(l[2] - cz) < hz and -roof < l[1] < road), l, (hx, road, roof, hz, cz)


class Poser:
    def __init__(s_, s):
        s_.s = s

    def hide_menu(s_):
        if E.get("NOMENU", "1") == "1":                       # pause menu items (x, y halfwords) moved off screen
            for k in range(11):
                a = 0x8008C3B4 + 16 * k; w = s_.s.word(a)
                if w != 0xFFFFFFFF:
                    s_.s.poke32(a, (w & 0xFFFF) | (1000 << 16))

    def frame(s_):
        s = s_.s
        cam = struct.unpack("<3i", s.ram(CAM, 12)); m = struct.unpack("<9h", s.ram(CAMM, 18))
        rows = []
        for r in range(3):
            v = m[3 * r:3 * r + 3]; n = math.sqrt(sum(c * c for c in v)) or 1
            rows.append([c / n for c in v])
        right, _down, fwd = rows
        fh = [fwd[0], fwd[2]]; n = math.hypot(*fh) or 1; fh = [fh[0] / n, fh[1] / n]
        rh = [right[0], right[2]]; n = math.hypot(*rh) or 1; rh = [rh[0] / n, rh[1] / n]
        return cam, rh, fh


def pose_series(s, label, k, poses, ref_mat, ground_y):
    P = Poser(s)
    cam, rh, fh = P.frame()
    cb = CB0 + CSZ * k
    pad = struct.unpack("<I", s.ram(cb + 0x14, 4))[0] >> 16
    saved = s.ram(cb, CSZ)
    beside = drawn_ok = 0; misses = []; inside_res = None
    s.record("%s frame" % label, detail="car %d cam %s right %s fwd %s ground y %d model %d" %
             (k, cam, [round(v, 3) for v in rh], [round(v, 3) for v in fh], ground_y, saved[2] & 7))
    for i, p in enumerate(poses):
        v = [float(t) for t in p.split(",")]
        lat, dep = v[0], v[1]
        yaw = v[2] if len(v) > 2 else 0.0
        dy = v[3] if len(v) > 3 else None
        wx = cam[0] + rh[0] * lat + fh[0] * dep
        wz = cam[2] + rh[1] * lat + fh[1] * dep
        mm = list(ref_mat)
        if int(yaw) % 360 == 180:
            for j in (0, 2):                                  # model turned 180 about its y: columns 0 and 2 negated
                for r in range(3):
                    mm[3 * r + j] = -mm[3 * r + j]
        elif int(yaw) % 360 == 90:                            # crossing: columns 0 / 2 swapped (x -> z, z -> -x)
            mm = [mm[3 * r + c] for r in range(3) for c in (2, 1, 0)]
            for r in range(3):
                mm[3 * r + 2] = -mm[3 * r + 2]
        wy = ground_y if dy is None else -(cam[1] + int(dy))  # world y (up +); camera draw y is negated
        for w_i, w in enumerate(mat_to_rec(mm, pad)):
            s.poke32(cb + 4 + 4 * w_i, w)
        for off in (0x18, 0xC8):
            s.poke32(cb + off, int(wx) & 0xFFFFFFFF); s.poke32(cb + off + 4, int(wy) & 0xFFFFFFFF)
            s.poke32(cb + off + 8, int(wz) & 0xFFFFFFFF)
        for j in range(8):
            s.poke32(MAT + 32 * k + 4 * j, 0)
        time.sleep(float(E.get("SETTLE", "0.6")))
        drawn = any(s.ram(MAT + 32 * k, 18))
        ins, l, box = inside_body(s, k)
        tag = "%s_p%02d_%s" % (label, i, p.replace(",", "_").replace("-", "m"))
        cls = "inside" if ins else ("beside" if dep >= MINDEP else "near/behind")
        s.record("pose", detail="%s %s drawn %s local %s box %s" % (tag, cls, drawn, l, box))
        s.screenshot(tag)
        if E.get("HIRES") == "1":
            try:
                q0 = s.d.cmd("present_shot_seq").get("seq", 0)
                s.d.cmd("present_shot", path=str(s.dir / (tag + "_hi.png")))
                t_ = time.time()
                while s.d.cmd("present_shot_seq").get("seq", 0) == q0 and time.time() - t_ < 5:
                    time.sleep(0.05)
            except Exception as ex:
                s.record("hires", ok=False, detail=str(ex)[:120])
        if cls == "beside":
            beside += 1; drawn_ok += drawn
            if not drawn:
                misses.append(tag)
        if dy is not None and ins:
            inside_res = drawn
    for o in range(0, CSZ, 4):                                # the car back where the game had it
        s.poke32(cb + o, struct.unpack_from("<I", saved, o)[0])
    s.check("%s: >= 6 cars posed beside / in front of the camera (outside the body) - not vacuous" % label, beside >= 6,
            "beside %d" % beside)
    s.check("%s: every car beside / in front of the camera (outside its body) is drawn" % label, not misses,
            "drawn %d of %d, missed %s" % (drawn_ok, beside, misses))
    if E.get("CHI_C678") == "1" and E.get("CHI_C720") == "1":
        s.check("%s: the car whose body contains the camera is hidden (C678 / C720)" % label, inside_res is False,
                "inside pose drawn=%s" % inside_res)
    else:
        s.record("%s inside pose" % label, detail="drawn=%s (no hide expected: C678 %s C720 %s)" %
                 (inside_res, E.get("CHI_C678"), E.get("CHI_C720")))


def pick_ai(s):
    want = E.get("CARK")
    if want:
        return int(want)
    for k in range(1, 21):
        w = struct.unpack("<5I", s.ram(CB0 + CSZ * k + 4, 20))
        x, y, z = struct.unpack("<3i", s.ram(CB0 + CSZ * k + 0xC8, 12))
        if any(rec_to_mat(w)) and (x, z) != (0, 0):
            return k
    return 1


def snap_replay(s, P):
    snap = open(os.path.join(E["SNAP"], "ram.bin"), "rb").read()
    rd = lambda a, f="<i": struct.unpack_from(f, snap, a & 0x1FFFFF)[0]

    def cp(a, n):
        for o in range(0, n, 4):
            s.poke32(a + o, struct.unpack_from("<I", snap, (a + o) & 0x1FFFFF)[0])
    cars = [int(v) for v in E.get("SNAPCARS", "").split(",") if v]
    for k in cars:
        cp(CB0 + CSZ * k, CSZ)
        for j in range(8):
            s.poke32(MAT + 32 * k + 4 * j, 0)
    cp(CAM, 12); cp(CAMA, 8); cp(CAMM, 32)
    time.sleep(1.0)
    for k in cars:
        cp(CB0 + CSZ * k, CSZ); cp(CAM, 12); cp(CAMA, 8); cp(CAMM, 32)
    time.sleep(0.6)
    rows = []
    for k in cars:
        ins, l, box = inside_body(s, k)
        rows.append("car %d drawn %s inside %s local %s box %s" % (k, any(s.ram(MAT + 32 * k, 18)), ins, l, box))
    s.record("snap replay", detail="; ".join(rows))

    def census(tag):                                          # every live car near the camera at this frame
        cam = struct.unpack("<3i", s.ram(CAM, 12)); out = []
        for k in range(1, 25):
            x, y, z = struct.unpack("<3i", s.ram(CB0 + CSZ * k + 0xC8, 12))
            d = math.hypot(x - cam[0], z - cam[2])
            if (x, z) != (0, 0) and d < 6000:
                out.append("%d:m%d(%d,%d) d%d drawn %s" % (k, s.ram(CB0 + CSZ * k + 2, 1)[0] & 7, x, z, d, any(s.ram(MAT + 32 * k, 18))))
        s.record("snap census %s" % tag, detail="cam %s vb %d | %s" % (cam, s.word(0x800970D8), "; ".join(out)))
    for k in range(1, 25):                                    # zero all draw matrices: only this frame's draws count
        for j in range(8):
            s.poke32(MAT + 32 * k + 4 * j, 0)
    time.sleep(0.6)
    census("shot")
    s.screenshot("snap")
    if E.get("HIRES") == "1":
        s.d.cmd("present_shot", path=str(s.dir / "snap_hi.png")); time.sleep(1.0)
        census("hi")


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what="start %s" % CITY); time.sleep(3)
    s.check_city(CITY, "level")
    s.poke32(0x8009681C, 1)                                   # invincible while posed
    P = Poser(s)
    if E.get("SNAP"):
        snap = open(os.path.join(E["SNAP"], "ram.bin"), "rb").read()
        sx, sy, sz = struct.unpack_from("<3i", snap, (CB0 + 0x18) & 0x1FFFFF)
        sd = struct.unpack_from("<i", snap, (CB0 + 0xF8) & 0x1FFFFF)[0] & 4095
        s.pose(sx, sz, sd * 2 * math.pi / 4096, ground=True)
        time.sleep(2.0)
        s.press("start"); time.sleep(1.5); P.hide_menu(); time.sleep(0.3)
        snap_replay(s, P)
        if E.get("SNAP_ONLY") == "1":
            return
        s.press("start", gap=1.5)
    phases = [p for p in E.get("PHASES", "car,foot").split(",") if p]
    if "car" in phases:
        time.sleep(1.0)
        s.press("start"); time.sleep(1.5); P.hide_menu(); time.sleep(0.3)
        k = pick_ai(s)
        ref = rec_to_mat(struct.unpack("<5I", s.ram(CB0 + 4, 20)))
        gy = struct.unpack("<i", s.ram(CB0 + 0xCC, 4))[0]
        pose_series(s, "in_car", k, CAR_POSES, ref, gy)
        s.press("start", gap=1.5)
    if "foot" in phases:
        gi.get_out(s, "own car")
        gi.frames(s, 60)
        s.press("start"); time.sleep(1.5); P.hide_menu(); time.sleep(0.3)
        ref = rec_to_mat(struct.unpack("<5I", s.ram(CB0 + CSZ * 24 + 4, 20)))
        gy = struct.unpack("<i", s.ram(CB0 + CSZ * 24 + 0xCC, 4))[0]
        if not any(ref):
            ref = [4096, 0, 0, 0, 4096, 0, 0, 0, 4096]
        pose_series(s, "on_foot", 24, FOOT_POSES, ref, gy)
        s.press("start", gap=1.5)

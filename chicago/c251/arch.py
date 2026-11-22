"""C251: wheel vs arch fit from the pack body (side-panel bottom edge over each wheel).  python c251/arch.py [PACKDIR] [stem ...]

For each wheel row: arch centre z (mean z of the side vertices that lie clearly above the sill near the wheel), arch top
height above the road (side vertex lowest point straight over the wheel), vs the drawn wheel (centre z, top = Wc + R).
Heights use table.ours() (pack + engine rules) and table.orig_*() for the original game where available.
"""
import glob
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import table as T  # noqa: E402


def arch(vs, wz, R, H):
    """vs: body vertices (y down, origin frame). Returns (arch_z_centre, arch_top_above_road, sill_above_road)."""
    xm = max(abs(v[0]) for v in vs)
    side = [v for v in vs if abs(v[0]) >= 0.8 * xm]
    sill = max(v[1] for v in side)                      # lowest side point (y down)
    near = [v for v in side if abs(v[2] - wz) <= 1.6 * R]
    if not near:
        return None
    # panel bottom edge per vertex z: max y among side vertices at ~that z
    zs = sorted({v[2] for v in near})
    prof = [(z, max(v[1] for v in near if abs(v[2] - z) <= 4)) for z in zs]
    raised = [(z, y) for z, y in prof if y < sill - 0.25 * R]
    if not raised:
        return (None, H - sill, H - sill)
    zc = (min(z for z, _ in raised) + max(z for z, _ in raised)) / 2.0
    top = min(y for _z, y in raised) if False else max(y for z, y in raised if abs(z - zc) <= 0.35 * R) \
        if any(abs(z - zc) <= 0.35 * R for z, _ in raised) else min(y for _z, y in raised)
    return (zc, H - top, H - sill, min(z for z, _ in raised), max(z for z, _ in raised))


def main():
    args = sys.argv[1:]
    packdir = args[0] if args and os.path.isdir(args[0]) else os.path.join(os.path.dirname(HERE), "work", "polish_carpacks_10")
    stems = [a for a in args if not os.path.isdir(a)]
    files = sorted(glob.glob(os.path.join(packdir, "*.cpk")))
    print("%-20s %s %7s %7s %7s | %8s %7s %7s | %6s %6s %s" % ("pack", "w", "wheelZ", "archZc", "dz", "wheelTop", "archTop",
                                                              "gap", "Wc", "R", "arch z span"))
    for fn in files:
        stem = os.path.basename(fn)[:-4]
        if stems and stem not in stems:
            continue
        c = T.chunks(open(fn, "rb").read())
        vs = T.pack_model(c)
        t, _e = T.ours(c, None)
        for i, nm in ((0, "F"), (1, "R")):
            w = t[i]
            a = arch(vs, w["z"], w["R"], w["H"])
            if not a or a[0] is None:
                print("%-20s %s %7.0f  no arch found (sill %.0f)" % (stem, nm, w["z"], a[1] if a else -1))
                continue
            zc, top, sill, z0, z1 = a
            print("%-20s %s %7.0f %7.0f %+7.0f | %8.0f %7.0f %+7.0f | %6.0f %6.0f %.0f..%.0f" % (
                stem, nm, w["z"], zc, w["z"] - zc, w["Wc"] + w["R"], top, top - (w["Wc"] + w["R"]), w["Wc"], w["R"], z0, z1))


if __name__ == "__main__":
    main()

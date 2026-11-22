"""Planner U2 (C268): compare Driver 1 NFMV and Driver 2 FMV STR streams (sector mix, frame size, MDEC bitstream
version, XA audio format) and summarise the SBN subtitle files. Read-only on the user's disc images.
Usage: python str_probe.py
"""
import os, sys, struct, collections

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
import psxiso  # noqa: E402

D1 = "D:/recomps/games/Driver - You Are the Wheelman (USA) (v1.1).cue"
D2A = "D:/recomps/games/Driver 2 (USA) (Disc 1) (v1.1).cue"
D2B = "D:/recomps/games/Driver 2 (USA) (Disc 2) (v1.1).cue"


def probe(disc, path, nsec=600):
    e = disc.entry(path)
    lba = e["lba"] if isinstance(e, dict) else None
    if lba is None:
        return None
    kinds = collections.Counter()
    vinfo = None
    ainfo = None
    chans = set()
    for i in range(nsec):
        s = disc.sector(lba + i)
        sub = s[16:20]
        mode = sub[2]
        chans.add(sub[1])
        if mode & 0x04:  # audio
            kinds["xa"] += 1
            if ainfo is None:
                ci = sub[3]
                ainfo = dict(stereo=bool(ci & 1), rate=18900 if ci & 4 else 37800, bits=8 if ci & 0x10 else 4)
        elif mode & 0x02 or mode & 0x08:  # video / data
            u = s[24:24 + 2048]
            st = struct.unpack_from("<HHHHI HH", u, 0)
            if st[0] == 0x0160:
                kinds["video"] += 1
                if vinfo is None and st[1] == 0x8001:
                    w, h = struct.unpack_from("<HH", u, 16)
                    mdec = u[32:40]
                    qscale, ver = struct.unpack_from("<HH", mdec, 4)
                    vinfo = dict(width=w, height=h, frame_sectors=st[3], mdec_version=ver, qscale=qscale)
            else:
                kinds["data"] += 1
        else:
            kinds["other"] += 1
    return dict(kinds=dict(kinds), video=vinfo, audio=ainfo, channels=sorted(chans)[:8])


def main():
    with psxiso.Disc(D1) as d1, psxiso.Disc(D2A) as a, psxiso.Disc(D2B) as b:
        for disc, tag, paths in ((d1, "D1", ["/DRIVER/NFMV/0/RENDER1.STR", "/DRIVER/NFMV/1/RENDER10.STR"]),
                                 (a, "D2d1", ["/DRIVER2/FMV/0/RENDER1.STR", "/DRIVER2/FMV/9/RENDER97.STR"]),
                                 (b, "D2d2", ["/DRIVER2/FMV/1/RENDER16.STR"])):
            for p in paths:
                try:
                    print(tag, p, probe(disc, p))
                except Exception as ex:  # keep going
                    print(tag, p, "ERR", ex)
        # SBN subtitle summary (format unknown on disc: print size + printable strings)
        for disc, p in ((a, "/DRIVER2/FMV/0/RENDER1.SBN"), (a, "/DRIVER2/FMV/9/RENDER97.SBN")):
            data = disc.get(p)
            strs = [s.decode("latin1") for s in data.split(b"\0") if len(s) > 4 and all(32 <= c < 127 for c in s)]
            print(p, len(data), "strings:", len(strs), "|", " / ".join(strs[:3])[:200])
            print("   head:", data[:32].hex())


if __name__ == "__main__":
    main()

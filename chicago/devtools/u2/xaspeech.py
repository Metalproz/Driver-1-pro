r"""C317 (Infrastructure #99): Driver 2's in-game cutscene speech (REDRIVER2 mc_snd.c xa_data / RequestXA, xaplay.c PlayXA):
PlayCutscene(n) of mission m plays channel `track` of XA\XABNK0<bank+1>.XA after `delay` game frames (HandleRequestedXA).
This extracts each entry's channel from the player's Driver 2 disc (XA ADPCM, decoded as the runtime's cdrom.c does) into
chicago/work/u2_xa_<m>_<cut>.bin: 'U2XA' magic, rate (Hz), channels, sectors, delay (game frames), coding byte, then per
sector the 18 x 128-byte ADPCM sound groups (2304 bytes; chicago/u2/u2_cutplay.c decodes them as the runtime's cdrom.c). Disc-derived: work / package only, never git.

Usage: python xaspeech.py [--list]      (--list: per entry sectors / seconds / coding, nothing written)"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
CHI = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, CHI)
WORK = os.path.join(CHI, "work")

# mc_snd.c xa_data: { delay, bank, track, mission, cutscene }
XA_DATA = [(16, 0, 0, 1, 0), (25, 0, 1, 2, 0), (30, 0, 2, 3, 0), (38, 0, 3, 4, 0), (16, 0, 4, 9, 0), (130, 0, 5, 10, 0),
           (90, 0, 6, 13, 0), (16, 0, 7, 14, 0), (640, 1, 0, 18, 1), (16, 1, 1, 22, 0), (450, 1, 2, 23, 0), (16, 1, 3, 25, 0),
           (16, 1, 4, 26, 0), (20, 1, 5, 27, 0), (40, 1, 6, 28, 0), (350, 1, 7, 29, 1), (16, 2, 0, 29, 0), (16, 2, 1, 30, 0),
           (150, 2, 2, 31, 0), (16, 2, 3, 32, 0), (16, 2, 4, 34, 0), (25, 2, 5, 35, 0), (16, 2, 6, 37, 0), (16, 2, 7, 39, 0),
           (750, 3, 0, 33, 1)]
K0 = (0, 60, 115, 98, 122)
K1 = (0, 0, -52, -55, -60)


def clamp(v):
    return -32768 if v < -32768 else 32767 if v > 32767 else v


def decode(data, stereo, hist):
    """one sector's 18 sound groups (cdrom.c xa_decode_sector_4bit_*); hist = [l0, l1, r0, r1] (updated)"""
    out = []
    for g in range(18):
        grp = data[g * 128:(g + 1) * 128]
        for blk in range(4):
            if stereo:
                hl, hr = grp[4 + blk * 2], grp[5 + blk * 2]
                sl, sr = max(0, 12 - (hl & 15)), max(0, 12 - (hr & 15))
                fl, fr = (hl >> 4) & 3, (hr >> 4) & 3
                for i in range(28):
                    b = grp[16 + blk + i * 4]
                    nl, nr = b & 15, b >> 4
                    nl -= 16 if nl >= 8 else 0
                    nr -= 16 if nr >= 8 else 0
                    a = clamp((nl << sl) + ((K0[fl] * hist[0] + K1[fl] * hist[1] + 32) >> 6))
                    c = clamp((nr << sr) + ((K0[fr] * hist[2] + K1[fr] * hist[3] + 32) >> 6))
                    hist[1], hist[0], hist[3], hist[2] = hist[0], a, hist[2], c
                    out += (a, c)
            else:
                for nib in range(2):
                    h = grp[4 + blk * 2 + nib]
                    sh, fi = max(0, 12 - (h & 15)), (h >> 4) & 3
                    for i in range(28):
                        b = grp[16 + blk + i * 4]
                        n = (b >> 4) if nib else (b & 15)
                        n -= 16 if n >= 8 else 0
                        a = clamp((n << sh) + ((K0[fi] * hist[0] + K1[fi] * hist[1] + 32) >> 6))
                        hist[1], hist[0] = hist[0], a
                        out.append(a)
    return out


def channel(disc, bank, track):
    """the sectors of channel `track` in XABNK0<bank+1>.XA (submode audio), up to its EOF / end of the file"""
    e = disc.entry("DRIVER2/XA/XABNK0%d.XA" % (bank + 1))
    lba, n = e["lba"], (e["size"] + 2047) // 2048
    secs = []
    for s in range(lba, lba + n + 64):
        raw = disc.sector(s)
        sub = raw[16:24]
        if sub[1] != track or not (sub[2] & 0x04):
            continue
        secs.append(raw)
        if sub[2] & 0x80:                                  # EOF: the channel's recording ends
            break
    return secs


def main():
    import inputs, psxiso
    lst = "--list" in sys.argv
    img = inputs.disc_path("d2_disc1", required=False) or inputs.disc_path("d2_disc2", required=False)
    if not img:
        print("no Driver 2 disc registered"); return 1
    total = 0
    with psxiso.Disc(img) as disc:
        for delay, bank, track, m, cut in XA_DATA:
            secs = channel(disc, bank, track)
            if not secs:
                print("M%d cut %d: bank %d track %d - no sectors" % (m, cut, bank, track)); continue
            coding = secs[0][16 + 3]
            stereo, rate = coding & 1, (37800 if ((coding >> 2) & 3) == 0 else 18900)
            frames_per = 2016 if stereo else 4032
            secs_n = len(secs)
            print("M%d cut %d: bank %d track %d delay %d: %d sectors, %s %d Hz, %.1f s" % (m, cut, bank, track, delay, secs_n,
                  "stereo" if stereo else "mono", rate, secs_n * frames_per / rate))
            if lst:
                continue
            out = os.path.join(WORK, "u2_xa_%d_%d.bin" % (m, cut))
            with open(out, "wb") as f:                     # the ADPCM sound groups as on the disc (the plugin decodes them)
                f.write(b"U2XA" + struct.pack("<5i", rate, 2 if stereo else 1, len(secs), delay, coding))
                for raw in secs:
                    f.write(raw[24:24 + 2304])
            total += os.path.getsize(out)
    if not lst:
        print("written %d bytes" % total)
    return 0


if __name__ == "__main__":
    sys.exit(main())

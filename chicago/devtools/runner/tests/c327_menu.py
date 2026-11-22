"""C327 (Infrastructure #103, user 11.11. probe 47): PRO is part of the menu picture's texture - prove it frame by frame.

GP0 ring, every frame in sequence order (gpu_frame_dump, entries in seq order), a state machine over the picture's VRAM:
  * an A0 (CPU -> VRAM) upload touching the picture's texture (x 320..383 / 448..463 halfwords, y 0..255) or its CLUT rows
    (960, 256 / 257) by the GAME (FRONTEND / loading screen) = 'unpatched'; ours (the plugin's c327_patch: 64 x 256 at
    (320, 0), 16 x 256 at (448, 0), 16 x 1 CLUTs) = 'patched' once both pages are ours
  * a picture quad (op 0x2C..0x2F, CLUT 0x403C / 0x407C) drawn while 'unpatched' = a frame with the DRIVER logo but no PRO
  * PRO without the logo cannot happen (PRO lives only in the picture's texels); the C308 SPRT (CLUT 0x783A) must not appear
Covers: boot, every main-menu row (cross / triangle) incl. Take a Ride's Day / Night screen, the idle attract demo and back,
a level (Take a Ride Miami) and back. Every frame of the session is scanned (a gap in the ring is reported).
Run (devtools): python -m runner run c327_menu --build build-infra103 --copy infra103 --port 4450"""
import os, struct, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import c308_stamp as C  # noqa: E402

ENV = dict(C.ENV); ENV["CHI_C327"] = os.environ.get("CHI_C327", "1")
SESSION = dict(C.SESSION, env=ENV)
PIC_CLUTS = (0x403C, 0x407C)
COMPS = [(320, 0, 64, 128), (320, 128, 64, 128), (448, 0, 16, 256), (960, 256, 8, 1), (968, 256, 8, 1), (960, 257, 8, 1), (968, 257, 8, 1)]
OURS = set(COMPS)   # the plugin's c327_patch upload shapes (the game uploads 64 x 256 pages and 16 x 1 CLUTs)


class Scan:
    def __init__(self, s):
        self.s, self.last, self.state, self.writer = s, None, "unknown", {}
        self.n_frames = self.logo_frames = self.bad = self.gaps = self.sprt = self.unknown = self.windows = 0
        self.bad_frames, self.events = [], []

    def touches(self, x, y, w, h):
        pic = any(x < px + pw and x + w > px and y < 256 and y + h > 0 for px, pw in ((320, 64), (448, 16)))
        clut = (y <= 257 and y + h > 256 and x < 976 and x + w > 960)
        return pic or clut

    def frame(self, f):
        try:
            r = self.s.d.cmd("gpu_frame_dump", frame=int(f), count=65536)
        except Exception:
            return False
        ents = r.get("entries", [])
        if not ents:
            return False
        logo = False
        for e in sorted(ents, key=lambda e: e["seq"]):
            op, w = C._ints(e)
            if op == 0xA0 and len(w) >= 3:
                x, y, ww, hh = w[1] & 0xFFFF, w[1] >> 16, w[2] & 0xFFFF, w[2] >> 16
                if not self.touches(x, y, ww, hh):
                    continue
                key = (x, y, ww, hh)
                mine = key in OURS
                for c in COMPS:
                    cx, cy, cw, ch = c
                    if x < cx + cw and x + ww > cx and y < cy + ch and y + hh > cy:
                        self.writer[c] = "ours" if (mine and key == c) else "game"
                self.state = "patched" if all(self.writer.get(c) == "ours" for c in COMPS) else                     ("unknown" if any(c not in self.writer for c in COMPS) else "unpatched")
                self.events.append("f%d A0 %s %s -> %s" % (f, key, "ours" if mine else "game", self.state))
            elif 0x2C <= op <= 0x2F and len(w) >= 9 and (w[2] >> 16) in PIC_CLUTS:
                logo = True
                if self.state == "unknown":
                    self.unknown += 1
                elif self.state != "patched":
                    self.bad += 1
                    if len(self.bad_frames) < 20: self.bad_frames.append((f, self.state))
            elif op == 0x64 and len(w) >= 4 and (w[2] >> 16) == C.STAMP_CLUT:
                self.sprt += 1
        self.n_frames += 1
        self.logo_frames += logo
        return True

    def vram_state(self):
        """patched = the picture's CLUT row 256 holds the stamp's three reds (only c327_patch writes them there)"""
        hx = self.s.d.cmd("vram_peek", x=960, y=256, w=16, h=2)["hex"]
        px = struct.unpack(">32H", bytes.fromhex(hx))
        reds = {0x0C72, 0x0C97, 0x14DA}
        return "patched" if reds <= {v & 0x7FFF for v in px[:16]} and reds <= {v & 0x7FFF for v in px[16:]} else "unpatched"

    def begin(self):
        st = self.s.d.cmd("gpu_ring_stats")
        self.f0 = int(st["newest_frame"])
        self.state = self.vram_state()
        self.writer = {c: ("ours" if self.state == "patched" else "game") for c in COMPS}

    def upto(self, what):
        st = self.s.d.cmd("gpu_ring_stats")
        oldest, newest = int(st["oldest_frame"]), int(st["newest_frame"])
        start = max(self.f0, oldest)
        if start > self.f0:
            self.gaps += start - self.f0
        ev0, b0, l0 = len(self.events), self.bad, self.logo_frames
        for k, f in enumerate(range(start, newest)):    # the newest frame may still be filling
            if k % 100 == 0:
                C.no_demo(self.s)
            self.frame(f)
        self.windows += 1
        self.s.record("scan " + what, detail="window %d..%d (%d frames): logo %d, logo without PRO %d | totals: frames %d, logo %d, bad %d %s, SPRT %d, gap %d, end state %s | %s" % (
            start, newest - 1, newest - start, self.logo_frames - l0, self.bad - b0, self.n_frames, self.logo_frames, self.bad,
            self.bad_frames[:6], self.sprt, self.gaps, self.state, " ; ".join(self.events[ev0:ev0 + 8])))

def run(s):
    sc = Scan(s)
    C.wait_menu_loop(s)
    st = s.d.cmd("gpu_ring_stats"); sc.f0 = int(st["oldest_frame"]); sc.state = "unknown"
    time.sleep(0.5)
    sc.upto("boot (whole ring from its oldest frame)")
    s.screenshot("main_menu")
    def step(what, fn, settle=1.0):
        C.no_demo(s); sc.begin(); fn(); time.sleep(settle); sc.upto(what)
    for r in (range(8) if os.environ.get("MODE", "all") == "all" else ()):
        step("to row %d" % r, lambda: s.main_to(r))
        step("into " + C.ROWS[r], lambda: s.fe_press("cross"))
        if r == 5:
            step("Day / Night", lambda: s.fe_press("cross"))
            s.screenshot("daynight")
            step("back to the city list", lambda: s.fe_press("triangle"))
        step("back from " + C.ROWS[r], lambda: s.fe_press("triangle"))
        if s.word(C.CH_SCREEN) != 1:
            step("back (2)", lambda: s.fe_press("triangle"))
    def demo():
        s.d.cmd("write_ram", addr="0x801CDE68", val=0xD0); s.d.cmd("write_ram", addr="0x801CDE69", val=0x05)
        s.wait_for(lambda: s.word(C.DEMO) == 1, 30, "attract demo started")
    sc.begin(); demo(); time.sleep(1.0); sc.upto("into the demo")
    sc.begin(); s.press("start", gap=0.0); s.wait_for(lambda: s.word(C.DEMO) == 0, 30, "demo ended"); C.wait_menu_loop(s, 60); time.sleep(0.5)
    sc.upto("back from the demo")
    s.screenshot("after_demo")
    C.no_demo(s)
    s.menu("take_a_ride/miami")
    s.wait_game_start("Miami", 90); time.sleep(2.0)
    time.sleep(6.0)
    s.press("start", gap=1.5)
    s.screenshot("paused")
    for _ in range(7): s.press("down", gap=0.4)
    s.press("cross", gap=1.0); s.press("left", gap=0.4)
    s.screenshot("are_you_sure")
    sc.begin(); s.press("cross", gap=1.0)
    s.wait_for(s.in_frontend, 60, "back in the frontend")
    C.wait_menu_loop(s, 90); time.sleep(0.5); sc.upto("back from Miami (level -> loading screen -> menu)")
    s.screenshot("after_level")
    s.check("C327 every frame that draws the menu picture draws PRO (patched texture)", sc.bad == 0 and sc.logo_frames > 100,
            "%d frames scanned in %d windows, %d with the picture, %d without PRO %s" % (sc.n_frames, sc.windows, sc.logo_frames, sc.bad, sc.bad_frames[:10]))
    s.check("C327 no separate stamp prim", sc.sprt == 0, "%d SPRT" % sc.sprt)
    s.check("C327 no ring gap inside a window", sc.gaps == 0, "%d frames lost" % sc.gaps)

"""c261_lanes.py - C261 (Infrastructure #69, 08.11.): Driver 2's traffic road data, offline, for checks of our D2 cities.

Library (import with CHI_CITY set before the first chicago import, or call lanes_for(city)):
  R = D2Lanes(city)                 the city's Driver 2 straights / curves / junctions + its surface (d2surface.Surface)
  R.road_in_cell(x, z)              REDRIVER2 dr2roads.c RoadInCell + FindRoadInBSP (the surface id Driver 2's PingIn uses,
                                    -1 none); depends on the 1024-cell only (FindRoadInBSP returns the cell's first road plane)
  R.surface_ids(x, z)               every level's surface id at the point (sdGetCell walk, all levels)
  R.classify(x, z)                  'lane' (on a straight / curve with an AI lane, or a junction joined to one), 'noai'
                                    (a road Driver 2 never sends traffic on: no AI lane), 'off' (no road surface)
  R.ai_dist(x, z)                   distance (D2 units) to the nearest AI driving-lane centre line (straights + curves)
  R.d1_to_d2(x, z) / d2_to_d1(...)  Driver 1 <-> Driver 2 world (worldscale of the city)
CLI:
  python c261_lanes.py offline CITY [CONVERTED_LEV] [--point D1X,D1Z ...]   inventory: D2 road classes, our geometric
        RoadInCell (c129 core) vs Driver 2's, the Driver 1 road map of CONVERTED_LEV vs Driver 2's lanes; sheet PNG
  python c261_lanes.py check CITY TRACE.csv [--out PNG]   runner trace (t, slot, kind, x, z: D1 units; kind spawn / pos)
        -> spawn + route classes and a heat map sheet
"""
from __future__ import annotations

import math
import os
import struct
import sys
from collections import Counter, defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
CHI = os.path.dirname(HERE)
sys.path.insert(0, CHI)

CITY_NAMES = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "lasvegas": "VEGAS", "rio": "RIO"}


def _recs(data, size, fmt):
    n, = struct.unpack_from("<i", data, 0)
    return [struct.unpack_from(fmt, data, 4 + i * size) for i in range(n)]


class D2Lanes:
    def __init__(self, city: str, lev_path: str | None = None):
        os.environ["CHI_CITY"] = CITY_NAMES.get(city.lower(), city.upper())
        import importlib
        import cityprofile
        importlib.reload(cityprofile)
        import worldscale
        importlib.reload(worldscale)
        import inputs
        import d2surface
        from levfile import Lev
        self.ws = worldscale
        self.city = os.environ["CHI_CITY"]
        path = lev_path or inputs.path(cityprofile.P.lev_day)
        lev = Lev.parse(open(path, "rb").read())
        L = {l.type: l.data for sec in (lev.loadtime, lev.inmem) for l in sec.lumps}
        # straights: Midx, Midz, length, bing, angle, Conn[4], NumLanes, LaneDirs, AILanes, packing
        self.ST = [dict(x=r[0], z=r[1], len=r[2], ang=r[4], conn=r[5:9], nl=r[9], ld=r[10], ai=r[11]) for r in _recs(L[40], 28, "<iiHhh4hBBBB")]
        # curves: Midx, Midz, start, end, Conn[4], gradient, height, NumLanes, LaneDirs, inside, AILanes
        self.CV = [dict(x=r[0], z=r[1], start=r[2], end=r[3], conn=r[4:8], nl=r[10] & 0xFF, ld=r[11] & 0xFF, inside=r[12],
                        ai=r[13] & 0xFF) for r in _recs(L[41], 28, "<iihh4hhhBBbB")]
        self.JN = [dict(exits=r[0:4], flags=r[4]) for r in _recs(L[43], 12, "<4hI")]
        self.S = d2surface.Surface(path)
        self._ric = {}
        # junctions joined to a road with an AI lane
        self.j_ai = set()
        for kind, lst in (("S", self.ST), ("C", self.CV)):
            for i, r in enumerate(lst):
                if self.has_ai(r):
                    for c in r["conn"]:
                        if c != -1 and (c & 0xE000) == 0x2000:
                            self.j_ai.add(c & 0x1FFF)

    # --- Driver 2 road macros (civ_ai.h / compat.h) -----------------------------------------------------------------
    @staticmethod
    def lanes_count(r):
        return r["nl"] & 15

    @staticmethod
    def is_ai_lane(r, lane):
        return (r["ai"] >> (lane // 2)) & 1

    @staticmethod
    def parking(r, lane):
        w = (r["nl"] & 15) * 2
        return (r["nl"] & 0x40 and lane == 0) or (r["nl"] & 0x80 and lane == w - 1)

    def has_ai(self, r):
        w = self.lanes_count(r) * 2
        return any(self.is_ai_lane(r, l) and not self.parking(r, l) for l in range(w))

    def has_park(self, r):
        w = self.lanes_count(r) * 2
        return any(self.parking(r, l) for l in range(w))

    def road(self, sid):
        if sid < 0:
            return None
        if sid & 0xE000 == 0 and sid < len(self.ST):
            return self.ST[sid]
        if sid & 0xE000 == 0x4000 and (sid & 0x1FFF) < len(self.CV):
            return self.CV[sid & 0x1FFF]
        return None

    # --- dr2roads.c RoadInCell ---------------------------------------------------------------------------------------
    def _find_road_in_bsp(self, buf, node_index, depth=0):
        no, = struct.unpack_from("<h", buf, 6)
        p = (no & 0xFFFF) + 4 * node_index
        guard = 0
        while guard < 256 and depth < 64:
            guard += 1
            if p < 0 or p + 4 > len(buf):
                return None
            v, = struct.unpack_from("<i", buf, p)
            if v > -1:
                if v == 0x7FFF:
                    return None
                pl = self.S._plane(buf, v)
                if pl is None:
                    return None
                return pl if (pl[0] & 0xFFFF) >= 32 and pl[0] >= 32 else None
            # node: left subtree = node + 1, then node += offset
            off = (v >> 23) & 0xFF
            if off & 0x80:
                off -= 0x100
            r = self._find_road_in_bsp_at(buf, p + 4, depth + 1)
            if r is not None:
                return r
            p += 4 * off
        return None

    def _find_road_in_bsp_at(self, buf, p, depth):
        no, = struct.unpack_from("<h", buf, 6)
        return self._find_road_in_bsp(buf, (p - (no & 0xFFFF)) // 4, depth)

    def road_in_cell(self, x, z):
        cx, cz = (x - 512) >> 10, (z - 512) >> 10
        key = (cx, cz)
        if key in self._ric:
            return self._ric[key]
        r = self._road_in_cell(x, z)
        self._ric[key] = r
        return r

    def _road_in_cell(self, x, z):
        buf = self.S._buffer(x, z)
        if buf is None:
            return -1
        planes_lo, = struct.unpack_from("<h", buf, 4)
        idx = 4 + ((((x - 512) >> 10) & 63) + (((z - 512) >> 10) & 63) * 64)
        e, = struct.unpack_from("<h", buf, 2 * idx)
        if e == -1:
            return -1
        e16 = e & 0xFFFF
        plane = None
        if e16 & 0x8000:
            more = (e16 & 0x6000) == 0x2000
            if more:
                p = (planes_lo & 0xFFFF) + 2 * ((e16 & 0x1FFF) + 1)     # &bspData[(e & 0x1fff) + 1]
            else:
                p = 2 * idx
            for _ in range(32):
                if p + 2 > len(buf):
                    return -1
                if more and struct.unpack_from("<H", buf, p - 2)[0] == 0x8000:
                    more = False
                c, = struct.unpack_from("<H", buf, p)
                if c & 0x4000:
                    plane = self._find_road_in_bsp(buf, c & 0x3FFF)
                    if plane is not None:
                        break
                else:
                    pl = self.S._plane(buf, c)
                    if pl is not None and pl[0] >= 32:
                        plane = pl
                        break
                p += 4
            else:
                return -1
        elif not (e16 & 0xE000):
            plane = self.S._plane(buf, e16)
        if plane is None or plane[0] < 32:
            return -1
        return plane[0] - 32

    # --- sdGetCell surfaces (every level) ----------------------------------------------------------------------------
    def surface_ids(self, x, z):
        buf = self.S._buffer(x, z)
        if buf is None:
            return []
        cx, cy = (x - 512) & 1023, (z - 512) & 1023
        e, = struct.unpack_from("<h", buf, 8 + 2 * ((((x - 512) >> 10) & 63) + (((z - 512) >> 10) & 63) * 64))
        if e == -1:
            return []
        entries = []
        if (e & 0x6000) == 0x2000:
            lo, = struct.unpack_from("<h", buf, 4)
            p = (lo & 0xFFFF) + 2 * (e & 0x1FFF)
            for _ in range(16):
                if p + 4 > len(buf):
                    break
                thr, ent = struct.unpack_from("<hh", buf, p)
                entries.append(ent)
                if thr == -0x8000:
                    break
                p += 4
        else:
            entries = [e]
        out = []
        for ent in entries:
            seen = 0
            while ent & 0x4000 and seen < 8:
                ent2, _ = self.S._bsp(buf, ent & 0x3FFF, cx, cy)
                ent = -1 if ent2 == 0x7FFF else ent2
                seen += 1
            if ent < 0:
                continue
            pl = self.S._plane(buf, ent)
            if pl is not None and pl[0] >= 32:
                out.append(pl[0] - 32)
        return out

    def classify(self, x, z):
        best = "off"
        for sid in self.surface_ids(x, z):
            if sid & 0xE000 == 0x2000:
                if (sid & 0x1FFF) in self.j_ai:
                    return "lane"
                best = "noai"
                continue
            r = self.road(sid)
            if r is None:
                continue
            if self.has_ai(r):
                return "lane"
            best = "noai"
        if best == "off" and self.ai_dist(x, z) <= 768:      # surface seams / kerbs right beside an AI lane
            return "lane"
        return best

    # --- geometry --------------------------------------------------------------------------------------------------
    def _grid(self):
        if hasattr(self, "_g"):
            return self._g
        g = defaultdict(list)
        for i, s in enumerate(self.ST):
            if not self.has_ai(s):
                continue
            a = s["ang"] * 2 * math.pi / 4096
            dx, dz = math.sin(a) * s["len"] / 2, math.cos(a) * s["len"] / 2
            x0, x1 = sorted((s["x"] - dx, s["x"] + dx))
            z0, z1 = sorted((s["z"] - dz, s["z"] + dz))
            w = (s["nl"] & 15) * 512 + 1024
            for gx in range(int(x0 - w) >> 13, (int(x1 + w) >> 13) + 1):
                for gz in range(int(z0 - w) >> 13, (int(z1 + w) >> 13) + 1):
                    g[(gx, gz)].append(("S", i))
        for i, c in enumerate(self.CV):
            if not self.has_ai(c):
                continue
            r = (c["inside"] + (c["nl"] & 15)) * 1024 + 1024
            for gx in range(int(c["x"] - r) >> 13, (int(c["x"] + r) >> 13) + 1):
                for gz in range(int(c["z"] - r) >> 13, (int(c["z"] + r) >> 13) + 1):
                    g[(gx, gz)].append(("C", i))
        self._g = g
        return g

    def ai_dist(self, x, z):
        """distance to the nearest AI driving lane centre line (straight / curve), capped at 1e9"""
        best = 1e9
        for kind, i in self._grid().get((int(x) >> 13, int(z) >> 13), ()):
            if kind == "S":
                s = self.ST[i]
                a = s["ang"] * 2 * math.pi / 4096
                sn, cs = math.sin(a), math.cos(a)
                dx, dz = x - s["x"], z - s["z"]
                along = dx * sn + dz * cs
                side = dx * cs - dz * sn
                along_c = max(-s["len"] / 2, min(s["len"] / 2, along))
                w = (s["nl"] & 15) * 2
                for l in range(w):
                    if not self.is_ai_lane(s, l) or self.parking(s, l):
                        continue
                    shift = (s["nl"] & 15) * 512 - (l * 512 + 256)
                    d = math.hypot(along - along_c, side - shift)
                    best = min(best, d)
            else:
                c = self.CV[i]
                dx, dz = x - c["x"], z - c["z"]
                r = math.hypot(dx, dz)
                ang = math.atan2(dx, dz) * 4096 / (2 * math.pi)
                span = (c["end"] - c["start"]) & 4095
                t = (int(ang) - c["start"]) & 4095
                w = (c["nl"] & 15) * 2
                for l in range(w):
                    if not self.is_ai_lane(c, l) or self.parking(c, l):
                        continue
                    rr = c["inside"] * 1024 + l * 512 + 256
                    if t <= span:
                        d = abs(r - rr)
                    else:
                        d = 1e9
                        for e in (c["start"], c["end"]):
                            ea = e * 2 * math.pi / 4096
                            d = min(d, math.hypot(x - (c["x"] + rr * math.sin(ea)), z - (c["z"] + rr * math.cos(ea))))
                    best = min(best, d)
        return best

    def d1_to_d2(self, x, z):
        return self.ws.to_d2(int(x), int(z))

    def d2_to_d1(self, x, z):
        return self.ws.to_d1(int(x), int(z))

    def bounds(self):
        xs = [s["x"] for s in self.ST] + [c["x"] for c in self.CV]
        zs = [s["z"] for s in self.ST] + [c["z"] for c in self.CV]
        return min(xs) - 8192, max(xs) + 8192, min(zs) - 8192, max(zs) + 8192

    # --- c129 core's geometric RoadInCell (d2civ_ctrl.cpp c129_road_in_cell, the version before C261) ----------------
    def geo_road_in_cell(self, x, z):
        for i, s in enumerate(self.ST):
            dx, dz = x - s["x"], z - s["z"]
            half, w = s["len"] // 2, (s["nl"] & 15) * 512
            if abs(dx) > half + w or abs(dz) > half + w:
                continue
            a = s["ang"] * 2 * math.pi / 4096
            along = dx * math.sin(a) + dz * math.cos(a)
            side = dx * math.cos(a) - dz * math.sin(a)
            if abs(along) <= half and abs(side) <= w:
                return i
        for i, c in enumerate(self.CV):
            dx, dz = x - c["x"], z - c["z"]
            r0, r1 = c["inside"] * 1024, (c["inside"] + (c["nl"] & 15)) * 1024
            if abs(dx) > r1 or abs(dz) > r1:
                continue
            r = math.hypot(dx, dz)
            if r < r0 or r > r1:
                continue
            ang = int(math.atan2(dx, dz) * 4096 / (2 * math.pi))
            if ((ang - c["start"]) & 4095) <= ((c["end"] - c["start"]) & 4095):
                return 0x4000 | i
        return -1


# ---------------------------------------------------------------------------------------------------------------------
def d1_roadmap(conv_path):
    """Driver 1 road map of a converted level: {(col, row): value}, and the grid size (rw, rh)"""
    from d1cells import extract
    lev, hdr, sp, st, regs = extract(conv_path)
    RZ = hdr.regions_down
    rid = {}
    for r in regs:
        for i in range(min(3600, len(r.road_ids))):
            v = r.road_ids[i]
            if v == 0xFFFF:
                continue
            rid[(r.rx * 60 + i % 60, (RZ - 1 - r.rz) * 60 + i // 60)] = v
    return rid, hdr.cells_across * 2, hdr.cells_down * 2


def d1_cell_centre(col, row, rw, rh):
    return (col + 0.5) * 1500 - (rw + 1) * 750, rh * 750 + 750 - (row + 0.5) * 1500


def offline(city, conv=None, points=()):
    R = D2Lanes(city)
    x0, x1, z0, z1 = R.bounds()
    out = []
    pr = out.append
    nai = sum(1 for s in R.ST if R.has_ai(s))
    diag = sum(1 for s in R.ST if R.has_ai(s) and min(s["ang"] % 1024, 1024 - s["ang"] % 1024) > 8)
    pr("%s: straights %d (AI %d, diagonal AI %d, no AI %d), curves %d (AI %d), junctions %d (joined to AI %d)" % (
        R.city, len(R.ST), nai, diag, len(R.ST) - nai, len(R.CV), sum(1 for c in R.CV if R.has_ai(c)), len(R.JN), len(R.j_ai)))
    # RoadInCell per 1024 cell (its answer depends only on the cell)
    ric = Counter()
    ric_road = {}
    geo_cmp = Counter()
    used = set()
    for cz in range((z0 - 512) >> 10, ((z1 - 512) >> 10) + 1):
        for cx in range((x0 - 512) >> 10, ((x1 - 512) >> 10) + 1):
            x, z = cx * 1024 + 1024, cz * 1024 + 1024          # cell centre (+512 bias of RoadInCell)
            sid = R.road_in_cell(x, z)
            r = R.road(sid)
            if sid < 0:
                k = "none"
            elif sid & 0xE000 == 0x2000:
                k = "junction"
            elif r is None:
                k = "?"
            elif R.has_ai(r):
                k = "AI"
                used.add(sid)
            elif R.has_park(r):
                k = "parking only"
            else:
                k = "no AI lane"
            ric[k] += 1
            ric_road[(cx, cz)] = k
            if k in ("AI", "none", "no AI lane", "junction", "parking only"):
                g = R.geo_road_in_cell(x, z)
                gr = R.road(g)
                gk = "AI" if gr is not None and R.has_ai(gr) else ("road" if gr is not None else "none")
                # PingIn reaches InitCar only for AI / parking straights and curves
                geo_cmp[(k, gk)] += 1
    pr("D2 RoadInCell per 1024 cell: %s" % dict(ric))
    ai_roads = {("S", i) for i, s in enumerate(R.ST) if R.has_ai(s)} | {("C", i) for i, c in enumerate(R.CV) if R.has_ai(c)}
    used_k = {("C", s & 0x1FFF) if s & 0x4000 else ("S", s) for s in used}
    pr("AI roads Driver 2's PingIn can reach (RoadInCell finds them in some cell): %d of %d" % (len(used_k & ai_roads), len(ai_roads)))
    pr("geometric (c129 core before C261) vs Driver 2 RoadInCell per cell (D2 class, geo class): %s" % dict(sorted(geo_cmp.items(), key=lambda kv: -kv[1])))
    bad_geo = geo_cmp[("none", "AI")] + geo_cmp[("no AI lane", "AI")] + geo_cmp[("junction", "AI")]
    pr("  cells where the c129 core pings in but Driver 2 does not: %d; Driver 2 pings in but c129 does not: %d" % (
        bad_geo, geo_cmp[("AI", "none")] + geo_cmp[("AI", "road")]))
    d1 = None
    if conv:
        rid, rw, rh = d1_roadmap(conv)
        cls = Counter()
        offs = []
        for (col, row), v in rid.items():
            if v & 0x4000 and v != 0xFFFF and v & 0x8000 == 0:
                kind = "junction box"
            elif v < 0x4000:
                kind = "road"
            else:
                continue
            x, z = d1_cell_centre(col, row, rw, rh)
            dx2, dz2 = R.d1_to_d2(x, z)
            c = R.classify(dx2, dz2)
            d = R.ai_dist(dx2, dz2)
            c2 = c if c != "lane" else ("lane" if d <= 1536 or kind == "junction box" else "lane (far from a lane centre)")
            cls[(kind, c2)] += 1
            if c2 != "lane":
                offs.append((dx2, dz2, c2))
        pr("Driver 1 road map (%s): cells (D1 kind, Driver 2 class at the cell centre): %s" % (
            os.path.basename(conv), dict(sorted(cls.items(), key=lambda kv: -kv[1]))))
        n = sum(cls.values())
        off = sum(v for (k, c), v in cls.items() if c != "lane")
        pr("  off Driver 2's AI lanes: %d of %d road-map cells (%.1f %%)" % (off, n, 100.0 * off / max(1, n)))
        # Driver 2 AI lane cells (1024) without a Driver 1 road cell within 1 cell
        d1set = set(rid)
        miss = 0
        tot = 0
        for (cx, cz), k in ric_road.items():
            if k != "AI":
                continue
            tot += 1
            x, z = R.d2_to_d1(cx * 1024 + 1024, cz * 1024 + 1024)
            col = int(math.floor((x + (rw + 1) * 750) / 1500.0))
            row = int(math.floor((rh * 750 + 750 - z) / 1500.0))
            if not any((col + a, row + b) in d1set for a in (-1, 0, 1) for b in (-1, 0, 1)):
                miss += 1
        pr("  Driver 2 AI-lane cells with no Driver 1 road cell within one cell: %d of %d (%.1f %%)" % (miss, tot, 100.0 * miss / max(1, tot)))
        d1 = (rid, rw, rh, offs)
    for p in points:
        x, z = p
        dx2, dz2 = R.d1_to_d2(x, z)
        pr("point D1 (%d, %d) = D2 (%d, %d): class %s, surfaces %s, RoadInCell %d, AI-lane distance %.0f" % (
            x, z, dx2, dz2, R.classify(dx2, dz2), [hex(s) for s in R.surface_ids(dx2, dz2)], R.road_in_cell(dx2, dz2), R.ai_dist(dx2, dz2)))
    return R, ric_road, d1, out


def sheet(R, ric_road, d1, path, points=(), heat=None, spawns=None, title=""):
    from PIL import Image, ImageDraw
    x0, x1, z0, z1 = R.bounds()
    S = 2048.0 / max(x1 - x0, z1 - z0)
    W, H = int((x1 - x0) * S) + 1, int((z1 - z0) * S) + 1
    im = Image.new("RGB", (W, H), (16, 16, 16))
    dr = ImageDraw.Draw(im)

    def P(x, z):
        return (x - x0) * S, (z1 - z) * S

    col = {"AI": (90, 90, 90), "parking only": (60, 60, 90), "no AI lane": (110, 70, 20), "junction": (70, 70, 70)}
    for (cx, cz), k in ric_road.items():
        if k in col:
            a = P(cx * 1024 + 512, cz * 1024 + 512 + 1024)
            dr.rectangle([a[0], a[1], a[0] + 1024 * S, a[1] + 1024 * S], fill=col[k])
    if d1:
        for x, z, c in d1[3]:
            a = P(x, z)
            dr.rectangle([a[0] - 1, a[1] - 1, a[0] + 1, a[1] + 1], fill=(230, 40, 40) if c == "off" else (240, 160, 30))
    if heat:
        mx = max(heat.values()) if heat else 1
        for (hx, hz, k), n in heat.items():
            a = P(hx * 1024 + 512, hz * 1024 + 512)
            v = int(80 + 175 * min(1.0, math.log1p(n) / math.log1p(mx)))
            dr.rectangle([a[0] - 1, a[1] - 1, a[0] + 1, a[1] + 1], fill=(40, v, 40) if k == "lane" else (v, 40, 200))
    if spawns:
        for x, z, k in spawns:
            a = P(x, z)
            c = (60, 220, 255) if k == "lane" else (255, 40, 255)
            dr.ellipse([a[0] - 3, a[1] - 3, a[0] + 3, a[1] + 3], outline=c)
    for x, z in points:
        a = P(*R.d1_to_d2(x, z))
        dr.ellipse([a[0] - 8, a[1] - 8, a[0] + 8, a[1] + 8], outline=(255, 255, 0), width=2)
    dr.text((8, 8), title or R.city, fill=(255, 255, 255))
    im.save(path)
    return path


def check(city, trace, png=None):
    """runner trace -> spawn / route classes (D2 lanes) + heat map. Rows: t, slot, kind (spawn | pos), x, z, model, state"""
    import csv
    R = D2Lanes(city)
    sp, pos = Counter(), Counter()
    spawns, heat, bad = [], Counter(), []
    with open(trace) as f:
        for row in csv.DictReader(f):
            x, z = R.d1_to_d2(float(row["x"]), float(row["z"]))
            c = R.classify(x, z)
            key = "%s/%s" % (row.get("who", "?"), c)
            if row["kind"] == "spawn":
                sp[key] += 1
                spawns.append((x, z, c))
                if c != "lane":
                    bad.append((row["t"], row["slot"], row.get("who"), row.get("model"), int(x), int(z), c))
            else:
                pos[key] += 1
                heat[(x >> 10, z >> 10, c)] += 1
    lines = ["%s spawns (who/class): %s" % (R.city, dict(sorted(sp.items()))),
             "%s positions (who/class): %s" % (R.city, dict(sorted(pos.items())))]
    if bad:
        lines.append("off-lane spawns (t, slot, who, model, D2 x, z, class): %s" % bad[:12])
    if png:
        x0, x1, z0, z1 = R.bounds()
        ric = {}
        for cz in range((z0 - 512) >> 10, ((z1 - 512) >> 10) + 1):
            for cx in range((x0 - 512) >> 10, ((x1 - 512) >> 10) + 1):
                sid = R.road_in_cell(cx * 1024 + 1024, cz * 1024 + 1024)
                r = R.road(sid)
                ric[(cx, cz)] = "AI" if r is not None and R.has_ai(r) else ("junction" if sid >= 0 and sid & 0xE000 == 0x2000 else
                                                                             ("no AI lane" if r is not None else "none"))
        sheet(R, ric, None, png, heat=heat, spawns=spawns, title="%s: traffic positions (green on a D2 lane, purple off), spawns (cyan / magenta)" % R.city)
    return sp, pos, bad, lines


def main(argv):
    if argv[0] == "offline":
        city = argv[1]
        conv = argv[2] if len(argv) > 2 and not argv[2].startswith("--") else None
        pts = []
        if "--point" in argv:
            for v in argv[argv.index("--point") + 1:]:
                if v.startswith("--"):
                    break
                a, b = v.split(",")
                pts.append((int(a), int(b)))
        R, ric, d1, out = offline(city, conv, pts)
        print("\n".join(out))
        png = os.path.join(os.environ.get("C261_OUT", "."), "c261_%s_offline.png" % city.lower())
        sheet(R, ric, d1, png, points=pts, title="%s: D2 AI lanes (grey), no-AI roads (brown), D1 road cells off D2 lanes (red / orange)" % R.city)
        print("sheet:", png)
    elif argv[0] == "check":
        png = argv[argv.index("--out") + 1] if "--out" in argv else None
        sp, pos, bad, lines = check(argv[1], argv[2], png)
        print("\n".join(lines))


if __name__ == "__main__":
    main(sys.argv[1:])

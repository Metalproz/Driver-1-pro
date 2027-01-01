/* C876 RETURN TO FAULTS (Infrastructure #371; r1 13.12., r2 14.12. = the exact consequence of the user's Driver 2 GameShark code
 * 'Region -20000 HEX, press L1'). A GameShark glitch, not a Driver 2 feature (beyond Driver 2 by the user's wish). Cheat word SPD2
 * 0x800933CC bit 0x8000; the menu row exists only with CHI_C876=1 (runtime, default OFF). Off = nothing written anywhere.
 *
 * THE CODE (Driver 2 USA v1.1 SLUS_011.61, decode devtest/infra371/c876; real states devtest/i879/snapshots 001-009): every frame
 * while L1 is held it takes the RoadMapDataRegions[] buffer of current_region (loaded, header type 2) and writes d = 0xBFFE0000
 * into every sdPlane with b = 0x4000 and d = 0. sdHeightOnPlane (0x80012EF0) reads that value as a DIRECT height d ^ 0x40000000
 * = -0x20000: the ground goes DOWN by 131072 = 2 x 65536. (The r1 header here said 0xFFFE0000 / 'raised': a wrong decode.)
 *  - one region, height-0 flat planes only, any surface type; kerbs (+17), slopes, decks stay (region 136: 23 of 130 planes);
 *  - d is no longer 0 afterwards: holding L1 changes nothing more; the planes STAY down after the release until the region is read
 *    from the CD again (its barrel slot went to another region) or the level restarts;
 *  - physics is 32 bit: a surface only counts 1..799 above a body point; a wheel with the ground > 800 above takes compression 12
 *    (wheelforces.c), so the car keeps grip and sinks ~20 units a step where no lowered ground lies below (states 008 / 009);
 *  - drawing keeps 16 bits of (object - camera), so the city is drawn again every 65536 units: the car passes one copy and lands
 *    in the second. Building collision tests the 32-bit height: nothing down there collides.
 *
 * OURS: the same rule in all 8 cities. Driver 2 cities: the C37 host asset holds Driver 2's own per-region blocks (same planes);
 * the 4 barrel slots follow Driver 2's CheckUnpackNewRegions (map.c). Driver 1 cities: Driver 1 has the same slots
 * (regions_unpacked 0x800A8024, 60 x 60 road-map cells); its cell heights are 16 bit, so the drop is answered in the two ground
 * queries instead of stored (beyond Driver 2): a flat answer of exactly height 0 in a faulted region = 131072 lower.
 * Two deviations: the drop is 131072 OUR units (Driver 2's would be 173016 at the x 1.32 city scale: the picture would not line
 * up), and the water Game Over / drowning / water damage stay off for the player once he fell through the faults (user).
 * Driver 1's StepOneCar has no 799 limit (it lifts a car onto any ground above, C387): while faults exist a StepOneCar point with
 * its surface >= 800 (Driver 2 units) above gets a ground just under the body point / 12 units of wheel compression.
 * State = frame-stamped log (rewind / replay / restart identical). Host-only (M8: the same plane writes on the spooled blocks). */
#define C876_BIT   0x8000u
#define C876_DROP1 131072                /* our units */
#define C876_PAD   0x8009705Cu           /* the frame's pad as recorded / replayed (c204 PAD_REC); 0x04 = L1 */
#define C876_CAR0  0x8009B0A4u
#define C876_CAMY  0x8008A8F4u           /* render camera y (down) */
static int c876_on(void) { static int v = -1; return c5_sw("CHI_C876", &v); }
static int c876_log(void) { static int v = -1; return c5_sw("CHI_C876_LOG", &v); }
static int c876_now(void) {              /* the cheat is on (never during an attract demo); test aid CHI_C876_FORCE=1 */
    if (!c876_on() || c5_demo()) return 0;
    static int force = -1;
    if (force < 0) force = c5_env("CHI_C876_FORCE", 0) != 0;
    return force || (psx_mod_read_word(C5_SPD2) & C876_BIT) != 0u;
}
typedef struct { uint32_t f; int32_t reg[4]; uint8_t dn[4], act, fell; } C876St;
#define C876_NLOG 1024
static C876St s_c876_log[C876_NLOG], s_c876 = { 0, { -1, -1, -1, -1 }, { 0, 0, 0, 0 }, 0, 0 };
static int s_c876_n;                     /* log entries (the last one = s_c876) */
static int32_t s_c876_ap[4] = { -1, -1, -1, -1 };   /* Driver 2 asset regions whose planes are down now */
static const uint8_t* s_c876_base;
static uint32_t s_c876_mem;              /* guest scratch: surface (60 bytes) + query position */
static int c876_d2(void) { return s_d2sf && chicago_active() && s_d2sf_scale > 0; }
static int32_t c876_drop2(void) { return (int32_t)(((int64_t)C876_DROP1 * 65536 + s_d2sf_scale / 2) / s_d2sf_scale); }
static void c876_wr32(uint8_t* p, int32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static int c876_planes(int32_t r, int32_t from, int32_t to) {
    if (r < 0 || r >= 4096 || !s_d2sf_regbuf[r] || le16(s_d2sf_regbuf[r]) != 2) return 0;
    uint8_t* b = (uint8_t*)s_d2sf_regbuf[r];
    uint32_t po = (uint16_t)le16(b + 2), lo = (uint16_t)le16(b + 4), len = (uint32_t)s_d2sf_reglen[r];
    int n = 0;
    for (uint32_t o = po; o + 12u <= lo && o + 12u <= len; o += 12u)
        if (le32(b + o) != -1 && le16(b + o + 4) == 0x4000 && le32(b + o + 8) == from) { c876_wr32(b + o + 8, to); n++; }
    return n;
}
/* the asset's planes follow the state */
static void c876_apply(void) {
    if (s_c876_base != s_d2sf) { for (int i = 0; i < 4; i++) s_c876_ap[i] = -1; s_c876_base = s_d2sf; }   /* another asset: fresh planes */
    if (!s_d2sf || s_d2sf_scale <= 0) return;
    int32_t dr = c876_drop2();
    int d2 = c876_d2();
    for (int i = 0; i < 4; i++) {
        int keep = 0;
        for (int k = 0; k < 4; k++) keep |= d2 && s_c876.dn[k] && s_c876.reg[k] == s_c876_ap[i];
        if (s_c876_ap[i] >= 0 && !keep) {
            int n = c876_planes(s_c876_ap[i], dr, 0);
            fprintf(stdout, "driver.chicago: C876 region %d: %d planes back\n", (int)s_c876_ap[i], n); fflush(stdout);
            s_c876_ap[i] = -1;
        }
    }
    for (int k = 0; d2 && k < 4; k++) {
        if (!s_c876.dn[k]) continue;
        int have = 0, fr = -1;
        for (int i = 0; i < 4; i++) { have |= s_c876_ap[i] == s_c876.reg[k]; if (s_c876_ap[i] < 0) fr = i; }
        if (!have && fr >= 0) { s_c876_ap[fr] = s_c876.reg[k]; c876_planes(s_c876.reg[k], 0, dr); }
    }
}
/* --- borrowed guest words of one forced answer (a surface pointer, a water model's flags). The record {type + 1, pointer, model,
 * flags} lies in guest memory behind the scratch surface, so a rewind / state taken inside a query restores both together. Never
 * given back from the vblank: it can interrupt the guest's lookup, which then read the street again (Miami: lifted back up). */
#define C876_B (s_c876_mem + 76u)
static void c876_unborrow(void) {
    uint32_t t = s_c876_mem ? psx_mod_read_word(C876_B) : 0u;
    if (!t) return;
    uint32_t a = SURF_PTRS + 4u * (t - 1u), m = psx_mod_read_word(C876_B + 8u);
    if (psx_mod_read_word(a) == s_c876_mem) psx_mod_write_word(a, psx_mod_read_word(C876_B + 4u));
    if (m) psx_mod_write_word(m, psx_mod_read_word(C876_B + 12u));
    psx_mod_write_word(C876_B, 0u);
}
static int32_t c876_lowh(uint32_t cell) { return (int16_t)(fr32u(0x80096858u) ? (cell & 0xFFFFu) : (cell & 0xFFF8u)); }
/* make the guest query answer height h, flat, no water, for the cell under (x, z) (off the map: a known cell's answer) */
static int32_t s_c876_gx, s_c876_gz; static int s_c876_good;
static int c876_force(struct CPUState* cpu, int32_t x, int32_t y, int32_t z, int32_t h) {
    if (!s_c876_mem) return 0;
    uint32_t cell = road_cell_fast(x, z), type = (cell >> 16) & 0x3FFu;
    if (!cell || type >= 900u) {
        if (!s_c876_good) return 0;
        cell = road_cell_fast(s_c876_gx, s_c876_gz); type = (cell >> 16) & 0x3FFu;
        if (!cell || type >= 900u) return 0;
        psx_mod_write_word(s_c876_mem + 64u, (uint32_t)s_c876_gx); psx_mod_write_word(s_c876_mem + 68u, (uint32_t)y); psx_mod_write_word(s_c876_mem + 72u, (uint32_t)s_c876_gz);
        cpu->gpr[4] = s_c876_mem + 64u;
    } else { s_c876_gx = x; s_c876_gz = z; s_c876_good = 1; }
    static const int32_t full[8] = { -760, -760, -760, 760, 760, 760, 760, -760 };
    psx_mod_write_word(s_c876_mem, type); psx_mod_write_word(s_c876_mem + 4u, 1u << 16);
    for (uint32_t i = 0; i < 8u; i++) psx_mod_write_word(s_c876_mem + 8u + 4u * i, (uint32_t)full[i]);
    psx_mod_write_word(s_c876_mem + 40u, 0u); psx_mod_write_word(s_c876_mem + 44u, 4096u); psx_mod_write_word(s_c876_mem + 48u, 0u);
    psx_mod_write_word(s_c876_mem + 52u, (uint32_t)(-h - c876_lowh(cell)));
    psx_mod_write_word(s_c876_mem + 56u, 4u);
    psx_mod_write_word(C876_B + 4u, psx_mod_read_word(SURF_PTRS + 4u * type)); psx_mod_write_word(C876_B + 8u, 0u); psx_mod_write_word(C876_B, type + 1u);
    psx_mod_write_word(SURF_PTRS + 4u * type, s_c876_mem);
    uint32_t mdl = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * type);
    if (mdl && (mdl & 0x1FFFFFFFu) >= 0x10000u && (mdl & 0x1FFFFFFFu) < 0x200000u && c999_real(type, mdl)) {
        uint32_t f = psx_mod_read_word(mdl);                    /* flags 0x80 = sea branch, flags2 0x4000 = waves */
        if (f & 0x40000080u) { psx_mod_write_word(C876_B + 8u, mdl); psx_mod_write_word(C876_B + 12u, f); psx_mod_write_word(mdl, f & ~0x40000080u); }
    }
    return 1;
}
/* Driver 1's own ground at (x, z) (MapHeight 0x8001F5B0 as patched, no waves): 1 + *h, *low = the cheat's height-0 flat ground in
 * a faulted region (then *h is already the lowered height) */
static int c876_in_tri(int32_t u, int32_t v, uint32_t p) {
    int32_t x0 = fr32(p), z0 = fr32(p + 4u), x1 = fr32(p + 8u), z1 = fr32(p + 12u), x2 = fr32(p + 16u), z2 = fr32(p + 20u);
    return (u - x0) * (z1 - z0) - (v - z0) * (x1 - x0) >= 0 && (u - x1) * (z2 - z1) - (v - z1) * (x2 - x1) >= 0 && (u - x2) * (z0 - z2) - (v - z2) * (x0 - x2) >= 0;
}
static int c876_in_rect(int32_t u, int32_t v, uint32_t p) {
    int32_t a = fr32(p), b = fr32(p + 16u), c = fr32(p + 4u), d = fr32(p + 20u);
    return u >= (a < b ? a : b) && u <= (a < b ? b : a) && v >= (c < d ? c : d) && v <= (c < d ? d : c);
}
static int c876_d1_ground(int32_t x, int32_t z, int32_t* h, int* low) {
    uint32_t cell = road_cell_fast(x, z), type = (cell >> 16) & 0x3FFu;
    *low = 0;
    if (!cell) return 0;
    int32_t sx = x + fr32(RM_HEADER + 8u), sz = fr32(RM_HEADER + 12u) + 750 - z, lx = sx % 1500 - 750, lz = sz % 1500 - 750, ch = c876_lowh(cell);
    int32_t hg = -ch; int flat = 1, hit = 0;
    uint32_t surf = type < 900u ? fr32u(SURF_PTRS + 4u * type) : 0u;
    if (surf && (surf & 0x1FFFFFFFu) >= 0x10000u && (surf & 0x1FFFFFFFu) < 0x200000u) {
        int32_t u, v;
        if (cell & 0x40000000u) { u = lz; v = lx; } else { u = lx; v = -lz; }
        if ((int32_t)cell < 0) { u = -u; v = -v; }
        uint32_t p = surf + 8u;
        for (int32_t n = fr16(surf + 6u); n > 0 && !hit; n--, p += 52u) {
            if (!(fr16(p + 48u) == 4 ? c876_in_rect(u, v, p) : c876_in_tri(u, v, p))) continue;
            int32_t div = (int32_t)(((uint32_t)(fr32(p + 36u) - 4096) & fr32u(0x80097880u)) + 4096u);
            hg = (int32_t)(((int64_t)u * fr32(p + 32u) + (int64_t)v * fr32(p + 40u)) / (div ? div : 4096)) - fr32(p + 44u) - ch;
            flat = fr32(p + 32u) == 0 && fr32(p + 40u) == 0; hit = 1;
        }
    }
    if (!hit && psx_mod_read_word(CITY_NOW) == 1u && x > -0x543A8 && x < -0x50334 && z < 0x412F8 && z > 0x3D284) { hg = -1500; flat = 0; }
    if (flat && hg == 0) {
        int32_t rows = fr32(RM_HEADER + 4u) / 60, rs = fr32(0x8009733Cu), ac = rs > 0 ? fr32(0x80096A24u) / rs : 0;
        int32_t r = (rows - 1 - sz / 1500 / 60) * ac + sx / 1500 / 60;
        for (int k = 0; k < 4; k++) if (s_c876.dn[k] && s_c876.reg[k] == r) { *low = 1; hg = -C876_DROP1; }
    }
    *h = hg;
    return 1;
}
static void c876_to2(int32_t x, int32_t y, int32_t z, int32_t* x2, int32_t* y2, int32_t* z2) {
    *x2 = (int32_t)(((int64_t)(x - s_d2sf_offx) << 16) / s_d2sf_scale); *z2 = (int32_t)(((int64_t)(z - s_d2sf_offz) << 16) / s_d2sf_scale);
    *y2 = (int32_t)(((int64_t)y << 16) / s_d2sf_scale);
}
static int c876_lowered(const uint8_t* pl) { return pl && s_c876.act && le16(pl + 4) == 0x4000 && le32(pl + 8) == c876_drop2(); }
/* MapHeight 0x8001F5B0 / FindSurfaceD2 0x8001EEB4 entry, before the C37 lookup: 1 = answered (Driver 2's rule for points far under
 * their surface; Driver 1 cities: the lowered ground) */
static struct { uint32_t ra; int32_t x, y, z, h, g, r; } s_c876_dbg[32]; static uint32_t s_c876_dn;   /* CHI_C876_LOG: the last queries */
static int c876_entry_in(struct CPUState* cpu, uint32_t address, int32_t* dh);
static int c876_entry(struct CPUState* cpu, uint32_t address) {
    if (!c876_log() || !s_c876.act || address != FINDSURF_FN) { int32_t t; return c876_entry_in(cpu, address, &t); }
    uint32_t pos = cpu->gpr[4], i = s_c876_dn % 32u, ra = cpu->gpr[31];
    int32_t x = fr32(pos), y = fr32(pos + 4u), z = fr32(pos + 8u), h = 0x7FFFFFFF;
    int r = c876_entry_in(cpu, address, &h);
    if (address == FINDSURF_FN && abs(x - fr32(C876_CAR0 + 0x18u)) < 900 && abs(z - fr32(C876_CAR0 + 0x20u)) < 900) {
        s_c876_dbg[i].ra = ra; s_c876_dbg[i].x = x; s_c876_dbg[i].y = y; s_c876_dbg[i].z = z; s_c876_dbg[i].h = h; s_c876_dbg[i].r = r;
        s_c876_dbg[i].g = (int32_t)road_cell_fast(x, z); s_c876_dn++;
    }
    return r;
}
static int c876_entry_in(struct CPUState* cpu, uint32_t address, int32_t* dh) {
    c876_unborrow();
    if (!s_c876.act) return 0;
    uint32_t ra = (cpu->gpr[31] & 0x1FFFFFFFu) | 0x80000000u, pos = cpu->gpr[4];
    int body = address == FINDSURF_FN && ra == 0x8001D938u, wheel = address == FINDSURF_FN && ra == 0x8001E488u;
    int32_t x = fr32(pos), y = fr32(pos + 4u), z = fr32(pos + 8u), h1;
    int d2 = c876_d2(), ans = 0;
    if (d2) {
        if (!body && !wheel) return 0;
        int32_t x2, y2, z2;
        c876_to2(x, y, z, &x2, &y2, &z2);
        const uint8_t* pl = d2sf_cell(x2, z2, y2);
        if (pl) pl = c235_event_plane(pl, x2, z2, y2);
        int32_t h2 = pl ? d2sf_height(pl, x2, z2) : -2048;      /* sdGetCell: no surface = the sea plane */
        if (h2 - y2 < 800) {
            if (pl || y2 > -256) return 0;                       /* the C37 lookup answers */
            /* no surface under a car that is neither on nor just over Driver 2 ground: the sea plane, not Driver 1's street */
            uint32_t sp = cpu->gpr[29]; int32_t cx2, cy2, cz2;
            c876_to2(fr32(sp + 0x34u), fr32(sp + 0x38u), fr32(sp + 0x3Cu), &cx2, &cy2, &cz2);
            const uint8_t* cp = d2sf_cell(cx2, cz2, cy2);
            int32_t dc = cp ? d2sf_height(cp, cx2, cz2) - cy2 : 9999;
            if (dc > -800 && dc < 400) return 0;
            h1 = (int32_t)(((int64_t)h2 * s_d2sf_scale) >> 16); ans = 1;
        }
    } else {
        int low;
        if (!c876_d1_ground(x, z, &h1, &low)) { if (!body && !wheel) return 0; h1 = 0; if (h1 - y < 1056) return 0; }
        if (!(body || wheel) || h1 - y < 1056) { if (!low) return 0; ans = 1; }
    }
    if (!ans) {                                                  /* >= 800 above: no body contact (64 = more than the C332 grass bumps); Driver 2's wheel compression 12 */
        /* = 6240 of its gravity 7456 (4 x 130 x 12): the same 0.837 share of ours (8860 + the C267 / C571 extra, 130 per unit) */
        int32_t g = 8860 + fr32(0x800939E0u), c = (g * 837 / 1000 + 260) / 520;
        h1 = body ? y - 64 : y - 20 + (c < 1 ? 1 : c > 60 ? 60 : c);
    }
    *dh = h1;
    return c876_force(cpu, x, y, z, h1);
}
/* the player fell through the faults (until he is back on normal ground): no drowning, water damage or water Game Over then */
static int c876_fallen(void) { return c876_on() && s_c876.act && s_c876.fell; }
static int c876_fell_now(void) {
    int32_t x = fr32(C876_CAR0 + 0x18u), y = fr32(C876_CAR0 + 0x1Cu), z = fr32(C876_CAR0 + 0x20u), h; int low;
    if (y > -130) return 0;
    if (c876_d2()) {
        int32_t x2, y2, z2;
        c876_to2(x, y, z, &x2, &y2, &z2);
        const uint8_t* pl = d2sf_cell(x2, z2, y2);
        low = c876_lowered(pl);
        if (pl && !low) { h = d2sf_height(pl, x2, z2) - y2; if (h > -800 && h < 400) return 0; }
    } else if (c876_d1_ground(x, z, &h, &low) && !low && h - y > -1056 && h - y < 528) return 0;
    return low && y < -200 ? 1 : s_c876.fell;
}
/* the city drawn again every 65536 units: our draw code halves far offsets (Extra draw) and the cull tests 32 bits, so the GTE's
 * camera y is moved by whole 65536 steps to the object's copy (Driver 2: the 16-bit IR registers do it) */
static int32_t c876_cam_y(int32_t oy) {
    int32_t c = (int32_t)psx_mod_read_word(C876_CAMY);
    return s_c876.act ? oy - (int32_t)(int16_t)(oy - c) : c;
}
static void c876_draw(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!c876_on()) return;
    c876_unborrow();
    if (!s_c876.act || cpu->gpr[4] < 0x80000000u || psx_mod_read_word(0x800967C8u)) return;
    cpu->gte_ctrl[22] = (uint32_t)c876_cam_y((int32_t)psx_mod_read_word(cpu->gpr[4] + 4u));
}
/* Driver 2 draws the sky's mirror image below the horizon every frame (sky.c PlotHorizonMDL: the last 8 polygons of each quadrant at
 * half colour), so between two city copies only sky and its reflection show (states 003 / 004). Driver 1 has only a short band there
 * and never clears the frame: the last street stayed on the screen. While the player is under the city the frame's sky quads are
 * drawn once more, mirrored at the horizon, half colour, behind the sky, over a fill of half the zenith colour. Entry of
 * FUN_8002A084 (DrawSkyDome ran right before it). */
/* C884 r2 (#371, user 16.12.: 'when using the return to faults cheat, and falling down, the skybox glitches out'). The path below
 * finds the frame's sky quads with a forward walk over the primitive buffer; that walk loses the packet chain on 40-80 % of the
 * frames (C884 log: a word scan finds 9-20 dome quads, the walk 0) -> no mirrored sky and no fill on those frames -> the never-
 * cleared frame shows the previous pictures (smear / black / flashes) while the camera tumbles under the city. Also when the dome
 * is culled (camera pitched off it) nothing was drawn, and the reflection test used screen y (wrong with the camera upside down).
 * CHI_C884F=1 (runtime, default OFF; only while the player is under the city, never in normal driving):
 *  - the sky quads come from the ordering table itself (ot[0x107F] chain down to the terminator = exactly what the GPU draws),
 *  - the fill (half the zenith colour, behind everything) is drawn EVERY frame, also without sky quads = Driver 2's look between
 *    the city copies (sky + its reflection, sky.c PlotHorizonMDL; nothing stale), the frame is never left uncleared,
 *  - reflection quads = texture running against the world elevation (camera roll / upside down no longer matters).
 * Host-only like c876_sky (M8: the same in the dome draw's guest code). */
static int c876_c884f(void) { static int v = -1; return c5_sw("CHI_C884F", &v); }
#include <time.h>
static double c876_usnow(void) { struct timespec t; timespec_get(&t, TIME_UTC); return (double)t.tv_sec * 1e6 + (double)t.tv_nsec / 1e3; }
/* end of the frame's primitive buffer less 0x1000 (Driver 1's two of 0x1E000 or C96's of 0x50000, as c364 / c891): review 22.12.,
 * before: no end check, and nothing drawn at all past 0x40000 (big buffers with Extra draw run to 0x48800) */
static uint32_t c876_plimit(uint32_t start) {
    uint32_t phys = start & 0x1FFFFFFFu;
    return start + ((phys == 0xD8600u || phys == 0xF6600u) ? 0x1E000u : 0x50000u) - 0x1000u;
}
static void c876_sky_f(void) {
    double t0 = c876_usnow();
    uint32_t db = psx_mod_read_word(0x80097530u), p = psx_mod_read_word(db), ot = psx_mod_read_word(db + 4u), start = psx_mod_read_word(db + 8u);
    uint32_t limit = c876_plimit(start);
    if (p < start || p + 16u > limit) return;
    uint32_t page = psx_mod_read_half(0x800974F8u) & 0x1Fu, q[96], slot = 0x107Fu; int n = 0;
    if (!page) page = 8u;
    uint32_t otlo = ot & 0xFFFFFFu, othi = otlo + 4u * 0x1080u, cur = 0x107Fu;
    uint32_t c = psx_mod_read_word(ot + 4u * 0x107Fu) & 0xFFFFFFu;
    for (int g = 0; g < 120000 && c != 0xFFFFFFu; g++) {
        if (c >= otlo && c < othi) { cur = (c - otlo) / 4u; c = psx_mod_read_word(0x80000000u | c) & 0xFFFFFFu; continue; }
        uint32_t a = 0x80000000u | c, w = psx_mod_read_word(a);
        if ((w >> 24) == 9u && (psx_mod_read_byte(a + 7u) & 0xFCu) == 0x2Cu && (psx_mod_read_half(a + 22u) & 0x1Fu) == page
            && psx_mod_read_byte(a + 13u) <= 126u && psx_mod_read_byte(a + 29u) <= 126u && n < 96) { q[n++] = a; slot = cur; }
        c = w & 0xFFFFFFu;
    }
    double M[9], V[9];
    for (uint32_t k = 0; k < 9u; k++) M[k] = (int16_t)psx_mod_read_half(0x800BBE84u + 2u * k) / 4096.0;
    double dt = M[0] * (M[4] * M[8] - M[5] * M[7]) - M[1] * (M[3] * M[8] - M[5] * M[6]) + M[2] * (M[3] * M[7] - M[4] * M[6]);
    if (fabs(dt) < 1e-6) n = 0;
    else {
        V[0] = (M[4] * M[8] - M[5] * M[7]) / dt; V[1] = (M[2] * M[7] - M[1] * M[8]) / dt; V[2] = (M[1] * M[5] - M[2] * M[4]) / dt;
        V[3] = (M[5] * M[6] - M[3] * M[8]) / dt; V[4] = (M[0] * M[8] - M[2] * M[6]) / dt; V[5] = (M[2] * M[3] - M[0] * M[5]) / dt;
        V[6] = (M[3] * M[7] - M[4] * M[6]) / dt; V[7] = (M[1] * M[6] - M[0] * M[7]) / dt; V[8] = (M[0] * M[4] - M[1] * M[3]) / dt;
    }
    const double H = 256.0, OX = 256.0, OY = 120.0;
    /* r2b (user snapshots 16.12.: flat rectangles, a hard seam and smeared sky in the lower half): the mirror line is the dome's own
     * lower edge (Driver 1: 6.4 deg under the horizon; the lowest sky vertex of this frame), EVERY dome quad (sky rows and the
     * dome's own band / reflection rows) is mirrored there with its colour as drawn -> the picture continues seamlessly under the
     * edge, no squash; a mirrored vertex that projects behind the camera / far off the screen is moved back along its column
     * (texture v with it) to the last point within 900 x 440 px of the column's near end: the GPU drops a polygon over
     * 1023 x 511 px, and those dropped mirror quads were the user's flat rectangles (the old path only limited +-1000 px).
     * The fill = Driver 1's own sky-top colour (DrawSkyDome's TILE, 0x80097090), not half of it. */
    double el = -1e9; int drawn = 0;
    static double wv[96][4][3], ed[96][4]; static int okq[96];
    for (int i = 0; i < n; i++) {
        uint32_t a = q[i]; okq[i] = 1;
        for (uint32_t k = 0; k < 4u; k++) {
            double sx = (int16_t)psx_mod_read_half(a + 8u + 8u * k), sy = (int16_t)psx_mod_read_half(a + 10u + 8u * k);
            double c0 = (sx - OX) / H, c1 = (sy - OY) / H;
            wv[i][k][0] = V[0] * c0 + V[1] * c1 + V[2]; wv[i][k][1] = V[3] * c0 + V[4] * c1 + V[5]; wv[i][k][2] = V[6] * c0 + V[7] * c1 + V[8];
            double hd = sqrt(wv[i][k][0] * wv[i][k][0] + wv[i][k][2] * wv[i][k][2]);
            if (hd < 1e-3) { okq[i] = 0; break; }
            wv[i][k][0] /= hd; wv[i][k][2] /= hd; ed[i][k] = wv[i][k][1] / hd;   /* unit horizontal direction + elevation (tan, + = down) */
            if (ed[i][k] > el && fabs(sx - OX) < 512.0 && fabs(sy - OY) < 300.0) el = ed[i][k];   /* on-screen-ish vertices only */
        }
    }
    if (el < 0.0 || el > 0.5) el = 0.1122;                       /* tan 6.4 deg when the edge is not in this frame's quads */
    for (int i = 0; i < n; i++) {
        if (!okq[i]) continue;
        uint32_t a = q[i]; int ok = 1; double X[4], Y[4]; int vv[4];
        for (int k = 0; k < 4; k++) vv[k] = psx_mod_read_byte(a + 13u + 8u * (uint32_t)k);
        for (int ed2 = 0; ed2 < 2 && ok; ed2++) {                /* the columns 0-2 and 1-3: near = the end closer to the edge */
            int nr = ed[i][ed2] >= ed[i][ed2 + 2] ? ed2 : ed2 + 2, fr = nr == ed2 ? ed2 + 2 : ed2;
            double pn[3], pf[3];
            for (int c = 0; c < 3; c++) { pn[c] = wv[i][nr][c]; pf[c] = wv[i][fr][c]; }
            pn[1] = 2.0 * el - ed[i][nr]; pf[1] = 2.0 * el - ed[i][fr];   /* mirrored elevations */
            double Xn = 0.0, Yn = 0.0;
            { double pz = M[6] * pn[0] + M[7] * pn[1] + M[8] * pn[2];
              if (pz < 0.05) { ok = 0; break; }
              Xn = OX + H * (M[0] * pn[0] + M[1] * pn[1] + M[2] * pn[2]) / pz; Yn = OY + H * (M[3] * pn[0] + M[4] * pn[1] + M[5] * pn[2]) / pz;
              if (fabs(Xn - OX) > 1000.0 || fabs(Yn - OY) > 1000.0) { ok = 0; break; } }
            double t = 1.0, lo = 0.0;
            for (int it = 0; it < 14; it++) {                    /* the furthest t in [0, 1] that projects onto / near the screen */
                double tt = it == 0 ? 1.0 : (lo + t) / 2.0, w[3];
                for (int c = 0; c < 3; c++) w[c] = pn[c] + tt * (pf[c] - pn[c]);
                double pz = M[6] * w[0] + M[7] * w[1] + M[8] * w[2];
                int good = pz >= 0.05;
                if (good) { double xx = OX + H * (M[0] * w[0] + M[1] * w[1] + M[2] * w[2]) / pz, yy = OY + H * (M[3] * w[0] + M[4] * w[1] + M[5] * w[2]) / pz; good = fabs(xx - OX) <= 1000.0 && fabs(yy - OY) <= 1000.0 && fabs(xx - Xn) <= 900.0 && fabs(yy - Yn) <= 440.0; }
                if (it == 0) { if (good) { lo = 1.0; break; } t = 1.0; continue; }
                if (good) lo = tt; else t = tt;
            }
            double ts[2] = { 0.0, lo };
            for (int e = 0; e < 2; e++) {
                int k = e ? fr : nr; double w[3];
                for (int c = 0; c < 3; c++) w[c] = pn[c] + ts[e] * (pf[c] - pn[c]);
                double pz = M[6] * w[0] + M[7] * w[1] + M[8] * w[2];
                if (pz < 0.05) { ok = 0; break; }
                X[k] = OX + H * (M[0] * w[0] + M[1] * w[1] + M[2] * w[2]) / pz; Y[k] = OY + H * (M[3] * w[0] + M[4] * w[1] + M[5] * w[2]) / pz;
                if (fabs(X[k] - OX) > 1000.0 || fabs(Y[k] - OY) > 1000.0) { ok = 0; break; }
                if (e) vv[k] = (int)lround(vv[nr] + lo * (vv[fr] - vv[nr]));
            }
        }
        if (ok) {                                                /* the GPU drops polygons over 1023 x 511 px */
            double x0 = X[0], x1 = X[0], y0 = Y[0], y1 = Y[0];
            for (int k = 1; k < 4; k++) { if (X[k] < x0) x0 = X[k]; if (X[k] > x1) x1 = X[k]; if (Y[k] < y0) y0 = Y[k]; if (Y[k] > y1) y1 = Y[k]; }
            if (x1 - x0 > 1020.0 || y1 - y0 > 508.0) ok = 0;
        }
        if (!ok) continue;
        if (p + 56u > limit) break;                              /* this quad + the fill */
        psx_mod_write_word(p + 4u, psx_mod_read_word(a + 4u));          /* colour as drawn (C380 / C725 halving included) */
        for (uint32_t k = 0; k < 4u; k++) {
            psx_mod_write_word(p + 8u + 8u * k, ((uint32_t)(int32_t)lround(X[k]) & 0xFFFFu) | (uint32_t)(int32_t)lround(Y[k]) << 16);
            uint32_t uvw = psx_mod_read_word(a + 12u + 8u * k);
            psx_mod_write_word(p + 12u + 8u * k, (uvw & 0xFFFF00FFu) | ((uint32_t)(vv[k] < 0 ? 0 : vv[k] > 255 ? 255 : vv[k]) << 8));
        }
        psx_mod_write_word(p, 9u << 24 | (psx_mod_read_word(ot + 4u * slot) & 0xFFFFFFu));
        psx_mod_write_word(ot + 4u * slot, (psx_mod_read_word(ot + 4u * slot) & 0xFF000000u) | (p & 0xFFFFFFu));
        p += 40u; drawn++;
    }
    double e0 = el, eb = 0.0;
    /* the fill behind everything (added last to the sky's slot = drawn first), every frame */
    psx_mod_write_word(p + 4u, 0x60000000u | (psx_mod_read_word(0x80097090u) & 0x00FFFFFFu));
    psx_mod_write_word(p + 8u, (uint32_t)(-256 & 0xFFFF)); psx_mod_write_word(p + 12u, 1023u | 240u << 16);
    psx_mod_write_word(p, 3u << 24 | (psx_mod_read_word(ot + 4u * slot) & 0xFFFFFFu));
    psx_mod_write_word(ot + 4u * slot, (psx_mod_read_word(ot + 4u * slot) & 0xFF000000u) | (p & 0xFFFFFFu));
    p += 16u;
    psx_mod_write_word(db, p);
    static int lg = -1; if (lg < 0) lg = c5_env("CHI_C884F_LOG", 0) != 0;
    if (lg) { fprintf(stdout, "driver.chicago: C884S f%u sky %d mirrored %d slot %u line %.3f band %.3f us %.0f\n", (unsigned)psx_mod_read_word(0x80097534u), n, drawn, (unsigned)slot, e0, eb, c876_usnow() - t0); if ((psx_mod_read_word(0x80097534u) & 15u) == 0u) fflush(stdout); }
}
/* C899 (user 22.12., as C559 / 21.11.: 'like the Driver 1 skybox ... just slightly under it there is nothing, and it is repeating
 * pictures from last frame'): no mirrored sky and no fill while falling = Driver 1's own dome only. CHI_C899=1 (runtime, default OFF). */
static int c876_c899(void) { static int v = -1; return c5_sw("CHI_C899", &v); }
static void c876_sky(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    if (!c876_on() || !s_c876.act || !s_c876.fell || psx_mod_read_word(0x800967C8u)) return;
    static uint32_t last = 0xFFFFFFFFu; uint32_t fr = psx_mod_read_word(0x80097534u);
    if (fr == last) return;
    last = fr;
    if (c876_c899()) return;
    if (c876_c884f()) { c876_sky_f(); return; }
    uint32_t db = psx_mod_read_word(0x80097530u), p = psx_mod_read_word(db), ot = psx_mod_read_word(db + 4u), start = psx_mod_read_word(db + 8u);
    uint32_t limit = c876_plimit(start);
    if (p < start + 40u || p + 16u > limit) return;
    uint32_t page = psx_mod_read_half(0x800974F8u) & 0x1Fu, q[96]; int n = 0;
    if (!page) page = 8u;
    for (uint32_t a = start, k = 0; a + 4u <= p && k < 40000u; k++) {
        uint32_t w = psx_mod_read_word(a) >> 24;
        if (w == 9u && (psx_mod_read_byte(a + 7u) & 0xFCu) == 0x2Cu && a + 40u <= p && (psx_mod_read_half(a + 22u) & 0x1Fu) == page
            && psx_mod_read_byte(a + 13u) <= 126u && psx_mod_read_byte(a + 29u) <= 126u && n < 96) q[n++] = a;
        a += 4u * (w + 1u);
    }
    if (!n) return;
    /* the sky's OT slot = the one whose chain holds a sky quad; found once, checked every frame */
    static uint32_t slot = 0xFFFFFFFFu; uint32_t hit = 0xFFFFFFFFu;
    for (uint32_t pass = 0; pass < 2u && hit == 0xFFFFFFFFu; pass++)
        for (uint32_t i = pass ? 0x107Fu : slot; i != 0xFFFFFFFFu && i < 0x1080u && hit == 0xFFFFFFFFu; i = pass ? i - 1u : 0xFFFFFFFFu) {
            uint32_t c = psx_mod_read_word(ot + 4u * i) & 0xFFFFFFu;
            for (int g = 0; g < 64 && c != 0xFFFFFFu && (c < (ot & 0xFFFFFFu) || c >= (ot & 0xFFFFFFu) + 0x4200u); g++) {
                if (c == (q[n - 1] & 0xFFFFFFu)) { hit = i; break; }
                c = psx_mod_read_word(0x80000000u | c) & 0xFFFFFFu;
            }
        }
    if (hit == 0xFFFFFFFFu) return;
    slot = hit;
    double M[9], V[9];                                           /* camera matrix (row 0 x 1.6), its inverse */
    for (uint32_t k = 0; k < 9u; k++) M[k] = (int16_t)psx_mod_read_half(0x800BBE84u + 2u * k) / 4096.0;
    double dt = M[0] * (M[4] * M[8] - M[5] * M[7]) - M[1] * (M[3] * M[8] - M[5] * M[6]) + M[2] * (M[3] * M[7] - M[4] * M[6]);
    if (fabs(dt) < 1e-6) return;
    V[0] = (M[4] * M[8] - M[5] * M[7]) / dt; V[1] = (M[2] * M[7] - M[1] * M[8]) / dt; V[2] = (M[1] * M[5] - M[2] * M[4]) / dt;
    V[3] = (M[5] * M[6] - M[3] * M[8]) / dt; V[4] = (M[0] * M[8] - M[2] * M[6]) / dt; V[5] = (M[2] * M[3] - M[0] * M[5]) / dt;
    V[6] = (M[3] * M[7] - M[4] * M[6]) / dt; V[7] = (M[1] * M[6] - M[0] * M[7]) / dt; V[8] = (M[0] * M[4] - M[1] * M[3]) / dt;
    const double H = 256.0, OX = 256.0, OY = 120.0;
    double e0 = 0.0; int ne = 0;                                 /* the mirror line = the upper edge of the dome's own reflection band */
    double eb = 0.0, et = 0.0; int nt = 0;                       /* band height / height of the sky's lowest row (the band is squashed in some cities) */
    for (int pass = 0; pass < 2; pass++) {
        if (pass && ne) { e0 /= ne; eb = eb / ne - e0; }
        if (pass && nt) et = et / nt + e0;
        if (!ne || !nt || eb < 0.02 || et < eb || et > 6.0 * eb) eb = et = 0.0;
        for (int i = 0; i < n; i++) {
            uint32_t a = q[i];
            double s[4][2]; int refl, ok = 1;
            for (uint32_t k = 0; k < 4u; k++) { s[k][0] = (int16_t)psx_mod_read_half(a + 8u + 8u * k); s[k][1] = (int16_t)psx_mod_read_half(a + 10u + 8u * k); }
            refl = ((int)psx_mod_read_byte(a + 29u) - (int)psx_mod_read_byte(a + 13u)) * (s[2][1] - s[0][1]) < 0;
            if (pass == 1 && refl) continue;
            int32_t o[4][2]; double ed[4];
            for (int k = 0; k < 4 && ok; k++) {
                double c0 = (s[k][0] - OX) / H, c1 = (s[k][1] - OY) / H;
                double wx = V[0] * c0 + V[1] * c1 + V[2], wy = V[3] * c0 + V[4] * c1 + V[5], wz = V[6] * c0 + V[7] * c1 + V[8];
                double hd = sqrt(wx * wx + wz * wz);
                if (hd < 1e-3) { ok = 0; break; }
                if (!pass) { ed[k] = wy / hd; continue; }
                double u = e0 - wy / hd;                         /* height above the mirror line; the row's image gets the band's height */
                if (eb > 0.0 && u > 0.0) u = u <= et ? u * eb / et : u - et + eb;
                wy = (e0 + u) * hd;
                double pz = M[6] * wx + M[7] * wy + M[8] * wz;
                if (pz < 0.05) { ok = 0; break; }
                double X = OX + H * (M[0] * wx + M[1] * wy + M[2] * wz) / pz, Y = OY + H * (M[3] * wx + M[4] * wy + M[5] * wz) / pz;
                if (fabs(X) > 1000.0 || fabs(Y) > 1000.0) { ok = 0; break; }
                o[k][0] = (int32_t)lround(X); o[k][1] = (int32_t)lround(Y);
            }
            if (!pass && ok) {                                   /* the band's upper edge: either vertex pair (Las Vegas / Rio store it upside down) */
                double t = (ed[0] + ed[1]) / 2.0, b = (ed[2] + ed[3]) / 2.0, e = t < b ? t : b;
                double lo = t < b ? b : t;
                if (refl && fabs(e) < 0.12) { e0 += e; eb += lo; ne++; }
                if (!refl && fabs(lo) < 0.12) { et -= e; nt++; }   /* the row standing on the horizon */
            }
            if (!pass || !ok || p + 56u > limit) continue;
            uint32_t c = psx_mod_read_word(a + 4u);
            psx_mod_write_word(p + 4u, (c & 0xFF000000u) | ((c >> 1) & 0x007F7F7Fu));
            for (uint32_t k = 0; k < 4u; k++) {
                psx_mod_write_word(p + 8u + 8u * k, ((uint32_t)o[k][0] & 0xFFFFu) | (uint32_t)o[k][1] << 16);
                psx_mod_write_word(p + 12u + 8u * k, psx_mod_read_word(a + 12u + 8u * k));
            }
            psx_mod_write_word(p, 9u << 24 | (psx_mod_read_word(ot + 4u * slot) & 0xFFFFFFu));
            psx_mod_write_word(ot + 4u * slot, (psx_mod_read_word(ot + 4u * slot) & 0xFF000000u) | (p & 0xFFFFFFu));
            p += 40u;
        }
    }
    /* the fill behind everything (added last = drawn first) */
    psx_mod_write_word(p + 4u, 0x60000000u | ((psx_mod_read_word(0x80097090u) >> 1) & 0x007F7F7Fu));
    psx_mod_write_word(p + 8u, (uint32_t)(-256 & 0xFFFF)); psx_mod_write_word(p + 12u, 1023u | 240u << 16);
    psx_mod_write_word(p, 3u << 24 | (psx_mod_read_word(ot + 4u * slot) & 0xFFFFFFu));
    psx_mod_write_word(ot + 4u * slot, (psx_mod_read_word(ot + 4u * slot) & 0xFF000000u) | (p & 0xFFFFFFu));
    p += 16u;
    psx_mod_write_word(db, p);
    static uint32_t nl;
    if (c876_log() && (nl++ % 200u) == 0u) { fprintf(stdout, "driver.chicago: C876 sky: %d quads (page %u), mirror line %.3f, band %.3f / row %.3f, OT slot %u\n", n, (unsigned)page, e0, eb, et, (unsigned)slot); fflush(stdout); }
}
/* review 22.12. (#386): the state also lies in guest memory (behind C876_B), so a save slot of a LATER frame, which the frame-stamped log
 * cannot see, brings its own faults: act 0 / 1, fell, dn bits, reg[4], stamp. The guest copy wins (c876_sync, before the log is used). */
#define C876_G (s_c876_mem + 96u)
static void c876_store(void) {
    if (!s_c876_mem) return;
    uint32_t w = (uint32_t)(s_c876.act != 0) | (uint32_t)(s_c876.fell != 0) << 1;
    for (uint32_t k = 0; k < 4u; k++) { w |= (uint32_t)(s_c876.dn[k] != 0) << (4u + k); psx_mod_write_word(C876_G + 4u + 4u * k, (uint32_t)s_c876.reg[k]); }
    psx_mod_write_word(C876_G + 20u, s_c876.f); psx_mod_write_word(C876_G, w);
}
static void c876_sync(void) {
    if (!s_c876_mem) return;
    /* review 23.12. (#402): a state saved before the first press in this session does not hold the block: no faults in it */
    extern uint32_t psx_mod_memory_restores(uint32_t* len);
    static uint32_t seen; uint32_t len = 0u, n = psx_mod_memory_restores(&len);
    if (n != seen) { seen = n; if ((s_c876_mem & 0x00FFFFFFu) >= len) psx_mod_write_word(C876_G, 0u); }
    uint32_t w = psx_mod_read_word(C876_G); C876St g; memset(&g, 0, sizeof g);
    for (uint32_t k = 0; k < 4u; k++) g.reg[k] = -1;
    if (w & 1u) {
        g.act = 1; g.fell = (uint8_t)(w >> 1 & 1u); g.f = psx_mod_read_word(C876_G + 20u);
        for (uint32_t k = 0; k < 4u; k++) { g.dn[k] = (uint8_t)(w >> (4u + k) & 1u); g.reg[k] = (int32_t)psx_mod_read_word(C876_G + 4u + 4u * k); }
    }
    if (g.act == s_c876.act && (!g.act || (g.fell == s_c876.fell && g.f == s_c876.f && !memcmp(g.dn, s_c876.dn, 4) && !memcmp(g.reg, s_c876.reg, sizeof g.reg)))) return;
    s_c876 = g; s_c876_n = 0;
    if (g.act) s_c876_log[s_c876_n++] = g;
    c876_apply();
    fprintf(stdout, "driver.chicago: C876 faults taken from the loaded state (%s)\n", g.act ? "ground down" : "none"); fflush(stdout);
}
static void c876_push(uint32_t fc) {
    s_c876.f = fc;
    if (s_c876_n == C876_NLOG) { memmove(s_c876_log, s_c876_log + C876_NLOG / 2, sizeof s_c876_log / 2); s_c876_n = C876_NLOG / 2; }
    s_c876_log[s_c876_n++] = s_c876;
    c876_store();
}
static void c876_clear(const char* why) {
    int had = s_c876.act;
    c876_unborrow();
    memset(&s_c876, 0, sizeof s_c876); for (int k = 0; k < 4; k++) s_c876.reg[k] = -1;
    s_c876_n = 0;
    c876_store();
    c876_apply();
    if (had) { fprintf(stdout, "driver.chicago: C876 RETURN TO FAULTS: ground back (%s)\n", why); fflush(stdout); }
}
/* drop the log entries made at frame >= fc (rewind / state load / a replayed frame) */
static void c876_rewind(uint32_t fc) {
    int n0 = s_c876_n;
    while (s_c876_n > 0 && s_c876_log[s_c876_n - 1].f >= fc) s_c876_n--;
    if (n0 == s_c876_n) return;
    if (!s_c876_n) { c876_clear("before the first press"); return; }
    s_c876 = s_c876_log[s_c876_n - 1];
    c876_store();
    c876_apply();
}
static void c876_vblank(void) {
    if (!c876_on()) return;
    c876_sync();
    if (!s_c876_n) return;
    if (psx_mod_read_word(0x800967C8u)) c876_clear("quit to the menu");
    else if (s_c876_base != s_d2sf) c876_clear("another city");
    else if (psx_mod_read_word(0x800970D8u) < s_c876_log[s_c876_n - 1].f) c876_rewind(psx_mod_read_word(0x800970D8u) + 1u);
}
/* MISSION_PARSE 0x80068928 entry: every level start / restart, before the start placement queries the ground */
static void c876_parse_entry(struct CPUState* cpu, uint32_t address) { (void)cpu; (void)address; if (s_c876_n) c876_clear("level start / restart"); }
PSX_MOD_CONSTRUCTOR(c876_register) {
    psx_mod_register_function_entry_plugin("driver.c876", 0x80068928u, c876_parse_entry);
    psx_mod_register_function_entry_plugin("driver.c876", 0x8002C5F0u, c876_draw);   /* cull_objects, the two tile helpers, the object renderer */
    psx_mod_register_function_entry_plugin("driver.c876", 0x80026794u, c876_draw);
    psx_mod_register_function_entry_plugin("driver.c876", 0x8002680Cu, c876_draw);
    psx_mod_register_function_entry_plugin("driver.c876", 0x800307FCu, c876_draw);
    psx_mod_register_function_entry_plugin("driver.c876", 0x8002A084u, c876_sky);
}
/* which regions lie in the 4 barrel slots, and the player's region; returns its slot or -1 */
static int c876_slots(int32_t reg[4], int32_t* cur) {
    if (!c876_d2()) {
        for (uint32_t k = 0; k < 4u; k++) reg[k] = (int32_t)psx_mod_read_word(0x800A8024u + 4u * k);
        *cur = (int32_t)psx_mod_read_word(0x8009732Cu);
        for (int k = 0; k < 4; k++) if (*cur >= 0 && reg[k] == *cur) return k;
        return -1;
    }
    int32_t x2, y2, z2;                                          /* map.c ControlMap + CheckUnpackNewRegions (lead_car 0: 18) */
    c876_to2(fr32(C876_CAR0 + 0x18u), 0, fr32(C876_CAR0 + 0x20u), &x2, &y2, &z2);
    int32_t cx = (x2 + s_d2sf_halfx) / 2048, cz = (z2 + s_d2sf_halfz) / 2048;
    if (x2 + s_d2sf_halfx < 0 || z2 + s_d2sf_halfz < 0) return -1;
    int32_t rx = cx / 32, rz = cz / 32, bx = cx & 31, bz = cz & 31;
    int dx = bx < 18 ? (rx ? -1 : 0) : (rx < s_d2sf_across ? 1 : 0), dz = bz < 18 ? (rz ? -1 : 0) : (rz ? 1 : 0);
    *cur = rx + rz * s_d2sf_across;
    reg[(rx & 1) + (rz & 1) * 2] = *cur;
    if (dx) reg[((rx + dx) & 1) + (rz & 1) * 2] = *cur + dx;
    if (dz) reg[(rx & 1) + ((rz + dz) & 1) * 2] = *cur + dz * s_d2sf_across;
    if (dx && dz) reg[((rx + dx) & 1) + ((rz + dz) & 1) * 2] = *cur + dx + dz * s_d2sf_across;
    return (rx & 1) + (rz & 1) * 2;
}
/* GlobalTimeStep entry (game frames only, before the physics) */
static void c876_timestep(void) {
    if (!c876_on()) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    c876_unborrow();
    c876_vblank();
    c876_rewind(fc);
    if (!psx_mod_game_started()) return;
    int l1 = c876_now() && (psx_mod_read_word(C876_PAD) & 0x04u);
    if (!l1 && !s_c876.act) return;
    if (!s_c876_mem) { s_c876_mem = psx_mod_alloc_guest_memory(128u, 16u); if (!s_c876_mem) return; psx_mod_write_word(C876_B, 0u); c876_store(); }
    if (s_c876_base != s_d2sf) c876_apply();
    C876St o = s_c876; int32_t cur = -1;
    int k = c876_slots(s_c876.reg, &cur);
    for (int i = 0; i < 4; i++) if (s_c876.reg[i] != o.reg[i] && s_c876.dn[i]) {   /* the slot went to another region: the lowered one is gone */
        s_c876.dn[i] = 0;
        fprintf(stdout, "driver.chicago: C876 f%u region %d unloaded (slot %d -> region %d)\n", (unsigned)fc, (int)o.reg[i], i, (int)s_c876.reg[i]); fflush(stdout);
    }
    if (l1 && k >= 0 && !s_c876.dn[k]) {
        s_c876.dn[k] = 1; s_c876.act = 1;
        int32_t x = fr32(C876_CAR0 + 0x18u), y = fr32(C876_CAR0 + 0x1Cu), z = fr32(C876_CAR0 + 0x20u), h = 0; int low = 0;
        c876_apply();
        if (c876_d2()) { int32_t x2, y2, z2; c876_to2(x, y, z, &x2, &y2, &z2); low = c876_lowered(d2sf_cell(x2, z2, y2)); }
        else c876_d1_ground(x, z, &h, &low);
        int n = c876_d2() ? c876_planes(cur, c876_drop2(), c876_drop2()) : -1;
        fprintf(stdout, "driver.chicago: C876 RETURN TO FAULTS f%u: region %d (slot %d) height-0 ground down 131072 (%d planes), car (%d, %d, %d) %s\n",
                (unsigned)fc, (int)cur, k, n, (int)x, (int)y, (int)z, low ? "falls" : "stands on other ground"); fflush(stdout);
    }
    if (!s_c876.act) return;
    if (c876_log()) {
        static int32_t ly; static int nj; int32_t y = fr32(C876_CAR0 + 0x1Cu);
        if (y - ly > 600 && ly < -200 && nj < 6) {
            nj++; fprintf(stdout, "driver.chicago: C876J f%u car lifted %d -> %d, car %d %d\n", (unsigned)fc, (int)ly, (int)y, (int)fr32(C876_CAR0 + 0x18u), (int)fr32(C876_CAR0 + 0x20u));
            for (uint32_t k = s_c876_dn > 32u ? s_c876_dn - 32u : 0u; k < s_c876_dn; k++) { uint32_t i = k % 32u;
                fprintf(stdout, "C876J  ra %08x q %d %d %d h %d cell %08x r %d\n", (unsigned)s_c876_dbg[i].ra, (int)s_c876_dbg[i].x, (int)s_c876_dbg[i].y, (int)s_c876_dbg[i].z, (int)s_c876_dbg[i].h, (unsigned)s_c876_dbg[i].g, (int)s_c876_dbg[i].r); }
            fflush(stdout);
        }
        ly = y;
    }
    s_c876.fell = (uint8_t)c876_fell_now();
    if (c876_log() && s_c876.fell != o.fell) { fprintf(stdout, "driver.chicago: C876 f%u player %s\n", (unsigned)fc, s_c876.fell ? "fell through" : "on normal ground"); fflush(stdout); }
    if (memcmp(s_c876.reg, o.reg, sizeof o.reg) || memcmp(s_c876.dn, o.dn, 4) || s_c876.act != o.act || s_c876.fell != o.fell) { c876_push(fc); c876_apply(); }
    if (c876_log() && (fc & 15u) == 0u)
        fprintf(stdout, "driver.chicago: C876Y f%u y %d vy %d x %d z %d reg %d dn %d%d%d%d fell %d\n", (unsigned)fc, (int)fr32(C876_CAR0 + 0x1Cu), (int)fr32(C876_CAR0 + 0x44u),
                (int)fr32(C876_CAR0 + 0x18u), (int)fr32(C876_CAR0 + 0x20u), (int)cur, s_c876.dn[0], s_c876.dn[1], s_c876.dn[2], s_c876.dn[3], s_c876.fell);
}

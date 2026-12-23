/* C691 GTA VIEW (Infrastructure #238, 26.11., user; BEYOND DRIVER 2). Included by driver_chicago.c right after c684_cam.c.
 * The camera fixed high above the player's car, looking straight down, north-up (one fixed direction; test aid CHI_C691_ROT=1 =
 * heading-up, option B). Driver 1's own fixed camera (mode 5 = 0x80096897, FUN_8003D4D0) with tracking off (0x80097658 = 0):
 * FUN_8004EB7C builds the matrix from the angles 0x80096C48 (vx 1024 = straight down, vy 0) and the position 0x8008A8F0 (y down),
 * written every game frame from the post-physics hook (car 0 = the car, or Tanner on foot) -> look L2 / R2 and the camera button
 * do nothing (the mode is put back every frame). Height above the car CHI_C691_H (default 5000) + a small speed zoom-out (up to
 * CHI_C691_ZOOM permille, default 250, reached at wheel speed CHI_C691_ZS, smoothed).
 * Culling: Driver 1 culls by the camera YAW only (the cell loop FUN_8002C8FC: two side planes + a back plane from 0x80096C4A /
 * FOV 0x800971B4, then the cell's PVS byte; cull_objects 0x8002C5F0 tests every object against three yaw planes in the light
 * matrix rows 0x800A5E1C written by FUN_8002DADC) -> looking down, everything behind the old view direction was missing (user
 * snapshot 20261126-231540: blue void). While GTA VIEW is on (code words, C572 method: Driver 1's words back when off): the cell
 * loop's plane and PVS tests are skipped (every cell of the 19 x 19 window, corners trimmed, radius 9 x 3000), FUN_8002DADC
 * returns at once and the three object planes are a fixed triangle round the camera (inward normals 120 degrees apart, inradius
 * 0.85 x height + 2000 = the whole screen incl. the zoom), and the sky dome (DrawSkyDome 0x80050024, never in view) is skipped.
 * Cheat word SPD2 0x800933CC bit 0x2000, either-or with WIDE VIEW (0x1000). Live play only (replays / demos keep Driver 1's
 * cameras); the camera never reaches the physics. PS1 path (M8): the same code words from a guest patcher + the camera words from
 * guest code in the frame (host-only now). CHI_C691=1 (needs CHI_C662). */
#define C6_GTA 0x2000u
static int c691_on(void) { static int v = -1; return c5_sw("CHI_C691", &v) && c662_on(); }
static int c691_gta_now(void) {
    if (!c691_on() || c5_demo() || !psx_mod_game_started()) return 0;
    if (psx_mod_read_byte(0x80096899u) == 1u) return 0;       /* replay */
    if (psx_mod_read_word(0x800967C8u) != 0u) return 0;        /* frontend */
    static int force = -1;                                     /* test aid CHI_C691_FORCE=1: on without the menu (gates) */
    if (force < 0) force = c5_env("CHI_C691_FORCE", 0) != 0;
    return force || (psx_mod_read_word(C5_SPD2) & C6_GTA) != 0u;
}
typedef struct { uint32_t a, old, nw; } C691W;
/* r2 (Strategy 27.11.: "size the cell window to what the camera sees"): the cell loop's plane block 0x8002CC64..0x8002CC90 (12 words:
 * three plane loads + branches, dead while looking down) becomes a rectangle test on a guest mask, 32 bytes per window row:
 *   lw t7, 0x38(sp) (window row); lui v0, hi(mask); sll t7, t7, 5; addu v0, v0, t7; addu v0, v0, s7 (window column);
 *   lbu v0, lo(mask)(v0); nop; beqz v0, 0x8002D278 (next cell); nop x 4
 * The mask = the cells under the camera's ground footprint (current height incl. zoom) + 1 cell, from the window centre
 * ((XW - 1) / 2: Driver 1's 19 x 19 or Extra draw's 27 x 27). The PVS byte test stays off (ground-level occlusion). */
#define C691_NW 15
static C691W s_c691_cull[C691_NW] = {
    { 0x8002CC64u, 0x8FB80080u, 0x8FAF0038u }, { 0x8002CC68u, 0x00000000u, 0u }, { 0x8002CC6Cu, 0x07010182u, 0x000F7940u },
    { 0x8002CC70u, 0x00000000u, 0x004F1021u }, { 0x8002CC74u, 0x8FAF0084u, 0x00571021u }, { 0x8002CC78u, 0x00000000u, 0u },
    { 0x8002CC7Cu, 0x19E0017Eu, 0x00000000u }, { 0x8002CC80u, 0x00000000u, 0x1040017Du }, { 0x8002CC84u, 0x8FB80088u, 0x00000000u },
    { 0x8002CC88u, 0x00000000u, 0x00000000u }, { 0x8002CC8Cu, 0x1B00017Au, 0x00000000u }, { 0x8002CC90u, 0x00000000u, 0x00000000u },
    { 0x8002CCF0u, 0x10400161u, 0x00000000u },   /* PVS byte 'beqz' -> nop */
    { 0x8002DADCu, 0x27BDFFE0u, 0x03E00008u },   /* FUN_8002DADC (object planes): 'jr ra' (delay slot below) */
    { 0x8002DAE0u, 0x3C03000Au, 0x00000000u },
};
static const C691W s_c691_more[2] = {
    { 0x80050024u, 0x27BDFFC0u, 0x03E00008u },   /* DrawSkyDome: 'jr ra' (the next word 'sw s0' = a harmless delay slot) */
    { 0x8003D50Cu, 0x10800024u, 0x10000024u },   /* FUN_8003D4D0 (mode 5): 'beqz track' -> 'b' = never turn to the target: our
                                                  * angles (the main loop sets 0x80097658 = 1 every live frame) */
};
static uint32_t s_c691_mask;                                   /* guest mask, 27 rows x 32 bytes */
static void c691_mask_set(uint32_t a) {                        /* (C907: also the loaded slot's mask) */
    uint32_t lo = a & 0xFFFFu, hi = ((a + 0x8000u) >> 16) & 0xFFFFu;
    s_c691_cull[1].nw = 0x3C020000u | hi;                      /* lui v0, hi */
    s_c691_cull[5].nw = 0x90420000u | lo;                      /* lbu v0, lo(v0) */
    s_c691_mask = a;
}
static int c691_mask_ready(void) {
    if (s_c691_mask) return 1;
    uint32_t a = psx_mod_alloc_guest_memory(27u * 32u, 16u);
    if (!a) return 0;
    for (uint32_t i = 0; i < 27u * 32u; i += 4u) psx_mod_write_word(a + i, 0u);
    c691_mask_set(a);
    return 1;
}
static int s_c691_was, s_c691_mode0;
static int32_t s_c691_h;                                       /* current height (smoothed zoom) */
static int32_t s_c691_px, s_c691_pz, s_c691_lx, s_c691_lz, s_c691_y;   /* last car x / z, smoothed lead, smoothed camera y */
static int32_t c691_base_h(void) {
    static int v = -1, hw = -1; static uint32_t hwa;
    if (v < 0) { v = c5_env("CHI_C691_H", 5000); if (v < 1500) v = 1500; if (v > 12000) v = 12000; }
    if (hw < 0) {                                              /* test aid CHI_C691_HWORD=1: the height from a guest word (runner) */
        hw = c5_env("CHI_C691_HWORD", 0) != 0;
        if (hw && (hwa = psx_mod_alloc_guest_memory(16u, 16u)) != 0u) {
            psx_mod_write_word(hwa, 0u);
            fprintf(stdout, "driver.chicago: C691 test height word at 0x%08X\n", (unsigned)hwa); fflush(stdout);
        }
    }
    if (hwa) { int32_t t = (int32_t)psx_mod_read_word(hwa); if (t >= 1500 && t <= 12000) return t; }
    return v;
}
static void c691_planes(void) {                                /* the triangle round the camera (inradius r) */
    int32_t h = s_c691_h > 0 ? s_c691_h : c691_base_h(), r = h * 85 / 100 + 2000;
    static const int16_t n[3][2] = { { 0, 4096 }, { 3547, -2048 }, { -3547, -2048 } };   /* (x, z) x 4096, 120 degrees apart */
    for (uint32_t i = 0; i < 3u; i++) {
        psx_mod_write_half(0x800A5E1Cu + 6u * i, (uint16_t)n[i][0]);
        psx_mod_write_half(0x800A5E1Eu + 6u * i, 0u);
        psx_mod_write_half(0x800A5E20u + 6u * i, (uint16_t)n[i][1]);
    }
    psx_mod_write_word(0x800A5E30u, (uint32_t)(-(r / 2)));      /* n.(d / 2) >= -r / 2 - radius / 2 */
}
static int c691_words(const C691W* g, int n, int want, const char* tag) {
    static int warned;
    int is_old = 1, is_new = 1;
    for (int i = 0; i < n; i++) {
        uint32_t w = psx_mod_read_word(g[i].a);
        if (w != g[i].old) is_old = 0;
        if (w != g[i].nw) is_new = 0;
    }
    if (!is_old && !is_new) {
        if (!warned) { warned = 1; fprintf(stdout, "driver.chicago: C691 %s words are neither Driver 1's nor ours - left alone\n", tag); }
        return 0;
    }
    if (want && is_old) {
        for (int i = 0; i < n; i++) if (g[i].old != g[i].nw) psx_mod_write_code_word(g[i].a, g[i].nw);
        fprintf(stdout, "driver.chicago: C691 GTA VIEW %s on\n", tag);
    } else if (!want && is_new) {
        for (int i = 0; i < n; i++) if (g[i].old != g[i].nw) psx_mod_write_code_word(g[i].a, g[i].old);
        fprintf(stdout, "driver.chicago: C691 GTA VIEW %s back to Driver 1\n", tag);
    }
    return 1;
}
static void c691_group(int want) {
    if (want && !c691_mask_ready()) return;
    if (want) {                                                /* C572: the entry words of the patched functions' pages */
        if (psx_mod_read_word(0x8002C8FCu) == 0x27BDFF48u) psx_mod_write_code_word(0x8002C8FCu, 0x27BDFF48u);
        if (psx_mod_read_word(0x8003D4D0u) == 0x27BDFFD0u) psx_mod_write_code_word(0x8003D4D0u, 0x27BDFFD0u);
    }
    c691_words(s_c691_cull, C691_NW, want, "culling (camera footprint)");
    c691_words(s_c691_more, 2, want, "camera / sky");
}
/* the footprint mask: cells within the ground half-extents (x 0.64 h, z 0.5 h, 512 x 240 at H 256 with Driver 1's 1.6 x row) + 1 */
static int32_t s_c691_cx = -1, s_c691_cz = -1, s_c691_cc = -1;
static void c691_mask_write(void) {
    if (!s_c691_mask) return;
    int32_t h = s_c691_h > 0 ? s_c691_h : c691_base_h();
    int32_t cx = (h * 64 / 100 + 2999) / 3000 + 1, cz = (h * 50 / 100 + 2999) / 3000 + 1;
    int32_t xw = (int32_t)psx_mod_read_word(0x800933F8u), c = (xw >= 3 && xw <= 27) ? (xw - 1) / 2 : 9;
    if (cx > c) cx = c;
    if (cz > c) cz = c;
    if (cx == s_c691_cx && cz == s_c691_cz && c == s_c691_cc) return;
    for (int32_t r = 0; r < 27; r++)
        for (int32_t k = 0; k < 32; k += 4) {
            uint32_t w = 0;
            for (int32_t b = 0; b < 4; b++) {
                int32_t col = k + b;
                if (col < 27 && abs(r - c) <= cz && abs(col - c) <= cx) w |= 1u << (8 * b);
            }
            psx_mod_write_word(s_c691_mask + 32u * (uint32_t)r + (uint32_t)k, w);
        }
    s_c691_cx = cx; s_c691_cz = cz; s_c691_cc = c;
    static int lg;
    if (lg++ < 6) fprintf(stdout, "driver.chicago: C691 cell mask %d x %d cells round the camera cell (height %d, window %d)\n",
                          (int)(2 * cx + 1), (int)(2 * cz + 1), (int)h, (int)xw);
}
/* vblank: the code words + the planes + the mask */
static void c691_vblank(void) {
    static int applied;
    if (!c691_on()) return;
    int on = c691_gta_now();
    if (on || applied) c691_group(on);                       /* never before the exe is in RAM (boot) */
    applied = on;
    if (on) { c691_planes(); c691_mask_write(); }
}
/* r2 (Strategy 27.11., fan_city NY night / Miami: towers taller than the camera filled the view, a lamp glow on a roof beside the
 * camera): the camera rises over the tallest scenery under its footprint. Driver 1's cell walk (as c204_plugin.c scenery_boxes:
 * cell heads 0x800970E0, list 0x800970D4, objects 0x80097108 + the event objects) over the footprint cells, each object's
 * collision boxes (model +0x20; top = -(object y + box y) + box height / 2, y down) -> the highest top (up) inside the footprint.
 * Height = max(base + zoom, top - car + CHI_C691_CLEAR (default 1500)), at most CHI_C691_HMAX (default 12000); rises fast (1/4
 * per frame), sinks slowly (1/24). Host-only (M8: the same walk in guest code). */
static int c691_gptr(uint32_t a) { uint32_t p = a & 0x1FFFFFFFu; return (p >= 0x10000u && p < 0x200000u) || (p >= 0x1F000000u && p < 0x1F800000u); }
static int32_t c691_obj_top(uint32_t obj, int32_t x0, int32_t x1, int32_t z0, int32_t z1) {
    int32_t ox = (int32_t)psx_mod_read_word(obj), oy = (int32_t)psx_mod_read_word(obj + 4u), oz = (int32_t)psx_mod_read_word(obj + 8u);
    if (ox == (int32_t)0xFD46FEC0) return INT32_MIN;               /* smashed */
    uint32_t mdl = psx_mod_read_word(0x80115600u + 4u * (uint32_t)psx_mod_read_half(obj + 0xEu));
    if (!c691_gptr(mdl)) return INT32_MIN;
    int32_t r = (int16_t)psx_mod_read_half(mdl + 8u);
    if (ox + r < x0 || ox - r > x1 || oz + r < z0 || oz - r > z1) return INT32_MIN;
    uint32_t coll = psx_mod_read_word(mdl + 0x20u);
    if (!coll || !c691_gptr(coll)) return INT32_MIN;
    int32_t n = (int32_t)psx_mod_read_word(coll), best = INT32_MIN;
    if (n <= 0 || n > 64) return INT32_MIN;
    for (int32_t i = 0; i < n; i++) {
        uint32_t b = coll + 4u + 20u * (uint32_t)i;
        int32_t by = (int16_t)psx_mod_read_half(b + 4u), bh = (int16_t)psx_mod_read_half(b + 16u);
        int32_t top = -(oy + by) + bh / 2;
        if (top > best) best = top;
    }
    return best;
}
static int32_t c691_scenery_top(int32_t x, int32_t z, int32_t hx, int32_t hz) {
    int32_t N = (int32_t)psx_mod_read_word(0x8009733Cu), W = (int32_t)psx_mod_read_word(0x80096A24u);
    uint32_t heads = psx_mod_read_word(0x800970E0u), list = psx_mod_read_word(0x800970D4u), objs = psx_mod_read_word(0x80097108u);
    if (N <= 0 || W <= 0 || !c691_gptr(heads) || !c691_gptr(list) || !c691_gptr(objs)) return INT32_MIN;
    int32_t xo = (int32_t)psx_mod_read_word(0x80097398u), zo = (int32_t)psx_mod_read_word(0x80097368u), best = INT32_MIN;
    int32_t x0 = x - hx, x1 = x + hx, z0 = z - hz, z1 = z + hz;
    int32_t cx0 = (x0 + xo) / 3000 - 1, cx1 = (x1 + xo) / 3000 + 1, cz0 = (z0 + zo) / 3000 - 1, cz1 = (z1 + zo) / 3000 + 1;
    for (int32_t cx = cx0; cx <= cx1; cx++)
        for (int32_t cz = cz0; cz <= cz1; cz++) {
            if (cx < 0 || cz < 0) continue;
            int32_t rx = cx / N, rz = cz / N, q = (rx & 1) + (rz & 1) * 2;
            if ((int32_t)psx_mod_read_word(0x8009E734u + 4u * (uint32_t)q) != rx + rz * (W / N)) continue;
            uint32_t e = psx_mod_read_half(heads + 2u * (uint32_t)(q * N * N + (cx - rx * N) + (cz - rz * N) * N));
            for (int guard = 0; e != 0xFFFFu && guard < 0x128; guard++) {
                uint32_t le = list + 4u * e;
                int32_t t = c691_obj_top(objs + 16u * psx_mod_read_half(le), x0, x1, z0, z1);
                if (t > best) best = t;
                e = psx_mod_read_half(le + 2u);
            }
        }
    int32_t ne = (int32_t)psx_mod_read_word(0x800971D0u);
    for (int32_t k = 0; k < ne && k < 64; k++) {
        int32_t t = c691_obj_top(0x800A7ABCu + 16u * (uint32_t)k, x0, x1, z0, z1);
        if (t > best) best = t;
    }
    return best;
}
/* post-physics hook (every game frame): the camera */
static void c691_frame(void) {
    if (!c691_on()) return;
    if (!c691_gta_now()) {
        if (s_c691_was && psx_mod_read_byte(0x80096899u) != 1u) {   /* turned off in live play: Driver 1's chase camera back */
            psx_mod_write_byte(0x80096897u, (uint8_t)s_c691_mode0);
            psx_mod_write_byte(0x80097658u, 1u);
        }
        s_c691_was = 0; s_c691_h = 0; s_c691_y = 0; s_c691_lx = s_c691_lz = 0;
        return;
    }
    if (!s_c691_was) {
        uint8_t m = psx_mod_read_byte(0x80096897u);
        s_c691_mode0 = m == 5u ? 0 : m;
        s_c691_was = 1;
        fprintf(stdout, "driver.chicago: C691 GTA VIEW camera on (height %d)\n", (int)c691_base_h());
    }
    const uint32_t car = 0x8009B0A4u;
    int32_t x = (int32_t)psx_mod_read_word(car + 0x18u), y = (int32_t)psx_mod_read_word(car + 0x1Cu), z = (int32_t)psx_mod_read_word(car + 0x20u);   /* y up */
    int32_t base = c691_base_h(), ws = (int32_t)psx_mod_read_word(car + 0x104u);
    static int zp = -1, zs = -1, rot = -1;
    if (zp < 0) { zp = c5_env("CHI_C691_ZOOM", 250); zs = c5_env("CHI_C691_ZS", 0x60000); if (zs < 1) zs = 1; rot = c5_env("CHI_C691_ROT", 0); }
    int64_t sp = ws < 0 ? -(int64_t)ws : ws;
    if (sp > zs) sp = zs;
    int32_t want = base + (int32_t)((int64_t)base * zp / 1000 * sp / zs);
    static int clear = -1, hmax = -1;
    if (clear < 0) { clear = c5_env("CHI_C691_CLEAR", 1500); hmax = c5_env("CHI_C691_HMAX", 12000); if (hmax < 3000) hmax = 3000; }
    {   int32_t hh = s_c691_h > want ? s_c691_h : want;          /* r2: over the tallest scenery under the footprint */
        int32_t top = c691_scenery_top(x, z, hh * 82 / 100 + 600, hh * 68 / 100 + 600);   /* footprint + look-ahead */
        if (top != INT32_MIN && top - y + clear > want) want = top - y + clear;
        if (want > hmax) want = hmax; }
    if (s_c691_h <= 0) s_c691_h = want;
    s_c691_h += (want - s_c691_h) / (want > s_c691_h ? 4 : 24);   /* rises fast (towers), sinks slowly; no pumping on bumps */
    int32_t yaw = 0;
    if (rot) {                                                    /* option B: heading-up (the car matrix's forward x / z) */
        int16_t fx = (int16_t)psx_mod_read_half(car + 8u), fz = (int16_t)psx_mod_read_half(car + 20u);
        yaw = -(int32_t)lround(atan2((double)fx, (double)fz) * 2048.0 / 3.14159265358979) & 4095;   /* camera yaw = -heading */
    }
    psx_mod_write_byte(0x80096897u, 5u);                         /* Driver 1's fixed camera */
    psx_mod_write_byte(0x80097658u, 0u);                         /* not turning to a target: our angles */
    psx_mod_write_half(0x80096C48u, 1024u);                      /* pitch: straight down */
    psx_mod_write_half(0x80096C4Au, (uint16_t)yaw);
    psx_mod_write_half(0x80096C4Cu, 0u);
    /* the camera is placed before the next physics step, so it frames the car one game frame late: + this frame's motion; then a
     * look-ahead (CHI_C691_LEAD game frames of motion, default 8, capped at 0.18 x height, smoothed) = more road ahead at speed.
     * Camera y follows the car smoothed (1/6 per frame): hills are followed, a jump shows the car rising towards the camera. */
    static int lead = -1;
    if (lead < 0) lead = c5_env("CHI_C691_LEAD", 8);
    int32_t dx = x - s_c691_px, dz = z - s_c691_pz;
    if (s_c691_y == 0 || dx > 4000 || dx < -4000 || dz > 4000 || dz < -4000) { dx = dz = 0; s_c691_lx = s_c691_lz = 0; s_c691_y = y; }
    s_c691_px = x; s_c691_pz = z;
    int32_t cap = s_c691_h * 18 / 100, tx = dx * lead, tz = dz * lead;
    int64_t m2 = (int64_t)tx * tx + (int64_t)tz * tz;
    if (m2 > (int64_t)cap * cap) { double f = cap / sqrt((double)m2); tx = (int32_t)(tx * f); tz = (int32_t)(tz * f); }
    s_c691_lx += (tx - s_c691_lx) / 8; s_c691_lz += (tz - s_c691_lz) / 8;
    s_c691_y += (y - s_c691_y) / 6;
    psx_mod_write_word(0x8008A8F0u, (uint32_t)(x + dx + s_c691_lx));
    psx_mod_write_word(0x8008A8F4u, (uint32_t)(-s_c691_y - s_c691_h));   /* car y is up, the camera's y is down */
    psx_mod_write_word(0x8008A8F8u, (uint32_t)(z + dz + s_c691_lz));
}

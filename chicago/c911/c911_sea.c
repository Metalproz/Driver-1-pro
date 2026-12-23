/* C911 (Infrastructure #415, 23.12., user probe 83 Chicago lake 133010 / 133013: with Extra draw on, the lake ends at a jagged
 * stair edge 16-24k out and the dome's dark lower band shows between it and the skyline; 'the water should stay on top of it
 * so the gap doesn't show, I don't want the skybox to change').
 * CHI_C911=1 (runtime, default OFF, acts only while Extra draw owns the window): one flat sheet of open water, out to the
 * horizon, drawn right after the sky dome and before everything else (it is spliced into the dome's ordering table slot behind
 * the dome's last packet). Every tile, quay, house and the level's own water tiles draw over it: it can only show where the
 * frame showed the dome below the horizon. Never a change to the dome's packets.
 *  Where: assets/<city>/c911_sea.bin (chicago/c911_sea.py, package CHI_C911=1), made from the level itself: rectangles that
 *    cover the level's own water + the empty outside of the map nearer to open lake / sea than to land; the outermost ones run
 *    to the horizon. Las Vegas and the multiplayer cut-outs: only the level's own water. No file = nothing. Drawn as compass
 *    wedges marched over a 1500 cell map of them (at most 130 quads in 8000 shore views; the rectangles one by one: 800).
 *  Look (round 2): the level's own water texture (tile = the near water's 3000 grid, same corners), its ripple contrast fading
 *    with the distance to the plain mean colour (C911_Z0 .. C911_Z1), so no edge where the near tiles end and no far shimmer.
 *    One faded quad = the texture darkened to k x its colour word + a flat additive quad with the rest (1 - k) x mean: two
 *    PS1 primitives, no VRAM. The engine's own water tiles beyond C911_Z0 get the same fade (their colour word + one additive
 *    quad behind them in the chain), the plain wedges below carry the mean colour out to the horizon.
 *    Texture and corners come from the water tile's own model, the colour from the frame's brightness word (as the engine's
 *    tiles), read again at every new ride, so day / night / dusk / rain follow; the steps are matched to the mean the 5-bit
 *    frame buffer really shows.
 * Driver 2 has no water polygons there (sky.c PlotHorizonMDL: its mirrored dome shows): beyond Driver 2 by user decision.
 * Host-only code; PS1 path (M8): the same rectangle list in the level, projected with the GTE after near clipping, 80-
 * 230 packets a frame (textured + additive quads, C911_PRIMS at most). No guest state besides the frame's packets. */
extern uint16_t gpu_vram_peek(int x, int y);
int  pgxp_enabled(void);
void pgxp_store_gte_reg(uint32_t addr, uint8_t reg);
void pgxp_test_seed_gte_sxy(uint32_t index, uint32_t packed, int32_t x16, int32_t y16, uint16_t z, int valid);
int  pgxp_load_precise_word(uint32_t addr, uint32_t packed, int32_t* x16, int32_t* y16, uint16_t* z);
void pgxp_test_get_gte_sxy(uint32_t index, uint32_t* packed, int32_t* x16, int32_t* y16, uint16_t* z, uint8_t* valid);
#define C911_MAX 2048
#define C911_PRIMS 400                 /* packets a frame at most (< 13 KB) */
#define C911_Z0 9000.0                 /* the ripples fade from here ... */
#define C911_Z1 45000.0                /* ... to the plain colour here */
#define C911_Z2 21000.0                /* stretched tiles beyond */
#define C911_FAN 128                   /* compass wedges */
#define C911_F0 40000.0                /* the end of the draw range ... */
#define C911_F1 58000.0                /* ... and where the wedges start */
#define C911_K 8                       /* contrast steps */
#define C911_SLOT 0x41FCu              /* DrawSkyDome's ordering table slot (the last one = drawn first) */
static int c911_on(void) { static int v = -1; return c5_sw("CHI_C911", &v); }
static int c911_log(void) { static int v = -1; return c5_sw("CHI_C911_LOG", &v); }
static int32_t s_c911_r[C911_MAX][4], s_c911_y;       /* x0 z0 x1 z1, water height (y down) */
static int s_c911_n, s_c911_city = -9;
static int s_c911_have;
static uint32_t s_c911_cw, s_c911_tp, s_c911_cl;       /* the near water's tile colour, texture page, palette */
static uint16_t s_c911_uv[2][2];                       /* its texture corner at [z max][x max] of a 3000 tile */
static int32_t s_c911_gx, s_c911_gz;                   /* the 3000 grid's phase (0 / 1500) */
static uint16_t s_c911_h[3][32]; static int s_c911_hn; /* texels per 5-bit level */
static uint32_t s_c911_mul[C911_K + 1], s_c911_add[C911_K + 1];   /* step k: texture colour word, additive colour; [0] = plain mean */
static uint8_t* s_c911_map; static int32_t s_c911_mx, s_c911_mz; static int s_c911_mw, s_c911_mh;   /* open water per 1500 cell */
static uint32_t s_c911_fc = 0xFFFFFFFFu, s_c911_var;
static int32_t s_c911_tm, s_c911_tx, s_c911_tz;        /* the water tile's model, its 3000 grid's phase (asset) */
static void c911_load(void) {
    if (s_c911_city == s_assets_city) return;
    s_c911_city = s_assets_city; s_c911_n = 0; s_c911_have = 0;
    const char* t = getenv("CHI_C911_DIR"); char tb[256];  /* test aid: DIR/c911_<set>.bin instead of the package's file */
    if (t && *t) snprintf(tb, sizeof tb, "%s/c911_%d.bin", t, s_c911_city);
    FILE* f = fopen(t && *t ? tb : apath("c911_sea.bin"), "rb");
    uint8_t h[24];
    if (f && fread(h, 1, 24, f) == 24u && !memcmp(h, "C911", 4)) {
        int n = (int)le32(h + 8);
        s_c911_y = (int32_t)le32(h + 4); s_c911_tm = (int32_t)le32(h + 12); s_c911_tx = (int32_t)le32(h + 16); s_c911_tz = (int32_t)le32(h + 20);
        uint8_t b[16];
        if (n > 0 && n <= C911_MAX)
            while (s_c911_n < n && fread(b, 1, 16, f) == 16u) {
                for (int k = 0; k < 4; k++) s_c911_r[s_c911_n][k] = (int32_t)le32(b + 4 * k);
                s_c911_n++;
            }
    }
    if (f) fclose(f);
    int32_t b0 = INT32_MAX, b1 = INT32_MIN, d0 = INT32_MAX, d1 = INT32_MIN;               /* the bitmap: every finite edge */
    for (int i = 0; i < s_c911_n; i++) for (int k = 0; k < 4; k++) {
        int32_t v = s_c911_r[i][k];
        if (v < -4000000 || v > 4000000) continue;
        if (k & 1) { if (v < d0) d0 = v; if (v > d1) d1 = v; } else { if (v < b0) b0 = v; if (v > b1) b1 = v; }
    }
    free(s_c911_map); s_c911_map = NULL; s_c911_mw = s_c911_mh = 0;
    if (s_c911_n && b0 < b1 && d0 < d1) {
        s_c911_mx = 1500 * (int32_t)floor(b0 / 1500.0) - 60000; s_c911_mz = 1500 * (int32_t)floor(d0 / 1500.0) - 60000;
        int w = (b1 - s_c911_mx + 60000) / 1500, h2 = (d1 - s_c911_mz + 60000) / 1500;
        if (w <= 2048 && h2 <= 2048 && (s_c911_map = calloc((size_t)w * h2, 1)) != NULL) {
            s_c911_mw = w; s_c911_mh = h2;
            for (int i = 0; i < s_c911_n; i++) {                                          /* a cell counts when its centre is covered */
                double q[4]; for (int k = 0; k < 4; k++) q[k] = (s_c911_r[i][k] - (k & 1 ? s_c911_mz : s_c911_mx) - 750) / 1500.0;
                int x0 = q[0] < 0 ? 0 : (int)ceil(q[0]), z0 = q[1] < 0 ? 0 : (int)ceil(q[1]);
                for (int z = z0; z < h2 && z <= q[3]; z++) for (int x = x0; x < w && x <= q[2]; x++) s_c911_map[(size_t)z * w + x] = 1;
            }
        }
    }
    fprintf(stdout, "driver.chicago: C911 far water: %d sheets (set %d, height %d)\n", s_c911_n, s_c911_city, (int)s_c911_y); fflush(stdout);
}
typedef struct { double m[9], v[9], cam[3], h, ox, oy; } C911Cam;
static int c911_cam(struct CPUState* cpu, C911Cam* c) {
    for (uint32_t k = 0; k < 9u; k++) c->m[k] = (int16_t)psx_mod_read_half(0x800BBE84u + 2u * k) / 4096.0;
    for (uint32_t k = 0; k < 3u; k++) c->cam[k] = (int32_t)psx_mod_read_word(0x8008A8F0u + 4u * k);
    const double* M = c->m;
    double dt = M[0] * (M[4] * M[8] - M[5] * M[7]) - M[1] * (M[3] * M[8] - M[5] * M[6]) + M[2] * (M[3] * M[7] - M[4] * M[6]);
    if (fabs(dt) < 1e-6) return 0;
    c->v[0] = (M[4] * M[8] - M[5] * M[7]) / dt; c->v[1] = (M[2] * M[7] - M[1] * M[8]) / dt; c->v[2] = (M[1] * M[5] - M[2] * M[4]) / dt;
    c->v[3] = (M[5] * M[6] - M[3] * M[8]) / dt; c->v[4] = (M[0] * M[8] - M[2] * M[6]) / dt; c->v[5] = (M[2] * M[3] - M[0] * M[5]) / dt;
    c->v[6] = (M[3] * M[7] - M[4] * M[6]) / dt; c->v[7] = (M[1] * M[6] - M[0] * M[7]) / dt; c->v[8] = (M[0] * M[4] - M[1] * M[3]) / dt;
    c->h = (double)(cpu->gte_ctrl[26] & 0xFFFFu);
    c->ox = (int32_t)cpu->gte_ctrl[24] / 65536.0; c->oy = (int32_t)cpu->gte_ctrl[25] / 65536.0;
    if (c->h < 64.0) { c->h = 256.0; c->ox = 256.0; c->oy = 120.0; }
    return 1;
}
/* this frame's near water: the textured quads over the open water whose four corners are
 * points of the water plane's 1500 grid to the pixel; the texture with the most of them, near ones counting more */
static int c911_open(int32_t x, int32_t z) {                /* open water at the 1500 cell whose low corner this is */
    int i = (x - s_c911_mx) / 1500, j = (z - s_c911_mz) / 1500;
    return x >= s_c911_mx && z >= s_c911_mz && i < s_c911_mw && j < s_c911_mh && s_c911_map[(size_t)j * s_c911_mw + i];
}
static int c911_wide(int32_t x, int32_t z) {               /* the same, any point; past the map = as its outer edge */
    x = x < s_c911_mx ? s_c911_mx : x > s_c911_mx + 1500 * s_c911_mw - 1 ? s_c911_mx + 1500 * s_c911_mw - 1 : x;
    z = z < s_c911_mz ? s_c911_mz : z > s_c911_mz + 1500 * s_c911_mh - 1 ? s_c911_mz + 1500 * s_c911_mh - 1 : z;
    return c911_open(x, z);
}
/* the packet's corners as points of the 1500 grid (g = x0 z0 x1 z1, ci = corner index by [z max][x max]); 0 = no water tile */
static int c911_grid(const C911Cam* c, double hgt, uint32_t q, double tmax, int32_t* g, uint8_t* ci) {
    double X[4], Z[4], x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9;
    for (uint32_t i = 0; i < 4u; i++) {
        double sx = (int16_t)psx_mod_read_half(q + 8u + 8u * i), sy = (int16_t)psx_mod_read_half(q + 10u + 8u * i);
        double p = (sx + 0.5 - c->ox) / c->h, r = (sy + 0.5 - c->oy) / c->h, wy = c->v[3] * p + c->v[4] * r + c->v[5];
        if (wy < 0.012) return 0;                                               /* above / near the horizon */
        double t = hgt / wy;
        if (t > tmax) return 0;
        X[i] = 1500.0 * floor((c->cam[0] + t * (c->v[0] * p + c->v[1] * r + c->v[2])) / 1500.0 + 0.5);
        Z[i] = 1500.0 * floor((c->cam[2] + t * (c->v[6] * p + c->v[7] * r + c->v[8])) / 1500.0 + 0.5);
        double dx = X[i] - c->cam[0], dz = Z[i] - c->cam[2], d = c->m[6] * dx + c->m[7] * hgt + c->m[8] * dz;
        if (d < 100.0) return 0;                                                /* the grid point must land on the same pixel */
        double qx = c->ox + c->h * (c->m[0] * dx + c->m[1] * hgt + c->m[2] * dz) / d, qy = c->oy + c->h * (c->m[3] * dx + c->m[4] * hgt + c->m[5] * dz) / d;
        if (fabs(qx - sx - 0.5) > 1.6 || fabs(qy - sy - 0.5) > 1.6) return 0;
        if (X[i] < x0) x0 = X[i];
        if (X[i] > x1) x1 = X[i];
        if (Z[i] < z0) z0 = Z[i];
        if (Z[i] > z1) z1 = Z[i];
    }
    if (x1 - x0 < 1400.0 || x1 - x0 > 3100.0 || fabs((x1 - x0) - (z1 - z0)) > 1.0) return 0;
    int seen = 0;
    for (int i = 0; i < 4; i++) {
        if ((X[i] != x0 && X[i] != x1) || (Z[i] != z0 && Z[i] != z1)) return 0;
        int k = (Z[i] == z1) * 2 + (X[i] == x1);
        ci[k] = (uint8_t)i; seen |= 1 << k;
    }
    if (seen != 15) return 0;
    g[0] = (int32_t)x0; g[1] = (int32_t)z0; g[2] = (int32_t)x1; g[3] = (int32_t)z1;
    return 1;
}
/* the contrast steps: per channel a colour factor near k x the tile's and a 5-bit addend whose sum has the mean the tiles show */
static void c911_steps(int nw) {
    static struct { uint32_t cw, mul[C911_K + 1], add[C911_K + 1]; } ch[256];     /* per brightness, filled as they come */
    uint32_t key = s_c911_cw & 255u;
    if (nw) memset(ch, 0, sizeof ch);
    if (ch[key].cw == (s_c911_cw | 0x1000000u)) { memcpy(s_c911_mul, ch[key].mul, sizeof s_c911_mul); memcpy(s_c911_add, ch[key].add, sizeof s_c911_add); return; }
    for (int i = 0; i < 3; i++) {
        double cw = (double)((s_c911_cw >> (8 * i)) & 255u), mean = 0.0;
        for (int t = 0; t < 32; t++) { int v = (int)(t * 8 * cw / 128.0) >> 3; mean += s_c911_h[i][t] * (v > 31 ? 31 : v); }
        mean /= s_c911_hn;
        for (int k = 0; k <= C911_K; k++) {
            double want = cw * k / C911_K, best = 1e9; int bm = 0, ba = 0;
            int lo = k ? (int)(want * (k < 3 ? 0.6 : 0.88)) : 0, hi = k ? (int)(want * (k < 3 ? 1.6 : 1.12)) + (k < 3 ? 3 : 1) : 0;   /* the faint steps have few 5-bit levels */
            if (k == C911_K) lo = hi = (int)cw;
            for (int m = lo; m <= hi; m++) {
                double e = 0.0; int a;
                for (int t = 0; t < 32; t++) { int v = (t * 8 * m / 128) >> 3; e += s_c911_h[i][t] * (v > 31 ? 31 : v); }
                e /= s_c911_hn; a = k == C911_K ? 0 : (int)floor(mean - e + 0.5);
                if (a < 0) a = 0;
                double er = fabs(e + a - mean) + (want > 0.0 ? 0.3 * fabs(m - want) / want : 0.0);
                if (er < best) { best = er; bm = m; ba = a; }
            }
            if (!i) s_c911_mul[k] = s_c911_add[k] = 0u;
            s_c911_mul[k] |= (uint32_t)(bm > 255 ? 255 : bm) << (8 * i); s_c911_add[k] |= (uint32_t)(ba * 8) << (8 * i);
        }
    }
    ch[key].cw = s_c911_cw | 0x1000000u; memcpy(ch[key].mul, s_c911_mul, sizeof s_c911_mul); memcpy(ch[key].add, s_c911_add, sizeof s_c911_add);
}
/* the water tile's texture from its own model (model table, texture_pages 0x80086F30, texture_cluts 0x80087030; Driver 1's
 * textured quad: type, page, texture, -, 4 corners, 4 u v) and the frame's brightness word 0x800971A0: known from the first
 * frame of a ride, with no water tile in the picture */
static int c911_model(uint32_t* tp, uint32_t* cl, uint32_t* cw, uint16_t uv[2][2]) {
    if (s_c911_tm < 0 || s_c911_tm >= 2048) return 0;
    uint32_t m = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * (uint32_t)s_c911_tm) & 0x1FFFFFFFu, v, q;
    if (m < 0x10000u || m > 0x1FF000u || (m & 3u)) return 0;
    v = psx_mod_read_word(0x80000000u + m + 16u) & 0x1FFFFFFFu; q = psx_mod_read_word(0x80000000u + m + 20u) & 0x1FFFFFFFu;
    if (v < 0x10000u || v > 0x1FF000u || q < 0x10000u || q > 0x1FF000u || ((v | q) & 1u)) return 0;
    v |= 0x80000000u; q |= 0x80000000u;
    uint32_t page = psx_mod_read_byte(q + 1u), slot = 0; int16_t x[4], z[4]; int seen = 0;
    while (slot < 16u && psx_mod_read_byte(0x800BE4F8u + slot) != page) slot++;
    if (slot == 16u || page >= 128u) return 0;                                    /* its page is not loaded */
    for (uint32_t k = 0; k < 4u; k++) {
        uint32_t o = v + 8u * psx_mod_read_byte(q + 4u + k);
        x[k] = (int16_t)psx_mod_read_half(o); z[k] = (int16_t)psx_mod_read_half(o + 4u);
        if (psx_mod_read_half(o + 2u)) return 0;                                  /* flat, or it is no water tile */
    }
    int mx = (x[0] + x[2]) / 2, mz = (z[0] + z[2]) / 2;                           /* corners 0 and 2 lie across */
    for (uint32_t k = 0; k < 4u; k++) { uv[z[k] > mz][x[k] > mx] = (uint16_t)psx_mod_read_half(q + 8u + 2u * k); seen |= 1 << ((z[k] > mz) * 2 + (x[k] > mx)); }
    if (seen != 15) return 0;
    *tp = psx_mod_read_half(0x80086F30u + 2u * page) & 0x1FFu & ~0x60u;
    *cl = psx_mod_read_half(0x80087030u + 2u * (page * 32u + (psx_mod_read_byte(q + 2u) & 31u)));
    *cw = psx_mod_read_word(0x800971A0u) & 0xFFFFFFu;
    return *cl != 0u && *cw != 0u;
}
static void c911_colour(const C911Cam* c, uint32_t start, uint32_t end) {
    uint32_t tp = 0, cl = 0, cw = 0; uint16_t uv[2][2]; int32_t gx = s_c911_tx, gz = s_c911_tz; int fr = 1;
    if (!c911_model(&tp, &cl, &cw, uv)) {                                         /* else from the frame's packets */
    fr = 0;
    static struct { uint32_t cw, clut, tp, q; int n; double w; uint8_t ci[4]; int32_t g[4]; } g[16];
    int ng = 0;
    double hgt = s_c911_y - c->cam[1];
    for (uint32_t a = start, k = 0; a + 4u <= end && k < 40000u; k++) {
        uint32_t n = psx_mod_read_word(a) >> 24, q = a; int32_t r[4]; uint8_t ci[4];
        a += 4u * (n + 1u);
        if (n != 9u || a > end || (psx_mod_read_byte(q + 7u) & 0xFCu) != 0x2Cu || !c911_grid(c, hgt, q, 16000.0, r, ci)) continue;
        if (!c911_open(r[0], r[1]) || r[2] - r[0] < 2900) continue;
        double dx = 0.5 * (r[0] + r[2]) - c->cam[0], dz = 0.5 * (r[1] + r[3]) - c->cam[2], wt = 1.0 / (1.0 + (dx * dx + dz * dz) / 4e7);
        uint32_t cw = psx_mod_read_word(q + 4u) & 0xFFFFFFu, cl = psx_mod_read_half(q + 14u), tp = psx_mod_read_half(q + 22u) & ~0x60u;
        int j = 0;
        while (j < ng && !(g[j].cw == cw && g[j].clut == cl && g[j].tp == tp)) j++;
        if (j == 16) continue;
        if (j == ng) { ng++; g[j].cw = cw; g[j].clut = cl; g[j].tp = tp; g[j].n = 0; g[j].w = 0.0; g[j].q = q; memcpy(g[j].ci, ci, 4); memcpy(g[j].g, r, 16); }
        g[j].n++; g[j].w += wt;
    }
    int b = -1;
    for (int j = 0; j < ng; j++) if (b < 0 || g[j].w > g[b].w) b = j;
    if (b < 0) return;
    tp = g[b].tp; cl = g[b].clut; cw = g[b].cw;
    gx = ((g[b].g[0] % 3000) + 3000) % 3000; gz = ((g[b].g[1] % 3000) + 3000) % 3000;
    for (int k = 0; k < 4; k++) uv[k >> 1][k & 1] = (uint16_t)psx_mod_read_half(g[b].q + 12u + 8u * g[b].ci[k]);
    }
    uint32_t mode = (tp >> 7) & 3u; int ulo = 255, uhi = 0, vlo = 255, vhi = 0;
    for (int k = 0; k < 4; k++) {
        uint32_t t = uv[k >> 1][k & 1]; int u = t & 255u, v = t >> 8;
        if (u < ulo) ulo = u;
        if (u > uhi) uhi = u;
        if (v < vlo) vlo = v;
        if (v > vhi) vhi = v;
    }
    int px = (int)(tp & 15u) * 64, py = (int)((tp >> 4) & 1u) * 256, cx = (int)(cl & 63u) * 16, cy = (int)(cl >> 6) & 511;
    /* the texels: VRAM is read only for a new texture / palette place or area (a read can stall the renderer) */
    static uint32_t kuv, kar;
    uint32_t box = (uint32_t)(ulo | vlo << 8 | uhi << 16 | vhi << 24), ar = psx_mod_read_word(0x800972C0u); int nw = !s_c911_have;
    if (nw || tp != s_c911_tp || cl != s_c911_cl || box != kuv || ar != kar) {
        static uint16_t h[3][32]; int cnt = 0;
        memset(h, 0, sizeof h);
        for (int v = vlo; v <= vhi; v++) for (int u = ulo; u <= uhi; u++) {
            uint16_t w;
            if (mode == 0u) w = gpu_vram_peek(cx + ((gpu_vram_peek(px + (u >> 2), py + v) >> ((u & 3) * 4)) & 15), cy);
            else if (mode == 1u) w = gpu_vram_peek(cx + ((gpu_vram_peek(px + (u >> 1), py + v) >> ((u & 1) * 8)) & 255), cy);
            else w = gpu_vram_peek(px + u, py + v);
            if (!w) continue;
            for (int i = 0; i < 3; i++) h[i][(w >> (5 * i)) & 31]++;
            cnt++;
        }
        if (!cnt) return;
        memcpy(s_c911_h, h, sizeof h); s_c911_hn = cnt; kuv = box; kar = ar; nw = 1;
    }
    s_c911_gx = gx; s_c911_gz = gz;
    memcpy(s_c911_uv, uv, sizeof uv); s_c911_tp = tp; s_c911_cl = cl;
    if (nw || cw != s_c911_cw) { s_c911_cw = cw; c911_steps(nw); }
    if (c911_log() && !s_c911_have) fprintf(stdout, "driver.chicago: C911 water: tpage %X clut %X uv %04X %04X %04X %04X word %06X, plain %06X, from the %s, grid %d %d\n",
        (unsigned)tp, (unsigned)s_c911_cl, uv[0][0], uv[0][1], uv[1][0], uv[1][1], (unsigned)s_c911_cw, (unsigned)s_c911_add[0], fr ? "model" : "packets", (int)s_c911_gx, (int)s_c911_gz);
    s_c911_have = 1;
}
static int c911_step(double z) {                            /* contrast step at this depth */
    double k = (C911_Z1 - z) / (C911_Z1 - C911_Z0);
    return k >= 1.0 ? C911_K : k <= 0.0 ? 0 : (int)(k * C911_K + 0.5);
}
typedef struct { double x, y, z; } C911V;
static int c911_clip(const C911V* in, int n, C911V* out, double a, double b, double c, double d) {   /* keep a x + b y + c z + d >= 0 */
    int m = 0;
    for (int i = 0; i < n; i++) {
        const C911V* p = &in[i]; const C911V* q = &in[(i + 1) % n];
        double e = a * p->x + b * p->y + c * p->z + d, f = a * q->x + b * q->y + c * q->z + d;
        if (e >= 0.0) out[m++] = *p;
        if ((e >= 0.0) != (f >= 0.0)) { double t = e / (e - f); C911V r = { p->x + t * (q->x - p->x), p->y + t * (q->y - p->y), p->z + t * (q->z - p->z) }; out[m++] = r; }
    }
    return m;
}
/* test aid CHI_C911_CTL=FILE (read every frame): '0' = sheet off, 'm' = mask: the dome magenta, the sheet green */
static int c911_ctl(void) {
    static const char* f = (const char*)1; if (f == (const char*)1) { f = getenv("CHI_C911_CTL"); if (f && !*f) f = NULL; }
    int v = 0, ch;
    if (!f) return 0;
    FILE* h = fopen(f, "rb");
    if (!h) return 0;
    while ((ch = fgetc(h)) != EOF) v |= ch == '0' ? 1 : ch == 'm' ? 2 : 0;
    fclose(h);
    return v;
}
/* the additive half of a faded quad at a (strip order); returns its last packet (linked inside). gpu.c draws a see-through flat
 * quad whose whole-pixel corners form a rectangle as a 2D box on whole pixels, up to 1 pixel beside the textured half with its
 * exact corners (dark / bright outlines, seen in OpenGL): such a one goes out as two triangles */
static uint32_t c911_flat(uint32_t a, uint32_t add, const uint32_t xy[4], const int32_t f[4][2], const uint16_t z[4], int px, int* np) {
    static const uint8_t id[2][4] = { { 0, 1, 2, 3 }, { 2, 1, 3, 0 } };
    int16_t x[4], y[4]; int box = 1, n = 4;
    for (int k = 0; k < 4; k++) { x[k] = (int16_t)xy[k]; y[k] = (int16_t)(xy[k] >> 16); }
    for (int k = 0; k < 4; k++) box &= (x[k] == x[0] || x[k] == x[3]) && (y[k] == y[0] || y[k] == y[3]);
    if (box) n = 3;
    for (int t = 0; t < 1 + box; t++) {
        if (t) { psx_mod_write_word(a, 4u << 24 | ((a + 20u) & 0xFFFFFFu)); a += 20u; }
        psx_mod_write_word(a + 4u, (box ? 0x22000000u : 0x2A000000u) | add);
        for (int k = 0; k < n; k++) {
            int i = id[t][k]; uint32_t o = a + 8u + 4u * (uint32_t)k;
            psx_mod_write_word(o, xy[i]);
            if (px && f[i][0] != INT32_MIN) { pgxp_test_seed_gte_sxy(0, xy[i], f[i][0], f[i][1], z[i], 1); pgxp_store_gte_reg(o, 12); }
        }
        psx_mod_write_word(a, (uint32_t)(n + 1) << 24); (*np)++;
    }
    return a;
}
#define C911_FLATEND(a) ((a) + 4u + 4u * (psx_mod_read_word(a) >> 24))
/* one faded quad (corners X, Y, depth V; order [z max][x max]): the darkened texture, then the rest of the mean added */
#define C911_QUAD(ST) { const int st_ = (ST); \
        uint32_t xy[4]; int32_t f[4][2]; uint16_t zz[4]; \
        for (int k = 0; k < 4; k++) { f[k][0] = (int32_t)lrint(X[k] * 65536.0); f[k][1] = (int32_t)lrint(Y[k] * 65536.0); xy[k] = ((uint32_t)(f[k][1] >> 16) << 16) | ((uint32_t)(f[k][0] >> 16) & 0xFFFFu); zz[k] = (uint16_t)(V[k] > 65535.0 ? 65535.0 : V[k]); } \
        { \
            uint32_t a = p; \
            psx_mod_write_word(a + 4u, 0x2C000000u | s_c911_mul[st_]); \
            for (uint32_t k = 0; k < 4u; k++) { \
                uint32_t o = a + 8u + 8u * k; \
                psx_mod_write_word(o, xy[k]); \
                psx_mod_write_word(o + 4u, (uint32_t)s_c911_uv[k >> 1][k & 1] | (k == 0u ? s_c911_cl << 16 : k == 1u ? (s_c911_tp | 0x20u) << 16 : 0u)); \
                if (px) { pgxp_test_seed_gte_sxy(0, xy[k], f[k][0], f[k][1], zz[k], 1); pgxp_store_gte_reg(o, 12); } \
            } \
            psx_mod_write_word(a, 9u << 24); \
            if (tail) psx_mod_write_word(tail, (psx_mod_read_word(tail) & 0xFF000000u) | (a & 0xFFFFFFu)); else first = a; \
            tail = a; p += 40u; np++; \
            if (s_c911_add[st_]) { \
                psx_mod_write_word(a, 9u << 24 | (p & 0xFFFFFFu)); \
                tail = c911_flat(p, s_c911_add[st_], xy, f, zz, px, &np); p = C911_FLATEND(tail); \
            } \
        } \
        }
static void c911_sea(struct CPUState* cpu) {
    if (!c911_on() || !chicago_active() || !psx_mod_game_started()) return;
    if (psx_mod_read_word(0x80093408u) != 1u || psx_mod_read_word(0x80093404u) <= 9u) return;   /* Extra draw's window */
    uint32_t fc = psx_mod_read_word(0x80097534u);
    if (fc == s_c911_fc) return;
    c911_load();
    if (!s_c911_n) return;
    uint32_t db = psx_mod_read_word(0x80097530u), p = psx_mod_read_word(db), ot = psx_mod_read_word(db + 4u), start = psx_mod_read_word(db + 8u);
    uint32_t ph = start & 0x1FFFFFFFu, bsz = ph == 0xD8600u || ph == 0xF6600u ? 0x1E000u : 0x50000u;
    if (p < start + 40u || p - start > bsz - 0xB000u) return;   /* the HUD's share stays free */
    /* the dome's packets at the head of its slot: fill TILE + its FT4s */
    uint32_t page = psx_mod_read_half(0x800974F8u) & 0x1Fu, slot = ot + C911_SLOT, last = 0, nq = 0;
    if (!page) page = 8u;
    for (uint32_t a = psx_mod_read_word(slot) & 0xFFFFFFu, k = 0; k < 400u && a >= start && a < p; k++) {
        uint32_t tag = psx_mod_read_word(a), n = tag >> 24, code = psx_mod_read_byte(a + 7u) & 0xFCu;
        if (n == 9u && code == 0x2Cu && (psx_mod_read_half(a + 22u) & 0x1Fu) == page) nq++;
        else if (!(n == 3u && code == 0x60u)) break;
        last = a; a = tag & 0xFFFFFFu;
    }
    if (!nq || !last) return;                            /* the dome is not in this frame yet */
    uint32_t var = psx_mod_read_word(0x80093620u);
    if (var != s_c911_var || (fc < s_c911_fc && (fc < 30u || s_c911_fc - fc > 600u))) s_c911_have = 0;   /* a new ride / state: day / night / weather may differ (not each step of a rewind) */
    s_c911_fc = fc; s_c911_var = var;
    int ctl = c911_ctl();
    if (ctl & 2) {
        for (uint32_t a = psx_mod_read_word(slot) & 0xFFFFFFu;; a = psx_mod_read_word(a) & 0xFFFFFFu) {
            if ((psx_mod_read_word(a) >> 24) == 9u) {
                uint32_t xy[4]; for (uint32_t k = 0; k < 4u; k++) xy[k] = psx_mod_read_word(a + 8u + 8u * k);
                psx_mod_write_word(a + 4u, 0x28FF00FFu);
                for (uint32_t k = 0; k < 8u; k++) psx_mod_write_word(a + 8u + 4u * k, k < 4u ? xy[k] : 0u);
            }
            if (a == last) break;
        }
    }
    if (ctl & 1) return;
    C911Cam c;
    if (!c911_cam(cpu, &c)) return;
    double hgt = s_c911_y - c.cam[1];
    if (hgt < 40.0 || !s_c911_map) return;                              /* at / under the surface (tunnels) */
    if (!s_c911_have || (fc & 7u) == 0u) c911_colour(&c, start, p);
    if (!s_c911_have) return;
    /* the engine's own water tiles of this frame; their colour word leads (it slides from frame to frame) */
    static struct { uint32_t q; int32_t g[4]; } tl[256]; int nt = 0;
    for (uint32_t a = start, k = 0; a + 4u <= p && k < 40000u && nt < 256; k++) {
        uint32_t n = psx_mod_read_word(a) >> 24, q = a; uint8_t ci[4];
        a += 4u * (n + 1u);
        if (n != 9u || a > p || (psx_mod_read_word(q + 12u) >> 16) != s_c911_cl || (psx_mod_read_byte(q + 7u) & 0xFCu) != 0x2Cu) continue;
        if ((psx_mod_read_half(q + 22u) & ~0x60u) != s_c911_tp || !c911_grid(&c, hgt, q, 60000.0, tl[nt].g, ci)) continue;
        if (!nt && (psx_mod_read_word(q + 4u) & 0xFFFFFFu) != s_c911_cw) { s_c911_cw = psx_mod_read_word(q + 4u) & 0xFFFFFFu; c911_steps(0); }
        tl[nt++].q = q;
    }
    if (!nt && s_c911_tm >= 0) {                           /* no water tile in the picture: the frame's brightness word */
        uint32_t cw = psx_mod_read_word(0x800971A0u) & 0xFFFFFFu;
        if (cw && cw != s_c911_cw) { s_c911_cw = cw; c911_steps(0); }
    }
    uint32_t col = ctl & 2 ? 0x00FF00u : s_c911_add[0];
    uint32_t first = 0, tail = 0; int np = 0;
    int px = pgxp_enabled(); uint32_t sw = 0; int32_t sx16 = 0, sy16 = 0; uint16_t sz = 0; uint8_t sv = 0;
    if (px) pgxp_test_get_gte_sxy(0, &sw, &sx16, &sy16, &sz, &sv);
    const double* M = c.m; const double G = 16.0;        /* pixels past the 512 x 240 frame */
    /* the plain water: compass wedges marched over the open water map from the camera outwards, each run of open water one quad
     * (a sample wider at both ends: it lies behind everything). Where the view leaves the draw range over open water (C911_F0 ..
     * C911_F1) no land behind it is drawn either: the run goes on to the horizon (land far across the lake showed as dark
     * dashes). Neighbours open from the camera to the horizon are merged */
    static double run[C911_PRIMS][4]; int nw = 0; uint8_t fw[C911_FAN];      /* angle 0, angle 1, near, far */
    {
        static double sc[C911_FAN + 1][2], dk[160]; static int nd = 0, kf;
        if (!nd) {
            for (int i = 0; i <= C911_FAN; i++) { sc[i][0] = sin(i * 6.283185307 / C911_FAN); sc[i][1] = cos(i * 6.283185307 / C911_FAN); }
            for (double d = 0.0; d < 200000.0 && nd < 159; d += d < 25000.0 ? 750.0 : d * 0.03) dk[nd++] = d;
            for (kf = 0; dk[kf] < C911_F1; ) kf++;                                       /* first sample past F1 */
        }
        uint8_t o[2][160]; int have = 0, full = -1;
        for (int i = 0; i <= C911_FAN; i++) {
            int in = 0;
            if (i < C911_FAN) {
                double s = sc[i][0] + sc[i + 1][0], k = sc[i][1] + sc[i + 1][1];
                in = 0.5 * (M[6] * s + M[8] * k) > 0.55;                                 /* in front (the view is 90 degrees wide) */
                fw[i] = (uint8_t)in;
                for (int j = 0; j < 5 && fw[i]; j++) { double d = 0.5 * (C911_F0 + (C911_F1 - C911_F0) * j / 4.0); fw[i] = (uint8_t)c911_wide((int32_t)(c.cam[0] + d * s), (int32_t)(c.cam[2] + d * k)); }
            }
            int all = 0;
            if (in) {
                for (int e = have ? 1 : 0; e < 2; e++) {
                    double X0 = (c.cam[0] - s_c911_mx) / 1500.0, Z0 = (c.cam[2] - s_c911_mz) / 1500.0, s = sc[i + e][0] / 1500.0, k = sc[i + e][1] / 1500.0;
                    for (int j = 0; j < nd; j++) {
                        int x = (int)(X0 + dk[j] * s), z = (int)(Z0 + dk[j] * k);
                        x = x < 0 ? 0 : x >= s_c911_mw ? s_c911_mw - 1 : x; z = z < 0 ? 0 : z >= s_c911_mh ? s_c911_mh - 1 : z;
                        o[e][j] = s_c911_map[(size_t)z * s_c911_mw + x];
                    }
                }
                all = fw[i];
                for (int j = 0; j < kf && all; j++) all = o[0][j] | o[1][j];
            }
            if (full >= 0 && (!all || i - full >= C911_FAN / 8) && nw < C911_PRIMS) {
                run[nw][0] = full; run[nw][1] = i; run[nw][2] = 0.0; run[nw++][3] = 8e6; full = -1;
            }
            if (all && full < 0) full = i;
            if (in && !all) for (int j = 0; j < nd && nw < C911_PRIMS; j++) {
                if (!(o[0][j] | o[1][j]) && !(fw[i] && j >= kf)) continue;
                int j0 = j ? j - 1 : 0;
                while (j < nd && ((o[0][j] | o[1][j]) || (fw[i] && j >= kf))) j++;
                run[nw][0] = i; run[nw][1] = i + 1; run[nw][2] = dk[j0]; run[nw++][3] = j == nd ? 8e6 : dk[j];
            }
            have = in; if (in) memcpy(o[0], o[1], sizeof o[0]);
        }
    }
    for (int r = 0; r < nw && np < C911_PRIMS; r++) {
        double fan[4][2];
        for (int e = 0; e < 2; e++) {
            double a = (run[r][e] + (e ? 0.006 : -0.006)) * 6.283185307 / C911_FAN, s = sin(a), k = cos(a);
            fan[e][0] = run[r][2] * s; fan[e][1] = run[r][2] * k; fan[3 - e][0] = run[r][3] * s; fan[3 - e][1] = run[r][3] * k;
        }
        C911V v[16], w[16];
        for (int i = 0; i < 4; i++) {
            double x = fan[i][0], z = fan[i][1];
            v[i].x = M[0] * x + M[1] * hgt + M[2] * z; v[i].y = M[3] * x + M[4] * hgt + M[5] * z; v[i].z = M[6] * x + M[7] * hgt + M[8] * z;
        }
        int n = c911_clip(v, 4, w, 0, 0, 1, -48.0);
        if (n >= 3) n = c911_clip(w, n, v, c.h, 0, c.ox + G, 0);
        if (n >= 3) n = c911_clip(v, n, w, -c.h, 0, 512.0 + G - c.ox, 0);
        if (n >= 3) n = c911_clip(w, n, v, 0, c.h, c.oy + G, 0);
        if (n >= 3) n = c911_clip(v, n, w, 0, -c.h, 240.0 + G - c.oy, 0);
        if (n < 3) continue;
        double X[16], Y[16], ar = 0.0;
        for (int i = 0; i < n; i++) { X[i] = c.ox + c.h * w[i].x / w[i].z; Y[i] = c.oy + c.h * w[i].y / w[i].z; }
        for (int i = 0; i < n; i++) { int j = (i + 1) % n; ar += X[i] * Y[j] - X[j] * Y[i]; }
        if (fabs(ar) < 1.0) continue;                         /* under half a pixel */
        for (int i = 1; i + 1 < n && np < C911_PRIMS; i += 2) {              /* fan of quads (last one a triangle) */
            int q = i + 2 < n, id[4] = { i, i + 1, 0, i + 2 };                /* 0 i i+1 i+2 -> strip order i, i+1, 0, i+2 */
            uint32_t a = p, words = q ? 5u : 4u;
            psx_mod_write_word(a + 4u, (q ? 0x28000000u : 0x20000000u) | col);
            for (uint32_t k = 0; k < words - 1u; k++) {
                double x = X[id[k]], y = Y[id[k]];
                int ix = (int)floor(x), iy = (int)floor(y);
                uint32_t xy = ((uint32_t)iy << 16) | ((uint32_t)ix & 0xFFFFu);
                psx_mod_write_word(a + 8u + 4u * k, xy);
                if (px) {
                    double zz = w[id[k]].z; uint16_t z16 = (uint16_t)(zz > 65535.0 ? 65535.0 : zz);
                    pgxp_test_seed_gte_sxy(0, xy, (int32_t)lrint(x * 65536.0), (int32_t)lrint(y * 65536.0), z16, 1);
                    pgxp_store_gte_reg(a + 8u + 4u * k, 12);
                }
            }
            psx_mod_write_word(a, words << 24);
            if (tail) psx_mod_write_word(tail, (psx_mod_read_word(tail) & 0xFF000000u) | (a & 0xFFFFFFu)); else first = a;
            tail = a; p += 4u * (words + 1u); np++;
        }
    }
    int nf = np, nn = 0;
    if (!(ctl & 2)) {
        /* the engine's own water tiles: which cells they cover, and the same fade beyond C911_Z0 */
        static uint8_t cov[64][64];                      /* 1500 cells around the camera (x 48000 each way) */
        int32_t cx0 = 1500 * ((int32_t)floor(c.cam[0] / 1500.0) - 32), cz0 = 1500 * ((int32_t)floor(c.cam[2] / 1500.0) - 32);
        memset(cov, 0, sizeof cov);
        for (int t = 0; t < nt; t++) {
            uint32_t q = tl[t].q, tag = psx_mod_read_word(q); const int32_t* g = tl[t].g;
            for (int32_t z = g[1]; z < g[3]; z += 1500) for (int32_t x = g[0]; x < g[2]; x += 1500) {
                int i = (x - cx0) / 1500, j = (z - cz0) / 1500;
                if (x >= cx0 && z >= cz0 && i < 64 && j < 64) cov[j][i] = 1;
            }
            double dx = 0.5 * (g[0] + g[2]) - c.cam[0], dz = 0.5 * (g[1] + g[3]) - c.cam[2];
            int st = c911_step(M[6] * dx + M[7] * hgt + M[8] * dz);
            if (st == C911_K || np + 2 > C911_PRIMS || (psx_mod_read_word(q + 4u) & 0xFFFFFFu) != s_c911_cw) continue;
            uint32_t tp = psx_mod_read_half(q + 22u);
            psx_mod_write_word(q + 4u, (psx_mod_read_word(q + 4u) & 0xFF000000u) | s_c911_mul[st]);
            psx_mod_write_word(q + 20u, (psx_mod_read_word(q + 20u) & 0xFFFFu) | ((tp & ~0x60u) | 0x20u) << 16);
            uint32_t xy[4]; int32_t f[4][2]; uint16_t zz[4];
            for (uint32_t i = 0; i < 4u; i++) {
                xy[i] = psx_mod_read_word(q + 8u + 8u * i);
                if (!px || !pgxp_load_precise_word(q + 8u + 8u * i, xy[i], &f[i][0], &f[i][1], &zz[i])) f[i][0] = INT32_MIN;
            }
            uint32_t e = c911_flat(p, s_c911_add[st], xy, f, zz, px, &np);
            psx_mod_write_word(e, (psx_mod_read_word(e) & 0xFF000000u) | (tag & 0xFFFFFFu)); psx_mod_write_word(q, (tag & 0xFF000000u) | (p & 0xFFFFFFu));
            p = C911_FLATEND(e); nn++;
        }
        /* the wedges past the band: the faintest step, so the colour is as smooth as the tiles' own (a plain 5-bit colour jumps) */
        for (int i = 0; i < C911_FAN; i += C911_FAN / 32) {
            int ok = 1;
            for (int k = 0; k < C911_FAN / 32; k++) ok &= fw[i + k];
            for (int ring = 0; ring < 3 && ok && np + 3 <= C911_PRIMS; ring++) {
                static const double RR[4] = { 42000.0, 75000.0, 160000.0, 2000000.0 };
                double X[4], Y[4], V[4]; int vis = 0;
                for (int k = 0; k < 4; k++) {
                    double a = (i + (k & 1) * (C911_FAN / 32)) * 6.283185307 / C911_FAN, d = RR[ring + (k >> 1)], dx = d * sin(a), dz = d * cos(a);
                    V[k] = M[6] * dx + M[7] * hgt + M[8] * dz;
                    if (V[k] < 8000.0) { vis = -9; break; }
                    X[k] = c.ox + c.h * (M[0] * dx + M[1] * hgt + M[2] * dz) / V[k]; Y[k] = c.oy + c.h * (M[3] * dx + M[4] * hgt + M[5] * dz) / V[k];
                    if (X[k] > -40.0 && X[k] < 552.0) vis++;
                }
                if (vis > 0 && fabs(X[1] - X[0]) < 900.0) C911_QUAD(1)
            }
        }
        /* the band past them: 3000 tiles (6000 ones, the texture stretched, beyond C911_Z2), nearest rows first */
        for (int big = 0; big < 2; big++) {
            int32_t S = big ? 6000 : 3000, bx = S * (int32_t)floor((c.cam[0] - s_c911_gx) / S) + s_c911_gx, bz = S * (int32_t)floor((c.cam[2] - s_c911_gz) / S) + s_c911_gz;
            int N = (int)(C911_Z1 / S) + 2;
            for (int j = -N; j <= N; j++) for (int i = -N; i <= N && np + 3 <= C911_PRIMS; i++) {
                int32_t x = bx + i * S, z = bz + j * S; double bcx = 6000.0 * floor((x - s_c911_gx) / 6000.0) + s_c911_gx + 3000.0, bcz = 6000.0 * floor((z - s_c911_gz) / 6000.0) + s_c911_gz + 3000.0;
                double zb = M[6] * (bcx - c.cam[0]) + M[7] * hgt + M[8] * (bcz - c.cam[2]);
                if ((zb > C911_Z2) != big || zb > C911_Z1) continue;         /* the 6000 cell decides, so both sizes meet */
                double X[4], Y[4], V[4], lx = 1e9, hx = -1e9, ly = 1e9, hy = -1e9; int ok = 1;
                for (int k = 0; k < 4 && ok; k++) {
                    double dx = x + (k & 1) * S - c.cam[0], dz = z + (k >> 1) * S - c.cam[2];
                    V[k] = M[6] * dx + M[7] * hgt + M[8] * dz;
                    if (V[k] < 400.0) { ok = 0; break; }
                    X[k] = c.ox + c.h * (M[0] * dx + M[1] * hgt + M[2] * dz) / V[k]; Y[k] = c.oy + c.h * (M[3] * dx + M[4] * hgt + M[5] * dz) / V[k];
                    if (X[k] < lx) lx = X[k];
                    if (X[k] > hx) hx = X[k];
                    if (Y[k] < ly) ly = Y[k];
                    if (Y[k] > hy) hy = Y[k];
                }
                if (!ok || hx < 0.0 || lx > 512.0 || hy < 0.0 || ly > 240.0 || hx - lx > 1000.0 || hy - ly > 500.0) continue;
                int st = c911_step(M[6] * (x + S / 2 - c.cam[0]) + M[7] * hgt + M[8] * (z + S / 2 - c.cam[2]));
                if (!st) continue;
                ok = 1; int un = 0;
                for (int32_t b = z; b < z + S && ok; b += 1500) for (int32_t a = x; a < x + S; a += 1500) {
                    int ii = (a - cx0) / 1500, jj = (b - cz0) / 1500;
                    if (!c911_open(a, b)) { ok = 0; break; }
                    if (!(a >= cx0 && b >= cz0 && ii < 64 && jj < 64 && cov[jj][ii])) un = 1;
                }
                if (!ok || !un) continue;
                C911_QUAD(st)
            }
        }
    }
    if (px) pgxp_test_seed_gte_sxy(0, sw, sx16, sy16, sz, sv);
    if (tail) {
        uint32_t lt = psx_mod_read_word(last);
        psx_mod_write_word(tail, (psx_mod_read_word(tail) & 0xFF000000u) | (lt & 0xFFFFFFu));
        psx_mod_write_word(last, (lt & 0xFF000000u) | (first & 0xFFFFFFu));
    }
    psx_mod_write_word(db, p);                          /* also when only the level's own tiles got their second half */
    if (c911_log() && (fc % 60u) == 0u) { fprintf(stdout, "driver.chicago: C911 %d packets (%d plain, %d on the level's tiles), height %.0f, colour %06X, dome %u\n", np, nf, nn, hgt, (unsigned)col, (unsigned)nq); fflush(stdout); }
}

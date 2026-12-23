/* C656 / C740 (Infrastructure #278 helper, 29.11.; user probe 67 snaps 154639 (Chicago sunken highway: 'walls let you see through
 * them') and 150102 / 150103 (Havana Malecon with Extra draw: 'the distance of the road ... needs a prettier solution')).
 * Included by driver_chicago.c (needs chicago_active()). Both are Driver 2 tile rules Driver 1's tile code does not have; applied
 * as a post-pass over each ground tile's primitives (host-only, see M8 below):
 *  - Every ground tile goes through FUN_8002726C (per tile, called by the loop FUN_8002E1A0), which starts with FUN_80026794 /
 *    FUN_8002680C (camera transform; both entry-hooked since C235; ra inside FUN_8002726C = a tile, a0 = the cell object). All
 *    primitives the tile writes lie between the buffer pointer (*0x80097530 + 0) at its hook and the pointer at the NEXT hook
 *    (the next tile, the first building 0x800307FC in FUN_80030ED0, or a FUN_8002EB94 object at 0x8002680C): nothing else writes
 *    in between. The pass runs on that finished range.
 *  - C656 CHI_C656=1 (runtime, default OFF): Driver 2 back-face culls EVERY tile polygon (REDRIVER2 tile.c Tile1x1 / drawMesh:
 *    NCLIP of v0 v1 v3, drawn only when opz > 0); Driver 1's tile code culls only polygon type 4 (its world is never seen from
 *    below). From a sunken road (Chicago trench, tunnels, C548) the street-level grass / pavement above the wall was drawn from
 *    below and, sorted per piece in front of the wall model, painted over the wall's upper half. Here: each polygon's facing is
 *    the world-space plane test (normal (v1 - v0) x (v3 - v0), D1 yaw matrix 0x800A6E8C[yang], camera 0x8008A8F0) = NCLIP's sign
 *    for a planar polygon; a tile whose polygons all face away loses all its primitives, a mixed tile (kerb top + side) the
 *    primitives whose texture (tpage / clut from 0x80086F30 / 0x80087030, the near emitter's own lookup) only back faces use.
 *    A culled primitive keeps its OT link: its tag's size byte becomes 0 (an empty packet). Sprites (trees) put a flat ground
 *    shadow (FUN_8002C29C, semi-transparent FT4) under themselves in the cell loop (FUN_8002C8FC after cull_objects 0x8002C5F0):
 *    with the camera below the sprite's base that shadow is a back face too and goes the same way.
 *  - C740 CHI_C740=1 (runtime, default OFF): Driver 2 sorts every far tile POLYGON at its own depth (tile.c Tile1x1: avsz4 ->
 *    addPrim(ot + (Z >> 1) + ofse)); Driver 1's mid / far routines put a whole tile into the slots of its ORIGIN depth (FUN_8002726C:
 *    heads of slots A-3 / A-4 / B / C cached in scratch 0x1F800000..0C, written back after the tile). With Extra draw the far band
 *    reaches 39000 and long tiles (5512 strips, sea-wall promenades) overlap other tiles / walls in whole-tile steps (the C346 /
 *    C375 remainder: stair-stepped shoreline, a promenade slab over the far road). Here: the four slots are found (OT words equal
 *    to the scratch heads), the tile's primitives are taken out of their chains and each goes back into its slot + (its polygon's
 *    depth >> 3) - (the origin depth >> 3) (Driver 1's / C255's biases kept, the origin depth replaced by the polygon's average
 *    depth). The polygon of a primitive = the polygon whose projected outline holds the primitive's centre. Near-band tiles
 *    (per-piece slots already, C344 / C655) are left alone (their primitives are not in those four chains).
 *  - C738 CHI_C738=1 (runtime, default OFF): C655's band (CHI_C657_NEAR: MM 8191) sends far tiles through the near routine, whose
 *    2-D clipper FUN_80028FA4 / FUN_80028AF8 moves a clipped vertex along the edge by (overshoot / edge LENGTH), not by the x ratio,
 *    and wraps the u / v bytes: a far 2 x 2 piece with a vertex hundreds of pixels off screen becomes a spike up to the screen top
 *    with garbage texture (Havana monument, user snaps 150608 / 150609). Driver 2 has no such clipper (the GPU clips). Here: a
 *    primitive of a C655-band tile with a vertex outside the tile's own projected outline (+ margin) is dropped.
 * Test aid CHI_C656_LOG=1: per-second counters. M8 (PS1-native): NCLIP in Driver 1's tile emitters (near FUN_80027E08, mid
 * 0x80027098 / 0x800269D4, far 0x80026FF0 / 0x800268FC) + per-polygon slots in the mid / far handlers = an exe group (no free
 * cave today, C548 / C346 notes); this pass is host-only. */
#define C656_TILE_LO 0x8002726Cu
#define C656_TILE_HI 0x80027620u
#define C656_MAXP 32
static int c656_flag(const char* n) { const char* e = getenv(n); return e && *e == '1'; }
static int c656_on(void) { static int v = -1; if (v < 0) v = c656_flag("CHI_C656"); return v; }
static int c740_on(void) { static int v = -1; if (v < 0) v = c656_flag("CHI_C740"); return v; }
static int c738_on(void) { static int v = -1; if (v < 0) v = c656_flag("CHI_C738"); return v; }
typedef struct {
    int back;                 /* faces away from the camera */
    uint32_t tex;             /* tpage (low 9 bits) << 16 | clut */
    int32_t depth;            /* camera-space depth of the polygon's vertex average */
    int nv; double sx[4], sy[4]; int proj;   /* projected outline (all vertices in front) */
} C656Poly;
static struct {
    int pend;                  /* 1 = a tile, 2 = a sprite seen from below (its ground shadow) */
    uint32_t start, obj;
    int32_t odepth;            /* origin depth (FUN_80026794's TRZ, >= 8) */
    int np, nback, nfront;
    int nearband;
    double bx0, by0, bx1, by1; int bbox;   /* the tile's projected outline (C738) */
    C656Poly p[C656_MAXP];
} s_c656;
static uint64_t s_c656_ns;                                       /* CHI_C656_LOG: host time spent in this pass */
static uint32_t s_c656_cnt[8];   /* tiles, culled prims, relinked prims, relink tiles, spikes, skipped (no slot), mixed tiles, unfin */
static int c656_dbg(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C656_LOG"); v = e && *e == '2'; } return v; }
static uint32_t s_c656_dbgn;
#define C656_DBG(...) do { if (c656_dbg() && s_c656_dbgn < 400u) { s_c656_dbgn++; fprintf(stdout, __VA_ARGS__); } } while (0)
static uint32_t c656_ptr(void) { return psx_mod_read_word(psx_mod_read_word(0x80097530u)); }
static int c656_poly_ok(int t) { return t == 8 || t == 9 || t == 10 || t == 11 || t == 20 || t == 21; }
static const uint8_t c656_size[32] = { 8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0,
                                       12, 12, 12, 16, 20, 20, 24, 24, 0, 0, 0, 0, 0, 0, 0, 0 };
/* camera matrix 0x800BBE84 (row 0 carries the x 1.6), screen centre (256, 120), H 256 (Driver 1's projection) */
static void c656_cam(double C[9], double cp[3]) {
    for (uint32_t k = 0; k < 9u; k++) C[k] = (int16_t)psx_mod_read_half(0x800BBE84u + 2u * k) / 4096.0;
    for (uint32_t k = 0; k < 3u; k++) cp[k] = (int32_t)psx_mod_read_word(0x8008A8F0u + 4u * k);
}
static void c656_begin(struct CPUState* cpu) {
    s_c656.pend = 0;
    if (!chicago_active()) return;
    uint32_t obj = cpu->gpr[4], w3 = psx_mod_read_word(obj + 12u), model = w3 >> 16, yang = (w3 >> 8) & 63u;
    uint32_t mp = psx_mod_read_word(0x80115600u + 4u * model);
    if (!(mp & 0x1FFFFFFFu)) return;
    uint32_t nvp = psx_mod_read_word(mp + 0x0Cu), npoly = nvp >> 16, vptr = psx_mod_read_word(mp + 0x10u), pptr = psx_mod_read_word(mp + 0x14u);
    int16_t inst = (int16_t)psx_mod_read_half(mp + 4u);
    if (inst >= 0 && (uint32_t)inst != model && !(c916c_on() && c916_own(vptr))) {   /* instanced: the source model's vertices (C916C: the header has them) */
        uint32_t sp = psx_mod_read_word(0x80115600u + 4u * (uint32_t)inst);
        /* C918 (#425): deep in Havana's base the source is hidden (C604NULL, an empty record): its 'shape' made whole floor tiles
         * face away and C656 dropped them. The copy's own +0x10 is already the source's pointer (FUN_80052434): use that. */
        if (c918_on() && s_c604_hid && sp == s_c604_null) sp = 0u;
        if (sp & 0x1FFFFFFFu) { vptr = psx_mod_read_word(sp + 0x10u); nvp = psx_mod_read_word(sp + 0x0Cu) | (npoly << 16); }
    }
    uint32_t nv = nvp & 0xFFFFu;
    if (!npoly || npoly > C656_MAXP || !nv || nv > 256u) return;
    double C[9], cp[3], Y[9];
    c656_cam(C, cp);
    double H = 256.0;
    if (c920_on()) { H = (int32_t)psx_mod_read_word(0x800970E4u); if (!(H >= 64.0 && H <= 4096.0)) H = 256.0; }   /* C920 (#423): zoomed views */
    for (uint32_t k = 0; k < 9u; k++) Y[k] = (int16_t)psx_mod_read_half(0x800A6E8Cu + 32u * yang + 2u * k) / 4096.0;
    double pos[3];
    for (uint32_t k = 0; k < 3u; k++) pos[k] = (int32_t)psx_mod_read_word(obj + 4u * k);
    if (c876_on()) cp[1] = c876_cam_y((int32_t)pos[1]);         /* C876 (#371): under the city the next copy 65536 lower is drawn */
    c359_tile_geom(obj, model, Y, pos);                         /* C359 (#359, CHI_C359): a raised C235 leaf tile in its raised place */
    {   double d[3] = { pos[0] - cp[0], pos[1] - cp[1], pos[2] - cp[2] };
        int32_t z = (int32_t)(C[6] * d[0] + C[7] * d[1] + C[8] * d[2]);
        s_c656.odepth = z < 8 ? 8 : z; }
    s_c656.np = 0; s_c656.nback = s_c656.nfront = 0; s_c656.bbox = 0;
    uint32_t q = pptr;
    int allproj = 1;
    for (uint32_t i = 0; i < npoly; i++) {
        uint32_t w0 = psx_mod_read_word(q);
        int t = (int)(w0 & 31u);
        if (!c656_size[t]) return;                                 /* unknown record: leave the tile alone */
        C656Poly* P = &s_c656.p[s_c656.np];
        if (c656_poly_ok(t)) {
            int quad = t == 9 || t == 11 || t == 21;
            uint32_t vo = (t == 8 || t == 9) ? 1u : 4u;
            uint32_t vi[4];
            for (uint32_t k = 0; k < 4u; k++) vi[k] = psx_mod_read_byte(q + vo + k);
            if (!quad) vi[3] = vi[2];
            double w[4][3], cs[4][3];
            int bad = 0;
            for (int k = 0; k < 4; k++) {
                if (vi[k] >= nv) { bad = 1; break; }
                double v[3] = { (int16_t)psx_mod_read_half(vptr + 8u * vi[k]), (int16_t)psx_mod_read_half(vptr + 8u * vi[k] + 2u),
                                (int16_t)psx_mod_read_half(vptr + 8u * vi[k] + 4u) };
                for (int r = 0; r < 3; r++) w[k][r] = pos[r] + Y[3 * r] * v[0] + Y[3 * r + 1] * v[1] + Y[3 * r + 2] * v[2];
                double d[3] = { w[k][0] - cp[0], w[k][1] - cp[1], w[k][2] - cp[2] };
                for (int r = 0; r < 3; r++) cs[k][r] = C[3 * r] * d[0] + C[3 * r + 1] * d[1] + C[3 * r + 2] * d[2];
            }
            if (!bad) {
                const double* a = w[0]; const double* b = w[1]; const double* c = quad ? w[3] : w[2];
                double e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
                double n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
                double dd = n[0] * (cp[0] - a[0]) + n[1] * (cp[1] - a[1]) + n[2] * (cp[2] - a[2]);
                double nl = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                P->back = nl > 0.0 && dd > 2.0 * nl;               /* front: dd < 0 (flat ground seen from above); 2 units of slack */
                if (P->back) s_c656.nback++; else s_c656.nfront++;
                uint32_t ts = (w0 >> 8) & 0x7Fu, tid = (w0 >> 16) & 0xFFu;
                P->tex = (t == 8 || t == 9) ? 0xFFFFFFFFu
                       : (((uint32_t)psx_mod_read_half(0x80086F30u + 2u * ts) & 0x1FFu) << 16) |
                         psx_mod_read_half(0x80087030u + 0x40u * ts + 2u * tid);
                int nn = quad ? 4 : 3; double zs = 0.0; int proj = 1;
                for (int k = 0; k < nn; k++) {
                    zs += cs[k][2];
                    if (cs[k][2] < 16.0) proj = 0;
                    else { P->sx[k] = 256.0 + H * cs[k][0] / cs[k][2]; P->sy[k] = 120.0 + H * cs[k][1] / cs[k][2]; }
                }
                /* the quad's projected outline in cyclic order: D1 records list v0 v1 v2 v3 cyclic (GP0 order v0 v1 v3 v2) */
                P->nv = nn; P->proj = proj; P->depth = (int32_t)(zs / nn);
                if (!proj) allproj = 0;
                else for (int k = 0; k < nn; k++) {
                    if (!s_c656.bbox) { s_c656.bx0 = s_c656.bx1 = P->sx[k]; s_c656.by0 = s_c656.by1 = P->sy[k]; s_c656.bbox = 1; }
                    if (P->sx[k] < s_c656.bx0) s_c656.bx0 = P->sx[k];
                    if (P->sx[k] > s_c656.bx1) s_c656.bx1 = P->sx[k];
                    if (P->sy[k] < s_c656.by0) s_c656.by0 = P->sy[k];
                    if (P->sy[k] > s_c656.by1) s_c656.by1 = P->sy[k];
                }
            } else { P->back = 0; P->tex = 0xFFFFFFFFu; P->proj = 0; P->nv = 0; P->depth = s_c656.odepth; allproj = 0; s_c656.nfront++; }
        } else { P->back = 0; P->tex = 0xFFFFFFFFu; P->proj = 0; P->nv = 0; P->depth = s_c656.odepth; allproj = 0; s_c656.nfront++; }
        s_c656.np++;
        q += c656_size[t];
    }
    if (!allproj) s_c656.bbox = 0;                                 /* a vertex behind the camera: no outline test */
    {   uint32_t mm = psx_mod_read_word(0x80093EF8u);              /* C655 MM: depth < MM -> near routine (2 x 2 pieces) */
        s_c656.nearband = s_c656.odepth < 2000 ? 1 : (mm && s_c656.odepth < (int32_t)mm) ? 2 : 0; }
    s_c656.start = c656_ptr();
    s_c656.obj = obj;
    s_c656.pend = 1;
    s_c656_cnt[0]++;
}
static int c656_inside(const C656Poly* P, double x, double y) {
    int pos = 0, neg = 0;
    for (int k = 0; k < P->nv; k++) {
        int j = (k + 1) % P->nv;
        double c = (P->sx[j] - P->sx[k]) * (y - P->sy[k]) - (P->sy[j] - P->sy[k]) * (x - P->sx[k]);
        if (c > 0) pos++; else if (c < 0) neg++;
    }
    return !(pos && neg);
}
static void c656_relink(uint32_t start, uint32_t end) {
    uint32_t st = psx_mod_read_word(0x80097530u), ot = psx_mod_read_word(st + 4u);
    if (!ot) return;
    /* the four cached heads (scratch 0x1F800000..0C, written back to the OT after a mid / far tile) */
    uint32_t heads[4], slots[4]; int nh = 0;
    for (uint32_t k = 0; k < 4u; k++) {
        uint32_t h = psx_mod_read_word(0x1F800000u + 4u * k) & 0xFFFFFFu;
        if (h >= (start & 0xFFFFFFu) && h < (end & 0xFFFFFFu)) {
            int dup = 0;
            for (int j = 0; j < nh; j++) if (heads[j] == h) dup = 1;
            if (!dup) { heads[nh] = h; slots[nh] = 0; nh++; }
        }
    }
    if (!nh) { C656_DBG("driver.chicago: C740D obj %08x od %d np %d no head in range (scratch %08x %08x %08x %08x) range %08x..%08x\n",
                         (unsigned)s_c656.obj, (int)s_c656.odepth, s_c656.np, (unsigned)psx_mod_read_word(0x1F800000u), (unsigned)psx_mod_read_word(0x1F800004u),
                         (unsigned)psx_mod_read_word(0x1F800008u), (unsigned)psx_mod_read_word(0x1F80000Cu), (unsigned)start, (unsigned)end); return; }
    int32_t base = s_c656.odepth >> 3, lo = base - 8, hi = base + 0x340;
    if (lo < 0) lo = 0;
    if (hi > 0x107F) hi = 0x107F;
    int found = 0;
    for (int32_t i = lo; i <= hi && found < nh; i++) {
        uint32_t v = psx_mod_read_word(ot + 4u * (uint32_t)i) & 0xFFFFFFu;
        for (int j = 0; j < nh; j++) if (!slots[j] && v == heads[j]) { slots[j] = (uint32_t)i; found++; }
    }
    if (found < nh) { s_c656_cnt[5]++; C656_DBG("driver.chicago: C740D obj %08x od %d slots not found %d/%d\n", (unsigned)s_c656.obj, (int)s_c656.odepth, found, nh); return; }
    /* take the tile's primitives out of the four chains (newest first: the chain runs head -> ... -> the slot's old content) */
    enum { MAXR = 512 };
    static uint32_t pr[MAXR]; static int32_t ps[MAXR];
    int n = 0;
    for (int j = 0; j < nh; j++) {
        uint32_t a = heads[j];
        while (a >= (start & 0xFFFFFFu) && a < (end & 0xFFFFFFu) && n < MAXR) {
            pr[n] = a; ps[n] = (int32_t)slots[j]; n++;
            a = psx_mod_read_word(a) & 0xFFFFFFu;
        }
        if (n >= MAXR) return;
    }
    /* every primitive of the range must be in those chains (else it is not a whole-tile mid / far tile: leave it) */
    int total = 0;
    for (uint32_t p = start; p < end && total < MAXR + 1; ) {
        uint32_t tag = psx_mod_read_word(p), sz = tag >> 24;
        if (sz > 16u) return;
        if (sz) total++;
        p += 4u * (sz + 1u);
    }
    if (total != n) { s_c656_cnt[5]++; C656_DBG("driver.chicago: C740D obj %08x od %d chain %d != range %d (heads %d)\n", (unsigned)s_c656.obj, (int)s_c656.odepth, n, total, nh); return; }
    /* restore each slot's old content, then insert every primitive at its own slot */
    for (int j = 0; j < nh; j++) {
        uint32_t a = heads[j];
        while (a >= (start & 0xFFFFFFu) && a < (end & 0xFFFFFFu)) a = psx_mod_read_word(a) & 0xFFFFFFu;
        uint32_t o = ot + 4u * slots[j];
        psx_mod_write_word(o, (psx_mod_read_word(o) & 0xFF000000u) | a);
    }
    for (int i = n - 1; i >= 0; i--) {                              /* oldest first: the slot order of one polygon stays */
        uint32_t p = pr[i] | (start & 0xFF000000u), tag = psx_mod_read_word(p), sz = tag >> 24;
        int32_t ns = ps[i];
        uint32_t cmd = psx_mod_read_word(p + 4u), op = cmd >> 24;
        if (sz >= 6u && op >= 0x20u && op < 0x40u) {
            int quad = (op & 8u) != 0, tex = (op & 4u) != 0, gour = (op & 0x10u) != 0;
            uint32_t stride = 1u + (tex ? 1u : 0u) + (gour ? 1u : 0u), nvx = quad ? 4u : 3u;
            double cx = 0, cy = 0;
            for (uint32_t k = 0; k < nvx; k++) {        /* packet xy = screen coordinates (the drawing offset is the GPU's) */
                uint32_t xy = psx_mod_read_word(p + 8u + 4u * (k * stride));
                cx += (int16_t)(xy & 0xFFFFu); cy += (int16_t)(xy >> 16);
            }
            cx /= nvx; cy /= nvx;
            int best = -1;
            for (int k = 0; k < s_c656.np; k++)
                if (s_c656.p[k].proj && s_c656.p[k].nv && c656_inside(&s_c656.p[k], cx, cy)) { best = k; break; }
            if (best < 0) {                                         /* far tiles are slivers: the nearest projected centre */
                double bd = 1e30;
                for (int k = 0; k < s_c656.np; k++) {
                    const C656Poly* P = &s_c656.p[k];
                    if (!P->proj || !P->nv) continue;
                    double mx = 0, my = 0;
                    for (int v = 0; v < P->nv; v++) { mx += P->sx[v]; my += P->sy[v]; }
                    mx /= P->nv; my /= P->nv;
                    double dd = (mx - cx) * (mx - cx) + (my - cy) * (my - cy);
                    if (dd < bd) { bd = dd; best = k; }
                }
            }
            if (best < 0) { static uint32_t lastobj; if (lastobj != s_c656.obj) { lastobj = s_c656.obj;
                for (int k = 0; k < s_c656.np && k < 4; k++) C656_DBG("driver.chicago: C740P obj %08x poly %d proj %d nv %d (%.0f,%.0f) (%.0f,%.0f) (%.0f,%.0f) (%.0f,%.0f) depth %d\n",
                    (unsigned)s_c656.obj, k, s_c656.p[k].proj, s_c656.p[k].nv, s_c656.p[k].sx[0], s_c656.p[k].sy[0], s_c656.p[k].sx[1], s_c656.p[k].sy[1],
                    s_c656.p[k].sx[2], s_c656.p[k].sy[2], s_c656.p[k].sx[3], s_c656.p[k].sy[3], (int)s_c656.p[k].depth); } }
            if (best < 0) C656_DBG("driver.chicago: C740D obj %08x od %d prim centre (%.0f, %.0f) in no polygon (np %d)\n", (unsigned)s_c656.obj, (int)s_c656.odepth, cx, cy, s_c656.np);
            if (best >= 0) {
                ns = ps[i] + (s_c656.p[best].depth >> 3) - (s_c656.odepth >> 3);
                C656_DBG("driver.chicago: C740D obj %08x od %d slot %d -> %d (poly %d depth %d)\n", (unsigned)s_c656.obj, (int)s_c656.odepth, (int)ps[i], (int)ns, best, (int)s_c656.p[best].depth);
                if (ns < 1) ns = 1;
                if (ns > 0xFFE) ns = 0xFFE;
                if (ns != ps[i]) s_c656_cnt[2]++;
            }
        }
        uint32_t o = ot + 4u * (uint32_t)ns, ov = psx_mod_read_word(o);
        psx_mod_write_word(p, (tag & 0xFF000000u) | (ov & 0xFFFFFFu));
        psx_mod_write_word(o, (ov & 0xFF000000u) | (p & 0xFFFFFFu));
    }
    s_c656_cnt[3]++;
}
static void c656_finish(int exact) {
    if (!s_c656.pend) return;
    int kind = s_c656.pend;
    s_c656.pend = 0;
    uint32_t start = s_c656.start, end = c656_ptr();
    if (end <= start || end - start > 0x8000u) return;
    if (kind == 2) {                                                /* a sprite's ground shadow (FUN_8002C29C, semi FT4) */
        for (uint32_t p = start; p < end; ) {
            uint32_t tag = psx_mod_read_word(p), sz = tag >> 24;
            if (sz > 16u) break;
            if (sz) {
                uint32_t op = psx_mod_read_word(p + 4u) >> 24;
                if (op >= 0x20u && op < 0x40u && (op & 2u)) { psx_mod_write_word(p, tag & 0x00FFFFFFu); s_c656_cnt[1]++; }
            }
            p += 4u * (sz + 1u);
        }
        return;
    }
    int cull_all = c656_on() && s_c656.nback > 0 && s_c656.nfront == 0;
    int mixed = c656_on() && s_c656.nback > 0 && s_c656.nfront > 0;
    if (mixed) s_c656_cnt[6]++;
    int spikes = c738_on() && s_c656.nearband == 2 && s_c656.bbox;
    if (!exact) s_c656_cnt[7]++;
    /* not exact (the last tile of the list: the next hook is DrawCar / VSync, so buildings / shadows follow in the range): only
     * primitives carrying one of this tile's own textures are touched, and no relink */
    if (cull_all || mixed || spikes) {
        for (uint32_t p = start; p < end; ) {
            uint32_t tag = psx_mod_read_word(p), sz = tag >> 24;
            if (sz > 16u) break;
            if (sz) {
                uint32_t cmd = psx_mod_read_word(p + 4u), op = cmd >> 24;
                int kill = 0;
                if (op >= 0x20u && op < 0x40u) {
                    int mine = 1;
                    if (!exact) {
                        mine = 0;
                        if ((op & 4u) && sz >= 7u) {
                            uint32_t tx = ((psx_mod_read_word(p + 20u) >> 16) & 0x1FFu) << 16 | (psx_mod_read_word(p + 12u) >> 16);
                            for (int k = 0; k < s_c656.np; k++) if (s_c656.p[k].tex == tx) mine = 1;
                        }
                    }
                    if (!mine) { p += 4u * (sz + 1u); continue; }
                    if (cull_all) kill = 1;
                    else if (mixed && (op & 4u) && sz >= 7u) {
                        uint32_t tx = ((psx_mod_read_word(p + 20u) >> 16) & 0x1FFu) << 16 | (psx_mod_read_word(p + 12u) >> 16);
                        int b = 0, f = 0;
                        for (int k = 0; k < s_c656.np; k++) if (s_c656.p[k].tex == tx) { if (s_c656.p[k].back) b++; else f++; }
                        kill = b && !f;
                    }
                    if (!kill && spikes) {
                        int quad = (op & 8u) != 0, tex = (op & 4u) != 0, gour = (op & 0x10u) != 0;
                        uint32_t stride = 1u + (tex ? 1u : 0u) + (gour ? 1u : 0u), nvx = quad ? 4u : 3u;
                        double m = 96.0;                             /* margin (native px) around the tile's own outline */
                        for (uint32_t k = 0; k < nvx; k++) {
                            uint32_t xy = psx_mod_read_word(p + 8u + 4u * (k * stride));
                            double x = (int16_t)(xy & 0xFFFFu), y = (int16_t)(xy >> 16);
                            if (x < s_c656.bx0 - m || x > s_c656.bx1 + m || y < s_c656.by0 - m || y > s_c656.by1 + m) { kill = 2; break; }
                        }
                    }
                }
                if (kill) { psx_mod_write_word(p, tag & 0x00FFFFFFu); s_c656_cnt[kill == 2 ? 4 : 1]++; }
            }
            p += 4u * (sz + 1u);
        }
    }
    if (exact && c740_on() && !s_c656.nearband && s_c656.np > 1) c656_relink(start, end);
}
static void c656_log(void) {
    static int lg = -1; static uint32_t last;
    if (lg < 0) lg = c656_flag("CHI_C656_LOG");
    if (!lg) return;
    uint32_t fr = psx_mod_read_word(0x800970D8u);
    if (fr - last < 60u) return;
    last = fr; s_c656_dbgn = 0;
    fprintf(stdout, "driver.chicago: C656 host %.0f us/frame | tiles %u culled %u | C740 relinked %u in %u tiles, skipped %u | C738 spikes %u | mixed %u unfinished %u\n",
            s_c656_ns / 1000.0 / 60.0, (unsigned)s_c656_cnt[0], (unsigned)s_c656_cnt[1], (unsigned)s_c656_cnt[2], (unsigned)s_c656_cnt[3], (unsigned)s_c656_cnt[5],
            (unsigned)s_c656_cnt[4], (unsigned)s_c656_cnt[6], (unsigned)s_c656_cnt[7]);
    s_c656_ns = 0;
    fflush(stdout);
    memset(s_c656_cnt, 0, sizeof s_c656_cnt);
}
static uint64_t c656_now(void) { struct timespec ts; timespec_get(&ts, TIME_UTC); return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec; }
static void c656_entry2(struct CPUState* cpu, uint32_t address);
static void c656_entry(struct CPUState* cpu, uint32_t address) {
    if (!c656_on() && !c740_on() && !c738_on()) return;
    static int c895 = -1;                                /* C895 (#392; CHI_C895_QPC=1, default OFF): no clock reads unless the log wants them */
    if (c895 < 0) { const char* e = getenv("CHI_C895_QPC"); c895 = e && *e == '1' && !c656_flag("CHI_C656_LOG") && !c656_dbg(); }
    if (c895) { c656_entry2(cpu, address); return; }
    uint64_t t0 = c656_now();
    c656_entry2(cpu, address);
    s_c656_ns += c656_now() - t0;
}
static void c656_entry2(struct CPUState* cpu, uint32_t address) {
    uint32_t ra = cpu->gpr[31] | 0x80000000u;
    int tile = (address == 0x80026794u || address == 0x8002680Cu) && ra >= C656_TILE_LO && ra < C656_TILE_HI;
    /* the next tile's hook ends a tile's range exactly; in a Driver 2 city the buildings after the tile loop go through
     * FUN_801CC894 (no hook), so the LAST tile ends at DrawCar 0x8003A698 / VSync / GlobalTimeStep (texture-restricted) */
    c656_finish(tile || address == 0x800307FCu);
    if (address == 0x8001BAC0u || address == 0x80079B00u) { c656_log(); return; }
    if (tile) c656_begin(cpu);
    else if (address == 0x8002C5F0u && c656_on() && chicago_active()) {
        /* cull_objects (cell loop FUN_8002C8FC, a0 = the object): a sprite (tree) draws its picture + its ground shadow (FUN_8002C29C)
         * right after; seen from below its ground (sunken road) the shadow is a back face like the ground it lies on (C656) */
        uint32_t obj = cpu->gpr[4], w3 = psx_mod_read_word(obj + 12u), model = w3 >> 16;
        uint32_t mp = psx_mod_read_word(0x80115600u + 4u * model);
        if ((mp & 0x1FFFFFFFu) && (psx_mod_read_word(mp) & 0x4000u)) {
            int32_t cy = (int32_t)psx_mod_read_word(0x8008A8F0u + 4u), oy = (int32_t)psx_mod_read_word(obj + 4u);
            if (c876_on()) cy = c876_cam_y(oy);                  /* C876 (#371) */
            if (cy > oy + 64) { s_c656.pend = 2; s_c656.start = c656_ptr(); }
        }
    }
}
PSX_MOD_CONSTRUCTOR(c656_register) {
    psx_mod_register_function_entry_plugin("driver.c656", 0x80026794u, c656_entry);
    psx_mod_register_function_entry_plugin("driver.c656", 0x8002680Cu, c656_entry);
    psx_mod_register_function_entry_plugin("driver.c656", 0x800307FCu, c656_entry);
    psx_mod_register_function_entry_plugin("driver.c656", 0x8002C5F0u, c656_entry);
    psx_mod_register_function_entry_plugin("driver.c656", 0x8003A698u, c656_entry);
    psx_mod_register_function_entry_plugin("driver.c656", 0x8001BAC0u, c656_entry);
    psx_mod_register_function_entry_plugin("driver.c656", 0x80079B00u, c656_entry);
}

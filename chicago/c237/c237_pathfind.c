/* C237 (Infrastructure #60 07.11.): Driver 2's cop pathing in the Driver 2 cities.
 *
 * #included by driver_chicago.c after the Driver 2 surface lookup (d2sf_*), C235 and C236 (it uses their statics).
 * A port of REDRIVER2 src_rebuild/Game/C/pathfind.c (omap / dunyet / distanceCache, popNode / pushNode / pushSeedNode,
 * InvalidateMap, InvalidateMapEnds, BloodyHell, WunCell (the ENABLE_GAME_FIXES variant REDRIVER2 builds: 16
 * CellAtPositionEmpty tests per 1024 cell), blocked, setDistance, iterate, InitPathFinding, getInterpolatedDistance,
 * UpdateCopMap, getHeadingToPlayer) and cop_ai.c WibbleDownTheRoad, in Driver 2 coordinates (worldscale of the city's
 * surface asset). Driver 2 sources of its inputs here:
 *   - CellAtPositionEmpty (objcoll.c CellEmpty: point in a collision box grown by the radius, |y + box y| < ysize / 2) =
 *     chi_c237_cell_blocked (c204_plugin.c) over Driver 1's loaded scenery (the converted Driver 2 objects);
 *   - MapHeight = the Driver 2 plane (d2sf_cell / C235's bridge planes), no surface = the sea plane (-2048); sdLevel 0
 *     (one layer: Driver 2's multi-level cells are rare and the layer only splits the distance cache);
 *   - CameraCnt = the game frame counter 0x800970D8 (counts from the level start; replays / rewinds see the same map);
 *   - the search target = the player + 8 x velocity every restart (Driver 2: while CopsCanSeePlayer; Driver 1's own
 *     pursuit state decides when a cop has lost the player, and only pursuing cops get the target);
 *   - addCivs (civilian cars XOR-ed into omap during the search): C239 below (CHI_C239_CIVS); the search target's
 *     CopsCanSeePlayer / lastKnownPosition rules: C239 (CHI_C239_SIGHT); frontL/RClear: C239 (CHI_C239_FRONT + exe c239f).
 * Output: per Driver 1 cop slot (AI record + 5) in pursuit (record + 1 == 4) the point WibbleDownTheRoad gives for the cop
 * car, written to OVR[slot] (zero block 0x80093810 + 12 x slot: valid, x, z in Driver 1 units) and ENA 0x80093940 = 1; exe
 * c237_patches (cave at 0x800659FC) feeds it to Driver 1's pursuit handler as its steering target unless the cop is in
 * close pursuit (Driver 1's FindCost < 3696 = Driver 2's 2800 x 1.32: CarTail as before).
 * CHI_C237 runtime switch (default ON since the 07.11. tests; =0 = Driver 1's cops); Driver 1 cities: ENA 0 = Driver 1's
 * cops. Host-only (M8: NOTES). */

#define C237_OVR_ADDR 0x80093810u
#define C237_ENA_ADDR 0x80093940u
#define C237_NSLOT    25

int chi_c237_cell_blocked(int32_t x, int32_t y, int32_t z, int32_t r);   /* chicago/c204/c204_plugin.c */

typedef struct { int32_t vx, vy, vz; uint16_t dist, pad; } C237Node;
typedef struct { int16_t dx, dz; } C237Dir;

static uint16_t s237_dc[16384];               /* distanceCache */
static uint8_t s237_omap[128][16];            /* omap: 128 x 128 cells of 256, 1 = blocked */
static uint32_t s237_dun[32][2];              /* dunyet */
static C237Node s237_heap[201];
static uint32_t s237_nheap;
static int32_t s237_pathFrames, s237_extra, s237_iters, s237_lastDist, s237_dlog[8], s237_dlogi;
static int32_t s237_tgt[3], s237_tdsq, s237_pl[3], s237_cam;
static uint32_t s237_cells;

static const C237Dir s237_dirs[6] = { { 512, 0 }, { 256, -512 }, { -256, -512 }, { -512, 0 }, { -256, 512 }, { 256, 512 } };

#define O237_V(cx, cz)          s237_omap[((cx) & 127)][((cz) & 127) >> 3]
#define O237_GET(cx, cz)        ((O237_V(cx, cz) >> ((cz) & 7)) & 1)
#define D237_V(cx, cz)          s237_dun[((cx) & 31)][((cz) & 1)]
#define D237_GET(cx, cz, x, i)  ((3u << ((cz) & 30)) & ((((uint32_t)(((cx) & 63) >> 5 | ((cz) & 2)) ^ (uint32_t)(i)) << ((cz) & 30)) ^ (x)))
#define DM237(px, py, pz)       s237_dc[(((px) >> 2 & 16256) | ((pz) >> 9 & 127)) ^ (((py) & 1) * 8256) ^ (((py) & 2) << 12)]

static int c237_switch(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C237"); on = !(e && *e == '0'); }   /* default ON (tested 07.11.) */
    return on;
}
static int c237_active(void) { return c237_switch() && s_d2sf && chicago_active() && s_d2sf_scale > 0; }
/* C634 (#230): replay-exact host state at every restart (CHI_C634=1, runtime, default OFF; see c237_init) */
static int c634_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C634"); v = e && *e == '1'; } return v; }

/* C239 (Infrastructure #91 10.11.) SIGHT part, CHI_C239_SIGHT: Driver 2's own sight rules for this map. Driver 1's cop
 * detection FUN_800635C0 is Driver 2's ControlCopDetection (CopsCanSeePlayer 0x80097704, player_position_known 0x8009770C,
 * OutOfSightCount 0x80097744 with its 256-frame grace, pursuers hidden > 50 frames drop to traffic), but C237 gave every
 * pursuing cop the player's position at every map restart = the cops always knew where the player was. Driver 2:
 *   - cop_ai.c ControlCops: lastKnownPosition = the player while player_position_known > 0;
 *   - pathfind.c UpdateCopMap: quick restart (distance cache wiped, 3 extra frames) when player_position_known == 1 (just
 *     spotted again); a restart takes the player (+ 8 x velocity) as the search target ONLY while CopsCanSeePlayer or no
 *     cop is active - otherwise the map keeps leading to where they last saw him = the search;
 *   - getHeadingToPlayer: a cell the map has not reached (d3 > 61440) heads for lastKnownPosition;
 *   - cop_ai.c UpdateCopSightData: 2720 / 7820 / 512 (felony > 658: 5440 / 16320 / 1024) x worldscale instead of Driver
 *     1's 4000 / 12500 / 0x200 (8000 / 25000 / 0x400): written at newPositionVisible's entry (0x800397F4), the call
 *     Driver 1's detection makes after its own writes and before it compares (c239_vis_entry).
 * Not ported: REDRIVER2's [A] additions (the 1000 height test, the on-foot arrest). Default OFF until tested. */
static int c239_sight_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C239_SIGHT"); on = !(e && *e == '0'); }   /* default ON since #91's tests (10.11.); =0 off */
    return on;
}
static int32_t s239_lkp[3] = { INT32_MAX, INT32_MAX, INT32_MAX };   /* lastKnownPosition (D2 units) */
static int c239_front_on(void);
static void c239_fcl_write(uint32_t slot, uint8_t v);
static uint8_t s239_fcl[25];   /* C239 FRONT: frontL/RClear per cop slot (C237_NSLOT) */
static int32_t s239_seen = 1, s239_ppk = 2, s239_nact;
static uint32_t s239_kept, s239_set;                                  /* restarts that kept / set the search target */
static void c239_vis_entry(struct CPUState* cpu, uint32_t address) {  /* FUN_800397F4 entry: UpdateCopSightData */
    (void)cpu; (void)address;
    if (!c239_sight_on() || !c237_active()) return;
    double sc = (double)s_d2sf_scale / 65536.0;
    int pursuit = (int16_t)psx_mod_read_half(0x80097708u) > 658;
    uint16_t a = (uint16_t)lround((pursuit ? 5440 : 2720) * sc), b = (uint16_t)lround((pursuit ? 16320 : 7820) * sc);
    uint16_t c = (uint16_t)(pursuit ? 1024 : 512);
    if (psx_mod_read_half(0x80097758u) != a) psx_mod_write_half(0x80097758u, a);
    if (psx_mod_read_half(0x8009775Au) != b) psx_mod_write_half(0x8009775Au, b);
    if (psx_mod_read_half(0x8009775Cu) != c) psx_mod_write_half(0x8009775Cu, c);
}

static int32_t c237_to_d2(int32_t v, int32_t off) { return (int32_t)(((int64_t)(v - off) << 16) / s_d2sf_scale); }
static int32_t c237_to_d1(int32_t v, int32_t off) { return (int32_t)(((int64_t)v * s_d2sf_scale) >> 16) + off; }
static int32_t c237_atan(int32_t a, int32_t b) {   /* ratan2 */
    return (int32_t)lround(atan2((double)a, (double)b) * 4096.0 / 6.283185307179586) & 4095;
}

static int32_t c237_mapheight(int32_t x, int32_t y, int32_t z) {   /* MapHeight: the plane's height, sea -2048 */
    const uint8_t* pl = d2sf_cell(x, z, y);
    if (pl) pl = c235_event_plane(pl, x, z, y);
    if (!pl || pl == c236_sea) return -2048;
    return d2sf_height(pl, x, z);
}
static int c237_cell_empty(int32_t x, int32_t y, int32_t z, int32_t r) {   /* CellAtPositionEmpty in D2 units */
    double sc = (double)s_d2sf_scale / 65536.0;
    return !chi_c237_cell_blocked(c237_to_d1(x, s_d2sf_offx), (int32_t)lround(y * sc), c237_to_d1(z, s_d2sf_offz),
                                  (int32_t)lround(r * sc));
}
static void c237_omap_set(int32_t cx, int32_t cz, int val) {
    uint8_t prev = O237_V(cx, cz), bit = (uint8_t)(1u << (cz & 7));
    O237_V(cx, cz) = (uint8_t)(prev ^ (bit & (prev ^ (val ? 0xFF : 0))));
}

static void c237_pop(C237Node* out) {   /* popNode */
    uint32_t here = 1, child;
    C237Node res = s237_heap[1];
    if (s237_nheap > 1) {
        uint16_t last = s237_heap[s237_nheap].dist, d;
        for (;;) {
            child = here * 2;
            if (child + 1 >= 201) break;
            d = s237_heap[child].dist;
            if (child >= s237_nheap - 2 || d > s237_heap[child + 1].dist) { d = s237_heap[child + 1].dist; child++; }
            if (s237_nheap - 2 < child || last <= d) break;
            s237_heap[here].vx = s237_heap[child].vx; s237_heap[here].vy = s237_heap[child].vy; s237_heap[here].vz = s237_heap[child].vz;
            s237_heap[here].dist = d;
            here = child;
        }
        s237_heap[here] = s237_heap[s237_nheap];
    }
    s237_nheap--;
    *out = res;
}
static void c237_setdist(C237Node* n, uint16_t dist) { n->dist = (uint16_t)(dist | 1); DM237(n->vx, n->vy, n->vz) = (uint16_t)(dist | 1); }
static void c237_push(C237Node* node, uint16_t dist) {   /* pushNode */
    uint32_t i, pnode, parent;
    if (s237_nheap == 198) return;
    c237_setdist(node, dist);
    i = s237_nheap + 1; pnode = i; parent = i >> 1;
    while (parent != 0 && dist < s237_heap[parent].dist) {
        s237_heap[pnode] = s237_heap[parent];
        pnode = parent; parent >>= 1;
    }
    s237_heap[pnode] = *node;
    s237_nheap++;
}
static void c237_push_seed(C237Node* n) {   /* pushSeedNode */
    if (s237_nheap == 198) return;
    int64_t dx = n->vx - s237_tgt[0], dz = n->vz - s237_tgt[2];
    c237_push(n, (uint16_t)((int32_t)sqrt((double)(dx * dx + dz * dz)) >> 1));
}

static void c237_wuncell(int32_t bx, int32_t by, int32_t bz) {   /* WunCell (ENABLE_GAME_FIXES) */
    int32_t h1 = by, vy = c237_mapheight(bx + 512, by, bz + 512);
    if (labs(h1 - vy) > 100) vy = h1;
    vy += 32;
    uint32_t bits = 0;
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            int32_t x = bx + i * 256 + 128, z = bz + j * 256 + 128;
            int blk = c237_cell_empty(x, vy, z, 128) == 0;
            bits |= (uint32_t)blk << (i * 4 + j);
            c237_omap_set(x >> 8, z >> 8, blk);
        }
    {   static int hl = -1; if (hl < 0) { const char* e = getenv("CHI_C634_HLOG"); hl = e && *e == '2'; }   /* C634 test aid (#230) */
        if (hl) fprintf(stdout, "driver.chicago: C634W f%u cell %d %d y %d blocked %04x\n", (unsigned)psx_mod_read_word(0x800970D8u), (int)bx, (int)bz, (int)vy, (unsigned)bits); }
}
static void c237_spiral(int count, int mode) {   /* InvalidateMap (mode 0) / BloodyHell's walk (mode 1) */
    int32_t bx = s237_pl[0] & ~1023, bz = s237_pl[2] & ~1023, p = 0, q = 0, dir = 0;
    uint32_t many = 4;
    if (mode) { if (s237_cam < 4) many += 20; if (s237_cam < 8) many += 4; s237_cells = 0; }
    for (int k = 0; k < count; k++) {
        if (mode && k == 200) many--;
        int32_t px = bx >> 10, pz = bz >> 10;
        uint32_t tile = D237_V(px, pz), v = D237_GET(px, pz, tile, mode ? 0 : 3);
        if (!mode) D237_V(px, pz) = tile ^ v;
        else if (v) {
            D237_V(px, pz) = tile ^ v;
            c237_wuncell(bx, s237_pl[1], bz);
            if (++s237_cells >= many) return;
        }
        if (dir == 0) { bx += 1024; if (++p + q == 1) dir = 1; }
        else if (dir == 1) { bz += 1024; if (p == ++q) dir = 2; }
        else if (dir == 2) { bx -= 1024; if (--p + q == 0) dir = 3; }
        else { bz -= 1024; if (p == --q) dir = 0; }
    }
}
static void c237_invalidate_ends(void) {   /* InvalidateMapEnds */
    int32_t px = (s237_pl[0] & ~1023) >> 10, pz = (s237_pl[2] & ~1023) >> 10;
    for (int i = 0; i < 32; i++) {
        int32_t x = px + 15 + i, z = pz + 16;
        uint32_t t = D237_V(x, z); D237_V(x, z) = t ^ D237_GET(x, z, t, 3);
        x = px + 16; z = pz + 15 + i;
        t = D237_V(x, z); D237_V(x, z) = t ^ D237_GET(x, z, t, 3);
    }
}
static int c237_blocked(const C237Node* a, const C237Node* b) {   /* blocked (slowWallTests 0) */
    int32_t x = (a->vx + b->vx) >> 9, z = (a->vz + b->vz) >> 9;
    uint32_t prev = D237_V(x >> 2, z >> 2);
    if (D237_GET(x >> 2, z >> 2, prev, 0) != 0) return 1;
    return O237_GET(x, z);
}
static int c237_iterate(void) {
    C237Node nb[8], here;
    if (s237_nheap == 0) return 0;
    c237_pop(&here);
    for (int dir = 0; dir < 6; dir++) {
        C237Node* n = &nb[dir];
        n->vx = here.vx + s237_dirs[dir].dx; n->vy = here.vy; n->vz = here.vz + s237_dirs[dir].dz;
        uint16_t dist = DM237(n->vx, n->vy, n->vz);
        n->dist = dist;
        if ((dist & 1) == 0) {
            if (!c237_blocked(&here, n) && labs(n->vy - here.vy) < 201) { n->dist = 0; continue; }
            n->dist = 1;
        } else if ((int32_t)dist <= (int32_t)here.dist - 288) n->dist = 1;
    }
    for (int dir = 0; dir < 6; dir++) {
        if (nb[dir].dist != 0) continue;
        uint16_t nr = dir != 5 ? nb[dir + 1].dist : nb[0].dist, nl = dir != 0 ? nb[dir - 1].dist : nb[5].dist;
        int32_t dist;
        if (nl < 2) dist = nr < 2 ? here.dist + 256 : ((nr + here.dist) >> 1) + 221;
        else if (nr < 2) dist = ((nl + here.dist) >> 1) + 221;
        else {
            int32_t r = nr - nl;
            dist = 0x10000 - (r * r) / 3;
            if (dist < 0) dist = 0;
            else { int32_t a = (dist >> 9) + 128; dist = (dist / a + a) >> 1; }
            dist += here.dist;
        }
        c237_push(&nb[dir], (uint16_t)dist);
    }
    return s237_nheap > 0;
}
static void c237_init(void) {   /* InitPathFinding */
    for (int i = 0; i < 16384; i++) s237_dc[i] = 0xFFFE;
    memset(s237_omap, 0, sizeof s237_omap);
    memset(s237_dun, 0, sizeof s237_dun);
    c237_spiral(1024, 0);
    s237_lastDist = 18000;
    for (int i = 0; i < 8; i += 2) s237_dlog[i] = 18000;   /* Driver 2's loop steps i twice */
    if (c634_on()) {
        /* C634 (#230, CHI_C634=1, default OFF): Driver 2's loop leaves the odd distanceReturnedLog entries as the previous run
         * left them; read by the search-restart test (maxret) they carried the end of a live run into its Quick Replay (the
         * live run started with the process's zeros) -> the replay restarted its cop map on other frames, a pursuing cop got
         * another steering target and the replay split (c190 Chicago ALL BUSES). Every restart now starts from the same host
         * state: odd entries 0 (= a fresh process), the heap cleared (its slot 1 is read before the first push) */
        for (int i = 1; i < 8; i += 2) s237_dlog[i] = 0;
        memset(s237_heap, 0, sizeof s237_heap);
        s237_cells = 0;
    }
    s237_pathFrames = 80; s237_extra = 6; s237_dlogi = 0;
    s237_tgt[0] = 0; s237_tgt[1] = -12367; s237_tgt[2] = 0;
    s237_tdsq = 0; s237_iters = 129; s237_nheap = 0;
    s239_lkp[0] = s239_lkp[1] = s239_lkp[2] = INT32_MAX;              /* C239: InitCops */
    memset(s239_fcl, 0, sizeof s239_fcl);                             /* C239 FRONT: InitCopState clears the flags */
    if (c239_front_on()) for (uint32_t s = 0; s < C237_NSLOT; s++) c239_fcl_write(s, 0);
}
static int32_t c237_nheight(int32_t vx, int32_t vy, int32_t vz) {   /* the node height + sdLevel (0) */
    if (O237_GET(vx >> 8, vz >> 8) != 0) { int32_t h = c237_mapheight(vx, vy, vz); return h & ~3; }
    return 0;
}
static int32_t c237_interp(int32_t px, int32_t py, int32_t pz) {   /* getInterpolatedDistance */
    int32_t nvx = ((px + (pz >> 1 & 511)) >> 9) * 512 - ((pz & 512) >> 1), nvz = (pz >> 9) << 9;
    int32_t nvy = c237_nheight(nvx, py, nvz);
    int32_t fz = pz - nvz, fx = (px - nvx) + (fz >> 1);
    int32_t sx = nvx + 256, sz = nvz + 512;
    int32_t a = DM237(nvx, nvy, nvz);
    int32_t svy = c237_nheight(sx, py, sz);
    int32_t b = DM237(sx, svy, sz), mn = a < b ? a : b, c, dist, x, res;
    int32_t qx, qz;
    if (fz < fx) { qx = sx + 256; qz = sz - 512; } else { qx = sx - 512; qz = sz; }
    int32_t qvy = c237_nheight(qx, py, qz);
    dist = DM237(qx, qvy, qz);
    c = mn < dist ? mn : dist;
    c += 341;
    if (c > 0xFFFF) c = 0xFFFF;
    else if (a > c) a = c;
    if (b > c) b = c;
    x = dist - a;
    if (c < dist) { x = c - a; dist = c; }
    if (fz < fx) { x = x * fx; res = (b - dist) * fz; }
    else         { x = x * fz; res = (b - dist) * fx; }
    a = a + ((x + res) >> 9);
    s237_lastDist = a & ~1;
    return s237_lastDist;
}
/* C239 (#91) CIVS part, CHI_C239_CIVS (default OFF until tested): pathfind.c addCivs - every CONTROL_TYPE_CIV_AI car
 * (Driver 1: AI records in a traffic / parked / roadblock state, not pursuit, not the player) XORs a 2 x 2 cell block at
 * each end of its box (oBox.location +- radii[2] = the forward axis x half length) into omap before the search's
 * iterations and again after them (= removed): the distance map routes round standing traffic. The decompiled end test
 * ('back block != front block') is taken as meant: an end whose block is the front's is not XOR-ed twice. */
static void c3_box(uint32_t c, uint32_t car, int32_t* bx, int32_t* bz);   /* C129 phase 3 (driver_chicago.c) */
static int c239_civs_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C239_CIVS"); on = !(e && *e == '0'); }   /* default ON since #91's tests (10.11.); =0 off */
    return on;
}
static int32_t s239_civ[24][4], s239_nciv;              /* per frame: front / back block (cell x, cell z & ~1) */
static void c239_civs_collect(void) {
    s239_nciv = 0;
    if (!c239_civs_on()) return;
    double isc = 65536.0 / (double)s_d2sf_scale;
    for (uint32_t r = 0; r < 22u; r++) {
        uint32_t rec = 0x80098950u + 0x50u * r, st = psx_mod_read_byte(rec + 1u);
        if (psx_mod_read_byte(rec) != r || st == 0u || st == 4u || st > 10u) continue;
        uint32_t car = 0x8009B0A4u + 0x18Cu * (r + 1u);
        int32_t hx = 186, hz = 520;
        c3_box(r + 1u, car, &hx, &hz);
        int32_t x = c237_to_d2((int32_t)psx_mod_read_word(car + 0x18u), s_d2sf_offx);
        int32_t z = c237_to_d2((int32_t)psx_mod_read_word(car + 0x20u), s_d2sf_offz);
        int32_t m02 = (int16_t)psx_mod_read_half(car + 8u), m22 = (int16_t)psx_mod_read_half(car + 0x14u);
        int32_t hl = (int32_t)lround(hz * isc), rx = (m02 * hl) >> 12, rz = (m22 * hl) >> 12;
        if (labs(x - s237_pl[0]) > 15000 || labs(z - s237_pl[2]) > 15000) continue;   /* outside the map window */
        int32_t* c = s239_civ[s239_nciv++];
        c[0] = (x + rx) >> 8; c[1] = (z + rz) >> 8; c[2] = (x - rx) >> 8; c[3] = (z - rz) >> 8;
    }
}
static void c239_addcivs(void) {
    for (int32_t i = 0; i < s239_nciv; i++) {
        const int32_t* c = s239_civ[i];
        uint8_t bits = (uint8_t)(3u << (c[1] & 6));
        O237_V(c[0], c[1]) ^= bits; O237_V(c[0] + 1, c[1]) ^= bits;
        if (c[2] != c[0] || (c[3] & ~1) != (c[1] & ~1)) {
            bits = (uint8_t)(3u << (c[3] & 6));
            O237_V(c[2], c[3]) ^= bits; O237_V(c[2] + 1, c[3]) ^= bits;
        }
    }
}
static void c237_update_map(int32_t vx, int32_t vy, int32_t vz) {   /* UpdateCopMap (player velocity in D2 units) */
    c237_invalidate_ends();
    c237_spiral(840, 1);                                            /* BloodyHell */
    if (s237_cam == 6 || (c239_sight_on() && s239_ppk == 1)) {   /* C239: player_position_known == 1 (spotted again) */
        s237_pathFrames = 0;
        for (int i = 0; i < 16384; i++) s237_dc[i] = 0xFFFE;
        s237_extra = 3;
    }
    if (s237_pathFrames != 0) {
        int32_t it = (int32_t)s237_cells > 6 ? 6 : (int32_t)s237_cells;
        int32_t i = s237_iters - it * 16 - it * 5;
        if (s237_extra != 0) { s237_extra--; i += 60; }
        if (i < 36) i = 36;
        c239_civs_collect(); c239_addcivs();               /* C239: addCivs (add) */
        while (--i >= 0)
            if (!c237_iterate()) { s237_pathFrames = 0; break; }
        c239_addcivs();                                    /* C239: addCivs (remove) */
    }
    if (s237_pathFrames == 0) {
        if (!c239_sight_on() || s239_seen || s239_nact == 0) {
            s237_tgt[0] = s237_pl[0] + vx * 8; s237_tgt[1] = s237_pl[1] + vy * 4; s237_tgt[2] = s237_pl[2] + vz * 8;
            s239_set++;
        } else if (s237_tgt[1] == -12367) {                       /* C239: no target yet = the player as he stands */
            s237_tgt[0] = s237_pl[0]; s237_tgt[1] = s237_pl[1]; s237_tgt[2] = s237_pl[2];
            s239_set++;
        } else s239_kept++;                                       /* C239: unseen = the map keeps the last seen point */
        for (int i = 0; i < 16384; i++) {
            int32_t d = s237_dc[i] + 8192;
            if (d & 1) d ^= 1;
            if (d > 0xFFFE) d = 0xFFFE;
            s237_dc[i] = (uint16_t)d;
        }
        C237Node st;
        st.vx = ((s237_tgt[0] + (s237_tgt[2] >> 1 & 511)) >> 9) * 512 - ((s237_tgt[2] & 512) >> 1);
        st.vz = (s237_tgt[2] >> 9) << 9;
        st.vy = c237_nheight(st.vx, s237_tgt[1], st.vz);
        st.dist = 0; st.pad = 0;
        s237_nheap = 0;
        int32_t dx = s237_tgt[0] - st.vx, dz = s237_tgt[2] - st.vz;
        c237_push_seed(&st);
        st.vx += 256; st.vz += 512; c237_push_seed(&st);
        if (dz < dx + dz / 2) { st.vx += 256; st.vz -= 512; }
        else st.vx -= 512;
        c237_push_seed(&st);
    }
    s237_pathFrames++;
    int32_t maxret = 0;
    for (int i = 0; i < 8; i++) if (s237_dlog[i] > maxret) maxret = s237_dlog[i];
    if (s237_pathFrames > 250 || (int32_t)s237_heap[1].dist - maxret > 3000) s237_pathFrames = 0;
    int32_t dx = (s237_tgt[0] - s237_pl[0]) >> 4, dy = (s237_tgt[1] - s237_pl[1]) >> 4, dz = (s237_tgt[2] - s237_pl[2]) >> 4;
    s237_tdsq = dx * dx + dy * dy + dz * dz;
}
static int32_t c237_heading(int32_t vx, int32_t vy, int32_t vz) {   /* getHeadingToPlayer */
    int32_t dx = (vx - s237_pl[0]) >> 4, dy = (vy - s237_pl[1]) >> 4, dz = (vz - s237_pl[2]) >> 4;
    int64_t here = (int64_t)dx * dx + (int64_t)dy * dy + (int64_t)dz * dz;
    if ((int64_t)s237_tdsq * 2 <= here * 3) {
        int32_t d1 = c237_interp(vx - 128, vy, vz - 128), d2 = c237_interp(vx + 128, vy, vz - 128), d3 = c237_interp(vx, vy, vz + 128);
        if (d3 > 61440) {
            if (c239_sight_on() && s239_lkp[0] != INT32_MAX)              /* C239: Driver 2's lastKnownPosition */
                return c237_atan(s239_lkp[0] - vx, s239_lkp[2] - (vz + 128));
            return c237_atan(s237_pl[0] - vx, s237_pl[2] - (vz + 128));   /* lastKnownPosition = the player */
        }
        if (d3 > 1536)
            return c237_atan((d1 - d2) * 2, d1 + d2 - d3 * 2);
    }
    return c237_atan(s237_pl[0] - vx, s237_pl[2] - vz);
}
static void c237_wibble(int32_t fx, int32_t fy, int32_t fz, int32_t distance, int32_t* tx, int32_t* tz) {   /* WibbleDownTheRoad */
    int32_t px = fx, pz = fz;
    for (int j = 0; j < 4; j++) {
        int32_t val = c237_heading(px, fy, pz);
        if (j == 0) { s237_dlog[s237_dlogi & 7] = s237_lastDist; s237_dlogi++; }
        px += ((distance >> 2) * d2sf_rsin(val)) >> 12;
        pz += ((distance >> 2) * d2sf_rcos(val)) >> 12;
    }
    *tx = px; *tz = pz;
}

/* C239 (#91) FRONT part, CHI_C239_FRONT (default OFF until tested; needs the exe group c239f, CHI_C239F_EXE): cop_ai.c
 * CopControl1's frontLClear / frontRClear - every 8 frames (CameraCnt & 7 == 0) CellAtPositionEmpty(80) at 400 ahead -+ 150
 * to the side (D2 units, the car's matrix), kept per cop slot between the tests, written as FCL[slot] (0x80093950: 0x80 valid,
 * bit 0 left clear, bit 1 right clear; 0 = Driver 1's zones) for the exe's zone choice (exe_patches.py c239f). */
#define C239_FCL_ADDR 0x80093950u
static int c239_front_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C239_FRONT"); on = !(e && *e == '0'); }   /* default ON since #91's tests (10.11.); =0 off */
    return on;
}
static void c239_fcl_write(uint32_t slot, uint8_t v) {
    if (slot >= C237_NSLOT) return;
    if (psx_mod_read_byte(C239_FCL_ADDR + slot) != v) psx_mod_write_byte(C239_FCL_ADDR + slot, v);
}
static uint8_t c239_front_test(uint32_t car, int32_t cx, int32_t cy, int32_t cz) {   /* D2 units (c237 frame) */
    int32_t m00 = (int16_t)psx_mod_read_half(car + 4u), m02 = (int16_t)psx_mod_read_half(car + 8u);
    int32_t m10 = (int16_t)psx_mod_read_half(car + 0xAu), m12 = (int16_t)psx_mod_read_half(car + 0xEu);
    int32_t m20 = (int16_t)psx_mod_read_half(car + 0x10u), m22 = (int16_t)psx_mod_read_half(car + 0x14u);
    uint8_t v = 0x80u;
    if (c237_cell_empty(cx + ((m02 * 400 - m00 * 150 + 2048) >> 12), cy + ((m12 * 400 - m10 * 150 + 2048) >> 12),
                        cz + ((m22 * 400 - m20 * 150 + 2048) >> 12), 80)) v |= 1u;
    if (c237_cell_empty(cx + ((m02 * 400 + m00 * 150 + 2048) >> 12), cy + ((m12 * 400 + m10 * 150 + 2048) >> 12),
                        cz + ((m22 * 400 + m20 * 150 + 2048) >> 12), 80)) v |= 2u;
    return v;
}
/* GlobalTimeStep entry: one Driver 2 cop-map step, then each pursuing cop's target for this frame's handler run */
static void c237_frame(void) {
    static uint32_t last_fc = 0xFFFFFFFFu; static int was = 0;
    if (!c237_active()) {
        if (was || psx_mod_read_word(C237_ENA_ADDR)) { psx_mod_write_word(C237_ENA_ADDR, 0u); was = 0; }
        if (c239_front_on()) for (uint32_t s = 0; s < C237_NSLOT; s++) { s239_fcl[s] = 0; c239_fcl_write(s, 0); }   /* C239: Driver 1's zones */
        last_fc = 0xFFFFFFFFu;
        return;
    }
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (!was || fc < last_fc || last_fc == 0xFFFFFFFFu) {
        s237_cam = (int32_t)fc;
        const uint32_t pc = 0x8009B0A4u;
        s237_pl[0] = c237_to_d2((int32_t)psx_mod_read_word(pc + 0x18u), s_d2sf_offx);
        s237_pl[2] = c237_to_d2((int32_t)psx_mod_read_word(pc + 0x20u), s_d2sf_offz);
        c237_init();
    }
    was = 1;
    if (fc == last_fc) return;                       /* once per game frame */
    last_fc = fc;
    s237_cam = (int32_t)fc;
    const uint32_t pc = 0x8009B0A4u;
    double isc = 65536.0 / (double)s_d2sf_scale;
    s237_pl[0] = c237_to_d2((int32_t)psx_mod_read_word(pc + 0x18u), s_d2sf_offx);
    s237_pl[1] = (int32_t)lround((int32_t)psx_mod_read_word(pc + 0x1Cu) * isc);
    s237_pl[2] = c237_to_d2((int32_t)psx_mod_read_word(pc + 0x20u), s_d2sf_offz);
    int32_t vx = (int32_t)lround(((int32_t)psx_mod_read_word(pc + 0x40u) >> 12) * isc);
    int32_t vy = (int32_t)lround(((int32_t)psx_mod_read_word(pc + 0x44u) >> 12) * isc);
    int32_t vz = (int32_t)lround(((int32_t)psx_mod_read_word(pc + 0x48u) >> 12) * isc);
    if (c239_sight_on()) {                           /* C239: Driver 1's detection words = Driver 2's (cop_ai.c ControlCops) */
        s239_seen = psx_mod_read_word(0x80097704u) != 0u;
        s239_ppk = (int32_t)psx_mod_read_word(0x8009770Cu);
        s239_nact = 0;
        for (uint32_t r = 0; r < 24u; r++)
            if (psx_mod_read_byte(0x80098950u + 0x50u * r + 1u) == 4u && psx_mod_read_byte(0x80098950u + 0x50u * r + 5u)) s239_nact++;
        if (s239_ppk > 0) { s239_lkp[0] = s237_pl[0]; s239_lkp[1] = s237_pl[1]; s239_lkp[2] = s237_pl[2]; }
    }
    c237_update_map(vx, vy, vz);
    {   /* C634 test aid (#230, CHI_C634_HLOG=1): per game frame a hash of the host cop map (omap, distance cache, dunyet, heap, target) to diff a live run against its replay */
        static int hl = -1; if (hl < 0) { const char* e = getenv("CHI_C634_HLOG"); hl = e && (*e == '1' || *e == '2'); }
        if (hl) {
            uint32_t ho = 2166136261u, hd = 2166136261u, hu = 2166136261u;
            for (size_t i = 0; i < sizeof s237_omap; i++) ho = (ho ^ ((const uint8_t*)s237_omap)[i]) * 16777619u;
            for (size_t i = 0; i < 16384; i++) hd = (hd ^ s237_dc[i]) * 16777619u;
            for (size_t i = 0; i < sizeof s237_dun; i++) hu = (hu ^ ((const uint8_t*)s237_dun)[i]) * 16777619u;
            fprintf(stdout, "driver.chicago: C634H f%u omap %08x dc %08x dun %08x heap %u pf %d cells %u tgt %d %d %d pl %d %d dlog %d %d %d %d %d %d %d %d i %d h1 %u\n", (unsigned)fc,
                    (unsigned)ho, (unsigned)hd, (unsigned)hu, (unsigned)s237_nheap, (int)s237_pathFrames, (unsigned)s237_cells,
                    (int)s237_tgt[0], (int)s237_tgt[1], (int)s237_tgt[2], (int)s237_pl[0], (int)s237_pl[2],
                    (int)s237_dlog[0], (int)s237_dlog[1], (int)s237_dlog[2], (int)s237_dlog[3], (int)s237_dlog[4], (int)s237_dlog[5],
                    (int)s237_dlog[6], (int)s237_dlog[7], (int)s237_dlogi, (unsigned)s237_heap[1].dist);
        }
    }
    psx_mod_write_word(C237_ENA_ADDR, 1u);
    uint32_t valid[C237_NSLOT] = { 0 };
    static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_C237_LOG"); lg = e && *e == '1'; }
    for (uint32_t r = 0; r < 24u; r++) {
        uint32_t rec = 0x80098950u + 0x50u * r;
        uint32_t slot = psx_mod_read_byte(rec + 5u), st = psx_mod_read_byte(rec + 1u);
        if (!slot || slot >= C237_NSLOT || st != 4u) continue;
        uint32_t car = 0x8009B0A4u + 0x18Cu * (r + 1u);
        int32_t cx = c237_to_d2((int32_t)psx_mod_read_word(car + 0x18u), s_d2sf_offx);
        int32_t cy = (int32_t)lround((int32_t)psx_mod_read_word(car + 0x1Cu) * isc);
        int32_t cz = c237_to_d2((int32_t)psx_mod_read_word(car + 0x20u), s_d2sf_offz);
        int32_t spd = (int32_t)psx_mod_read_word(car + 0x108u);
        int32_t dist = (int32_t)lround(spd * 10 * isc) + 680, tx, tz;
        if (dist < 680) dist = 680;
        /* the map is a 128 x 256 window round the player (omap / distanceCache wrap at +-16384): a cop outside it would read
         * another place's distances. Driver 2 never has a pursuing cop that far (Driver 1's Nightmare chasers can): such a
         * cop takes getHeadingToPlayer's own 'not reached' answer = straight at the player, one look-ahead step */
        if (labs(cx - s237_pl[0]) > 15000 || labs(cz - s237_pl[2]) > 15000) {
            int32_t val = c237_atan(s237_pl[0] - cx, s237_pl[2] - cz);
            tx = cx + ((dist * d2sf_rsin(val)) >> 12); tz = cz + ((dist * d2sf_rcos(val)) >> 12);
        } else
            c237_wibble(cx, cy, cz, dist, &tx, &tz);
        uint32_t o = C237_OVR_ADDR + 12u * slot;
        psx_mod_write_word(o + 4u, (uint32_t)c237_to_d1(tx, s_d2sf_offx));
        psx_mod_write_word(o + 8u, (uint32_t)c237_to_d1(tz, s_d2sf_offz));
        psx_mod_write_word(o, 1u);
        valid[slot] = 1;
        if (c239_front_on()) {                         /* C239: frontL/RClear every 8 frames, kept in between */
            /* outside the map window (+-15000 D2) the scenery there is not loaded (every corner reads blocked):
             * Driver 1's zones (0), as Driver 2 never has a pursuer that far */
            if (labs(cx - s237_pl[0]) > 15000 || labs(cz - s237_pl[2]) > 15000) s239_fcl[slot] = 0;
            else if ((fc & 7u) == 0u || !(s239_fcl[slot] & 0x80u)) s239_fcl[slot] = c239_front_test(car, cx, cy, cz);
            c239_fcl_write(slot, s239_fcl[slot]);
        }
        if (lg && (fc % 30u) == 0u)
            fprintf(stdout, "driver.chicago: C237 f%u slot %u cop D2 (%d %d) -> (%d %d) dist %d map %d\n", (unsigned)fc, (unsigned)slot,
                    (int)cx, (int)cz, (int)tx, (int)tz, (int)s237_lastDist, (int)s237_pathFrames);
    }
    {   /* C239 test aid (CHI_C239_LOG=1): the sight state and the map's search target vs the player, 1 line / s */
        static int l9 = -1; if (l9 < 0) { const char* e = getenv("CHI_C239_LOG"); l9 = e && *e == '1'; }
        if (l9 && c239_sight_on() && (fc % 30u) == 0u)
            fprintf(stdout, "driver.chicago: C239 sight f%u seen %d ppk %d oos %d active %d target D2 (%d %d) player (%d %d) lkp (%d %d) restarts set %u kept %u\n",
                    (unsigned)fc, (int)s239_seen, (int)s239_ppk, (int)psx_mod_read_word(0x80097744u), (int)s239_nact,
                    (int)s237_tgt[0], (int)s237_tgt[2], (int)s237_pl[0], (int)s237_pl[2], (int)s239_lkp[0], (int)s239_lkp[2],
                    (unsigned)s239_set, (unsigned)s239_kept);
    }
    if (c239_front_on()) for (uint32_t s = 0; s < C237_NSLOT; s++) if (!valid[s]) { s239_fcl[s] = 0; c239_fcl_write(s, 0); }
    for (uint32_t s = 0; s < C237_NSLOT; s++)
        if (!valid[s] && psx_mod_read_word(C237_OVR_ADDR + 12u * s)) psx_mod_write_word(C237_OVR_ADDR + 12u * s, 0u);
}

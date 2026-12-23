/* C912 (Infrastructure #416 23.12.2026, user probe 83, Chicago (80623,172967) / (80603,169784)): cars touching a wall between two
 * road heights are snapped up onto the other road and flip (lower side) or lose the ground under the wall-side wheels (upper side).
 * Cause: Driver 2's road height changes exactly at the UPPER face of such a wall. A car's corners (+-185 x +-520) reach further
 * than its collision box against walls (+-169 x +-520), and a box is only pushed out one frame after it went in: a corner behind the
 * wall gets the OTHER road's height, and Driver 1's StepOneCar 0x8001D6E4 lifts the whole car by the deepest corner's depth (any
 * depth). C421 stops steps of >= 400 D2 (528 D1); where the lower road is a ramp the step shrinks from 1024 D2 to 0 along the wall,
 * so every ramp beside a wall has a stretch of 1 .. 399 D2 = up to +527 in one frame. Driver 2 has no rule for it either
 * (REDRIVER2 wheelforces.c StepOneCar 535: takes body points 1 .. 799 deep, lifts by depth x n_y; line 316: compression > 800 = 12);
 * it is only rarer there: three scenery checks a frame for a player's car (handling.c GlobalTimeStep) keep the corners shallower.
 * CHI_C912=1 (runtime, default OFF; beyond Driver 2): for StepOneCar's body (ra 0x8001D938) and wheel (0x8001E488) queries of any
 * car in a Driver 2 city: when the ground on the way from the car's centre to the point JUMPS (more than CHI_C912_T, D2 units, within
 * 1/64 of the way) and one of Driver 1's own solid collision boxes at the car's height (the test CarBuildingCollision uses) lies
 * between the two, the point is asked for just before the jump and that plane is continued to the point: the car keeps its own
 * road's level under the wall, from both sides. No wall there (kerbs, ramps, deck edges, stairs), a car above / below the wall
 * (jumps, bridges), leaves (C253), water and 'no ground' (C421 / C480): nothing changes, not a bit. Host code, reads only the guest's
 * cell objects; PS1: the same test in the guest FindSurface path of StepOneCar, only entered when a point's plane is not the
 * centre's (needs C37's guest lookup first, M8). */
int chi_c912_wall(int32_t cx, int32_t cy, int32_t cz, int32_t px, int32_t pz);   /* c204_plugin.c: Driver 1's cell walk */
static int c912_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C912"); v = e && *e == '1'; } return v; }
static int32_t c912_t(void) { static int32_t v = -1; if (v < 0) { const char* e = getenv("CHI_C912_T"); v = e && *e ? atoi(e) : 48; } return v; }
static uint32_t s_c912_n[3];                             /* counters: other plane, jump, wall */
static int c912_surf_ok(const uint8_t* p) { int s = p ? le16(p) : 9; return s != 9 && s != 6 && !(s >= 16 && s < 32); }
/* the first height jump (> T) on the way a -> b in 64 steps (<= 8 D2 each for a car); 1 = found, (*px, *pz) = the last point before it */
static int c912_jump(const uint8_t* pa, int32_t ax, int32_t az, int32_t bx, int32_t bz, int32_t vy, int32_t T, int32_t* ox, int32_t* oz) {
    int32_t px = ax, pz = az; const uint8_t* pp = pa;
    for (int k = 1; k <= 64; k++) {
        int32_t sx = ax + (bx - ax) * k / 64, sz = az + (bz - az) * k / 64;
        const uint8_t* q = d2sf_cell(sx, sz, vy);
        if (!c912_surf_ok(q)) return 0;
        if (q != pp && labs(d2sf_height(q, sx, sz) - d2sf_height_from(pp, px, pz, sx, sz)) > T) { *ox = px; *oz = pz; return 1; }
        px = sx; pz = sz; pp = q;
    }
    return 0;
}
/* the car's own side: the place its centre was last seen at without a wall + a height jump on the way from the one before (a hit can
 * move the centre over a thin wall for a frame until C326 puts it back); kept for at most 3 game frames and 700 units.
 * Not known (first frame, a loaded state): the place a frame ago by the velocity */
static struct { uint32_t fc, held; int32_t x, z; } s_c912_p[25];
static int32_t c912_d2x(int32_t x) { return (int32_t)(((int64_t)(x - s_d2sf_offx) << 16) / s_d2sf_scale); }
static int32_t c912_d2z(int32_t z) { return (int32_t)(((int64_t)(z - s_d2sf_offz) << 16) / s_d2sf_scale); }
static int c912_over(int32_t ax, int32_t az, int32_t bx, int32_t bz, int32_t cy, int32_t cy2, int32_t T) {   /* a -> b goes over a wall with a jump */
    int32_t ax2 = c912_d2x(ax), az2 = c912_d2z(az), bx2 = c912_d2x(bx), bz2 = c912_d2z(bz), jx, jz;
    const uint8_t *a = d2sf_cell(ax2, az2, cy2), *b = d2sf_cell(bx2, bz2, cy2);
    return a != b && c912_surf_ok(a) && c912_surf_ok(b) && labs(d2sf_height(b, bx2, bz2) - d2sf_height_from(a, ax2, az2, bx2, bz2)) > T
        && c912_jump(a, ax2, az2, bx2, bz2, cy2, T, &jx, &jz) && chi_c912_wall(ax, cy, az, bx, bz);
}
static void c912_side(int32_t* cx, int32_t cy, int32_t* cz, int32_t vx, int32_t vz, int32_t cy2, int32_t T) {
    static uint32_t ci, lfc = 0xFFFFFFFFu; static int32_t lx, lz, rx, rz;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (lfc != fc || lx != *cx || lz != *cz) {               /* this car's first question in this frame */
        lfc = fc; lx = rx = *cx; lz = rz = *cz;
        for (ci = 0; ci < 25u; ci++) if (fr32(0x8009B0BCu + 0x18Cu * ci) == lx && fr32(0x8009B0C4u + 0x18Cu * ci) == lz) break;
        if (ci < 25u) {
            int32_t ox = s_c912_p[ci].x, oz = s_c912_p[ci].z; uint32_t held = s_c912_p[ci].held;
            if (s_c912_p[ci].fc + 1u != fc || labs(ox - lx) > 1500 || labs(oz - lz) > 1500) { ox = lx - vx; oz = lz - vz; held = 0; }
            if (held < 3u && labs(ox - lx) <= 700 && labs(oz - lz) <= 700 && (ox != lx || oz != lz) && c912_over(ox, oz, lx, lz, cy, cy2, T)) {
                rx = ox; rz = oz; held++;
            } else held = 0;
            s_c912_p[ci].fc = fc; s_c912_p[ci].x = rx; s_c912_p[ci].z = rz; s_c912_p[ci].held = held;
        }
    }
    *cx = rx; *cz = rz;
}
/* 1 = (*qx, *qz) (D2) is the last point of the car's own level before the wall */
static int c912_own_level(struct CPUState* cpu, const uint8_t* pl, int32_t x2, int32_t z2, int32_t vy2, int32_t* qx, int32_t* qz) {
    uint32_t spc = cpu->gpr[29], ra = cpu->gpr[31];
    if ((ra != 0x8001D938u && ra != 0x8001E488u) || cpu->gpr[4] != spc + 0x88u) return 0;
    int32_t cx = fr32(spc + 0x34u), cy = fr32(spc + 0x38u), cz = fr32(spc + 0x3Cu), T = c912_t();
    int32_t cy2 = (int32_t)(((int64_t)cy << 16) / s_d2sf_scale);
    c912_side(&cx, cy, &cz, (fr32(spc + 0x40u) + 0x800) >> 12, (fr32(spc + 0x48u) + 0x800) >> 12, cy2, T);   /* first: its note is needed in the next frame */
    int32_t cx2 = c912_d2x(cx), cz2 = c912_d2z(cz);
    const uint8_t* cpl = d2sf_cell(cx2, cz2, cy2);
    if (cpl == pl || !c912_surf_ok(pl) || !c912_surf_ok(cpl)) return 0;
    s_c912_n[0]++;
    if (labs(d2sf_height(pl, x2, z2) - d2sf_height_from(cpl, cx2, cz2, x2, z2)) <= T) return 0;
    if (labs(x2 - cx2) > 3000 || labs(z2 - cz2) > 3000) return 0;
    if (!c912_jump(cpl, cx2, cz2, x2, z2, vy2, T, qx, qz)) return 0;
    s_c912_n[1]++;
    if (!chi_c912_wall(cx, cy, cz, fr32(spc + 0x88u), fr32(spc + 0x90u))) return 0;
    s_c912_n[2]++;
    static int nl; static uint32_t lf;
    uint32_t f = psx_mod_read_word(0x800970D8u);
    if (nl < 40 && f - lf > 30u) { nl++; fprintf(stdout, "driver.chicago: C912 f%u car at %d %d %d keeps its own level behind a wall\n", (unsigned)f, (int)cx, (int)cy, (int)cz); fflush(stdout); }
    lf = f;
    return 1;
}

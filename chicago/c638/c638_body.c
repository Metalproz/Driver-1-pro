/* C638 (Infrastructure #208, 23.11., user probe-58 feedback: 'buses driving downhill clip their front / back into the road and
 * sometimes flip or leave their lane'). Included by driver_chicago.c before d2sf_entry.
 * Cause: Driver 1's StepOneCar 0x8001D6E4 tests the ground with ONE body-point table for every car (0x80086698: 12 points; the
 * first 4 = bottom corners +-185, -80, +-520, used alone while the car is upright, m[1][1] > 2048), so a bus / truck (Havana GM bus
 * 2 x 230 x 1820, Rio Flxible 2 x 255 x 2104 after x 1.32) is held up by the corners of a 370 x 1040 car: its front / back
 * (300-600 units beyond them) are never tested and sink into the road where the slope changes (bottom of a hill, kerbs), and
 * a car resting on points 2 / 3 of its own length pitches / rolls easily. Driver 2 (REDRIVER2 handling.c / wheelforces.c
 * StepOneCar) tests the 12 cPoints of the car's OWN model (car_cos->cPoints, after FixCarCos) - the bus's corners at its
 * bumpers. Fix (CHI_C638=1, runtime, default OFF): at FindSurfaceD2's entry for StepOneCar's body query (ra 0x8001D938) the
 * query point (StepOneCar's stack sp + 0x88, world) and its lever arm (sp + 0xC8 = point - car position, computed before the
 * call) are replaced by the same table point stretched to the car's Driver 2 model: bottom corners = Driver 2's cPoints[0..3]
 * rect (car_shadow.bin, x 1.32, the frame C362 uses for the shadow = Driver 1's table frame) at the cPoints' own height (Driver 2's
 * bottom y above its origin + its rest height - our origin's rest height from the cosmetics row), upper / roof points scaled by the
 * same length / width ratios between that bottom and Driver 2's highest cPoint. Only cars whose model is longer than 1100 (bus / truck / limousine;
 * Driver 1's table: 1040) or wider than 420; everything else (every Driver 1 car, Driver 2 sedans, classic Driver 1) is
 * untouched. The 4 bottom answers also become the car's ground corners (car +0x88..; = Driver 2's SetShadowPoints, cPoints
 * 0..3): C362 / C628 shadows of such a car get no extra stretch (c638_corners_long). Cars: Driver 2 cities via C362's car ->
 * Driver 2 model map (traffic, the special, the own car's Driver 2 pack); Driver 1 cities: the C628 Driver 1 bus (Havana 10).
 * Test aid CHI_C638_LOG=1 (first 200 changed points). Host-only (M8: a per-model 12-point table in guest RAM + StepOneCar
 * reading the table of the car's model = one exe site, 3-4 words). */
static const int16_t* c362_rect_car(uint32_t ci);
static const int16_t* c362_rect(int city, int m);
int chi_c628_d1_bus(void);
static int c638_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C638"); v = e && *e == '1'; } return v; }
static uint32_t s_c638_fc[25];                           /* frame (| 0x80000000) of the last stretched bottom corner, per car */
static int16_t s_c362_t[4][13][6];                       /* (tentative; defined with C362 below) */
/* Driver 2's long models (cPoints after FixCarCos, x 1.32; REDRIVER2 data from the player's LCF files, chicago/c362/d2cars.py):
 * city, model, bottom corners' y (mean of cPoints 0..3), the highest upper point's y (cPoints 4..11), above Driver 2's origin */
static const int16_t k_c638_y[][4] = {
    { 0, 8, 72, 525 }, { 0, 9, 40, 465 }, { 0, 10, 68, 511 }, { 0, 11, -98, 723 },
    { 1, 8, 56, 388 }, { 1, 9, -3, 437 }, { 1, 10, 12, 470 },
    { 2, 8, 29, 235 }, { 2, 9, 40, 429 }, { 2, 10, 16, 521 }, { 2, 11, 30, 381 },
    { 3, 8, 3, 544 }, { 3, 10, 23, 503 }, { 3, 11, 1, 227 }, { 3, 12, 16, 525 } };
/* the long-car rect (xmin, xmax, zmin, zmax, D2 rest height, wheel) of car ci + its bottom / top y (Driver 2 frame), or NULL */
static const int16_t* c638_rect(uint32_t ci, int32_t* ybot, int32_t* ytop) {
    const int16_t* r = NULL;
    if (ci && chi_c628_d1_bus() && psx_mod_read_byte(0x80098950u + 0x50u * (ci - 1u) + 0x10u) == 5u)
        r = c362_rect(1, 10);                            /* C628: the Driver 1 bus = Havana's GM bus (Driver 2 model 10) */
    else
        r = c362_rect_car(ci);
    if (!r || r < &s_c362_t[0][0][0] || r >= &s_c362_t[0][0][0] + 4 * 13 * 6) return NULL;   /* (a Driver 1 pack's own rect) */
    if (r[3] - r[2] <= 1100 && r[1] - r[0] <= 420) return NULL;
    int idx = (int)((r - &s_c362_t[0][0][0]) / 6), city = idx / 13, model = idx % 13;
    for (size_t i = 0; i < sizeof k_c638_y / sizeof k_c638_y[0]; i++)
        if (k_c638_y[i][0] == city && k_c638_y[i][1] == model) { *ybot = k_c638_y[i][2]; *ytop = k_c638_y[i][3]; return r; }
    return NULL;
}
static void c638_body(struct CPUState* cpu, uint32_t address) {
    if (address != FINDSURF_FN || cpu->gpr[31] != 0x8001D938u || !c638_on() || !psx_mod_game_started()) return;
    uint32_t sp = cpu->gpr[29], pa = cpu->gpr[4];
    if (pa != sp + 0x88u) return;
    int32_t tx = fr32(sp + 0x34u), ty = fr32(sp + 0x38u), tz = fr32(sp + 0x3Cu);
    uint32_t ci = 25u;
    for (uint32_t i = 0; i < 25u; i++) {
        uint32_t c = 0x8009B0A4u + 0x18Cu * i;
        if (fr32(c + 0x18u) == tx && fr32(c + 0x20u) == tz) { ci = i; break; }
    }
    if (ci >= 25u) return;
    int32_t yb2, yt2;
    const int16_t* r = c638_rect(ci, &yb2, &yt2);
    if (!r || r[4] <= 0) return;
    uint32_t mdl = ci ? psx_mod_read_byte(0x80098950u + 0x50u * (ci - 1u) + 0x10u) : 0u;
    if (mdl > 5u) return;
    int32_t h1 = -(int32_t)(int16_t)psx_mod_read_half(0x800A0E20u + 100u * mdl + 66u) - 1;   /* origin above the road at rest */
    if (h1 < 40 || h1 > 600) return;
    int32_t yb = r[4] + yb2 - h1, yt = r[4] + yt2 - h1;   /* Driver 1 car frame (y up): bottom corners / roof */
    if (yt < yb + 100) yt = yb + 100;
    uint32_t car = 0x8009B0A4u + 0x18Cu * ci;
    int32_t m[9];
    for (int k = 0; k < 9; k++) m[k] = (int16_t)psx_mod_read_half(car + 4u + 2u * (uint32_t)k);
    int32_t px = fr32(pa), py = fr32(pa + 4u), pz = fr32(pa + 8u);
    int64_t dx = px - tx, dy = py - ty, dz = pz - tz;     /* local = M^T (p - T) */
    int32_t lx = (int32_t)((m[0] * dx + m[3] * dy + m[6] * dz) / 4096), ly = (int32_t)((m[1] * dx + m[4] * dy + m[7] * dz) / 4096);
    int32_t lz = (int32_t)((m[2] * dx + m[5] * dy + m[8] * dz) / 4096);
    int k = -1;
    int16_t v[3];
    for (int i = 0; i < 12; i++) {
        uint32_t a = 0x80086698u + 8u * (uint32_t)i;
        v[0] = (int16_t)psx_mod_read_half(a); v[1] = (int16_t)psx_mod_read_half(a + 2u); v[2] = (int16_t)psx_mod_read_half(a + 4u);
        if (abs(v[0] - lx) <= 4 && abs(v[1] - ly) <= 4 && abs(v[2] - lz) <= 4) { k = i; break; }
    }
    if (k < 0) return;                                   /* MINIS / another table: not ours to change */
    /* Driver 1's table extents: x +-185, z +-520 (bottom), y -80 .. 130 */
    double sxp = r[1] / 185.0, sxn = -r[0] / 185.0, szp = r[3] / 520.0, szn = -r[2] / 520.0;
    if (sxp < 0.5 || sxn < 0.5 || szp < 0.5 || szn < 0.5) return;
    int32_t nx, ny, nz;
    nx = (int32_t)lround(v[0] * (v[0] >= 0 ? sxp : sxn));
    nz = (int32_t)lround(v[2] * (v[2] >= 0 ? szp : szn));
    ny = yb + (int32_t)lround((double)(v[1] + 80) / 210.0 * (double)(yt - yb));   /* table y -80 (bottom) .. 130 (roof) */
    int32_t qx = (int32_t)((m[0] * nx + m[1] * ny + m[2] * nz) >> 12) + tx;
    int32_t qy = (int32_t)((m[3] * nx + m[4] * ny + m[5] * nz) >> 12) + ty;
    int32_t qz = (int32_t)((m[6] * nx + m[7] * ny + m[8] * nz) >> 12) + tz;
    psx_mod_write_word(pa, (uint32_t)qx); psx_mod_write_word(pa + 4u, (uint32_t)qy); psx_mod_write_word(pa + 8u, (uint32_t)qz);
    psx_mod_write_word(sp + 0xC8u, (uint32_t)(qx - tx)); psx_mod_write_word(sp + 0xCCu, (uint32_t)(qy - ty));
    psx_mod_write_word(sp + 0xD0u, (uint32_t)(qz - tz));
    if (k < 4) s_c638_fc[ci] = psx_mod_read_word(0x800970D8u) | 0x80000000u;
    static int lg = -1; static int nl;
    if (lg < 0) { const char* e = getenv("CHI_C638_LOG"); lg = e && *e == '1'; }
    if (lg && nl < 200) {
        nl++;
        fprintf(stdout, "driver.chicago: C638 car %u point %d local (%d,%d,%d) -> (%d,%d,%d) (frame %u)\n", (unsigned)ci, k,
                v[0], v[1], v[2], (int)nx, (int)ny, (int)nz, (unsigned)psx_mod_read_word(0x800970D8u));
    }
}
/* C362 / shadows: 1 = car `car`'s ground corners (+0x88..) are this frame's / last frame's stretched C638 corners (no stretch) */
static int c638_corners_long(uint32_t car) {
    if (!c638_on() || car < 0x8009B0A4u || (car - 0x8009B0A4u) % 0x18Cu) return 0;
    uint32_t ci = (car - 0x8009B0A4u) / 0x18Cu;
    if (ci >= 25u || !(s_c638_fc[ci] & 0x80000000u)) return 0;
    uint32_t fc = psx_mod_read_word(0x800970D8u) | 0x80000000u;
    return fc - s_c638_fc[ci] <= 1u;
}
/* test aid CHI_C638_PEN=1 (never for probes): once per game frame, every long car's 4 bottom corners at its OWN bumpers (the
 * Driver 2 rect at the cPoints' height, whatever StepOneCar tested) against Driver 2's ground (chi_c204_d2_height, Driver 2 maps):
 * penetration = ground - corner (> 0 = the bus's front / back inside the road). Every 300 game frames one summary line (corner
 * samples, > 30 / > 60 / > 120 deep, max, and long cars whose |m[1][1]| < 2048 = tipped > 60 degrees) and one line per frame
 * where a corner is > 60 deep (first 40) - the runner's slope proof reads them. */
int chi_c204_d2_height(int32_t x, int32_t y, int32_t z, int32_t* out);
static void c638_pen_frame(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C638_PEN"); on = e && *e == '1'; }
    if (!on || !psx_mod_game_started()) return;
    static uint32_t lfc = 0xFFFFFFFFu, nfr, ns, n30, n60, n120, ntip, nlines, ntipev; static int32_t mx;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == lfc) return;
    lfc = fc; nfr++;
    for (uint32_t ci = 0; ci < 25u; ci++) {
        if (ci && psx_mod_read_byte(0x80098950u + 0x50u * (ci - 1u) + 1u) == 0u && ci != 24u) continue;
        int32_t yb2, yt2;
        const int16_t* r = c638_rect(ci, &yb2, &yt2);
        if (!r || r[4] <= 0) continue;
        uint32_t car = 0x8009B0A4u + 0x18Cu * ci, mdl = ci ? psx_mod_read_byte(0x80098950u + 0x50u * (ci - 1u) + 0x10u) : 0u;
        if (mdl > 5u) continue;
        int32_t h1 = -(int32_t)(int16_t)psx_mod_read_half(0x800A0E20u + 100u * mdl + 66u) - 1;
        if (h1 < 40 || h1 > 600) continue;
        int32_t yb = r[4] + yb2 - h1, m[9], tx = fr32(car + 0x18u), ty = fr32(car + 0x1Cu), tz = fr32(car + 0x20u);
        if (!(tx | tz)) continue;
        for (int k = 0; k < 9; k++) m[k] = (int16_t)psx_mod_read_half(car + 4u + 2u * (uint32_t)k);
        static uint8_t tst[25];                          /* tip events: a long car going from upright (|m11| >= 3000) to < 2048 */
        if (abs(m[4]) >= 3000) tst[ci] = 0;
        if (abs(m[4]) < 2048) {
            ntip++;
            if (!tst[ci]) { tst[ci] = 1; ntipev++; }
            static uint32_t ntl;
            if (fc > 60u && ntl < 30u && (fc % 15u) == 0u) { ntl++; fprintf(stdout, "driver.chicago: C638T f%u car %u tipped m11 %d at %d %d %d\n", (unsigned)fc, (unsigned)ci, (int)m[4], (int)tx, (int)ty, (int)tz); }
        }
        for (int c = 0; c < 4; c++) {
            int32_t lx = (c & 1) ? r[1] : r[0], lz = (c & 2) ? r[3] : r[2];
            int32_t qx = (int32_t)(((int64_t)m[0] * lx + (int64_t)m[1] * yb + (int64_t)m[2] * lz) >> 12) + tx;
            int32_t qy = (int32_t)(((int64_t)m[3] * lx + (int64_t)m[4] * yb + (int64_t)m[5] * lz) >> 12) + ty;
            int32_t qz = (int32_t)(((int64_t)m[6] * lx + (int64_t)m[7] * yb + (int64_t)m[8] * lz) >> 12) + tz;
            int32_t g;
            if (!chi_c204_d2_height(qx, qy + 400, qz, &g)) continue;
            int32_t pen = g - qy;
            ns++;
            if (pen > 30) n30++;
            if (pen > 60) n60++;
            if (pen > 120) n120++;
            if (pen > mx) mx = pen;
            if (pen > 60 && nlines < 40u && fc > 60u) {
                nlines++;
                fprintf(stdout, "driver.chicago: C638P f%u car %u corner %d pen %d at %d %d %d (car %d %d %d, m11 %d)\n", (unsigned)fc,
                        (unsigned)ci, c, (int)pen, (int)qx, (int)qy, (int)qz, (int)tx, (int)ty, (int)tz, (int)m[4]);
            }
        }
    }
    if (nfr % 300u == 0u)
        fprintf(stdout, "driver.chicago: C638P summary f%u frames %u corners %u pen>30 %u pen>60 %u pen>120 %u max %d tipped %u tip-events %u (C638 %s)\n",
                (unsigned)fc, (unsigned)nfr, (unsigned)ns, (unsigned)n30, (unsigned)n60, (unsigned)n120, (int)mx, (unsigned)ntip, (unsigned)ntipev, c638_on() ? "on" : "off");
}

/* C666 (Infrastructure #224, 25.11., user probe-60 feedback: 'buses / trucks clip into the ground when shaken (rammed) and on downhill
 * slopes; their wall + ground collision must match Driver 2, buses and trucks only'). Included by driver_chicago.c after
 * chicago/c638/c638_body.c (uses c638_rect / c638_on).
 * Test aid CHI_C666_PEN=1 (never for probes): once per game frame, the long car (bus / truck: c638_rect) nearest to the player within
 * 9000: its 4 bottom corners AT ITS OWN BUMPERS (Driver 2's cPoints 0..3 rect at the cPoints' height, the frame Driver 2's
 * StepOneCar / SetShadowPoints use) against Driver 2's ground (chi_c204_d2_height) -> 'C666P f<frame> car <i> pen <deepest corner>
 * pitch <deg> roll <deg> at x z'. pen > 0 = a bumper corner inside the road. The runner's c666 frame series reads these lines for
 * the frames it shoots. Driver 2 maps only (the ground function is Driver 2's). */
static void c666_pen_frame(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C666_PEN"); on = e && *e == '1'; }
    if (!on || !psx_mod_game_started() || !chicago_active()) return;
    static uint32_t lfc = 0xFFFFFFFFu;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == lfc) return;
    lfc = fc;
    int32_t px = fr32(0x8009B0A4u + 0x18u), pz = fr32(0x8009B0A4u + 0x20u);
    int best = -1; int64_t bd = (int64_t)9000 * 9000;
    for (uint32_t ci = 1; ci < 25u; ci++) {
        if (psx_mod_read_byte(0x80098950u + 0x50u * (ci - 1u) + 1u) == 0u && ci != 24u) continue;
        int32_t yb2, yt2;
        if (!c638_rect(ci, &yb2, &yt2)) continue;
        uint32_t car = 0x8009B0A4u + 0x18Cu * ci;
        int64_t dx = fr32(car + 0x18u) - px, dz = fr32(car + 0x20u) - pz, d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = (int)ci; }
    }
    if (best < 0) return;
    uint32_t ci = (uint32_t)best, car = 0x8009B0A4u + 0x18Cu * ci;
    int32_t yb2, yt2;
    const int16_t* r = c638_rect(ci, &yb2, &yt2);
    uint32_t mdl = psx_mod_read_byte(0x80098950u + 0x50u * (ci - 1u) + 0x10u);
    if (!r || r[4] <= 0 || mdl > 5u) return;
    int32_t h1 = -(int32_t)(int16_t)psx_mod_read_half(0x800A0E20u + 100u * mdl + 66u) - 1;
    if (h1 < 40 || h1 > 600) return;
    int32_t yb = r[4] + yb2 - h1, m[9], tx = fr32(car + 0x18u), ty = fr32(car + 0x1Cu), tz = fr32(car + 0x20u);
    for (int k = 0; k < 9; k++) m[k] = (int16_t)psx_mod_read_half(car + 4u + 2u * (uint32_t)k);
    int32_t mx = -100000, mc = -1;
    for (int c = 0; c < 4; c++) {
        int32_t lx = (c & 1) ? r[1] : r[0], lz = (c & 2) ? r[3] : r[2];
        int32_t qx = (int32_t)(((int64_t)m[0] * lx + (int64_t)m[1] * yb + (int64_t)m[2] * lz) >> 12) + tx;
        int32_t qy = (int32_t)(((int64_t)m[3] * lx + (int64_t)m[4] * yb + (int64_t)m[5] * lz) >> 12) + ty;
        int32_t qz = (int32_t)(((int64_t)m[6] * lx + (int64_t)m[7] * yb + (int64_t)m[8] * lz) >> 12) + tz;
        int32_t g;
        if (!chi_c204_d2_height(qx, qy + 400, qz, &g)) continue;
        if (g - qy > mx) { mx = g - qy; mc = c; }
    }
    if (mc < 0) return;
    double pitch = asin(fmax(-1.0, fmin(1.0, m[5] / 4096.0))) * 57.2958, roll = asin(fmax(-1.0, fmin(1.0, m[3] / 4096.0))) * 57.2958;
    fprintf(stdout, "driver.chicago: C666P f%u car %u pen %d corner %d pitch %.1f roll %.1f at %d %d %d dist %d (C638 %s)\n", (unsigned)fc,
            (unsigned)ci, (int)mx, (int)mc, pitch, roll, (int)tx, (int)ty, (int)tz, (int)sqrt((double)bd), c638_on() ? "on" : "off");
}

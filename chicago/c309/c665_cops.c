/* C665 COPS (#226 round 2, Strategy 25.11.: "402 the police chase, 403 riding a cop car / cop present"; CHI_C665_COPS=1 with
 * CHI_C665, default OFF; #included by c665_demo.c). Driver 2's 402 / 403 hold a cop_ai.c pursuit of the player: the C309 track's
 * control type 3 car (402 slot 3 from f598, 403 slot 1 from f767; both present from the start; the camera records watch / ride
 * them: car 3 / car 1). The recording is valid against our path while REDRIVER2's player = ours (402 to f631 = that cop's own
 * ram, REDRIVER2's first contact; 403 to f870):
 *  - from its first track frame the cop is the recorded Driver 2 car (C309's puppet pose; model 1 = the D2 city's police car,
 *    the model c261_make_cop / free roam use; a Driver 1 far ping-out is undone as for cutscene cars, u2kp_keep);
 *  - at the pursuit start Driver 2's chase music starts (cop_ai.c CopControl1 -> FunkUpDaBGMTunez(1) = C319's u2_music_chase);
 *  - from the recorded cop's closest approach on our path (402 f629, 403 f771) it CHASES: it drives the demo car's own path
 *    (the trajectory cache) 1500+ behind it (>= 12 frames back), catching up at up to 2 path frames per frame after a stop,
 *    blended from its recorded pose over 30 frames; lights + siren on (record state 9 = Driver 1's lit cop, +0x12E siren = the
 *    city's Driver 2 police audio as in free roam). Round 1 used Driver 1's pursuit AI (FUN_80063B74 slot + state 4): it fell
 *    back 9000 -> 41000 and was freed (402 f1606), and its work state is never reset by a level start (402 play 1 after the
 *    boot vs plays 2 / 3 split at f660 even with the work area 0x800C039C.. and the cop words cleared) = not deterministic
 *    across the idle pool's history. Driver 2's own cop_ai.c is not ported; the tail chase is beyond Driver 2 (flagged).
 * The demo car is posed every frame (infinite mass) and the tail stays 1500 behind: the cop never touches or moves the route.
 * The 2nd recorded pursuers (402 slot 8 at f1011, 403 slot 2 at f1399) start 20 000 away on REDRIVER2's wrong path: not made.
 * Deterministic by construction (recording + trajectory cache). Host-only (M8: the same writes in the guest demo step). */
static int c665_cops_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C665_COPS"); v = e && *e == '1'; } return v; }
static struct { int g, blend; int32_t hx, hy, hz; } s_c665t;  /* the tail: path index, blend frames, the hand-over pose (D1) */
static void c665_cops_find(void) {
    s_c665c.slot = -1; s_c665c.k = 0; s_c665c.live = 0; s_c665c.leashes = 0; s_c665c.music = 0;
    memset(&s_c665t, 0, sizeof s_c665t);
    if (!c665_cops_on() || c837_live()) return;              /* (C837: the recorded cop_ai.c pursuers are puppets) */
    const C309Trk* t = &s_c309_trk[s_c309_run];
    for (int i = 1; i <= t->nframes && i < 1000 && s_c665c.slot < 0; i++) {
        const uint8_t* f = c309_frame_ptr(t, i);
        for (int c = 0; c < f[26]; c++) { const uint8_t* q = f + C309_FRM_B + C309_CAR_B * c; if (q[1] == 3 && q[0] < 24) { s_c665c.slot = q[0]; s_c665c.fp = i; break; } }
    }
    if (s_c665c.slot < 0) return;
    s_c665c.fa = s_c665c.fp;
    for (int i = 1; i <= s_c665c.fp; i++) {
        const uint8_t* f = c309_frame_ptr(t, i); int got = 0;
        for (int c = 0; c < f[26]; c++) if (f[C309_FRM_B + C309_CAR_B * c] == (uint8_t)s_c665c.slot) got = 1;
        if (got) { s_c665c.fa = i; break; }
    }
    int64_t best = INT64_MAX; s_c665c.fh = s_c665c.fp;
    for (int i = s_c665c.fp; i <= t->nframes && i <= s_c665c.fp + 300 && i <= s_c665.len; i++) {
        const uint8_t* f = c309_frame_ptr(t, i); const uint8_t *pl = NULL, *cq = NULL;
        for (int c = 0; c < f[26]; c++) { const uint8_t* q = f + C309_FRM_B + C309_CAR_B * c; if (q[1] == 1) pl = q; if (q[0] == (uint8_t)s_c665c.slot) cq = q; }
        if (!pl || !cq) break;
        const int32_t* o = s_c665.tr + C665_W * i;
        if (abs(c309_i32(pl + 4) - o[0]) > 2 || abs(c309_i32(pl + 12) - o[2]) > 2) break;   /* REDRIVER2 left our path */
        int64_t dx = c309_i32(cq + 4) - o[0], dz = c309_i32(cq + 12) - o[2];
        if (dx * dx + dz * dz < best) { best = dx * dx + dz * dz; s_c665c.fh = i; }
    }
    fprintf(stdout, "driver.chicago: C665 COPS demo %d: Driver 2's pursuit cop = track slot %d, present from f%d, pursuit from f%d, chase from f%d (its closest approach %d)\n",
            t->demo, s_c665c.slot, s_c665c.fa, s_c665c.fp, s_c665c.fh, best == INT64_MAX ? -1 : (int)kp_isqrt(best));
    fflush(stdout);
}
static const uint8_t* c665_cop_rec(int i) {                   /* the cop's track record at frame i, NULL = not in that frame */
    const uint8_t* f = c309_frame_ptr(&s_c309_trk[s_c309_run], i);
    for (int c = 0; c < f[26]; c++) { const uint8_t* q = f + C309_FRM_B + C309_CAR_B * c; if (q[0] == (uint8_t)s_c665c.slot) return q; }
    return NULL;
}
/* the tail's path index for demo frame i: >= 12 frames and >= 1500 (D2) behind the demo car, never backwards, <= +2 per frame */
static void c665_tail_step(int i) {
    int f = i < s_c665.len ? i : s_c665.len, tgt = -1;
    const int32_t* o = s_c665.tr + C665_W * f;
    for (int h = f - 12; h >= 0 && h >= f - 400; h--) {
        const int32_t* p = s_c665.tr + C665_W * h;
        int64_t ex = p[0] - o[0], ez = p[2] - o[2];
        if (ex * ex + ez * ez >= 1500LL * 1500LL) { tgt = h; break; }
    }
    if (tgt > s_c665t.g) s_c665t.g = tgt < s_c665t.g + 2 ? tgt : s_c665t.g + 2;
}
static void c665_tail_pose(void) {
    const int32_t* p = s_c665.tr + C665_W * s_c665t.g;
    uint32_t cc = U2_CAR((uint32_t)s_c665c.k);
    int64_t fs = (int64_t)s_d2sf_scale;
    int32_t x1 = u2_to_d1(p[0], 0), z1 = u2_to_d1(p[2], 1), y1 = (int32_t)((p[1] * fs) >> 16) + s_c665.k;
    if (s_c665t.blend < 30) {                                 /* from the recorded hand-over pose onto the path */
        int32_t b = s_c665t.blend;
        x1 = s_c665t.hx + (int32_t)((int64_t)(x1 - s_c665t.hx) * b / 30);
        y1 = s_c665t.hy + (int32_t)((int64_t)(y1 - s_c665t.hy) * b / 30);
        z1 = s_c665t.hz + (int32_t)((int64_t)(z1 - s_c665t.hz) * b / 30);
    }
    psx_mod_write_word(cc + 0x18u, (uint32_t)x1); psx_mod_write_word(cc + 0x1Cu, (uint32_t)y1); psx_mod_write_word(cc + 0x20u, (uint32_t)z1);
    psx_mod_write_word(cc + 0x24u, (uint32_t)(x1 << 4)); psx_mod_write_word(cc + 0x28u, (uint32_t)(y1 << 4)); psx_mod_write_word(cc + 0x2Cu, (uint32_t)(z1 << 4));
    psx_mod_write_word(cc + 0xC8u, (uint32_t)x1); psx_mod_write_word(cc + 0xD0u, (uint32_t)z1);
    for (uint32_t j = 0; j < 4u; j++) psx_mod_write_word(cc + 0x30u + 4u * j, (uint32_t)p[9 + j]);
    for (uint32_t j = 0; j < 9u; j++) psx_mod_write_half(cc + 4u + 2u * j, (uint16_t)(int16_t)p[13 + j]);
    psx_mod_write_word(cc + 0x40u, (uint32_t)(int32_t)(p[4] * fs / 65536)); psx_mod_write_word(cc + 0x44u, (uint32_t)(int32_t)(p[22] * fs / 65536));
    psx_mod_write_word(cc + 0x48u, (uint32_t)(int32_t)(p[5] * fs / 65536));
    psx_mod_write_word(cc + 0x4Cu, 0u); psx_mod_write_word(cc + 0x50u, 0u); psx_mod_write_word(cc + 0x54u, 0u);
    psx_mod_write_word(cc + 0xF4u, (uint32_t)p[25]);
    psx_mod_write_word(cc + 0xF8u, (uint32_t)(p[3] & 4095));
    psx_mod_write_word(cc + 0x104u, (uint32_t)(int32_t)(p[23] * fs / 65536));
    psx_mod_write_word(cc + 0x108u, (uint32_t)(int32_t)(p[26] * fs / 65536));
    for (uint32_t j = 0x114u; j < 0x12Cu; j += 4u) psx_mod_write_word(cc + j, 0);
    psx_mod_write_half(cc + 0x17Cu, 0);
}
static void c665_cops_frame(int i, int post) {
    if (s_c665c.slot < 0) return;
    if (post && i == s_c665c.fp && !s_c665c.music) {         /* cop_ai.c CopControl1: FunkUpDaBGMTunez(1) */
        s_c665c.music = 1;
        if (u2_music_on() && s_have_music) u2_music_chase(1, "C665 demo pursuit");
    }
    if (s_c665c.k > 0) {
        u2kp_keep(s_c665c.k);                                 /* a Driver 1 far ping-out is undone (cutscene rule; 403 r1 lost it at f361) */
        uint32_t rec = U2_REC((uint32_t)s_c665c.k - 1u);
        if (!psx_mod_read_byte(rec + 1u) || psx_mod_read_byte(rec) + 1 != s_c665c.k) {
            fprintf(stdout, "driver.chicago: C665 COPS f%d: the cop car %d was taken by Driver 1\n", i, s_c665c.k); fflush(stdout);
            s_c665c.k = 0; s_c665c.slot = -1; s_c665c.live = 0; return;
        }
    }
    if (s_c665c.live) {                                       /* the chase: the tail on the demo car's path, lit, siren */
        uint32_t rec = U2_REC((uint32_t)s_c665c.k - 1u), car = U2_CAR((uint32_t)s_c665c.k);
        if (post) { c665_tail_step(i); if (s_c665t.blend < 30) s_c665t.blend++; }
        c665_tail_pose();
        psx_mod_write_byte(rec + 1u, 9u); psx_mod_write_byte(car + 0x12Eu, 1u);
        s_c3_mode[s_c665c.k - 1] = 3;
        if (c665_log() && post && (i % 150) == 1) {
            int64_t dx = (int32_t)psx_mod_read_word(car + 0x18u) - (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), dz = (int32_t)psx_mod_read_word(car + 0x20u) - (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
            fprintf(stdout, "driver.chicago: C665 COPS f%d: cop %d on the path at f%d (%d frames behind), %d from the demo car\n", i, s_c665c.k, s_c665t.g, i - s_c665t.g,
                    (int)kp_isqrt(dx * dx + dz * dz));
            fflush(stdout);
        }
        return;
    }
    if (i < s_c665c.fa) return;
    const uint8_t* q = c665_cop_rec(i);
    if (!q) return;
    if (s_c665c.k <= 0) {
        s_c665c.k = c309_make(1, 0);                          /* the police car (model 1, c261_make_cop's / free roam's) */
        if (s_c665c.k <= 0) { s_c665c.slot = -1; return; }
        s_c309_yoff = s_c665.k; s_c309_yset = 1;
        fprintf(stdout, "driver.chicago: C665 COPS f%d: cop car %d (model %d) from Driver 2's recording\n", i, s_c665c.k, (int)psx_mod_read_byte(U2_CAR((uint32_t)s_c665c.k) + 2u));
        fflush(stdout);
    }
    uint32_t rec = U2_REC((uint32_t)s_c665c.k - 1u), car = U2_CAR((uint32_t)s_c665c.k);
    s_c3_mode[s_c665c.k - 1] = 3;                             /* an obstacle for C129, never adopted */
    c309_pose((uint32_t)s_c665c.k, q);
    int pursuit = i >= s_c665c.fp;                            /* Driver 2's pursuit: lights + siren from its start */
    psx_mod_write_byte(rec + 1u, pursuit ? 9u : 1u); psx_mod_write_byte(car + 0x12Eu, pursuit ? 1u : 0u);
    if (post && i >= s_c665c.fh) {                            /* the chase from here: the tail starts at the path point nearest to it */
        int f = i < s_c665.len ? i : s_c665.len, g = f - 12; int64_t bd = INT64_MAX;
        for (int h = f - 12; h >= 0 && h >= f - 200; h--) {
            const int32_t* p = s_c665.tr + C665_W * h;
            int64_t ex = p[0] - c309_i32(q + 4), ez = p[2] - c309_i32(q + 12);
            if (ex * ex + ez * ez < bd) { bd = ex * ex + ez * ez; g = h; }
        }
        s_c665t.g = g < 0 ? 0 : g; s_c665t.blend = 0;
        s_c665t.hx = (int32_t)psx_mod_read_word(car + 0x18u); s_c665t.hy = (int32_t)psx_mod_read_word(car + 0x1Cu); s_c665t.hz = (int32_t)psx_mod_read_word(car + 0x20u);
        s_c665c.live = 1;
        fprintf(stdout, "driver.chicago: C665 COPS f%d: car %d chases the demo car on its path (from f%d, %d off it), lights + siren\n", i, s_c665c.k, s_c665t.g,
                bd == INT64_MAX ? -1 : (int)kp_isqrt(bd));
        fflush(stdout);
    }
}

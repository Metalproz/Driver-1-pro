/* U2-B (C268 functional finish round, 10.11.): runner test aids for the D2 missions, #included by u2_plugin.c.
 * Everything here runs only with CHI_U2_TEST=1 (runner; never in a probe / build-dev). They move the PLAYER only (the
 * brief's allowed aids: posing the player's car / Tanner, following a chase car by re-posing behind it); no mission
 * state, target, timer or car of the mission is written.
 *
 * 1. Chase follow (all cities): CHI_U2_TEST_FOLLOW=<D2 distance> (or r<distance> = ram mode) arms it from core frame 1;
 *    status +0xA4 = 0xA5 << 24 | mode << 16 | distance changes it at run time (the plugin acknowledges by clearing the
 *    0xA5 byte; mode 0 off, 1 follow, 2 ram). While the chase stream car runs (cs_state 1) and the player is in a car:
 *    - follow: every frame the player's car is set on the stream car's own TRAIL (its positions of the past frames, so
 *      on its road / round its corners) <distance> of path behind it, heading along the trail, with the stream car's
 *      velocity (Driver 1's physics then runs the frame normally);
 *    - ram: every 36 frames the car is set <distance> of path behind with the stream car's velocity + a closing speed
 *      that covers the gap in ~20 frames; in between Driver 1's physics drives it (contacts are real car-car contacts:
 *      mission.c RegisterChaseHit counts them, U2-D's port).
 *    Frame-exact (the runner reads too late: a standing player loses a chase at core frame ~115, D2's TAIL_TOOFAR).
 * 2. Player pose with heading: status +0xB8 = 2 -> the player's car at D1 (+0xB0, +0xB4) heading +0xBC, at rest, its
 *    height moved with the ground (u2_place_player_car's rule); on foot: Tanner stands there looking along the heading.
 *    (+0xB8 = 1 = #87's hop: position only.)
 * 3. Ram any car: +0xA4 mode 3, distance field = Driver 1 slot | (gap D1 / 16) << 8 (lead AI cars, M14).
 * Host-only test code (M8: none of it ships). */
static int u2b_follow_env(int* dist) {
    static int v = -2, d = 0;
    if (v == -2) {
        const char* e = getenv("CHI_U2_TEST_FOLLOW");
        v = 0;
        if (e && *e) { v = (*e == 'r' || *e == 'R') ? 2 : 1; d = atoi(e + (v == 2)); if (d <= 0) d = v == 2 ? 1500 : 6000; }
    }
    *dist = d;
    return v;
}
#define U2B_TRAIL 2048
static int32_t s_u2b_tr[U2B_TRAIL][3];                        /* the stream car's D2 x / z / direction, one per frame */
static int s_u2b_trn, s_u2b_trh, s_u2b_mode = -1, s_u2b_dist, s_u2b_logged;
static int32_t s_u2b_trf = -1, s_u2b_rf, s_u2b_mission = -1, s_u2b_sub = -1;

/* the trail point `dist` of path behind the newest one: D2 x / z / direction; 0 = the trail is not that long yet */
static int u2b_trail_back(int32_t dist, int32_t* x, int32_t* z, int32_t* dir) {
    if (s_u2b_trn < 2) return 0;
    int i = (s_u2b_trh + U2B_TRAIL - 1) % U2B_TRAIL;
    double need = dist, cx = s_u2b_tr[i][0], cz = s_u2b_tr[i][1];
    for (int n = 1; n < s_u2b_trn; n++) {
        int j = (i + U2B_TRAIL - n) % U2B_TRAIL;
        double tx = s_u2b_tr[j][0], tz = s_u2b_tr[j][1], d = sqrt((tx - cx) * (tx - cx) + (tz - cz) * (tz - cz));
        if (d >= need && d > 0) {
            double f = need / d;
            *x = (int32_t)(cx + (tx - cx) * f); *z = (int32_t)(cz + (tz - cz) * f);
            *dir = (int32_t)(atan2(cx - tx, cz - tz) * 2048.0 / 3.14159265358979) & 4095;
            return 1;
        }
        need -= d; cx = tx; cz = tz;
    }
    /* #115: the trail is still shorter than dist (a tail target starts ~10k ahead, M4: the standing player lost it before the
     * trail grew to 9000): the rest straight behind the stream's start, along its start direction */
    int o = (s_u2b_trh + U2B_TRAIL - s_u2b_trn) % U2B_TRAIL;
    double a = s_u2b_tr[o][2] * 3.14159265358979 / 2048.0;
    *x = (int32_t)(cx - sin(a) * need); *z = (int32_t)(cz - cos(a) * need); *dir = s_u2b_tr[o][2] & 4095;
    return 1;
}
/* the player's car set at D1 (x, z) heading dir, at rest; height moved with the ground (u2_place_player_car's rule) */
static void u2b_place_d1(int32_t x, int32_t z, int32_t dir) {
    const uint32_t B = U2_CAR0;
    int32_t y = (int32_t)psx_mod_read_word(B + 0x1Cu), my = (int32_t)psx_mod_read_word(B + 0xCCu), g0, gt;
    if (chi_c204_d2_height((int32_t)psx_mod_read_word(B + 0x18u), y, (int32_t)psx_mod_read_word(B + 0x20u), &g0)
        && chi_c204_d2_height(x, y, z, &gt)) { y += gt - g0; my += gt - g0; }
    u2_place(0, x, y, z, my, dir);
}
static void u2b_frame(const U2Player* p) {
    if (!u2_test() || !s_u2_guest) return;
    /* 2. the pose with heading */
    if (psx_mod_read_word(s_u2_guest + 0xB8u) == 2u) {
        int32_t x = (int32_t)psx_mod_read_word(s_u2_guest + 0xB0u), z = (int32_t)psx_mod_read_word(s_u2_guest + 0xB4u);
        int32_t h = (int32_t)(psx_mod_read_word(s_u2_guest + 0xBCu) & 4095u);
        int ok = 1;
        if (chi_c204_u2_foot()) ok = chi_c204_test_tanner_at(x, z, h);
        else u2b_place_d1(x, z, h);
        psx_mod_write_word(s_u2_guest + 0xB8u, 0);
        fprintf(stdout, "driver.chicago: U2 test: player %s posed at %d %d heading %d (%d)\n", chi_c204_u2_foot() ? "Tanner" : "car",
                (int)x, (int)z, (int)h, ok);
    }
    /* 1. the chase follow */
    int dist0, env = u2b_follow_env(&dist0);
    if (s_u2b_mission != s_u2.mission || (int32_t)s_u2.frame < s_u2b_trf) {   /* a new mission / restart / rewind */
        s_u2b_mission = s_u2.mission; s_u2b_mode = env; s_u2b_dist = dist0; s_u2b_trn = s_u2b_trh = 0; s_u2b_sub = -1;
        s_u2b_logged = 0;
    }
    uint32_t w = psx_mod_read_word(s_u2_guest + 0xA4u);
    if ((w >> 24) == 0xA5u) {
        int nm = (int)((w >> 16) & 0xFFu);
        if ((s_u2b_mode == 2 || s_u2b_mode == 3) && nm == 0 && p->type == 1)   /* ram off: take back the speed the aid gave */
            for (uint32_t o = 0x40u; o < 0x58u; o += 4u) psx_mod_write_word(U2_CAR0 + o, 0);
        s_u2b_mode = nm; s_u2b_dist = (int)(w & 0xFFFFu); s_u2b_rf = 0;
        psx_mod_write_word(s_u2_guest + 0xA4u, w & 0x00FFFFFFu);
        fprintf(stdout, "driver.chicago: U2 test: follow mode %d distance %d\n", s_u2b_mode, s_u2b_dist);
    }
    s_u2b_trf = (int32_t)s_u2.frame;
    /* 3. ram any Driver 1 car (mode 3; distance field = slot | gap / 16 << 8): lead AI cars (M14). Every 36 frames the player's
     *    car is set on that car's trail gap D1 behind it with its velocity + a closing speed (the gap in ~20 frames) */
    if (s_u2b_mode == 3) {
        int k3 = s_u2b_dist & 0xFF, gap = ((s_u2b_dist >> 8) & 0xFF) * 16;
        if (gap <= 0) gap = 1200;
        static int32_t tr3[256][2]; static int n3, h3, k3_last = -1;
        if (k3 != k3_last) { n3 = h3 = 0; k3_last = k3; s_u2b_rf = 0; }
        if (k3 < 1 || k3 > U2_NTRAFFIC || !u2_rec_live(k3) || p->type != 1 || s_u2.over) return;
        if (k3 == s_u2.ld_slot && s_u2.ld_on == 2) {          /* the lead is wrecked (confused): stop at once - rams on the
                                                                * stopped car rolled it onto its roof (no way in) */
            for (uint32_t o = 0x40u; o < 0x58u; o += 4u) psx_mod_write_word(U2_CAR0 + o, 0);
            s_u2b_mode = 0;
            fprintf(stdout, "driver.chicago: U2 f%d test ram car %d: lead wrecked, aid off\n", (int)s_u2.frame, k3);
            return;
        }
        uint32_t c = U2_CAR(k3), B = U2_CAR0;
        int32_t cx = (int32_t)psx_mod_read_word(c + 0x18u), cz = (int32_t)psx_mod_read_word(c + 0x20u);
        tr3[h3][0] = cx; tr3[h3][1] = cz; h3 = (h3 + 1) & 255; if (n3 < 256) n3++;
        if ((s_u2b_rf++ % 36) != 0) return;
        int32_t px = cx, pz = cz; int found = 0;
        for (int n = 1; n < n3; n++) {                        /* the newest trail point at least gap back (straight line) */
            int j = (h3 - 1 - n + 512) & 255;
            double dx = tr3[j][0] - cx, dz = tr3[j][1] - cz;
            if (dx * dx + dz * dz >= (double)gap * gap) { px = tr3[j][0]; pz = tr3[j][1]; found = 1; break; }
        }
        if (!found) {
            int32_t h = (int32_t)(psx_mod_read_word(c + 0xF8u) & 4095u);
            px = cx - (int32_t)(((int64_t)s_d2sf_sin[h] * gap) >> 12); pz = cz - (int32_t)(((int64_t)s_d2sf_cos[h] * gap) >> 12);
        }
        double dx = cx - px, dz = cz - pz, d = sqrt(dx * dx + dz * dz);
        int32_t dir = (int32_t)(atan2(dx, dz) * 2048.0 / 3.14159265358979) & 4095;
        u2b_place_d1(px, pz, dir);
        int32_t vx = (int32_t)psx_mod_read_word(c + 0x40u), vz = (int32_t)psx_mod_read_word(c + 0x48u);
        if (d > 1) { const char* e = getenv("CHI_U2_TEST_RAMF"); int rf = e && atoi(e) > 0 ? atoi(e) : 20;   /* closing frames */
            double cl = d / (double)rf * 4096.0; vx += (int32_t)(dx / d * cl); vz += (int32_t)(dz / d * cl); }
        psx_mod_write_word(B + 0x40u, (uint32_t)vx); psx_mod_write_word(B + 0x48u, (uint32_t)vz);
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d test ram car %d: player set %d behind (%d %d)\n", (int)s_u2.frame, k3, (int)d, (int)px, (int)pz);
        return;
    }
    if (s_u2.cs_state != 1) {
        s_u2b_trn = s_u2b_trh = 0;
        if (u2_log() && s_u2.cs_state >= 2 && (s_u2.frame % 10) == 0 && s_u2.cs_slot >= 1 && u2_rec_live(s_u2.cs_slot)) {
            uint32_t c = U2_CAR(s_u2.cs_slot);       /* (diagnostic: the released chase car's Driver 1 damage / height / m11) */
            fprintf(stdout, "driver.chicago: U2 f%d test: released car %d damage %u y %d m11 %d state %d\n", (int)s_u2.frame, s_u2.cs_slot,
                    (unsigned)psx_mod_read_half(c + 0x17Cu), (int)psx_mod_read_word(c + 0x1Cu), (int)(int16_t)psx_mod_read_half(c + 0xCu),
                    (int)s_u2.cs_state);
        }
        if (s_u2b_mode == 2 && s_u2.cs_state >= 2 && p->type == 1) {   /* the rammed car was released: take back the closing speed the
                                                                        * aid gave the player's car (it hit the stopped car again) */
            for (uint32_t o = 0x40u; o < 0x58u; o += 4u) psx_mod_write_word(U2_CAR0 + o, 0);
            s_u2b_mode = 0;
            fprintf(stdout, "driver.chicago: U2 f%d test ram: chase released, player car stopped, aid off\n", (int)s_u2.frame);
        }
        return;
    }
    if (s_u2b_sub != s_u2.cs_sub) { s_u2b_sub = s_u2.cs_sub; s_u2b_trn = s_u2b_trh = 0; }
    s_u2b_tr[s_u2b_trh][0] = s_u2.cs_car.where.t[0]; s_u2b_tr[s_u2b_trh][1] = s_u2.cs_car.where.t[2];
    s_u2b_tr[s_u2b_trh][2] = s_u2.cs_car.direction & 4095;
    if (c386_active()) {                                      /* #125 C386: the trail of the REAL chase car */
        uint32_t rc = U2_CAR(s_u2.cs_slot);
        s_u2b_tr[s_u2b_trh][0] = u2_to_d2((int32_t)psx_mod_read_word(rc + 0x18u), 0); s_u2b_tr[s_u2b_trh][1] = u2_to_d2((int32_t)psx_mod_read_word(rc + 0x20u), 1);
        s_u2b_tr[s_u2b_trh][2] = (int32_t)(psx_mod_read_word(rc + 0xF8u) & 4095u);
    }
    s_u2b_trh = (s_u2b_trh + 1) % U2B_TRAIL; if (s_u2b_trn < U2B_TRAIL) s_u2b_trn++;
    if (s_u2b_mode <= 0 || p->type != 1 || s_u2.over) return;
    int k = s_u2.cs_slot;
    if (k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k)) return;
    int32_t x2, z2, dir;
    int ram = s_u2b_mode == 2;
    if (ram && (s_u2b_rf++ % 36) != 0) return;               /* ram: Driver 1's physics drives between the sets */
    if (!u2b_trail_back(s_u2b_dist, &x2, &z2, &dir)) { if (ram) s_u2b_rf = 0; return; }   /* trail still short: the player stays */
    int32_t x1 = u2_to_d1(x2, 0), z1 = u2_to_d1(z2, 1);
    u2b_place_d1(x1, z1, dir);
    uint32_t c = U2_CAR(k), B = U2_CAR0;
    int32_t vx = (int32_t)psx_mod_read_word(c + 0x40u), vz = (int32_t)psx_mod_read_word(c + 0x48u);   /* (chase_write's, x 4096 / frame) */
    if (ram) {                                                /* + a closing speed: the gap in ~20 frames, toward the car */
        int32_t tx = (int32_t)psx_mod_read_word(c + 0x18u), tz = (int32_t)psx_mod_read_word(c + 0x20u);
        double dx = tx - x1, dz = tz - z1, d = sqrt(dx * dx + dz * dz);
        if (d > 1) { static int rf = 0; if (!rf) { const char* e = getenv("CHI_U2_TEST_RAMF"); rf = e && atoi(e) > 0 ? atoi(e) : 20; }   /* closing frames */
            double cl = d / (double)rf * 4096.0; vx += (int32_t)(dx / d * cl); vz += (int32_t)(dz / d * cl); }
    }
    psx_mod_write_word(B + 0x40u, (uint32_t)vx); psx_mod_write_word(B + 0x48u, (uint32_t)vz);
    if (u2_log() && (s_u2b_logged++ % 60) == 0)
        fprintf(stdout, "driver.chicago: U2 f%d test %s: player at D2 %d %d dir %d (trail %d, %d behind car %d at %d %d)\n", (int)s_u2.frame,
                ram ? "ram" : "follow", (int)x2, (int)z2, (int)dir, s_u2b_trn, s_u2b_dist, k, (int)s_u2.cs_car.where.t[0], (int)s_u2.cs_car.where.t[2]);
}

/* C919 (Infrastructure #426 23.12.2026, user probe 84, Havana's bunker: 'hitting walls suddenly stops the car, instead of just
 * letting it glide alongside it').
 * Cause: C421's player push (c421_wall_point / c421_push, CHI_C421, beyond Driver 2). A body corner (+-185 x +-520) that pokes over a
 * wall's step in the ground (the bunker's roof or a street 528+ D1 above the car's own floor) asks for a push, and the push took the
 * line CORNER -> CAR CENTRE as the wall's normal. For a front corner that line points 70 deg back along the car, so c421_move removed
 * most of the speed ALONG the wall: 5 deg into the wall at 230 a frame -> 16 % left in one frame, 10 deg 20 %, 20 deg 32 %.
 * Driver 2 (REDRIVER2 bcollide.c CarBuildingCollision: reaction = denom x surfNormal) and Driver 1 (FUN_8003FF0C) only change the
 * speed along the wall's own normal.
 * CHI_C919=1 (runtime, default OFF): the normal of the step line itself: the shortest way from the corner to ground at the car's
 * height (32 directions, 16 D2 steps), made exact with two more points of that line 34 deg either side (not at a corner of the
 * wall, where they do not lie on one line). When C421 pushes, how far at most (160 D1 a frame) and what counts as a wall stay C421's.
 * Only the player's car, only while C421 pushes: every other frame is bit-identical; Driver 1 cities never get here. Reads only the
 * ground table, keeps no state (replay / rewind). Host-only like C421's push itself (M8: goes with it into the guest's StepOneCar). */
static int c919_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C919"); v = e && *e == '1'; } return v; }
/* CHI_C919_FLOOR=1 (runtime, default OFF): C421's step rule (a wall 400+ D2 above the car's own floor never lifts it) skips floors with a
 * surface number 16..31, Chicago's bridge leaves (C253: that city only). Havana's bunker floor is surface 31, so there only Driver 2's
 * 800 deep window held and a car leaning on a wall with a corner raised 250+ was put on the roof (+1000 in one frame). */
static int c919_floor31(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C919_FLOOR"); v = e && *e == '1'; }
    return v && s_assets_city != 0;
}
static int c919_floor(double x, double z, int32_t vy2, int32_t lim) {      /* C421's test: ground at the car's height */
    int32_t sx = (int32_t)lround(x), sz = (int32_t)lround(z);
    const uint8_t* q = d2sf_cell(sx, sz, vy2);
    if (!q || le16(q) == 9 || le16(q) == 6) return 0;
    int32_t h = d2sf_height(q, sx, sz);
    return h - vy2 < lim && h - vy2 > -1000;
}
/* the way from (x, z) along (ux, uz) to the first such ground, at most mx; < 0 = none */
static double c919_way(double x, double z, double ux, double uz, double mx, int32_t vy2, int32_t lim) {
    for (double t = 16.0; t <= mx; t += 16.0)
        if (c919_floor(x + ux * t, z + uz * t, vy2, lim)) {
            double a = t - 16.0, b = t;
            for (int i = 0; i < 5; i++) { double m = 0.5 * (a + b); if (c919_floor(x + ux * m, z + uz * m, vy2, lim)) b = m; else a = m; }
            return b;
        }
    return -1.0;
}
/* the shortest way out of 32 directions; its angle in *an */
static double c919_near(double x, double z, double mx, int32_t vy2, int32_t lim, double* an) {
    double best = -1.0;
    for (int k = 0; k < 32; k++) {
        double a = k * 3.14159265358979 / 16.0, t = c919_way(x, z, cos(a), sin(a), best < 0.0 ? mx : best + 15.0, vy2, lim);
        if (t > 0.0 && (best < 0.0 || t < best)) { best = t; *an = a; }
    }
    return best;
}
/* the wall's normal (ux, uz) and the depth behind it (D2); 0 = no ground within 400 */
static int c919_normal(int32_t x2, int32_t z2, int32_t vy2, int32_t lim, double* ux, double* uz, double* pen) {
    double ba = 0.0, x = x2, z = z2, best;
    if (c919_floor(x, z, vy2, lim) || (best = c919_near(x, z, 400.0, vy2, lim, &ba)) <= 0.0) return 0;
    /* a corner only a few units deep: the table is whole D2 units, so the line is read from a place further behind it */
    for (double b = 80.0; b >= 40.0 && best < 60.0; b -= 40.0) {
        double sx = x2 - cos(ba) * b, sz = z2 - sin(ba) * b, a2 = 0.0, t;
        int k = 1;
        for (double q = 16.0; q <= b && k; q += 8.0) k = !c919_floor(x2 - cos(ba) * q, z2 - sin(ba) * q, vy2, lim);   /* a thin wall */
        if (k && (t = c919_near(sx, sz, b + best + 40.0, vy2, lim, &a2)) > 0.0) { x = sx; z = sz; best = t; ba = a2; break; }
    }
    double nx = cos(ba), nz = sin(ba), a0 = ba - 0.6, a1 = ba + 0.6;
    double t0 = c919_way(x, z, cos(a0), sin(a0), best * 1.6 + 32.0, vy2, lim), t1 = c919_way(x, z, cos(a1), sin(a1), best * 1.6 + 32.0, vy2, lim);
    if (t0 > 0.0 && t1 > 0.0) {
        double ex = cos(a1) * t1 - cos(a0) * t0, ez = sin(a1) * t1 - sin(a0) * t0, L = sqrt(ex * ex + ez * ez);
        if (L > 1.0) {
            double mx = ez / L, mz = -ex / L, c = mx * nx + mz * nz;
            if (c < 0.0) { mx = -mx; mz = -mz; c = -c; }
            double d = mx * cos(a0) * t0 + mz * sin(a0) * t0;
            if (c > 0.96 && fabs(d - best) < 12.0) { nx = mx; nz = mz; best = d; }      /* 16 deg */
        }
    }
    best -= (x2 - x) * nx + (z2 - z) * nz;
    *ux = nx; *uz = nz; *pen = best > 1.0 ? best : 1.0;
    return 1;
}

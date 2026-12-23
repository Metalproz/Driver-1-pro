/* driver_personal C913 (Infrastructure #418, 23.12.; user probe 83 Havana night snapshots 20261223-133812..133821: an oncoming
 * car's light on the road ends in a hard rectangle beside the player's car; 'the lights kind of blurring out the close sides to
 * the camera'). Included by c891_pool.c. CHI_C913=1 (runtime, default OFF) replaces C891 r2's drawing of the head-beam pool:
 *  - Cause 1: C891's near-car box had the wrong height sign (Driver 1 draws a car at y = -(car + 0xCC), DrawCar 0x8003A698; the box
 *    used +) and was far larger than the car (275 x 640 x 400 against about 180 x 440 x 260): the road beside and BELOW the car on
 *    the screen lay inside its outline, was sorted behind the car's far end and so under the nearer road tiles = the rectangle.
 *    Here the outline is the car's own vertices (Driver 1's per-car copy 0x800B09BC + 0x400 x car, the ones DrawCar draws) + its
 *    tyres' ground points, as the 12 support lines round them on the screen (clipping: whole integer steps on the PS1).
 *  - Cause 2: C281 still pushed the whole pool behind a car standing BEYOND the beam car (the player being passed / passing:
 *    camera, beam car, player): the light ahead of a car beside the camera was gone. Here only the part behind each car goes deep.
 *  - Cause 3: C678_FRONT multiplied the brightness bytes (0 / 1 / 2 per pool half) by its fade: half at once, then nothing.
 *    Skipped for the head pool: it is cut at the camera here, so nothing is left to hide.
 *  - Every part not behind a car keeps the depth of the whole quad (c913_key); C891 used the part's average.
 *  - The two triangles of Driver 1's G4 (shared edge v1 - v3) are cut one by one, and every part gets the corner points of all
 *    other parts of the pool that lie on its edges, so no pixel along a cut is drawn twice or left out (C891: rows of dots).
 *  - Colours: the parts take the colour ramp of the whole triangle on the screen (the PS1 and both renderers shade flat on the
 *    screen, not in depth), so the cuts do not show as facets.
 * Driver 2 (REDRIVER2 debris.c PlacePoolForCar, shadow.c sQuad:792) draws the four quads whole at average z - 200, without any
 * rule for cars in the beam; going beyond it here is the user's wish (never over the player's body). Untouched: pools that
 * neither reach the camera (z < 1001) nor have a car in their beam box, i.e. Driver 1's own G4s; all other lights.
 * Host-only like C891. M8 (PS1 path): the same steps in C891's guest cave; the vertices are already in PS1 RAM. */
static int c913_on(void) { static int v = -1; return c5_sw("CHI_C913", &v); }
static int c365_active(void); static int32_t c365_half_len(uint32_t car);   /* c364_look.c, later in this unit */
#define C913_DIR 12
#define C913_MAXP 256
typedef struct { float A[C913_DIR], B[C913_DIR], C[C913_DIR], zf; } C913W;      /* inside: A x + B y + C z >= 0 for all */
typedef struct { C891V v[20]; int n, deep; float zf, qa, g[3]; } C913P;   /* qa = the whole quad's average z, g = its colour ramp on the screen */
/* cut a convex polygon by A x + B y + C z = 0 -> inside / outside parts */
static void c913_cut(const C891V* in, int n, float A, float B, float C, float D, C891V* pos, int* np, C891V* neg, int* nn) {
    int p = 0, q = 0;
    for (int i = 0; i < n; i++) {
        const C891V* a = &in[i]; const C891V* b = &in[(i + 1) % n];
        float fa = A * a->x + B * a->y + C * a->z + D, fb = A * b->x + B * b->y + C * b->z + D;
        if (fa >= 0.f) { if (p < 20) pos[p++] = *a; }
        if (fa <= 0.f && neg) { if (q < 20) neg[q++] = *a; }
        if ((fa > 0.f && fb < 0.f) || (fa < 0.f && fb > 0.f)) {
            const C891V* u = fa > 0.f ? a : b; const C891V* w = fa > 0.f ? b : a;       /* same order both ways: same point */
            float fu = fa > 0.f ? fa : fb, fw = fa > 0.f ? fb : fa, t = fu / (fu - fw);
            C891V r = { u->x + t * (w->x - u->x), u->y + t * (w->y - u->y), u->z + t * (w->z - u->z), u->c + t * (w->c - u->c) };
            if (p < 20) pos[p++] = r;
            if (neg && q < 20) neg[q++] = r;
        }
    }
    *np = p; if (nn) *nn = q;
}
static float c913_area(const C891V* v, int n) {          /* screen area (H 256) */
    float s = 0.f;
    for (int i = 0; i < n; i++) { const C891V* a = &v[i]; const C891V* b = &v[(i + 1) % n]; s += a->x / a->z * (b->y / b->z) - b->x / b->z * (a->y / a->z); }
    return fabsf(s) * 32768.f;
}
/* the outlines of the cars near this pool; *inbeam = a car other than the beam car stands in C281's beam box */
static int c913_cars(C913W* w, int max, const int16_t R[9], const int32_t cam[3], const C891V* C, int* inbeam) {
    uint32_t bc = s_beam_car;
    *inbeam = 0;
    if (bc > 24u) return 0;
    uint32_t cb = 0x8009B0A4u + 0x18Cu * bc, mb = 0x800AF6A0u + 32u * bc;
    int32_t px = (int32_t)psx_mod_read_word(cb + 0xC8u), pz = (int32_t)psx_mod_read_word(cb + 0xD0u), m[9];
    for (int k = 0; k < 9; k++) m[k] = (int16_t)psx_mod_read_half(mb + 2u * (uint32_t)k);
    int q = c305_on() ? 16 : 1, n = 0;
    /* the ground as seen from the camera: y = ga x + gb y.. of the pool's points 3 / 6 / 9 is camera space already: use the mean */
    float gy = 0.f; for (int k = 0; k < 12; k++) gy += (float)C[k].c; gy /= 12.f;      /* .c = the points' camera-relative world y here */
    for (uint32_t i = 0; i <= 24u && n < max; i++) {
        uint32_t j = i;
        if (j > 0u && psx_mod_read_byte(0x80098950u + 0x50u * (j - 1u) + 1u) == 0u) continue;       /* free traffic record */
        uint32_t cj = 0x8009B0A4u + 0x18Cu * j, mj = 0x800AF6A0u + 32u * j;
        int32_t wx = (int32_t)psx_mod_read_word(cj + 0xC8u), wy = -(int32_t)psx_mod_read_word(cj + 0xCCu), wz = (int32_t)psx_mod_read_word(cj + 0xD0u);
        int64_t dx = (int64_t)wx - px, dz = (int64_t)wz - pz;
        if (dx > 4000 || dx < -4000 || dz > 4000 || dz < -4000) continue;
        if (j != bc) {
            int64_t lx = ((int64_t)m[0] * dx + (int64_t)m[6] * dz) >> 12, lz = ((int64_t)m[2] * dx + (int64_t)m[8] * dz) >> 12;
            if (lz >= -2600 / q && lz <= -150 / q && lx >= -750 / q && lx <= 750 / q) *inbeam = 1;   /* C281's box */
        }
        int32_t a[9];
        for (int k = 0; k < 9; k++) a[k] = (int16_t)psx_mod_read_half(mj + 2u * (uint32_t)k);
        int32_t hx = 0, hz = 0, hy = 0, dv = c305_on() && j != bc ? 4 : 1;   /* MINIS: the car being drawn has its matrix / 4 already */
        uint32_t vp = 0x800B09BCu + 0x400u * j, nv = 128u, md = psx_mod_read_byte(cj + 2u) & 7u;
        if (j > 0u && md >= 1u && md <= 4u) {            /* the model's own vertex count (a slot can hold an older model's tail) */
            uint32_t mp = psx_mod_read_word(0x800A1AB0u + 4u * md);
            if (mp >= 0x80010000u && mp < 0x80200000u) { uint32_t c = psx_mod_read_half(mp + 0xCu); if (c >= 8u && c <= 128u) nv = c; }
        }
        C913W r; float S[C913_DIR]; static float cs[C913_DIR], sn[C913_DIR]; static int trig;
        if (!trig) { for (int e = 0; e < C913_DIR; e++) { cs[e] = (float)cos(6.283185307 * e / C913_DIR); sn[e] = (float)sin(6.283185307 * e / C913_DIR); } trig = 1; }
        for (int e = 0; e < C913_DIR; e++) S[e] = -1e9f;
        r.zf = -1e9f;
        int front = 0, nf = 0, nb = 0;
        static float PF[132][3], PB[132][3];             /* its points before / behind the camera plane z = 64 */
        for (uint32_t k = 0; k < nv + 4u; k++) {
            int32_t vx, vy, vz; float X, Y, Z;
            if (k < nv) {
                uint32_t w0 = psx_mod_read_word(vp + 8u * k);
                vx = (int16_t)w0; vy = (int16_t)(w0 >> 16); vz = (int16_t)psx_mod_read_half(vp + 8u * k + 4u);
                if (abs(vx) > 500 || abs(vz) > 1400 || abs(vy) > 700) continue;
                if (abs(vx) > hx) hx = abs(vx); if (abs(vz) > hz) hz = abs(vz); if (abs(vy) > hy) hy = abs(vy);
            } else { vx = ((k & 1u) ? hx : -hx) * 15 / 16; vz = ((k & 2u) ? hz : -hz) * 3 / 4; vy = 0; }        /* tyres on the ground */
            int32_t ox = (a[0] * vx + a[1] * vy + a[2] * vz) / 4096 / dv, oy = (a[3] * vx + a[4] * vy + a[5] * vz) / 4096 / dv, oz = (a[6] * vx + a[7] * vy + a[8] * vz) / 4096 / dv;
            int32_t qx = wx + ox - cam[0], qy = k < nv ? wy + oy - cam[1] : (int32_t)gy, qz = wz + oz - cam[2];
            X = c891_cam(R, 0, qx, qy, qz); Y = c891_cam(R, 1, qx, qy, qz); Z = c891_cam(R, 2, qx, qy, qz);
            if (Z > r.zf) r.zf = Z;
            float* q3 = Z > 64.f ? PF[nf++] : PB[nb++]; q3[0] = X; q3[1] = Y; q3[2] = Z;
            if (Z <= 64.f) continue;
            front = 1;
            float U = X / Z, V = Y / Z;
            for (int e = 0; e < C913_DIR; e++) { float s = cs[e] * U + sn[e] * V; if (s > S[e]) S[e] = s; }
        }
        if (!front || !hx || !hz) continue;
        for (int i1 = 0; i1 < nb; i1++) for (int i2 = 0; i2 < nf; i2++) {        /* a car reaching behind the camera: its outline there */
            const float* B1 = PB[i1]; const float* F1 = PF[i2]; float t = (64.f - B1[2]) / (F1[2] - B1[2]);
            float U = (B1[0] + t * (F1[0] - B1[0])) / 64.f, V = (B1[1] + t * (F1[1] - B1[1])) / 64.f;
            for (int e = 0; e < C913_DIR; e++) { float s = cs[e] * U + sn[e] * V; if (s > S[e]) S[e] = s; }
        }
        {   /* the camera inside the car (cockpit view, C678 r2's hidden car): no outline */
            int64_t ex = cam[0] - wx, ez = cam[2] - wz, lx = ((int64_t)a[0] * ex + (int64_t)a[6] * ez) >> 12, lz = ((int64_t)a[2] * ex + (int64_t)a[8] * ez) >> 12;
            if (lx > -hx - 60 && lx < hx + 60 && lz > -hz - 60 && lz < hz + 60 && abs(cam[1] - wy) < hy + 200) continue;
        }
        for (int e = 0; e < C913_DIR; e++) { r.A[e] = -cs[e]; r.B[e] = -sn[e]; r.C[e] = S[e] + 0.002f; }     /* + half a pixel */
        w[n++] = r;
    }
    return n;
}
/* sort key (camera z) of a visible part of the pool: Driver 1's own (the whole quad's average + 0x80097480), but not nearer than the
 * part's nearest point - 200 (a quad reaching behind the camera has an average near 0 = over the HUD). Drawn OTs (Rio, Chicago night):
 * the road tiles under the pool sort 1100 or more behind their near edge, so this is in front of them. (Tried: the quads cut into
 * depth bands with nearer keys: no gain on any tile or crosswalk, but the light then covers the player's shadow.) */
static int32_t c913_key(const C913P* p, float quadavg, int32_t word) {
    float zm = 1e9f;
    for (int k = 0; k < p->n; k++) if (p->v[k].z < zm) zm = p->v[k].z;
    int32_t a = (int32_t)quadavg + word, b = (int32_t)zm - 200;
    return a > b ? a : b;
}
/* projects three points; each is first moved along its view ray to depth 16000: near the camera a whole unit is 2 pixels */
static void c913_rtpt(struct CPUState* cpu, const C891V* v3[3]) {
    for (int j = 0; j < 3; j++) {
        float sc = 16000.f / v3[j]->z;
        int32_t ix = (int32_t)lrintf(v3[j]->x * sc), iy = (int32_t)lrintf(v3[j]->y * sc);
        cpu->gte_data[2 * j] = (uint32_t)(uint16_t)(int16_t)ix | ((uint32_t)(uint16_t)(int16_t)iy << 16);
        cpu->gte_data[2 * j + 1] = 16000u;
    }
    cpu->gte_ts_done = 0;
    gte_execute(cpu, 0x4A280030u);                       /* RTPT */
}
/* C = the pool's 12 points in camera space, wy = their camera-relative world y. 1 = drawn here (the guest draws nothing) */
static int c913_draw(struct CPUState* cpu, const C891V* C0, const float* wy, const int16_t R[9], const int32_t cam[3], int nearv) {
    C891V C[12]; for (int k = 0; k < 12; k++) { C[k] = C0[k]; C[k].c = wy[k]; }
    static C913W W[8]; int inbeam = 0, nw = c913_cars(W, 8, R, cam, C, &inbeam);
    if (!nearv && !inbeam) return 0;                     /* Driver 1's own whole G4s */
    uint32_t db = psx_mod_read_word(0x80097530u), ptr = psx_mod_read_word(db), otb = psx_mod_read_word(db + 4u), start = psx_mod_read_word(db + 8u);
    uint32_t phys = start & 0x1FFFFFFFu, bsz = (phys == 0xD8600u || phys == 0xF6600u) ? 0x1E000u : 0x50000u, limit = start + bsz - 0x1000u;
    if (ptr < start || ptr + 0x3000u > limit) return 0;  /* buffer nearly full: the guest draws it */
    uint8_t b60 = psx_mod_read_byte(0x80097460u), b58 = psx_mod_read_byte(0x80097458u);
    int32_t word = (int32_t)psx_mod_read_word(0x80097480u);
    float H = (float)(cpu->gte_ctrl[26] & 0xFFFFu), zn = H * 0.5f + 4.f;                  /* the GTE divides exactly from z > H / 2 */
    uint32_t gd[32], gc[32]; memcpy(gd, cpu->gte_data, sizeof gd); memcpy(gc, cpu->gte_ctrl, sizeof gc);
    uint64_t ts = cpu->gte_ts_done;
    cpu->gte_ctrl[0] = 0x1000u; cpu->gte_ctrl[1] = 0u; cpu->gte_ctrl[2] = 0x1000u; cpu->gte_ctrl[3] = 0u; cpu->gte_ctrl[4] = 0x1000u;
    cpu->gte_ctrl[5] = cpu->gte_ctrl[6] = cpu->gte_ctrl[7] = 0u;
    int pg = pgxp_enabled(), tris = 0, np = 0;
    static C913P pc[C913_MAXP];
    for (uint32_t th = 0; th < 8u; th++) {               /* 4 quads x 2 triangles */
        uint32_t qd = th >> 1, t = 0x8008A73Cu + 4u * qd;
        uint8_t s0 = psx_mod_read_byte(t), s1 = psx_mod_read_byte(t + 1u), s2 = psx_mod_read_byte(t + 2u), s3 = psx_mod_read_byte(t + 3u), a[4];
        if ((qd & 1u) == 0u) { a[0] = s1; a[1] = s3; a[2] = s2; a[3] = s0; } else { a[0] = s0; a[1] = s2; a[2] = s3; a[3] = s1; }
        if (a[0] > 11 || a[1] > 11 || a[2] > 11 || a[3] > 11) continue;
        uint32_t col = ((uint32_t)((qd & 2u) ? b58 : b60) * 80u) & 0xFFu;
        if (!col) continue;
        float quadavg = (C[a[0]].z + C[a[1]].z + C[a[2]].z + C[a[3]].z) * 0.25f;
        C891V t4[20], u[20], v[20]; int nt = 3;
        u[0] = C[a[1]]; u[0].c = (float)col; u[1] = C[(th & 1u) ? a[3] : a[2]]; u[1].c = 0.f; u[2] = C[(th & 1u) ? a[0] : a[3]]; u[2].c = 0.f;
        c913_cut(u, nt, 0.f, 0.f, 1.f, -zn, t4, &nt, NULL, NULL);        /* camera plane: 3 or 4 points left */
        for (int bt = 1; bt + 1 < nt; bt++) {
        int n = 3; float g3[3];
        u[0] = t4[0]; u[1] = t4[bt]; u[2] = t4[bt + 1];
        {   /* the triangle's colour ramp on the screen */
            float x0 = u[0].x / u[0].z, y0 = u[0].y / u[0].z, x1 = u[1].x / u[1].z - x0, y1 = u[1].y / u[1].z - y0, x2 = u[2].x / u[2].z - x0, y2 = u[2].y / u[2].z - y0;
            float dt = x1 * y2 - x2 * y1, c1 = u[1].c - u[0].c, c2 = u[2].c - u[0].c;
            if (fabsf(dt) < 1e-6f) continue;             /* seen edge on */
            g3[0] = (c1 * y2 - c2 * y1) / dt; g3[1] = (x1 * c2 - x2 * c1) / dt; g3[2] = u[0].c - g3[0] * x0 - g3[1] * y0;
        }
        /* sides, then 20 px above / below the picture (the sort key uses the nearest point left) */
        c913_cut(u, n, -H, 0.f, 500.f, 0.f, v, &n, NULL, NULL);
        c913_cut(v, n, H, 0.f, 500.f, 0.f, u, &n, NULL, NULL);
        c913_cut(u, n, 0.f, -H, 140.f, 0.f, v, &n, NULL, NULL);
        c913_cut(v, n, 0.f, H, 140.f, 0.f, u, &n, NULL, NULL);
        if (n < 3) continue;
        if (np >= C913_MAXP) continue;
        int np0 = np++;
        memcpy(pc[np0].v, u, sizeof(C891V) * (size_t)n); pc[np0].n = n; pc[np0].deep = 0; pc[np0].zf = 0.f; pc[np0].qa = quadavg;
        memcpy(pc[np0].g, g3, sizeof g3);
        for (int c = 0; c < nw; c++) {
            for (int i = np0, cur = np; i < cur; i++) {
                C891V in[20], ou[C913_DIR][20], nx[20]; int ni = pc[i].n, no[C913_DIR], e;
                memcpy(in, pc[i].v, sizeof(C891V) * (size_t)ni);
                for (e = 0; e < C913_DIR; e++) {
                    c913_cut(in, ni, W[c].A[e], W[c].B[e], W[c].C[e], 0.f, nx, &ni, ou[e], &no[e]);
                    if (ni < 3 || c913_area(nx, ni) < 0.5f) break;
                    memcpy(in, nx, sizeof(C891V) * (size_t)ni);
                }
                if (e < C913_DIR) continue;              /* nothing behind this car */
                if (np + C913_DIR > C913_MAXP) break;
                int dp = pc[i].deep; float zo = pc[i].zf;
                memcpy(pc[i].v, in, sizeof(C891V) * (size_t)ni); pc[i].n = ni; pc[i].deep = 1; pc[i].zf = dp && zo > W[c].zf ? zo : W[c].zf;
                for (e = 0; e < C913_DIR; e++)
                    if (no[e] >= 3 && c913_area(ou[e], no[e]) >= 0.05f) { memcpy(pc[np].v, ou[e], sizeof(C891V) * (size_t)no[e]); pc[np].n = no[e]; pc[np].deep = dp; pc[np].zf = zo; pc[np].qa = quadavg; memcpy(pc[np].g, g3, sizeof g3); np++; }
            }
        }
        }
    }
    static float bx4[C913_MAXP][4];                      /* screen box of each part, for the corner search */
    for (int i = 0; i < np; i++) {
        float* b = bx4[i]; b[0] = b[1] = 1e9f; b[2] = b[3] = -1e9f;
        for (int k = 0; k < pc[i].n; k++) {
            C891V* z = &pc[i].v[k]; float X = z->x / z->z, Y = z->y / z->z;
            if (X < b[0]) b[0] = X; if (Y < b[1]) b[1] = Y; if (X > b[2]) b[2] = X; if (Y > b[3]) b[3] = Y;
            z->c = pc[i].g[0] * X + pc[i].g[1] * Y + pc[i].g[2]; if (z->c < 0.f) z->c = 0.f; if (z->c > 160.f) z->c = 160.f;
        }
    }
    static uint16_t ord[C913_MAXP], slot[C913_MAXP];     /* the parts by OT slot: one draw mode packet per slot */
    for (int i = 0; i < np; i++) {
        int32_t key = c913_key(&pc[i], pc[i].qa, word);
        if (pc[i].deep) { int32_t kd = (int32_t)pc[i].zf + 80; if (kd > key) key = kd; }    /* + 80: past Driver 1's car polygons ((OTZ >> 1) + 8) */
        if (key < 0) key = 0;
        slot[i] = (uint16_t)((key >> 3) > 4223 ? 4223 : key >> 3);
        int k = i;
        for (; k > 0 && slot[ord[k - 1]] > slot[i]; k--) ord[k] = ord[k - 1];
        ord[k] = (uint16_t)i;
    }
    /* C365's warm tint, written here: c365_tint_flush only knows a triangle directly followed by its own FT3 (it leaves a tinted one alone) */
    int warm = c365_active() && c365_half_len(s_beam_car) != 0;
    for (int w0 = 0, w1; w0 < np; w0 = w1) {
        uint32_t slotp = otb + 4u * slot[ord[w0]];
        int had = tris;
        for (w1 = w0; w1 < np && slot[ord[w1]] == slot[ord[w0]]; w1++) {
            int i = ord[w1];
            C913P* p = &pc[i];
            C891V g[128]; int gn = 0; float cm = 0.f;
            for (int k = 0; k < p->n; k++) if (p->v[k].c > cm) cm = p->v[k].c;
            if (cm < 1.f) continue;                      /* additive black: nothing to draw */
            for (int k = 0; k < p->n; k++) {             /* the outline with every other part's corner that lies on it */
                const C891V* a0 = &p->v[k]; const C891V* b0 = &p->v[(k + 1) % p->n];
                g[gn++] = *a0;
                if (gn > 64) continue;
                float ax = a0->x / a0->z, ay = a0->y / a0->z, bx = b0->x / b0->z - ax, by = b0->y / b0->z - ay, l2 = bx * bx + by * by, last = 1e-4f;
                if (l2 < 1e-8f) continue;
                for (int guard = 0; guard < 24 && gn < 92; guard++) {
                    float best = 0.9999f; const C891V* bv = NULL;
                    for (int o = 0; o < np; o++) if (o != i && bx4[o][0] <= bx4[i][2] + 1e-3f && bx4[o][2] >= bx4[i][0] - 1e-3f && bx4[o][1] <= bx4[i][3] + 1e-3f && bx4[o][3] >= bx4[i][1] - 1e-3f) for (int s = 0; s < pc[o].n; s++) {
                        const C891V* z = &pc[o].v[s]; float zx = z->x / z->z - ax, zy = z->y / z->z - ay, tt = (zx * bx + zy * by) / l2, d = zx * by - zy * bx;
                        if (tt > last && tt < best && d * d < 2.5e-7f * l2) { best = tt; bv = z; }        /* within 0.13 pixel of the edge */
                    }
                    if (!bv) break;
                    g[gn] = *bv; g[gn].c = p->g[0] * (bv->x / bv->z) + p->g[1] * (bv->y / bv->z) + p->g[2]; if (g[gn].c < 0.f) g[gn].c = 0.f; if (g[gn].c > 160.f) g[gn].c = 160.f;
                    gn++; last = best + 1e-4f;
                }
            }
            /* triangles by ear clipping on the projected whole-pixel corners: a corner moved by the rounding can bend an edge, a fan
             * would then draw over the neighbour part (rows of brighter dots) */
            int32_t sx[128], sy[128]; uint8_t id[128]; int m = 0;
            for (int k = 0; k < gn; k += 3) {
                const C891V* v3[3] = { &g[k], &g[k + 1 < gn ? k + 1 : k], &g[k + 2 < gn ? k + 2 : k] };
                c913_rtpt(cpu, v3);
                for (int j = 0; j < 3 && k + j < gn; j++) if (pg) {     /* geometry correction draws at sub-pixel corners: 1/16 pixel, else slivers are left out */
                    const C891V* z = &g[k + j]; sx[k + j] = (int32_t)lrintf(z->x / z->z * H * 16.f); sy[k + j] = (int32_t)lrintf(z->y / z->z * H * 16.f);
                } else { sx[k + j] = (int16_t)cpu->gte_data[12 + j]; sy[k + j] = (int16_t)(cpu->gte_data[12 + j] >> 16); }
            }
            int64_t wind = 0;
            for (int k = 0; k < gn; k++) { int q1 = (k + 1) % gn; wind += (int64_t)sx[k] * sy[q1] - (int64_t)sx[q1] * sy[k]; id[m++] = (uint8_t)k; }
            if (wind == 0) continue;
            int sg = wind > 0 ? 1 : -1;
#define C913_AR(a_, b_, c_) (sg * ((sx[b_] - sx[a_]) * (sy[c_] - sy[a_]) - (sx[c_] - sx[a_]) * (sy[b_] - sy[a_])))
            while (m >= 3) {
                int best = -1, bar = 0, e = -1;          /* flat corners go first (nothing to draw), then the ear with the largest area */
                for (int k = 0; k < m && e < 0; k++) {
                    int i0 = id[(k + m - 1) % m], i1 = id[k], i2 = id[(k + 1) % m], ar = C913_AR(i0, i1, i2), in_ = 0;
                    if (ar == 0) { e = k; break; }
                    if (ar < 0) continue;
                    for (int o = 0; o < m && !in_; o++) {
                        int z = id[o];
                        if (z == i0 || z == i1 || z == i2 || (sx[z] == sx[i0] && sy[z] == sy[i0]) || (sx[z] == sx[i1] && sy[z] == sy[i1]) || (sx[z] == sx[i2] && sy[z] == sy[i2])) continue;
                        if (C913_AR(i0, i1, z) >= 0 && C913_AR(i1, i2, z) >= 0 && C913_AR(i2, i0, z) >= 0) in_ = 1;
                    }
                    if (!in_ && ar > bar) { bar = ar; best = k; }
                }
                int flat = e >= 0;
                if (e < 0) e = best;
                if (e < 0) break;
                const C891V* v3[3] = { &g[id[(e + m - 1) % m]], &g[id[e]], &g[id[(e + 1) % m]] };
                memmove(&id[e], &id[e + 1], (size_t)(m - 1 - e)); m--;
                if (flat) continue;
                if (ptr + 60u > limit) break;
                c913_rtpt(cpu, v3);
                for (int j = 0; j < 3; j++) {
                    uint32_t c = (uint32_t)lrintf(v3[j]->c); if (c > 255u) c = 255u;
                    uint32_t cw = warm ? c | ((c * 120u / 128u) << 8) | ((c * 110u / 128u) << 16) : c | (c << 8) | (c << 16);
                    psx_mod_write_word(ptr + 4u + 8u * (uint32_t)j, j == 0 ? (cw | 0x32000000u) : cw);
                    psx_mod_write_word(ptr + 8u + 8u * (uint32_t)j, cpu->gte_data[12 + j]);
                    if (pg) pgxp_store_gte_reg(ptr + 8u + 8u * (uint32_t)j, (uint8_t)(12 + j));
                }
                uint32_t link = psx_mod_read_word(slotp);
                psx_mod_write_word(ptr, (6u << 24) | (link & 0xFFFFFFu));
                psx_mod_write_word(slotp, (link & 0xFF000000u) | (ptr & 0xFFFFFFu));
                ptr += 28u; tris++;
            }
        }
        if (tris > had) {                                /* linked last = drawn before the slot's triangles */
            uint32_t ft = ptr;    /* Driver 1's null FT3 (tpage 0x20: additive) */
            static const uint32_t nul[7] = { 0x24000000u, 0xFFFFFFFFu, 0u, 0xFFFFFFFFu, 0x00200000u, 0xFFFFFFFFu, 0u };
            for (uint32_t j = 0; j < 7u; j++) psx_mod_write_word(ft + 4u + 4u * j, nul[j]);
            uint32_t link = psx_mod_read_word(slotp);
            psx_mod_write_word(ft, (7u << 24) | (link & 0xFFFFFFu));
            psx_mod_write_word(slotp, (link & 0xFF000000u) | (ft & 0xFFFFFFu));
            ptr += 32u;
        }
    }
    memcpy(cpu->gte_data, gd, sizeof gd); memcpy(cpu->gte_ctrl, gc, sizeof gc);
    cpu->gte_ts_done = ts;
    psx_mod_write_word(db, ptr);
    psx_mod_write_byte(0x80097458u, 0u);                 /* the guest's quad loop draws nothing for this pool */
    psx_mod_write_byte(0x80097460u, 0u);
    static uint32_t np_, nt_, nmax; np_++; nt_ += (uint32_t)tris; if ((uint32_t)tris > nmax) nmax = (uint32_t)tris;
    if ((np_ & (np_ - 1u)) == 0u) fprintf(stdout, "driver.chicago: C913 pools %u triangles %u, most in one pool %u\n", (unsigned)np_, (unsigned)nt_, (unsigned)nmax);
    return 1;
}

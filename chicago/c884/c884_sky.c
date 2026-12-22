/* C884 (Infrastructure #371, user probe 80 15.12.: 'the bottom half of the skybox in Driver 2 maps seems changed again ... under
 * the red line no skybox' + 'the skyboxes also flash sometimes'). The red line = Driver 1's dome end, 6.4 degrees under the
 * horizon (C559, ref devtest/_strategy/p56_user_skybox_redline.png).
 * Runs at every FUN_8002A084 entry (called twice per frame; DrawSkyDome's quads are in the frame's buffer by the second call at
 * the latest); after C380 / C725's halving. The buffer is parsed forward from its start each time (idempotent).
 *  CHI_C884_LOG=1 (test aid): one line per frame 'C884F' (written when the next frame starts; per frame the largest values of its
 *    calls) = frame, city, sky quads, reflection quads, mean colour of the upright / reflection quads, sky vertices under the red
 *    line (+0.5 deg), the lowest sky vertex in degrees, fill TILE colour, camera row, cut edges, collapsed quads, calls.
 *  (r1 had CHI_C884=1, a cut of the dome at the red line: never triggered - the dome ends at 6.2-6.4 deg - and not wanted by the
 *  user 16.12.: removed. The fall case is C884 r2 = CHI_C884F in chicago/c876/c876_faults.c.)
 * Host-only (M8: the same cut in the dome draw's guest code). */
static int c884_sw(const char* n) { const char* e = getenv(n); return e && *e && *e != '0' ? atoi(e) : 0; }
static int c884_log(void) { static int v = -1; if (v < 0) v = c884_sw("CHI_C884_LOG"); return v; }
static struct { uint32_t fc; int city, nq, nr, under, cut, gone, calls, pk, ov, bq, bqr; double u, rb, lowest, row; uint32_t fill; } s_c884f = { 0xFFFFFFFFu };
static void c884_flush(void) {
    if (s_c884f.fc == 0xFFFFFFFFu) return;
    fprintf(stdout, "driver.chicago: C884F %u c%d q%d r%d u%.0f rb%.0f under%d low%.2f fill%06X pitch%.2f cut%d gone%d calls%d pk%d ov%d bq%d bqr%d\n",
            (unsigned)s_c884f.fc, s_c884f.city, s_c884f.nq, s_c884f.nr, s_c884f.u, s_c884f.rb, s_c884f.under, s_c884f.lowest,
            (unsigned)s_c884f.fill, s_c884f.row, s_c884f.cut, s_c884f.gone, s_c884f.calls, s_c884f.pk, s_c884f.ov, s_c884f.bq, s_c884f.bqr);
    if ((s_c884f.fc & 15u) == 0u) fflush(stdout);
}
static void c884_sky(struct CPUState* cpu) {
    if (!c884_log()) return;
    uint32_t fc = psx_mod_read_word(0x80097534u);
    if (c884_log() && fc != s_c884f.fc) {
        c884_flush();
        memset(&s_c884f, 0, sizeof s_c884f); s_c884f.fc = fc; s_c884f.lowest = -90.0; s_c884f.fill = 0xFFFFFFFFu; s_c884f.city = d2_city();
    }
    s_c884f.calls++;
    uint32_t db = psx_mod_read_word(0x80097530u), p = psx_mod_read_word(db), start = psx_mod_read_word(db + 8u);
    if (p < start + 40u || p - start > 0x80000u) { if (c884_log() && !s_c884f.nq) s_c884f.ov = p < start ? -2 : -1; return; }
    double M[9], V[9];
    for (uint32_t k = 0; k < 9u; k++) M[k] = (int16_t)psx_mod_read_half(0x800BBE84u + 2u * k) / 4096.0;
    double dt = M[0] * (M[4] * M[8] - M[5] * M[7]) - M[1] * (M[3] * M[8] - M[5] * M[6]) + M[2] * (M[3] * M[7] - M[4] * M[6]);
    if (fabs(dt) < 1e-6) return;
    V[0] = (M[4] * M[8] - M[5] * M[7]) / dt; V[1] = (M[2] * M[7] - M[1] * M[8]) / dt; V[2] = (M[1] * M[5] - M[2] * M[4]) / dt;
    V[3] = (M[5] * M[6] - M[3] * M[8]) / dt; V[4] = (M[0] * M[8] - M[2] * M[6]) / dt; V[5] = (M[2] * M[3] - M[0] * M[5]) / dt;
    V[6] = (M[3] * M[7] - M[4] * M[6]) / dt; V[7] = (M[1] * M[6] - M[0] * M[7]) / dt; V[8] = (M[0] * M[4] - M[1] * M[3]) / dt;
    double H = (double)(cpu->gte_ctrl[26] & 0xFFFFu), OX = (int32_t)cpu->gte_ctrl[24] / 65536.0, OY = (int32_t)cpu->gte_ctrl[25] / 65536.0;
    if (H < 64.0) { H = 256.0; OX = 256.0; OY = 120.0; }
    static double lim = -1.0;
    if (lim < 0.0) { const char* e = getenv("CHI_C884_DEG"); lim = tan((e && *e ? atof(e) : 6.4) * 3.14159265358979 / 180.0); }
    uint32_t page = psx_mod_read_half(0x800974F8u) & 0x1Fu;
    if (!page) page = 8u;
    int nq = 0, nr = 0, under = 0, cut = 0, gone = 0, pk = 0; (void)cut; (void)gone; double su = 0.0, sr = 0.0, lowest = -90.0; uint32_t fill = 0xFFFFFFFFu;
    uint32_t a = start;
    for (uint32_t k = 0; a + 4u <= p && k < 40000u; k++, pk++) {
        uint32_t n = psx_mod_read_word(a) >> 24, code = psx_mod_read_byte(a + 7u);
        if (n == 3u && (code & 0xFCu) == 0x60u) fill = psx_mod_read_word(a + 4u) & 0xFFFFFFu;
        if (n == 9u && (code & 0xFCu) == 0x2Cu && a + 40u <= p && (psx_mod_read_half(a + 22u) & 0x1Fu) == page
            && psx_mod_read_byte(a + 13u) <= 126u && psx_mod_read_byte(a + 29u) <= 126u) {
            double sx[4], sy[4], e[4]; int vv[4], below = 0;
            for (uint32_t i = 0; i < 4u; i++) {
                sx[i] = (int16_t)psx_mod_read_half(a + 8u + 8u * i); sy[i] = (int16_t)psx_mod_read_half(a + 10u + 8u * i);
                vv[i] = psx_mod_read_byte(a + 13u + 8u * i);
                double c0 = (sx[i] - OX) / H, c1 = (sy[i] - OY) / H;
                double wx = V[0] * c0 + V[1] * c1 + V[2], wy = V[3] * c0 + V[4] * c1 + V[5], wz = V[6] * c0 + V[7] * c1 + V[8];
                double hd = sqrt(wx * wx + wz * wz);
                e[i] = hd > 1e-6 ? wy / hd : (wy > 0 ? 1e3 : -1e3);
                double deg = atan(e[i]) * 180.0 / 3.14159265358979;
                if (deg > lowest) lowest = deg;
                if (e[i] > lim + 0.0087) { under++; below++; }
            }
            int refl = (vv[2] - vv[0]) * (sy[2] - sy[0]) < 0;
            uint32_t c = psx_mod_read_word(a + 4u);
            double br = (double)((c & 0xFFu) + ((c >> 8) & 0xFFu) + ((c >> 16) & 0xFFu)) / 3.0;
            nq++; if (refl) { nr++; sr += br; } else su += br;
        }
        a += 4u * (n + 1u);
    }
    if (c884_log() && nq >= s_c884f.nq) {                        /* the call that saw the most of the dome */
        s_c884f.nq = nq; s_c884f.nr = nr; s_c884f.u = nq - nr ? su / (nq - nr) : 0.0; s_c884f.rb = nr ? sr / nr : 0.0;
        s_c884f.under = under; s_c884f.lowest = lowest; s_c884f.fill = fill; s_c884f.row = M[4];
        s_c884f.pk = pk; s_c884f.ov = (int)(a - p);
        /* diagnosis: sky quads found by a word-by-word scan (no packet walk) = does the walk lose the packet chain? */
        int bq = 0, bqr = 0;
        for (uint32_t b = start; b + 40u <= p; b += 4u) {
            if ((psx_mod_read_word(b) >> 24) != 9u || (psx_mod_read_byte(b + 7u) & 0xFCu) != 0x2Cu) continue;
            if ((psx_mod_read_half(b + 22u) & 0x1Fu) != page || psx_mod_read_byte(b + 13u) > 126u || psx_mod_read_byte(b + 29u) > 126u) continue;
            bq++;
            int32_t v0 = psx_mod_read_byte(b + 13u), v2 = psx_mod_read_byte(b + 29u);
            int32_t y0 = (int16_t)psx_mod_read_half(b + 10u), y2 = (int16_t)psx_mod_read_half(b + 26u);
            if ((v2 - v0) * (y2 - y0) < 0) bqr++;
        }
        s_c884f.bq = bq; s_c884f.bqr = bqr;
    }
    s_c884f.cut += cut; s_c884f.gone += gone;
}

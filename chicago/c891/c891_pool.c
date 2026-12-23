/* driver_personal C891 r2 (Infrastructure #370, 17.12.; user probe 80 Rio MP night snaps 20261216-172413..172425: 'the lights
 * while driving closer to cars just render out the lights even though it should still be in view'). Included by
 * driver_chicago.c after c281_pool_sort (needs c891_on, c305_on, s_beam_car). CHI_C891=1 (runtime, default OFF; test aid
 * CHI_C891_ABFILE): Driver 1's head-beam pool (FUN_80040BAC, 12 points, 4 gouraud quads through sQuad FUN_8002B9BC) is drawn
 * here instead of by the guest whenever a quad reaches the camera (a vertex nearer than sQuad's 1001) or a car stands in
 * the beam between the camera and the beam car:
 *  - Driver 2's sQuad (REDRIVER2 shadow.c:792, the near-clip branch is '#if 0'): one whole smooth quad per pool quad, OT at
 *    (average z + LightSortCorrect) >> 3. Here it is also cut cleanly at camera depth 300 along its edges (no vertex
 *    through the camera) and at a guard band +-500 / +-250 px round the screen centre (no primitive over the GPU's
 *    1023 x 511 limit), colour interpolated along every cut. Driver 1's clipper FUN_8002B560 (side planes only,
 *    colour copied to the cut vertices) made the user's hard grey / white wedges and slivers.
 *  - A car standing in the beam nearer the camera (player or AI; C281's box, nearer than the beam car): the part of the
 *    pool seen inside that car's screen outline (convex hull of its box corners, 275 x 640 x height + 5 %) is ground
 *    hidden behind the box (camera above the ground), so it sorts behind the car's far end (+160 = past Driver 1's car
 *    polygon bias (OTZ >> 1) + 8) and the car draws over it; the rest of the pool keeps its own depth, so it stays on
 *    the road in front of and beside the car. (r2a used the car's x / z strip beyond its near end: that also hid the
 *    lit road beside / below the car, a hard dark edge.)
 * Hook: MapHeight's entry for the pool's 12th point (ra 0x80040EB0): the points 0..10 are final in FUN_80040BAC's frame
 * (sp + 0x10, camera-relative SVECTORs), point 11's height is taken from the plane through points 3 / 6 / 9 (the
 * guest's height for it is not known yet; the pool is flat there). The guest's quads are switched off for this pool by the
 * brightness bytes 0x80097458 / 60, which DrawCar (0x8003A87C..0x8003A910) and FUN_80046234 write before every pool and
 * only this loop reads. Primitives: G3 0x32 + Driver 1's null FT3 (tpage 0x20) per triangle, as the clipper writes them
 * (C365's tint walk takes them), projected by the runtime's own GTE (RTPT, identity rotation, registers restored), PGXP
 * shadows copied like a guest SWC2. Host-only. M8 (PS1 path): the same steps as a guest cave in place of sQuad's 1001 branch
 * (integer clip, RTPT, the same primitive words): an exe patch, private exe copy only. */
void pgxp_store_gte_reg(uint32_t addr, uint8_t reg);
int  pgxp_enabled(void);
typedef struct { float x, y, z, c; } C891V;
typedef struct { C891V v[28]; int n, deep; float zf; } C891P;
typedef struct { float A[8], B[8], C[8], zf; int ne; } C891W;   /* screen hull of a car's box: planes through the camera */
static int s_c891_front, s_c891_mh;
static uint32_t s_c891_stat[4];                          /* pools drawn, triangles, deep pieces, near cars */
static void c891_begin(struct CPUState* cpu) { s_c891_front = cpu->gpr[6] != 0u; s_c891_mh = 0; }
static int c891_cut(const C891V* in, int n, float A, float B, float C, float D, C891V* pos, int* np, C891V* neg, int* nn) {
    int p = 0, q = 0;
    for (int i = 0; i < n; i++) {
        const C891V* a = &in[i]; const C891V* b = &in[(i + 1) % n];
        float fa = A * a->x + B * a->y + C * a->z + D, fb = A * b->x + B * b->y + C * b->z + D;
        if (fa >= 0.f) { if (p < 28) pos[p++] = *a; } else { if (neg && q < 28) neg[q++] = *a; }
        if ((fa >= 0.f) != (fb >= 0.f)) {
            float t = fa / (fa - fb);
            C891V r = { a->x + t * (b->x - a->x), a->y + t * (b->y - a->y), a->z + t * (b->z - a->z), a->c + t * (b->c - a->c) };
            if (p < 28) pos[p++] = r;
            if (neg && q < 28) neg[q++] = r;
        }
    }
    *np = p; if (nn) *nn = q;
    return p;
}
static float c891_cam(const int16_t R[9], int r, int32_t x, int32_t y, int32_t z) {   /* GTE RT row, >> 12, IR saturation */
    int64_t s = ((int64_t)R[3 * r] * x + (int64_t)R[3 * r + 1] * y + (int64_t)R[3 * r + 2] * z) >> 12;
    if (s > 32767) s = 32767;
    if (s < -32768) s = -32768;
    return (float)s;
}
/* cars standing in the beam nearer the camera than the beam car: their screen wedges */
static int c891_cars(C891W* w, int max, const int16_t R[9], int32_t camx, int32_t camy, int32_t camz) {
    uint32_t bc = s_beam_car;
    if (bc > 24u) return 0;
    uint32_t cb = 0x8009B0A4u + 0x18Cu * bc, mb = 0x800AF6A0u + 32u * bc;
    int32_t px = (int32_t)psx_mod_read_word(cb + 0xC8u), py = (int32_t)psx_mod_read_word(cb + 0xCCu), pz = (int32_t)psx_mod_read_word(cb + 0xD0u);
    int32_t m[9];
    for (int k = 0; k < 9; k++) m[k] = (int16_t)psx_mod_read_half(mb + 2u * (uint32_t)k);
    float zb = c891_cam(R, 2, px - camx, py - camy, pz - camz);
    int q = c305_on() ? 16 : 1, n = 0;
    int32_t ht = c305_on() ? 95 : 380;
    for (uint32_t j = 0; j <= 24u && n < max; j++) {
        if (j == bc) continue;
        if (j > 0u && psx_mod_read_byte(0x80098950u + 0x50u * (j - 1u) + 1u) == 0u) continue;   /* free traffic record */
        uint32_t cj = 0x8009B0A4u + 0x18Cu * j, mj = 0x800AF6A0u + 32u * j;
        int32_t xj = (int32_t)psx_mod_read_word(cj + 0xC8u), yj = (int32_t)psx_mod_read_word(cj + 0xCCu), zj = (int32_t)psx_mod_read_word(cj + 0xD0u);
        int64_t dx = xj - px, dz = zj - pz;
        if (dx > 4000 || dx < -4000 || dz > 4000 || dz < -4000) continue;
        int64_t lx = ((int64_t)m[0] * dx + (int64_t)m[6] * dz) >> 12, lz = ((int64_t)m[2] * dx + (int64_t)m[8] * dz) >> 12;
        if (lz < -2600 / q || lz > -150 / q || lx < -750 / q || lx > 750 / q) continue;          /* C281's box */
        if (c891_cam(R, 2, xj - camx, yj - camy, zj - camz) >= zb) continue;                    /* beyond the beam car: C281 */
        int32_t a[9];
        for (int k = 0; k < 9; k++) a[k] = (int16_t)psx_mod_read_half(mj + 2u * (uint32_t)k);
        C891W r; r.zf = -1e9f; r.ne = 0;
        float U[8], V[8];
        int bad = 0;
        for (int c = 0; c < 8; c++) {
            int32_t sx = (c & 1) ? 275 : -275, sz = (c & 2) ? 640 : -640, sy = (c & 4) ? -(ht + ht / 20) : 0;
            int32_t wx = xj + (int32_t)(((int64_t)a[0] * sx + (int64_t)a[2] * sz) >> 12);
            int32_t wz = zj + (int32_t)(((int64_t)a[6] * sx + (int64_t)a[8] * sz) >> 12);
            float cx = c891_cam(R, 0, wx - camx, yj + sy - camy, wz - camz), cy = c891_cam(R, 1, wx - camx, yj + sy - camy, wz - camz);
            float cz = c891_cam(R, 2, wx - camx, yj + sy - camy, wz - camz);
            if (cz < 64.f) { bad = 1; break; }
            U[c] = cx / cz; V[c] = cy / cz;
            if (cz > r.zf) r.zf = cz;
        }
        if (bad) continue;
        /* convex hull of the 8 projected corners (gift wrapping); a ground point seen inside it lies behind the box */
        int h0 = 0, cur, cnt = 0;
        for (int c = 1; c < 8; c++) if (U[c] < U[h0] || (U[c] == U[h0] && V[c] < V[h0])) h0 = c;
        cur = h0;
        do {
            int nx = (cur + 1) % 8;
            for (int c = 0; c < 8; c++) {
                float cr = (U[nx] - U[cur]) * (V[c] - V[cur]) - (V[nx] - V[cur]) * (U[c] - U[cur]);
                if (cr < 0.f || (cr == 0.f && (U[c] - U[cur]) * (U[c] - U[cur]) + (V[c] - V[cur]) * (V[c] - V[cur]) >
                                               (U[nx] - U[cur]) * (U[nx] - U[cur]) + (V[nx] - V[cur]) * (V[nx] - V[cur]))) nx = c;
            }
            /* inside = left of cur -> nx: (du)(v - v1) - (dv)(u - u1) >= 0, times z */
            float du = U[nx] - U[cur], dv = V[nx] - V[cur];
            if (du != 0.f || dv != 0.f) { r.A[r.ne] = -dv; r.B[r.ne] = du; r.C[r.ne] = dv * U[cur] - du * V[cur]; r.ne++; }
            cur = nx;
        } while (cur != h0 && ++cnt < 8 && r.ne < 8);
        if (r.ne < 3) continue;
        w[n++] = r;
    }
    return n;
}
#include "../c913/c913_pool.c"    /* C913 (#418): the pool cut along the cars' real outlines, over the road tiles (CHI_C913, default off) */
/* d2sf_entry, MapHeight (0x8001F5B0) entry */
static void c891_mapheight(struct CPUState* cpu) {
    if (!s_c891_front || cpu->gpr[31] != 0x80040EB0u) return;
    if (++s_c891_mh != 12) return;
    if (!c891_on() && !c913_on()) return;
    uint32_t pa = cpu->gpr[29] + 0x10u;
    int32_t P[12][3];
    for (int k = 0; k < 12; k++)
        for (int i = 0; i < 3; i++) P[k][i] = (int16_t)psx_mod_read_half(pa + 8u * (uint32_t)k + 2u * (uint32_t)i);
    {   /* point 11's height: the plane through points 3, 6, 9 (y = a x + b z + c), else point 9's */
        double x1 = P[3][0], z1 = P[3][2], y1 = P[3][1], x2 = P[6][0], z2 = P[6][2], y2 = P[6][1], x3 = P[9][0], z3 = P[9][2], y3 = P[9][1];
        double det = x1 * (z2 - z3) - z1 * (x2 - x3) + (x2 * z3 - x3 * z2);
        if (det > 1.0 || det < -1.0) {
            double a = (y1 * (z2 - z3) - z1 * (y2 - y3) + (y2 * z3 - y3 * z2)) / det;
            double b = (x1 * (y2 - y3) - y1 * (x2 - x3) + (x2 * y3 - x3 * y2)) / det;
            double c = y1 - a * x1 - b * z1;
            double y = a * P[11][0] + b * P[11][2] + c;
            P[11][1] = (y > y3 + 500.0 || y < y3 - 500.0) ? P[9][1] : (int32_t)(y >= 0 ? y + 0.5 : y - 0.5);
        } else P[11][1] = P[9][1];
    }
    int16_t R[9];
    for (int k = 0; k < 9; k++) R[k] = (int16_t)psx_mod_read_half(0x800BBE84u + 2u * (uint32_t)k);
    C891V C[12];
    int nearv = 0;
    for (int k = 0; k < 12; k++) {
        C[k].x = c891_cam(R, 0, P[k][0], P[k][1], P[k][2]); C[k].y = c891_cam(R, 1, P[k][0], P[k][1], P[k][2]);
        C[k].z = c891_cam(R, 2, P[k][0], P[k][1], P[k][2]); C[k].c = 0.f;
        if (C[k].z < 1001.f) nearv = 1;
    }
    int32_t camx = (int32_t)psx_mod_read_word(0x8008A8F0u), camy = (int32_t)psx_mod_read_word(0x8008A8F4u), camz = (int32_t)psx_mod_read_word(0x8008A8F8u);
    if (c913_on()) {                                     /* C913 (#418) */
        int32_t cam[3] = { camx, camy, camz }; float wy[12];
        for (int k = 0; k < 12; k++) wy[k] = (float)P[k][1];
        if (c913_draw(cpu, C, wy, R, cam, nearv) || !c891_on()) return;
        if (!nearv) return;
    }
    C891W W[3];
    int nw = c891_cars(W, 3, R, camx, camy, camz);
    if (!nearv && !nw) return;                           /* Driver 1's own whole G4s */
    uint32_t db = psx_mod_read_word(0x80097530u), ptr = psx_mod_read_word(db), otb = psx_mod_read_word(db + 4u), start = psx_mod_read_word(db + 8u);
    uint32_t phys = start & 0x1FFFFFFFu, bsz = (phys == 0xD8600u || phys == 0xF6600u) ? 0x1E000u : 0x50000u;
    uint32_t limit = start + bsz - 0x1000u;
    if (ptr < start || ptr + 0x3000u > limit) return;    /* buffer nearly full: the guest draws it */
    uint8_t b60 = psx_mod_read_byte(0x80097460u), b58 = psx_mod_read_byte(0x80097458u);
    int32_t word = (int32_t)psx_mod_read_word(0x80097480u);
    float H = (float)(cpu->gte_ctrl[26] & 0xFFFFu), ofx = (float)(int32_t)cpu->gte_ctrl[24] / 65536.f, ofy = (float)(int32_t)cpu->gte_ctrl[25] / 65536.f;
    uint32_t gd[32], gc[32]; memcpy(gd, cpu->gte_data, sizeof gd); memcpy(gc, cpu->gte_ctrl, sizeof gc);
    uint64_t ts = cpu->gte_ts_done;
    cpu->gte_ctrl[0] = 0x1000u; cpu->gte_ctrl[1] = 0u; cpu->gte_ctrl[2] = 0x1000u; cpu->gte_ctrl[3] = 0u; cpu->gte_ctrl[4] = 0x1000u;
    cpu->gte_ctrl[5] = cpu->gte_ctrl[6] = cpu->gte_ctrl[7] = 0u;
    int pg = pgxp_enabled(), tris = 0, deeps = 0;
    for (uint32_t qd = 0; qd < 4u; qd++) {
        uint32_t t = 0x8008A73Cu + 4u * qd;
        uint8_t s0 = psx_mod_read_byte(t), s1 = psx_mod_read_byte(t + 1u), s2 = psx_mod_read_byte(t + 2u), s3 = psx_mod_read_byte(t + 3u);
        uint8_t a[4];
        if ((qd & 1u) == 0u) { a[0] = s1; a[1] = s3; a[2] = s2; a[3] = s0; } else { a[0] = s0; a[1] = s2; a[2] = s3; a[3] = s1; }
        if (a[0] > 11 || a[1] > 11 || a[2] > 11 || a[3] > 11) continue;
        uint32_t col = ((uint32_t)((qd & 2u) ? b58 : b60) * 80u) & 0xFFu;   /* sh b * 80 -> lbu 0x80097484 */
        if (!col) continue;
        C891V poly[28], tmp[28];
        int n = 4;
        for (int k = 0; k < 4; k++) { poly[k] = C[a[k]]; poly[k].c = k == 1 ? (float)col : 0.f; }
        /* near plane, then the guard band (sx = ofx + H x / z within ofx +-500, sy within ofy +-250) */
        c891_cut(poly, n, 0.f, 0.f, 1.f, -300.f, tmp, &n, NULL, NULL);
        c891_cut(tmp, n, -H, 0.f, 500.f, 0.f, poly, &n, NULL, NULL);
        c891_cut(poly, n, H, 0.f, 500.f, 0.f, tmp, &n, NULL, NULL);
        c891_cut(tmp, n, 0.f, -H, 250.f, 0.f, poly, &n, NULL, NULL);
        c891_cut(poly, n, 0.f, H, 250.f, 0.f, tmp, &n, NULL, NULL);
        if (n < 3) continue;
        static C891P pc[40];
        int np = 1;
        memcpy(pc[0].v, tmp, sizeof(C891V) * (size_t)n); pc[0].n = n; pc[0].deep = 0; pc[0].zf = 0.f;
        for (int c = 0; c < nw; c++) {
            int cur = np;
            for (int i = 0; i < cur && np < 31; i++) {
                if (pc[i].deep) continue;
                C891V in[28], ou[8][28], nxt[28];
                int ni = pc[i].n, no[8], e;
                memcpy(in, pc[i].v, sizeof(C891V) * (size_t)ni);
                for (e = 0; e < W[c].ne; e++) {                  /* inside every hull edge plane (through the camera) */
                    c891_cut(in, ni, W[c].A[e], W[c].B[e], W[c].C[e], 0.f, nxt, &ni, ou[e], &no[e]);
                    if (ni < 3) break;
                    memcpy(in, nxt, sizeof(C891V) * (size_t)ni);
                }
                if (e < W[c].ne) continue;                       /* no part behind this car */
                memcpy(pc[i].v, in, sizeof(C891V) * (size_t)ni); pc[i].n = ni; pc[i].deep = 1; pc[i].zf = W[c].zf;
                for (e = 0; e < W[c].ne; e++)
                    if (no[e] >= 3 && np < 40) { memcpy(pc[np].v, ou[e], sizeof(C891V) * (size_t)no[e]); pc[np].n = no[e]; pc[np].deep = 0; np++; }
            }
        }
        for (int i = 0; i < np; i++) {
            C891P* p = &pc[i];
            float zs = 0.f, cm = 0.f; int f = 0;
            for (int k = 0; k < p->n; k++) { zs += p->v[k].z; if (p->v[k].c > cm) { cm = p->v[k].c; f = k; } }
            if (cm < 1.f) continue;                      /* additive black: nothing to draw */
            int32_t key = (int32_t)(zs / (float)p->n) + word;
            if (p->deep) { int32_t kd = (int32_t)p->zf + 160; if (kd > key) key = kd; deeps++; }
            if (key < 0) key = 0;
            uint32_t idx = (uint32_t)key >> 3;
            if (idx > 4223u) idx = 4223u;
            uint32_t slotp = otb + 4u * idx;
            for (int k = 1; k + 1 < p->n; k++) {
                if (ptr + 60u > limit) break;
                const C891V* v3[3] = { &p->v[f], &p->v[(f + k) % p->n], &p->v[(f + k + 1) % p->n] };
                for (int j = 0; j < 3; j++) {
                    int32_t ix = (int32_t)lrintf(v3[j]->x), iy = (int32_t)lrintf(v3[j]->y), iz = (int32_t)lrintf(v3[j]->z);
                    cpu->gte_data[2 * j] = (uint32_t)(uint16_t)(int16_t)ix | ((uint32_t)(uint16_t)(int16_t)iy << 16);
                    cpu->gte_data[2 * j + 1] = (uint32_t)(uint16_t)(int16_t)iz;
                }
                cpu->gte_ts_done = 0;
                gte_execute(cpu, 0x4A280030u);           /* RTPT */
                for (int j = 0; j < 3; j++) {
                    uint32_t c = (uint32_t)lrintf(v3[j]->c); if (c > 255u) c = 255u;
                    uint32_t cw = c | (c << 8) | (c << 16);
                    psx_mod_write_word(ptr + 4u + 8u * (uint32_t)j, j == 0 ? (cw | 0x32000000u) : cw);
                    psx_mod_write_word(ptr + 8u + 8u * (uint32_t)j, cpu->gte_data[12 + j]);
                    if (pg) pgxp_store_gte_reg(ptr + 8u + 8u * (uint32_t)j, (uint8_t)(12 + j));
                }
                uint32_t link = psx_mod_read_word(slotp);
                psx_mod_write_word(ptr, (6u << 24) | (link & 0xFFFFFFu));
                psx_mod_write_word(slotp, (link & 0xFF000000u) | (ptr & 0xFFFFFFu));
                uint32_t ft = ptr + 28u;                 /* Driver 1's null FT3 (tpage 0x20: additive) */
                psx_mod_write_word(ft + 4u, 0x24000000u);
                psx_mod_write_word(ft + 8u, 0xFFFFFFFFu);
                psx_mod_write_word(ft + 12u, 0u);
                psx_mod_write_word(ft + 16u, 0xFFFFFFFFu);
                psx_mod_write_word(ft + 20u, 0x00200000u);
                psx_mod_write_word(ft + 24u, 0xFFFFFFFFu);
                psx_mod_write_word(ft + 28u, 0u);
                link = psx_mod_read_word(slotp);
                psx_mod_write_word(ft, (7u << 24) | (link & 0xFFFFFFu));
                psx_mod_write_word(slotp, (link & 0xFF000000u) | (ft & 0xFFFFFFu));
                ptr += 60u; tris++;
            }
        }
    }
    memcpy(cpu->gte_data, gd, sizeof gd); memcpy(cpu->gte_ctrl, gc, sizeof gc);
    cpu->gte_ts_done = ts;
    psx_mod_write_word(db, ptr);
    psx_mod_write_byte(0x80097458u, 0u);                 /* the guest's quad loop draws nothing for this pool */
    psx_mod_write_byte(0x80097460u, 0u);
    s_c891_stat[0]++; s_c891_stat[1] += (uint32_t)tris; s_c891_stat[2] += (uint32_t)deeps; s_c891_stat[3] += (uint32_t)nw;
    {   static int lg = -1; static uint32_t nl;
        if (lg < 0) { const char* e = getenv("CHI_C891_LOG"); lg = e && *e == '1'; }
        if (lg && (nl++ & 255u) == 0u)
            fprintf(stdout, "driver.chicago: C891 pools %u tris %u deep %u nearcars %u (this: car %u tris %d deep %d cars %d near %d word %d)\n",
                    (unsigned)s_c891_stat[0], (unsigned)s_c891_stat[1], (unsigned)s_c891_stat[2], (unsigned)s_c891_stat[3],
                    (unsigned)s_beam_car, tris, deeps, nw, nearv, (int)word);
    }
}

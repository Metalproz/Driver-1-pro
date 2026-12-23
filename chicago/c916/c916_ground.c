/* C916 / C916B (Infrastructure #423, 23.12.; user probe 84, Havana: a gap beside the middle kerb, "water tiles on roads showing", "i can
 * see through some ground tiles" in the sunken passage / bunker). Included by driver_chicago_01_surface.c (needs chicago_active).
 *
 * C916 CHI_C916=1 (runtime, default OFF; Driver 2 cities only): the crack along kerbs. C255BIL's 4 x 4 grid of near ground tiles
 * (exe_patches.py c255bil: FUN_80027A4C + caves BSET / BOFF / BROW) rounds its along-row step down, so the edge at corner v2 ends up to
 * 18 units short of the next tile and the water plane below shows through (4-6 pixels beside the camera). Driver 2 halves the edges from
 * their exact corners (REDRIVER2 tile.c makeMesh / drawMesh: VERTEX sums >> 1), so its pieces always end on the corner. Here BSET keeps the
 * whole twist G = (C - D) - (B - A) and 16 x the first step in free frame slots, and BROW adds G there (1/16 units, exact up to 8000 units per edge); the
 * uv words are unchanged. Worst error 18 -> 4 units (300 random quads). The caves run only while C255's gate BIL is 1, and BOFF gives
 * Driver 1's grid: Driver 1 cities do not change. Code words, checked, looked at every frame (a rewind loads other RAM).
 * PS1-native: the same words in the same three caves (exe group c255bil).
 *
 * C916B CHI_C916B=1 (runtime, default OFF; Driver 2 cities only; needs CHI_C481): things under the ground show through it. A near ground
 * piece sorts 176 slots (1400 units of depth) behind its own depth (C344's WP; Driver 2 has the same kind of bias: tile.c 'ot + 133'), an
 * object at its own depth: a wall of the floor BELOW a ramp or street, seen through it, was painted over it. Driver 2 lives with this
 * (its bias does the same), so this goes beyond Driver 2 on the user's word. Per object, points on its polygons are looked at from the
 * camera: where the sight line first goes through a ground tile (the point lies >= C916_DIP under the tile's plane) the object has to
 * sort behind that piece: push lo = bias + (tile depth - point depth) / 8 + margin; where the object stands in front of a tile it may
 * be pushed at most hi. The largest lo replaces C481's slot push if it is larger and lo <= hi, else
 * the object stays as it is. C916_DIP: a house front
 * that only dips a little into the pavement is no lower floor (Chicago: pushing it put it behind the next house). Tiles need no push.
 * Not covered: cars and people on a lower floor (not drawn by world_renderer 0x800307FC). Host-only (M8: the converter can mark the
 * few cell objects that lie under a tile, the push itself is C481's 'add to the OT base'). */
#include <time.h>
#define C916_DIP 150.0
#define C916_BASE 176.0            /* C344's R: slots a road piece sorts behind its depth */
#define C916_MAR 45.0
#define C916_UM 20.0
#define C916_RNG 6000.0
#ifndef C916_STEP
#define C916_STEP 600.0            /* distance of the points on a polygon */
#define C916_GMAX 10
#endif
#define C916_MAXQ 400
#define C916_MAXS 4096
typedef struct { double p[4][3], n[3], k0; uint32_t obj; } C916Q;
static C916Q s_c916_q[C916_MAXQ];
static int s_c916_nq, s_c916_obj = 1;                       /* an object was drawn since the last tile: the next tile starts a new list */
static uint32_t s_c916_fr;
static double s_c916_C[9], s_c916_cp[3], s_c916_h;                 /* camera matrix, eye, screen distance H (zoomed views up to 800) */
static uint32_t s_c916_cnt[4];                              /* objects asked, looked at, pushed; largest push */
static const uint8_t c916_size[32] = { 8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0,
                                       12, 12, 12, 16, 20, 20, 24, 24, 0, 0, 0, 0, 0, 0, 0, 0 };
/* test aid CHI_C916_AB=FILE: its first character, looked at every 8th frame, switches off (bit 0 = C916, bit 1 = C916B, bit 2 = C916C): A/B in one session */
static int c916_ab(void) {
    static const char* f; static int init, v; static uint32_t last = ~0u;
    if (!init) { init = 1; f = getenv("CHI_C916_AB"); }
    if (!f || !*f) return 0;
    uint32_t fr = psx_mod_read_word(0x800970D8u) >> 3;
    if (fr != last) { last = fr; FILE* h = fopen(f, "rb"); if (h) { int c = fgetc(h); v = c >= '0' && c <= '7' ? c - '0' : 0; fclose(h); } }
    return v;
}
static int c916_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C916"); v = e && *e == '1'; } return v; }
static int c916b_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C916B"); v = e && *e == '1'; } return v && !(c916_ab() & 2); }
static int32_t c916_rh(uint32_t a) { return (int16_t)psx_mod_read_half(a); }
/* C916C CHI_C916C=1 (runtime, default OFF; used in c656_tiles.c): the bunker's floors vanished beside the car and the undrawn pixels piled up
 * to white (snaps 184250 / 184253 / 184339). C656 took an instanced tile's corners from the SOURCE model's table entry; while C604 hides
 * the city (c604_deep) that entry is its empty model, whose corners made the floor (C604L.._179, instance of 41) a back face: every
 * piece was dropped. The loader has already put the source's corner pointer into the tile's own header, which is what the game draws
 * with: use that whenever it points into memory. */
static int c916_own(uint32_t v) { v &= 0x1FFFFFFFu; return (v >= 0x10000u && v < 0x200000u) || (v >= 0x1F000000u && v < 0x1F090000u); }
static int c916c_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C916C"); v = e && *e == '1'; } return v && !(c916_ab() & 4); }
/* the model behind a cell object: vertex / polygon pointers, counts, yaw matrix, position; 0 = none */
typedef struct { uint32_t vptr, pptr, np, nv, model; double Y[9], pos[3]; } C916M;
static int c916_model(uint32_t obj, C916M* m) {
    uint32_t w3 = psx_mod_read_word(obj + 12u), yang = (w3 >> 8) & 63u;
    m->model = w3 >> 16;
    uint32_t mp = psx_mod_read_word(0x80115600u + 4u * m->model);
    if (!(mp & 0x1FFFFFFFu)) return 0;
    uint32_t nvp = psx_mod_read_word(mp + 0x0Cu);
    m->np = nvp >> 16; m->vptr = psx_mod_read_word(mp + 0x10u); m->pptr = psx_mod_read_word(mp + 0x14u);
    int32_t inst = c916_rh(mp + 4u);
    if (inst >= 0 && (uint32_t)inst != m->model && !c916_own(m->vptr)) {
        uint32_t sp = psx_mod_read_word(0x80115600u + 4u * (uint32_t)inst);
        if (sp & 0x1FFFFFFFu) { m->vptr = psx_mod_read_word(sp + 0x10u); nvp = psx_mod_read_word(sp + 0x0Cu); }
    }
    m->nv = nvp & 0xFFFFu;
    if (!m->np || m->np > 256u || !m->nv || m->nv > 256u) return 0;
    for (uint32_t k = 0; k < 9u; k++) m->Y[k] = c916_rh(0x800A6E8Cu + 32u * yang + 2u * k) / 4096.0;
    for (uint32_t k = 0; k < 3u; k++) m->pos[k] = (int32_t)psx_mod_read_word(obj + 4u * k);
    return 1;
}
static void c916_vert(const C916M* m, uint32_t i, double o[3]) {
    double v[3];
    for (uint32_t k = 0; k < 3u; k++) v[k] = c916_rh(m->vptr + 8u * i + 2u * k);
    for (int r = 0; r < 3; r++) o[r] = m->pos[r] + m->Y[3 * r] * v[0] + m->Y[3 * r + 1] * v[1] + m->Y[3 * r + 2] * v[2];
}
/* the next polygon record: corners -> vi, returns 4 / 3 (0 = unknown record) */
static int c916_poly(uint32_t* q, uint32_t vi[4]) {
    uint32_t t = psx_mod_read_word(*q) & 31u;
    if (!c916_size[t]) return 0;
    uint32_t vo = (t == 8u || t == 9u) ? 1u : 4u;
    for (uint32_t k = 0; k < 4u; k++) vi[k] = psx_mod_read_byte(*q + vo + k);
    *q += c916_size[t];
    return (t == 9u || t == 11u || t == 17u || t == 19u || t == 21u || t == 23u) ? 4 : 3;
}
/* test aid CHI_C916_LOG=1: once per 60 drawn frames the host time of C916B and its counters */
static uint64_t s_c916_ns; static uint32_t s_c916_lf;
static uint64_t c916_now(void) {
    static int lg = -1; struct timespec ts;
    if (lg < 0) { const char* e = getenv("CHI_C916_LOG"); lg = e && *e == '1'; }
    if (!lg) return 0;
    timespec_get(&ts, TIME_UTC);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}
static void c916_lap(uint64_t t0) {
    if (!t0) return;
    s_c916_ns += c916_now() - t0;
    if (s_c916_fr - s_c916_lf < 60u) return;
    fprintf(stdout, "driver.chicago: C916B %u frames: %.1f us/frame | objects %u looked at %u pushed %u, largest push %u, ground quads %d\n", (unsigned)(s_c916_fr - s_c916_lf),
            s_c916_ns / 1000.0 / (s_c916_fr - s_c916_lf), (unsigned)s_c916_cnt[0], (unsigned)s_c916_cnt[1], (unsigned)s_c916_cnt[2], (unsigned)s_c916_cnt[3], s_c916_nq);
    fflush(stdout);
    s_c916_lf = s_c916_fr; s_c916_ns = 0; memset(s_c916_cnt, 0, sizeof s_c916_cnt);
}
/* a ground tile is drawn (0x80026794 / 0x8002680C inside FUN_8002726C): keep its up-facing quads near the camera */
static void c916_tile(uint32_t obj) {
    uint32_t fr = psx_mod_read_word(0x8009707Cu);
    if (s_c916_obj || fr != s_c916_fr) {
        s_c916_obj = 0; s_c916_fr = fr; s_c916_nq = 0;
        for (uint32_t k = 0; k < 9u; k++) s_c916_C[k] = c916_rh(0x800BBE84u + 2u * k) / 4096.0;
        for (uint32_t k = 0; k < 3u; k++) s_c916_cp[k] = (int32_t)psx_mod_read_word(0x8008A8F0u + 4u * k);
        s_c916_h = (int32_t)psx_mod_read_word(0x800970E4u);
        if (!(s_c916_h >= 64.0 && s_c916_h <= 4096.0)) s_c916_h = 256.0;
    }
    const double *C = s_c916_C, *cp = s_c916_cp;
    if (fabs((int32_t)psx_mod_read_word(obj) - cp[0]) > C916_RNG + 6000.0 || fabs((int32_t)psx_mod_read_word(obj + 8u) - cp[2]) > C916_RNG + 6000.0) return;
    C916M m;
    if (!c916_model(obj, &m)) return;
    if (psx_mod_read_word(psx_mod_read_word(0x80115600u + 4u * m.model)) & 0x40000000u) return;      /* the water plane hides nothing */
    uint32_t q = m.pptr, vi[4];
    for (uint32_t i = 0; i < m.np && s_c916_nq < C916_MAXQ; i++) {
        int nc = c916_poly(&q, vi);
        if (!nc) return;
        if (nc != 4 || vi[0] >= m.nv || vi[1] >= m.nv || vi[2] >= m.nv || vi[3] >= m.nv) continue;
        C916Q* Q = &s_c916_q[s_c916_nq];
        double x0 = 1e18, z0 = 1e18, zf = -1e18;
        for (int k = 0; k < 4; k++) {
            c916_vert(&m, vi[k], Q->p[k]);
            double dx = Q->p[k][0] - cp[0], dy = Q->p[k][1] - cp[1], dz = Q->p[k][2] - cp[2], zc = C[6] * dx + C[7] * dy + C[8] * dz;
            if (fabs(dx) < x0) x0 = fabs(dx);
            if (fabs(dz) < z0) z0 = fabs(dz);
            if (zc > zf) zf = zc;
        }
        if (x0 > C916_RNG || z0 > C916_RNG || zf < 0.0) continue;
        double a[3], b[3], *n = Q->n;
        for (int k = 0; k < 3; k++) { a[k] = Q->p[1][k] - Q->p[0][k]; b[k] = Q->p[2][k] - Q->p[0][k]; }
        n[0] = a[1] * b[2] - a[2] * b[1]; n[1] = a[2] * b[0] - a[0] * b[2]; n[2] = a[0] * b[1] - a[1] * b[0];
        double l = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (l < 1.0 || fabs(n[1]) < 0.3 * l) continue;
        if (n[1] > 0.0) l = -l;                                                  /* up = -y */
        for (int k = 0; k < 3; k++) n[k] /= l;
        Q->k0 = 0.0;
        for (int k = 0; k < 3; k++) Q->k0 += (Q->p[0][k] - cp[k]) * n[k];
        if (Q->k0 >= -8.0) continue;                                             /* seen from below / edge-on: hides nothing */
        Q->obj = obj;
        s_c916_nq++;
    }
}
static int c916_inside(const C916Q* Q, double x, double z) {
    int p = 0, g = 0;
    for (int k = 0; k < 4; k++) {
        const double *a = Q->p[k], *b = Q->p[(k + 1) & 3];
        double c = (b[0] - a[0]) * (z - a[2]) - (b[2] - a[2]) * (x - a[0]);
        if (c > 0.0) p = 1; else if (c < 0.0) g = 1;
    }
    return !(p && g);
}
static double c916_dist(const double a[3], const double b[3]) {
    return sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}
/* a world object is drawn: how many OT slots it has to go back so that no ground tile in front of it is painted over */
static int c916_push(uint32_t obj) {
    s_c916_obj = 1;
    if (!s_c916_nq || psx_mod_read_word(0x8009707Cu) != s_c916_fr) return 0;
    s_c916_cnt[0]++;
    const double *C = s_c916_C, *cp = s_c916_cp;
    C916M m;
    if (!c916_model(obj, &m)) return 0;
    static double V[256][3];
    double bx0 = 1e18, bx1 = -1e18, bz0 = 1e18, bz1 = -1e18, by1 = -1e18;
    /* the cheap test first: the model's lowest vertex against the highest tile corner (nearly every object ends here) */
    for (uint32_t i = 0; i < m.nv; i++) { double y = m.pos[1] + c916_rh(m.vptr + 8u * i + 2u); if (y > by1) by1 = y; }
    static uint8_t near_[C916_MAXQ];
    int any = 0;
    for (int j = 0; j < s_c916_nq; j++) {
        const C916Q* Q = &s_c916_q[j];
        double t0 = Q->p[0][1];
        for (int k = 1; k < 4; k++) if (Q->p[k][1] < t0) t0 = Q->p[k][1];
        near_[j] = by1 > t0 + C916_DIP;
        any |= near_[j];
    }
    if (!any) return 0;
    for (uint32_t i = 0; i < m.nv; i++) {
        c916_vert(&m, i, V[i]);
        if (V[i][0] < bx0) bx0 = V[i][0];
        if (V[i][0] > bx1) bx1 = V[i][0];
        if (V[i][2] < bz0) bz0 = V[i][2];
        if (V[i][2] > bz1) bz1 = V[i][2];
    }
    /* a tile can hide the object only if a vertex lies under its plane and the tile lies between the camera and the object's box */
    double ux0 = bx0 < cp[0] ? bx0 : cp[0], ux1 = bx1 > cp[0] ? bx1 : cp[0], uz0 = bz0 < cp[2] ? bz0 : cp[2], uz1 = bz1 > cp[2] ? bz1 : cp[2];
    any = 0;
    for (int j = 0; j < s_c916_nq; j++) {
        if (!near_[j]) continue;
        const C916Q* Q = &s_c916_q[j];
        double x0 = 1e18, x1 = -1e18, z0 = 1e18, z1 = -1e18; int dip = 0;
        for (int k = 0; k < 4; k++) {
            if (Q->p[k][0] < x0) x0 = Q->p[k][0];
            if (Q->p[k][0] > x1) x1 = Q->p[k][0];
            if (Q->p[k][2] < z0) z0 = Q->p[k][2];
            if (Q->p[k][2] > z1) z1 = Q->p[k][2];
        }
        near_[j] = 0;
        if (Q->obj == obj || x1 < ux0 || x0 > ux1 || z1 < uz0 || z0 > uz1) continue;
        for (uint32_t i = 0; i < m.nv && !dip; i++)
            dip = (V[i][0] - Q->p[0][0]) * Q->n[0] + (V[i][1] - Q->p[0][1]) * Q->n[1] + (V[i][2] - Q->p[0][2]) * Q->n[2] < -C916_DIP;
        near_[j] = (uint8_t)dip;
        any |= dip;
    }
    if (!any) return 0;
    s_c916_cnt[1]++;
    static double S[C916_MAXS][4];                               /* the points: camera -> point, depth */
    int ns = 0; double lo = 0.0, hi = 1e9;
    uint32_t q = m.pptr, vi[4];
    for (uint32_t i = 0; i < m.np && i < 24u; i++) {
        int nc = c916_poly(&q, vi);
        if (!nc) break;
        if (vi[0] >= m.nv || vi[1] >= m.nv || vi[2] >= m.nv || (nc == 4 && vi[3] >= m.nv)) continue;
        const double *A = V[vi[0]], *B = V[vi[1]], *D = V[vi[2]], *E = nc == 4 ? V[vi[3]] : D;
        double la = c916_dist(A, B), lb = c916_dist(B, D);
        if (nc == 4) { double q1 = c916_dist(D, E), q2 = c916_dist(E, A); if (q1 > la) la = q1; if (q2 > lb) lb = q2; }
        int na = (int)(la / C916_STEP) + 2, nb = (int)(lb / C916_STEP) + 2;
        na = na < 3 ? 3 : na > C916_GMAX ? C916_GMAX : na; nb = nb < 3 ? 3 : nb > C916_GMAX ? C916_GMAX : nb;
        for (int ia = 0; ia < na; ia++) for (int ib = 0; ib < nb; ib++) {
            double a = 0.02 + 0.96 * ia / (na - 1), b = 0.02 + 0.96 * ib / (nb - 1), d[3];
            for (int k = 0; k < 3; k++)
                d[k] = (nc == 4 ? A[k] * (1 - a) * (1 - b) + B[k] * a * (1 - b) + D[k] * a * b + E[k] * (1 - a) * b
                                : A[k] * (1 - a) + (B[k] * (1 - b) + D[k] * b) * a) - cp[k];
            double z = C[6] * d[0] + C[7] * d[1] + C[8] * d[2];
            if (z <= 30.0 || fabs(C[0] * d[0] + C[1] * d[1] + C[2] * d[2]) * s_c916_h > z * 340.0 ||
                fabs(C[3] * d[0] + C[4] * d[1] + C[5] * d[2]) * s_c916_h > z * 140.0) continue;      /* off the screen */
            if (ns < C916_MAXS) { S[ns][0] = d[0]; S[ns][1] = d[1]; S[ns][2] = d[2]; S[ns][3] = z; ns++; }
        }
    }
    for (int pass = 0; pass < 2; pass++) {
        for (int j = 0; j < s_c916_nq; j++) {
            if (!pass && !near_[j]) continue;
            const C916Q* Q = &s_c916_q[j];
            if (Q->obj == obj) continue;
            for (int i = 0; i < ns; i++) {
                double den = S[i][0] * Q->n[0] + S[i][1] * Q->n[1] + S[i][2] * Q->n[2];
                if (den >= -1e-6) continue;
                double h = den - Q->k0;                              /* the point's height over the tile's plane */
                if (pass ? h <= 8.0 : h >= -C916_DIP) continue;
                double t = Q->k0 / den, zq = S[i][3] * t, v = C916_BASE + (zq - S[i][3]) / 8.0;
                if (pass ? v - C916_UM >= hi : (v + C916_MAR <= lo || zq <= 30.0)) continue;
                if (!c916_inside(Q, cp[0] + S[i][0] * t, cp[2] + S[i][2] * t)) continue;
                if (pass) hi = v - C916_UM; else lo = v + C916_MAR;
            }
            if (pass && hi < lo) return 0;                          /* it stands in front of another tile: stays as it is */
        }
        if (lo <= 0.0) return 0;
    }
    s_c916_cnt[2]++;
    if ((uint32_t)lo > s_c916_cnt[3]) s_c916_cnt[3] = (uint32_t)lo;
    return (int)lo;
}

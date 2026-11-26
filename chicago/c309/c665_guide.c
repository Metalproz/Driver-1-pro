/* C665 (Infrastructure #226): offline contact search for the rebuilt Driver 2 attract demos (c665_demo.c k_c665_pert) -
 * reconstructs the PS1 path of ATTRACT.40N from its own PLAYBACKCAMERA records (Driver 2 AutoDirect puts every tripod on the
 * recorded path; in-car records sit on the car) with the smallest yaw / speed nudges at the recorded driver's car contacts.
 * Build (Git Bash): clang -O2 -I../u2 -o c665_guide.exe c665_guide.c ../u2/u2_carsim.c
 * Run:   c665_guide.exe <disc>/SLUS_008.42 chicago/work chicago|havana ATTRACT.40N [wetness 7000 for 401]
 *        (env BACK=2 for 401 / 403, LIMI=5000 LIMT=6500 for 403; the world as in work/: the level-100 LORRY is off the demo
 *        routes - the in-game build gives the same checkpoints / end point with CHI_C456 on)
 * prints RESULT f:dy:slow ... = one row of the table. Disc-derived inputs only via chicago/work (never git). */
#include "u2_carsim.h"
#include "u2_simworld.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
static uint8_t* load(const char* path, long* n) { FILE* f = fopen(path, "rb"); if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(2); }
    fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET); uint8_t* b = (uint8_t*)malloc(*n + 16); fread(b, 1, *n, f); fclose(f); return b; }
static int16_t g_rcossin[8192], g_ratan[1025];
static U2WCtx g_w; static int32_t g_smash_ids[256], g_smash_n; static int32_t rots[16]; static int chi;
extern void (*u2sim_dbg)(const U2SimCar* cp, const U2Box* b, int strike);
static int g_hits, g_hitf;
static void dbg(const U2SimCar* cp, const U2Box* b, int strike) { (void)b; if (strike > 20000 && cp->frames > g_hitf + 8) { g_hits++; g_hitf = cp->frames; } }
static U2Cos cos_; static const uint8_t* recs; static int32_t nrec, sx, sy, sz, srot, model, rend; static U2SimWorld w;
typedef struct { int f, dy, slow; } Pert;     /* slow: velocity x slow / 16 */
typedef struct { int fc, end, kind; int32_t x, z; } Cp;   /* kind 1 tripod, 2 in-car */
static Cp CP[64]; static int ncp;
static int32_t PX[4000], PZ[4000];
typedef struct { int ok, stall, hits; int64_t dsum; } Res;
static double cpdist(int c, int nf) {
    double best = 1e18;
    for (int f = CP[c].fc + 1; f <= CP[c].end && f <= nf; f++) { double dx = PX[f] - CP[c].x, dz = PZ[f] - CP[c].z, d = dx * dx + dz * dz; if (d < best) best = d; }
    return sqrt(best);
}
static Res run(const Pert* p, int np, int nf, int ncheck) {
    static U2SimCar car; g_smash_n = 0; g_hits = 0; g_hitf = -99;
    u2sim_init(&car, &cos_, model, sx, sy, sz, srot, &w);
    U2Stream st = { recs, nrec, 0 };
    Res r = { 0, 0, 0, 0 }; int run_ = 0; int32_t lx = car.where.t[0], lz = car.where.t[2];
    PX[0] = lx; PZ[0] = lz;
    for (int f = 0; f < nf; f++) {
        for (int i = 0; i < np; i++) if (p[i].f == f) {
            car.angularVelocity[1] += p[i].dy * 0x4000;
            if (p[i].slow != 16) { car.linearVelocity[0] = car.linearVelocity[0] / 16 * p[i].slow; car.linearVelocity[2] = car.linearVelocity[2] / 16 * p[i].slow; }
        }
        if (chi) u2w_bridge_rots(&g_w, f, rots);
        u2sim_step(&car, &st, &w); u2sim_effects(&car);
        int32_t dx = car.where.t[0] - lx, dz = car.where.t[2] - lz; lx = car.where.t[0]; lz = car.where.t[2];
        PX[f + 1] = lx; PZ[f + 1] = lz;
        int stl = (dx * dx + dz * dz < 16) && car.thrust != 0;
        if (stl) { run_++; if (run_ == 12) r.stall += 12; else if (run_ > 12) r.stall++; } else run_ = 0;
        if (car.where.t[1] > 4000 || car.where.t[1] < -1000) { r.stall += 5000; for (int g = f + 2; g <= nf; g++) { PX[g] = 1 << 28; PZ[g] = 1 << 28; } break; }
    }
    r.hits = g_hits;
    for (int c = 0; c < ncheck && c < ncp; c++) {
        double best = cpdist(c, nf);
        double lim = CP[c].kind == 2 ? (getenv("LIMI") ? atoi(getenv("LIMI")) : 4000) : (getenv("LIMT") ? atoi(getenv("LIMT")) : 5000);
        r.dsum += (int64_t)(best < 20000 ? best : 20000);
        if (best <= lim && r.ok == c) r.ok = c + 1;
    }
    return r;
}
int main(int argc, char** argv) {
    long n; char path[1024];
    uint8_t* exe = load(argv[1], &n);
    memcpy(g_rcossin, exe + 0x800 + (0x8008EAA8 - 0x80010000), sizeof g_rcossin); memcpy(g_ratan, exe + 0x800 + (0x80092AA8 - 0x80010000), sizeof g_ratan);
    g_w.rcossin = g_rcossin; g_w.ratan = g_ratan; g_w.smash_ids = g_smash_ids; g_w.smash_n = &g_smash_n; g_w.smash_max = 256;
    snprintf(path, sizeof path, "%s/u2_d2sf_%s.bin", argv[2], argv[3]); { uint8_t* sf = load(path, &n); if (!u2w_surface_init(&g_w, sf, n)) return 3; }
    snprintf(path, sizeof path, "%s/u2_world_%s.bin", argv[2], argv[3]); { uint8_t* wb = load(path, &n); if (!u2w_world_init(&g_w, wb, n)) return 3; }
    snprintf(path, sizeof path, "%s/u2_%s.lcf", argv[2], argv[3]); uint8_t* lcf = load(path, &n);
    uint8_t* b = load(argv[4], &n);
    chi = !strcmp(argv[3], "chicago"); g_w.bridges = chi; g_w.ev_rot = rots;
    int p = 284; model = b[p + 1]; srot = (uint16_t)u2w_le16(b + p + 6); sx = u2w_le32(b + p + 8); sy = u2w_le32(b + p + 12); sz = u2w_le32(b + p + 16);
    int32_t ssz = u2w_le32(b + p + 48); nrec = ssz / 3; recs = b + p + 56;
    p += 56 + ((ssz + 3) & ~3); rend = u2w_le32(b + p); p += 20 + 600;
    typedef struct { int fc, view, car; int32_t x, z; } Rec;
    Rec R[60]; int nr = 0;
    for (int i = 0; i < 60; i++) { const uint8_t* c = b + p + 36 * i; int fc = u2w_le32(c + 20);
        if (fc < 0 || fc >= 100000 || (i > 0 && fc == 0)) continue;
        R[nr].fc = fc; R[nr].view = c[32]; R[nr].car = u2w_le16(c + 18); R[nr].x = u2w_le32(c); R[nr].z = u2w_le32(c + 8); nr++; }
    for (int i = 0; i < nr; i++) for (int j = i + 1; j < nr; j++) if (R[j].fc < R[i].fc) { Rec t = R[i]; R[i] = R[j]; R[j] = t; }
    for (int i = 0; i < nr; i++) {
        int v = R[i].view & 7; if (R[i].car != 0 || !(v == 1 || v == 5 || v == 2)) continue;
        CP[ncp].fc = R[i].fc; CP[ncp].end = i + 1 < nr ? R[i + 1].fc : rend; CP[ncp].kind = v == 2 ? 2 : 1; CP[ncp].x = R[i].x; CP[ncp].z = R[i].z;
        if (v == 2) CP[ncp].end = CP[ncp].fc + 2;
        ncp++;
    }
    memcpy(&cos_, lcf + u2w_le32(lcf + 4 * model), sizeof cos_);
    u2w_bind(&g_w, &w, 1); w.wetness = argc > 5 ? atoi(argv[5]) : 0;
    u2sim_dbg = dbg;
    Pert P[16]; int np = 0;
    const char* step = getenv("FSTEP"); int fstep = step ? atoi(step) : 4;
    Res r = run(P, np, rend, ncp);
    printf("base: checkpoints ok %d of %d, stall %d hits %d\n", r.ok, ncp, r.stall, r.hits);
    int lastok = r.ok;
    for (int it = 0; it < 12 && r.ok < ncp && np < 16; it++) {
        int j = r.ok;
        int back = getenv("BACK") ? atoi(getenv("BACK")) : 1; int lo = j >= back ? CP[j - back].fc : 30; if (np && P[np - 1].f + 1 > lo) lo = P[np - 1].f + 1;
        int hi = CP[j].end; if (hi > rend) hi = rend;
        int horizon = (j + 2 < ncp ? CP[j + 2].end : rend); if (horizon > rend) horizon = rend;
        int bf = -1, bdy = 0, bsl = 16; double bsc = 1e30;
        for (int F = lo; F < hi; F += fstep) for (int sl = 16; sl >= 6; sl -= 5) for (int dy = -32; dy <= 32; dy += (dy > -8 && dy < 8) ? 1 : 2) {
            if (!dy && sl == 16) continue;
            P[np].f = F; P[np].dy = dy; P[np].slow = sl;
            Res q = run(P, np + 1, horizon, j + 3 < ncp ? j + 3 : ncp);
            if (q.ok <= j) continue;
            double sc = -q.ok * 1e9 + (double)q.dsum + q.stall * 200.0 + q.hits * 3000.0 + abs(dy) * 50.0 + (16 - sl) * 300.0;
            if (sc < bsc) { bsc = sc; bf = F; bdy = dy; bsl = sl; }
        }
        if (bf < 0) { printf("iter %d: checkpoint %d (fc %d) not reachable - stop\n", it, j, CP[j].fc); break; }
        P[np].f = bf; P[np].dy = bdy; P[np].slow = bsl; np++;
        r = run(P, np, rend, ncp);
        printf("iter %d: pert f%d dy %d slow %d/16 -> ok %d of %d (stall %d hits %d)\n", it, bf, bdy, bsl, r.ok, ncp, r.stall, r.hits);
        if (r.ok <= lastok) { np--; r = run(P, np, rend, ncp); printf("  (no gain over the whole run: dropped)\n"); break; }
        lastok = r.ok;
    }
    r = run(P, np, rend, ncp);
    printf("checkpoints:");
    for (int c = 0; c < ncp; c++) printf(" %d:%s%d", CP[c].fc, CP[c].kind == 2 ? "i" : "t", (int)cpdist(c, rend));
    printf("\nRESULT"); for (int i = 0; i < np; i++) printf(" %d:%d:%d", P[i].f, P[i].dy, P[i].slow);
    printf(" | ok %d of %d stall %d hits %d\n", r.ok, ncp, r.stall, r.hits);
    return 0;
}

/* C268 U2 (Infrastructure #78): offline harness for the stream-car sim core (u2_carsim.c) - the plan's 3.2 regression
 * oracle: runs Driver 2's chase / cutscene pad streams through Driver 2's car physics over Driver 2's own world (surface +
 * collision boxes from the user's disc, devtools/u2/simdata.py) and prints where each stream car goes.
 *
 *   u2_simtest EXE WORK CITY CUT SUB [STREAM] [-trace N]
 *     EXE  = Driver 1's exe (libgte rcossin_tbl 0x8008EAA8 / ratan_tbl 0x80092AA8, the same library Driver 2 links)
 *     WORK = chicago/work (u2_d2sf_<city>.bin, u2_world_<city>.bin, u2_<city>.lcf, u2_cut<CUT>.R, u2_missions.blk)
 *   prints: start, every N frames (x, y, z, direction, speed), the end; 'END x z frames' as the last line.
 *   #79: -dump FILE = every frame's state in the REDRIVER2 trace format (devtest/infra79_r2 compare tools), -nobox, -hits,
 *   -wet N (wetness). */
#include "u2_carsim.h"
#include "u2_simworld.h"   /* #79: the world callbacks shared with the plugin */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static uint8_t* load(const char* path, long* n) {
    FILE* f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(2); }
    fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t* b = (uint8_t*)malloc(*n + 16); fread(b, 1, *n, f); fclose(f);
    return b;
}
static int32_t le32(const uint8_t* p) { return u2w_le32(p); }
static int32_t le16(const uint8_t* p) { return u2w_le16(p); }
static int16_t g_rcossin[8192], g_ratan[1025];
static U2WCtx g_w;
static int32_t g_smash_ids[256], g_smash_n;

static void dump_car(FILE* dumpf, const U2SimCar* c, int f, int model) {   /* #79: REDRIVER2 trace format */
                    fprintf(dumpf, "F %d c 1 ct 7 m %d wet 0 w %d %d %d dir %d pos %d %d %d q %d %d %d %d lv %d %d %d av %d %d %d ws %d sp %d rv %d g %d cg %d ab %d th %d wa %d hb %d wsp %d lp %d fv %d rvl %d acc %d %d %d aacc %d %d %d wh",
                            f, model, c->where.t[0], c->where.t[1], c->where.t[2], c->direction, c->fposition[0], c->fposition[1], c->fposition[2],
                            c->orientation[0], c->orientation[1], c->orientation[2], c->orientation[3], c->linearVelocity[0], c->linearVelocity[1],
                            c->linearVelocity[2], c->angularVelocity[0], c->angularVelocity[1], c->angularVelocity[2], c->wheel_speed, c->speed,
                            c->revs, c->gear, c->changingGear, c->autoBrake, c->thrust, c->wheel_angle, c->handbrake, c->wheelspin, c->lastPad,
                            c->front_vel, c->rear_vel, c->acc[0], c->acc[1], c->acc[2], c->aacc[0], c->aacc[1], c->aacc[2]);
                    for (int k = 0; k < 4; k++) fprintf(dumpf, " %d,%d,%d,%d", c->wheel[k].susCompression, c->wheel[k].locked, c->wheel[k].onGrass, c->wheel[k].surface);
                    fprintf(dumpf, " hnd %d cf 0\n", c->hndType);
}

extern void (*u2sim_dbg)(const U2SimCar* cp, const U2Box* b, int strike);
static void dbg(const U2SimCar* cp, const U2Box* b, int strike) {
    printf("   hit f%d car (%d, %d) dir %d: box (%d, %d, y %d) %d x %d h %d theta %d flags2 %#x strike %d\n", cp->frames, cp->where.t[0], cp->where.t[2],
           cp->direction & 4095, b->x, b->z, b->y, b->xsize, b->zsize, b->height, b->theta, b->flags2, strike);
}
int main(int argc, char** argv) {
    if (argc < 6) { fprintf(stderr, "usage: u2_simtest EXE WORK CITY CUT SUB [STREAM] [-trace N]\n"); return 2; }
    char path[1024]; long n;
    uint8_t* exe = load(argv[1], &n);
    memcpy(g_rcossin, exe + 0x800 + (0x8008EAA8 - 0x80010000), sizeof g_rcossin);
    memcpy(g_ratan, exe + 0x800 + (0x80092AA8 - 0x80010000), sizeof g_ratan);
    g_w.rcossin = g_rcossin; g_w.ratan = g_ratan; g_w.smash_ids = g_smash_ids; g_w.smash_n = &g_smash_n; g_w.smash_max = 256;
    snprintf(path, sizeof path, "%s/u2_d2sf_%s.bin", argv[2], argv[3]);
    { uint8_t* sf = load(path, &n); if (!u2w_surface_init(&g_w, sf, n)) { fprintf(stderr, "bad d2sf %s\n", path); return 2; } }
    snprintf(path, sizeof path, "%s/u2_world_%s.bin", argv[2], argv[3]);
    { uint8_t* wb = load(path, &n); if (!u2w_world_init(&g_w, wb, n)) { fprintf(stderr, "bad world %s\n", path); return 2; } }
    snprintf(path, sizeof path, "%s/u2_%s.lcf", argv[2], argv[3]); uint8_t* lcf = load(path, &n);
    snprintf(path, sizeof path, "%s/u2_cut%s.R", argv[2], argv[4]); uint8_t* cut = load(path, &n);
    int sub = atoi(argv[5]), sidx = 0, trace = 300;
    if (getenv("SIM_SYNTH")) {   /* #79 measurement aid: SIM_SYNTH=model,x,z,rot,frames = full throttle, no steering, from rest */
        int sm = 0, sx = 0, sz = 0, sr = 0, sf = 600; sscanf(getenv("SIM_SYNTH"), "%d,%d,%d,%d,%d", &sm, &sx, &sz, &sr, &sf);
        static uint8_t recs[3 * 64]; for (int k = 0; k < 64; k++) { recs[3 * k] = 0; recs[3 * k + 1] = 0x40; recs[3 * k + 2] = 255; }
        U2SimWorld w; u2w_bind(&g_w, &w, 0); U2Cos cos; memcpy(&cos, lcf + le32(lcf + 4 * sm), sizeof cos);
        static U2SimCar car; u2sim_init(&car, &cos, sm, sx, 0, sz, sr, &w);
        U2Stream st = { recs, 64, 0 }; int32_t px = sx, pz = sz;
        for (int f = 1; f <= sf; f++) {
            u2sim_step(&car, &st, &w);
            if (f % 30 == 0) { double v = 0; { double dx = car.where.t[0] - px, dz = car.where.t[2] - pz; v = sqrt(dx * dx + dz * dz); } px = car.where.t[0]; pz = car.where.t[2];
                printf("t %2d s pos %d %d speed %.0f D2/s gear %d thrust %d powerRatio %d\n", f / 30, car.where.t[0], car.where.t[2], v, car.gear, car.thrust, cos.powerRatio); }
        }
        return 0;
    }
    int nobox = 0, wet = 0, evc0 = -1; FILE* dumpf = NULL;   /* -evc0 C: Chicago bridges, game frame C at step 0 */
    static int32_t evrot[16]; const char* evfile = NULL;   /* -evfile: a REDRIVER2 trace's E lines (leaf rotations per frame) */
    static int32_t evtab[20000][16]; static uint8_t evhave[20000];
    for (int i = 6; i < argc; i++) { if (!strcmp(argv[i], "-trace") && i + 1 < argc) trace = atoi(argv[++i]); else if (!strcmp(argv[i], "-nobox")) nobox = 1;
        else if (!strcmp(argv[i], "-dump") && i + 1 < argc) dumpf = fopen(argv[++i], "w");   /* #79: per-frame state, REDRIVER2 trace format */ else if (!strcmp(argv[i], "-hits")) u2sim_dbg = dbg; else if (!strcmp(argv[i], "-wet") && i + 1 < argc) wet = atoi(argv[++i]); else if (!strcmp(argv[i], "-evc0") && i + 1 < argc) { evc0 = atoi(argv[++i]); g_w.bridges = !strcmp(argv[3], "chicago"); } else if (!strcmp(argv[i], "-evfile") && i + 1 < argc) evfile = argv[++i];
        else if (!strcmp(argv[i], "-lorry")) u2w_drop_lorry(&g_w, !strcmp(argv[3], "chicago") ? 0 : -1);   /* #161: without the level-100 LORRY (C456 part 9) */
        else sidx = atoi(argv[i]); }
    /* CUTSCENE_HEADER: int, 15 x (u16 offset / 4, u16 size) -> REPLAY_SAVE_HEADER (284 B) + streams (cutscene.c) */
    int off = (uint16_t)le16(cut + 4 + 4 * sub) * 4, size = (uint16_t)le16(cut + 6 + 4 * sub);
    if (off == 0xFFFF * 4 || size == 0) { printf("no sub %d\n", sub); return 1; }
    const uint8_t* b = cut + off;
    int nst = b[7], p = 284;   /* #87: REPLAY_SAVE_HEADER NumReplayStreams (b[8] = NumPlayers: CUT6 sub 0 has 4 streams) */
    for (int k = 0; k < nst; k++) {
        /* STREAM_SOURCE: type, model, palette, controlType, u16 flags, u16 rotation, pos[3], totaldamage, damage[6]; then
         * REPLAY_STREAM_HEADER Size, Length; PADRECORD x Size / 3 */
        int type = b[p], model = b[p + 1];
        int32_t rot = (uint16_t)le16(b + p + 6), x = le32(b + p + 8), y = le32(b + p + 12), z = le32(b + p + 16);
        int32_t sz = le32(b + p + 48), length = le32(b + p + 52);
        if (k == sidx) {
            if (type != 1) { printf("stream %d is not a car (type %d)\n", k, type); return 1; }
            U2SimWorld w; u2w_bind(&g_w, &w, !nobox); w.wetness = wet;
            U2Cos cos; memcpy(&cos, lcf + le32(lcf + 4 * model), sizeof cos);
            if (getenv("SIM_TWISTY")) cos.twistRateY = (int16_t)atoi(getenv("SIM_TWISTY"));   /* experiment aid */
            static U2SimCar car;
            u2sim_init(&car, &cos, model, x, y, z, rot, &w);
            U2Stream st = { b + p + 56, sz / 3, length };
            printf("stream %d: model %d rot %d start (%d, %d, %d) length %d frames, %d pad records\n", k, model, rot, x, y, z, length, st.n);
            int f;
            if (evfile) {
                FILE* ef = fopen(evfile, "r"); char line[1024];
                while (ef && fgets(line, sizeof line, ef)) {
                    if (line[0] != 'E' || line[1] != ' ') continue;
                    char* q = line + 2; int cc = (int)strtol(q, &q, 10);
                    if (cc < 0 || cc >= 20000) continue;
                    for (int k = 0; k < 16; k++) { evtab[cc][k] = (int32_t)strtol(q, &q, 10); if (*q == ',') { q++; strtol(q, &q, 10); } }
                    evhave[cc] = 1;
                }
                if (ef) fclose(ef);
            }
            if (dumpf) dump_car(dumpf, &car, -1, model);
            for (f = 0; f < length + 30; f++) {
                if (evc0 >= 0) {
                    int cc = evc0 + f;
                    if (evfile && cc >= 0 && cc < 20000 && evhave[cc]) memcpy(evrot, evtab[cc], sizeof evrot); else u2w_bridge_rots(&g_w, cc, evrot);
                    g_w.ev_rot = evrot;
                }
                u2sim_step(&car, &st, &w);
                if (dumpf) dump_car(dumpf, &car, f, model);
                u2sim_effects(&car);                      /* #87: CheckCarEffects runs after the trace point */
                if (trace && f % trace == 0)
                    printf("f%5d (%7d, %6d, %7d) dir %4d speed %4d thrust %5d wa %4d rec %d\n", f, car.where.t[0], car.where.t[1], car.where.t[2],
                           car.direction & 4095, car.speed, car.thrust, car.wheel_angle, car.rec);
            }
            printf("END %d %d frames %d\n", car.where.t[0], car.where.t[2], f);
            return 0;
        }
        p += 56 + ((sz + 3) & ~3);
    }
    printf("no stream %d\n", sidx);
    return 1;
}

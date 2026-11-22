/* C268 U1: offline logic tests of the mission core (no game): u2_host_test MISSIONS.BLK [mission]
 * Scenarios for M1 "Surveillance tip off": complete (script order), out of time, wrecked, drowned, retry (reload = clean).
 * Prints one line per scenario + PASS / FAIL; exit code = number of failures. Build: see build.sh. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "u2_core.h"

typedef struct { int cars; int32_t cx[20], cz[20], dmg[20]; int notes_cut, done_log[16], n_done; } Sim;   /* #78: 20 (was 8: M31 ran out at its 9th car; Driver 2 keeps mission cars within its 20) */
static int sim_create(void* u, const int32_t* t, int32_t* x, int32_t* z) {
    Sim* s = (Sim*)u;
    if (s->cars >= 20) return -1;
    int id = s->cars++;
    s->cx[id] = t[T_X]; s->cz[id] = t[T_Z]; s->dmg[id] = 0;
    *x = t[T_X]; *z = t[T_Z];
    return id + 1;                                   /* binding ids start at 1 (Driver 1 car slots) */
}
static int sim_info(void* u, int car, int32_t* x, int32_t* z, int32_t* d) {
    Sim* s = (Sim*)u;
    if (car < 1 || car > s->cars) return 0;
    *x = s->cx[car - 1]; *z = s->cz[car - 1]; *d = s->dmg[car - 1];
    return 1;
}
/* #77 auto mode: every note kind seen (bit per kind, per 'unsupported' sub-kind) */
static unsigned s_note_bits, s_unsup_bits; static char s_note_txt[512];
static void sim_note(void* u, int what, int a, int b) {
    Sim* s = (Sim*)u; (void)b;
    if (what == U2_NOTE_CUTSCENE) s->notes_cut++;
    if (what == U2_NOTE_TARGET_DONE && s->n_done < 16) s->done_log[s->n_done++] = a;
    s_note_bits |= 1u << what;
    if (what == U2_NOTE_UNSUPPORTED) s_unsup_bits |= 1u << b;
    if (what == U2_NOTE_EVENT || what == U2_NOTE_FELONY || what == U2_NOTE_DOORS || what == U2_NOTE_MULTICAR || what == U2_NOTE_CAMERA) {
        static const char* nm[] = { "", "cut", "event", "felony", "doors", "camera", "multicar" };
        size_t n = strlen(s_note_txt);
        if (n < sizeof s_note_txt - 32) snprintf(s_note_txt + n, sizeof s_note_txt - n, "%s%s %d", n ? ", " : "", nm[what], a);
    }
}

static uint8_t* blk; static long blk_n;
static int fails;
static U2State st;

static void msg_trace(U2State* s, int* last, char* out, size_t cap) {
    if (s->msg_off[0] != *last && s->msg_off[0] >= 0) {
        *last = s->msg_off[0];
        size_t n = strlen(out);
        snprintf(out + n, cap - n, "%s'%s'", n ? " > " : "", u2_string(s, s->msg_off[0]));
    }
}
static void check(const char* name, int ok, const char* detail) {
    printf("%-22s %s  %s\n", name, ok ? "PASS" : "FAIL", detail);
    if (!ok) fails++;
}

/* pose player: 0 = at start on foot */
static int32_t s_unit = 3000;   /* #76: CHI_U2_TIMESCALE unit under test */
static int run_m1(int scenario, char* trace, size_t cap, int* frames_out, int* time_left) {
    Sim sim; memset(&sim, 0, sizeof sim);
    U2Env e = { &sim, sim_create, sim_info, sim_note };
    if (!u2_load(&st, (const uint8_t*)blk, (uint32_t)blk_n, 1, s_unit)) return -1;
    int32_t* h = u2_hdr(&st);
    U2Player p; memset(&p, 0, sizeof p);
    p.x = h[H_STARTX]; p.z = h[H_STARTZ]; p.type = 2; p.car = -1;
    int last = -1, f;
    trace[0] = 0;
    for (f = 0; f < 30 * 400 && !st.ended; f++) {
        int32_t* t0 = u2_tgt(&st, 0); int32_t* t2 = u2_tgt(&st, 2); int32_t* t3 = u2_tgt(&st, 3);
        if (scenario == 0 || scenario == 2) {
            if (f == 60 && t0[T_D6] > 0) { p.type = 1; p.car = t0[T_D6]; p.x = t0[T_X]; p.z = t0[T_Z]; }   /* get into car 0 */
            if (f == 200) { p.x = t3[T_X] + 9000; p.z = t3[T_Z]; }                                     /* drive to Jones' area */
            if (scenario == 2 && f == 250) p.damage = 20000;                                          /* wreck */
            if (scenario == 0 && f == 300) { p.type = 2; p.car = -1; p.x = t2[T_X] + 400; p.z = t2[T_Z]; }   /* get out */
            if (scenario == 0 && f == 330 && t2[T_D6] > 0) { p.type = 1; p.car = t2[T_D6]; }          /* into Jones' car */
        }
        if (scenario == 3 && f >= 30) p.in_water = 1;                                                 /* Tanner in deep water */
        u2_frame(&st, &e, &p);
        msg_trace(&st, &last, trace, cap);
    }
    *frames_out = f;
    *time_left = st.timer[0].count / 3000;
    return st.over;
}


/* #77 (C268): the 'ideal player' over every mission (offline objective chain): each frame the player is put on the active
 * target (point: at it, at its height; car: created by coming within 18000, then the target kind's own rule: steal = get
 * in, escape = cops pursue, damage / CnR = the car's damage set to the limit; lose-tail points: no cops), Tanner actions
 * stand 30 frames. Stops at complete / failed / no progress for 60 s. Prints one line per mission (matrix input). */
static void auto_all(int only) {
    static const int ladder[37] = { 1,2,3,4,5,6,7,9,10,11,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,37,38,39,40 };
    for (int li = 0; li < 37; li++) {
        int n = ladder[li];
        if (only && n != only) continue;
        Sim sim; memset(&sim, 0, sizeof sim);
        U2Env e = { &sim, sim_create, sim_info, sim_note };
        s_note_bits = s_unsup_bits = 0; s_note_txt[0] = 0;
        if (!u2_load(&st, (const uint8_t*)blk, (uint32_t)blk_n, n, 3000)) { printf("M%d LOAD FAIL\n", n); continue; }
        int32_t* h = u2_hdr(&st);
        U2Player p; memset(&p, 0, sizeof p);
        p.x = h[H_STARTX]; p.z = h[H_STARTZ]; p.type = (h[H_TYPE] & 2) ? 2 : 1; p.car = p.type == 1 ? 0 : -1;
        char tr[2048]; tr[0] = 0; int last = -1, f, last_change = 0, mask = 0, stuck_t = -1, stuck_kind = 0;
        for (f = 0; f < 30 * 900 && !st.ended; f++) {
            int32_t tx, tz; int kind;
            int tg = u2_active_target(&st, &e, &tx, &tz, &kind);
            /* also chase / proximity / plain cars the HUD does not point at: the first visible, not completed target */
            int vt = -1;
            for (int i = 0; i < U2_MAX_TARGETS; i++) { int32_t* t = u2_tgt(&st, i); if ((t[T_FLAGS] & TF_VISIBLE_P1) && !(t[T_FLAGS] & TF_COMPLETED_P1) && t[T_TYPE] != TGT_EVENT) { if (t[T_TYPE] == TGT_POINT && t[T_D5] < 50) continue; if (t[T_TYPE] == TGT_CAR && (t[T_D10] & 0xF0) == 0x20 && t[T_D9] != 3) continue; vt = i; break; } }
            if (tg < 0) tg = vt;
            /* #78: a Tanner-action point with flag 0x400000 (M21's lock-up door) returns 1 without completing once the
             * action is done (mission.c: 'if (target_flags & 0x400000) return 1'): the ideal player goes on to the next
             * visible target instead of standing there for ever (#77's M21 'STUCK' was this) */
            if (tg >= 0) {
                int32_t* t0_ = u2_tgt(&st, tg);
                if (t0_[T_TYPE] == TGT_POINT && (t0_[T_FLAGS] & 0x400000) && t0_[T_D9] && ((t0_[T_D9] >> 4) & 0xFFF) >= 30) {
                    int nx = -1;
                    for (int i = 0; i < U2_MAX_TARGETS; i++) { int32_t* t = u2_tgt(&st, i); if (i != tg && (t[T_FLAGS] & TF_VISIBLE_P1) && !(t[T_FLAGS] & TF_COMPLETED_P1) && t[T_TYPE] == TGT_POINT && t[T_D5] < 50000) { nx = i; break; } }
                    if (nx >= 0) tg = nx;
                }
            }
            p.cops_in_pursuit = 0;
            if (tg >= 0) {
                int32_t* t = u2_tgt(&st, tg);
                if (t[T_TYPE] == TGT_POINT) {
                    p.x = t[T_X]; p.z = t[T_Z]; p.y = -t[T_D6];
                    if ((t[T_FLAGS] & TF_PT_MUSTCAR) && p.type != 1) { p.type = 1; p.car = 0; }
                } else if (t[T_TYPE] == TGT_CAR) {
                    int slot = t[T_D6];
                    if (slot == -1) { p.x = t[T_X] + 5000; p.z = t[T_Z]; }
                    else if (slot > 0) {
                        int k = t[T_D10] & 0xF0;
                        p.x = t[T_X] + 3000; p.z = t[T_Z];
                        if (k == 0x30) { p.type = 1; p.car = slot; p.x = t[T_X]; }
                        else if (k == 0x40) p.cops_in_pursuit = 1;
                        else if ((k == 0x50 || k == 0) && t[T_D13] > 0 && slot <= 20) sim.dmg[slot - 1] = t[T_D13];
                    }
                }
            }
            int pm = st.done_mask;
            u2_frame(&st, &e, &p);
            msg_trace(&st, &last, tr, sizeof tr);
            if (st.done_mask != pm || st.over) { last_change = f; mask = st.done_mask; }
            if (f - last_change > 30 * 60) { stuck_t = tg; stuck_kind = tg >= 0 ? u2_tgt(&st, tg)[T_TYPE] : 0; break; }
        }
        (void)mask;
        const char* res = st.over == U2_OVER_COMPLETE ? "COMPLETE" : st.over == U2_OVER_FAILED ? "FAILED" : "STUCK";
        printf("M%d %s reason %d f %d stuck T%d(type %d%s) unsup %#x notes %#x [%s] msgs: %s\n", n, res, st.fail_reason, f, stuck_t, stuck_kind,
               stuck_t >= 0 && stuck_kind == TGT_CAR ? (u2_tgt(&st, stuck_t)[T_D9] == 3 ? " chase" : "") : "", s_unsup_bits, s_note_bits, s_note_txt, tr);
    }
}

int main(int argc, char** argv) {
    if (argc < 2) { fprintf(stderr, "usage: u2_host_test MISSIONS.BLK\n"); return 2; }
    FILE* fp = fopen(argv[1], "rb");
    if (!fp) { perror(argv[1]); return 2; }
    fseek(fp, 0, SEEK_END); blk_n = ftell(fp); fseek(fp, 0, SEEK_SET);
    blk = (uint8_t*)malloc((size_t)blk_n);
    if (fread(blk, 1, (size_t)blk_n, fp) != (size_t)blk_n) return 2;
    fclose(fp);
    if (argc >= 3 && !strcmp(argv[2], "auto")) { auto_all(argc >= 4 ? atoi(argv[3]) : 0); return 0; }
    /* every mission header loads */
    int n_ok = 0, n_hdr = 0;
    for (int m = 1; m <= 40; m++) { if (u2_load(&st, blk, (uint32_t)blk_n, m, 3000)) n_ok++; if (m * 4 + 4 <= blk_n && (blk[4*m] | blk[4*m+1] | blk[4*m+2] | blk[4*m+3])) n_hdr++; }
    char d[1024];
    snprintf(d, sizeof d, "%d of %d missions load (state %u bytes)", n_ok, n_hdr, (unsigned)sizeof(U2State));
    check("load all", n_ok == 37 && n_hdr == 37, d);

    char tr[2048]; int fr, tl, r;
    r = run_m1(0, tr, sizeof tr, &fr, &tl);
    snprintf(d, sizeof d, "over %d after %d frames, timer left %d s; %s", r, fr, tl, tr);
    check("M1 complete", r == U2_OVER_COMPLETE && strstr(tr, "Get into a car.") && strstr(tr, "Get to Jones.")
          && strstr(tr, "Get into Jones' car.") && strstr(tr, "Well done"), d);
    r = run_m1(1, tr, sizeof tr, &fr, &tl);
    snprintf(d, sizeof d, "over %d reason %d after %d frames (%.1f s); %s", r, st.fail_reason, fr, fr / 30.0, tr);
    check("M1 fail: time", r == U2_OVER_FAILED && st.fail_reason == U2_FAIL_TIME && strstr(tr, "Too late"), d);
    r = run_m1(2, tr, sizeof tr, &fr, &tl);
    snprintf(d, sizeof d, "over %d reason %d after %d frames; %s", r, st.fail_reason, fr, tr);
    check("M1 fail: wreck", r == U2_OVER_FAILED && st.fail_reason == U2_FAIL_WRECK && strstr(tr, "wrecked"), d);
    r = run_m1(3, tr, sizeof tr, &fr, &tl);
    snprintf(d, sizeof d, "over %d reason %d after %d frames; %s", r, st.fail_reason, fr, tr);
    check("M1 fail: drown", r == U2_OVER_FAILED && st.fail_reason == U2_FAIL_DROWN && strstr(tr, "drowned"), d);
    r = run_m1(0, tr, sizeof tr, &fr, &tl);
    snprintf(d, sizeof d, "reload after failures: over %d after %d frames", r, fr);
    check("M1 retry", r == U2_OVER_COMPLETE, d);
    /* #76 CHI_U2_TIMESCALE 1.32 (unit 3960): the 30 s on-foot window = 39.6 s, the script's +150 s = +198 s */
    s_unit = 3960;
    r = run_m1(1, tr, sizeof tr, &fr, &tl);
    snprintf(d, sizeof d, "x1.32: out of time after %d frames (%.1f s, want ~39.6)", fr, fr / 30.0);
    check("M1 timescale fail", r == U2_OVER_FAILED && st.fail_reason == U2_FAIL_TIME && fr >= 39 * 30 && fr <= 40 * 30 + 70, d);
    r = run_m1(0, tr, sizeof tr, &fr, &tl);
    snprintf(d, sizeof d, "x1.32: complete, timer left %d real s after %d frames", tl, fr);
    check("M1 timescale add", r == U2_OVER_COMPLETE && tl >= 200 && tl <= 240, d);
    s_unit = 3000;
    printf("%s: %d failure(s)\n", fails ? "FAIL" : "PASS", fails);
    return fails;
}

/* C446 (Infrastructure #403, 23.12.): the seven recorded chases our real chase car (C386) could not drive to the end.
 * CHI_C446, runtime, default OFF (0 = nothing here acts). #included by u2_c386.c. No car is ever moved by this file.
 * 1. Smash ring (c446_ring, u2_simworld.h u2w_smash_cb): Driver 2 takes every smashed object out of its cell without a limit
 *    (REDRIVER2 debris.c damage_object: pcop->value = 0xffff; cell.c skips it). Our reference car's list was full after 64: from then on
 *    each fence / bench it smashed stayed solid and threw it off Driver 2's route. The ring keeps the newest 64. Only M38 smashes
 *    more than 64 (133-249 per chase; every other mission <= 62), so no other chase can change.
 *      1 = the M38 chases that were excluded (2 7 8 9 + copies 13 14); 2 = all M38 chases (3 4 5 6 leave the wrong route too).
 * 2. Rows (u2_c446_table.inc) = one window [a, b] of ONE recorded stream (key: mission, stream length, FNV-1a of its pad records;
 *    the byte-identical copies match too, another disc version does not):
 *      cap = highest speed (D1 / frame) in the window, braked for ahead of it as for a bend (throttle);
 *      dx, dz = the driven line moved by that much (D1 world units), eased in / out over `ramp` route frames (steering).
 * PS1 path (M8): guest data + integer maths over the route cache; the ring needs no more RAM than the list. */
typedef struct { int16_t mis; int16_t len; uint32_t fnv; int16_t a, b, ramp, dx, dz, cap, mode; } C446Row;   /* mode 2 = only with CHI_C446=2 */
static const C446Row k_c446[] = {
#include "u2_c446_table.inc"
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }
};
#define C446_MAX 32
static C446Row s_c446[C446_MAX];                             /* the running chase's rows */
static int s_c446_n;
static uint32_t s_c446_fnv;
static int c446_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C446"); v = e && *e && *e != '0'; } return v; }
/* test aid CHI_C446_EDITF=<file> (host only): rows 'a b ramp dx dz cap' for the running chase instead of the table; first line
 * 'gen <n>'; a changed gen rebuilds the route (c386_cache_ok) */
static int s_c446_gen = -1;
static int c446_editf_gen(void) {
    static const char* p = NULL; static int init = 0;
    if (!init) { init = 1; p = getenv("CHI_C446_EDITF"); if (p && !*p) p = NULL; }
    if (!p) return -1;
    FILE* f = fopen(p, "r");
    int g = -1;
    if (f) { if (fscanf(f, "gen %d", &g) != 1) g = -1; fclose(f); }
    return g;
}
static int c446_mode(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C446"); v = e && *e ? atoi(e) : 0; } return v; }
static int c446_ring(void) {
    int n = s_u2.cs_length;
    return c446_mode() == 2 || (c446_mode() == 1 && s_u2.mission == 38 && (n == 3524 || n == 3668 || n == 3727 || n == 4037));
}
static void c446_apply(void) {                               /* (end of c386_build) */
    s_c446_n = 0;
    if (!c446_on() || !s_u2w_cut) return;
    uint32_t h = 2166136261u;
    const uint8_t* q = s_u2w_cut + s_u2.cs_rec_off;
    for (int i = 0; i < s_u2.cs_rec_n * 3; i++) h = (h ^ q[i]) * 16777619u;
    s_c446_fnv = h;
    const char* ef = getenv("CHI_C446_EDITF");
    if (ef && *ef) {
        FILE* f = fopen(ef, "r"); int g = -1, a, b, r, x, z, c;
        if (f) {
            if (fscanf(f, "gen %d", &g) == 1)
                while (s_c446_n < C446_MAX && fscanf(f, "%d %d %d %d %d %d", &a, &b, &r, &x, &z, &c) == 6)
                    s_c446[s_c446_n++] = (C446Row){ (int16_t)s_u2.mission, (int16_t)s_u2.cs_length, h, (int16_t)a, (int16_t)b, (int16_t)r, (int16_t)x, (int16_t)z, (int16_t)c, 1 };
            fclose(f);
        }
        s_c446_gen = g;
    } else for (const C446Row* t = k_c446; t->len; t++)
        if (t->mis == s_u2.mission && t->len == s_u2.cs_length && t->fnv == h && c446_mode() >= t->mode && s_c446_n < C446_MAX) s_c446[s_c446_n++] = *t;
    for (int w = 0; w < s_c446_n; w++) {
        const C446Row* t = &s_c446[w];
        if (!t->dx && !t->dz) continue;
        int r = t->ramp > 0 ? t->ramp : 1, a = t->a - r, b = t->b + r;
        for (int i = a < 0 ? 0 : a; i <= b && i < s_c386_n; i++) {
            /* smooth 3 k^2 - 2 k^3 ease (12-bit) */
            int32_t k = i < t->a ? (i - a) * 4096 / r : i > t->b ? (b - i) * 4096 / r : 4096;
            k = (int32_t)(((int64_t)k * k >> 12) * (3 * 4096 - 2 * k) >> 12);
            s_c386_p[i].x += (int32_t)((int64_t)t->dx * k >> 12);
            s_c386_p[i].z += (int32_t)((int64_t)t->dz * k >> 12);
        }
    }
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C446 CUT%d sub %d len %d fnv 0x%08Xu: %d row(s), gen %d\n", (int)s_u2.mission,
                          (int)s_u2.cs_sub, (int)s_u2.cs_length, (unsigned)h, s_c446_n, s_c446_gen);
}
/* the speed cap at route point j (0 = none) */
static int32_t c446_cap(int j) {
    int32_t v = 0;
    for (int w = 0; w < s_c446_n; w++)
        if (s_c446[w].cap && j >= s_c446[w].a && j <= s_c446[w].b && (!v || s_c446[w].cap < v)) v = s_c446[w].cap;
    return v;
}

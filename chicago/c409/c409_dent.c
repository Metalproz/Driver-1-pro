/* C409 (Infrastructure #404 23.12.2026): Driver 2's dent depth for the cars in the Driver 2 cities.
 * Driver 1's DentCar 0x8003E6A0 = Driver 2's DentCar (REDRIVER2 denting.c 62-160) but for two lines of arithmetic:
 *  - a vertex hit by a second zone: Driver 2 'tempDamage += Damage / 2' (denting.c 106-109), Driver 1 '(temp + Damage) / 2';
 *  - the vertex = clean + FIXEDH((damaged - clean) * tempDamage / 2) (denting.c 122-124), Driver 1 without the '/ 2'
 * -> one full zone moves a vertex half way to the damaged model in Driver 2, all the way in Driver 1.
 * CHI_C409=1 (runtime, default OFF): while a Driver 2 city runs, DentCar's own words carry Driver 2's arithmetic (in place, no
 * cave; guest code, R3000 clean, generated + checked by devtest/infra404: tools/c409_asm.py, sim/dent.c); Driver 1 cities have
 * Driver 1's words. LOOKS ONLY: DentCar writes the dent vertices (0x800B09BC + car x 0x400) and the damage texture bytes; the hit
 * zones (+0x114), the total damage (+0x17C), when a car is wrecked, and the damage textures are not touched (their words stay).
 * PS1: the same words as an exe patch, written at the city load. */
static const uint32_t k_c409[][3] = {
#include "c409_words.inc"
};
#define C409_N (sizeof k_c409 / sizeof k_c409[0])
static int c409_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C409"); v = e && *e == '1'; } return v; }
int chi_c409_now(void) { return c409_on() && s_d2sf && chicago_active(); }   /* C204's own_dent (the parked own car) follows */
static void c409_frame(void) {                  /* GlobalTimeStep entry */
    static int bad;
    if (!c409_on() || bad) return;
    uint32_t to = chi_c409_now() ? 2u : 1u;
    int same = 1;
    for (uint32_t i = 0; i < C409_N; i++) {
        uint32_t w = psx_mod_read_word(k_c409[i][0]);
        if (w == k_c409[i][to]) continue;
        same = 0;
        if (w != k_c409[i][3u - to]) {
            bad = 1;
            fprintf(stdout, "driver.chicago: C409 word %08x is %08x: hands off\n", (unsigned)k_c409[i][0], (unsigned)w);
            return;
        }
    }
    if (same) return;
    for (uint32_t i = 0; i < C409_N; i++)
        if (psx_mod_read_word(k_c409[i][0]) != k_c409[i][to]) psx_mod_write_code_word(k_c409[i][0], k_c409[i][to]);
    fprintf(stdout, "driver.chicago: C409 dents: %s\n", to == 2u ? "Driver 2's scale" : "Driver 1's");
}

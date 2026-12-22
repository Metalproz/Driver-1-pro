/* C579 (#370): Driver 1's Pursuit (recorded chase, car 23 = pad replay + recorded ping-ins).
 * Test aid, off unless CHI_C579_LOGF=<file> is set (test copies only):
 *   CHI_C579_CHASE=n[:n..]  the chase the level start picks (Driver 1: VSync(-1) % 15); one entry per level start, the last one stays
 *   CHI_C579_FOLLOW=D       the player's car = the target's own state D game frames ago, CHI_C579_UP (2000) units above it
 *                           (no contact), so the race goes on and the world loads along the target's way; D = -1 (#375): the target's
 *                           state at this frame's GlobalTimeStep (no history, so a savestate load gives the same follow), its damage
 *                           kept 0; CHI_C579_NODMG=1 (#375) keeps the player's damage 0 with D > 0 too (ramming runs to the end);
 *                           CHI_C579_TDMG0=1 (#375) sets the target's damage to 0 before each step (no win by wrecking)
 *   CHI_C579_FULL=1 (#375)  after each 'F' line a 'T' line: car 23's whole 0x18C-byte record (hex)
 * LOGF: 'S' per level start, 'F' per game frame after the physics: target state, Random2 table hash, then every live AI car. */
static FILE* s_c579_lf;
static int s_c579_init, s_c579_fol, s_c579_up, s_c579_nch, s_c579_ich, s_c579_full, s_c579_nodmg, s_c579_tdmg0;
static int s_c579_ch[64];
static int s_c579_lfo[64], s_c579_lup[64], s_c579_ltd[64], s_c579_nlfo, s_c579_nlup, s_c579_nltd;   /* #375 per-chase test-aid lists */
static int c579_list(const char* name, int* out) {
    int n = 0;
    for (const char* e = getenv(name); e && *e && n < 64; e = strchr(e, ':') ? strchr(e, ':') + 1 : NULL) out[n++] = atoi(e);
    return n;
}
static uint32_t s_c579_ring[64][0x58 / 4], s_c579_hf[64];
#define C579_T (0x8009B0A4u + 23u * 0x18Cu)
static int c579_on(void) {
    if (!s_c579_init) {
        const char* e = getenv("CHI_C579_LOGF");
        s_c579_init = 1;
        if (e && *e) s_c579_lf = fopen(e, "w");
        e = getenv("CHI_C579_FOLLOW"); s_c579_fol = e ? atoi(e) : 0; if (s_c579_fol > 60) s_c579_fol = 60;
        e = getenv("CHI_C579_UP"); s_c579_up = e && *e ? atoi(e) : 2000;
        e = getenv("CHI_C579_FULL"); s_c579_full = e && *e == '1';
        e = getenv("CHI_C579_NODMG"); s_c579_nodmg = e && *e == '1';
        e = getenv("CHI_C579_TDMG0"); s_c579_tdmg0 = e && *e == '1';
        for (e = getenv("CHI_C579_CHASE"); e && *e && s_c579_nch < 64; e = strchr(e, ':') ? strchr(e, ':') + 1 : NULL) s_c579_ch[s_c579_nch++] = atoi(e);
        s_c579_nlfo = c579_list("CHI_C579_FOLLOWL", s_c579_lfo); s_c579_nlup = c579_list("CHI_C579_UPL", s_c579_lup); s_c579_nltd = c579_list("CHI_C579_TDMG0L", s_c579_ltd);
    }
    return s_c579_lf != NULL;
}
static void c579_vsync_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    uint32_t ra = cpu->gpr[31];
    if ((ra != 0x80022A8Cu && ra != 0x80022AD4u) || !c579_on() || !s_c579_nch) return;
    int k = s_c579_ich < s_c579_nch ? s_c579_ich : s_c579_nch - 1, n = s_c579_ch[k];
    if (s_c579_nlfo) { s_c579_fol = s_c579_lfo[k < s_c579_nlfo ? k : s_c579_nlfo - 1]; if (s_c579_fol > 60) s_c579_fol = 60; }
    if (s_c579_nlup) s_c579_up = s_c579_lup[k < s_c579_nlup ? k : s_c579_nlup - 1];
    if (s_c579_nltd) s_c579_tdmg0 = s_c579_ltd[k < s_c579_nltd ? k : s_c579_nltd - 1] == 1;
    if (ra == 0x80022A8Cu) {
        s_c579_ich++;
        psx_mod_write_word(0x80096914u, 99u);              /* Driver 1 re-rolls on the last chase's number */
    }
    uint32_t v = psx_mod_read_word(0x80095250u);
    psx_mod_write_word(0x80095250u, v - v % 15u + (uint32_t)n);
    fprintf(s_c579_lf, "S chase %d mission %u city %u follow %d up %d tdmg0 %d\n", n, (unsigned)psx_mod_read_word(0x80096808u), (unsigned)psx_mod_read_word(0x80096834u), s_c579_fol, s_c579_up, s_c579_tdmg0);
    fflush(s_c579_lf);
}
static int c579_live(void) { uint32_t t = psx_mod_read_byte(0x80096898u); return t == 3u && psx_mod_read_byte(0x80096899u) == 0u; }
static void c579_step_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    if (!c579_on() || !c579_live() || !s_c579_fol) return;
    if (s_c579_fol < 0) {                                  /* #375: the target's state now, no ring (savestate-safe) */
        for (uint32_t o = 4u; o < 0x58u; o += 4u) {
            uint32_t w = psx_mod_read_word(C579_T + o);
            if (o == 0x1Cu) w += (uint32_t)s_c579_up;
            if (o == 0x28u) w += (uint32_t)s_c579_up * 16u;
            psx_mod_write_word(0x8009B0A4u + o, w);
        }
        psx_mod_write_half(0x8009B0A4u + 0x17Cu, 0);          /* the follow car's damage stays 0 (no player wreck) */
        return;
    }
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc < (uint32_t)s_c579_fol || s_c579_hf[(fc - (uint32_t)s_c579_fol) & 63u] != fc - (uint32_t)s_c579_fol) return;
    const uint32_t* r = s_c579_ring[(fc - (uint32_t)s_c579_fol) & 63u];
    for (uint32_t o = 4u; o < 0x58u; o += 4u) {
        uint32_t w = r[o / 4u];
        if (o == 0x1Cu) w += (uint32_t)s_c579_up;
        if (o == 0x28u) w += (uint32_t)s_c579_up * 16u;
        psx_mod_write_word(0x8009B0A4u + o, w);
    }
    if (s_c579_nodmg) psx_mod_write_half(0x8009B0A4u + 0x17Cu, 0);
    if (s_c579_tdmg0) psx_mod_write_half(C579_T + 0x17Cu, 0);              /* #375 test aid: no win by wrecking */
}
static void c579_post_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    static uint32_t last = 0xFFFFFFFFu;
    if (!c579_on() || !c579_live()) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == last) return;
    last = fc;
    s_c579_hf[fc & 63u] = fc;
    for (uint32_t o = 0; o < 0x58u; o += 4u) s_c579_ring[fc & 63u][o / 4u] = psx_mod_read_word(C579_T + o);
    uint32_t h = 2166136261u;
    for (uint32_t a = 0x800BDD40u; a < 0x800BDE40u; a += 4u) { h ^= psx_mod_read_word(a); h *= 16777619u; }
    /* F frame x y z heading vx vz wheel-speed steer thrust pad damage | rnd hash, ping index, player x z dmg | cars */
    fprintf(s_c579_lf, "F %u %d %d %d %d %d %d %d %d %d %x %u | %08x %u %d %d %d %u |", (unsigned)fc, (int)psx_mod_read_word(C579_T + 0x18u), (int)psx_mod_read_word(C579_T + 0x1Cu),
            (int)psx_mod_read_word(C579_T + 0x20u), (int)(psx_mod_read_word(C579_T + 0xF8u) & 4095u), (int)psx_mod_read_word(C579_T + 0x40u), (int)psx_mod_read_word(C579_T + 0x48u),
            (int)psx_mod_read_word(C579_T + 0x104u), (int)psx_mod_read_word(C579_T + 0xF4u), (int)psx_mod_read_word(C579_T + 0xF0u), (unsigned)psx_mod_read_word(C579_T + 0x188u),
            (unsigned)psx_mod_read_half(C579_T + 0x17Cu), (unsigned)h, (unsigned)psx_mod_read_word(0x80096DCCu), (int)psx_mod_read_word(0x8009B0BCu), (int)psx_mod_read_word(0x8009B0C0u),
            (int)psx_mod_read_word(0x8009B0C4u), (unsigned)psx_mod_read_half(0x8009B0A4u + 0x17Cu));
    for (uint32_t c = 1; c < 23u; c++) {
        uint32_t r = 0x80098950u + 0x50u * (c - 1u), b = 0x8009B0A4u + 0x18Cu * c;
        if (!psx_mod_read_byte(r + 1u)) continue;
        fprintf(s_c579_lf, " %u:%u:%u:%u:%d:%d:%d", (unsigned)c, (unsigned)psx_mod_read_byte(r + 1u), (unsigned)psx_mod_read_byte(b + 2u), (unsigned)psx_mod_read_byte(r + 5u),
                (int)psx_mod_read_word(b + 0x18u), (int)psx_mod_read_word(b + 0x1Cu), (int)psx_mod_read_word(b + 0x20u));
    }
    fputc('\n', s_c579_lf);
    if (s_c579_full) {                                     /* #375: the whole target record */
        fprintf(s_c579_lf, "T %u ", (unsigned)fc);
        for (uint32_t o = 0; o < 0x18Cu; o += 4u) fprintf(s_c579_lf, "%08x", (unsigned)psx_mod_read_word(C579_T + o));
        fputc('\n', s_c579_lf);
    }
    if (!(fc & 7u)) fflush(s_c579_lf);
}
PSX_MOD_CONSTRUCTOR(c579_register) {
    if (!getenv("CHI_C579_LOGF")) return;
    psx_mod_register_function_entry_plugin("driver.c579", 0x80079B00u, c579_vsync_entry);
    psx_mod_register_function_entry_plugin("driver.c579", 0x8001BAC0u, c579_step_entry);
    psx_mod_register_function_entry_plugin("driver.c579", 0x8004C15Cu, c579_post_entry);
}
#include "c579r.c"   /* C579 r2 (#375): the fixed Pursuit recordings (CHI_C579R=1, default OFF) */

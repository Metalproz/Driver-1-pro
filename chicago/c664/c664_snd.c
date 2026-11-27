/* C664 (Infrastructure #224, 25.11., user probe-60 feedback: 'Havana night + ALL BUSES + NIGHTMARE: some buses sound right, others make
 * high-pitched noises'). Included by driver_chicago.c after the R36 car-sound helpers (sx_find / sx_put / sx_restart).
 * Measured (devtest/infra224 c664_snd, spu_voices + Driver 1's channel table every tick, Havana night): the crash sample (channel 2,
 * bank 0 s0) plays at its own pitch (ratio 1.00-1.11, the same with the cheat off) = not the cause. The AI engine voices (channels
 * 7 / 8, FUN_8004CA5C) are: (1) THREE different Driver 2 engines for one bus - R36 step 5 restarts each channel on the sample of its
 * car's MODEL (models 2 / 3 / 4 -> slots 20 / 18 / 16 = Havana's civilian banks 10 / 11 / 7), but with C637 models 1..4 are all the
 * same bus; (2) pitched by Driver 1's pursuit rule: a car with the pursuit flag (+0x12E, every NIGHTMARE chaser and every chasing
 * cop) gets arg = revs / 4 - (+0x182 >> 7) + 1000 on its sample's own rate; buses pinned against walls / each other run revs
 * 28000-34000 -> 2.0-2.3 x the sample's pitch (cheat off max ~2.0; no pursuit: a fixed 0x830 = 0.51 x) = the whine.
 * Driver 2 (REDRIVER2 gamesnd.c): every car plays ITS model's bank (MapCarIndexToBank / GetCarBankSample: one bank per model, a bus
 * = its own bank) at pitch revs / 4 + 1500 (on the ground revs <= 20160 = wheelspin, ControlCarRevs) -> <= 1.6 x.
 * Fix (CHI_C664=1, runtime, default OFF; Driver 2 cities, only while the ALL BUSES bus owns models 1..4 = s_c637 == 1):
 *  (a) ONE shared sound bank (user suggestion): the bus's own Driver 2 bank (the city's car_sfx map entry of the bus's special model
 *      = what Driver 2 plays for that bus: Chicago school bus / Havana GM bus bank 2, Las Vegas box truck 9, Rio Flxible bus 17)
 *      is written over the civilian banks' SPU space (bank 0 samples 1-2's area; the civilians are not on the road while the
 *      cheat is on) and every civilian engine / idle / horn slot (16..21, 24..26 + table entries aliasing them) points at it ->
 *      every bus (traffic, parked, police, chasers, a taken bus) plays the same engine / horn. Fallback when the bank is missing /
 *      does not fit: every slot points at the first civilian bank (still one sound for all buses). Saved SPU bytes + table come
 *      back the vblank the cheat goes off; a new level's load replaces them anyway (signature check).
 *  (b) Driver 2's pitch range on the AI engine channels 7 / 8: a revs-pitched voice (arg != Driver 1's fixed 0x830) gets C83's
 *      Driver 1 -> Driver 2 rev map arg' = (arg - 1000) x 0.71 + 1414 (revs x 20160 / 28300), capped at 6540 (= 20160 / 4 + 1500,
 *      Driver 2's on-ground maximum), through the channel's rate word like C83 (one frame behind, like the game's own update).
 *      Non-pursuit traffic keeps Driver 1's fixed 0.51 x.
 * Driver 1 maps: untouched (Driver 1 plays one engine sample for every car = already one sound; its pitch rule is Driver 1's own).
 * Test aid CHI_C664_LOG=1. M8: host-only now (PS1 path: the bus bank in the car-sound lump + the same table writes from the guest
 * level loader; the pitch map = 6-8 words in FUN_8004CA5C's pursuit-engine call). */
static int c664_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C664"); v = e && *e == '1'; } return v; }
static int c664_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C664_LOG"); v = e && *e == '1'; } return v; }
#define C664_MAXB 0xF000u
static int s_c664;                                       /* 1 = swapped (bus bank in), 2 = fallback (slots shared), 0 = off */
static uint32_t s_c664_tab[32][4], s_c664_lo, s_c664_hi, s_c664_sig[2];
static uint8_t s_c664_spu[C664_MAXB];
static const uint32_t k_c664_slots[9] = { 16u, 17u, 18u, 19u, 20u, 21u, 24u, 25u, 26u };
static int c664_kind_of(uint32_t slot) { return slot >= 24u ? 2 : (int)(slot & 1u); }   /* 16/18/20 engine, 17/19/21 idle, 24-26 horn */
/* channels playing an address in [lo, hi): engines / idles (0 / 1 / 7 / 8) restart on `slot_for`, anything else is keyed off */
static void c664_voices(uint32_t lo, uint32_t hi, const uint32_t old[32][4], int to_new) {
    for (uint32_t ch = 0; ch < 16u; ch++) {
        uint32_t b = 0x800BD498u + 0x84u * ch, cur = psx_mod_read_word(b + 0x1Cu);
        if (!cur || cur < lo || cur >= hi) continue;
        int slot = -1;
        for (int k = 0; k < 32 && slot < 0; k++) if (old[k][0] == cur) slot = k;
        uint32_t vmask = psx_mod_read_word(b) & 0xFFFFFFu, v = 0;
        while (v < 24u && !(vmask & (1u << v))) v++;
        psx_mod_write_word(b + 0x1Cu, 0u);
        if ((ch == 0u || ch == 1u || ch == 7u || ch == 8u) && slot >= 0) sx_restart(ch, (uint32_t)slot);
        else if (v < 24u) { if (v < 16u) spu_write(0x1F801D8Cu, 1u << v); else spu_write(0x1F801D8Eu, 1u << (v - 16u)); }
        (void)to_new;
    }
}
static void c664_restore(uint8_t* spu, const char* why) {
    if (!s_c664) return;
    uint32_t cur[32][4];
    for (int k = 0; k < 32; k++) for (int w = 0; w < 4; w++) cur[k][w] = psx_mod_read_word(SFX_TAB + 16u * (uint32_t)k + 4u * (uint32_t)w);
    int intact = psx_mod_read_word(SFX_TAB + 16u * 20u) == s_c664_sig[0] && psx_mod_read_word(SFX_TAB + 16u * 20u + 4u) == s_c664_sig[1];
    if (intact) {
        if (s_c664 == 1 && spu) memcpy(spu + s_c664_lo, s_c664_spu, s_c664_hi - s_c664_lo);
        for (int k = 0; k < 32; k++) for (int w = 0; w < 4; w++) psx_mod_write_word(SFX_TAB + 16u * (uint32_t)k + 4u * (uint32_t)w, s_c664_tab[k][w]);
        if (s_c664 == 1) c664_voices(s_c664_lo, s_c664_hi, cur, 0);
    }
    /* the engine channels: R36 step 5 re-picks the model's own slot and its rate (= (b) off) */
    for (uint32_t ch = 7; ch <= 8u; ch++) psx_mod_write_word(0x800BD498u + 0x84u * ch + 0x1Cu, 0u);
    if (c664_log()) fprintf(stdout, "driver.chicago: C664 shared bus sound off (%s%s)\n", why, intact ? "" : ", table already replaced by a load");
    s_c664 = 0;
}
/* every vblank of a running Driver 2 level, before R36 step 5 (AI engine channels) */
static void c664_bank(uint8_t* spu) {
    int want = c664_on() && s_c637 == 1 && spu && s_sx_map;
    if (s_c664 && (psx_mod_read_word(SFX_TAB + 16u * 20u) != s_c664_sig[0] || psx_mod_read_word(SFX_TAB + 16u * 20u + 4u) != s_c664_sig[1])) {
        s_c664 = 0;                                      /* a bank-0 reload replaced the table (new level): nothing to restore */
        if (c664_log()) fprintf(stdout, "driver.chicago: C664 table replaced by a load\n");
    }
    if (!want) { if (s_c664) c664_restore(spu, "cheat off"); return; }
    if (s_c664) return;
    for (int k = 0; k < 32; k++) for (int w = 0; w < 4; w++) s_c664_tab[k][w] = psx_mod_read_word(SFX_TAB + 16u * (uint32_t)k + 4u * (uint32_t)w);
    uint32_t lo = 0xFFFFFFFFu, hi = 0;
    for (int i = 0; i < 9; i++) {
        uint32_t a = s_c664_tab[k_c664_slots[i]][0], n = s_c664_tab[k_c664_slots[i]][1];
        if (!a || !n) continue;
        if (a < lo) lo = a;
        if (a + n > hi) hi = a + n;
    }
    if (lo == 0xFFFFFFFFu || !s_c664_tab[20][0]) return;
    /* the bus's own bank: the city's map entry of its special model (Driver 2's MapCarIndexToBank for that model) */
    int bank = s_c637_rc == d2_city() && s_c637_rm >= 0 && s_c637_rm < 16 ? (int)s_sx_map[12 + s_c637_rm] : 0;
    int ie = bank ? sx_find(bank, 0) : -1, ii = bank ? sx_find(bank, 1) : -1, ih = bank ? sx_find(bank, 2) : -1;
    uint32_t ne = ie >= 0 ? ((uint32_t)s_sx[ie].size + 15u) & ~15u : 0u, ni = ii >= 0 ? ((uint32_t)s_sx[ii].size + 15u) & ~15u : 0u;
    uint32_t nh = ih >= 0 ? (uint32_t)s_sx[ih].size : 0u;
    uint32_t tgt[3];                                     /* new table slot per kind (engine, idle, horn) */
    if (ie >= 0 && ii >= 0 && hi > lo && hi - lo <= C664_MAXB && lo + ne + ni + nh <= hi && hi <= 0x80000u) {
        memcpy(s_c664_spu, spu + lo, hi - lo);
        s_c664_lo = lo; s_c664_hi = hi;
        sx_put(spu, ie, lo, 20u);
        sx_put(spu, ii, lo + ne, 21u);
        if (ih >= 0) sx_put(spu, ih, lo + ne + ni, 25u);
        tgt[0] = 20u; tgt[1] = 21u; tgt[2] = ih >= 0 ? 25u : 0u;
        s_c664 = 1;
    } else {
        s_c664_lo = lo; s_c664_hi = hi;                  /* fallback: share the first civilian bank */
        tgt[0] = 20u; tgt[1] = 21u; tgt[2] = s_c664_tab[25][0] ? 25u : 0u;
        s_c664 = 2;
    }
    uint32_t nw[3][4];
    for (int kd = 0; kd < 3; kd++) for (int w = 0; w < 4; w++) nw[kd][w] = tgt[kd] ? psx_mod_read_word(SFX_TAB + 16u * tgt[kd] + 4u * (uint32_t)w) : 0u;
    /* every slot of a civilian engine / idle / horn, and every other entry aliasing one of them (Driver 1's slots 1 / 2 before the
     * player slot is placed, C137's horn aliases 6..8) -> the bus's sample of the same kind */
    for (int k = 0; k < 32; k++) {
        int kind = -1;
        for (int i = 0; i < 9 && kind < 0; i++) {
            uint32_t s = k_c664_slots[i];
            if ((uint32_t)k == s || (s_c664_tab[k][0] && s_c664_tab[k][0] == s_c664_tab[s][0])) kind = c664_kind_of(s);
        }
        if (kind < 0 && s_c664 == 1 && s_c664_tab[k][0] >= lo && s_c664_tab[k][0] < hi) kind = 2;   /* anything else inside: a horn */
        if (kind < 0 || !tgt[kind]) continue;
        for (int w = 0; w < 4; w++) psx_mod_write_word(SFX_TAB + 16u * (uint32_t)k + 4u * (uint32_t)w, nw[kind][w]);
    }
    s_c664_sig[0] = psx_mod_read_word(SFX_TAB + 16u * 20u); s_c664_sig[1] = psx_mod_read_word(SFX_TAB + 16u * 20u + 4u);
    if (s_c664 == 1) c664_voices(lo, hi, s_c664_tab, 1);
    for (uint32_t ch = 7; ch <= 8u; ch++) psx_mod_write_word(0x800BD498u + 0x84u * ch + 0x1Cu, 0u);   /* step 5 restarts them */
    fprintf(stdout, "driver.chicago: C664 shared bus sound: %s (bus city %d model %d, bank %d: engine %u + idle %u + horn %u B at SPU 0x%05X, civilian area 0x%05X..0x%05X)\n",
            s_c664 == 1 ? "the bus's own Driver 2 bank" : "fallback = first civilian bank", s_c637_rc, s_c637_rm, bank,
            (unsigned)ne, (unsigned)ni, (unsigned)nh, (unsigned)lo, (unsigned)lo, (unsigned)hi);
}
static int32_t c688_arg(uint32_t ch);                   /* C688 (#241, chicago/c688/c688_snd.c): HELL's arg (revs / HELL's drive factor), 0 = none */
/* after R36 step 5: Driver 2's pitch range on the AI engine channels 7 / 8 while the shared bus sound is in */
static void c664_pitch(void) {
    int d1 = !chicago_active();                          /* Driver 1 maps: one engine already; only (b), and only with the bus in */
    static int was_d1;
    if (d1 && !(c664_on() && s_c637 == 1 && psx_mod_game_started())) {
        if (was_d1) {                                    /* cheat off / level end: Driver 1's own sample rate back */
            was_d1 = 0;
            for (uint32_t ch = 7; ch <= 8u; ch++) {
                uint32_t b = 0x800BD498u + 0x84u * ch, smp = psx_mod_read_word(b + 0x1Cu);
                for (uint32_t k = 1u; k <= 2u; k++)
                    if (smp && psx_mod_read_word(SFX_TAB + 16u * k) == smp) psx_mod_write_word(b + 0x44u, psx_mod_read_word(SFX_TAB + 16u * k + 12u));
            }
        }
        return;
    }
    if (!d1 && !s_c664) return;
    if (d1) was_d1 = 1;
    for (uint32_t ch = 7; ch <= 8u; ch++) {
        uint32_t b = 0x800BD498u + 0x84u * ch, smp = psx_mod_read_word(b + 0x1Cu), base = 0;
        for (uint32_t k = d1 ? 1u : 16u; k <= (d1 ? 2u : 23u) && !base; k++)
            if (smp && psx_mod_read_word(SFX_TAB + 16u * k) == smp) base = psx_mod_read_word(SFX_TAB + 16u * k + 12u);
        if (!base) continue;
        int32_t arg = (int16_t)psx_mod_read_half(b + 0x50u);
        uint32_t rate = base;
        if (arg > 0x80 && arg != 0x830) {
            int32_t ha = c688_arg(ch);                   /* C688 (#241): under HELL the car's revs / HELL's drive factor (inert without CHI_C688) */
            int32_t a2 = ((ha ? ha : arg) - 1000) * 71 / 100 + 1414;
            if (a2 < 1300) a2 = 1300;
            if (a2 > 6540) a2 = 6540;
            rate = (uint32_t)((uint64_t)base * (uint32_t)a2 / (uint32_t)arg);
        }
        if (psx_mod_read_word(b + 0x44u) != rate) psx_mod_write_word(b + 0x44u, rate);
        /* the voice's pitch register at once too (FUN_0004DACC's formula with the new rate), so a channel that just moved to
         * another car (arg jump) is not one game frame on the old car's rate */
        uint32_t vmask = psx_mod_read_word(b) & 0xFFFFFFu, v = 0;
        while (v < 24u && !(vmask & (1u << v))) v++;
        uint32_t sc = psx_mod_read_half(b + 0x52u);
        if (v < 24u && arg > 0x80 && sc) {
            uint32_t pm = (sc * (uint32_t)arg) >> 12, pitch = (uint32_t)((uint64_t)rate * pm / 44100u);
            if (pitch > 0x3FFFu) pitch = 0x3FFFu;
            if (psx_mod_read_half(b + 0x14u) != pitch) {
                spu_write(0x1F801C04u + 16u * v, pitch);
                psx_mod_write_half(b + 0x14u, (uint16_t)pitch);
            }
        }
    }
}
/* C666 r2 (Infrastructure #224 26.11., Strategy go: 'Driver 2's bus inertia for models 1-4'). CHI_C666_TW=1 (runtime, default OFF):
 * while the ALL BUSES bus owns models 1..4, C165's per-model inertia table TWST (exe c165_patches: FUN_8001F490 = Driver 2's
 * ConvertTorqueToAngularAcceleration with twistY / twistZ per model byte) gets the BUS's Driver 2 pair for models 1..4 instead of
 * the regular civilian / cop (0 = Driver 1's 110 / 550): a bus resting on its far-apart C638 corners / hit in a pile-up no longer
 * turns with a sedan's inertia. Pairs = Driver 2's LCF twistRateY / Z of the 8 C650 vehicles (chicago/work/c165_d2_handling.csv):
 * buses / fire truck 50 / 250, armoured truck / ambulance 120 / 350, VW Combi 180 / 900, Las Vegas box truck 224 / 1120 (regular).
 * No exe change (C165's group already reads the table for every car). Host-only like C165 (M8: the guest level loader writes
 * TWST[1..4] with the bus model). Returns 0 when not active. */
static int c666_tw_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C666_TW"); v = e && *e == '1'; } return v; }
static void c666_pair(int32_t* y, int32_t* z);
static uint32_t c666_part(uint32_t w);
uint32_t chi_c666_part(uint32_t w) { return c666_part(w); }
int chi_c666_bus_twist(int32_t* y, int32_t* z) {
    /* (#224 r3, #228's desync: c190 Chicago inv,buses 6 / 14 with C638 + C666_TW) only while the bus really sits in the resident slots:
     * a replay / restart reloads Driver 1's models 1..4 (C637 re-swaps at the next spawn pick) but s_c637 stays 1, so the bus inertia
     * stayed in TWST for the reloaded civilians / parked cars until then - in the live run those frames had Driver 1's 0 */
    if (!c666_tw_on() || s_c637 != 1 || psx_mod_read_word(0x800A1AB0u + 8u) != s_c637_mc) return 0;
    c666_pair(y, z);
    return 1;
}
/* at C637's swap / unload (guest-synchronous: the spawn-picker entry hook / level end), so live play and its replay switch the
 * inertia in the same game frame (as C637's CBXT); twst_vblank keeps the words afterwards */
void chi_c666_twst_models(int on) {
    if (!c666_tw_on()) return;
    int32_t y = 0, z = 0;
    if (on) c666_pair(&y, &z);
    uint32_t w = on ? c666_part(c165_entry(y, z)) : 0u;
    { const char* e = getenv("CHI_C666_TWLOG"); if (e && *e == '1') fprintf(stdout, "driver.chicago: C666W f%u swap TWST[1..4] -> %08x\n", (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)w); }
    for (uint32_t m = 1; m <= 4u; m++) psx_mod_write_word(TWST + 4u * m, w);
}
/* test aid CHI_C666_TWPART=y|z (#224 r3 desync bisect): only the yaw half (dy: C165 twistY + the C82 TW car-car factor) or only
 * the roll / pitch half (dz: C165 twistZ) of the bus pair in TWST[1..4] */
static uint32_t c666_part(uint32_t w) {
    static int p = -1;
    if (p < 0) { const char* e = getenv("CHI_C666_TWPART"); p = e && *e == 'y' ? 1 : e && *e == 'z' ? 2 : 0; }
    return p == 1 ? (w & 0xFFFFu) : p == 2 ? (w & 0xFFFF0000u) : w;
}
static void c666_pair(int32_t* y, int32_t* z) {
    static const int16_t k[][4] = { { 0, 8, 50, 250 }, { 0, 9, 120, 350 }, { 0, 10, 50, 250 }, { 1, 8, 100, 500 }, { 1, 9, 100, 500 },
        { 1, 10, 50, 250 }, { 1, 11, 180, 900 }, { 2, 8, 40, 250 }, { 2, 9, 120, 350 }, { 2, 10, 224, 1120 }, { 2, 11, 180, 900 },
        { 3, 8, 50, 250 }, { 3, 9, 224, 1120 }, { 3, 10, 50, 250 }, { 3, 11, 40, 250 }, { 3, 12, 100, 500 } };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++)
        if (k[i][0] == s_c637_rc && k[i][1] == s_c637_rm) { *y = k[i][2]; *z = k[i][3]; return; }
    *y = 50; *z = 250;                                  /* (any other pick: a bus) */
}

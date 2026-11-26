/* C628 ALL BUSES (Infrastructure #205, 22.11.; user cheats round 3, brief devtest/_strategy/brief_cheats58.md).
 * While the ALL BUSES cheat is on (agent #204's menu row: chi_c628_on() = SPD2 0x800933CC bit 0x80, 0 in the attract demo),
 * every civilian spawn (traffic + parked: Driver 1's FUN_800154A8 reads SPAWN[r & 15] at 0x800932B8, and C129 / C208's fed
 * spawns pick from the same table) takes the city's bus / truck model. Police stay police (c261_cop_pick / Driver 1's cop
 * conversion FUN_80063B74 set model 1 after the table read), mission cars keep their own models (they never read SPAWN).
 * Audit (#205, devtest/infra205/audit d1cars.py / d2cars.py, NOTES '#205'):
 *  - Driver 2 cities: resident 5 = the regional special, ONE model at a time in the shared special block; every m57 level is
 *    in R34 slot mode (the special's textures in their own VRAM slot = drawable in every area). The cheat makes the city's
 *    bus the wanted special (Chicago 10 school bus, Havana 10 GM bus, Rio 8 Flxible bus; Las Vegas has no bus: 10 = the
 *    International box truck) - the same slot, the same 20 KiB block, no new memory - and SPAWN = model 5 while that special
 *    is loaded and valid. A running mission's own special (C316 / C309 / C528 overrides) still wins: then the buses stop
 *    spawning, drive off, the slot swaps (2 s unused, the C42 rule) and traffic is the normal mix again.
 *  - Driver 1 cities: no bus / heavy truck exists in any Driver 1 level; Los Angeles' resident 2 (lump entry 1) is a pickup
 *    -> LA: SPAWN = 2 (all pickups). Miami / San Francisco / New York keep the normal mix (fix proposal in NOTES '#205').
 * CHI_C628 (runtime, default OFF; =1 = the code; #204's menu row has the same switch). Test aids (never for probes):
 * CHI_C628_FORCE=1 = the cheat counts as on; =2 = SPD2 bit 0x80 read directly (live pokes without the menu). CHI_C628_LOG=1: one line per state change. Host-only (M8: the SPAWN fill is two guest
 * table writes; the special choice rides on C42 r3 (c)'s host special spool). */
#if __has_include("../c627/c627_cheats.c")
int chi_c628_on(void);                                   /* #204 (chicago/c627/c627_cheats.c): the ALL BUSES cheat bit */
#define C628_HAVE_ACCESSOR 1
#else
#define C628_HAVE_ACCESSOR 0
#endif
static int c628_code_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C628"); v = e && *e == '1'; }
    return v;
}
static int c628_active_raw(void) {
    if (!c628_code_on()) return 0;
    static int force = -1;
    if (force < 0) { const char* e = getenv("CHI_C628_FORCE"); force = e && (*e == '1' || *e == '2') ? *e - '0' : 0; }
    if (force == 1) return psx_mod_read_word(0x80096844u) != 1u;   /* test aid: never in the attract demo either */
    if (force == 2)                                      /* test aid: the SPD2 bit 0x80 poked live (before #204's accessor) */
        return psx_mod_read_word(0x80096844u) != 1u && (psx_mod_read_word(0x800933CCu) & 0x80u) != 0u;
#if C628_HAVE_ACCESSOR
    return chi_c628_on() != 0;
#else
    return 0;
#endif
}
static int c637_on(void);                               /* #208 C637 (chicago/c637/c637_slots.c): the rework owns ALL BUSES */
static int c628_active(void) { return c628_active_raw() && !c637_on(); }   /* C628's model-5 bus: not with C637 (CHI_C637) */
static void c637_vblank(void);
static void c637_spawn_table(uint32_t cs, uint8_t sp[16]);
/* the Driver 2 city's bus / truck special (0 = none in this level's specials asset) */
static uint32_t c628_d2_want(void) {
    static const uint32_t pick[4] = { 10u, 10u, 10u, 8u };   /* Chicago, Havana, Las Vegas (box truck), Rio */
    int c = d2_city();
    if (c < 0 || c > 3) return 0u;
    return c316_spc_has(pick[c]) ? pick[c] : 0u;
}
/* Driver 1's Los Angeles in its own slot (resident 2 = the pickup); not Chicago / the extra maps that also run in index 3 */
static int c628_d1_la(void) {
    return psx_mod_read_word(CITY_WORD) == 3u && s_slot_enabled && s_virtual == V_LA;
}
static void c628_log(const char* what, uint32_t a, uint32_t b) {
    static int lg = -1;
    if (lg < 0) { const char* e = getenv("CHI_C628_LOG"); lg = e && *e == '1'; }
    if (!lg) return;
    static uint32_t la[3] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu }, lb[3];   /* one line per change, per kind */
    int k = what[0] == 'w' ? 0 : (what[1] == '2' ? 1 : 2);
    if (a == la[k] && b == lb[k]) return;
    la[k] = a; lb[k] = b;
    fprintf(stdout, "driver.chicago: C628 %s %u %u (frame %u)\n", what, (unsigned)a, (unsigned)b, (unsigned)psx_mod_read_word(0x800970D8u));
}
/* specials_vblank: the wanted special while the cheat is on (called BEFORE the mission overrides, which then still win) */
static uint32_t c628_special_want(uint32_t want) {
    if (!c628_active()) return want;
    uint32_t b = c628_d2_want();
    if (b && b != want) c628_log("want", b, want);
    return b ? b : want;
}
/* specials_vblank: 1 = load the city's bus now, without C42's 2 s 'model 5 unused' wait: only for the FIRST special of a level
 * (s_spc_cur 0: no model-5 car can exist yet, s_spc_valid was 0) and only while nothing uses model 5. Without it the level-start
 * traffic (the first 2 s) was the normal mix and stayed on the road until it pinged out (Rio run: 2nd half 90 % buses). */
static int c628_load_now(uint32_t want, int used) {
    if (used || s_spc_cur != 0u || !c628_active()) return 0;
    uint32_t b = c628_d2_want();
    return b && want == b;
}
/* spawn_table_write: the 16 SPAWN models. m5 = model 5 may spawn now (Driver 2 cities: the loaded special is valid) */
#include "c628_d1.c"   /* round 2: the bus in the Driver 1 cities */
static void c628_spawn(uint32_t cs, uint8_t sp[16], int m5) {
    c637_vblank();                                       /* #208 C637 (no-op without CHI_C637) */
    c637_spawn_table(cs, sp);
    c628_d1_vblank();                                    /* round 2: load / unload the Driver 1 bus (no-op without CHI_C628) */
    if (!c628_active()) return;
    uint8_t m = 0;
    if (cs == 4u) {
        uint32_t b = c628_d2_want();
        if (b && m5 && s_spc_cur == b) m = 5u;
        c628_log("d2 spawn", m, s_spc_cur);
    } else if (chi_c628_d1_bus()) {                      /* round 2: the bus; Los Angeles: bus / its pickup (resident 2) mixed */
        int la = c628_d1_la();
        for (int i = 0; i < 16; i++) sp[i] = (uint8_t)(la && (i & 1) ? 2u : 5u);
        c628_log("d1 la spawn", la ? 52u : 5u, 0u);
        return;
    } else if (c628_d1_la()) {                           /* the bus could not load: LA's pickups at least */
        m = 2u;
        c628_log("d1 la spawn", m, 0u);
    }
    if (!m) return;
    for (int i = 0; i < 16; i++) sp[i] = m;
}

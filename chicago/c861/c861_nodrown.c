/* C861 NO DROWNING (Infrastructure #370, 12.12., user 12.12.: "the player can drive over all water surfaces that would normally make
 * them sink into the water and then end the game - instead they can just drive on it like a normal surface"). Included by
 * driver_chicago.c right after c691_gta.c (needs c569's C5_SPD2 / c5_sw / c5_demo). Cheat word SPD2 0x800933CC bit 0x4000; the menu
 * row (CHI_C662 layout: next to NOCLIP / GHOST) exists only with CHI_C861=1 (runtime, default OFF). No either-or group. Off = no
 * word written anywhere (bit-identical).
 * How the player drowns (all paths end in Driver 1's exit code 0x8009709C = 1 = Game Over):
 *  (1) Driver 1, every city: FindSurfaceD2 0x8001EEB4 gives the PLAYER's wheels / body points (a3 = car byte 0 == 0) on a cell whose
 *      model has the sea flag 0x80 and y < 0xDC the sea ground = wave table + SEA_LEVEL (C35 word 0x80097888: 0 in Driver 1's
 *      cities, the city's water surface in the Driver 2 cities), flat, full grip; minus (100 - timer) / 2 only once the countdown
 *      0x80097004 has run out. The drowning itself is DrawCar 0x8003A698's centre test (player paths only: the in-car view block
 *      0x8003A774 and the general param_2 == 0 block 0x8003ADC4, + #17's DROWN_EDGE cave at 0x8003ADC8): centre cell sea + y <= 0xDB
 *      -> countdown 25 frames (velocity damped >> 4) -> FUN_8002360C's 100-frame sinking sequence -> Game Over. Not sea -> both
 *      words reset (25 / 100) and the shadow is drawn.
 *  (2) Driver 2 cities (C236 / C253, host): our water cells (model flags2 0x4000) are deep = (1) above (C253 sets the flag for the
 *      player's queries), shallow D2 type 6 (Rio's sea strips, Vegas pools) = Driver 2's plane with water drag (c236_wheel) and
 *      water damage (4 wheels in -> MaxDamage / 80 per frame = wrecked), C236's death fade (water wheels airborne below -1288).
 *  (3) Tanner on foot (C204 / C770): tanner.c deep_water -> tannerDeathTimer -> 'You have drowned.' -> exit code.
 * The cheat (only the player; traffic / cops keep everything):
 *  (1) the two centre-test branches become unconditional 'not sea' (code words, C572 / C691 method, Driver 1's words back when the
 *      cheat is off): 0x8003A778 beqz v0 -> b 0x8003A7EC, 0x8003ADC8 (beqz -> DROWN_EDGE cave / 0x8003AE78) -> b 0x8003AE78 = the
 *      reset path every frame: the countdown never starts, the sea ground never sinks -> the car stands / drives on the water's
 *      drawn surface (Driver 1's own sea ground) in every city, incl. the C741 canal (river water cells) and a raised leaf's gap.
 *      Synced at the GlobalTimeStep entry (game frames only; replays / rewind: the words follow SPD2 in RAM, demos: off).
 *  (2) c236_wheel: the player's wheels get the normal -12 x v drag on shallow water; c236_post_physics: no death fade start and no
 *      water damage for the player.
 *  (3) c204_plugin.c: deep_water = 0 (no drowning) and the ground on water = max(ground, the water surface): SEA_LEVEL for deep
 *      water, Driver 2's plane for shallow water (chi_c861_water below).
 * PS1 path (M8): (1) is two guest words in DrawCar gated on the SPD2 bit (a 6-word exe cave: lw SPD2; andi 0x4000; bnez -> reset),
 * (2) / (3) live in the host C236 / C204 code like the rest of those features (host-only today). Saved (memory-card) replays: the
 * replay header 0x80097644 has no free bit left (bits 0-31 all used) -> a saved replay plays without the cheat (open question). */
#define C861_BIT      0x4000u
#define C861_W_INCAR  0x8003A778u   /* in-car view block: beqz v0, 0x8003A7EC (centre cell not sea -> reset) */
#define C861_W_GEN    0x8003ADC8u   /* general player block: beqz v0, 0x8005265C (DROWN_EDGE cave) / 0x8003AE78 (Driver 1) */
#define C861_INCAR_D1 0x1040001Cu
#define C861_INCAR_ON 0x1000001Cu   /* b 0x8003A7EC */
#define C861_GEN_C17  0x10405E24u
#define C861_GEN_D1   0x1040002Bu
#define C861_GEN_ON   0x1000002Bu   /* b 0x8003AE78 (delay: move a0, s2 = the reset path's own first words) */
static int c861_on(void) { static int v = -1; return c5_sw("CHI_C861", &v); }
static int c861_log(void) { static int v = -1; return c5_sw("CHI_C861_LOG", &v); }
/* the cheat is in effect now (the player): switch + SPD2 bit, never during an attract demo */
static int c861_now(void) {
    if (!c861_on() || c5_demo()) return 0;
    static int force = -1;                                     /* test aid CHI_C861_FORCE=1: on without the menu (gates / proof) */
    if (force < 0) force = c5_env("CHI_C861_FORCE", 0) != 0;
    return force || (psx_mod_read_word(C5_SPD2) & C861_BIT) != 0u;
}
int chi_c861_now(void) { return c861_now(); }
/* GlobalTimeStep entry: Driver 1's centre-test branches follow the cheat (written only when they differ) */
static void c861_timestep(void) {
    static uint32_t orig_gen; static int bad, logged = -1;
    if ((!c861_on() && !c876_on()) || bad) return;
    int want = (c861_now() || (c876_on() && c876_fallen())) && psx_mod_game_started();   /* C876 (#371): no drowning under RETURN TO FAULTS */
    uint32_t a = psx_mod_read_word(C861_W_INCAR), g = psx_mod_read_word(C861_W_GEN);
    if (g == C861_GEN_C17 || g == C861_GEN_D1) orig_gen = g;
    if (want) {
        if (a == C861_INCAR_ON && g == C861_GEN_ON) goto out;
        if ((a != C861_INCAR_D1 && a != C861_INCAR_ON) || (g != C861_GEN_C17 && g != C861_GEN_D1 && g != C861_GEN_ON)) {
            fprintf(stdout, "driver.chicago: C861 unknown DrawCar words %08x %08x: hands off\n", (unsigned)a, (unsigned)g);
            bad = 1; return;
        }
        if (a != C861_INCAR_ON) psx_mod_write_code_word(C861_W_INCAR, C861_INCAR_ON);
        if (g != C861_GEN_ON) psx_mod_write_code_word(C861_W_GEN, C861_GEN_ON);
    } else {
        if (a == C861_INCAR_ON) psx_mod_write_code_word(C861_W_INCAR, C861_INCAR_D1);
        if (g == C861_GEN_ON) {                                /* the word the exe had (DROWN_EDGE = the moved LoadCosmetics default) */
            uint32_t back = orig_gen ? orig_gen : psx_mod_read_word(0x80052654u) == 0x080149A1u ? C861_GEN_C17 : C861_GEN_D1;
            psx_mod_write_code_word(C861_W_GEN, back);
        }
    }
out:
    if (c861_log() && want != logged) {
        logged = want;
        fprintf(stdout, "driver.chicago: C861 f%u NO DROWNING %s (DrawCar words %08x %08x)\n", (unsigned)psx_mod_read_word(0x800970D8u),
                want ? "on" : "off", (unsigned)psx_mod_read_word(C861_W_INCAR), (unsigned)psx_mod_read_word(C861_W_GEN));
    }
}
/* Tanner (c204_plugin.c): 1 = the cheat is on and (x, z) is water that would drown him; *h = the water surface (y up) */
int chi_c770_d2_deep(int32_t x, int32_t y, int32_t z);
int chi_c861_water(int32_t x, int32_t y, int32_t z, int32_t* h) {
    if (!c861_now()) return 0;
    int32_t sea = (int32_t)psx_mod_read_word(SEA_LEVEL_ADDR);
    int d = chi_c770_d2_deep(x, y, z);                       /* Driver 2 cities: Driver 2's rule (types 6 / 9, our water cells) */
    if (d == 0) return 0;
    if (d > 0) {
        int32_t x2, z2, vy2;
        const uint8_t* pl = c236_d2_plane(x, y, z, &x2, &z2, &vy2);
        if (pl) pl = c235_event_plane(pl, x2, z2, vy2);
        if (pl && le16(pl) == 6) {                           /* shallow: Driver 2's own water plane */
            *h = (int32_t)lround(d2sf_height(pl, x2, z2) * ((double)s_d2sf_scale / 65536.0));
            return 1;
        }
        *h = sea;
        return 1;
    }
    uint32_t cell = road_cell_fast(x, z), type = (cell >> 16) & 0x3FFu;   /* Driver 1's cities: the cell model's sea flag 0x80 */
    if (!cell || type >= 900u) return 0;
    uint32_t mdl = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * type);
    if (!mdl || (mdl & 0x1FFFFFFFu) < 0x10000u || (mdl & 0x1FFFFFFFu) >= 0x200000u || !(psx_mod_read_half(mdl) & 0x80u)) return 0;
    *h = sea;
    return 1;
}

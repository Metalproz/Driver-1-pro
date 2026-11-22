/* C450 (Infrastructure #154, user 15.11. probe 53: "mission NPC / chase cars must smash ALL smashable objects with the break
 * animation, as the player does": paper, cones, bins, gates, every Driver 2 smashable). #included by u2_plugin.c after
 * u2_c386.c (uses s_u2, u2_rec_live, c386_active, u2_is_lead, U2_REC).
 *
 * Driver 2 (REDRIVER2 src_rebuild/Game/C): objcoll.c DoScenaryCollisions runs CheckScenaryCollisions for EVERY car with a control
 * type - civilians (CONTROL_TYPE_CIV_AI) and dying cops only once they are damaged (totalDamage != 0), all others (the chase /
 * cutscene stream car CONTROL_TYPE_CUTSCENE, the lead car CONTROL_TYPE_LEAD_AI, the player) every frame; bcollide.c
 * CarBuildingCollision then calls debris.c damage_object for a MODEL_FLAG_SMASHABLE (flags2 0x800) box the car strikes (strikeVel
 * > 0) - for any car, not only the player (the felony note is the player's only). So Driver 2's chase and lead cars DO smash
 * every smashable they hit. Smashables in the four cities (D2 LEVs, MODEL flags2 0x800; devtest/infra154/smashlist.py):
 *   Chicago 23: BARREL1/2, BARRIER(1), BIN, BOX/2/3, CHAIR, CONE1, FENCE, GREENCONE, PARKING, SIGN00-06, TABLE, UMBRELLA(1) _TASTIC
 *   Havana 11: BARREL, BARRIER, BIN, BOX, CHAIR, CONE, CONE1, FENCE, GREENCONE, SIGN00, TABLE
 *   Las Vegas 20: BARREL, BARRIER, BENCH, BIN, BOX, CHAIR1, CONE1, DRINKS, FENCE00-04, GREENCONE, NEWS (paper), SIGN01/02, TABLE,
 *     TYRE, UMBRELLA
 *   Rio 9: BARREL, BARRIER, BIN, BOX, CHAIR, CONE, GREENCONE, TABLE, UMBRELLA
 * Driver 1 has the same rule with a flag: FUN_80014F28 (via FUN_8004C15C, every frame after GlobalTimeStep) runs
 * CheckScenaryCollisions 0x8004AD94 for each live AI record whose byte +2 == 1 or that is a cop (+5); FUN_8003FF0C then smashes a
 * flags2 0x800 object exactly as for the player (damage_object FUN_80043270 + debris + the 3D hit sound; the felony / pad rumble
 * only for car 0). Driver 1 sets +2 when a car is hit by the player / a cop (FUN_80013B80) - our C386 chase car (record state 10)
 * and #90's lead car had +2 == 0 until the player rammed them: no scenery test, nothing smashed (they drove through cones).
 * CHI_C450=1 (runtime, default OFF): +2 = 1 every frame for the C386 chase car while it is driven (cs_state 1 / 2) and for the
 * lead AI car while it drives (state 10, not FakeMotion) = Driver 2's DoScenaryCollisions rule for CUTSCENE / LEAD_AI cars (the
 * same Driver 1 code also gives them walls / kerbs, as Driver 2's CheckScenaryCollisions does). Vans / the limo (CIV_AI in Driver
 * 2) keep Driver 1's rule (+2 once hit), which matches Driver 2's 'once damaged'. Played cutscene cars: C435 (sim strikes).
 * PS1 path (M8): one guest byte write per car per frame (no host-only part). */
static int c450_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C450"); v = e && *e == '1'; } return v; }
/* C457 (#158) test aid CHI_C457_WATCH=1 (log only, never in a probe): every change of a mission car record's id / state / +2 /
 * model / pool count / damage, once per frame after the mission step */
static void c457_watch(void) {
    static int on = -1; if (on < 0) { const char* e = getenv("CHI_C457_WATCH"); on = e && *e == '1'; }
    if (!on || !s_u2_run || s_u2.magic != U2_MAGIC) return;
    static uint32_t last[U2_NTRAFFIC + 1], lastd[U2_NTRAFFIC + 1];
    for (int k = 1; k <= U2_NTRAFFIC; k++) {
        int tg = u2_is_lead(k) || k == s_u2.cs_slot;
        for (int i = 0; i < U2_MAX_TARGETS && !tg; i++) { int32_t* t = u2_tgt(&s_u2, i); if (t[T_TYPE] == TGT_CAR && t[T_D6] == k) tg = 1; }
        uint32_t r = U2_REC(k - 1);
        uint32_t w = tg ? (uint32_t)psx_mod_read_byte(r) | (uint32_t)psx_mod_read_byte(r + 1u) << 8 | (uint32_t)psx_mod_read_byte(r + 2u) << 16
                          | (uint32_t)psx_mod_read_byte(r + 0x10u) << 24 : 0u;
        uint32_t d = tg ? psx_mod_read_half(U2_CAR(k) + 0x17Cu) : 0u;
        if ((w != last[k] || d != lastd[k]) && tg)
            fprintf(stdout, "driver.chicago: U2 C457 f%d car %d rec id %u state %u +2 %u model %u | pool %u dmg %u lead %d ld_on %d fake %d contact %d hitdelay %d\n",
                    (int)s_u2.frame, k, w & 255u, (w >> 8) & 255u, (w >> 16) & 255u, w >> 24, psx_mod_read_word(U2_POOL_USED),
                    (unsigned)d, u2_is_lead(k), (int)s_u2.ld_on, (int)s_u2.ld_fake,
                    u2_rec_live(k) ? u2_lead_contact(k) : -1, (int)s_u2.chase_hit_delay);
        if (tg && u2_is_lead(k) && u2_rec_live(k) && s_u2.frame % 10 == 0)
            fprintf(stdout, "driver.chicago: U2 C457 f%d lead car %d pos %d %d %d m11 %d v %d %d fake %d +2 %u\n", (int)s_u2.frame, k,
                    (int)psx_mod_read_word(U2_CAR(k) + 0x18u), (int)psx_mod_read_word(U2_CAR(k) + 0x1Cu), (int)psx_mod_read_word(U2_CAR(k) + 0x20u),
                    (int)(int16_t)psx_mod_read_half(U2_CAR(k) + 0xCu), (int)psx_mod_read_word(U2_CAR(k) + 0x40u) >> 12,
                    (int)psx_mod_read_word(U2_CAR(k) + 0x44u) >> 12, (int)s_u2.ld_fake, (w >> 16) & 255u);
        last[k] = w; lastd[k] = d;
    }
}
/* C457 (Infrastructure #158; M28 'Steal the keys' never finishing with CHI_C450: 9 of 12 runs failed, 0 of 4 with C450 off). With +2 = 1
 * the driving lead car ran Driver 1's scenery test wherever it drove; far from the player (13.5k-17k D2 = 17.8k-22.4k D1 in all
 * three caught cases, near Driver 2's 15900 FakeMotion edge) it left the street: it climbed 2.5k up a facade (y 127 -> -2536,
 * vy -40..-90 a frame), rolled onto its roof (FreeRoamer +100 damage a frame -> 'wrecked' far away) or rocked against a wall
 * for 600 frames; the ram aid then posed the player car up there (it fell: 'Your vehicle's wrecked.'). Lead height samples
 * above y -200: 34 / 100, 40, 8 with C450, 0 / 291 with it off (watch aid CHI_C457_WATCH). The Driver 1 code path that lifts
 * it is not isolated (its roll / pitch / vertical building reaction was ruled out: removing it changed nothing). Driver 2
 * (objcoll.c DoScenaryCollisions -> CheckScenaryCollisions) tests a car only against the SPOOLED cells around the player and
 * keeps the lead in FakeMotion outside valid_region() / 15900 (leadai.c): its lead never meets scenery far away. Fix (inside
 * CHI_C450): the lead's +2 only within C457_LEAD_ON D1 of the player's car (off beyond C457_LEAD_OFF, hysteresis): every smash
 * the player can see, no far-away scenery test. Chase cars unchanged (M6 smashes). */
#define C457_LEAD_ON  12000
#define C457_LEAD_OFF 13000
static void c450_frame(void) {
    c457_watch();
    if (!c450_on() || !s_u2_run || s_u2.magic != U2_MAGIC || s_u2.over) return;
    for (int k = 1; k <= U2_NTRAFFIC; k++) {
        if (!u2_rec_live(k)) continue;
        uint32_t rec = U2_REC(k - 1);
        int chase = c386_active() && k == s_u2.cs_slot;
        int lead = u2_is_lead(k) && psx_mod_read_byte(rec + 1u) == (uint8_t)C129_STATE;
        if (lead) {                                           /* C457 (#158): the lead's scenery test only near the player */
            int64_t dx = (int32_t)psx_mod_read_word(U2_CAR(k) + 0x18u) - (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u);
            int64_t dz = (int32_t)psx_mod_read_word(U2_CAR(k) + 0x20u) - (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
            int64_t d2 = dx * dx + dz * dz;
            if (d2 > (int64_t)C457_LEAD_OFF * C457_LEAD_OFF) {
                if (psx_mod_read_byte(rec + 2u) == 1u) {
                    psx_mod_write_byte(rec + 2u, 0u);
                    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C457 f%d lead car %d beyond %d D1 of the player: scenery collisions off (record +2 = 0)\n",
                                          (int)s_u2.frame, k, C457_LEAD_OFF);
                }
                continue;
            }
            if (d2 > (int64_t)C457_LEAD_ON * C457_LEAD_ON && psx_mod_read_byte(rec + 2u) != 1u) continue;   /* (hysteresis) */
        }
        if (!chase && !lead) continue;
        if (psx_mod_read_byte(rec + 2u) != 1u) {
            psx_mod_write_byte(rec + 2u, 1u);
            static int32_t logged_f = -1, logged_k = -1;
            if (u2_log() && (logged_k != k || s_u2.frame - logged_f > 300)) {
                logged_f = s_u2.frame; logged_k = k;
                fprintf(stdout, "driver.chicago: U2 C450 f%d %s car %d: scenery collisions on (record +2 = 1, Driver 2's DoScenaryCollisions)\n",
                        (int)s_u2.frame, chase ? "chase" : "lead", k);
            }
        }
    }
}
/* C457 (Infrastructure #158; M13 chase sub 3 'Your vehicle's wrecked' at the steal with CHI_C451, 3 / 3): Driver 2 (handling.c
 * CheckCarToCarCollisions -> DamageCar3D for both cars, THEN RegisterChaseHit in the same collision; mission.c MRProcessTarget
 * case 0, same frame: maxDamage 0 -> SetCarToBeStolen + cp->totalDamage = MaxPlayerDamage x 3 / 4 for M11 / M13 / M26): the
 * impact that uses up the hit budget is already in totalDamage when the 3 / 4 is written, so it never counts for the
 * CARTARGET_FLAG_STEAL_TARGET wreck check (totalDamage >= MaxPlayerDamage). Ours: u2_lead_contact counts the hit when the two
 * Driver 1 boxes come within 60 (before Driver 1's collision response), the core writes the 3 / 4 next frame (U2-B
 * u2b_car_damage) and Driver 1's own impact damage lands 1-2 frames AFTER it: M13 sub 3 (C451's traffic changes the ram's
 * path: the budget ran out on a hard ram) 16500 + 6044 D1 = 22544 >= 22000 -> failed at f1844; with C451 off the same rule
 * stood 465 under the limit (21535 - a latent miss, not C451's own). Fix (inside CHI_C450 / CHI_C451, default OFF): after
 * Driver 1's physics, while the releasing contact lasts (the player's car still touching, within the 20-frame
 * ChaseHitDelay of the hit), the stolen chase car's damage is held at the 3 / 4 = Driver 2's order. A new ram after the
 * cars parted counts as in Driver 2. PS1 path (M8): one halfword store from guest state. */
static void c457_steal_hold(void) {
    if (!(c450_on() || c451_on()) || !u2b_stealdmg_on() || !s_u2_run || !s_u2_guest) return;
    u2_state_load();
    if (s_u2.magic != U2_MAGIC || s_u2.over || s_u2.chase_hit_delay <= 0 || s_u2.max_damage <= 0) return;
    if (s_u2.mission != 11 && s_u2.mission != 13 && s_u2.mission != 26) return;   /* (the others: totalDamage = MaxPlayerDamage) */
    int k = s_u2.cs_slot;
    if (k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k) || chi_c204_u2_foot() || !u2_lead_contact(k)) return;
    uint32_t mx = psx_mod_read_half(U2_MAXDMG);
    if (!mx) return;
    for (int i = 0; i < U2_MAX_TARGETS; i++) {
        int32_t* t = u2_tgt(&s_u2, i);
        if (t[T_TYPE] != TGT_CAR || t[T_D6] != k || (t[T_D10] & 0xF0) != CF_STEAL) continue;
        int32_t hold = (int32_t)((int64_t)(s_u2.max_damage * 3 / 4) * mx / s_u2.max_damage);   /* (u2b_car_damage's value) */
        int32_t d1 = (int32_t)psx_mod_read_half(U2_CAR(k) + 0x17Cu);
        if (d1 <= hold) return;
        psx_mod_write_half(U2_CAR(k) + 0x17Cu, (uint16_t)hold);
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 C457 f%d stolen car %d: the releasing ram's impact +%d (D1) held at %d (Driver 2: "
                              "DamageCar3D before SetCarToBeStolen's 3 / 4)\n", (int)s_u2.frame, k, (int)(d1 - hold), (int)hold);
        return;
    }
}

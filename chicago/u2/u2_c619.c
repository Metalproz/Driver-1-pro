/* C619 (Infrastructure #198, 21.11., user probe 56 F33: 'Steal the keys: the damaged car doesn't stop although the enter
 * prompt shows; it must stop so Tanner can get in'). Included by u2_plugin.c after the lead AI (#90).
 *
 * Cause (user log driver-20261121-201932, M28): U2 f2925 'Get in and take the key.' without '#90 lead car wrecked: confused';
 * snapshot 202355: the lead car (car 2, record state 10, +2 = 1) stuck at a dumpster with thrust 6468, Damage bar 86 %.
 * The core (u2_frame_entry) read the lead's RAW Driver 1 damage: Driver 1's traffic scenery test FUN_80014F28 (called from
 * FUN_8004C15C AFTER our post-physics hook u2_lead_damage, for every record with +2 = 1 - C450 sets it for the lead) adds
 * the wall / dumpster hits after bcollide.c's lead rules were applied. The core saw damage >= maxDamage -> SetCarToBeStolen
 * (the message); u2_lead_frame then filtered the same rise away (no player contact, takeDamage window over) -> 86 %, so the
 * car was never 'wrecked' and the lead AI kept driving it. Driver 2 has one totalDamage (the rules apply at the hit) and
 * mission.c MRProcessTarget calls SetConfusedCar(slot) together with SetCarToBeStolen.
 *
 * Fix (CHI_C619=1, runtime, default OFF):
 *  1. u2_frame_entry applies the lead damage rules (u2_lead_damage) before the core reads the damage (the scenery test's rise
 *     is filtered like every other hit: Driver 2's bcollide.c rule at the hit);
 *  2. mission.c SetConfusedCar: the core's U2_NOTE_CONFUSED (lead branch maxDamage reached, both TO_BE_STOLEN and not; CnR
 *     maxDamage reached) -> the lead is 'wrecked' at once (ld_on 2: no thrust, handbrake, wheel straight = CIV_AI
 *     THRUST_STOP / CTRL_EMPTY), the same frame as the steal message. Then C204's TannerCanEnterCar (CIV car, wheel speed < 3)
 *     lets Tanner in.
 * PS1 (M8): host binding only (the core note is integer C, builds for mipsel); the rules are Driver 2's own. */
static int c619_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C619"); v = e && *e == '1'; } return v; }
static void c619_confused(int k, int ti) {
    if (!c619_on() || s_u2.magic != U2_MAGIC) return;
    if (!s_u2.ld_on || s_u2.ld_slot != k || s_u2.ld_on == 2) return;
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C619 f%d SetConfusedCar(car %d, target %d): lead car wrecked, stops\n", (int)s_u2.frame, k, ti);
    s_u2.ld_on = 2;                                           /* u2_lead_frame: no thrust, handbrake, wheel straight (record C129 state) */
    if (s_u2_guest) psx_mod_write_word(s_u2_guest + 0x80u, (psx_mod_read_word(s_u2_guest + 0x80u) & ~0xFFu) | 2u);   /* runner status word: on = 2 */
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d lead car %d wrecked (damage by the core's SetConfusedCar): confused\n", (int)s_u2.frame, k);
    if (u2_rec_live(k)) {                                     /* (this frame's physics already: the stop words now) */
        uint32_t car = U2_CAR(k);
        psx_mod_write_word(car + 0xF0u, 0); psx_mod_write_word(car + 0xF4u, 0); psx_mod_write_word(car + 0xFCu, 1); psx_mod_write_word(car + 0x100u, 0);
    }
}
static void c619_pre_core(void) {                             /* (u2_frame_entry, right after its state load) */
    if (c619_on()) u2_lead_damage();
}

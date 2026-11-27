/* C613D2 (Infrastructure #198 round 2, Strategy 22.11.: 'D2 functions first: port D2's wreck rule'). REDRIVER2 mission.c
 * HandleGameOver: a car player dies from car damage >= MaxPlayerDamage (and from 180 frames upside down) ONLY while a bomb
 * countdown runs or TannerStuckInCar(0, player) (ai.c: a pursuit felony (> FELONY_PURSUIT_MIN_VALUE 658) with the position
 * known, the rear wheels in water, upside down (m11 <= 99) or lockAllTheDoors); otherwise the wrecked car is only locked
 * (handling.c ProcessCarPad: handbrake / brake, no steering) and Tanner may get out (the LEAVECAR check comes first) and go
 * on in another car. Ours died always (core) + C204 refused the exit of a wrecked car. CHI_C613D2=1 (runtime, default OFF):
 * the core's dying rule gets U2Player.d2wreck / stuck (c204_stuck_in_car = TannerStuckInCar, tanner.c), C204 lets Tanner out
 * of a wrecked car while a Driver 2 mission runs (chi_u2_c613d2), and the wrecked player car's pad is Driver 2's lock (thrust 0,
 * handbrake, wheel straight; brake at speed). PS1 (M8): integer rule (core) + guest word writes. */
static int c613d2_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C613D2"); v = e && *e == '1'; } return v; }
int c204_stuck_in_car(int speed_check, int32_t felony, int position_known, int rear_in_water, int32_t wheel_speed, int16_t m11, int doors_locked);
int chi_u2_running(void) { return s_u2_run && s_u2_guest && s_u2.magic == U2_MAGIC; }   /* C683 (#237): a Driver 2 story mission runs (read only) */
int chi_u2_c613d2(void) { return c613d2_on() && s_u2_run && s_u2_guest && s_u2.magic == U2_MAGIC && !s_u2.over; }   /* C204: exit allowed */
static int c613_stuck(void) {
    int32_t x = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), y = (int32_t)psx_mod_read_word(U2_CAR0 + 0x1Cu), z = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
    int water = s_d2sf ? u2_lead_surf(c3_d2(x, 0), (int32_t)lround(-y / 1.32), c3_d2(z, 1)) == 1 : 0;
    return c204_stuck_in_car(0, (int32_t)psx_mod_read_word(U2_FELONY), (int32_t)psx_mod_read_word(U2_PURSUIT) >= 1, water, 0,
                             (int16_t)psx_mod_read_half(U2_CAR0 + 0xCu), s_u2.lock_doors != 0);
}
static void c613_player(U2Player* p) {
    if (!c613d2_on() || p->type != 1) return;
    p->d2wreck = 1;
    p->stuck = c613_stuck() || (u2_test() && s_u2_guest && psx_mod_read_word(s_u2_guest + 0xC8u) == 0x5Au);   /* (test aid: status +0xC8 = 0x5A = stuck) */
    uint32_t mx = psx_mod_read_half(U2_MAXDMG);
    /* Driver 1 ends the game itself once car 0's damage word reaches its maximum (its mission engine's wreck state 0xFF0, the
     * control lock, the 60-frame countdown): the wrecked car's word is held at maximum - 1 (= 'wrecked' for this binding; the
     * Damage bar stays full) and the core gets Driver 2's totalDamage = MaxPlayerDamage */
    if (mx > 1u) {
        uint32_t d = psx_mod_read_half(U2_CAR0 + 0x17Cu);
        if (d >= mx) psx_mod_write_half(U2_CAR0 + 0x17Cu, (uint16_t)(mx - 1u));
        if (d >= mx - 1u) p->damage = s_u2.max_damage;
    }
    if (mx > 1u && psx_mod_read_half(U2_CAR0 + 0x17Cu) >= mx - 1u && u2_log() && (s_u2.frame % 15) == 0)
        fprintf(stdout, "driver.chicago: U2 C613D2 f%d wrecked: stuck %d (felony %u known %d m11 %d doors %d) exit %u overw %u\n", (int)s_u2.frame, p->stuck,
                (unsigned)psx_mod_read_word(U2_FELONY), (int)psx_mod_read_word(U2_PURSUIT), (int)(int16_t)psx_mod_read_half(U2_CAR0 + 0xCu),
                (int)s_u2.lock_doors, (unsigned)psx_mod_read_word(U2_EXIT), (unsigned)psx_mod_read_word(U2_OVERW));
    {   /* Driver 1's own mission engine (FUN_8006A934 on its block 0x800C6F04): block +0x104 = 0xFF0 (the player's car wrecked)
         * -> player control off 0x80096878 = 1 and +0x110 counts 60 frames down to the game's end 0x8009709C = 1 (the core saw
         * that as wrecked_by_engine). Driver 2 has no such end: while the wreck does not kill (not stuck, no bomb countdown)
         * Driver 1's wreck state is undone each frame (its previous state back, the countdown and the control lock cleared) */
        static uint32_t prev = 2u;
        uint32_t st = psx_mod_read_word(0x800C7008u);
        if (st != 0xFF0u && st != 0x7FFFu) prev = st;
        else if (!p->stuck && !(s_u2.timer[0].flags & TIMER_BOMB_COUNTDOWN) && !s_u2.dying) {
            psx_mod_write_word(0x800C7008u, prev); psx_mod_write_word(0x800C7014u, 0u);
            if (psx_mod_read_word(U2_EXIT) == 0u) psx_mod_write_word(U2_OVERW, 0u);
            p->wrecked_by_engine = 0;
        }
    }
    if (mx > 1u && psx_mod_read_half(U2_CAR0 + 0x17Cu) >= mx - 1u) {   /* handling.c: the wrecked car's pad = handbrake (brake at speed), no steering */
        psx_mod_write_word(U2_CAR0 + 0xF0u, 0); psx_mod_write_word(U2_CAR0 + 0xF4u, 0); psx_mod_write_word(U2_CAR0 + 0xFCu, 1);
    }
}

/* C787 (Infrastructure #305, 04.12., user 03.12.: 'doing burnout on Driver 2 cars does not work smoothly, especially Rio').
 * Included by driver_chicago.c right after chicago/c718/c718_gear.c (uses c718_d2car, chicago_active, fr32).
 *
 * Driver 1's burnout = the wheelspin pad bit (0x20): the pad handler 0x8001FF24 sets car +0x100 and drops it again once the wheel
 * speed passes 0xA2000 (0x8002009C 'lui v0, 0xa' / 0x800200A4 'ori v0, v0, 0x2000'; then the pad becomes accelerate), and
 * StepOneCar 0x8001E1C8 'addiu v0, zero, 0x1b58' forces thrust 7000 at the rear wheels while it spins. Driver 2 has the same
 * rule with per-car numbers (REDRIVER2 handling.c ProcessCarPad: wheelspin off above wheel_speed 452952; wheelforces.c
 * GetFrictionScalesDriver1: thrust = FIXEDH(powerRatio * 5000) while spinning). Our Driver 2 cars got Driver 1's two constants:
 * their normal thrust is Driver 2's (R35 / C35T: THRS 0x800933B8 = powerRatio x 4915 x 1.32 / 7200) and their gears are Driver
 * 2's (C718: 1 -> 2 at ws >> 11 = 343), but the burnout keeps Driver 1's 7000 and its release at 324 (Driver 2: 452952 x 1.32 =
 * 597897 = 292) -> the burnout ends only 19 ws units below Driver 2's first shift: thrust 7000 -> the car's own thrust at the
 * release, then the 1 -> 2 shift's thrust cut (changingGear) a few frames later = a double lurch right after every burnout, and
 * for low-power vans / trucks / buses (powerRatio 2666..3500) a burnout ~1.4 x stronger than their own acceleration.
 * Fix (CHI_C787=1, runtime, default OFF): while the player's car is a Driver 2 car (C718's rule), the three code words carry
 * Driver 2's numbers: spin thrust = THRS x 7200 x 5000 / (4915 x 4096) (= powerRatio x 5000 x 1.32 / 4096; THRS 0 = 7000) and
 * the release at 597897; otherwise (Driver 1 car, switch off) Driver 1's words. Written only when the wanted word differs, from
 * the post-physics hook (FUN_8004C15C entry), so the next frame's pad handler / StepOneCar use them: deterministic (car state +
 * THRS only), replays stay exact. The words are shared by every car: only the player (and Driver 1's mission car 0x17) ever
 * spin there. Test aid CHI_C787_LOG=1: one line per game frame with car 0's burnout state (works with the switch off).
 * M8 / PS1 path: the same three immediates written by the car-select / level-load code from the pack's HNDL powerRatio (guest
 * code words in RAM, no host hook). */
static int c787_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C787"); v = e && *e == '1'; } return v; }
static int c787_logon(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C787_LOG"); v = e && *e == '1'; } return v; }
#define C787_SPIN 0x8001E1C8u                       /* addiu v0, zero, 0x1b58 */
#define C787_RHI  0x8002009Cu                       /* lui   v0, 0xa          */
#define C787_RLO  0x800200A4u                       /* ori   v0, v0, 0x2000   */
static void c787_words(int d2) {
    uint32_t s = psx_mod_read_word(C787_SPIN), h = psx_mod_read_word(C787_RHI), l = psx_mod_read_word(C787_RLO);
    if ((s & 0xFFFF0000u) != 0x24020000u || (h & 0xFFFF0000u) != 0x3C020000u || (l & 0xFFFF0000u) != 0x34420000u) return;   /* unknown: hands off */
    uint32_t ws = 0x24021B58u, wh = 0x3C02000Au, wl = 0x34422000u;
    if (d2) {
        uint32_t thrs = psx_mod_read_word(0x800933B8u);
        int32_t spin = thrs ? (int32_t)(((uint64_t)thrs * 7200u * 5000u + 4915u * 2048u) / (4915u * 4096u)) : 7000;
        if (spin < 1000) spin = 1000;
        if (spin > 30000) spin = 30000;
        ws = 0x24020000u | (uint32_t)spin;
        wh = 0x3C020009u; wl = 0x34421F89u;             /* 597897 = 0x91F89 = Driver 2's 452952 x 1.32 */
    }
    if (s != ws) psx_mod_write_code_word(C787_SPIN, ws);
    if (h != wh) psx_mod_write_code_word(C787_RHI, wh);
    if (l != wl) psx_mod_write_code_word(C787_RLO, wl);
}
static void c787_post_physics(void) {
    if (c787_on() && psx_mod_game_started()) c787_words(c718_d2car());
    if (c787_logon() && psx_mod_game_started()) {
        static uint32_t last = 0xFFFFFFFFu;
        uint32_t c = 0x8009B0A4u, fc = psx_mod_read_word(0x800970D8u);
        if (fc == last) return;
        last = fc;
        fprintf(stdout, "driver.chicago: C787 f%u x %d z %d y %d dir %d thr %d hb %d spin %d ws %d spd %d rs %d revs %u g %u cg %u smoke %u p0 %u p1 %u d2 %d w %08X\n",
                (unsigned)fc, (int)fr32(c + 0x18u), (int)fr32(c + 0x20u), (int)fr32(c + 0x1Cu), (int)fr32(c + 0xF8u), (int)fr32(c + 0xF0u),
                (int)fr32(c + 0xFCu), (int)fr32(c + 0x100u), (int)(fr32(c + 0x104u) >> 11), (int)fr32(c + 0x108u), (int)fr32(c + 0x110u),
                (unsigned)psx_mod_read_half(c + 0x180u), (unsigned)psx_mod_read_byte(c + 0x184u), (unsigned)psx_mod_read_byte(c + 0x185u),
                (unsigned)psx_mod_read_word(0x8009742Cu), (unsigned)psx_mod_read_half(0x800BD498u + 0x14u),
                (unsigned)psx_mod_read_half(0x800BD498u + 0x84u + 0x14u), c718_d2car(), (unsigned)psx_mod_read_word(C787_SPIN));
    }
}

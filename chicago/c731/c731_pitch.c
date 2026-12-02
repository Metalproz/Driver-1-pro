/* C731 (Infrastructure #275, 29.11., user probe 67: 'the damage sound is way too fast / high pitched compared to original Driver 1
 * when hitting walls / objects (not cars!)'). Included by driver_chicago.c before C581 (used by c581_keyon, c669_step, c688c_key).
 * Measured (runner c731_hit, Take a Ride, throttle into the buildings beside the road; c731_spu bank-0 bytes):
 *  - the samples are Driver 1's: crash = bank 0 s0 (0x1010, 14096 B, 11025 Hz, md5 54966c38) and the wall thump = s11 (0x24340,
 *    2976 B, 22050 Hz, md5 3be00aba) byte-identical in Miami / Chicago / Havana; the thump keys at Driver 1's own pitch (0xC8 =
 *    StepOneCar 0x8001E514's arg 400) with the Pro switches on and off;
 *  - Driver 1 keys the crash for a wall hit (StepOneCar 0x8001DCB8, impact > 30000) at the fixed pitch arg 0x1000 (1.0); the Pro
 *    path re-pitches it to Driver 2's CollisionSound rule impact % 1024 + 3584 (0.875 .. 1.125: C669 at the key-on, C688's
 *    'nearer crash' re-key, C581's damage key-on in Driver 2 maps) - the only difference of a wall crash vs build-release.
 * CHI_C731=1 (runtime, default OFF): a crash of the PLAYER's car that is not a car-car hit (channel 2's position within 2000 units
 * of the player car, no other car within 1600 units of it) keeps Driver 1's pitch arg 0x1000; car-car crashes keep Driver 2's
 * rule. Driver 2 basis: REDRIVER2 gamesnd.c CollisionSound (one rule for both) - deviation (user rule): walls / objects as Driver 1.
 * M8: host-only like C669 / C688 (PS1 path: the same distance test in the channel-2 path, ~20 guest words). */
static int c731_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C731"); v = e && *e == '1'; } return v; }
static uint32_t s731_wall, s731_car;
static int c731_wall(void) {
    if (!c731_on()) return 0;
    const uint32_t car0 = 0x8009B0A4u, ch2 = 0x800BD498u + 0x84u * 2u;
    int64_t px = (int32_t)psx_mod_read_word(car0 + 0x18u), pz = (int32_t)psx_mod_read_word(car0 + 0x20u);
    int64_t cx = (int32_t)psx_mod_read_word(ch2 + 0x60u), cz = (int32_t)psx_mod_read_word(ch2 + 0x68u);
    if ((cx - px) * (cx - px) + (cz - pz) * (cz - pz) > 2000LL * 2000LL) { s731_car++; return 0; }   /* not the player's crash */
    for (uint32_t i = 1; i < 22u; i++) {
        uint32_t c = car0 + 0x18Cu * i;
        int64_t x = (int32_t)psx_mod_read_word(c + 0x18u), z = (int32_t)psx_mod_read_word(c + 0x20u);
        if (!x && !z) continue;
        if ((x - px) * (x - px) + (z - pz) * (z - pz) < 1600LL * 1600LL) { s731_car++; return 0; }   /* another car at the player */
    }
    s731_wall++;
    { static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_C688_LOG"); lg = e && *e == '1'; }
      if (lg) fprintf(stdout, "driver.chicago: C731 wall / object crash: Driver 1 pitch 4096 (%u wall, %u car)\n", (unsigned)s731_wall, (unsigned)s731_car); }
    return 1;
}
/* the pitch arg of a crash key-on: Driver 1's 0x1000 for a wall / object crash of the player (C731), else the caller's */
static uint32_t c731_pitch(uint32_t d2) { return c731_wall() ? 4096u : d2; }

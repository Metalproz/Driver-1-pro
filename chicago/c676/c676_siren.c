/* C676 (Infrastructure #239 26.11., user probe 61 snapshot 192720: 'choosing the Rio police car in Driver 1's Miami, its siren
 * does not work properly'). Included at the end of driver_chicago.c; hooks in d1pack_sound_vblank (Driver 1 maps only).
 *
 * Cause: a police pack as the player's car takes Driver 1's player cop mode (C157b, COPF -> 0x80096840): FUN_8004C438 keys
 * channel 4 on bank 0 entry 4 at the level start and FUN_8004CF50 drives it every frame with FUN_8004DDA8(4, .., volume 1000 /
 * -10000 by R1, pitch 0x1000) = a FIXED pitch. In a Driver 1 map entry 4 is Driver 1's siren sample 4 (1,920 B loop, 0.17 s):
 * Driver 1 makes its wail only by sweeping the pitch of the AI cop channels 5 / 6 (0x8004CA5C), so the player's channel plays
 * the bare 0.17 s loop as a flat buzz. In a Driver 2 city entry 4 holds the city's Driver 2 siren (C137), whose sample already
 * contains the wail, so the same fixed pitch sounds right there.
 * Driver 2 (gamesnd.c StartPlayerCarSounds / CarHasSiren): the player's police car plays the level's cop siren (VOICES bank
 * SBK_COP_SIREN_START + city, sample 0) on its own channel at pitch 4096 (fixed), volume by horn.on (UpdatePlayerSounds:
 * SetChannelPosition3(.., 0, 4096, 0) while on).
 * Fix (CHI_C676=1, runtime, default OFF): a Driver 2 police pack (INFO game 2, flags & 1; + C575's siren specials) in a Driver 1
 * map gets its own city's Driver 2 cop siren (assets/<city>/car_sfx.bin kind 3, 8 kHz loop: Chicago / Las Vegas bank 69, Havana
 * 70, Rio 71) placed where its horn would go (police packs have no horn: R1 = the siren) as table slot 27, and channel 4 is
 * restarted on slot 27 whenever Driver 1 keys it on entry 4 in player cop mode. Driver 1's AI cops keep Driver 1's swept siren
 * (entry 4, channels 5 / 6). Driver 1 police packs keep Driver 1's own behaviour. Host-only (M8 list: SPU upload of the pack
 * city's siren + one table slot + the channel-4 sample word, the same shape as C176's pack horn). */
static int c676_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C676"); v = e && *e == '1'; }
    return v;
}
static uint8_t* s_c676_buf;
static uint32_t s_c676_sz, s_c676_rate, s_c676_loop;
static int s_c676_city = -1, s_c676_logs;
static int c676_want(void) { return c676_on() && pack_game() == 2 && (pack_is_police() || pack_is_siren_special()); }
static int c676_load(int city) {
    if (city == s_c676_city) return s_c676_buf != NULL;
    s_c676_city = city;
    free(s_c676_buf); s_c676_buf = NULL; s_c676_sz = 0;
    if (city < 0 || city >= D2C_N) return 0;
    char path[256];
    snprintf(path, sizeof path, "%s%scar_sfx.bin", ASSET_ROOT, s_d2c[city].dir);
    FILE* f = fopen(path, "rb");
    if (!f) { fprintf(stdout, "driver.chicago: C676 %s missing: Driver 1's siren kept\n", path); return 0; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t* d = n > 8 && n < (1 << 20) ? (uint8_t*)malloc((size_t)n) : NULL;
    if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(d); return 0; }
    fclose(f);
    uint32_t mg, cnt; memcpy(&mg, d, 4); memcpy(&cnt, d + 4, 4);
    if (mg != SFX_V2_MAGIC || cnt == 0u || cnt > 48u || 8u + 20u * cnt + 28u > (uint32_t)n) { free(d); return 0; }
    uint32_t dp = 8u + 20u * cnt + 28u;
    for (uint32_t i = 0; i < cnt; i++) {
        int32_t h[5]; memcpy(h, d + 8u + 20u * i, 20);
        if (h[2] <= 0 || dp + (uint32_t)h[2] > (uint32_t)n) break;
        if (h[1] == 3) {                                       /* kind 3 = the city's cop siren */
            s_c676_buf = (uint8_t*)malloc((size_t)h[2]);
            if (!s_c676_buf) break;
            memcpy(s_c676_buf, d + dp, (size_t)h[2]);
            s_c676_sz = (uint32_t)h[2]; s_c676_loop = (uint32_t)h[3]; s_c676_rate = (uint32_t)h[4];
            fprintf(stdout, "driver.chicago: C676 pack siren = %s's Driver 2 siren (bank %d, %u B @%u Hz)\n",
                    s_d2c[city].name, (int)h[0], (unsigned)s_c676_sz, (unsigned)s_c676_rate);
            break;
        }
        dp += ((uint32_t)h[2] + 15u) & ~15u;
    }
    free(d);
    return s_c676_buf != NULL;
}
/* d1pack_sound_vblank's placement: the 'horn' sample of a police pack = its city's siren (C676 on), else unchanged */
static void c676_pack_siren(const uint8_t** smp, uint32_t* sz, uint32_t* rate, uint32_t* loop) {
    if (!c676_want()) return;
    uint32_t n; const uint8_t* c = pack_chunk("INFO", &n);
    if (!c || n < 8u || !c676_load((int)le32(c + 4))) return;
    *smp = s_c676_buf; *sz = s_c676_sz; *rate = s_c676_rate; *loop = s_c676_loop;
    c851_pack_siren(smp, sz, rate, loop);            /* C851 (#361): a siren special's own siren (C676's buffer stays loaded: c676_active) */
}
/* the siren in slot 27 and the player in cop mode: Driver 1's horn-hold rule (C191) must not touch channel 4 */
static int c676_active(uint32_t at) {
    return at > 1u && c676_want() && s_c676_buf && psx_mod_read_word(SFX_TAB + 16u * 27u) == at && psx_mod_read_word(0x80096840u) != 0u;
}
/* channel 4 keyed by Driver 1 on entry 4 (its siren) in player cop mode -> restarted on slot 27 (the pack city's siren) */
static void c676_retarget(uint32_t at) {
    if (!c676_active(at)) return;
    uint32_t c4 = 0x800BD498u + 0x84u * 4u, e4 = psx_mod_read_word(SFX_TAB + 16u * 4u);
    if (!e4 || psx_mod_read_word(c4 + 0x1Cu) != e4) return;
    int live = s_sx_live; s_sx_live = 1;
    sx_restart(4u, 27u);
    s_sx_live = live;
    if (s_c676_logs++ < 6)
        fprintf(stdout, "driver.chicago: C676 player siren: channel 4 entry 4 (0x%05X) -> slot 27 (0x%05X, %u Hz)\n",
                (unsigned)e4, (unsigned)at, (unsigned)psx_mod_read_word(SFX_TAB + 16u * 27u + 12u));
}

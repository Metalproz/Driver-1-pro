/* C604 / C600 / C607 runtime words (Infrastructure #201, 22.11.; user probe 56 F16 / F11 / F19 + F15). The fixes are exe groups in
 * exe_patches.py (CHI_C604_EXE: C344 code B, near-band water tiles keep Driver 1's back OT slot; CHI_C607_EXE: C255's tile OT block
 * with Driver 2's grass class, +128 slots) = the PS1-native form. Until a generate window compiles them natively, a private /
 * probe exe carrying them does NOT change the build's native code (the text guard's reference is the local exe), so the same
 * words are written here as code words (psx_mod_write_code_word -> those functions run interpreted) in a Driver 2 city
 * (0x8009788C = 1), Driver 1's / C344's / C255's words everywhere else. CHI_C604=1 (water), CHI_C607=1 (grass); default OFF.
 * A word set is written only while the target holds exactly the other set (another group's patch there: left alone, logged). */
static const uint32_t s_c604_old[42] = {
    0x26310001u, 0x1420FD05u, 0x00000000u, 0x08009D5Fu, 0x00000000u, 0x8F890DC0u, 0x8F8DD26Cu,
    0x0240C821u, 0x97CA0002u, 0x11A00017u, 0x31AE01FFu, 0x314A0400u, 0x11400003u, 0x00000000u,
    0x000D7242u, 0x31CE01FFu, 0x324A0008u, 0x8FA80020u, 0x11400008u, 0x8D2B0004u, 0x266AFFFCu,
    0x15400005u, 0x8F8AD230u, 0x00000000u, 0x11400002u, 0x00000000u, 0x000D7482u, 0x010E4021u,
    0x29011000u, 0x14200002u, 0x00085080u, 0x240A3FFCu, 0x016AC821u, 0x03E00008u, 0x00000000u,
    0x0C00A077u, 0x3C030900u, 0x8F220000u, 0x8D240000u, 0x00431025u, 0xAC820000u, 0xAF240000u };
static const uint32_t s_c604_new[42] = {
    0x26310001u, 0x1420FD05u, 0x00000000u, 0x08009D5Fu, 0x00000000u, 0x8F890DC0u, 0x8F8DD26Cu,
    0x8FCA0000u, 0x11A00018u, 0x8D2B0004u, 0x8FA80020u, 0x000A7040u, 0x000A0940u, 0x05C00011u,
    0x240A41E0u, 0x04210003u, 0x31AE01FFu, 0x000D7242u, 0x31CE01FFu, 0x324A0008u, 0x11400007u,
    0x266AFFFCu, 0x15400005u, 0x8F8AD230u, 0x00000000u, 0x11400002u, 0x00000000u, 0x000D7482u,
    0x010E4021u, 0x31080FFFu, 0x00085080u, 0x03E00008u, 0x016AC821u, 0x03E00008u, 0x0240C821u,
    0x0C00A077u, 0x3C030900u, 0x8F220000u, 0x8D240000u, 0x00431025u, 0xAC820000u, 0xAF240000u };
static const uint32_t s_c607_old[31] = {
    0x94C90000u, 0x000710C3u, 0x31292000u, 0x11200005u, 0x9783D260u, 0x9789D262u, 0x38630280u,
    0x08009CDDu, 0x39290180u, 0x9783D264u, 0x9789D266u, 0x38630180u, 0x392900C0u, 0x00431821u,
    0x00494821u, 0x24420032u, 0x28611000u, 0x14200002u, 0xAFA30010u, 0xAFB40010u, 0x29211000u,
    0x14200002u, 0xAFA90014u, 0xAFB40014u, 0x28411000u, 0x14200002u, 0xAFA20018u, 0xAFB40018u,
    0x00000000u, 0x00000000u, 0x00000000u };
static const uint32_t s_c607_new[31] = {
    0x8CC10000u, 0x000710C3u, 0x30292000u, 0x11200005u, 0x9783D260u, 0x9789D262u, 0x38630280u,
    0x08009CDDu, 0x39290180u, 0x9783D264u, 0x9789D266u, 0x38630180u, 0x392900C0u, 0x00010CC2u,
    0x30210080u, 0x00411021u, 0x00431821u, 0x00494821u, 0x24420032u, 0x28611000u, 0x14200002u,
    0xAFA30010u, 0xAFB40010u, 0x29211000u, 0x14200002u, 0xAFA90014u, 0xAFB40014u, 0x28411000u,
    0x14200002u, 0xAFA20018u, 0xAFB40018u };
static void c604_words(const char* tag, uint32_t at, const uint32_t* oldw, const uint32_t* neww, int n, int want) {
    const uint32_t* from = want ? oldw : neww; const uint32_t* to = want ? neww : oldw;
    int same_to = 1, same_from = 1;
    for (int i = 0; i < n; i++) {
        uint32_t w = psx_mod_read_word(at + 4u * (uint32_t)i);
        if (w != to[i]) same_to = 0;
        if (w != from[i]) same_from = 0;
    }
    if (same_to) return;
    if (!same_from) {
        static int warned[2];
        int k = tag[3] == '4' ? 0 : 1;
        if (!warned[k]++) fprintf(stdout, "driver.chicago: %s words at %08X are neither Driver 1's nor ours - left alone\n", tag, (unsigned)at);
        return;
    }
    for (int i = 0; i < n; i++) if (from[i] != to[i]) psx_mod_write_code_word(at + 4u * (uint32_t)i, to[i]);
    fprintf(stdout, "driver.chicago: %s %s\n", tag, want ? "on (Driver 2 city)" : "off (Driver 1 words)");
}
#include "c604_lair.c"
/* C548 tile back-face cull (#201 r2, exe groups NCM / NCF / NCN of devtest/infra201/design, Driver 2 tile.c NCLIP): gate word NCW
 * 0x80093EF0 (byte 0 mid band, 1 far / quad path, 2 near; 0x1F = cull, 0 = Driver 1). CHI_C548_NCW=<hex> (e.g. 1F1F1F; default
 * OFF = never written) in a Driver 2 city, 0 elsewhere. Needs an exe with those groups (else the word is unused zero block). */
static void c548_ncw_frame(void) {
    static int on = -1; static uint32_t val;
    if (on < 0) { const char* e = getenv("CHI_C548_NCW"); on = e && *e && *e != '0'; if (on) val = (uint32_t)strtoul(e, NULL, 16) & 0x00FFFFFFu; }
    if (!on) return;
    uint32_t want = psx_mod_read_word(0x8009788Cu) == 1u && !chi_c642_mirr() ? val : 0u;   /* #215 C642: no tile cull while MIRROR (sign) */
    if (psx_mod_read_word(0x80093EF0u) != want) psx_mod_write_word(0x80093EF0u, want);
}
static void c604_frame(void) {
    c604_lair_frame();                                /* C604 lair (#201, CHI_C604_LAIR) */
    c548_ncw_frame();                                 /* C548 tile cull gate (#201 r2, CHI_C548_NCW) */
    static int w = -1, g = -1;
    if (w < 0) { const char* e = getenv("CHI_C604"); w = e && *e == '1'; e = getenv("CHI_C607"); g = e && *e == '1'; }
    if (!w && !g) return;
    int d2 = psx_mod_read_word(0x8009788Cu) == 1u;
    if (w) c604_words("C604 near-band water slot", 0x800281C8u, s_c604_old, s_c604_new, 42, d2);
    if (g) c604_words("C607 grass tile bias", 0x80027340u, s_c607_old, s_c607_new, 31, d2);
}

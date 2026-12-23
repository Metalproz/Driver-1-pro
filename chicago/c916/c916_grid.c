/* C916 (#423; notes in c916_ground.c): the C255BIL caves' words with the full-precision along-row step. old = c255bil (exe_patches.py),
 * new = devtest/infra423/tools/c916k.py (asm text: NOTES 'C916'). BSET 0x8007B08C.. (twist G + first remainder), BOFF 0x800785FC.. (zeroes them too),
 * BROW 0x800783B0.. (S += G, step = S >> 4; S = 16 x step + 8; gate 0: skipped), its last 3 words at 0x8007B14C (0x80078440.. is C239F's). */
static const uint32_t k_c916[][3] = {
    { 0x800783B0u, 0x97A20000u, 0x8F81D274u },    { 0x800783B4u, 0x97A10018u, 0x87A20006u },
    { 0x800783B8u, 0x00000000u, 0x10200019u },    { 0x800783BCu, 0x00411021u, 0x87A10018u },
    { 0x800783C0u, 0xA7A20000u, 0x87A4000Eu },    { 0x800783C4u, 0x97A20002u, 0x00411021u },
    { 0x800783C8u, 0x97A1001Au, 0x87A1001Au },    { 0x800783CCu, 0x00000000u, 0xA7A20006u },
    { 0x800783D0u, 0x00411021u, 0x00021103u },    { 0x800783D4u, 0xA7A20002u, 0xA7A20000u },
    { 0x800783D8u, 0x97A20004u, 0x00812021u },    { 0x800783DCu, 0x97A1001Cu, 0x87A2002Eu },
    { 0x800783E0u, 0x00000000u, 0x87A1001Cu },    { 0x800783E4u, 0x00411021u, 0xA7A4000Eu },
    { 0x800783E8u, 0xA7A20004u, 0x00042103u },    { 0x800783ECu, 0x97A20010u, 0xA7A40002u },
    { 0x800783F0u, 0x97A1001Eu, 0x00411021u },    { 0x800783F4u, 0x00000000u, 0xA7A2002Eu },
    { 0x800783F8u, 0x00411021u, 0x00021103u },    { 0x800783FCu, 0xA7A20010u, 0xA7A20004u },
    { 0x80078400u, 0x97A20012u, 0x97A20010u },    { 0x80078404u, 0x97A1002Cu, 0x97A1001Eu },
    { 0x80078408u, 0x00000000u, 0x97A40012u },    { 0x8007840Cu, 0x00411021u, 0x00411021u },
    { 0x80078410u, 0xA7A20012u, 0x97A1002Cu },    { 0x80078414u, 0x97A20008u, 0xA7A20010u },
    { 0x80078418u, 0x00000000u, 0x00812021u },    { 0x8007841Cu, 0x0322C821u, 0xA7A40012u },
    { 0x80078420u, 0x01E37821u, 0x97A20008u },    { 0x80078424u, 0x97A2000Au, 0x01E37821u },
    { 0x80078428u, 0x97A30016u, 0x0322C821u },    { 0x8007842Cu, 0x0302C021u, 0x97A2000Au },
    { 0x80078430u, 0x97A20014u, 0x97A30016u },    { 0x80078434u, 0x02238821u, 0x0801EC53u },
    { 0x80078438u, 0x08009F13u, 0x0302C021u },    { 0x800785FCu, 0xA7A00018u, 0xAFA00018u },
    { 0x80078600u, 0xA7A0001Au, 0xAFA0001Cu },    { 0x80078604u, 0xA7A0001Cu, 0xAFA0002Cu },
    { 0x80078608u, 0xA7A0001Eu, 0xA7A00006u },    { 0x8007860Cu, 0xA7A0002Cu, 0xA7A0000Eu },
    { 0x80078610u, 0x08009E95u, 0x08009E95u },    { 0x80078614u, 0x30A200FFu, 0x30A200FFu },
    { 0x8007B08Cu, 0x8F88D274u, 0x8F88D274u },    { 0x8007B090u, 0x308900FFu, 0x308900FFu },
    { 0x8007B094u, 0x1100F559u, 0x1100F559u },    { 0x8007B098u, 0x000948C0u, 0x000948C0u },
    { 0x8007B09Cu, 0x01274821u, 0x01274821u },    { 0x8007B0A0u, 0x00045142u, 0x00045142u },
    { 0x8007B0A4u, 0x314A07F8u, 0x314A07F8u },    { 0x8007B0A8u, 0x01475021u, 0x01475021u },
    { 0x8007B0ACu, 0x00045B42u, 0x00045B42u },    { 0x8007B0B0u, 0x316B07F8u, 0x316B07F8u },
    { 0x8007B0B4u, 0x01675821u, 0x01675821u },    { 0x8007B0B8u, 0x00046602u, 0x00046602u },
    { 0x8007B0BCu, 0x000C60C0u, 0x000C60C0u },    { 0x8007B0C0u, 0x01876021u, 0x01876021u },
    { 0x8007B0C4u, 0x856D0000u, 0x856D0000u },    { 0x8007B0C8u, 0x858E0000u, 0x858E0000u },
    { 0x8007B0CCu, 0x854F0000u, 0x854F0000u },    { 0x8007B0D0u, 0x85380000u, 0x85380000u },
    { 0x8007B0D4u, 0x01AE6823u, 0x01AE6823u },    { 0x8007B0D8u, 0x000D6883u, 0x01F87823u },
    { 0x8007B0DCu, 0x01F87823u, 0x01AF6823u },    { 0x8007B0E0u, 0x000F7883u, 0xA7AD0018u },
    { 0x8007B0E4u, 0x01AF6823u, 0x000F7880u },    { 0x8007B0E8u, 0x000D6883u, 0x25EF0008u },
    { 0x8007B0ECu, 0xA7AD0018u, 0xA7AF0006u },    { 0x8007B0F0u, 0x856D0002u, 0x856D0002u },
    { 0x8007B0F4u, 0x858E0002u, 0x858E0002u },    { 0x8007B0F8u, 0x854F0002u, 0x854F0002u },
    { 0x8007B0FCu, 0x85380002u, 0x85380002u },    { 0x8007B100u, 0x01AE6823u, 0x01AE6823u },
    { 0x8007B104u, 0x000D6883u, 0x01F87823u },    { 0x8007B108u, 0x01F87823u, 0x01AF6823u },
    { 0x8007B10Cu, 0x000F7883u, 0xA7AD001Au },    { 0x8007B110u, 0x01AF6823u, 0x000F7880u },
    { 0x8007B114u, 0x000D6883u, 0x25EF0008u },    { 0x8007B118u, 0xA7AD001Au, 0xA7AF000Eu },
    { 0x8007B11Cu, 0x856D0004u, 0x856D0004u },    { 0x8007B120u, 0x858E0004u, 0x858E0004u },
    { 0x8007B124u, 0x854F0004u, 0x854F0004u },    { 0x8007B128u, 0x85380004u, 0x85380004u },
    { 0x8007B12Cu, 0x01AE6823u, 0x01AE6823u },    { 0x8007B130u, 0x000D6883u, 0x01F87823u },
    { 0x8007B134u, 0x01F87823u, 0x01AF6823u },    { 0x8007B138u, 0x000F7883u, 0xA7AD001Cu },
    { 0x8007B13Cu, 0x01AF6823u, 0x000F7880u },    { 0x8007B140u, 0x000D6883u, 0x25EF0008u },
    { 0x8007B144u, 0xA7AD001Cu, 0x0801E169u },    { 0x8007B148u, 0x0801E169u, 0xA7AF002Eu },
    { 0x8007B14Cu, 0x00000000u, 0x97A20014u },    { 0x8007B150u, 0x8FB10014u, 0x08009F13u },
    { 0x8007B154u, 0x8FB00010u, 0x02238821u },
};
static void c916_frame(void) {                                               /* every frame: a rewind / state load brings other code words */
    static int mode = 0, bad = 0;
    const int n = (int)(sizeof k_c916 / sizeof k_c916[0]);
    if (bad || !c916_on()) return;
    int want = d2_city() >= 0 && !(c916_ab() & 1);
    if (psx_mod_read_word(k_c916[0][0]) == k_c916[0][1 + want] && psx_mod_read_word(k_c916[n - 1][0]) == k_c916[n - 1][1 + want] && mode == want) return;
    for (int i = 0; i < n; i++) {
        uint32_t w = psx_mod_read_word(k_c916[i][0]);
        if (w != k_c916[i][1] && w != k_c916[i][2]) {
            bad = 1;
            fprintf(stdout, "driver.chicago: C916 near grid: unexpected word %08x at %08x, left alone\n", (unsigned)w, (unsigned)k_c916[i][0]);
            fflush(stdout);
            return;
        }
    }
    for (int i = 0; i < n; i++)
        if (psx_mod_read_word(k_c916[i][0]) != k_c916[i][1 + want]) psx_mod_write_code_word(k_c916[i][0], k_c916[i][1 + want]);
    mode = want;
    fprintf(stdout, "driver.chicago: C916 near grid: %s\n", want ? "ends on its corners (Driver 2 city)" : "C255 words");
    fflush(stdout);
}

/* C851 (Infrastructure #361, 10.12.; included by driver_chicago.c after c335_coplight.c): the player's emergency vehicle in
 * Driver 2's own siren and its flashes on its own lamps. CHI_C851=1 (runtime, default OFF); data assets/cars/c851_siren.bin
 * (package CHI_C851_PKG=1, chicago/c851/c851_data.py; test aid CHI_C851_FILE=path).
 * User probe 77 (10.12.): 'picking the ambulance from Las Vegas the siren is wrong ... the location of the lights need to be
 * adjusted'; 'same for the firetruck in Chicago'; a police pack's red / blue flashes hang ahead of the car.
 * Causes: C575 (#191) gave the siren specials C157b's player cop mode = the city's COP siren (bank-0 entry 4) and Driver 1's
 * light bar at COPP = a roof point measured from the body, z clamped to 0..255 (exe COPCV: andi 0xff): the ambulance's lamps
 * sit at its rear box corners, the fire truck's over the cab front, the police packs' bar at z 6-45, all outside that point.
 * Driver 2 (REDRIVER2):
 *  - gamesnd.c CarHasSiren: special model 8 (Chicago fire truck), 9 (Las Vegas ambulance), 10 (Rio fire truck) = SOUND_BANK_SFX
 *    sample 12, the level's special-siren bank (LoadLevelSFX: Chicago / Rio lump 67 SBK_ID_SPECIAL_SIREN1, Las Vegas lump 68
 *    SPECIAL_SIREN2); StartPlayerCarSounds keys it on the player's 3rd channel, UpdatePlayerSounds pitch 4096 / volume by horn.on.
 *  - cosmetic.c AddCopCarLight: lamps at cog + policeLight (x + xpos1[pos] per side, mirrored), coplife pulse; cog as for every
 *    car light -> the package converts policeLight like the pack's own head light (c851_data.py).
 * Here:
 *  (1) siren: a siren special pack in a Driver 2 city: the pack city's special siren is uploaded behind the city's cop siren in
 *      C137's freed Driver 1 horn block (18,352 B) and the player's siren channel 4 (Driver 1 keys it on entry 4) is restarted
 *      on it (C504's way: start address + rate + key-on, entry 4 / the AI cops' channels 5 / 6 keep the cop siren). Rio's city
 *      siren (12,336 B) leaves 6,016 B: SIREN1 (10,128 B) does not fit there -> its 4,700-Hz copy (5,950 B, package) is used. Driver 1 maps:
 *      C676's pack-siren placement takes the special siren instead of the city's cop siren (c851_pack_siren).
 *  (2) lamps: car 0's bar flares (FUN_80043FDC from FUN_80046000, ra 0x800461B4) of a Driver 2 police pack / siren special
 *      with lamp data go to its lamp point: x = lamp x + Driver 1's / the city's x cycle offset (|x| - the table's smallest),
 *      sign kept (x 0 = Havana / Rio's centre stays 0), y / z = the lamp's. Driver 1's flare look, colours, pulse unchanged.
 *  (3) a TAKEN siren special (C204 take model 5 = the special slot, the city's CarHasSiren model loaded): C735's taken-police
 *      rule extends to it (chi_c851_spc_siren: player-cop flag while driven, R1 = siren), its siren / lamp as (1) / (2) with
 *      the city's special (lamp row of the city's non-twin pack of that model: the same converter row as the resident special).
 *      While any taken car is driven the own pack's lamp / siren are not applied.
 * AI cops, Driver 1 packs and every other car: untouched. Host-only (M8 list: PS1 path = the same data on the CD, a guest
 * branch in FUN_80046000 for car 0 reading a lamp word, the SPU upload + channel-4 sample word from guest code). */
static int c851_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C851"); v = e && *e == '1'; } return v; }
static uint8_t* s_c851; static uint32_t s_c851_n; static int s_c851_tried;
static int c851_load(void) {
    if (s_c851_tried) return s_c851 != NULL;
    s_c851_tried = 1;
    char path[256]; const char* e = getenv("CHI_C851_FILE");
    if (e && *e) snprintf(path, sizeof path, "%s", e); else snprintf(path, sizeof path, "%scars/c851_siren.bin", ASSET_ROOT);
    FILE* f = fopen(path, "rb");
    if (f) {
        fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
        if (sz > 16 && sz < (1 << 20) && (s_c851 = (uint8_t*)malloc((size_t)sz)) != NULL) s_c851_n = (uint32_t)fread(s_c851, 1, (size_t)sz, f);
        fclose(f);
        if (s_c851 && (s_c851_n < 16u || memcmp(s_c851, "C851", 4))) { free(s_c851); s_c851 = NULL; s_c851_n = 0; }
    }
    fprintf(stdout, "driver.chicago: C851 siren / lamp data %s (%u bytes)\n", s_c851 ? "loaded" : "missing", (unsigned)s_c851_n); fflush(stdout);
    return s_c851 != NULL;
}
/* (3) the current Driver 2 city's special is a CarHasSiren special (Chicago 8, Las Vegas 9, Rio 10) */
static int c851_city_spc(void) {
    int c = d2_city();
    if (c < 0 || !s_spc_valid) return 0;
    return (c == 0 && s_spc_cur == 8u) || (c == 2 && s_spc_cur == 9u) || (c == 3 && s_spc_cur == 10u);
}
/* C204 c735_take: a taken car of model m gets the player-cop flag (model 5 = the special slot) */
int chi_c851_spc_siren(int m) { return c851_on() && m == 5 && c851_city_spc(); }
static int c851_taken_spc(void) { return c851_on() && chi_c204_player_model() == 5 && c851_city_spc(); }
/* the player's Driver 2 police pack or siren special (C157b / C575 player cop mode), not while a taken car is driven */
static int c851_pack_ok(void) {
    return c851_on() && !chi_c204_player_model() && pack_active() && pack_game() == 2 && (pack_is_police() || pack_is_siren_special());
}
/* its lamp point (x = the + side) or NULL */
static const int16_t* c851_lamp(int taken) {
    static int idx = -2, twin = -1; static const int16_t* hit;
    int key = taken ? -100 - (int)s_spc_cur * 4 - d2_city() : s_car_sel;
    if (idx == key && twin == s_pack_c210) return hit;
    idx = key; twin = s_pack_c210; hit = NULL;
    if (!c851_load()) return NULL;
    char stem[32] = { 0 };
    if (taken) {
        static const char* const nm[4] = { "chicago", "havana", "vegas", "rio" };
        snprintf(stem, sizeof stem, "d2_%s_m%02u", nm[d2_city() & 3], (unsigned)s_spc_cur);
    } else {
        if (key < 0 || key >= s_cars_n) return NULL;
        size_t l = strcspn(s_cars[key].file, ".");
        if (l + 3u >= sizeof stem) return NULL;
        memcpy(stem, s_cars[key].file, l);
        if (s_pack_c210) memcpy(stem + l, "_x", 3);
    }
    uint32_t nl = (uint32_t)le32(s_c851 + 8);
    for (uint32_t i = 0; i < nl && 16u + 32u * (i + 1u) <= s_c851_n; i++) {
        const uint8_t* r = s_c851 + 16u + 32u * i;
        if (!strncmp((const char*)r, stem, 24)) { hit = (const int16_t*)(r + 24); break; }
    }
    fprintf(stdout, "driver.chicago: C851 lamp of %s: %s", stem, hit ? "" : "none (C157b's roof point stays)\n");
    if (hit) fprintf(stdout, "x %d y %d z %d\n", (int)hit[0], (int)hit[1], (int)hit[2]);
    fflush(stdout);
    return hit;
}
/* (2) c305_light_body, car 0's bar flare (a0 = the stack SVECTOR FUN_80046000 just filled) */
static void c851_bar(struct CPUState* cpu) {
    if (cpu->gpr[31] != 0x800461B4u || cpu->gpr[5] != 0u) return;
    if (c851_on() && chi_c204_player_model() == 1) {        /* a TAKEN traffic cop car (C204 model 1): the resident cops' bar
                                                              * (COPW, as every AI cop) - not the loaded pack's COPP (user snaps
                                                              * 210048 / 49: an ambulance pack's roof point on a taken cop car) */
        uint32_t w = psx_mod_read_word(0x800933A8u), p = cpu->gpr[4];
        psx_mod_write_half(p + 2u, (uint16_t)(int16_t)(-164 + (int16_t)(w >> 16)));
        psx_mod_write_half(p + 4u, (uint16_t)(w & 0xFFu));
        return;
    }
    int taken = c851_taken_spc();
    if (!taken && !c851_pack_ok()) return;
    const int16_t* L = c851_lamp(taken);
    if (!L) return;
    uint32_t p = cpu->gpr[4];
    int32_t x = (int16_t)psx_mod_read_half(p), ax = x < 0 ? -x : x, tmin = 255;
    for (uint32_t k = 0; k < 8u; k++) { int32_t b = psx_mod_read_byte(0x8008A8D8u + k); if (b < tmin) tmin = b; }
    int32_t nx = ax ? L[0] + (ax > tmin ? ax - tmin : 0) : 0;
    psx_mod_write_half(p, (uint16_t)(int16_t)(x < 0 ? -nx : nx));
    psx_mod_write_half(p + 2u, (uint16_t)L[1]);
    psx_mod_write_half(p + 4u, (uint16_t)L[2]);
}
/* the special siren of the pack's Driver 2 city */
static int c851_siren_of(int taken, uint32_t lim, const uint8_t** smp, uint32_t* sz, uint32_t* rate) {
    uint32_t n; const uint8_t* c = pack_chunk("INFO", &n);
    if ((!taken && (!c || n < 8u)) || !c851_load()) return 0;
    uint32_t city = taken ? (uint32_t)d2_city() : (uint32_t)le32(c + 4), nl = (uint32_t)le32(s_c851 + 8), ns = (uint32_t)le32(s_c851 + 12);
    uint32_t h = 16u + 32u * nl, dp = h + 16u * ns;
    for (uint32_t i = 0; i < ns && h + 16u * (i + 1u) <= s_c851_n; i++) {
        const uint8_t* r = s_c851 + h + 16u * i;
        uint32_t mask = (uint32_t)le32(r + 4), z = (uint32_t)le32(r + 8);
        if (dp + z > s_c851_n) return 0;
        if (city < 32u && (mask & (1u << city)) && z <= lim) { *smp = s_c851 + dp; *sz = z; *rate = (uint32_t)le32(r + 12); return 1; }
        dp += (z + 15u) & ~15u;
    }
    return 0;
}
/* (1) Driver 1 maps: C676's placement of a siren special's siren */
static void c851_pack_siren(const uint8_t** smp, uint32_t* sz, uint32_t* rate, uint32_t* loop) {
    if (!c851_on() || !pack_is_siren_special()) return;
    const uint8_t* s; uint32_t z, r;
    if (chi_c204_player_model() || !c851_siren_of(0, 0xFFFFFFFFu, &s, &z, &r)) return;
    *smp = s; *sz = z; *rate = r; *loop = 1u;
}
/* (1) Driver 2 cities, every vblank (c335_frame) */
static uint32_t s_c851_at;
static void c851_frame(void) {
    static int told;
    if (!c851_on() || d2_city() < 0 || !s_siren_addr || !s_sx_live) return;
    int taken = c851_taken_spc();
    if (taken ? psx_mod_read_word(0x80096840u) != 1u
              : (psx_mod_read_word(0x800937DCu) != 1u || chi_c204_player_model() || !pack_active() || !pack_is_siren_special())) return;
    const uint8_t* smp; uint32_t sz, rate;
    uint8_t* spu = spu_get_ram_ptr();
    if (!spu) return;
    uint32_t a4 = psx_mod_read_word(SFX_TAB + 16u * 4u), z4 = psx_mod_read_word(SFX_TAB + 16u * 4u + 4u);
    if (a4 != s_siren_addr || !z4) return;
    uint32_t at = (a4 + z4 + 15u) & ~15u, lim = s_siren_addr + 18352u;      /* C137's Driver 1 horn block */
    for (uint32_t k = 0; k < 32u; k++) { uint32_t a = psx_mod_read_word(SFX_TAB + 16u * k); if (k != 4u && a > a4 && a < lim) lim = a; }
    if (lim > 0x80000u || lim <= at || !c851_siren_of(taken, lim - at, &smp, &sz, &rate)) {
        if (!told++) fprintf(stdout, "driver.chicago: C851 no special siren fits behind the city siren (%u B free): the cop siren stays\n",
                             (unsigned)(lim > at ? lim - at : 0u));
        return;
    }
    if (s_c851_at != at || memcmp(spu + at, smp, sz < 64u ? sz : 64u)) {
        memcpy(spu + at, smp, sz);
        if (s_c851_at != at) fprintf(stdout, "driver.chicago: C851 special siren at SPU 0x%05X (%u B @%u Hz) behind the city siren 0x%05X\n",
                                     (unsigned)at, (unsigned)sz, (unsigned)rate, (unsigned)a4);
        s_c851_at = at;
    }
    uint32_t base = 0x800BD498u + 0x84u * 4u;
    if (psx_mod_read_word(base + 0x1Cu) != a4) return;                     /* channel 4 holds something else / ours already */
    uint32_t vmask = psx_mod_read_word(base) & 0xFFFFFFu, v = 0;
    while (v < 24u && !(vmask & (1u << v))) v++;
    if (v >= 24u) return;
    psx_mod_write_word(base + 0x1Cu, at);
    psx_mod_write_word(base + 0x44u, rate);
    spu_write(0x1F801C06u + 16u * v, (at >> 3) & 0xFFFFu);
    if (v < 16u) spu_write(0x1F801D88u, 1u << v); else spu_write(0x1F801D8Au, 1u << (v - 16u));
    static int nlog;
    if (nlog++ < 4) fprintf(stdout, "driver.chicago: C851 player siren (channel 4, voice %u) -> the special siren 0x%05X, entry 4 / AI cops keep the city siren\n", (unsigned)v, (unsigned)at);
    fflush(stdout);
}

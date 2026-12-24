/* driver_chicago_12_lights_reflections.c: part 12 of 15 of driver_chicago.c (C897).
 * #included by driver_chicago.c in this order, not compiled alone; it uses the statics of the parts before it.
 * Holds:
 *   - state load step (C107), light glows (C138, C148), head beams and pools (C281, C414, C500, C678, C891), tracks (C696)
 *   - score card cleanup (C183), MINIS (C252), car reflections (C273, C455, C472, C553, C777)
 ==== C897 end of the part header ==== */
/* C107 (rewind / state loads, user decision B): guest RAM, VRAM, mod memory and (runtime C107) the GPU-DMA aperture come
 * back from the state; the plugin's own host-side caches do not. A restore shows as the game's VBlank counter
 * 0x80095250 going back; then the caches that mirror guest state are re-derived from the restored RAM: the area
 * switch tracker (no spool redirect / carry release for a load the state already contains), the special's tpage / CLUT
 * build (rebuilt next vblank), Nightmare's frame gate (the next running frame counts as fresh). */
static void c616_carry_restore(void);
/* C616 part 8: the host keeps ONE car pack (the last pick); a state of another car brings its models but got the last pick's damage / wheel / light rows (a
 * crash deforms the wrong points; after a Restart the wheels stood where the other car has them). The pack is found by the state's own player model (every byte but the relocated offsets and the pair page bytes). */
static int c616_pack_is(uint32_t m) {
    uint32_t n; const uint8_t* c = pack_chunk("MCLN", &n);
    if (!c || n < 0x28u) return 0;
    uint32_t sz = (uint32_t)le32(c); c += 4;
    if (sz + 4u > n) return 0;
    for (uint32_t i = 0; i < sz; i++) {
        if (i >= 0x10u && i < 0x20u) continue;
        if (c[i] != 0xFAu && c[i] != 0xFBu && c[i] != psx_mod_read_byte(m + i)) return 0;
    }
    return 1;
}
static void c616_pack_restore(void) {
    if (!psx_mod_game_started() || psx_mod_read_word(0x8009683Cu) != 0u) return;
    int d1 = d1_running();
    if (!chicago_active() && d1 < 0) return;
    if (c701_pack_live()) return;                        /* an Undercover beta car: its own path */
    uint32_t m = psx_mod_read_word(0x800A1AB0u);
    int have = s_pack_mem && m == s_pack_mem, was = s_car_sel;
    if (have && s_pack && c616_pack_is(m)) return;       /* the usual rewind: same car */
    if (!have && !s_pack) return;
    s_pick_d1 = d1;
    int to = -1;
    if (have) {
        char path[256];
        for (int i = 0; i < s_cars_n && to < 0; i++) {
            if (!c210_twin_path(i, path, sizeof path)) snprintf(path, sizeof path, "%scars/%s", ASSET_ROOT, s_cars[i].file);
            FILE* f = fopen(path, "rb");
            if (!f) continue;
            free(s_pack); s_pack_n = 0;
            fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
            if (sz > 12 && sz < (1 << 20) && (s_pack = (uint8_t*)malloc((size_t)sz)) != NULL) s_pack_n = (uint32_t)fread(s_pack, 1, (size_t)sz, f);
            else s_pack = NULL;
            fclose(f);
            if (s_pack && s_pack_n >= 12u && !memcmp(s_pack, "CPK1", 4) && c616_pack_is(m)) to = i;
        }
        if (to < 0) { fprintf(stdout, "driver.chicago: C616 no pack for the loaded state's car\n"); to = was; }
    }
    pack_select(to);
    fprintf(stdout, "driver.chicago: C616 car %d -> %d (the loaded state's)\n", was, to); fflush(stdout);
}
/* the host's sound bookkeeping (placed?, the blocks behind the song / mission bank, those banks' lengths) belongs to the last LOADED level (new rows also drop it,
 * sx_reset, and only a fresh Driver 1 bank 0 starts it again): a loaded state has its samples placed already, so its own table rows say where */
static void c616_sound_restore(void) {
    if (!chicago_active() || !psx_mod_game_started()) return;
    uint32_t b0 = psx_mod_read_word(SFX_BANK_BASE), a1 = psx_mod_read_word(SFX_TAB + 16u), s1 = psx_mod_read_word(SFX_TAB + 20u);
    if (!b0 || (s1 == 57744u && a1 == b0 + 0x3710u) || a1 == psx_mod_read_word(SFX_TAB + 16u * 20u)) return;   /* not placed yet: the normal way */
    uint32_t b2 = psx_mod_read_word(SFX_BANK_BASE + 8u), b3 = psx_mod_read_word(SFX_BANK_BASE + 12u), b4 = psx_mod_read_word(SFX_BANK_BASE + 16u);
    uint32_t sp = psx_mod_read_word(SFX_TAB + 16u * 22u);
    if (!b2 || a1 < b2 || a1 >= b3 || b3 > 0x80000u) return;   /* not behind the song (C583 / Q83 other places): left as it was */
    s_bank_len[2] = a1 - b2; s_bank_cnt[2] = 1u; s_sx_reg[0][0] = a1; s_sx_reg[0][1] = b3; s_sx_pmis = 0;
    if (b4 && sp >= b4 && sp < b4 + 0x21800u && b4 + 0x21800u <= 0x80000u) {
        s_bank_len[4] = sp - b4; s_bank_cnt[4] = 1u; s_sx_reg[1][0] = sp; s_sx_reg[1][1] = b4 + 0x21800u - (thunder_loaded() ? C175_RES : 0u);
    }
    if (!s_sx_done) { s_sx_done = b0 + 0x3710u; s_sx_spc = s_spc_cur; }
    s_sx_player = psx_mod_read_word(0x8009683Cu) & 3u;
    fprintf(stdout, "driver.chicago: C616 car sound places taken from the loaded state (engine 0x%05X, special 0x%05X)\n", (unsigned)a1, (unsigned)sp);
}
static void c907_paint(void);                               /* #413 CHI_C907_PAINT: the loaded state's car paint */
static void restore_vblank(void) {
    static uint32_t last_vb;
    uint32_t vb = psx_mod_read_word(0x80095250u);
    static uint32_t g616, g616p; int re616 = c616_new(&g616, 255);    /* C616: also a slot of a LATER moment (the counter goes forward) */
    if (last_vb && (vb + 2u < last_vb || re616)) {
        s_last_flag = psx_mod_read_word(AREA_LOADING_FLAG);
        s_last_area = psx_mod_read_word(CURRENT_AREA);
        s_spc_built_area = 0xFFFFFFFFu;
        s_nm_last_fc = 0xFFFFFFFFu;
        if (c616_part(1)) c616_carry_restore();              /* C616: the area-load model carry (s_carry_n) */
        {   /* M3 fix (2): the restored state's level variant (asset set, level entry) */
            uint32_t w = psx_mod_read_word(VARIANT_WORD);
            if (variant_switch("CHI_VARIANT_STATE") && (w >> 24) == 0x56u && psx_mod_read_word(CITY_WORD) == 3u)
                apply_variant(w & 0xFFFFFFu, "state restore");   /* #353: + the MP ext (bits 4..) */
        }
        fprintf(stdout, "driver.chicago: state restore seen (vblank %u -> %u): plugin caches re-derived\n",
                (unsigned)last_vb, (unsigned)vb);
    }
    if (c616_new(&g616p, 8)) { c616_pack_restore(); c616_sound_restore(); c907_paint(); }
    last_vb = vb;
}

/* C138 (Polish: the Havana mini's light glows oversized): Driver 1's ShowCarlight 0x80043FDC sizes are immediates at its 14
 * call sites (reverse 20, indicators 30, brake 25, night headlights 30, night tail 25); Driver 2 draws every car with
 * fixed sizes (cosmetic.c: HEADLIGHT 18, BRAKE / BACK 17, INDICATOR 20, REVERSE 14 D2 units -> x1.32 = 24 / 22 / 26 / 18).
 * While a D2 city runs those immediates are Driver 2's (every car); Driver 1's elsewhere. CHI_C138_LIGHTS=0: off.
 * Host-only (M8: the same 14 code words from guest code at level load). */
static const uint32_t s_c138_light_words[][3] = {
    { 0x80043970u, 0x24070014u, 0x24070012u }, { 0x800439A8u, 0x24070014u, 0x24070012u },   /* AddReverseLight 20 -> 18 */
    { 0x80043BB0u, 0x2407001Eu, 0x2407001Au }, { 0x80043BF8u, 0x2407001Eu, 0x2407001Au },   /* AddIndicatorLight 30 -> 26 */
    { 0x80043C64u, 0x2407001Eu, 0x2407001Au }, { 0x80043CBCu, 0x2407001Eu, 0x2407001Au },
    { 0x80043DF4u, 0x24070019u, 0x24070016u }, { 0x80043E3Cu, 0x24070019u, 0x24070016u },   /* AddBrakeLight 25 -> 22 */
    { 0x80046398u, 0x2407001Eu, 0x24070018u }, { 0x800463F0u, 0x2407001Eu, 0x24070018u },   /* AddNightLights head 30 -> 24 */
    { 0x800464ACu, 0x2407001Eu, 0x24070018u }, { 0x80046504u, 0x2407001Eu, 0x24070018u },
    { 0x800465A8u, 0x24070019u, 0x24070016u }, { 0x800465F4u, 0x24070019u, 0x24070016u },   /* AddNightLights tail 25 -> 22 */
};
/* C141 / C140 (probe d2 cities 6: Newtown spawned police drawn as bare wheels): C79 rewrites LA's script to cop cap 0 in
 * the mission-parse hook; after a Rio Day/Night back-out the hook did not apply and LA's cap 2 stayed. Hook-independent
 * guard: while the selector's Newtown runs (CITY 7 via LA's Take a Ride 0x7C), the cop cap 0x80097760 is 0 every vblank
 * (Newtown has no police model; Nightmare keeps working: it relies on this cap, NOTES C88). CHI_C79=0: off. */
static void c141_newtown_vblank(void) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C79"); en = !(e && *e == '0'); }
    if (!en || !s_slot_enabled || s_virtual != V_NEWTOWN || psx_mod_read_word(CITY_WORD) != 7u
        || psx_mod_read_word(MISSION_NUMBER) != 0x7Cu || !psx_mod_game_started())
        return;
    if (psx_mod_read_word(0x80097760u) != 0u) {
        psx_mod_write_word(0x80097760u, 0u);
        static uint32_t told;
        if (!told++) fprintf(stdout, "driver.chicago: C141 Newtown: cop cap forced to 0 (the script still had it)\n");
    }
}
/* C148 (user: the glows do not match the car's size): exe c148_patches turn the 14 size immediates into 'lh a3, LSZ+k(gp)'
 * (LSZ 0x80093750: reverse, indicator, brake, head, tail halfwords). The DrawCar entry hook (0x8003A698, a0 = car, 0 =
 * player; PlayerCarFX / AddNightLights run inside it, the AI indicators / brake right after it) writes the car's sizes:
 * Driver 1's (20 / 30 / 25 / 30 / 25) outside D2 cities, else Driver 2's fixed ones (18 / 26 / 22 / 24 / 22, x1.32)
 * scaled for the player's car by its D2 length ratio (.pps.bin, length / 1040 x 4096; the Havana mini ~0.53).
 * The vblank keeps the table valid between frames; old exes (immediates) keep the C138 word switch. CHI_C148_LIGHTS=0:
 * no per-car scaling. Host-only (M8: a guest table per car model written at level load + the same lh sites). */
#define LSZ 0x80093750u
static int minis_now(void);
static int c305_on(void);
static int lsz_patched(void) { return psx_mod_read_word(0x80043970u) == 0x8787CFE0u; }
static void lsz_write(const int16_t v[5]) {
    for (uint32_t k = 0; k < 5u; k++)
        if ((int16_t)psx_mod_read_half(LSZ + 2u * k) != v[k]) psx_mod_write_half(LSZ + 2u * k, (uint16_t)v[k]);
}
static int32_t car_light_ratio(uint32_t car);
static void lsz_for_car(uint32_t car) {
    static const int16_t d1[5] = { 20, 30, 25, 30, 25 }, d2[5] = { 18, 26, 22, 24, 22 };
    static int en = -1, sc = -1;
    if (en < 0) { const char* e = getenv("CHI_C138_LIGHTS"); en = !(e && *e == '0'); }
    if (sc < 0) { const char* e = getenv("CHI_C148_LIGHTS"); sc = !(e && *e == '0'); }
    /* C210 audit: a twin in a Driver 1 map = Driver 1's sizes x the twin's length ratio (a regular twin ~1.0 = Driver 1's) */
    int d1t = en && !chicago_active() && c210_d1_twin();
    if (!en || (!chicago_active() && !d1t)) {
        if (minis_now()) { int16_t m[5]; for (int k = 0; k < 5; k++) m[k] = (int16_t)((d1[k] + 2) / 4); lsz_write(m); return; }
        { int16_t g[5]; memcpy(g, d1, sizeof g); c627_lsz(car, g); lsz_write(g); return; }   /* #204 C627 GIANT: x 1.5 */
    }
    int32_t ratio = sc ? car_light_ratio(car) : 4096;
    int16_t v[5];
    for (int k = 0; k < 5; k++) { int32_t x = ((d1t ? d1[k] : d2[k]) * ratio + 2048) >> 12; v[k] = (int16_t)(x < 6 ? 6 : x); }
    {   /* C210 audit: one line per car pack (test aid: the player's glow sizes exist only inside its DrawCar) */
        static uint32_t told = 0xFFFFFFFFu;
        if (car == 0u && told != s_pack_gen) {
            told = s_pack_gen;
            fprintf(stdout, "driver.chicago: C210 player glow sizes %d %d %d %d %d (ratio %d, %s base)\n", v[0], v[1], v[2], v[3], v[4],
                    (int)ratio, d1t ? "Driver 1" : "Driver 2");
        }
    }
    if (minis_now()) for (int k = 0; k < 5; k++) v[k] = (int16_t)(v[k] / 4 < 3 ? 3 : v[k] / 4);   /* C252 MINIS: glows / 4 */
    c627_lsz(car, v);                                    /* #204 C627 GIANT: glows x 1.5 */
    lsz_write(v);
}
/* C148 (user: the ground headlight / light pool does not match the car's size): FUN_80040BAC (a0 = car index) builds the
 * pool polygon from immediate car-space points and rotates each with FUN_8004EAC0 (calls 0x80040DD4 / 0x80040E30, return
 * 0x80040DDC / 0x80040E38). Entry hooks: 0x80040BAC remembers the car, 0x8004EAC0 scales the point (x / z) by the car's
 * D2 length ratio when called from there (player's car in a D2 city; 4096 = unchanged). CHI_C148_BEAM=0: off.
 * Host-only (M8: a 6-word cave at the two call sites scaling by a per-car table word). */
static uint32_t s_beam_car = 0xFFu;
static int32_t car_light_ratio(uint32_t car) {
    if (car == 0u && chi_c204_player_model()) return 4096;   /* C204 1b: a taken car = an AI model's lights */
    static int sc = -1;
    if (sc < 0) { const char* e = getenv("CHI_C148_LIGHTS"); sc = !(e && *e == '0'); }
    int t = s_chi_night ? 1 : 0;
    const int32_t* q = s_pps[t];
    if (!sc || car != 0u || !(chicago_active() || c210_d1_twin()) || s_pps_n[t] < 2u + 12u || q[0] != 0x31535050) return 4096;
    uint32_t ch = psx_mod_read_word(0x8009683Cu) & 3u;
    if ((int32_t)ch >= q[1] || 2u + 12u * ch + 12u > s_pps_n[t]) return 4096;
    int32_t r = q[2 + 12 * ch + 11];
    return r > 1024 && r < 8192 ? r : 4096;
}
static int s_c281_new;                                   /* C281: a new pool (FUN_80040BAC entered), sort not set yet */
static void c365_begin(struct CPUState* cpu); static int c365_point(struct CPUState* cpu, uint32_t ra);   /* C365 (#118) */
static void c365_tint_flush(void); static void c364_tick(int from_vblank); static void c380_sky_halve(void);   /* C380 (#123) */
/* C414 (#141, user probe 50 Miami night rain + Extra draw: a big white wedge over the screen; dark wedges seen in runs): Extra
 * draw lists cars out to Manhattan 44000 (C300 XCAR) and C217 cuts a car only past 32767 on an axis, but Driver 1 builds the
 * head beam / light pool (FUN_80040BAC: (short)point - (short)camera, local z up to -2250) and the car shadow (FUN_8002ADEC:
 * the four corners the same way) from 16-bit camera-relative points. A car ~30-33k out on an axis wraps part of them by 65536:
 * the beam quad spans from the far car to behind the camera, Driver 1's clipper FUN_8002B560 fans it to the screen edges =
 * the white wedge (rank-ordered G3 fans in the GP0 ring, apex at the far car); a wrapped shadow = a dark wedge. Driver 1's
 * own window (radius 9, cars < 27000 Manhattan) never got there; Driver 2 draws cars only within VIEW_DRAW_DISTANCE
 * (camera.h 16000 / 22000, draw.c DrawAllCars) and the pool / shadow only for them. CHI_C414=1 (Extra draw on = XCAR != 0):
 * a car past 30000 on an axis gets no beam / pool (the beam's brightness bytes 0x80097458 / 60 or the pool colour at a1 = 0
 * for that call, both set by the caller per call), past 32000 no shadow (its quad in the per-car slot table 0x800A216C made
 * degenerate before the frame is drawn, c414_shadow_sweep from the FUN_80048660 entry, which runs after every DrawCar).
 * Without Extra draw nothing changes. Default ON since #141's window 14.11. (=0 off). Host-only (M8: the same axis test as a guest cave in the car
 * list loop 0x80014B48, needs ~10 dead words). */
static int c414_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C414"); v = !(e && *e == '0'); } return v; }
static uint32_t s_c414_beams, s_c414_shadows;
static int c414_far(uint32_t car, int32_t lim) {
    uint32_t cb = 0x8009B0A4u + 0x18Cu * car;
    int32_t dx = (int32_t)psx_mod_read_word(cb + 0xC8u) - (int32_t)psx_mod_read_word(0x8008A8F0u);
    int32_t dz = (int32_t)psx_mod_read_word(cb + 0xD0u) - (int32_t)psx_mod_read_word(0x8008A8F8u);
    return dx > lim || dx < -lim || dz > lim || dz < -lim;
}
static int c414_active(void) { return c414_on() && psx_mod_read_word(0x800939C8u) != 0u; }   /* XCAR: Extra draw owns the window */
static void c414_log(void) {
    static uint32_t last;
    uint32_t n = s_c414_beams + s_c414_shadows;
    if (n && (n & (n - 1u)) == 0u && n != last) {
        last = n;
        fprintf(stdout, "driver.chicago: C414 far cars: %u beams / pools, %u shadows skipped\n", s_c414_beams, s_c414_shadows);
    }
}
static void c414_beam(struct CPUState* cpu) {
    uint32_t car = cpu->gpr[4];
    if (!c414_active() || car > 24u || !c414_far(car, 30000)) return;
    if (cpu->gpr[6]) { psx_mod_write_byte(0x80097458u, 0); psx_mod_write_byte(0x80097460u, 0); }   /* head beam quads */
    else for (uint32_t k = 0; k < 3u; k++) psx_mod_write_byte(cpu->gpr[5] + k, 0);              /* rear pool colour */
    s_c414_beams++; c414_log();
}
static void c414_shadow_sweep(void) {
    if (!c414_active()) return;
    uint32_t dbs = psx_mod_read_word(0x80097530u);
    if (!dbs) return;
    uint32_t db = psx_mod_read_word((0x80000000u | dbs) + 0xCu) & 1u;      /* the buffer being built (0 / 1) */
    for (uint32_t car = 0; car < 25u; car++) {
        if (!c414_far(car, 32000)) continue;
        uint32_t q = 0x800A216Cu + 1000u * db + 0x28u * car, v0 = psx_mod_read_word(q + 8u);
        if (psx_mod_read_word(q + 16u) == v0 && psx_mod_read_word(q + 24u) == v0 && psx_mod_read_word(q + 32u) == v0) continue;
        psx_mod_write_word(q + 16u, v0); psx_mod_write_word(q + 24u, v0); psx_mod_write_word(q + 32u, v0);
        s_c414_shadows++;
    }
    c414_log();
}
/* C500 (Infrastructure #176, 18.11., user probe 54 LA day snapshot 173235: 'chased by a police car from behind, its lights
 * show in the distance AHEAD of the player'): ShowCarlight 0x80043FDC builds the light point as a 32-bit camera offset
 * (car + 0xC8 - camera 0x8008A8F0, GTE rt with the car matrix) but FUN_8004449C (sprite), FUN_80045718 (glow) and
 * FUN_8004A398 (ground reflection) first run FUN_8002C564 = gte ldlvl / lcir / stlvl: ldlvl loads the VECTOR into the
 * 16-bit IR registers, so an offset past 32767 on an axis wraps by 65536. The user's cop (record 20, pursuit, siren) was
 * 35242 behind on x with Extra draw (XCAR 49816): its light bar drew at -30294 = 30k AHEAD. (#141's C414 audit listed these
 * sprites as '32-bit, no wrap'; the wrap is in FUN_8002C564.) Driver 2 draws cars and their lights only within
 * VIEW_DRAW_DISTANCE (camera.h 16000 / 22000, draw.c DrawAllCars). CHI_C500=1 (runtime, default OFF; only while Extra draw
 * owns the window = XCAR != 0, as C414): a light of a car past 31000 on an axis gets colour 0 (the caller builds the colour
 * per call; the sprites are additive, colour 0 adds nothing). Every car light goes through 0x80043FDC (head / tail / brake /
 * reverse / indicator glows from FUN_80014A8C, the cop bar FUN_80046000, the player's bar FUN_80025748). Without Extra
 * draw no Driver 1 car is listed that far: classic levels unchanged. Host-only (M8: the same axis test as a guest cave at
 * the ShowCarlight entry, ~8 words). */
static int c500_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C500"); v = e && *e == '1'; } return v; }
static uint32_t s_c500_n;
static void c500_light(struct CPUState* cpu) {
    uint32_t car = cpu->gpr[5];
    if (!c500_on() || car > 24u || !c414_active() || !c414_far(car, 31000)) return;
    uint32_t col = cpu->gpr[6];
    if (col < 0x80000000u || col >= 0x80200000u) return;
    for (uint32_t k = 0; k < 3u; k++) psx_mod_write_byte(col + k, 0);
    s_c500_n++;
    static uint32_t per[25];
    uint32_t n = ++per[car];
    static uint32_t bar[25];
    if (cpu->gpr[31] == 0x800461B4u && (++bar[car] & (bar[car] - 1u)) == 0u)
        fprintf(stdout, "driver.chicago: C500 far cop light bar skipped (car %u: %u)\n", (unsigned)car, (unsigned)bar[car]);
    if ((s_c500_n & (s_c500_n - 1u)) == 0u || (n & (n - 1u)) == 0u)
        fprintf(stdout, "driver.chicago: C500 far car lights skipped: %u (car %u: %u, ra %08X)\n", s_c500_n, (unsigned)car, (unsigned)n, (unsigned)cpu->gpr[31]);
}
/* C678 (Infrastructure #235, 26.11., user probe 61 Chicago night snapshots 194500 / 194501 / 200010: 'lights very close to
 * the camera glitch'): FUN_80040BAC's BACK light pool (a2 = 0: one light-textured FT4 at car-local x +-300, z 450..750 =
 * the red glow on the road behind a car, colour a1 / 2) tests only the third vertex's SZ (> 89 after -40) before it draws;
 * a pool whose other corners lie at / behind the camera plane (a car under or right beside the chase camera: 200010's
 * police car 210 ahead, 500 below the camera) projects through the camera = the big red triangle / wedge at the screen
 * bottom (in-game replay of 200010, GP0: light FT4 (394,235) (125,236) (359,204) (156,205)). Driver 2's PlacePoolForCar
 * (debris.c, sub_level 0) has the same one-vertex test. CHI_C678=1 (runtime, default OFF): the back pool fades with its
 * nearest corner's camera depth (car draw matrix 0x800AF6A0 + 32 x car, camera 0x800BBE84 / 0x8008A8F0): full colour from
 * CHI_C678_ZF (600) on, 0 (additive: nothing drawn) at CHI_C678_Z0 (100) or nearer, so it never crosses the camera.
 * CHI_C678_FRONT=1 also fades the head-beam pool (brightness bytes 0x80097458 / 60) by the depth of its near edge (z -550,
 * x +-200..600; Driver 1 clips those G4 quads itself (FUN_8002B560), so it is off by default). Host-only (M8: the same corner
 * test as a guest cave at the FUN_80040BAC entry, ~20 words). */
static int c678_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C678"); v = e && *e == '1'; } return v; }
static int32_t c678_zp(const char* n, int32_t d) { const char* e = getenv(n); return e && *e ? atoi(e) : d; }
static int32_t c678_depth(uint32_t car, int32_t lx, int32_t ly, int32_t lz) {   /* camera depth of a car-local point */
    uint32_t cb = 0x8009B0A4u + 0x18Cu * car, mb = 0x800AF6A0u + 32u * car;
    int32_t w[3];
    for (int i = 0; i < 3; i++) {
        int64_t r = (int64_t)(int16_t)psx_mod_read_half(mb + 6u * (uint32_t)i) * lx + (int64_t)(int16_t)psx_mod_read_half(mb + 6u * (uint32_t)i + 2u) * ly
                  + (int64_t)(int16_t)psx_mod_read_half(mb + 6u * (uint32_t)i + 4u) * lz;
        int32_t c = (int32_t)psx_mod_read_word(cb + 0xC8u + 4u * (uint32_t)i);   /* ShowCarlight: (x - cam.x, -cam.y - y, z - cam.z) */
        w[i] = (int32_t)(r >> 12) + (i == 1 ? -c : c) - (int32_t)psx_mod_read_word(0x8008A8F0u + 4u * (uint32_t)i);
    }
    int64_t z = (int64_t)(int16_t)psx_mod_read_half(0x800BBE84u + 12u) * w[0] + (int64_t)(int16_t)psx_mod_read_half(0x800BBE84u + 14u) * w[1]
              + (int64_t)(int16_t)psx_mod_read_half(0x800BBE84u + 16u) * w[2];
    return (int32_t)(z >> 12);
}
static uint32_t s_c678_n[2];
static int c913_on(void);                                /* C913 (#418) */
static int c678_fade(int32_t zmin) {                     /* 0..256 */
    static int32_t z0 = -1, zf;
    if (z0 < 0) { z0 = c678_zp("CHI_C678_Z0", 100); zf = c678_zp("CHI_C678_ZF", 600); if (zf <= z0) zf = z0 + 1; }
    if (zmin >= zf) return 256;
    if (zmin <= z0) return 0;
    return (int)((zmin - z0) * 256 / (zf - z0));
}
/* C678 r2: the user's 200010 = a police car passing UNDER the chase camera (car 2: 210 ahead, 500 below): its body is cut by
 * the near plane and its head-light glow / wet-road streak / pools draw with no car around them (the white blob = its headlight's
 * wet-road streak FUN_8004A398, the dark wedges = its near-clipped roof). Every light / pool of a car other than the player's
 * (car 0) fades with the camera's 3D distance to that car's centre: full from CHI_C678_RF (850) on, 0 at CHI_C678_R0 (600) or
 * nearer (a car body is ~ +-250 x +-550: the camera is inside / on top of it). */
static int c678_prox(uint32_t car) {                     /* 0..256 */
    if (car == 0u) return 256;
    static int32_t r0 = -1, rf;
    if (r0 < 0) { r0 = c678_zp("CHI_C678_R0", 600); rf = c678_zp("CHI_C678_RF", 850); if (rf <= r0) rf = r0 + 1; }
    uint32_t cb = 0x8009B0A4u + 0x18Cu * car;
    int64_t d2 = 0;
    for (uint32_t i = 0; i < 3u; i++) {
        int32_t c = (int32_t)psx_mod_read_word(cb + 0xC8u + 4u * i);
        int64_t d = (int64_t)(i == 1 ? -c : c) - (int32_t)psx_mod_read_word(0x8008A8F0u + 4u * i);
        if (d > rf || d < -rf) return 256;
        d2 += d * d;
    }
    if (d2 >= (int64_t)rf * rf) return 256;
    if (d2 <= (int64_t)r0 * r0) return 0;
    int32_t d = 0; while ((int64_t)(d + 1) * (d + 1) <= d2) d += (d2 > 4000000 ? 16 : 1);   /* coarse sqrt, d < rf */
    return (int)((d - r0) * 256 / (rf - r0));
}
static void c678_pool(struct CPUState* cpu) {
    uint32_t car = cpu->gpr[4];
    if (!c678_on() || car > 24u) return;
    if (cpu->gpr[6] == 0u) {                             /* back pool: 4 corners */
        uint32_t col = cpu->gpr[5];
        if (col < 0x80000000u || col >= 0x80200000u) return;
        int32_t zmin = 0x7FFFFFFF;
        static const int16_t c[4][2] = { { -300, 450 }, { 300, 450 }, { -300, 750 }, { 300, 750 } };
        for (int i = 0; i < 4; i++) { int32_t z = c678_depth(car, c[i][0], 0, c[i][1]); if (z < zmin) zmin = z; }
        int k = c678_fade(zmin), kp = c678_prox(car);
        if (kp < k) k = kp;
        if (k >= 256) return;
        for (uint32_t i = 0; i < 3u; i++) psx_mod_write_byte(col + i, (uint8_t)((psx_mod_read_byte(col + i) * (uint32_t)k) >> 8));
        if ((++s_c678_n[0] & (s_c678_n[0] - 1u)) == 0u)
            fprintf(stdout, "driver.chicago: C678 near back pools faded: %u (car %u nearest corner %d, x %d/256)\n", s_c678_n[0], (unsigned)car, zmin, k);
    } else if (!c913_on() && c678_zp("CHI_C678_FRONT", 0) == 1) {     /* head-beam pool: its near edge */
        int32_t zmin = 0x7FFFFFFF;
        static const int16_t c[4][2] = { { -600, -550 }, { -200, -550 }, { 200, -550 }, { 600, -550 } };
        for (int i = 0; i < 4; i++) { int32_t z = c678_depth(car, c[i][0], 0, c[i][1]); if (z < zmin) zmin = z; }
        int k = c678_fade(zmin), kp = c678_prox(car);
        if (kp < k) k = kp;
        if (k >= 256) return;
        psx_mod_write_byte(0x80097458u, (uint8_t)((psx_mod_read_byte(0x80097458u) * (uint32_t)k) >> 8));
        psx_mod_write_byte(0x80097460u, (uint8_t)((psx_mod_read_byte(0x80097460u) * (uint32_t)k) >> 8));
        if ((++s_c678_n[1] & (s_c678_n[1] - 1u)) == 0u)
            fprintf(stdout, "driver.chicago: C678 near head-beam pools faded: %u (car %u near edge %d, x %d/256)\n", s_c678_n[1], (unsigned)car, zmin, k);
    }
}
/* C678 sprites: ShowCarlight 0x80043FDC (a0 light point, a1 car, a2 colour, a3 size) draws a glow FUN_8004449C (size,
 * x 1.5 wide), a star flare FUN_80045718 (size x 3, rotated: only past SZ 320) and a wet-road streak FUN_8004A398; Driver 1
 * (= Driver 2 debris.c ShowLight / ShowFlare) only rejects SZ < 40, so a light 40..300 in front of the camera grows to
 * 100+ px with a magnified 16-px texture. CHI_C678=1 also: the light's camera depth (after C305's point) sets a size cap
 * (glow half-height <= CHI_C678_SMAX px (40) at H 256, so the flare stays < 120 px and no triangle reaches the GPU size
 * limit) and a fade below CHI_C678_LZ (220) to 0 at SZ 40 (Driver 1's own cut), so a light reaching the camera dims away
 * instead of snapping off. Lights farther than LZ with a size under the cap: Driver 1 bit for bit. Host-only (M8 as above). */
static uint32_t s_c678_l;
static void c678_light(struct CPUState* cpu) {
    uint32_t car = cpu->gpr[5], pa = cpu->gpr[4], col = cpu->gpr[6];
    if (!c678_on() || car > 24u || pa < 0x80000000u || pa >= 0x80200000u || col < 0x80000000u || col >= 0x80200000u) return;
    static int32_t smax = -1, lz;
    if (smax < 0) { smax = c678_zp("CHI_C678_SMAX", 40); lz = c678_zp("CHI_C678_LZ", 220); if (lz <= 41) lz = 41; }
    int32_t z = c678_depth(car, (int16_t)psx_mod_read_half(pa), (int16_t)psx_mod_read_half(pa + 2u), (int16_t)psx_mod_read_half(pa + 4u));
    int32_t size = (int16_t)cpu->gpr[7];
    int changed = 0;
    if (z > 40 && size > 0 && (int64_t)size * 256 > (int64_t)smax * z) {          /* half-height size * H / z > SMAX */
        int32_t ns = (int32_t)((int64_t)smax * z / 256); if (ns < 1) ns = 1;
        cpu->gpr[7] = (uint32_t)ns; changed = 1;
    }
    int kp = c678_prox(car);
    if (z < lz || kp < 256) {
        int k = z >= lz ? 256 : z <= 40 ? 0 : (int)((z - 40) * 256 / (lz - 40));
        if (kp < k) k = kp;
        for (uint32_t i = 0; i < 3u; i++) psx_mod_write_byte(col + i, (uint8_t)((psx_mod_read_byte(col + i) * (uint32_t)k) >> 8));
        changed = 1;
    }
    if (changed && (++s_c678_l, (s_c678_l & (s_c678_l - 1u)) == 0u))   /* #338: sequenced (was ++x & (x - 1)) */
        fprintf(stdout, "driver.chicago: C678 near car lights: %u (car %u depth %d size %d -> %d)\n", s_c678_l, (unsigned)car, z, size, (int16_t)cpu->gpr[7]);
}
static void beam_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    c414_beam(cpu);                                     /* C414 (#141): no 16-bit-wrapped beam / pool for far cars */
    c678_pool(cpu);                                    /* C678 (#235): near back pool fades instead of crossing the camera */
    s_beam_car = cpu->gpr[4];
    s_c281_new = 1;
    c365_begin(cpu);                                     /* C365 (#118): Driver 2's pool shape / tint (default off) */
    c891_begin(cpu);                                     /* C891 r2 (#370): head-pool flag + point count */
}
/* C281 (Infrastructure #83, user probe 45 snapshot 165231 + runner c273_cars Havana night: 'car lights shine through other
 * cars'): FUN_80040BAC's head-beam pool = 4 big semi-transparent G4 quads (local z -550 .. -2250 ahead of the car) sorted
 * by FUN_8002B9BC at (average z + 0x80097480) >> 3 with 0x80097480 = -90 (Driver 2's PlacePoolForCar / sQuad: the same
 * rule with LightSortCorrect -200, debris.c; Driver 2 does not handle it either). A car body has its polygons at
 * (OTZ >> 1) + 8 entries, so a beam whose MIDDLE is up to ~150 units behind a car's polygon paints over that car (the
 * whole quad, also the part under the car). With CHI_C281 (default ON, =0 off; Pro / pages menu only), when another car (or Tanner, car 0)
 * stands in the beam (its centre within the beam's car-local box + 300), the pool's sort offset is raised so the quads sort
 * behind that car's far end (camera z of its centre + 600): the car and everything on it draw over the light, the ground
 * still under it (ground nearer than that car, inside its light-shadow, loses the light). Beams with nothing in them keep Driver 1's -90. Set from the
 * first rotated beam point (FUN_8004EAC0 from 0x80040E38, after FUN_80040BAC wrote -90; it writes -10 back at its end).
 * Host-only (M8: the same test in a guest cave before the quad loop). Default ON since the #83 test (09.11.), =0 off. */
static int s_c281_ab = 1;                                /* test aid CHI_C281_ABFILE: on only while that file exists */
static int c281_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C281"); v = !(e && *e == '0'); }
    return v && s_c281_ab;
}
static void c281_ab_vblank(void) {                       /* runner A/B in one scene (inert without the env) */
    static const char* f = (const char*)1;
    if (f == (const char*)1) f = getenv("CHI_C281_ABFILE");
    if (!f || !*f) return;
    static uint32_t n;
    if ((n++ & 7u) == 0u) { FILE* g = fopen(f, "rb"); s_c281_ab = g != NULL; if (g) fclose(g); }
}
/* C891 (Infrastructure #370, 16.12., user probe 80 Rio night 172413..172425: an ONCOMING car's head-beam pool broke into
 * pieces and vanished while still on screen): C281 sorted that pool behind the far end of a car standing in its beam box (here
 * the player, nearer the camera than the beam car: 0x80097480 = 782..1694 = camera z ~2040), so every pool part between the
 * camera and the player sorted under the road. CHI_C891=1 (runtime, default OFF): a car NEARER the camera than the beam car
 * does not move the pool (Driver 2's PlacePoolForCar / sQuad: LightSortCorrect only, debris.c / shadow.c); a car beyond it
 * (C281's own case, 165231) still does. Host-only like C281 (M8: one compare in the same guest cave). */
static int c891_on(void) {
    static int v = -1, ab = 1; static const char* f; static uint32_t n;
    if (v < 0) { const char* e = getenv("CHI_C891"); v = e && *e == '1'; f = getenv("CHI_C891_ABFILE"); }
    if (v && f && *f && (n++ & 31u) == 0u) { FILE* g = fopen(f, "rb"); ab = g != NULL; if (g) fclose(g); }   /* test aid: on while the file exists */
    return v && ab;
}
static void c281_pool_sort(void) {
    if (!s_c281_new) return;
    s_c281_new = 0;
    if (!c281_on() || !s_slot_enabled || s_classic || s_beam_car > 24u) return;
    if (c913_on()) return;                               /* C913 (#418): only the part of the pool behind a car goes behind it */
    int32_t c281_base = (int32_t)psx_mod_read_word(0x80097480u);   /* C365 (#118): Driver 2's -200 */
    if (c281_base != -90 && c281_base != -200) return;   /* the normal head beam only (not the cockpit -800) */
    uint32_t cb = 0x8009B0A4u + 0x18Cu * s_beam_car, mb = 0x800AF6A0u + 32u * s_beam_car;
    int32_t px = (int32_t)psx_mod_read_word(cb + 0xC8u), pz = (int32_t)psx_mod_read_word(cb + 0xD0u);
    int32_t m[9];
    for (int k = 0; k < 9; k++) m[k] = (int16_t)psx_mod_read_half(mb + 2u * (uint32_t)k);
    int32_t c20 = (int16_t)psx_mod_read_half(0x800BBE84u + 12u), c22 = (int16_t)psx_mod_read_half(0x800BBE84u + 16u);
    int32_t camx = (int32_t)psx_mod_read_word(0x8008A8F0u), camz = (int32_t)psx_mod_read_word(0x8008A8F8u);
    /* camera z of the beam's middle (car-local (0, 0, -1350) -> world via the car's draw matrix) */
    int64_t wx = px + (((int64_t)m[2] * -1350) >> 12), wz = pz + (((int64_t)m[8] * -1350) >> 12);
    int64_t zmid = ((int64_t)c20 * (wx - camx) + (int64_t)c22 * (wz - camz)) >> 12;
    int64_t c891_zb = ((int64_t)c20 * (px - camx) + (int64_t)c22 * (pz - camz)) >> 12;   /* C891: the beam car's camera z */
    int64_t far = INT64_MIN;
    for (uint32_t j = 0; j <= 24u; j++) {
        if (j == s_beam_car) continue;
        if (j > 0u && psx_mod_read_byte(0x80098950u + 0x50u * (j - 1u) + 1u) == 0u) continue;   /* free traffic record */
        uint32_t cj = 0x8009B0A4u + 0x18Cu * j;
        int64_t dx = (int32_t)psx_mod_read_word(cj + 0xC8u) - px, dz = (int32_t)psx_mod_read_word(cj + 0xD0u) - pz;
        if (dx > 4000 || dx < -4000 || dz > 4000 || dz < -4000) continue;
        int64_t lx = ((int64_t)m[0] * dx + (int64_t)m[6] * dz) >> 12, lz = ((int64_t)m[2] * dx + (int64_t)m[8] * dz) >> 12;
        {   /* C305 (MINIS): the draw matrix is >> 2 here, so lx / lz are local / 4 and the mini's beam is / 4 too: box / 16 */
            int q = c305_on() ? 16 : 1;
            if (lz < -2600 / q || lz > -150 / q || lx < -750 / q || lx > 750 / q) continue;
        }
        int64_t zc = ((int64_t)c20 * (px + dx - camx) + (int64_t)c22 * (pz + dz - camz)) >> 12;
        if (c891_on() && zc < c891_zb) continue;          /* C891: nearer the camera than the beam car */
        int64_t mg = c305_on() ? 150 : 600;
        if (zc + mg > far) far = zc + mg;
    }
    if (far == INT64_MIN) return;
    int64_t bias = far - zmid;
    if (bias <= c281_base) return;
    if (bias > 4000) bias = 4000;
    psx_mod_write_word(0x80097480u, (uint32_t)(int32_t)bias);
}
#include "chicago/c891/c891_pool.c"    /* C891 r2 (#370): head-beam pool clipped like Driver 2 + kept under a car in it (CHI_C891, default off) */
#include "chicago/c696/c696_tracks.c"  /* C696 (#246): tyre tracks at the rear tyre centres, strips centred, tyre width (CHI_C696, default off) */
static void rotpoint_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C148_BEAM"); en = !(e && *e == '0'); }
    uint32_t ra = cpu->gpr[31];
    c917_track(cpu);                                     /* C917 (#424): tyre dirt / rumble by Driver 2's surface (default off) */
    if (c696_rot(cpu, ra)) return;                       /* #246 C696: FUN_800299B8's track point = the rear tyre centre */
    if (ra == 0x80040E38u) c281_pool_sort();             /* C281 (#83) */
    if (c365_point(cpu, ra)) return;                     /* C365 (#118): Driver 2's pool points (default off) */
    if (!en || (ra != 0x80040DDCu && ra != 0x80040E38u)) return;
    int32_t r = car_light_ratio(s_beam_car);
    int mini = minis_now();                               /* C252 MINIS: the pool shrinks with the car (/ 4) */
    int giant = c627_giant_car(s_beam_car);               /* #204 C627 GIANT: the pool grows with the car (x 1.5) */
    if (r == 4096 && !mini && !giant) return;
    /* width: the car's D2 half width (.pps.bin colBox x, x1.32) against Driver 1's 185; length: points on the body
     * scale, points past Driver 1's bumper (half length 520) keep their throw beyond the car's own bumper */
    int32_t rw = 4096, t = s_chi_night ? 1 : 0;
    const int32_t* q = s_pps[t];
    uint32_t ch = psx_mod_read_word(0x8009683Cu) & 3u;
    if (q[0] == 0x31535050 && (int32_t)ch < q[1] && q[2 + 12 * ch + 9] > 40 && q[2 + 12 * ch + 9] < 400) rw = q[2 + 12 * ch + 9] * 4096 / 185;
    if (giant) { r = r * 3 / 2; rw = rw * 3 / 2; }
    uint32_t v = cpu->gpr[4];
    int32_t x = (int32_t)psx_mod_read_word(v), z = (int32_t)psx_mod_read_word(v + 8u);
    int32_t hl = (520 * r) >> 12;
    int32_t nz = z > 520 ? z - 520 + hl : z < -520 ? z + 520 - hl : (int32_t)(((int64_t)z * r) >> 12);
    int32_t nx = (int32_t)(((int64_t)x * rw) >> 12);
    if (mini) { nx /= 4; nz /= 4; }
    psx_mod_write_word(v, (uint32_t)nx);
    psx_mod_write_word(v + 8u, (uint32_t)nz);
}
static void c311_shadow_entry(struct CPUState* cpu, uint32_t address);   /* C311 (#100) */
/* C507 r3 (Infrastructure #199 21.11., user probe 56 F9: 'at night parked cars sometimes switch their lights on shortly after
 * spawning'; CHI_C507B=1, runtime, default OFF, needs CHI_C507's lights part). DrawCar 0x8003A698 refreshes an AI record's night
 * light bit itself: for every record not in state 1 it calls FUN_8004FFE8(car) (random table 0x800BDD40[(frame 0x800970D8 +
 * car) & 255], low byte) and when that byte is 0 sets +0x17 bit 0x40 = the lights-on word 0x800970E8 (0x8003AFFC..B04C), then
 * AddNightLights 0x80046234 draws by that bit in the same call. C507's control pass clears the bit of a Driver 2 PARKED /
 * EMPTY / STOP_AT_NODE car (state 10) every game frame, but on a frame whose table byte is 0 Driver 1 switched it on again in
 * the draw: a parked car flashed its night lights (about one frame in 256 per car, plus at its spawn). Driver 2 cars.c never
 * calls AddNightLights for those cars. Here (DrawCar entry): for a state-10 car whose bit C507 cleared at night, on a frame
 * whose table byte is 0, DrawCar's state compare 'li v0, 1' (0x8003B000) becomes 'li v0, 10' for this one call, so the
 * refresh is skipped as for Driver 1's own parked cars (state 1); the next DrawCar entry puts the word back. A code word, no
 * game state: live and replay simulate the same (a first version wrote the random table byte, which Driver 1's AI also reads:
 * c190 Havana diverged). Host-only (M8: the same condition as a guest check before the refresh). */
#define W_C507B       0x8003B000u
#define W_C507B_ORIG  0x24020001u          /* addiu v0, zero, 1 (record state 1 = parked: no refresh) */
#define W_C507B_SKIP  0x2402000Au          /* addiu v0, zero, 10 (this call: the C129 state) */
static int c507b_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C507B"); v = e && *e == '1'; } return v; }
static void c507b_restore(void) {
    if (psx_mod_read_word(W_C507B) == W_C507B_SKIP) psx_mod_write_code_word(W_C507B, W_C507B_ORIG);
}
static void c507b_drawcar(uint32_t car) {
    if (!c507b_on()) return;
    int skip = 0;
    if (c507_on() && c507_part(1) && car >= 1u && car <= 22u && chicago_active()) {
        uint32_t rec = 0x80098950u + 0x50u * (car - 1u);    /* C129_REC (defined further down) */
        if (psx_mod_read_byte(rec + 1u) == 10u && psx_mod_read_byte(rec) == car - 1u      /* C129_STATE */
            && psx_mod_read_word(0x800970E8u) != 0u && !(psx_mod_read_byte(rec + 0x17u) & 0x40u)
            && psx_mod_read_byte(0x800BDD40u + ((psx_mod_read_word(0x800970D8u) + car) & 0xFFu)) == 0u) skip = 1;
    }
    uint32_t w = psx_mod_read_word(W_C507B);
    if (skip && w == W_C507B_ORIG) {
        psx_mod_write_code_word(W_C507B, W_C507B_SKIP);
        static uint32_t n; if (getenv("CHI_C507_LOG") && n++ < 40u)
            fprintf(stdout, "driver.chicago: C507B f%u car %u: Driver 1's light refresh skipped (parked)\n",
                    (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)car);
    } else if (!skip && w == W_C507B_SKIP) psx_mod_write_code_word(W_C507B, W_C507B_ORIG);
}
static void drawcar_entry(struct CPUState* cpu, uint32_t address) {
    c627_drawcar(cpu->gpr[4]);                           /* #204 C627 GIANT: the own car's models x 1.5 (once per load) */
    c507b_drawcar(cpu->gpr[4]);                          /* C507 r3 (#199, CHI_C507B) */
    if (cpu->gpr[4] != 0u) c504_bar_city();             /* C504 (#176): an AI car's bar follows: the city's words again */
    c364_tick(0);                                        /* C364-C366 (#118, default off) */
    c311_shadow_entry(cpu, address);                     /* C311 (#100): deck shadow, before the shadow call */
    c362_drawcar(cpu->gpr[4]);                           /* C362 (#117): this car's Driver 2 shadow quad from its current corners */
    if (lsz_patched()) lsz_for_car(cpu->gpr[4]);
}
static void c138_lights_vblank(void) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C138_LIGHTS"); en = !(e && *e == '0'); }
    if (lsz_patched()) { lsz_for_car(0xFFu); return; }   /* C148 exe: data table (AI default between frames) */
    switch_words(s_c138_light_words, sizeof s_c138_light_words / sizeof s_c138_light_words[0], en && chicago_active());
}

extern void driver_personal_rewind_vblank(void);   /* C130: the Mods 'Rewind' choice (driver_personal.c) */
static void civ_time_select(void);
/* C183 (Infrastructure #9 02.11.): probes 14-19 kept the exe caves C167 / C168 / C170 in 0x80086900..0x80086BC0 = Driver 1's
 * Survival / Trail Blazer score tables (now moved, exe_patches C183): their Hi-Scores / game files can carry those code
 * words as score entries, and a Hi-Scores load copies them back. Every vblank: a 12-byte score entry of the Survival (20) /
 * Trail Blazer (40) / first CTC entry that holds a nonzero word equal to the old cave code at that address is cleared
 * (empty entry); every other entry stays as Driver 1 has it. The table = the old cave words (exe_patches with the old bases).
 * Host-only (M8: none needed on PS1 - no card ever saved by a PS1 build carries cave words). */
static const uint32_t s_c183_old[176] = {   /* 0x80086900..0x80086BBC */
    0x27BDFFE8u, 0xAFBF0014u, 0x00002021u, 0x00002821u, 0x00003021u, 0x3C020009u, 0x8C476C94u, 0x24021000u,
    0xAFA20010u, 0x0C0135ACu, 0x00000000u, 0x3C04001Du, 0x8C842E48u, 0x8FBF0014u, 0x00000000u, 0x03E00008u,
    0x27BD0018u, 0x3C028009u, 0x8C4337D0u, 0x00000000u, 0x10600010u, 0x00000000u, 0xAC4037D0u, 0x27BDFFE8u,
    0xAFBF0014u, 0x00002021u, 0x00002821u, 0x00003021u, 0x3C020009u, 0x8C476C94u, 0x24021000u, 0xAFA20010u,
    0x0C0135ACu, 0x00000000u, 0x8FBF0014u, 0x00000000u, 0x27BD0018u, 0x08070671u, 0x00000000u, 0x00000000u,
    0x9243012Eu, 0x24020208u, 0x38630001u, 0x14600002u, 0x240500A9u, 0x2405008Au, 0x11A00004u, 0x00000000u,
    0x01A02821u, 0x03E00008u, 0x01C01021u, 0x924F0000u, 0x92580002u, 0x11E0001Au, 0x2719FFFFu, 0x2F390004u,
    0x13200006u, 0x0018C8C0u, 0x033CC821u, 0x872FD000u, 0x8738D002u, 0x08021A84u, 0x00000000u, 0x2719FFFBu,
    0x1720000Fu, 0x00000000u, 0x878FCC3Cu, 0x8798CC40u, 0x19E0000Bu, 0x00000000u, 0x1B000009u, 0x00000000u,
    0x03001021u, 0x14600006u, 0x01E02821u, 0x000FC8C0u, 0x000F2880u, 0x00B92821u, 0x00AF2821u, 0x00052903u,
    0x03E00008u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x8F83D064u, 0x12420014u, 0x00000000u, 0x10600012u, 0x00131880u, 0x3C01800Au, 0x00230821u, 0x8C2311F8u,
    0x00000000u, 0x1060000Cu, 0x00000000u, 0x16400008u, 0x00000000u, 0x8F830104u, 0x24010001u, 0x10610006u,
    0x00000000u, 0x02202021u, 0x0C00EE65u, 0x02402821u, 0x0800EAD1u, 0x3C02000Au, 0x16400003u, 0x00000000u,
    0x0800EAEBu, 0x00000000u, 0x0800EABCu, 0x24020017u, 0x8F8ECCBCu, 0x8F8FD068u, 0x000E702Bu, 0x000E7240u,
    0x000F782Bu, 0x000F7A80u, 0x01CF7025u, 0x08004119u, 0x012E4825u, 0x8F830ED4u, 0x00000000u, 0x30620400u,
    0xAF82D068u, 0x30630200u, 0x080093C7u, 0xAF83CCBCu, 0xAF807170u, 0xAF80D068u, 0x0800934Du, 0xAF80CCBCu,
    0x00000000u, 0x00681825u, 0x10600003u, 0x27A40010u, 0x0801B2A0u, 0x00000000u, 0x0801B28Fu, 0x00000000u,
    0x8F89CC38u, 0x8F8AD070u, 0x16C00004u, 0x00000000u, 0x11400002u, 0x00000000u, 0x01404821u, 0x03E00008u,
    0x00000000u, 0x8F82D074u, 0x00000000u, 0x10400002u, 0x304200FFu, 0xAF820D7Cu, 0x8F83D078u, 0x00000000u,
    0x14600003u, 0x00000000u, 0x3C038009u, 0x2463AA58u, 0x03E00008u, 0x00000000u, 0x8F82D078u, 0x00000000u,
    0x14400003u, 0x00000000u, 0x3C028009u, 0x2442AA58u, 0x03E00008u, 0x00000000u, 0x00000000u, 0x00000000u,
};
static void score_sanitize_vblank(void) {
    if (psx_mod_read_word(0x8007B638u) != 0x27BDFFE8u) return;   /* the caves are not moved in this exe: nothing to clean */
    static const uint32_t tabs[3][2] = { { 0x800868ECu, 20u }, { 0x800869DCu, 40u }, { 0x80086BBCu, 1u } };
    for (int t = 0; t < 3; t++)
        for (uint32_t e = 0; e < tabs[t][1]; e++) {
            uint32_t a = tabs[t][0] + 12u * e, hit = 0;
            for (uint32_t k = 0; k < 3u; k++) {
                uint32_t w = a + 4u * k;
                if (w < 0x80086900u || w >= 0x80086BC0u) continue;
                uint32_t v = psx_mod_read_word(w);
                if (v && v == s_c183_old[(w - 0x80086900u) >> 2]) hit = 1;
            }
            if (!hit) continue;
            for (uint32_t k = 0; k < 3u; k++) psx_mod_write_word(a + 4u * k, 0u);
            fprintf(stdout, "driver.chicago: C183 score entry at 0x%08X held old cave code: cleared\n", (unsigned)a);
        }
}
/* C252 MINIS (Infrastructure #64, user probe 44: 'for how much the car is reduced, scale the hitboxes, lights, etc. too', like
 * C210's audit list). Driver 1's MINIS (0x8009D8E0) draws EVERY car at 1/4 (FUN_8003A698: the body matrix >> 2, wheels and
 * light / exhaust points with it, y + 120) and puts the physics corners at 1/4 (FUN_8001D3EC: corner table 0x80086698 >> 2;
 * Driver 1's corner shadow follows, C250's stretch keeps the D2 shadow at 1/4 too). Everything Driver 1 left full size is
 * scaled here while MINIS is on and a level runs: car-car / scenery boxes (player PBX / PBZ / PBS low half, the body offset
 * CBXT[0].cz, AI models 1-4 CBXT, the special SPBX / SPBZ; zero words = Driver 1's 186 / 520 / 169 -> / 4; the C204 door
 * zone / exit / Tanner box read these words), glow sizes (LSZ, lsz_for_car), the ground light pool (rotpoint_entry), the
 * tyre-track wheel row (SKC -> a scaled copy of the row). Each word: the writer's full value is remembered and the / 4 value
 * written; when MINIS goes off (or no level runs) the full value comes back. Camera (Driver 1 keeps its own camera with
 * MINIS) unchanged: user question. Host-only (M8: the same words from
 * guest code; a PS1 build would keep a / 4 table per word). CHI_C252_MINIS=0: off. */
static int minis_now(void) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C252_MINIS"); en = !(e && *e == '0'); }   /* default ON (tested 08.11.) */
    return en && psx_mod_game_started() && psx_mod_read_word(0x8009D8E0u) != 0u;
}
int chi_minis_now(void) { return minis_now(); }          /* C272: c204_plugin.c (MINIS enter range / push-out box) */

/* C305 + C299 redo (Infrastructure #95 10.11., user rule: MINIS scales EVERYTHING with the car; NOTES '#95 C305'). Driver 1's
 * MINIS draws every car through the draw matrix 0x800AF6A0 + car * 32 >> 2 and 120 lower (+ 180 with STILTS); its effects
 * stayed full size. The exe caves of C299 sat in libmcrd callbacks (C306), so this is host-side (entry hooks; M8: the same
 * arithmetic as exe caves once dead space exists):
 *  - ShowCarlight 0x80043FDC: the light point a0 -> a scratch SVECTOR = (full matrix ? p / 4 : p) + the model-space vector
 *    that the matrix turns into (0, +120, 0); siren bars (ra 0x800461B4) size a3 / 4. Covers brake / reverse / indicator /
 *    head / tail glows of every car and the cop bars.
 *  - Setup_Smoke 0x80047A90 from the car sites (exhaust 0x800469FC, engine 0x80046C38, fire 0x80046E30, wheelspin / burnout
 *    0x80029DE4 / 0x80029E30): the spawn point + 120 (+ 38 for the black engine smoke's and the tyre smoke's - 50), the new
 *    slot is remembered and scaled before its first update / draw (FUN_80048660 entry): Setup_Smoke's random x / z spread / 4,
 *    width, end width and growth / 4, velocity / 4 (an exhaust drift of 1-3 units / frame cannot be / 4 in integers: it keeps
 *    its speed and lives / 4 with a 4 x fade -> trail / 4), drift change / 4.
 *  - Setup_Sparks 0x80047FA4 from the car sites (car-car 0x8001C8C8, scrape 0x8001DC30, dirt 0x80029DF8, car-object
 *    0x80040514 / 0x80040684 / 0x800406C0): the new sparks' speeds / 4 (gravity + 6 / frame stays: shared update code).
 *  - Mission target arrow FUN_80056A18 / FUN_80056754: over a car target the arrow's offset + bob / 4 and + 120.
 *  - Tyre-track strips (FUN_8002A084 entry, before they are drawn): width 40 -> 10 and 10 -> 3 above the road; the second
 *    strip's + 25 -> + 6 in minis_vblank's SKC copy. C281's beam sort box / 16 (lx / lz are local / 4 under MINIS).
 * Every branch needs MINIS on: MINIS off = Driver 1 bit for bit. CHI_C305=0: off (default ON since #95's C305 window). */
static int c305_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C305"); v = !(e && *e == '0'); }   /* default ON since #95's C305 window */
    return v && minis_now();
}
#define C305_SMK      0x800B92A0u    /* 80 x 0x50 smoke / spark slots */
#define C305_SMK_CNT  0x8009742Cu    /* slots in use */
#define C305_SMK_FREE 0x800BB530u    /* s16 free list */
static uint32_t s_c305_pt;           /* 8 scratch SVECTORs (guest) */
static struct { uint8_t slot, kind; int32_t rx, rz; } s_c305_pend[48];
static int s_c305_np;
static uint32_t s_c305_tgt;
static int32_t c305_dy(void) { return psx_mod_read_word(0x8009D8E4u) ? 180 : 120; }
static int32_t c305_abs(int32_t v) { return v < 0 ? -v : v; }
static void c500_light(struct CPUState* cpu);              /* C500 (#176): no 16-bit-wrapped light of a far car */
static void c851_bar(struct CPUState* cpu);                /* C851 (#361, chicago/c851): the player pack's bar on its own lamps */
static void c678_light(struct CPUState* cpu);              /* C678 (#235): near car-light sprites (after C305's point) */
static void c305_light_body(struct CPUState* cpu);
static void c305_light_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    c305_light_body(cpu);
    c678_light(cpu);
}
static void c305_light_body(struct CPUState* cpu) {
    c650_light(cpu);                                     /* C650 (#216): no light bar on a police bus (CHI_C650, default off) */
    c500_light(cpu);
    if (cpu->gpr[31] == 0x800461B4u) {                   /* C504 test aid (CHI_C504_LOG=1): which words each bar light saw */
        static int lg = -1, n[2];
        if (lg < 0) { const char* e = getenv("CHI_C504_LOG"); lg = e && *e == '1'; }
        if (lg && n[cpu->gpr[5] != 0u]++ < 60) fprintf(stdout, "driver.chicago: C504 f%u bar light car %u with %s words\n", (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)cpu->gpr[5], s_c504_d1 ? "Driver 1" : "city");
        c851_bar(cpu);                                   /* #361 C851: car 0's bar flares at its pack's lamp point (CHI_C851) */
        c627_bar(cpu);                                   /* #204 C627 GIANT: the own car's light bar x 1.5 (point + size) */
    }
    if (!c305_on()) return;
    uint32_t car = cpu->gpr[5];
    if (car > 24u) return;
    if (!s_c305_pt && !(s_c305_pt = psx_mod_alloc_guest_memory(64u, 16u))) return;
    static uint32_t k;
    uint32_t mb = 0x800AF6A0u + 32u * car, pa = cpu->gpr[4], q = s_c305_pt + 8u * (k++ & 7u);
    int32_t m[9], p[3];
    for (int i = 0; i < 9; i++) m[i] = (int16_t)psx_mod_read_half(mb + 2u * (uint32_t)i);
    for (int i = 0; i < 3; i++) p[i] = (int16_t)psx_mod_read_half(pa + 2u * (uint32_t)i);
    int full = c305_abs(m[0]) + c305_abs(m[1]) + c305_abs(m[2]) >= 2900;   /* full rotation 4096..7094, the mini's 1024..1774 */
    int32_t off = c305_dy() * (full ? 1 : 16);
    for (int j = 0; j < 3; j++) {
        int32_t v = (full ? p[j] / 4 : p[j]) + (int32_t)(((int64_t)m[3 + j] * off) >> 12);
        psx_mod_write_half(q + 2u * (uint32_t)j, (uint16_t)(int16_t)(v < -32768 ? -32768 : v > 32767 ? 32767 : v));
    }
    psx_mod_write_half(q + 6u, 0);
    cpu->gpr[4] = q;
    if (cpu->gpr[31] == 0x800461B4u) cpu->gpr[7] = (uint32_t)((int32_t)(int16_t)cpu->gpr[7] / 4);   /* siren bar size */
}
static void c305_pend_add(uint32_t n, int kind, int32_t rx, int32_t rz) {
    uint32_t cnt = psx_mod_read_word(C305_SMK_CNT);
    for (uint32_t i = 0; i < n && cnt + i < 0x50u && s_c305_np < 48; i++) {
        int16_t sl = (int16_t)psx_mod_read_half(C305_SMK_FREE + 2u * (cnt + i));
        if (sl < 0 || sl >= 0x50) continue;
        s_c305_pend[s_c305_np].slot = (uint8_t)sl; s_c305_pend[s_c305_np].kind = (uint8_t)kind;
        s_c305_pend[s_c305_np].rx = rx; s_c305_pend[s_c305_np].rz = rz; s_c305_np++;
    }
}
static void c305_smoke_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!c305_on()) return;
    int32_t dy;
    switch (cpu->gpr[31]) {
    case 0x800469FCu: case 0x80046E30u: dy = c305_dy(); break;                               /* exhaust, fire */
    case 0x80046C38u: dy = c305_dy() + (cpu->gpr[7] == 1u ? 38 : 0); break;                  /* engine (black: - 50) */
    case 0x80029DE4u: case 0x80029E30u: dy = 38; break;                                       /* wheelspin / burnout */
    default: return;
    }
    uint32_t pos = cpu->gpr[4];
    psx_mod_write_word(pos + 4u, (uint32_t)((int32_t)psx_mod_read_word(pos + 4u) + dy));
    c305_pend_add(1u, 1, (int32_t)psx_mod_read_word(pos), (int32_t)psx_mod_read_word(pos + 8u));
}
static void c305_sparks_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!c305_on()) return;
    switch (cpu->gpr[31]) {
    case 0x8001C8C8u: case 0x8001DC30u: case 0x80029DF8u: case 0x80040514u: case 0x80040684u: case 0x800406C0u: break;
    default: return;
    }
    c305_pend_add(cpu->gpr[6] > 0x50u ? 0x50u : cpu->gpr[6], 2, 0, 0);
}
static void c305_hw(uint32_t a, int32_t div, int32_t mn) {
    int32_t v = (int16_t)psx_mod_read_half(a) / div;
    if (mn && v < mn) v = mn;
    psx_mod_write_half(a, (uint16_t)(int16_t)v);
}
static void c305_update_entry(struct CPUState* cpu, uint32_t address) {      /* FUN_80048660: smoke / spark update + draw */
    (void)cpu; (void)address;
    c414_shadow_sweep();                                 /* C414 (#141): after every DrawCar of this frame */
    for (int i = 0; i < s_c305_np; i++) {
        uint32_t b = C305_SMK + 0x50u * s_c305_pend[i].slot;
        if (!psx_mod_read_word(b + 0x48u)) continue;
        if (s_c305_pend[i].kind == 2) {                                        /* sparks: speeds / 4 */
            for (uint32_t o = 0x20u; o <= 0x24u; o += 2u) c305_hw(b + o, 4, 0);
            continue;
        }
        int32_t x = (int32_t)psx_mod_read_word(b), z = (int32_t)psx_mod_read_word(b + 8u);
        psx_mod_write_word(b, (uint32_t)(s_c305_pend[i].rx + (x - s_c305_pend[i].rx) / 4));
        psx_mod_write_word(b + 8u, (uint32_t)(s_c305_pend[i].rz + (z - s_c305_pend[i].rz) / 4));
        c305_hw(b + 0x38u, 4, 1); c305_hw(b + 0x3Au, 4, 1); c305_hw(b + 0x40u, 4, 0);   /* width, end width, growth */
        int32_t v[3], mx = 0;
        for (int k = 0; k < 3; k++) {
            v[k] = (int32_t)psx_mod_read_word(b + 0x10u + 4u * (uint32_t)k);
            if (c305_abs(v[k]) > mx) mx = c305_abs(v[k]);
        }
        if (mx >= 4) {
            for (int k = 0; k < 3; k++) psx_mod_write_word(b + 0x10u + 4u * (uint32_t)k, (uint32_t)(v[k] / 4));
        } else if (mx > 0) {                                                    /* 1-3 units / frame: life / 4, fade x 4 */
            uint32_t lw = psx_mod_read_word(b + 0x44u), life = lw & 0xFFu;
            psx_mod_write_word(b + 0x44u, (lw & ~0xFFu) | (life / 4u ? life / 4u : 1u));
            int32_t ts = (int16_t)psx_mod_read_half(b + 0x3Eu);
            psx_mod_write_half(b + 0x3Eu, (uint16_t)(int16_t)(ts * 4 > 0x7FFF ? 0x7FFF : ts * 4));
        }
        for (uint32_t o = 0x20u; o <= 0x24u; o += 2u) c305_hw(b + o, 4, 0);  /* drift change */
    }
    s_c305_np = 0;
}
static void c305_target_entry(struct CPUState* cpu, uint32_t address) { (void)address; s_c305_tgt = cpu->gpr[4]; }
static void c305_arrow_entry(struct CPUState* cpu, uint32_t address) {      /* FUN_80056754(model, &pos, flag) */
    (void)address;
    uint32_t t = s_c305_tgt;
    s_c305_tgt = 0;
    if (!t || !c305_on()) return;
    uint32_t v = psx_mod_read_word(t + 0x10u);
    if (v < 0x8009B16Cu || v >= 0x8009B16Cu + 25u * 0x18Cu || (v - 0x8009B16Cu) % 0x18Cu) return;   /* not a car */
    int32_t tx = (int32_t)psx_mod_read_word(v), ty = (int32_t)psx_mod_read_word(v + 4u), tz = (int32_t)psx_mod_read_word(v + 8u);
    if (psx_mod_read_word(t + 0xCu) & 0x40u) ty = -ty;                       /* FUN_80067E58: flag 0x40 = y up (negate) */
    uint32_t p = cpu->gpr[5];
    int32_t px = (int32_t)psx_mod_read_word(p), py = (int32_t)psx_mod_read_word(p + 4u), pz = (int32_t)psx_mod_read_word(p + 8u);
    psx_mod_write_word(p, (uint32_t)(tx + (px - tx) / 4));
    psx_mod_write_word(p + 4u, (uint32_t)(ty + c305_dy() + (py - ty) / 4));
    psx_mod_write_word(p + 8u, (uint32_t)(tz + (pz - tz) / 4));
}
#include "chicago/c911/c911_sea.c"     /* C911 (#415): Extra draw: open water out to the horizon, behind everything (CHI_C911, default off) */
static void c305_skid_entry(struct CPUState* cpu, uint32_t address) {       /* FUN_8002A084 draws the tyre tracks */
    (void)cpu; (void)address;
    static uint32_t fixed[4][64][2];
    static const uint8_t pr[4][2] = { { 4, 0x10 }, { 0xC, 0x18 }, { 0x1C, 0x28 }, { 0x24, 0x30 } };
    c504_bar_city();                                     /* C504 (#176): after the player's bar, before the AI cars' */
    c365_tint_flush();                                   /* C365 (#118): the last car's pool (after all cars) */
    c380_sky_halve();                                    /* C380 (#123): DrawSkyDome ran just before: D2's half-bright reflection */
    c884_sky(cpu);                                       /* C884 (#371): sky log (CHI_C884_LOG, default off) */
    c911_sea(cpu);                                       /* C911 (#415): the far water sheet, spliced in right after the dome */
    c696_skid();                                         /* #246 C696: new strips centred, the car's tyre width */
    c627_skid();                                         /* #204 C627 GIANT: tyre-track strips x 1.5 */
    if (!c305_on()) return;
    for (uint32_t t = 0; t < 4u; t++)
        for (uint32_t i = 0; i < 64u; i++) {
            uint32_t s = 0x800A295Cu + 0xD00u * t + 0x34u * i;
            uint32_t w4 = psx_mod_read_word(s + 4u), w10 = psx_mod_read_word(s + 0x10u);
            if (fixed[t][i][0] == w4 && fixed[t][i][1] == w10) continue;      /* already narrowed */
            if (c696_managed(t)) { fixed[t][i][0] = w4; fixed[t][i][1] = w10; continue; }   /* #246 C696 owns these strips */
            for (int k = 0; k < 4; k++) {
                int32_t a = (int32_t)psx_mod_read_word(s + pr[k][0]), c = (int32_t)psx_mod_read_word(s + pr[k][1]);
                psx_mod_write_word(s + pr[k][0], (uint32_t)(c + (a - c) / 4));
            }
            for (uint32_t o = 8u; o <= 0x2Cu; o += 0xCu)                      /* 10 -> 3 above the road */
                psx_mod_write_word(s + o, (uint32_t)((int32_t)psx_mod_read_word(s + o) + 7));
            fixed[t][i][0] = psx_mod_read_word(s + 4u); fixed[t][i][1] = psx_mod_read_word(s + 0x10u);
        }
}
static void minis_vblank(void) {
    static const struct { uint32_t a; uint8_t half; int16_t dflt; } f[] = {
        { 0x80093384u, 0, 186 }, { 0x80093388u, 0, 520 }, { 0x8009338Cu, 1, 169 }, { 0x80093774u, 1, 0 },
        { 0x80093778u, 1, 186 }, { 0x8009377Au, 1, 520 }, { 0x8009377Cu, 1, 0 },
        { 0x80093780u, 1, 186 }, { 0x80093782u, 1, 520 }, { 0x80093784u, 1, 0 },
        { 0x80093788u, 1, 186 }, { 0x8009378Au, 1, 520 }, { 0x8009378Cu, 1, 0 },
        { 0x80093790u, 1, 186 }, { 0x80093792u, 1, 520 }, { 0x80093794u, 1, 0 },
        { 0x800933ACu, 0, -1 }, { 0x800933B0u, 1, -1 } };   /* -1: zero stays zero (no special) */
    enum { NF = sizeof f / sizeof f[0] };
    static uint32_t full[NF], mini[NF], skc_src, skc_copy;
    static uint8_t act[NF], skc_act;
    int on = minis_now();
    for (int i = 0; i < NF; i++) {
        uint32_t cur = f[i].half ? psx_mod_read_half(f[i].a) : psx_mod_read_word(f[i].a);
        if (on) {
            if (act[i] && cur == mini[i]) continue;
            int32_t v = f[i].half ? (int16_t)cur : (int32_t)cur;
            if (v == 0 && f[i].dflt < 0) { act[i] = 0; continue; }
            if (v == 0) v = f[i].dflt;
            int32_t m = v >= 0 ? (v + 2) / 4 : -((2 - v) / 4);
            full[i] = cur; mini[i] = f[i].half ? (uint32_t)(uint16_t)m : (uint32_t)m; act[i] = 1;
            if (f[i].half) psx_mod_write_half(f[i].a, (uint16_t)mini[i]); else psx_mod_write_word(f[i].a, mini[i]);
        } else if (act[i]) {
            if (cur == mini[i]) { if (f[i].half) psx_mod_write_half(f[i].a, (uint16_t)full[i]); else psx_mod_write_word(f[i].a, full[i]); }
            act[i] = 0;
        }
    }
    /* tyre tracks: SKC 0x800937A4 = the cosmetics row whose wheel points (+0x40, 4 x {x, y, z, pad} int16) place the marks */
    uint32_t skc = psx_mod_read_word(0x800937A4u);
    if (on && skc && (skc_act ? skc == skc_copy : 1)) {
        if (!skc_act) skc_src = skc;
        if (!skc_copy) skc_copy = psx_mod_alloc_guest_memory(128u, 16u);
        if (skc_copy) {
            for (uint32_t k = 0; k < 25u; k++) psx_mod_write_word(skc_copy + 4u * k, psx_mod_read_word(skc_src + 4u * k));
            for (uint32_t w = 0; w < 4u; w++)
                for (uint32_t c = 0; c < 3u; c += 2u) {
                    uint32_t a = skc_copy + 0x40u + 8u * w + 2u * c;
                    psx_mod_write_half(a, (uint16_t)(int16_t)((int16_t)psx_mod_read_half(a) / 4));
                }
            if (c305_on()) {   /* C305: FUN_800299B8 adds + 25 to wheel 2's x (the second track strip): - 19 -> + 6 = / 4 */
                uint32_t a = skc_copy + 0x40u + 8u * 2u;
                psx_mod_write_half(a, (uint16_t)(int16_t)((int16_t)psx_mod_read_half(a) - 19));
            }
            if (skc != skc_copy) psx_mod_write_word(0x800937A4u, skc_copy);
            skc_act = 1;
        }
    } else if (on && skc_act && skc != skc_copy) {
        skc_src = skc;                                   /* the writer chose another row: copy that one next vblank */
        psx_mod_write_word(0x800937A4u, skc_copy ? skc_copy : skc);
    } else if (!on && skc_act) {
        if (skc == skc_copy) psx_mod_write_word(0x800937A4u, skc_src);
        skc_act = 0;
    }
}
/* C273 (Infrastructure #83, user probe 45 review: 'the car reflection looks glossy / does not fit, worst at night / in rain;
 * Driver 1's standard car is right, the others not'). Driver 1 (DrawCar FUN_8003A698 -> FUN_8003B168 -> FUN_8003A45C): only
 * resident model 0 (the player's car; group build FUN_8003BDC8(.., param_5 = 1) puts its GT3 / GT4 polygons, ~3/4 of the
 * body, into lists 8-11) gets the environment pass: FUN_8003DF94(.., param_6 = s0 = 1) adds before each of those polygons an
 * ADDITIVE (abr 1) FT3 textured from the first pair page's texture 0 (tpage 0x80086F30[*0x800974B4] | 0x20, CLUT
 * 0x80087030[page * 32]), UVs from the scratchpad env table 0x1F800038, colour = 0x800BC7AC[polygon index] (14, or 23 on 36
 * listed polygons; 0x8008A910; 48 for the special in mode 8): the same strength day, night and rain (the body darkens to
 * 0x1A1A1A at night, the reflection does not). Texture 0 of a Driver 1 map's own pair = its BIGSKY env picture. AI models
 * (civilians, cops, specials) never get it. Driver 2 has no car environment map at all (REDRIVER2 main.c:
 * Init_Reflection_Mapping 'obsolete, used nowhere'; cars.c DrawCarObject draws body / bottom / wheel arches only).
 * A car pack replaces the WHOLE pair (H-tex), so the pass sampled the pack's own page A at u 14..74, v 21..84 (probe 45
 * runner c273_cars: Driver 1 packs = their damage / body texels -> the mottled 'glossy' coat, worst on a dark night body;
 * Driver 2 packs = CLUT 0's first colour, a flat tint, e.g. Havana (128, 224, 0)). With CHI_C273 (default ON, =0 off) a pack car (every car
 * in the Driver 2 maps incl. the city's own car (its converted pair has no BIGSKY either), every picked car in the
 * Driver 1 maps) draws its body without the pass (K147's s0 = 0 path, cave
 * word 0x8008A67C 'addiu s0, zero, 1' -> 0): exactly Driver 2's look for Driver 2 cars and the look every Driver 1 model
 * other than the player's car has in Driver 1. The map's own car without a pack keeps Driver 1's pass (classic untouched).
 * Host-only (M8: the cave reads a flag word instead of the code write). Default ON since the #83 test (09.11.), =0 off. */
static int c273_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C273"); v = !(e && *e == '0'); }
    return v;
}
/* C273 round 2 (#83, Strategy / user rule beyond Driver 2: 'reflections on every car the player drives, in every map'):
 * CHI_C273R gives every car pack / Driver 2-map car a REAL env pass from the map's own sky (Driver 2 has no car env map:
 * this is a user rule). The sky panorama LoadSky 0x8004ED34 put in VRAM is the map's sky for its time / weather (Driver 1:
 * per city + night + rain; Driver 2 cities: their day / night / rain / dawn / dusk SKY0 skies): 4-bit tpage *0x800974F8
 * (x 512, y 0), 12 images of 64 x 42 (4 across, rows v 0 / 42 / 84), CLUT words 0x800BDD20[0..11]. The pass is pointed at
 * image 4 (row 1 = the open sky, col 0): FUN_8003A45C's page index load (0x8003A474 lw *0x800974B4) -> page 126 (an unused
 * slot: tpage 0xF / CLUT 0x043C defaults) whose tpage / CLUT words = the sky's; FUN_8003BA7C's env UVs (u, v = (4096 - n) >> 7
 * + car x / z >> 8 & 63: 0..127) -> u = (4096 - nx) >> 8 + (x >> 8 & 31) = 0..63, v = (4096 - nz) >> 8 + 42 = 42..74: inside
 * that one image (its own CLUT). Same strength as Driver 1 (table 0x800BC7AC 14 / 23 per polygon, additive): the sky picture
 * itself is dark at night / grey in rain, so the reflection follows the surroundings. The map's own Driver 1 car without a
 * pack keeps Driver 1's BIGSKY pass and UVs (classic bit-exact: every word back to Driver 1's). Traffic: never (both games).
 * Host-only binding (M8: the 7 code words + 2 table words from a guest routine at level start). Default ON (#83 test), =0 off;
 * then CHI_C273 (no pass) applies. Taken AI models: none (their groups have no env lists; see NOTES). */
static int c273r_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C273R"); v = !(e && *e == '0'); }   /* default ON (#83 8-class test 09.11.) */
    return v;
}
#define C273R_PAGE 126u
static const uint32_t k_c273r[7][3] = {             /* address, Driver 1's word, the sky-env word */
    { 0x8003A474u, 0x8C8474B4u, 0x2404007Eu },          /* lw a0, 0x74b4(a0) -> addiu a0, zero, 126 */
    { 0x8003BADCu, 0x3073003Fu, 0x3073001Fu },          /* andi s3, v1, 0x3f -> 0x1f (u scroll 0..31) */
    { 0x8003BAF8u, 0x3052003Fu, 0x3412002Au },          /* andi s2, v0, 0x3f -> ori s2, zero, 42 (v base row 1) */
    { 0x8003BB70u, 0x000211C3u, 0x00021203u },          /* sra v0, v0, 7 -> 8 (u) */
    { 0x8003BB78u, 0x000211C3u, 0x00021203u },
    { 0x8003BB98u, 0x000211C3u, 0x00021203u },          /* (v) */
    { 0x8003BBA0u, 0x000211C3u, 0x00021203u },
};
/* C472 (2): the u scroll as a triangle wave (x >> 8 = v1 at 0x8003BADC): s3 = ((v1 << 26 >> 31) ^ v1) & 31 = 0..31..0, no jump.
 * The z scroll's two words are free under C273R (s2 = 42 const) and the nop sits in lw v1's delay slot (s3 only). */
static const uint32_t k_c472[4][3] = {               /* address, Driver 1's word, the C472 word */
    { 0x8003BADCu, 0x3073003Fu, 0x00039E80u },          /* andi s3, v1, 0x3f -> sll s3, v1, 26 (C273R's 0x1f also accepted) */
    { 0x8003BAE0u, 0x00021203u, 0x00139FC3u },          /* sra v0, v0, 8 -> sra s3, s3, 31 */
    { 0x8003BAE4u, 0x00021023u, 0x02639826u },          /* negu v0, v0 -> xor s3, s3, v1 */
    { 0x8003BAECu, 0x00000000u, 0x3273001Fu },          /* nop -> andi s3, s3, 0x1f */
};
/* C488 (2) (#174): in a Driver 2 city the reflected sky is the panorama's TOP row (image 0, v base 0) instead of row 1 (image 4,
 * v base 42): in the Driver 2 skies row 1 holds the horizon (Rio's Sugarloaf / Morro, Las Vegas' mountains, Havana's skyline
 * B; package sky.bin: image 4's sampled window up to 36 % dark texels vs 0 % in image 0 for every sky) = the dark mottled
 * patches moving over the player's car; the Driver 1 skies' row 1 (what a pack reflects in a Driver 1 map) is open sky. Same
 * strength / UV rule; only the CLUT index and the v base word. Driver 1 maps unchanged. */
static int c488_on(void);
#define C488_VBASE0 0x34120000u                         /* ori s2, zero, 0 (C273R: 42) */
static int c488_part(char k) {   /* test aid: CHI_C488_LFILE / CHI_C488_EFILE = the light / env part only while that file exists */
    static const char* f[2] = { (const char*)1, (const char*)1 };
    static uint32_t vb[2]; static int st[2] = { -1, -1 };
    int i = k == 'e';
    if (f[i] == (const char*)1) f[i] = getenv(i ? "CHI_C488_EFILE" : "CHI_C488_LFILE");
    return !f[i] || !*f[i] || ab_file_vbl(f[i], &vb[i], &st[i]);
}
static int c488_env0(void) { return c488_on() && c488_part('e') && chicago_active(); }
/* C553 (#187): BIGSKY mode of the C273R words - Driver 1's own UV rule (sra 7, u / v scroll & 63 = 0..127 on a 128 x 128 picture)
 * with the picture's offset inside its tpage added by FUN_8003BA7C's '4096 - n' words (addiu v0, v1, 0x1000 -> 0x1000 + off x 128:
 * ((4096 - n) + off x 128) >> 7 = (4096 - n) >> 7 + off, 0 <= 4096 - n <= 8192 so the bgez path always runs). */
static int s_c553_act;                                   /* set by c273_vblank: BIGSKY uploaded + page 126 points at it */
static uint32_t s_c553_uoff, s_c553_voff;                /* the picture's u / v inside its tpage */
static int s_c553_half_mode;                             /* 1 = the 64 x 64 picture (sra 8, & 31) */
#define C553_VHALF 0x3052001Fu                           /* 0x8003BAF8: andi s2, v0, 0x1f (the v scroll at half scale) */
#define C553_D1_NEG 0x24621000u                          /* 0x8003BB68 / 0x8003BB90: addiu v0, v1, 0x1000 */
static int c273r_words(int on) {                        /* 1 = all words as wanted; an unknown word -> hands off (0) */
    int b = on && s_c553_act;                            /* C553: Driver 1's UV words + the BIGSKY offsets */
    int t = on && c472_on() && !b;                       /* C472 (2): the triangle-wave scroll on top of C273R */
    int e0 = on && c488_env0() && !b;                    /* C488 (2): v base 0 (row 0) */
    static const uint32_t neg[2] = { 0x8003BB68u, 0x8003BB90u };
    for (int i = 0; i < 7; i++) {
        uint32_t w = psx_mod_read_word(k_c273r[i][0]);
        if (w != k_c273r[i][1] && w != k_c273r[i][2] && !(i == 1 && w == k_c472[0][2]) && !(i == 2 && (w == C488_VBASE0 || w == C553_VHALF))) return 0;
    }
    for (int i = 1; i < 4; i++) {
        uint32_t w = psx_mod_read_word(k_c472[i][0]);
        if (w != k_c472[i][1] && w != k_c472[i][2]) return 0;
    }
    for (int i = 0; i < 2; i++) {                        /* C553's words: Driver 1's or 'addiu v0, v1, imm' with our offset */
        uint32_t w = psx_mod_read_word(neg[i]);
        if (w != C553_D1_NEG && (w & 0xFFFF0000u) != 0x24620000u) return 0;
    }
    for (int i = 0; i < 7; i++) {
        uint32_t want = (b && i == 2 && s_c553_half_mode) ? C553_VHALF : (b && i > 0) ? k_c273r[i][s_c553_half_mode ? 2 : 1] : (i == 1 && t) ? k_c472[0][2] : (i == 2 && e0) ? C488_VBASE0 : k_c273r[i][on ? 2 : 1];
        if (psx_mod_read_word(k_c273r[i][0]) != want) psx_mod_write_code_word(k_c273r[i][0], want);
    }
    for (int i = 1; i < 4; i++) {
        uint32_t want = k_c472[i][t ? 2 : 1];
        if (psx_mod_read_word(k_c472[i][0]) != want) psx_mod_write_code_word(k_c472[i][0], want);
    }
    for (int i = 0; i < 2; i++) {
        uint32_t want = b ? 0x24620000u | ((0x1000u + (s_c553_half_mode ? 256u : 128u) * (i ? s_c553_voff : s_c553_uoff)) & 0xFFFFu) : C553_D1_NEG;
        if (psx_mod_read_word(neg[i]) != want) psx_mod_write_code_word(neg[i], want);
    }
    return 1;
}
/* C455 (Infrastructure #157, Strategy 15.11. from the user's 'dark / dim spots, inconsistent blocks on cars in Driver 2 missions'):
 * Driver 2 has no car environment pass at all: draw.c DrawAllCars -> cars.c DrawCar -> DrawCarObject -> plotNewCarModel draws
 * the wheel arches (plotCarPolyB3), the bottom (plotCarPolyFT3) and the body (plotCarPolyGT3 / GT3nolight, opaque 0x34 prims),
 * nothing additive; main.c Init_Reflection_Mapping is commented out ('obsolete and used NOWHERE'). Driver 1's player-car env
 * pass (FUN_8003BA7C UVs, FUN_8003DF94 additive FT3 before each listed body polygon; here C273R's sky picture at C320's even
 * 14) draws polygon-shaped light / dark facets, worst on dented cars. CHI_C455=1 (runtime, default OFF): while a Driver 2 city
 * runs in the D2 slot (chicago_active(): rides, missions, demos) the K147 env word = 'addiu s0, zero, 0' for every car (also
 * the C364 drawer, which reads the same word) and C273R's words stay Driver 1's; Driver 1 cities (incl. pack cars there) run
 * the unchanged C273 / C273R path. This overrides C273R (user rule beyond Driver 2) in the Driver 2 cities only.
 * Test aid CHI_C455_ABFILE=path: C455 acts only while that file exists. M8: the same word from the level-start code. */
static int c455_on(void) {                              /* C519 (#178): A/B file checked once per vblank (ab_file_vbl) */
    static int v = -1, ab_st = -1;
    static const char* ab;
    static uint32_t ab_vbl;
    if (v < 0) { const char* e = getenv("CHI_C455"); v = e && *e && *e != '0'; ab = getenv("CHI_C455_ABFILE"); }
    if (!v) return 0;
    if (ab && *ab) return ab_file_vbl(ab, &ab_vbl, &ab_st);
    return 1;
}
/* C551 (Infrastructure #187, user probe 55 snap 63 'Interview: car shadows look wrong' = the picked car's body covered in a
 * dark camouflage of garage texels): Interview (CITY 2, an indoor level) never runs LoadSky, so the sky words of the LAST
 * level stay in RAM (tpage *0x800974F8 = 8, CLUTs 0x800BDD20[..]); C273R took them as 'a sky is loaded' and pointed a pack
 * car's env pass at VRAM (512, 0), which in Interview holds the garage's own textures (snap RAM: page 126 = tpage 0008 /
 * CLUT 3C19, A474 = 126; reproduced: Take a Ride Miami -> quit -> Interview with d2_vegas_m00). A fresh boot into Interview
 * has no sky words and takes C273's no-pass path (clean car). CHI_C551=1 (runtime, default OFF): no C273R sky pass while
 * CITY is 2 -> C273's rule (body without the env pass, = the fresh-boot look). Driver 1's own Interview car (no pack) is
 * untouched (C273R never acts without a pack there). M8: one CITY compare in the same guest words' writer. */
static int c551_nosky(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C551"); v = e && *e && *e != '0'; }
    return v && psx_mod_read_word(0x80096834u) == 2u;
}
/* C553 (Infrastructure #187, user probe 55: 'Driver 1 maps show a shine / reflection on top of cars while driving; wanted in the
 * Driver 2 maps too'). Driver 1's shine = the player-car env pass (FUN_8003A45C -> FUN_8003DF94 additive FT3 per body polygon,
 * UVs FUN_8003BA7C: (4096 - normal) >> 7 + (car x / z >> 8 & 63) = 0..127 on BIGSKY, a 128 x 128 high-contrast grey cloud
 * picture: bright and dark blobs that slide over the roof while the car moves). In the Driver 2 cities C273R / C488 reflect
 * the TOP row of the city's own sky panorama (64 x 42 image 0, u 0..63, v constant): a near-even sky colour that moves
 * only with x = an even +16..27 tint, no visible shine. Driver 2 itself has no car env map (REDRIVER2 cars.c plotNewCarModel:
 * arches / bottom / GT3 body, nothing else) -> beyond Driver 2 (user rule, like C273R). CHI_C553=1 (runtime, default OFF;
 * package CHI_C553=1 writes assets/c553_bigsky.bin = Driver 1's BIGSKY + CLUT from the user's LA level): in a Driver 2 city
 * the picture is kept in a free VRAM block (CHI_C553_POS=x,y,cx,cy overrides; re-uploaded when overwritten), page 126
 * points at it and FUN_8003BA7C runs Driver 1's own UV words (sra 7, & 63 both axes) + the block's offset in its tpage
 * (c273r_words). Strength stays C320's even 14 (C472 (3)'s per-vertex weight by day). Driver 1 maps unchanged (packs there:
 * C273R's sky; the own car: Driver 1's words). M8: host-only upload (PS1: the picture in the converted level's permanent
 * page + 2 exe words at level start). */
static int c553_on(void) {                              /* test aid CHI_C553_ABFILE=path: acts only while that file exists */
    static int v = -1, ab_st = -1;
    static const char* ab;
    static uint32_t ab_vbl;
    if (v < 0) { const char* e = getenv("CHI_C553"); v = e && *e && *e != '0'; ab = getenv("CHI_C553_ABFILE"); }
    if (!v) return 0;
    if (ab && *ab) return ab_file_vbl(ab, &ab_vbl, &ab_st);
    return 1;
}
/* Where the picture goes: no VRAM block is free in every Driver 2 city (#187 survey: 0 free 32 x 128 / 16 x 64 blocks over
 * Chicago + Havana drives), but the player car's FIRST pair page - Driver 1's own BIGSKY page - mostly has room: 49 of 74 car
 * packs leave its top-left quarter (u 0..127, v 0..127 = BIGSKY's place in Driver 1) empty. At each car (re)load the plugin
 * looks for an all-zero 128 x 128 window in that page (u, v <= 128, never the minimap tile cache u 128.., v ..127), else a
 * 64 x 64 one (BIGSKY halved; UVs at C273R's half scale with the v scroll back), and keeps the picture there; none free ->
 * C273R's sky stays. CLUT: one 16-word slot (default VRAM 1008, 500: zero in all 16 survey samples of the 4 cities; CHI_C553_CLUT=x,y), written only while
 * zero or ours. */
static int s_c553_clut[2] = { 1008, 500 };
static uint16_t s_c553_px[32 * 128], s_c553_half[16 * 64], s_c553_cl[16];
static int c553_load(void) {
    static int have = -1;
    if (have >= 0) return have;
    have = 0;
    const char* e = getenv("CHI_C553_CLUT");
    if (e && *e) { int p[2]; if (sscanf(e, "%d,%d", &p[0], &p[1]) == 2 && p[0] >= 0 && !(p[0] & 15) && p[0] + 16 <= 1024 && p[1] >= 0 && p[1] < 512) memcpy(s_c553_clut, p, sizeof p); }
    FILE* f = fopen(ASSET_ROOT "c553_bigsky.bin", "rb");
    if (f) {
        uint32_t h[2];
        have = fread(h, 4, 2, f) == 2 && h[0] == 0x33353543u && fread(s_c553_cl, 2, 16, f) == 16 && fread(s_c553_px, 2, 32 * 128, f) == 32 * 128;
        fclose(f);
    }
    for (int y = 0; y < 64; y++)                         /* halved: every other texel / row (4 texels per halfword) */
        for (int x = 0; x < 16; x++) {
            uint16_t a = s_c553_px[(2 * y) * 32 + 2 * x], b = s_c553_px[(2 * y) * 32 + 2 * x + 1];
            s_c553_half[y * 16 + x] = (uint16_t)((a & 0xFu) | ((a >> 8) & 0xFu) << 4 | (b & 0xFu) << 8 | ((b >> 8) & 0xFu) << 12);
        }
    fprintf(stdout, "driver.chicago: C553 BIGSKY %s (CLUT VRAM %d,%d)\n", have ? "loaded" : "missing", s_c553_clut[0], s_c553_clut[1]);
    fflush(stdout);
    return have;
}
static uint16_t s_c553_tp;                               /* the tpage holding the picture (page 126 points at it) */
static uint16_t c553_tpage(void) { return s_c553_tp; }
static uint16_t c553_clutw(void) { return (uint16_t)(((uint32_t)s_c553_clut[1] << 6) | ((uint32_t)s_c553_clut[0] >> 4)); }
static int c553_zero(const uint16_t* v, int x, int y, int w, int h) {
    for (int r = 0; r < h; r++) for (int c = 0; c < w; c++) if (v[(size_t)(y + r) * 1024u + (size_t)(x + c)]) return 0;
    return 1;
}
static int c553_same(const uint16_t* v, int x, int y, int w, int h, const uint16_t* px) {
    for (int r = 0; r < h; r++) if (memcmp(v + (size_t)(y + r) * 1024u + (size_t)x, px + (size_t)r * (size_t)w, (size_t)w * 2u)) return 0;
    return 1;
}
static int c553_tp_ok(uint16_t tp) { return tp != 0xFu && (tp & 15u) >= 8u && !(tp & ~0x1Fu); }   /* texture pages only (x >= 512) */
int gpu_c777_active(void);                                /* C777 (#297, runtime gpu_render.c; PSX_C777, default OFF) */
/* C777: a VRAM view for c553_slot: the rects it reads (the 3 candidate pages' 64 x 256 blocks, the picture, the CLUT row) from
 * the runtime's copies, at their VRAM positions in a host buffer; NULL = C777 off -> the fenced pointer. */
static uint16_t* c777_c553_view(uint32_t page, int px, int py, int pw, int ph) {
    static uint16_t* sh;
    if (!sh && !(sh = (uint16_t*)calloc(1024u * 512u, 2u))) return NULL;
    int r[5][4], k = 0;
    uint32_t cand[3] = { page, page + 1u, s_pair_b >= 0 ? (uint32_t)s_pair_b : page };
    for (int c = 0; c < 3; c++) {
        uint16_t ctp = psx_mod_read_half(0x80086F30u + 2u * cand[c]);
        if (!c553_tp_ok(ctp)) continue;
        r[k][0] = (ctp & 15) * 64; r[k][1] = ((ctp >> 4) & 1) * 256; r[k][2] = 64; r[k][3] = 256; k++;
    }
    if (px >= 0) { r[k][0] = px; r[k][1] = py; r[k][2] = pw; r[k][3] = ph; k++; }
    r[k][0] = s_c553_clut[0]; r[k][1] = s_c553_clut[1]; r[k][2] = 16; r[k][3] = 1; k++;
    for (int i = 0; i < k; i++) {
        const uint16_t* q = gpu_c777_rect(r[i][0], r[i][1], r[i][2], r[i][3]);
        if (!q) return NULL;
        for (int y = 0; y < r[i][3]; y++) memcpy(sh + (size_t)(r[i][1] + y) * 1024u + (size_t)r[i][0], q + (size_t)y * (size_t)r[i][2], (size_t)r[i][2] * 2u);
    }
    return sh;
}
static int c553_slot(void) {                             /* 1 = the picture + CLUT are in one of the player car's pair pages */
    static int px_x = -1, px_y, px_w, px_h;              /* the picture's VRAM block (hw) */
    static uint32_t n, nfail, last_page = 0xFFFFFFFFu, last_tp;
    if (!c553_on() || !c553_load()) return 0;
    uint16_t* v = NULL;
    if (gpu_c777_active()) {                             /* C777 (#297): the same reads, without the fence every vblank */
        uint32_t pg = psx_mod_read_word(0x800974B4u);
        if (pg >= 127u || !c553_tp_ok(psx_mod_read_half(0x80086F30u + 2u * pg))) return 0;   /* = the returns below (VRAM unread) */
        v = c777_c553_view(pg, px_x, px_y, px_w, px_h);
    }
    if (!v) v = gpu_get_vram_ptr();
    if (!v) return 0;
    uint32_t page = psx_mod_read_word(0x800974B4u);
    if (page >= 127u) return 0;
    uint16_t tp = psx_mod_read_half(0x80086F30u + 2u * page);
    if (!c553_tp_ok(tp)) return 0;                       /* not in a level yet: never the frame buffers */
    const uint16_t* pic = s_c553_half_mode ? s_c553_half : s_c553_px;
    if (px_x >= 0 && (page != last_page || tp != last_tp)) px_x = -1;   /* another car / page: search again */
    if (px_x >= 0 && !c553_same(v, px_x, px_y, px_w, px_h, pic)) {
        if (c553_zero(v, px_x, px_y, px_w, px_h)) vram_put(px_x, px_y, px_w, px_h, pic);   /* cleared: put it back */
        else px_x = -1;                                  /* the pack / level wrote there: search again */
    }
    if (px_x < 0) {
        /* candidates: the first pair page (Driver 1's BIGSKY page; its u 128.., v ..127 = the minimap tile cache), its +1 (the
         * pair's second page, Driver 1's layout) and the page H-tex filled with pack B */
        uint32_t cand[3] = { page, page + 1u, s_pair_b >= 0 ? (uint32_t)s_pair_b : page };
        last_page = page; last_tp = tp;
        for (int half = 0; half < 2 && px_x < 0; half++)
            for (int c = 0; c < 3 && px_x < 0; c++) {
                if (c && cand[c] == cand[0]) continue;
                if (c == 2 && cand[2] == cand[1]) continue;
                uint16_t ctp = psx_mod_read_half(0x80086F30u + 2u * cand[c]);
                if (!c553_tp_ok(ctp)) continue;
                int bx = (ctp & 15) * 64, by = ((ctp >> 4) & 1) * 256;
                int w = half ? 16 : 32, h = half ? 64 : 128, lim = half ? 96 : 128;   /* u / v offset limit (one addiu word) */
                for (int vo = 0; vo <= lim && px_x < 0; vo += 16)
                    for (int uo = 0; uo <= lim && px_x < 0; uo += 16) {
                        if (c == 0 && uo + 4 * w > 128 && vo < 128) continue;   /* the minimap tile cache */
                        if (c553_zero(v, bx + uo / 4, by + vo, w, h) || c553_same(v, bx + uo / 4, by + vo, w, h, half ? s_c553_half : s_c553_px)) {
                            px_x = bx + uo / 4; px_y = by + vo; px_w = w; px_h = h; s_c553_tp = ctp;
                            s_c553_half_mode = half; s_c553_uoff = (uint32_t)uo; s_c553_voff = (uint32_t)vo;
                        }
                    }
            }
        if (px_x < 0) {
            if (nfail++ < 8u) { fprintf(stdout, "driver.chicago: C553 no free 128 / 64 window in the pair pages (%u, tpage %04x): sky reflection kept\n", (unsigned)page, (unsigned)tp); fflush(stdout); }
            return 0;
        }
        pic = s_c553_half_mode ? s_c553_half : s_c553_px;
        vram_put(px_x, px_y, px_w, px_h, pic);
        if (n++ < 16u) { fprintf(stdout, "driver.chicago: C553 BIGSKY %s in tpage %04x u %u v %u (VRAM %d,%d; first pair page %u)\n", s_c553_half_mode ? "64 x 64" : "128 x 128",
                                 (unsigned)s_c553_tp, (unsigned)s_c553_uoff, (unsigned)s_c553_voff, px_x, px_y, (unsigned)page); fflush(stdout); }
    }
    int cx = s_c553_clut[0], cy = s_c553_clut[1];
    if (!c553_same(v, cx, cy, 16, 1, s_c553_cl)) {
        if (!c553_zero(v, cx, cy, 16, 1)) return 0;      /* CLUT slot in use: hands off */
        vram_put(cx, cy, 16, 1, s_c553_cl);
    }
    return 1;
}
static void c273_vblank(void) {
    static const uint32_t K147_S0 = 0x8008A67Cu, ON = 0x24100001u, OFF = 0x24100000u;
    static int r_was, c455_was;
    int c455 = c455_on() && chicago_active(), c455_drop = c455_was && !c455;
    if (c455 != c455_was) {
        fprintf(stdout, "driver.chicago: C455 Driver 2 city: car env pass %s\n", c455 ? "off (Driver 2 look)" : "Driver 1 / C273 rules");
        fflush(stdout);
        c455_was = c455;
    }
    int r = !c455 && c273r_on() && psx_mod_game_started() && (chicago_active() || pack_active());
    if (r && c551_nosky()) r = 0;                        /* C551 (#187): Interview has no sky -> C273's no-pass rule */
    int b = r && chicago_active() && c553_slot();        /* C553 (#187): Driver 1's BIGSKY in the Driver 2 cities */
    s_c553_act = b;
    if (r) {
        uint32_t tpw = 0x80086F30u + 2u * C273R_PAGE, clw = 0x80087030u + 64u * C273R_PAGE;
        uint16_t cl4 = psx_mod_read_half(0x800BDD20u + 2u * 4u), cl00 = psx_mod_read_half(0x800BDD20u);   /* images 4 / 0 */
        uint16_t tp = (uint16_t)(psx_mod_read_word(0x800974F8u) & 0xFFFFu), cl = c488_env0() ? cl00 : cl4;   /* C488 (2): image 0 */
        uint16_t tp0 = psx_mod_read_half(tpw), cl0 = psx_mod_read_half(clw);
        uint16_t btp = c553_tpage(), bcl = c553_clutw();
        if (b) { tp = btp; cl = bcl; }
        if (!tp || !cl || (tp0 != 0xFu && tp0 != tp && tp0 != btp && tp0 != (uint16_t)(psx_mod_read_word(0x800974F8u) & 0xFFFFu))
            || (cl0 != 0x043Cu && cl0 != cl4 && cl0 != cl00 && cl0 != bcl)) { r = 0; s_c553_act = 0; }   /* slot in use / no sky */
        else {
            if (tp0 != tp) psx_mod_write_half(tpw, tp);
            if (cl0 != cl) psx_mod_write_half(clw, cl);
        }
    }
    if (r || r_was) {
        if (!c273r_words(r)) r = 0;
        if (!r && r_was) {                               /* back to Driver 1: the slot defaults again */
            psx_mod_write_half(0x80086F30u + 2u * C273R_PAGE, 0xFu);
            psx_mod_write_half(0x80087030u + 64u * C273R_PAGE, 0x043Cu);
        }
        r_was = r;
    }
    if (!c273_on() && !r && !c455 && !c455_drop) return;
    uint32_t w = psx_mod_read_word(K147_S0);
    if (w != ON && w != OFF) return;                     /* no K147 cave (CHI_C147A=0 / another exe): hands off */
    uint32_t want = c455 ? OFF : r ? ON : (c273_on() && (chicago_active() || pack_active())) ? OFF : ON;   /* C455; C273R: the sky pass; else C273 (C455 left with C273 off: Driver 1's word) */
    if (w != want) psx_mod_write_code_word(K147_S0, want);
}

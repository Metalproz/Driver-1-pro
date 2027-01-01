/* driver_chicago_13_loading.c: part 13 of 15 of driver_chicago.c (C897).
 * #included by driver_chicago.c in this order, not compiled alone; it uses the statics of the parts before it.
 * Holds:
 *   - the always-on vblank area_switch_guard_vblank, area switch and carried models (C30, C33), wheel sizes (C42)
 *   - the mission parse hook and its script rewrites (C50, C181, C360)
 ==== C897 end of the part header ==== */
static void c383_vblank(void);                           /* C383 (#126): chicago/c383/c383_trainsnd.c */
static void c590amb_vblank(void);                        /* C590 D5 (#198 r3): chicago/u2/u2_c590amb.c */
static void c528_crowd_vblank(void);                     /* C528 (#183): chicago/c528/c528_secret.c */
static void c587_snd_vblank(void);                       /* C587 (#195): chicago/c587/c587_interact.c */
void c391_vblank(void);                                  /* C391 (#148, driver_personal.c; default off) */
static void area_switch_guard_vblank_inner(void);
/* C634 (#230, CHI_C634=1): C311 lends city_index 1 + an odd corner y to the player's deck shadow from DrawCar's entry to
 * DrawCarWheels (render); a vblank landing inside that window ran every plugin vblank hook with 'city 1' (C277's level entry /
 * DECK, C628 / C637 / pack writers ...). The hooks now see the real words; the lend is put back for the rest of the window. */
static void area_switch_guard_vblank(void) {
    int lent = c634_on() && s_c311_pending;
    if (lent) { psx_mod_write_word(0x80096834u, s_c311_city); psx_mod_write_word(0x8009B0A4u + 0x8Cu, s_c311_corner); }
    area_switch_guard_vblank_inner();
    if (lent && s_c311_pending) { psx_mod_write_word(0x80096834u, 1u); psx_mod_write_word(0x8009B0A4u + 0x8Cu, s_c311_corner | 1u); }
}
static void area_switch_guard_vblank_inner(void) {
    c895_env_live();                                     /* C895 (#392) */
    c391_vblank();                                       /* C391 (#148): prefetch gate (CHI_C391_PREFETCH, default off) */
    c705_vblank();                                       /* C705 (#254): beta menu music (package CHI_C705 + Mods beta music) */
    c706c_vblank();                                      /* C706 (#256): beta skies in classic levels (CHI_C706_CLASSIC) */
    c715_vblank();                                       /* C715 (#265): reverse lamps in the exe rows (package CHI_C715) */
    c364_tick(1);                                       /* C364-C366 (#118, default off) */
    c209_textref_vblank();                               /* C209 (#39) */
    driver_personal_rewind_vblank();
    score_sanitize_vblank();                             /* C183 */
    s4_mcard_vblank();                                   /* C181 stage 4 */
    nt_cop_vblank();                                     /* C181 stage 3 Newtown */
    civ_time_select();                                   /* C147 (3): day / night civilian set */
    restore_vblank();
    shadow_vblank();
    c313_vblank();                                       /* C313 (#101): Driver 2 maps: shadow in sorted pieces */
    c320_vblank();                                       /* C320 (#101): even env-pass strength on non-Driver 1 cars */
    c273_vblank();                                       /* C273 (#83) */
    c281_ab_vblank();                                    /* C281 test aid (#83) */
    if (!chicago_active()) c507b_restore();              /* C507 r3 (#199): Driver 1's compare word outside the D2 cities */
    c138_lights_vblank();
    c137_bank4_vblank();
    c383_vblank();                                       /* C383 (#126): Driver 2's El-train rumble (CHI_C383_SND) */
    c590amb_vblank();                                    /* C590 D5 (#198 r3): Driver 2's ambience zones (CHI_C590_AMB) */
    c528_crowd_vblank();                                 /* C528 (#183): Driver 2's ballpark crowd (CHI_C528) */
    c587_snd_vblank();                                   /* C587 (#195): Driver 2's Take a Ride door sounds (CHI_C587) */
    c141_newtown_vblank();
    s_vbl_n++;
    {   /* #88 C296 probe: an in-level heartbeat gap (vblanks without MapHeight / FindSurface / wheel / LOD hooks) reaching 20 */
        uint32_t g = s_vbl_n - s_lvl_beat, f = psx_mod_read_word(0x800970D8u);
        if (s_lvl_seen && g == 20u && f > 60u && psx_mod_game_started())
            fprintf(stdout, "driver.chicago: C296 heartbeat gap 20 vblanks at frame %u\n", (unsigned)f);
    }
    car_lod_vblank();
    cop_slots_vblank();
    nightmare_vblank();
    c180_vblank();                                       /* C180 */
    driver_personal_fps_tick(1);                          /* FPS stats for test tools (driver_personal.c) */
    surface_select_vblank();
    chicago_slot_vblank();
    glow_offsets_vblank();
    minis_vblank();                                      /* C252 MINIS (after the box / row writers) */
    c627_giant_vblank();                                 /* #204 C627 GIANT (after the box / row writers, like MINIS) */
    {   /* C122 (exe_patches c122_patches): MAPD2 = the running D2 city has its own minimap frame -> the pause map centres on
         * the player, clamps, pans with the d-pad; 0 = Driver 1's map. PS1 path: part of the city's data block. */
        static int mapd2_on = -1;
        if (mapd2_on < 0) { const char* e = getenv("CHI_MAPD2"); mapd2_on = !(e && *e == '0'); }   /* test switch */
        uint32_t want = (mapd2_on && d2_city() >= 0 && s_have_map) ? 1u : 0u;
        if (psx_mod_read_word(0x80093628u) != want) psx_mod_write_word(0x80093628u, want);
        c172_map_vblank(want != 0u);                     /* #172: C483 map screen layout / C494 zoom / C511 clear */
    }
    if (s_sea_level) {                                   /* Chicago's water lies 1084 below the street */
        if (s_level_format < 0 && psx_mod_game_started() && !psx_mod_read_word(AREA_LOADING_FLAG))
            s_level_format = level_has_switch_pads();
        /* C253 (#65): Chicago's current levels have no switch pads in their first surface (level_has_switch_pads 0), so
         * the sea word stayed 0 = Driver 1's sea ground at the street: with C253's native deep water the car floated at
         * street level over Chicago's water (drawn 1084 below). Under C253 Chicago takes its water surface too. */
        psx_mod_write_word(SEA_LEVEL_ADDR, chicago_active() && (s_level_format == 1 || s_assets_city != D2C_CHICAGO || c253_sink())
                                           ? (uint32_t)s_sea_y : 0u);   /* M3: the city's water (Chicago -1084) */
    }
    if (!s_empty_model || !psx_mod_game_started())
        return;
    if (!s_lvl_seen || s_vbl_n - s_lvl_beat > LVL_BEAT_MAX)   /* C84: no level running (frontend, FMV) */
        return;

    uint32_t flag = psx_mod_read_word(AREA_LOADING_FLAG);
    uint32_t area = psx_mod_read_word(CURRENT_AREA);
    uint32_t spool = psx_mod_read_word(MODEL_SPOOL_BUFFER) & 0x1FFFFFFFu;
    /* placeholders: a main-RAM model (not streamed) preceded by a zero size */
    for (uint32_t i = 0, c999n = c999_count(); i < c999n; i++) {
        uint32_t p = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * i) & 0x1FFFFFFFu;
        if (p < 0x10000u || p >= 0x200000u || (spool && p >= spool && p < spool + MODEL_SPOOL_BYTES))
            continue;
        if (psx_mod_read_word(0x80000000u | (p - 4u)) == 0)
            psx_mod_write_word(MODEL_TABLE_ADDR + 4u * i, s_empty_model);
    }
    /* a new switch: the flag rises, or the area changes while it is still up
     * (a previous load's relocation may be pending, keeping the flag set).
     * Normally area_switch_entry() below has already done this. */
    if ((flag && !s_last_flag) || (flag && area != s_last_area))
        redirect_spool_entries();
    if (!flag && s_last_flag)
        carry_release();
    s_last_flag = flag;
    s_last_area = area;
}

/* C33: the switch (0x8003413C) sets the loading flag and calls 0x80033B10, which
 * queues the incoming area's texture pages; they are staged at spool buffer +
 * 0xA000 (block 20, "ori a1,0xa000" at 0x80033B2C), i.e. inside the outgoing
 * area's models when it has more than 20 model blocks (12 Chicago areas, LA
 * too). The first sector lands ~13 ms after the request, often before the next
 * vblank redirects the entries: a model read from texel data (vertex count
 * 0x4F8D) ran the vertex loop over the scratchpad into the I/O registers (I_MASK
 * and timer 1 mode = 0x071A), vblank was masked and VSync waited forever (user
 * hang 193318, region 229, 9 -> 1). This function-entry hook (game.toml
 * [recompiler] mod_function_entry_funcs) runs at the entry of 0x80033B10,
 * before any request is queued, so no entry can point into the buffer while
 * the CD writes it. */
#define AREA_TEXTURE_QUEUE 0x80033B10u

#define CITY               0x80096834u   /* 3 = Chicago (chicago-la feature); other cities untouched */

/* C30 (17.10.): buildings popping out during an area load. The redirect above left every streamed model of the
 * outgoing area on the empty model until the load completes (~1 s): all area buildings vanished (user snapshot
 * probe_look 20261016-184018: area 12 loading, 708 entries on the empty model, no streamed model left). Now the
 * streamed models are first copied into a carry buffer in mod memory (their absolute vertex / polygon / normal /
 * collision pointers relocated) and the entries point at the copies; the loader's own pointers replace them when the
 * load completes, and copies the new area does not use go to the empty model then. Models shared by both areas
 * (the buildings around the switch) therefore never disappear; with the corridor layout (CHI_POLISH_CORRIDOR=2) they
 * draw from pages both areas share. Host-only (M8: a PS1 version needs a second model buffer in RAM).
 * CHI_C30_CARRY=0 = the old redirect only. */
#define CARRY_BYTES 0x40000u
static uint32_t s_carry, s_carry_used, s_carry_n;
static uint32_t s_carry_cap = CARRY_BYTES, s_carry_full;    /* C297: the carry's capacity this switch; models it could not hold */
static int carry_enabled(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C30_CARRY"); on = !(e && *e == '0'); }
    return on;
}
static uint32_t carry_spool_models(void) {
    uint32_t lo = psx_mod_read_word(MODEL_SPOOL_BUFFER) & 0x1FFFFFFFu, hi = lo + MODEL_SPOOL_BYTES, n = 0;
    if (!lo || !carry_enabled())
        return 0;
    if (c297_carry_on() && s_empty_model) {                /* C297 CARRY: the cell-object buffer between objects and top */
        uint32_t e = c297_cell_end(), top = C297_CELL_END - s_c297_top;
        uint32_t base = e ? (e + 0x800u + 0x7FFu) & ~0x7FFu : CELL_OBJECTS_ADDR;   /* + a 2 KB gap (sector-sized reads) */
        s_carry = base;
        s_carry_cap = base < top ? top - base : 0u;
        if (s_carry_cap > CARRY_BYTES) s_carry_cap = CARRY_BYTES;
        if (s_carry_cap < 0x1000u) { s_carry = 0; return 0; }
    } else {
        if (!s_carry)
            s_carry = psx_mod_alloc_guest_memory(CARRY_BYTES, 16u);
        s_carry_cap = CARRY_BYTES;
    }
    if (!s_carry)
        return 0;
    s_carry_used = 0; s_carry_full = 0;
    /* pass 1: copy every plain streamed model; remember source range -> copy (instances point into their source) */
    enum { CARRY_MAX = 2048 };
    static uint32_t src_lo[CARRY_MAX], src_sz[CARRY_MAX], dst_of[CARRY_MAX], ent[CARRY_MAX];
    uint32_t m = 0;
    for (uint32_t i = 0, c999n = c999_count(); i < c999n && m < CARRY_MAX; i++) {
        uint32_t p = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * i) & 0x1FFFFFFFu;
        if (p < lo || p >= hi)
            continue;
        uint32_t size = psx_mod_read_word(0x80000000u | (p - 4u));
        if (size >= 36u && size <= 0x10000u && p + size <= hi && s_carry_used + size + 8u > s_carry_cap)
            s_carry_full++;                                   /* C297: a plain model the carry had no room for */
        if (size < 36u || size > 0x10000u || p + size > hi || s_carry_used + size + 8u > s_carry_cap)
            continue;                                         /* not a plain model: left to the redirect */
        uint32_t dst = s_carry + s_carry_used + 4u;
        psx_mod_write_word(dst - 4u, size);
        for (uint32_t k = 0; k < size; k += 4u)
            psx_mod_write_word(dst + k, psx_mod_read_word(0x80000000u | (p + k)));
        src_lo[m] = p; src_sz[m] = size; dst_of[m] = dst; ent[m] = i; m++;
        s_carry_used += (size + 8u + 3u) & ~3u;
    }
    /* pass 2 (opt2d, 21.10.: streamed instance models point into their SOURCE model, which may be another streamed model;
     * left as is they pointed into the spool buffer the staging overwrites -> garbage polygons, dispatch fatal in the
     * world renderer 0x80030B5C): every data pointer into the spool buffer goes to the copy of the model it points into;
     * a model with a pointer into an uncarried part of the buffer goes to the empty model (redirect) instead */
    for (uint32_t j = 0; j < m; j++) {
        uint32_t dst = dst_of[j], ok = 1;
        for (uint32_t f = 16u; f <= 32u; f += 4u) {            /* vertices, poly_block, normals, point_normals, collision */
            uint32_t v = psx_mod_read_word(dst + f), pv = v & 0x1FFFFFFFu;
            if (pv < lo || pv >= hi)
                continue;                                    /* resident data (in-memory source) or 0: keep */
            uint32_t q = (pv >= src_lo[j] && pv < src_lo[j] + src_sz[j]) ? j : CARRY_MAX;
            for (uint32_t t = 0; q == CARRY_MAX && t < m; t++)
                if (pv >= src_lo[t] && pv < src_lo[t] + src_sz[t]) q = t;
            if (q == CARRY_MAX) { ok = 0; break; }
            psx_mod_write_word(dst + f, dst_of[q] + (pv - src_lo[q]));
        }
        psx_mod_write_word(MODEL_TABLE_ADDR + 4u * ent[j], ok ? dst : s_empty_model);
        if (ok) n++;
    }
    s_carry_n = n;
    return n;
}
/* the load completed: carried copies the loader did not replace (models of the outgoing area only) -> empty model */
static void carry_release(void) {
    if (!s_carry || !s_carry_n)
        return;
    uint32_t n = 0;
    for (uint32_t i = 0, c999n = c999_count(); i < c999n; i++) {
        uint32_t p = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * i);
        if (p >= s_carry && p < s_carry + s_carry_cap) {
            psx_mod_write_word(MODEL_TABLE_ADDR + 4u * i, s_empty_model);
            n++;
        }
    }
    fprintf(stdout, "driver.chicago: C30 load complete: %u of %u carried models released\n", (unsigned)n, (unsigned)s_carry_n);
    s_carry_n = 0;
}

/* C616 (1): s_carry_n / s_carry / s_carry_cap say that carried copies of the outgoing area's models are in the model table; a rewind brought the table and the
 * copies back but not these words. (a) back INTO an area load (host: released): the load's end released nothing, the table kept entries into
 * the carry, which the next switch overwrites; (b) back out of an area load (host: still carrying): the next switch made no carry (every
 * streamed building gone until its load ended). Now both are re-derived from the restored model table; entries left without a load are
 * released at once. Host-only like the carry (M8). */
static void c616_carry_restore(void) {
    uint32_t base = s_carry, cap = s_carry_cap, old = s_carry_n, n = 0;
    if (!s_empty_model || !carry_enabled()) return;
    if (c297_carry_on()) {                                    /* the same place carry_spool_models takes for this level */
        uint32_t e = c297_cell_end(), top = C297_CELL_END - s_c297_top;
        base = e ? (e + 0x800u + 0x7FFu) & ~0x7FFu : CELL_OBJECTS_ADDR;
        cap = base < top ? top - base : 0u;
        if (cap > CARRY_BYTES) cap = CARRY_BYTES;
        if (cap < 0x1000u) base = 0u;
    }
    if (base && chicago_active())
        for (uint32_t i = 0, c999n = c999_count(); i < c999n; i++) {
            uint32_t p = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * i);
            if (p >= base && p < base + cap) n++;
        }
    if (n) { s_carry = base; s_carry_cap = cap; }
    s_carry_n = n;
    fprintf(stdout, "driver.chicago: C616 state restore: carried models %u -> %u (loading %u)\n", (unsigned)old, (unsigned)n,
            (unsigned)psx_mod_read_word(AREA_LOADING_FLAG));
    if (n && !psx_mod_read_word(AREA_LOADING_FLAG)) carry_release();
}

static void area_switch_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    LVL_BEAT();
    if (!s_empty_model || !chicago_active())
        return;
    uint32_t c = s_carry_n ? 0u : carry_spool_models();   /* a switch during a pending load keeps the first copies */
    if (c)
        fprintf(stdout, "driver.chicago: C30 area switch: %u streamed models carried (%u bytes)\n", (unsigned)c, (unsigned)s_carry_used);
    if (c && (c297_carry_on() || s_carry_full))           /* C297: where the carry sat; plain models without room (0 = all) */
        fprintf(stdout, "driver.chicago: C297 carry at 0x%08X, %u of %u B, %u models without room\n", (unsigned)s_carry,
                (unsigned)s_carry_used, (unsigned)s_carry_cap, (unsigned)s_carry_full);
    uint32_t n = redirect_spool_entries();
    s_last_flag = psx_mod_read_word(AREA_LOADING_FLAG);
    s_last_area = psx_mod_read_word(CURRENT_AREA);
    fprintf(stdout, "driver.chicago: area switch to %u: %u spool entries redirected at the queue\n",
            (unsigned)s_last_area, (unsigned)n);
}

/* C42 r3 (17.10.): wheel size per car, like Driver 2 (cars.c: wheelSize from CAR_COSMETICS; tread vertices 16..23 = +-size,
 * rim 8..15 rotated at size * 14142 / 10000). Driver 1 draws every wheel at tread 73 / rim 101 (the shared wheel models'
 * vertices; the rim radius 0x65 in DrawCarWheels). This entry hook (0x8003B208, per car) sets the shared wheel models'
 * hub (0..7) and tread vertices to the car's size and the rim word WHEEL_RIM (0x80093394 = rim - 101, read by the
 * exe's rim sites, exe_patches c42w_patches); Driver 1 cars and other cities get 73 / 0. Host-only (M8: the same few stores
 * in guest code at the function start, size from a per-model table). */
/* R33 (user: far cars change colour): Driver 1 draws a far car's low model with FUN_0002E230 and the world polygon
 * handlers, which take each texture's CLUT from 0x80087030[page * 32 + texture] = the base paint; the near model takes the
 * car's palette from the car CLUT table 0x800BE9FC. Entry hook (game.toml) on FUN_0002E230: for the low model of a
 * palettised civilian (resident models 2-4) the CLUT words of its textures are set to the palette of the car being drawn
 * (0x80096990: 1 = base, 2..5 = table slots 0..3), so near and far match. Only car low models read those words at draw
 * time (near models bake theirs). Host-only (M8: the same few stores in a guest wrapper of the low-model call). */
static uint32_t s_lod_model[5], s_lod_n[5]; static uint16_t s_lod_tex[5][128];
static int c496_far(struct CPUState* cpu);   /* C496 (#174): Driver 2's light on far cars (c364_look.c, default off) */
static void lod_entry_r33(struct CPUState* cpu);
static void lod_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    LVL_BEAT();
    lod_entry_r33(cpu);
    c496_far(cpu);                                      /* after R33's CLUT words: it reads them */
}
static void lod_entry_r33(struct CPUState* cpu) {
    if (psx_mod_read_word(0x800978A0u) != 4u || !chicago_active()) return;
    uint32_t mp = cpu->gpr[4];
    int m = -1;
    for (int k = 2; k <= 4; k++)
        if (mp && psx_mod_read_word(0x800A11F8u + 4u * (uint32_t)k) == mp) { m = k; break; }
    /* C227 (#57, user probe 43 Rio: 'the low poly version of the players car does not match'): the player's model 0 can
     * be a palettised civilian body too (Las Vegas / Rio choice 0 = Driver 2 model 1 = civilian 2's car). Its near model
     * bakes the BASE CLUTs at load; its low model read whatever palette the last far civilian of that body set here (Rio:
     * the yellow car turned red far away). Model 0's low takes the base CLUT words (slot 0x10) like its near model. */
    if (m < 0 && mp && chi_c227_on() && psx_mod_read_word(0x800A11F8u) == mp) m = 0;
    if (m < 0) return;
    if (s_lod_model[m] != mp) {                         /* the (page, texture) list of this low model */
        uint32_t polys = psx_mod_read_word(mp + 0x14u), np = psx_mod_read_half(mp + 0xEu), q = polys, n = 0;
        static const uint8_t psize[32] = { 8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0,   /* 0x80089F1C */
                                           12, 12, 12, 16, 20, 20, 24, 24, 0, 0, 0, 0, 0, 0, 0, 0 };
        for (uint32_t i = 0; i < np && n < 128u; i++) {
            uint32_t t = psx_mod_read_byte(q) & 31u;
            if (t >= 20u && t <= 23u) {
                uint32_t pt = psx_mod_read_byte(q + 1u) | (psx_mod_read_byte(q + 2u) << 8);
                int dup = 0;
                for (uint32_t j = 0; j < n && !dup; j++) dup = s_lod_tex[m][j] == pt;
                if (!dup) s_lod_tex[m][n++] = (uint16_t)pt;
            }
            q += psize[t] ? psize[t] : 4u;
        }
        s_lod_n[m] = n; s_lod_model[m] = mp;
    }
    uint32_t pal = psx_mod_read_word(0x80096990u) & 0xFFu, first = psx_mod_read_word(0x800975CCu);
    uint32_t slot = (pal <= 1u || m == 0) ? 0x10u : 4u * ((pal - 2u) & 3u);
    for (uint32_t j = 0; j < s_lod_n[m]; j++) {
        uint32_t page = s_lod_tex[m][j] & 0xFFu, tex = s_lod_tex[m][j] >> 8;
        if (page < first || page > first + 1u || tex >= 30u) continue;
        uint32_t clut = psx_mod_read_word(0x800BE9FCu + 600u * (page - first) + 20u * tex + slot) & 0xFFFFu;
        if (clut && psx_mod_read_half(0x80087030u + 2u * (page * 32u + tex)) != clut)
            psx_mod_write_half(0x80087030u + 2u * (page * 32u + tex), (uint16_t)clut);
    }
}

#define WHEEL_RIM 0x80093394u
int chi_c204_own_parked(void);                          /* c204_plugin.c (C594) */
static void c311_restore(void);
static void c364_body(struct CPUState* cpu);   /* C364 (#118): Driver 2's car lighting (default off) */
void chi_c701_garage_draw(void);                         /* #257 C701 (chicago/c701/c701_garage.c): the garage arrows */
static void wheels_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    chi_c701_garage_draw();                              /* #257 C701: the beta garage's arrows (once per frame; IVIEW draws no peds, so c204's hook never runs there) */
    c364_body(cpu);                                      /* C364 (#118): the body drawn here while DrawCar's body call is off */
    c311_restore();                                      /* C311 (#100): DrawCarWheels follows the car's shadow + body */
    LVL_BEAT();
    static int last = -1;
    int ws = 73, d2car = 0;
    /* C594 (Infrastructure #199 22.11., user probe 56 F3: 'police car: wheels and body position need adjusting'; p56 snaps
     * 164826 / 164937 = the OWN car parked in car 24 after Tanner got out, a Driver 1 police pack (C210 twin x 0.9) in Las Vegas;
     * CHI_C594=1, runtime, default OFF): this hook gave the player's wheel (choice / pack WHEL, Driver 1 or Driver 2 draw rule) to
     * car 0 only; the own car standing empty in car 24 (model 0) fell to 'model 0 = no wheel' -> Driver 1's 73 tyre with Driver
     * 2's C251 offset 70 - 73: a Driver 1 twin got a 73 instead of its 66 tyre drawn 10 higher (wheels up in the arches, body
     * looking low), a Driver 2 own car (e.g. the Havana Mini 49) a 73 tyre too. Now car 24 holding the own car takes car 0's
     * wheel and rule (Driver 2: one CAR_COSMETICS per model whoever drives it). Host-only like the hook (M8: the same table read
     * by the car's model byte in the guest wheel setup). */
    static int c594 = -1;
    if (c594 < 0) { const char* e = getenv("CHI_C594"); c594 = e && *e == '1'; }
    int own24 = c594 && cpu->gpr[4] == 24u && chi_c204_own_parked() && psx_mod_read_byte(0x8009B0A4u + 24u * 0x18Cu + 2u) == 0u;
    if ((s_car_whl_n == 7u || s_car_whl_n == 9u) && psx_mod_read_word(0x800978A0u) == 4u && chicago_active()) {
        int pm = cpu->gpr[4] == 0u ? chi_c204_player_model() : 0;   /* C204 1b: a taken car's wheels = its model's */
        int own = (cpu->gpr[4] == 0u && !pm) || own24;   /* C594: the own car, driven or parked in car 24 */
        d2car = !(own && pack_active() && pack_game() == 1);   /* a Driver 1 pack as the player: Driver 1's */
        uint32_t car = cpu->gpr[4], model = (car || pm) ? psx_mod_read_word(cpu->gpr[29] + 0x10u) : 0u;
        int v = own ? s_car_whl[psx_mod_read_word(0x8009683Cu) & 3u]
                          : (model == 5u && s_spc_cur ? (int)s_spc_wheel
                             : (model >= 1u && model <= s_car_whl_n - 4u ? s_car_whl[4u + model - 1u] : 0));
        if (v > 20 && v < 300) ws = v;
    } else if (((cpu->gpr[4] == 0u && !chi_c204_player_model()) || own24) && d1pack_now()) {   /* C177: the pack's wheel in a Driver 1 city (AI cars keep 73); C594: + the parked own car */
        uint32_t n; const uint8_t* c = pack_chunk("WHEL", &n);
        int v = c && n >= 2u ? le16(c) : 0;
        if (v > 20 && v < 300) ws = v;
        d2car = pack_game() == 2;
    } else if (cpu->gpr[4] != 0u && c628_d1_wheel(cpu->gpr[4], psx_mod_read_word(cpu->gpr[29] + 0x10u), &ws)) {
        d2car = 1;                                       /* C628 r2 (#205): the bus in a Driver 1 city = Driver 2's wheel */
    }
    {   int w637;                                        /* C637 (#208): the buses in models 1..4 = Driver 2's bus wheel */
        if (cpu->gpr[4] != 0u && c637_wheel(cpu->gpr[4], psx_mod_read_word(cpu->gpr[29] + 0x10u), &w637)) { ws = w637; d2car = 1; } }
    int gw = c627_giant_car(cpu->gpr[4]);                /* #204 C627 GIANT: the own car's tyre x 1.5 (WDY keeps it on the road) */
    if (gw) ws = c627_x15(ws);
    {   /* C144 (Analyst: D2 tyres float 73 - R above the road): draw-only wheel centre offset WDY (exe c144_patches) */
        static int en = -1, c251 = -1;
        if (en < 0) { const char* e = getenv("CHI_C144"); en = !(e && *e == '0'); }
        if (c251 < 0) { const char* e = getenv("CHI_C251"); c251 = !(e && *e == '0'); }   /* default ON (tested 08.11.) */
        uint32_t dy = en && ws != 73 ? (uint32_t)(73 - ws) : 0u;
        /* C251 (Infrastructure #64, user probe 44 'wheel size / height exact'; analyst table chicago/c251/): Driver 1 draws the
         * wheel centre at -(c + 50) - wheelDisp.y with the rest compression c = 10922 / 520 = 21 (StepOneCar: spring 230 c -
         * 100 c_old vs gravity), i.e. 70 above the road (C144 assumed ~24 -> 73): Driver 1's own 73 tyre sits 3 into the road
         * (its original look, kept for every Driver 1 car incl. the C210 x 0.9 twins: 73 - R). A Driver 2 car stands ON the
         * road in Driver 2 (REDRIVER2 wheelforces.c: rest compression 14.3 -> the centre wheelSize above the ground, cars.c
         * DrawCarWheels): WDY = 70 - R (was 3 too low for all 39 Driver 2 cars). */
        if (en && c251 && d2car) dy = (uint32_t)(70 - ws);
        if (psx_mod_read_word(0x80093748u) != dy) psx_mod_write_word(0x80093748u, dy);
    }
    /* C424 (Infrastructure #156, user probe 53 'black spots on cars', snap 193918): the black wedge beside a Driver 2 car is its
     * tyre seen along the axle - the tread planes (polys 2 / 3, verts 16..23) and an edge-on / back-facing rim face are colour 0
     * in Driver 1's DrawWheelObject 0x8003B748 exactly as in Driver 2's cars.c DrawWheelObject (i < 2 || Z < 0). The one
     * geometric difference vs Driver 2: the shared wheel model. Driver 2's CLEANWHEEL / FASTWHEEL / DAMWHEEL are +-17 wide (x of
     * verts 0..23; cars.c DrawCarWheels offsets the centre by +-17 = the outer face on wheelDisp), Driver 1's +-25 (tread +24 /
     * -25); polish_cosmetics already places the centre at Driver 2's x 1.32, so our Driver 2 tyres were 50 instead of 45 wide and
     * their outer face 2.6 further out. CHI_C424=1 (runtime, default OFF): for a Driver 2 car the model's x = +-round(17 x 1.32) =
     * +-22 (rim 8..15 and tread 16..23; the hub 0..7 is not drawn after the mangling), Driver 1's own values back for a Driver 1
     * car (Driver 1 pack / twins). Off: the x words are never touched (classic bit-exact). The hub verts were ruled out: the
     * mangled 4-poly models (as D2 MangleWheelModels) never reference verts 0..7. PS1-native: the same stores in the guest
     * wheel setup (M8). */
    static int c424 = -1;
    if (c424 < 0) { const char* e = getenv("CHI_C424"); c424 = e && *e == '1'; }
    static int last_hw = -1;
    int hw = c424 ? (d2car ? 22 : 25) : 0;
    if (gw) hw = c627_x15(hw ? hw : 25);                 /* #204 C627 GIANT: tyre width x 1.5 */
    c696_tyre(cpu->gpr[4], hw ? hw : 25, d2car);          /* #246 C696: the drawn tyre half-width per car */
    if (ws == last && hw == last_hw)
        return;
    last = ws;
    int hw_w = hw ? hw : (last_hw ? 25 : 0);             /* #204: after a giant tyre without C424: Driver 1's widths back */
    if (hw_w && hw_w != last_hw) {
        static const int8_t sgn[24] = { 0,0,0,0,0,0,0,0, -1,-1,-1,-1, 1,1,1,1, 1,-1,1,-1,-1,1,1,-1 };
        for (int m = 0; m < 3; m++) {
            uint32_t mdl = psx_mod_read_word(m == 2 ? 0x800970C4u : m ? 0x800970ACu : 0x800970C0u);
            if ((mdl & 0x1FFFFFFFu) < 0x10000u || (mdl & 0x1FFFFFFFu) >= 0x200000u) continue;
            uint32_t vtx = psx_mod_read_word(mdl + 0x10u);
            if ((vtx & 0x1FFFFFFFu) < 0x10000u || (vtx & 0x1FFFFFFFu) >= 0x200000u || psx_mod_read_half(mdl + 12u) != 24u) continue;
            for (int i = 8; i < 24; i++) {
                int x = sgn[i] < 0 ? -hw_w : (hw_w == 25 && i >= 16 ? 24 : hw_w);   /* Driver 1: tread +24 / -25 */
                psx_mod_write_half(vtx + 8u * (uint32_t)i, (uint16_t)(int16_t)x);
            }
        }
    }
    last_hw = hw;
    int rim = ws == 73 ? 101 : (int)lround(ws * 1.4142);   /* Driver 1's own wheel: exactly its 101 */
    psx_mod_write_word(WHEEL_RIM, (uint32_t)(rim - 101));
    static const int8_t hub[8][2] = { {1,-1}, {1,1}, {-1,1}, {-1,-1}, {1,1}, {1,-1}, {-1,-1}, {-1,1} };
    static const int8_t tread[8][2] = { {-1,0}, {-1,0}, {0,-1}, {0,-1}, {0,1}, {0,1}, {1,0}, {1,0} };
    /* C148 (user: the mini's tyres too big again after driving a little): DrawCarWheels picks gCleanWheelModelPtr
     * 0x800970C0, gFastWheelModelPtr 0x800970AC (spinning) and, for the player's damaged wheels, gDamWheelModelPtr
     * 0x800970C4 (this one was never resized) */
    for (int m = 0; m < 3; m++) {
        uint32_t mdl = psx_mod_read_word(m == 2 ? 0x800970C4u : m ? 0x800970ACu : 0x800970C0u);
        if ((mdl & 0x1FFFFFFFu) < 0x10000u || (mdl & 0x1FFFFFFFu) >= 0x200000u) continue;
        uint32_t vtx = psx_mod_read_word(mdl + 0x10u);
        if ((vtx & 0x1FFFFFFFu) < 0x10000u || (vtx & 0x1FFFFFFFu) >= 0x200000u || psx_mod_read_half(mdl + 12u) != 24u) continue;
        /* vertices 8..15 (rim) are written by DrawCarWheels itself at the RIM radius for whichever model it draws */
        for (int i = 0; i < 8; i++) {
            psx_mod_write_half(vtx + 8u * (uint32_t)i + 2u, (uint16_t)(int16_t)(hub[i][0] * ws));
            psx_mod_write_half(vtx + 8u * (uint32_t)i + 4u, (uint16_t)(int16_t)(hub[i][1] * ws));
            psx_mod_write_half(vtx + 8u * (uint32_t)(16 + i) + 2u, (uint16_t)(int16_t)(tread[i][0] * ws));
            psx_mod_write_half(vtx + 8u * (uint32_t)(16 + i) + 4u, (uint16_t)(int16_t)(tread[i][1] * ws));
        }
    }
}

/* C50 (14.10.): the D1 extras (Newtown, Interview, Training) run LA's Take a Ride script (mission 0x7C)
 * with the CITY opcode switched. Its buffer is a heap block (0x80068360: *0x80097098, 0xC00 bytes); in
 * those levels a region read (CD DMA) lands on it, and Play Again parses it again: the parser
 * 0x80068928(a0 = start, a1 = end) then sat on a size-0 "opcode" forever (game frame 1, car y 4524).
 * This function-entry hook (game.toml mod_function_entry_funcs) moves the script of an extra level into
 * a static area no code uses (0x800A0D00..0x800A0E20, C48 RAM survey) and points the parse there
 * (a0/a1, buffer pointer gp+0x101C, parser struct +0x2B8 / +0x2B4); a restart's loader then reads the
 * script straight into that area. Host-only (M8: a guest version allocates the script buffer there). */
#define MISSION_PARSE      0x80068928u
#define MISSION_BUF_PTR    0x8009778Cu   /* gp+0x101C */
#define MISSION_PTR        0x800C71BCu   /* parser struct 0x800C6F04 + 0x2B8 */
#define MISSION_END_PTR    0x800C71B8u   /* parser struct 0x800C6F04 + 0x2B4 */
#define MISSION_SAFE       0x800A0D00u
#define MISSION_SAFE_END   0x800A0E20u
#define MUSIC_XOR          0x800988ECu   /* gp+0x217C: XORed into the song (exe_patches MUSIC_SELECT) */
/* C181 stage 3: LA's Survival script (0x66: '0x14 1 -996 355241 -205636' the pursuing cop, '0x13 349249 -206231' the start,
 * '0x34 -994' the heading) in a Driver 2 city -> that city's Survival start / heading and cop point (survival.bin), in the
 * script buffer before the parse (Play Again re-reads it from the disc and parses again: rewritten again). Only LA's exact
 * operands are touched. PS1-native data path (the operands in the script). */
static void surv_script_rewrite(uint32_t parsed, uint32_t a0, uint32_t a1) {
    if (!s_slot_enabled || s_classic || parsed != 0x66u || !surv_mission(parsed)) return;
    if (!s_surv_sel && !psx_mod_read_byte(REPLAY_FLAG)) return;
    if (a1 <= a0 || a1 - a0 > 0x1000u) return;
    /* C181: Newtown (CITY 7 via the CITY opcode word): its road 8, start (18000, 7500) heading 0, cop (19500, 0) heading 0 */
    static const int32_t nt[7] = { 1, 18000, 7500, 0, 19500, 0, 0 };
    if (s_virtual == V_NEWTOWN && !nt_surv_ok()) return;
    if (s_virtual != V_NEWTOWN && (!d2_virtual(s_virtual) || !surv_d2_ok(s_virtual))) return;
    const int32_t* sv = s_virtual == V_NEWTOWN ? nt : s_surv[d2_id_of(s_virtual)];
    int n = 0;
    for (uint32_t a = a0; a + 16u < a1; a += 4u) {
        uint32_t op = psx_mod_read_word(a);
        if (op == 0x14u && psx_mod_read_word(a + 4u) == 1u && (int32_t)psx_mod_read_word(a + 8u) == -996
            && (int32_t)psx_mod_read_word(a + 12u) == 355241 && (int32_t)psx_mod_read_word(a + 16u) == -205636) {
            psx_mod_write_word(a + 8u, (uint32_t)sv[6]); psx_mod_write_word(a + 12u, (uint32_t)sv[4]); psx_mod_write_word(a + 16u, (uint32_t)sv[5]);
            n++;
        } else if (op == 0x13u && (int32_t)psx_mod_read_word(a + 4u) == 349249 && (int32_t)psx_mod_read_word(a + 8u) == -206231) {
            psx_mod_write_word(a + 4u, (uint32_t)sv[1]); psx_mod_write_word(a + 8u, (uint32_t)sv[2]);
            if (psx_mod_read_word(a + 12u) == 0x34u && (int32_t)psx_mod_read_word(a + 16u) == -994) psx_mod_write_word(a + 16u, (uint32_t)sv[3]);
            n++;
        }
    }
    fprintf(stdout, "driver.chicago: C181 Survival %s: start (%d, %d) heading %d, cop (%d, %d) heading %d (%d rewrites)\n",
            s_virtual == V_NEWTOWN ? "Newtown" : s_d2c[s_assets_city].name, (int)sv[1], (int)sv[2], (int)sv[3], (int)sv[4], (int)sv[5], (int)sv[6], n);
}
/* C360 (3) (Infrastructure #116, chicago/c360/c360_director.c): a Driver 2 city's Take a Ride start rewritten in the script at
 * the mission parse (CHI_C360_START=1; default OFF until its window). The 30-vblank rescan in chicago_slot_vblank raced level
 * loads from replay mode (the director's 'Rewind': the car stood at Los Angeles' start for a few frames, area 15's pages were
 * loaded and area 9's on top with stale slot tables = every texture wrong). Same target / heading rule as that rescan. */
static void c360_start_at_parse(uint32_t parsed, uint32_t a0, uint32_t a1) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C360_START"); on = !(e && *e == '0'); }   /* default ON since #116's window */
    if (!on || !s_slot_enabled || s_classic || parsed != 0x7Cu || !d2_virtual(s_virtual) || extra_mission(s_virtual)) return;
    if (psx_mod_read_word(CITY_WORD) != 3u || a1 <= a0 || a1 - a0 > 0x20000u) return;
    const int32_t* cs = s_chi_night ? s_chi_start_n : s_chi_start;
    int32_t sx = cs[0], sz = cs[1], ux = 0, uz = 0, urot = 0;
    int u2s = u2_start(&ux, &uz, &urot);
    if (u2s) { sx = ux; sz = uz; }
    if (c309_start(&ux, &uz, &urot)) { sx = ux; sz = uz; u2s = 1; }
    int rot_on = s_have_rot || u2s;
    int32_t rot_w = u2s ? urot : s_start_rot;
    int n = 0;
    for (uint32_t a = a0; a + 16u < a1; a += 4u) {
        if (psx_mod_read_word(a) != 0x13u) continue;
        int32_t x = (int32_t)psx_mod_read_word(a + 4u), z = (int32_t)psx_mod_read_word(a + 8u);
        int stale = (x == s_la_start[0] && z == s_la_start[1])
                    || ((x != sx || z != sz) && ((x == s_chi_start[0] && z == s_chi_start[1]) || (x == s_chi_start_n[0] && z == s_chi_start_n[1])));
        if (!stale) continue;
        psx_mod_write_word(a + 4u, (uint32_t)sx);
        psx_mod_write_word(a + 8u, (uint32_t)sz);
        if (rot_on && psx_mod_read_word(a + 12u) == 0x34u && psx_mod_read_word(a + 16u) == 5u)
            psx_mod_write_word(a + 16u, (uint32_t)(rot_w & 4095));
        n++;
    }
    if (n) fprintf(stdout, "driver.chicago: C360 Take a Ride start set at the parse (level %d, replay %d): (%d, %d)\n", s_virtual,
                   (int)psx_mod_read_byte(REPLAY_FLAG), (int)sx, (int)sz);
}
static void c296_c274_reset(void);
static void c309_parse_begin(uint32_t parsed);           /* C309 (#103, chicago/c309/c309_demo.c) */
static void c309_parse_weather(void);
static int c665_song(void);                               /* C665 (#226, chicago/c309/c665_demo.c): a Driver 2 demo's musicType, -1 = none */
static void c419_parse_reset(void);                       /* C419 (#142, defined after the add-on includes) */
static void mission_parse_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    LVL_BEAT();
    c419_parse_reset();                                   /* C419 (#142): per-level host caches (CHI_C419, default OFF) */
    c695_parse(cpu->gpr[16]);                             /* #245 C695: selection into a live game, every cheat off in a demo (CHI_C695) */
    c309_parse_begin(cpu->gpr[16]);                       /* C309: a Driver 2 attract demo starts (CHI_C309, before the variant) */
    s_c215_left = 1;                                      /* C215: the frontend has left */
    variant_parse(cpu->gpr[16]);                          /* M3 fixes (1) / (3): before the level loads */
    u2_level_start(cpu->gpr[16], psx_mod_read_word(MISSION_NUMBER));   /* C268 U1: a Driver 2 story mission runs this level (CHI_U2=1;
                                                          * #77: s0 = the parsed script, an in-game parse leaves the run alone) */
    c360_start_at_parse(cpu->gpr[16], cpu->gpr[4] | 0x80000000u, cpu->gpr[5] | 0x80000000u);   /* C360 (3) (#116, CHI_C360_START) */
    c701_parse(cpu->gpr[16], cpu->gpr[4] | 0x80000000u);   /* #251 C701: the chosen car (op 0x40 / pack, replay nibble; CHI_C701) */
    c294_restore();                                      /* C294: Driver 1's cop tables / power words at every level start (after U2's) */
    c204_mission_start();                                 /* C204 on foot: back in the car, code words (option on only) */
    /* C190: Driver 1's cop director FUN_80064A64 keeps a threshold in 0x800C4C98 (0x7FFFFFFF / a slot's +0x10) that no level
     * start resets (latent in Driver 1: its cops appear only after the director wrote it). Nightmare's chasers pursue from
     * frame 0 and read it at once (pursuit handler 0x80065CA4: rubber-band speed slot +0x24) -> a Quick Replay started with
     * the live run's last value and diverged. Every game / replay start under Nightmare / Hell begins with 0 (boot value). */
    if (c190_nm_frame() && (psx_mod_read_word(0x800933C8u) || psx_mod_read_word(0x8009342Cu)))
        psx_mod_write_word(0x800C4C98u, 0u);
    {   /* C296 (#88 round 2): the same director also carries its cop-request counter 0x80096FC8 and the request flag 0x80096FF4
         * from the live run into its Quick Replay (no level start resets them). In a Driver 2 city the C129 civilian picker
         * returns early while a cop is wanted, so the replay fed civilians on other frames -> a later respawn at another point
         * (c190 Chicago / Las Vegas: one traffic car split, ~1 in 6 runs; C211H showed ff4 live 1 / replay 0 at f953 of a
         * passing run). Every game / replay start in a Driver 2 city begins with the boot values (0), and the C274 peds start fresh
         * (c296_c274_reset). Default ON since #88 round 3; CHI_C296=0: off. */
        static int c296 = -1;
        if (c296 < 0) { const char* e = getenv("CHI_C296"); c296 = !(e && *e == '0'); }   /* default ON since #88 round 3 (Strategy) */
        if (c296 && chicago_active()) {
            c296_c274_reset();                            /* the C274 peds' host state (see c296_c274_reset) */
            psx_mod_write_word(0x800C4C98u, 0u);
            psx_mod_write_word(0x80096FC8u, 0u);
            psx_mod_write_word(0x80096FF4u, 0u);
        }
    }
    if (c200_on()) {    /* C200: every game / replay start begins without a special (the per-frame pass loads the area's one
                         * after 60 frames, as in the live run); a Quick Replay otherwise kept the live run's last state */
        s_spc_cur = 0; s_spc_valid = 0; s_spc_built_area = 0xFFFFFFFFu; s_spc_free = 0;
    }
    s_c184_last = 0;    /* C190: C184's 'no spawn-time chaser for 2 s' clock restarts with the game / replay (the replay
                         * started with the live run's last frame: PingIns fed at once, 12 chasers at frame 1 instead of 3) */
    /* C174: a level start's parse (s0 = the mission word): the chosen weather's effects, sky and song */
    int wx_song_n = cpu->gpr[16] == psx_mod_read_word(MISSION_NUMBER) ? wx_apply(cpu->gpr[16]) : -1;
    c309_parse_weather();                                 /* C309 (#103): a Driver 2 attract demo's rain (wx_apply needs the assets set) */
    c706c_parse();                                        /* C706 (#256): classic level -> beta sky after the parse (CHI_C706_CLASSIC) */
    /* Chicago music: the loader stores (mission + 3) & 7 ^ MUSIC_XOR right after this parse; Chicago gets
     * song 8 (day) / 9 (night) of the relocated MUSIC.BIN, every other level 0 (its own song) */
    if (s_slot_enabled) {
        uint32_t x = 0;
        int u2song = u2_music_song(cpu->gpr[16], psx_mod_read_word(MISSION_NUMBER));                     /* C319: a Driver 2 mission's own song (Driver 2 musicType) */
        if (u2song >= 0)
            x = (uint32_t)u2song ^ ((cpu->gpr[16] + 3u) & 7u);
        else if (wx_song_n >= 0 && (wx_song_n < 8 || s_have_music))
            x = (uint32_t)wx_song_n ^ ((cpu->gpr[16] + 3u) & 7u);   /* C174: the weather's song */
        else if (s_have_music && chicago_active())
            x = (s_song_base + (s_chi_night ? 1u : 0u)) ^ ((cpu->gpr[16] + 3u) & 7u);   /* M3: Chicago 8 / 9, Havana 10 / 11 */
        else if (la_day_active())   /* the in-game script calls (0x80068C6C) parse too: mission word, not s0 */
            /* C63: LA by day plays song 2 ("The Briefcase", EXP 16.10.); the chase switch takes song 2's own position */
            x = 2u ^ ((psx_mod_read_word(MISSION_NUMBER) + 3u) & 7u);
        else if (cpu->gpr[16] == 0x7Cu && s_virtual == V_TRAIN)
            /* C65: the selector's Desert (LA's Take a Ride 0x7C with CITY 6) plays Miami's night song (4) */
            x = 4u ^ ((cpu->gpr[16] + 3u) & 7u);
        {   /* C665 (#226 SHARED EDIT, CHI_C665): a Driver 2 attract demo plays Driver 2's musicType of that demo (main.c GameInit) */
            int c665s = c665_song();
            if (c665s >= 0 && s_have_music) x = (uint32_t)c665s ^ ((cpu->gpr[16] + 3u) & 7u);
        }
        if (psx_mod_read_word(MUSIC_XOR) != x) {
            psx_mod_write_word(MUSIC_XOR, x);
            fprintf(stdout, "driver.chicago: music word %u (%s)\n", (unsigned)x,
                    x ? s_d2c[s_assets_city].name : "off");
        }
    }
    /* C140 (probe d2 cities 6: Newtown ran LA's raw script after a Rio Day/Night back-out and an Interview hover; police,
     * cars in the air, the car falling, then a stall): the gate read the mission WORD, which the menu routing rewrites
     * (0x7C <-> 0xAE) while the cursor moves; the mission being parsed is s0 (the loader's argument), so gate on that. */
    uint32_t parsed = cpu->gpr[16];
    surv_script_rewrite(parsed, cpu->gpr[4] | 0x80000000u, cpu->gpr[5] | 0x80000000u);   /* C181 stage 3 */
    c562_parse(parsed, cpu->gpr[4] | 0x80000000u, cpu->gpr[5] | 0x80000000u);   /* C562 (#189): the chosen start point */
    int nts = parsed == 0x66u && s_virtual == V_NEWTOWN && nt_surv_now();   /* C181: Newtown Survival = LA's 0x66, CITY 7 */
    if (!s_slot_enabled || !is_extra(s_virtual) || !via_la_for(s_virtual) || parsed != 0x7Cu || nts) {   /* C181: Newtown
                                                    * Survival: its 296 B script stays in place (surv_script_rewrite) */
        if (s_slot_enabled && is_extra(s_virtual) && via_la_for(s_virtual) && psx_mod_read_word(MISSION_NUMBER) == 0x7Cu)
            fprintf(stdout, "driver.chicago: C140 mission parse skipped: s0 %#x, mission word 0x7C, level %d\n",
                    (unsigned)parsed, s_virtual);
        return;
    }
    if (!nts && psx_mod_read_word(MISSION_NUMBER) != 0x7Cu)
        fprintf(stdout, "driver.chicago: C140 mission word %#x while parsing 0x7C (level %d): parsed anyway\n",
                (unsigned)psx_mod_read_word(MISSION_NUMBER), s_virtual);
    uint32_t a0 = cpu->gpr[4] | 0x80000000u, a1 = cpu->gpr[5] | 0x80000000u;
    if (a1 <= a0 || a1 - a0 > MISSION_SAFE_END - MISSION_SAFE)
        return;
    uint32_t n = a1 - a0;
    if (a0 != MISSION_SAFE)
        for (uint32_t i = 0; i < n; i += 4u) psx_mod_write_word(MISSION_SAFE + i, psx_mod_read_word(a0 + i));
    /* the script read again from MISSION.BLK names LA's start: move it before the parse (the 30-vblank
     * rescan only covers the original buffer range) */
    for (uint32_t i = 0; i + 8u < n; i += 4u)
        if (psx_mod_read_word(MISSION_SAFE + i) == 0x13u
            && (int32_t)psx_mod_read_word(MISSION_SAFE + i + 4u) == s_la_start[0]
            && (int32_t)psx_mod_read_word(MISSION_SAFE + i + 8u) == s_la_start[1]) {
            psx_mod_write_word(MISSION_SAFE + i + 4u, (uint32_t)s_level_start[s_virtual][0]);
            psx_mod_write_word(MISSION_SAFE + i + 8u, (uint32_t)s_level_start[s_virtual][1]);
        }
    /* C79 (user R43: Newtown = traffic + the player only): LA's Take a Ride ends "b 32 26(2)" = cops on (0x800976F8 = 1),
     * cop cap 2 (0x80097760); Newtown's own script has "26(0) 31". Rewrite to cops off / cap 0 for the selector's Newtown
     * (Desert keeps LA's cops until the user decides, Roadmap Q44). CHI_C79=0: unchanged. */
    {
        static int c79 = -1;
        if (c79 < 0) { const char* e = getenv("CHI_C79"); c79 = !(e && *e == '0'); }
        if (c79 && s_virtual == V_NEWTOWN && !nts)        /* C181: Newtown Survival keeps its police */
            for (uint32_t i = 0; i + 8u < n; i += 4u)
                if (psx_mod_read_word(MISSION_SAFE + i) == 0x32u && psx_mod_read_word(MISSION_SAFE + i + 4u) == 0x26u
                    && psx_mod_read_word(MISSION_SAFE + i + 8u) < 5u) {
                    psx_mod_write_word(MISSION_SAFE + i, 0x31u);
                    psx_mod_write_word(MISSION_SAFE + i + 8u, 0u);
                    fprintf(stdout, "driver.chicago: C79 Newtown: cops off (script +%u)\n", (unsigned)i);
                }
    }
    cpu->gpr[4] = MISSION_SAFE;
    cpu->gpr[5] = MISSION_SAFE + n;
    psx_mod_write_word(MISSION_BUF_PTR, MISSION_SAFE);
    psx_mod_write_word(MISSION_PTR, MISSION_SAFE);
    psx_mod_write_word(MISSION_END_PTR, MISSION_SAFE + n);
    fprintf(stdout, "driver.chicago: C50 mission script (%u bytes) parsed from %#x (was %#x), level %d\n",
            (unsigned)n, (unsigned)MISSION_SAFE, (unsigned)a0, s_virtual);
}


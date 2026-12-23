/* driver_chicago_11_draw_cops_shadows.c: part 11 of 15 of driver_chicago.c (C897).
 * #included by driver_chicago.c in this order, not compiled alone; it uses the statics of the parts before it.
 * Holds:
 *   - car LOD and draw distance words (C40, C94, C113), the 24 cop slots, NIGHTMARE chasers (C88)
 *   - car shadows and wheel positions (C102, C138, C250, C313, C362, C363, C503, C839)
 ==== C897 end of the part header ==== */
/* C40 lever 3 (24.10.): Driver 2's car LOD distance in a Driver 2 city. Driver 1 draws a car's full model up to camera
 * depth *0x80096A48 (10000, +4 per zoom step; set by the camera setup FUN_8003CFE8 / D4D0 / D810, read at 0x8003AB0C);
 * Driver 2 switches to the low model beyond CAR_LOD_SWITCH_DISTANCE 5500 (REDRIVER2 cars.c) = 7260 at x1.32. In
 * Chicago the full D2 car models (quads, ~120 polys) cost 3.6 % of guest time vs 0.3 % in Miami (C40 day 1). The plugin
 * scales the camera's value by 7260 / 10000 whenever the game writes a new one. CHI_C40_LOD=1: on (default off: measured
 * 24.10.: car draw share 3.6 -> 2.6 % but no FPS change at the 4 dense spots). Host-only
 * (M8: the same scale at the two reads in guest code). */
static void car_lod_vblank(void) {
    static int on = -1;
    static uint32_t last;
    if (on < 0) { const char* e = getenv("CHI_C40_LOD"); on = e && *e == '1'; }   /* default OFF: no FPS gain measured (24.10.) */
    if (!on || !chicago_active() || !psx_mod_game_started()) { last = 0; return; }
    uint32_t v = psx_mod_read_word(0x80096A48u);
    if (v == last || v < 1000u || v > 100000u) return;
    last = v * 726u / 1000u;
    psx_mod_write_word(0x80096A48u, last);
}

/* C88 cop slots (exe c88_slot_patches): Driver 1's 4 cop slots live in a 24-slot array here; the exe reads its address
 * from 4 zero-block words, written every vblank (the zero block is cleared at boot). Host memory for now (M8: the array
 * in RAM under the stack, 24 x 1960 B = 46 KB; NY 8 slots). */
#define NM_SLOTS 24u
#define NM_STRIDE 0x7A8u
static uint32_t s_nm_slots;
/* C94 draw-distance words (exe_patches C94_WORDS, zero block 0x800933F0..0x80093424; the zero block is cleared at boot,
 * so they have no image value): Driver 1's values every vblank unless driver.personal's "Extra draw distance" set
 * XDD (0x80093408) = 1 and owns them. */
/* C96: with NIGHTMARE on, the level is set up with the two big primitive buffers (driver_gameplay.c) so Driver 1's car
 * budget (FUN_80014A8C: cars nearest first, low model once the buffer is nearly full) keeps every near chaser's full
 * model; the object / tile limits stay Driver 1's. XPBN follows the buffers the level really uses. */
extern int dp_big_prim_buffers(uint32_t* pb0, uint32_t* pb1);
extern int dp_big_prim_buffers_active(void);
static void c94_defaults_vblank(void) {
    if (psx_mod_read_word(0x80093408u) == 1u) return;
    uint32_t w[15] = { 0x000A80C4u, 19u, 19u, 4u, 18u, 9u, 0u, 0x000A76ACu, 7000u, 9000u,
                       0x16800u, 0x12000u, 0x000D8600u, 0x000F6600u, (uint32_t)-0x1E000 };
    uint32_t b0, b1;
    if ((psx_mod_read_word(0x800933C8u) || psx_mod_read_word(0x8009342Cu)) && dp_big_prim_buffers(&b0, &b1)) { w[12] = b0; w[13] = b1; }
    if (dp_big_prim_buffers_active()) w[14] = (uint32_t)-0x50000;
    /* C290 (Infrastructure #85, 09.11., user: holes seen from the Las Vegas raised roads): Driver 1 draws ground tiles only to
     * depth XTB2 9000; its sky dome hides the undrawn far ground only while the camera is < ~950 above it. From Driver 2's
     * raised roads (car y 700-1900) the street tiles between 9000 and ~17000 left a band of nothing past the parapets (lev
     * analyst: every Driver 2 object present; Driver 2 draws every tile of its PVS spiral). In a Driver 2 city the far band ends
     * at CHI_C290_FAR (default 20000; extra tiles take the cheap far routine, one polygon each). CHI_C290=1 on (default OFF
     * : #85 test (Vegas raised interchange, 32 points): the far ground now reaches the horizon, but the strips right past the
     * parapets stayed (24/32 vs 25/32 clean) = not this band; stays OFF). PS1-native: a RAM word (M8: the level-load code writes it). */
    static int c290 = -1, c290_far = 20000;
    if (c290 < 0) {
        const char* e = getenv("CHI_C290"); c290 = e && *e == '1';
        const char* f = getenv("CHI_C290_FAR"); if (f && *f) c290_far = atoi(f);
    }
    if (c290 && chicago_active()) w[9] = (uint32_t)c290_far;
    /* C342 (Infrastructure #110 11.11.): a Driver 2 city without Extra draw: the ground to the window's reach (radius 9 x 3000 =
     * 27000), as Driver 2 draws every tile of its PVS (with Extra draw C300_FAR does the same at 39000). Driver 1 cities keep 9000
     * (Driver 1's own). CHI_C342=0 off (default ON since #110's window). PS1-native (a RAM word). */
    static int c342 = -1;
    if (c342 < 0) { const char* e = getenv("CHI_C342"); c342 = !(e && *e == '0'); }   /* default ON since #110's window 11.11. */
    if (c342 && chicago_active() && w[9] < 27000u) w[9] = 27000u;
    /* C657 LOD (Infrastructure #221 r3, 26.11.; user probe 60 Rio plaza lines): REDRIVER2 draw.c DrawTILES uses the high-detail
     * swap + TileNxN only for Z <= DRAW_LOD_DIST_HIGH (4000) and the low LOD model (pLodModels = Low2Lower, e.g. Rio GREY-TILE ->
     * LOW_GREY-TILE) beyond DRAW_LOD_DIST_LOW (7000); Driver 1's tile loop switches at XTB1 (mid / far, high-detail swap) and XTB2
     * (Low2Lower), which C342 / C300_FAR put at 27000+ in a Driver 2 city -> full 4-polygon tiles where Driver 2 draws its 1-polygon
     * LOD. CHI_C657_LOD=1 (default OFF): XTB1 = 4000 x 1.32, XTB2 = 7000 x 1.32 in a Driver 2 city (tiles are still listed by the
     * cell window, XTB2 is read only by the tile loop 0x80027440: refscan). PS1-native (RAM words). */
    {   static int lod = -1;
        if (lod < 0) { const char* e = getenv("CHI_C657_LOD"); lod = e && *e == '1'; }
        if (lod && chicago_active()) { w[8] = 5280u; w[9] = 9240u; } }
    /* C785 (Infrastructure #303, 04.12., Havana secret base): the cell loop FUN_8002C8FC batches the drawn objects 32 at a time
     * into XLIST (Driver 1: 0x000A76AC, room for 318 entries up to the spool queue 0x800A7BA4) with NO count guard (Driver 2:
     * draw.c DrawMapPSX stops at MAX_DRAWN_BUILDINGS 192 PSX / 384, and lists only the camera's lair level). Our Havana level
     * flattens the base's seven floors (C604 copies + the base area's own objects): at the base door 385 objects -> 67
     * cell-object pointers over the spool queue -> its callback +0xC = 0x9F0117D0 -> FAIL-FAST unknown dispatch (runner,
     * pinned probe-70 build too, Extra draw off; Extra draw's own list has 4096 entries). CHI_C785=1 (runtime, default OFF): in
     * a Driver 2 city without Extra draw XLIST = a 4096-entry guest buffer (same contents, Driver 1's batching unchanged).
     * PS1 (M8): 16 KB of RAM, or an exe count guard at 0x8002D21C like Driver 2's. */
    {   static int c785 = -1; static uint32_t list;
        if (c785 < 0) { const char* e = getenv("CHI_C785"); c785 = e && *e == '1'; }
        if (c785 && chicago_active()) {
            if (!list) { list = psx_mod_alloc_guest_memory(4096u * 4u, 16u); fprintf(stdout, "driver.chicago: C785 object list 4096 entries at 0x%08X\n", (unsigned)list); }
            if (list) w[7] = list;                              /* as Extra draw's list (driver_gameplay.c s_xd_list) */
        } }
    for (uint32_t i = 0; i < 15u; i++)
        if (psx_mod_read_word(0x800933F0u + 4u * i) != w[i]) psx_mod_write_word(0x800933F0u + 4u * i, w[i]);
}

/* C113: shadow near-plane guard (exe_patches c113_patches): SNEAR 0x80093438 = minimum corner SZ for a car shadow (any
 * corner nearer = the shadow is skipped that frame); 0 = Driver 1. Default 128 (H 256 / 2 = the GTE divide-overflow bound:
 * a corner at / behind the camera plane); CHI_SHADOW_NEAR=<sz> overrides, 0 = off. */
static void c113_snear_vblank(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_SHADOW_NEAR"); v = e && *e ? atoi(e) : 128; if (v < 0) v = 0; }
    uint32_t want = (uint32_t)v;
    {   /* C313 test aid (#101, inert without the env): while CHI_C313_OFFFILE exists every car shadow is skipped */
        static const char* f = (const char*)1;
        static int n, st;
        if (f == (const char*)1) f = getenv("CHI_C313_OFFFILE");
        if (f && *f) {
            if ((n++ & 7) == 0) { FILE* g = fopen(f, "rb"); st = g != NULL; if (g) fclose(g); }
            if (st) want = 0x7FFFFFFFu;
        }
    }
    if (psx_mod_read_word(0x80093438u) != want) psx_mod_write_word(0x80093438u, want);
}

/* C114: pursuer indicators (exe_patches c114_patches): PIND 0x8009343C = highest cop slot that gets a red triangle on the
 * bottom edge (0 = Driver 1: every pursuer). CHI_PURSUIT_IND=<slots> applies while Nightmare (0x800933C8) or Hell
 * (0x8009342C) runs; default 0 until the user decides (recommended 4 = Driver 1's own cop slots). */
static void c114_pind_vblank(void) {
    static int lim = -1;
    if (lim < 0) { const char* e = getenv("CHI_PURSUIT_IND"); lim = e && *e ? atoi(e) : 0; if (lim < 0) lim = 0; }
    uint32_t want = (lim && (psx_mod_read_word(0x800933C8u) || psx_mod_read_word(0x8009342Cu))) ? (uint32_t)lim : 0u;
    if (psx_mod_read_word(0x8009343Cu) != want) psx_mod_write_word(0x8009343Cu, want);
}

static void cop_slots_vblank(void) {
    c94_defaults_vblank();
    c113_snear_vblank();
    c114_pind_vblank();
    {   /* C101: XPVS 0x80093430 = 729 while an extra-draw Chicago level runs (exe decodes its 27 x 27 PVS natively; the
         * cops' 19 x 19 view goes through XTMP 0x80093434), else 0 (Driver 1's 19 x 19) */
        static uint32_t xtmp;
        if (!xtmp) xtmp = psx_mod_alloc_guest_memory(27u * 27u + 7u, 16u);
        uint32_t want = (s_lvl_xd && xtmp && chicago_active()) ? 729u : 0u;
        if (psx_mod_read_word(0x80093434u) != xtmp) psx_mod_write_word(0x80093434u, xtmp);
        if (psx_mod_read_word(0x80093430u) != want) psx_mod_write_word(0x80093430u, want);
    }
    if (!s_nm_slots && !(s_nm_slots = c297_top_alloc(NM_SLOTS * NM_STRIDE, "C88 cop slot array")))   /* C297 TOP */
        s_nm_slots = psx_mod_alloc_guest_memory(NM_SLOTS * NM_STRIDE, 16u);
    c297_guard();                                          /* C297: the level's cell objects vs the carved blocks */
    uint32_t b = s_nm_slots ? s_nm_slots : 0x800C4E38u;   /* no memory: Driver 1's array (exe loops then overrun!) */
    if (psx_mod_read_word(0x800933D4u) != b) {
        psx_mod_write_word(0x800933D4u, b);                       /* SLOT0 */
        psx_mod_write_word(0x800933D8u, b - NM_STRIDE);           /* SLOT1 (1-based) */
        psx_mod_write_word(0x800933DCu, b - 0x4E38u);             /* SLOTM: replaces 'lui 0xc', + 0x4E38 / 0x4690 / 0x6CD8 kept */
        psx_mod_write_word(0x800933E0u, b + NM_SLOTS * NM_STRIDE);/* SLOTE */
    }
}

/* C88 NIGHTMARE (NGHT 0x800933C8, user 63 B; CHI_C88_NIGHTMARE=0: row hidden, no effect): every moving traffic car (AI record
 * +1 state 2 / 3) gets a cop slot from 5.. and pursuit state 4, exactly as Driver 1's FUN_80063B74 + FUN_8001548C set
 * up a cop (slot cleared, +0x78C 1, +0x790 0, +0x794 1, +0x40 0, +0x7A4 = the car, record +5 = slot + 1, +8 = 0, count
 * 0x80097764 + 1); Driver 1 frees it when the car goes (FUN_80063AB4). Cops on (0x800976F8), felony kept high and the
 * pursuit 'seen' (0x80097744 = 0, 0x8009770C = 2) so nobody gives up. NY: at most 8 slots in use (the PS1 budget). Off:
 * the chasers' slots are released and they go back to traffic. Take a Ride / Survival etc. alike; mission cars (states
 * other than 2 / 3) are left alone. Host-only (M8: the same loop as guest code in the AI update). */
static uint32_t s_nm_last_fc = 0xFFFFFFFFu;
static uint32_t s_nm_mine;                               /* bit k = slot k (0-based) was given to a chaser here */
static int nightmare_active(void) {
    return nightmare_enabled() && psx_mod_game_started() && (psx_mod_read_word(0x800933C8u) || psx_mod_read_word(0x8009342Cu))
           && psx_mod_read_word(0x8009B0BCu) != 0u && s_nm_slots && psx_mod_read_word(0x800933D4u) == s_nm_slots;
}
/* give AI record i a chaser slot (5..24) set up like Driver 1's FUN_80063B74 + FUN_8001548C, pursuit state 4.
 * 0 when no slot is free or the car is not eligible. */
/* C184 (Infrastructure #11; default on since candidate 'd2 cities 24' (Infrastructure #12), CHI_C184=0 off): in a C129 city Driver 1's spawn picker finds
 * few usable road candidates (Las Vegas: ~none -> Nightmare had 1 chaser). Under Nightmare, when Driver 1 has no candidate or
 * none of its candidates became a chaser for 2 s, the picker gets Driver 2's PingIn point (c129_spawn_pick_entry) as for
 * traffic: the car becomes Driver 2 traffic (state 10) and Nightmare's vblank pass makes it a chaser (state 10 is traffic). */
static uint32_t s_c184_fed, s_c184_last;            /* PingIn points fed under Nightmare; frame of the last spawn-time chaser */
static int c184_on(void) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C184"); en = !(e && *e == '0'); }   /* default on since 'd2 cities 24' */
    return en;
}
static int c190_nm_frame(void);
static int nightmare_take(uint32_t i) {
    uint32_t rec = 0x80098950u + 0x50u * i, st = psx_mod_read_byte(rec + 1u);
    /* C129: a car Driver 2 drives (state 10) is traffic too; the phase-3 pass releases it once it is in pursuit */
    if ((st != 2u && st != 3u && st != 10u) || psx_mod_read_byte(rec + 5u)) return 0;
    if (psx_mod_read_byte(rec + 0x10u) == 5u && s_spc_cur && !s_spc_valid) return 0;   /* special: only while it is the
                                                                                 * loaded area's special (no swap pending) */
    uint32_t car = 0x8009B230u + 0x18Cu * i;
    if ((int16_t)psx_mod_read_half(car + 0x17Cu) >= 0x4651) return 0;   /* wrecked: Driver 1 drops such a cop at once */
    uint32_t k = 4u;
    while (k < NM_SLOTS && psx_mod_read_word(s_nm_slots + k * NM_STRIDE + 0x78Cu)) k++;
    if (k >= NM_SLOTS) return 0;
    uint32_t sl = s_nm_slots + k * NM_STRIDE;
    for (uint32_t o = 0; o < NM_STRIDE; o += 4u) psx_mod_write_word(sl + o, 0u);
    psx_mod_write_word(sl + 0x78Cu, 1u); psx_mod_write_word(sl + 0x794u, 1u); psx_mod_write_word(sl + 0x7A4u, car);
    psx_mod_write_byte(rec + 5u, k + 1u);
    psx_mod_write_byte(rec + 8u, 0u);                     /* not a lane-traffic car (Driver 1's cops: 0) */
    psx_mod_write_byte(rec + 1u, 4u);
    s_nm_mine |= 1u << k;                                 /* not counted in 0x80097764: see nightmare_vblank */
    return 1;
}
/* C88 Nightmare r3 (user 25.10.): every traffic car is a chaser FROM ITS SPAWN. FUN_800154A8 (the spawn) ends with
 * FUN_8001B720(car, 1) (jal 0x80015FA4): its entry is hooked, and a freshly placed traffic car (state 2) takes a
 * chaser slot before its first frame, so it starts the pursuit where it spawned (no turn-off from a driving lane).
 * Its model, palette, horn / engine stay traffic (Driver 1 ties the siren and the lights to the police model). */
/* user 66: the felony meter stays full the whole session while Nightmare is on (every map, every restart); cops on, the
 * pursuit 'seen'. C190: also right before a spawn-time take (a level / replay start spawns chasers before the first frame's
 * pass: their first pursuit frame read the felony the level started with, which a Quick Replay does not reset like a fresh
 * level -> another rubber-band speed (slot +0x24) -> the replay diverged) */
static void nightmare_words(void) {
    if ((int32_t)psx_mod_read_word(0x80097708u) < 0x1000) psx_mod_write_word(0x80097708u, 0x1000u);
    psx_mod_write_word(0x800976F8u, 1u);                 /* cops on (Newtown: its cap 0 keeps the director's cops away) */
    psx_mod_write_word(0x80097744u, 0u);
    psx_mod_write_word(0x8009770Cu, 2u);
}
static int c211h_log(void);
static void nightmare_spawn_entry(CPUState* cpu, uint32_t address) {
    (void)address;
    if (cpu->gpr[31] != 0x80015FACu || cpu->gpr[5] != 1u || !nightmare_active()) return;
    if (c190_nm_frame()) nightmare_words();
    uint32_t id = psx_mod_read_byte(cpu->gpr[4]);
    int tk = id >= 1u && id <= 24u && nightmare_take(id - 1u);
    if (tk) {
        psx_mod_write_word(0x800933E8u, psx_mod_read_word(0x800933E8u) + 1u);   /* spawn-time chasers (test counter) */
        s_c184_last = psx_mod_read_word(0x800970D8u);
    }
    if (c211h_log()) fprintf(stdout, "driver.chicago: C211K f%u car %u take %d\n", (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)id, tk);
}
static int c190_nm_frame(void);
static void nightmare_frame(void);
static void nightmare_vblank(void) {
    uint32_t mine = s_nm_mine;                                /* bit k = slot k (0-based) was given to a chaser here */
    int on = nightmare_active();
    if (!on) {
        if (mine && psx_mod_game_started()) {            /* release: back to traffic */
            for (uint32_t i = 0; i < 24u; i++) {
                uint32_t rec = 0x80098950u + 0x50u * i, k = psx_mod_read_byte(rec + 5u);
                if (k && k <= NM_SLOTS && (mine >> (k - 1u) & 1u)) {
                    psx_mod_write_word(s_nm_slots + (k - 1u) * NM_STRIDE + 0x78Cu, 0u);
                    psx_mod_write_byte(rec + 5u, 0u); psx_mod_write_byte(rec + 8u, 1u);
                    if (psx_mod_read_byte(rec + 1u) == 4u) psx_mod_write_byte(rec + 1u, 2u);
                }
            }
        }
        s_nm_mine = 0;
        s_nm_last_fc = 0xFFFFFFFFu;                      /* the next level start is 'fresh' */
        if (psx_mod_read_word(0x800933E4u)) psx_mod_write_word(0x800933E4u, 0u);   /* Driver 1's re-plan cadence */
        return;
    }
    static int replan = -1;                              /* CHI_C88_NM_REPLAN=n (4/8/16/32, Roadmap 65; default 0 = Driver 1's 4):
                                                          * every pursuer re-plans every n frames while Nightmare is on */
    if (replan < 0) { const char* e = getenv("CHI_C88_NM_REPLAN"); replan = e ? atoi(e) : 0; if (replan < 0 || replan > 64) replan = 0; }
    {
        uint32_t m = replan >= 8 ? (uint32_t)(replan >= 64 ? 63 : replan >= 32 ? 31 : replan >= 16 ? 15 : 7) : 0u;
        if (psx_mod_read_word(0x800933E4u) != m) psx_mod_write_word(0x800933E4u, m);
    }
    if (!c190_nm_frame()) nightmare_frame();
}
/* C190: the per-frame part runs from the post-physics hook (once per game frame, at the same point of the frame live and in a
 * replay); it ran per VBLANK before, i.e. at another game-frame phase in a Quick Replay -> other chasers / slots -> the replay
 * of a Nightmare run diverged from frame ~17 (runner c190_replay). CHI_C190_NM=0: the old vblank timing. */
static int c190_nm_frame(void) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C190_NM"); en = !(e && *e == '0'); }
    return en;
}
static void nightmare_frame(void) {
    if (!nightmare_active()) return;
    /* C90: only while the game itself runs a frame (frame counter 0x800970D8 moved): nothing during the loading screen
     * (cue mid loading, wrong sound setup) or the pause menu (horns kept sounding). A new level / restart (counter back
     * to a small value) starts with the felony meter full. */
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    int ran = fc != s_nm_last_fc, fresh = s_nm_last_fc == 0xFFFFFFFFu || fc < s_nm_last_fc;
    s_nm_last_fc = fc;
    if (!ran) return;
    static uint16_t wreck_frames[24];
    if (fresh) memset(wreck_frames, 0, sizeof wreck_frames);   /* C190: nothing carried from the live run into its replay */
    /* r3 (user: police cars spawn and chase too): Driver 1's director spawns cops while its count 0x80097764 is below
     * the wanted number (FUN_80064A64); chasers in slots 5.. must not count, so the count is set to the real cops in
     * slots 1-4 every running frame (Driver 1's frees decrement it for chasers too). */
    {
        uint32_t cops = 0;
        for (uint32_t k = 0; k < 4u; k++) cops += psx_mod_read_word(s_nm_slots + k * NM_STRIDE + 0x78Cu) != 0u;
        if (psx_mod_read_word(0x80097764u) != cops) psx_mod_write_word(0x80097764u, cops);
    }
    nightmare_words();
    static int envcap = -1;                              /* CHI_C88_NM_CAP=n: at most n slots in use (user 25.10.: no cap on
                                                          * PC; NY's 8 is the real-PS1 RAM budget, NOTES M8 list) */
    if (envcap < 0) { const char* e = getenv("CHI_C88_NM_CAP"); envcap = e ? atoi(e) : 0; if (envcap < 0) envcap = 0; }
    uint32_t cap = NM_SLOTS;
    if (envcap > 0 && (uint32_t)envcap < cap) cap = (uint32_t)envcap;
    uint32_t used = 0;
    for (uint32_t k = 0; k < NM_SLOTS; k++) {
        if (psx_mod_read_word(s_nm_slots + k * NM_STRIDE + 0x78Cu)) used++;
        else s_nm_mine &= ~(1u << k);
    }
    /* specials: release a chasing special when another special is pending (the player entered another special's
     * region) so it drives off / despawns like Driver 1 traffic and the swap can happen */
    if (s_spc_cur && !s_spc_valid)
        for (uint32_t i = 0; i < 24u; i++) {
            uint32_t rec = 0x80098950u + 0x50u * i, k = psx_mod_read_byte(rec + 5u);
            if (k > 4u && k <= NM_SLOTS && psx_mod_read_byte(rec + 0x10u) == 5u && (s_nm_mine >> (k - 1u) & 1u)) {
                psx_mod_write_word(s_nm_slots + (k - 1u) * NM_STRIDE + 0x78Cu, 0u);
                psx_mod_write_byte(rec + 5u, 0u); psx_mod_write_byte(rec + 8u, 1u);
                if (psx_mod_read_byte(rec + 1u) == 4u) psx_mod_write_byte(rec + 1u, 2u);
                s_nm_mine &= ~(1u << (k - 1u)); used--;
            }
        }
    /* C108 (user: every car chases; runner nm_thin: 21 -> 2 pursuers when the player is boxed in): a chaser that Driver 1
     * wrecked (damage +0x17C >= 0x4651: the pursuit handler frees it at once) stays on the road as traffic next to the
     * player, the 24 AI records stay full and nothing new spawns. Wrecked cars stay wrecked (Hell is the never-wreck
     * cheat); such a car is removed exactly like Driver 1's own despawn (FUN_80017C50: state and lane flag 0, its index
     * back on the free stack 0x80099AF0 / 0x80096FC4) once it is out of view (behind the camera: depth through the
     * camera matrix 0x800BBE84 < 0, or > 15000 away) after 2 s, or after 10 s anyway; the director then spawns a fresh
     * car, which the spawn hook makes a chaser. */
    {
        /* C190: 'out of view' from the PLAYER (behind its heading, or far), not the camera: a replay has its own director
         * camera, so a camera test removed other cars at other frames than the live game did */
        int32_t cx = (int32_t)psx_mod_read_word(0x8009B16Cu), cy = -(int32_t)psx_mod_read_word(0x8009B170u),
                cz = (int32_t)psx_mod_read_word(0x8009B174u);
        int32_t m20 = (int16_t)psx_mod_read_half(0x8009B0A4u + 8u), m21 = 0, m22 = (int16_t)psx_mod_read_half(0x8009B0A4u + 20u);
        if (!c190_nm_frame()) {
            cx = (int32_t)psx_mod_read_word(0x8008A8F0u); cy = (int32_t)psx_mod_read_word(0x8008A8F4u); cz = (int32_t)psx_mod_read_word(0x8008A8F8u);
            m20 = (int16_t)psx_mod_read_half(0x800BBE84u + 12u); m21 = (int16_t)psx_mod_read_half(0x800BBE84u + 14u);
            m22 = (int16_t)psx_mod_read_half(0x800BBE84u + 16u);
        }
        for (uint32_t i = 0; i < 24u; i++) {
            uint32_t rec = 0x80098950u + 0x50u * i, st = psx_mod_read_byte(rec + 1u);
            uint32_t car = 0x8009B230u + 0x18Cu * i;
            if (!((st == 2u || st == 3u) && !psx_mod_read_byte(rec + 5u) && (int16_t)psx_mod_read_half(car + 0x17Cu) >= 0x4651)) {
                wreck_frames[i] = 0; continue;
            }
            if (wreck_frames[i] < 0xFFFFu) wreck_frames[i]++;
            int32_t x = (int32_t)psx_mod_read_word(car + 0xC8u), y = (int32_t)psx_mod_read_word(car + 0xCCu),
                    z = (int32_t)psx_mod_read_word(car + 0xD0u);
            double dx = (double)(x - cx), dy = (double)(-y - cy), dz = (double)(z - cz);
            double depth = (m20 * dx + m21 * dy + m22 * dz) / 4096.0, dist = sqrt(dx * dx + dz * dz);
            int unseen = depth < 0 || dist > 15000;
            if ((wreck_frames[i] >= 60u && unseen) || wreck_frames[i] >= 300u) {
                uint32_t n = psx_mod_read_word(0x80096FC4u);
                if (n == 0u || n > 24u) continue;                 /* free stack not as expected: leave it */
                psx_mod_write_byte(rec + 1u, 0u); psx_mod_write_byte(rec + 8u, 0u);
                psx_mod_write_word(0x80096FC4u, n - 1u);
                psx_mod_write_byte(0x80099AF0u + n - 1u, (uint8_t)i);
                wreck_frames[i] = 0;
            }
        }
    }
    /* fallback for cars that were on the road before Nightmare acted (the level's first frames): nearest first */
    int32_t px = (int32_t)psx_mod_read_word(0x8009B16Cu), pz = (int32_t)psx_mod_read_word(0x8009B174u);
    uint32_t order[24], no = 0;
    double dist[24];
    for (uint32_t i = 0; i < 24u; i++) {
        uint32_t rec = 0x80098950u + 0x50u * i, st = psx_mod_read_byte(rec + 1u);
        if ((st != 2u && st != 3u && st != 10u) || psx_mod_read_byte(rec + 5u)) continue;   /* 10: C129 traffic */
        uint32_t car = 0x8009B230u + 0x18Cu * i;
        double dx = (double)((int32_t)psx_mod_read_word(car + 0xC8u) - px), dz = (double)((int32_t)psx_mod_read_word(car + 0xD0u) - pz);
        uint32_t j = no++;
        dist[i] = dx * dx + dz * dz;
        while (j > 0 && dist[order[j - 1]] > dist[i]) { order[j] = order[j - 1]; j--; }
        order[j] = i;
    }
    for (uint32_t n = 0; n < no && used < cap; n++)
        used += (uint32_t)nightmare_take(order[n]);
}

/* C102 (cheats 5: the bus's shadow is the size of its wheel quad): Driver 1's shadow (FUN_8002ADEC) is one quad through
 * the car's 4 corner points (car +0x88 / 0x98 / 0xA8 / 0xB8 = P0 P1 P3 P2, also the physics' points); the exe reads a
 * copy plus SHD[car] (0x80093480 + 16 car: 4 x (dx, dz) i16). For the loaded Chicago special (model 5) the offsets
 * stretch the quad along its own two axes to the .sps.bin size (Driver 2's cPoints x 1.32: half length = (zmax - zmin)
 * / 2, half width = (xmax - xmin) / 2); the axes come from the quad itself (a = (P0+P1)/2 - c, b = (P0+P3)/2 - c, the
 * longer one = length). Every vblank (the orientation changes slowly; positions are not used). 0 elsewhere. */
/* the SHD offsets that stretch car `car`'s corner quad to half length hl / half width hw along its own axes (0 = unusable) */
static int c250_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C250"); v = !(e && *e == '0'); }   /* default ON (tested 08.11.) */
    return v;
}
static int shadow_stretch(uint32_t car, double hl, double hw, int16_t d[8]) {
    static const uint32_t off[4] = { 0x88u, 0x98u, 0xA8u, 0xB8u };   /* P0 P1 P3 P2 */
    double px[4], pz[4], cx = 0, cz = 0;
    for (int k = 0; k < 4; k++) {
        px[k] = (double)(int32_t)psx_mod_read_word(car + off[k]); pz[k] = (double)(int32_t)psx_mod_read_word(car + off[k] + 8u);
        cx += px[k] / 4; cz += pz[k] / 4;
    }
    double ax = (px[0] + px[1]) / 2 - cx, az = (pz[0] + pz[1]) / 2 - cz;   /* a: P0 P1 side */
    double bx = (px[0] + px[2]) / 2 - cx, bz = (pz[0] + pz[2]) / 2 - cz;   /* b: P0 P3 side */
    double la = sqrt(ax * ax + az * az), lb = sqrt(bx * bx + bz * bz);
    double ka, kb;
    if (c250_on()) {
        /* C250 (Infrastructure #64, user probe 44: 'when the car sits on its nose the shadow renders weirdly on the road'):
         * the corner points are Driver 1's body corners (local table 0x80086698: +-185, -80, +-520, MINIS / 4) rotated by the
         * car's matrix and dropped onto the ground (FUN_8001D3EC -> FindSurfaceD2) = Driver 2's SetShadowPoints (handling.c:
         * cPoints x where, vy = MapHeight). The old stretch divided by the PROJECTED half axes: on the nose / side the
         * projected length shrinks, the factor grew (up to the 3000 clamp) and the quad shot out over the road, and the
         * 'longer axis = length' test swapped the axes. Now the factor is the size ratio in the CAR's frame (D2 half size /
         * Driver 1's local half axis, both car units), applied to the projected axes: the quad is exactly the ground
         * projection of the D2-sized body corners, as Driver 2 draws it, and shrinks with the car when it tips (MINIS: the
         * corners are / 4 already, so the shadow follows). Default on; CHI_C250=0: the old projected-length factor. */
        static double lA = -1, lB;
        if (lA < 0) {
            double q[4][2];
            for (int k = 0; k < 4; k++) {
                q[k][0] = (double)(int16_t)psx_mod_read_half(0x80086698u + 8u * (uint32_t)k);
                q[k][1] = (double)(int16_t)psx_mod_read_half(0x80086698u + 8u * (uint32_t)k + 4u);
            }
            double cxl = (q[0][0] + q[1][0] + q[2][0] + q[3][0]) / 4, czl = (q[0][1] + q[1][1] + q[2][1] + q[3][1]) / 4;
            lA = hypot((q[0][0] + q[1][0]) / 2 - cxl, (q[0][1] + q[1][1]) / 2 - czl);
            lB = hypot((q[0][0] + q[2][0]) / 2 - cxl, (q[0][1] + q[2][1]) / 2 - czl);
            if (!(lA > 50 && lB > 50 && lA < 5000 && lB < 5000)) { lA = 520; lB = 185; }   /* Driver 1's table */
        }
        if (!(la < 5000 && lb < 5000)) return 0;
        ka = (lA >= lB ? hl : hw) / lA; kb = (lA >= lB ? hw : hl) / lB;
    } else {
        if (!(la > 50 && lb > 50 && la < 5000 && lb < 5000)) return 0;
        ka = (la >= lb ? hl : hw) / la; kb = (la >= lb ? hw : hl) / lb;
    }
    static const int sa[4] = { 1, 1, -1, -1 }, sb[4] = { 1, -1, 1, -1 };
    for (int k = 0; k < 4; k++) {
        double nx = cx + sa[k] * ka * ax + sb[k] * kb * bx, nz = cz + sa[k] * ka * az + sb[k] * kb * bz;
        double dx = nx - px[k], dz = nz - pz[k];
        if (dx > 3000) dx = 3000; if (dx < -3000) dx = -3000; if (dz > 3000) dz = 3000; if (dz < -3000) dz = -3000;
        d[2 * k] = (int16_t)lround(dx); d[2 * k + 1] = (int16_t)lround(dz);
    }
    return 1;
}
/* C138 (Polish: the Havana mini's shadow 1.5 x too wide, 1.9 x too long): Driver 1's corner quad is its fixed 370 x 1040
 * body box for every player car; in a D2 city car 0's quad is stretched like the special's (C102) to the chosen car's
 * D2 cPoints x 1.32 from the level's .pps.bin (PPS1 entry = player choice 0x8009683C). The physics corners stay
 * (handling). Host-only (M8: the same SHD words written by guest code per frame). CHI_C138_SHADOW=0: off. */
/* C280 (Infrastructure #83, user probe 45 snapshot 165407: 'a brown slanted strip under the car'): while car 0 drives a car
 * Tanner took (C204 1b, model m = chi_c204_player_model()), the stretch above still took the OWN car's .pps size (Havana's
 * Loadstar box truck under a model-3 civilian: a truck-sized quad sticking out at the side). Now a taken car's shadow is
 * its model's own, exactly as that car was drawn in traffic: the loaded special (m 5) = its .sps size (C102), the
 * civilians = Driver 1's corner quad (no stretch, as every D2-city traffic car). CHI_C280 default ON (#83 test), =0 off. */
static int c280_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C280"); v = !(e && *e == '0'); }
    return v;
}
static int sps_size(int t, double* hl, double* hw) {   /* C280: the loaded special's .sps half length / width (C102) */
    const int32_t* q = s_sps[t];
    if (!s_spc_cur || s_sps_n[t] < 2u || q[0] != 0x31535053) return 0;
    for (int32_t k = 0; k < q[1] && 2u + 9u * (uint32_t)k + 8u < s_sps_n[t]; k++) {
        const int32_t* e = q + 2 + 9 * k;
        if ((uint32_t)e[0] != s_spc_cur) continue;
        int32_t x0 = e[1], x1 = e[1], z0 = e[2], z1 = e[2];
        for (int c = 1; c < 4; c++) {
            if (e[1 + 2 * c] < x0) x0 = e[1 + 2 * c]; if (e[1 + 2 * c] > x1) x1 = e[1 + 2 * c];
            if (e[2 + 2 * c] < z0) z0 = e[2 + 2 * c]; if (e[2 + 2 * c] > z1) z1 = e[2 + 2 * c];
        }
        *hl = (z1 - z0) / 2.0; *hw = (x1 - x0) / 2.0;
        return *hl > 0 && *hw > 0;
    }
    return 0;
}
/* C362 (Infrastructure #117, user probe 48: 'the shadow of the police car is bugged. check every shadow of every car to match
 * the car size'): every traffic car of a Driver 2 city kept Driver 1's fixed 370 x 1040 corner quad (Rio's cop is 331 x 791:
 * 1.3 x too long; Havana / Rio civilians 0.8-0.9 x), the left own car (car 24) too, and the C102 / C138 stretches kept the quad
 * centred on the car origin although Driver 2's quad is not (bus 134 behind, model 12 53, Havana mini 60). Driver 2 draws
 * every car's shadow through cPoints[0..3] of ITS model (REDRIVER2 handling.c SetShadowPoints, after FixCarCos' z shift) in
 * hd.where's frame = Driver 1's car matrix frame (both games draw the model turned 180 degrees). car_shadow.bin (build_package
 * c362_shadow, chicago/c362/carshadow.py) = that rect x 1.32 per (Driver 2 city, model); here every car's 4 corner points get
 * the SHD offsets that move them onto it: the linear map local -> ground (x, z) is taken from the car's own projected corners
 * (as C250: tipped cars shrink, MINIS' / 4 corners scale the target too). Car -> Driver 2 model: car 0 / 24 (own car) = the
 * player choice (cbx kind 1) or the picked Driver 2 pack (INFO city, model); taken car / AI = the resident model's (cbx kind
 * 0), model 5 = the loaded special. Driver 1 cars / packs / C210 twins: unchanged. CHI_C362 runtime, default ON since #117's window 11.11.; =0 off.
 * Host-only (M8: a 104-word guest table + the same offsets from guest code per car). */
static int c362_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C362"); on = !(e && *e == '0'); }   /* default ON since #117's window (11.11.); =0 off */
    return on;
}
static int16_t s_c362_t[4][13][6]; static int s_c362_ld;   /* (xmin, xmax, zmin, zmax, D2 rest height, wheel size) x 1.32 */
static const int16_t* c362_rect(int city, int m) {
    if (!s_c362_ld) {
        s_c362_ld = -1;
        FILE* g = fopen(ASSET_ROOT "car_shadow.bin", "rb");
        if (g) {
            uint8_t h[12];
            if (fread(h, 1, 12, g) == 12u && !memcmp(h, "CSH1", 4) && le32(h + 4) == 4 && le32(h + 8) == 13 &&
                fread(s_c362_t, 2, 4 * 13 * 6, g) == 4u * 13u * 6u) s_c362_ld = 1;
            fclose(g);
        }
        fprintf(stdout, "driver.chicago: C362 car shadows %s\n", s_c362_ld == 1 ? "loaded" : "missing (Driver 1 quads)");
    }
    if (s_c362_ld != 1 || city < 0 || city > 3 || m < 0 || m > 12) return NULL;
    const int16_t* r = s_c362_t[city][m];
    return (r[1] - r[0] > 50 && r[3] - r[2] > 50) ? r : NULL;
}
/* C503 (Infrastructure #174, user probe-54 feedback 18.11.: 'some Driver 1 cars in the Driver 2 maps: shadow not matched to the
 * car size'): a Driver 1 pack in a Driver 2 map is its C210 twin (s_pack_c210), so c362_rect_car(0 / 24) skipped the pack branch
 * and fell through to the cbx lookup of the city's OWN player choice: every Driver 1 car got the shadow quad of the city's own
 * Driver 2 car (Havana: the Austin Mini's 244 x 544 for every Driver 1 car, error up to 314 units; Chicago GSX / Las Vegas
 * Challenger / Rio Thunderbird 16-127). Driver 2's rule (handling.c SetShadowPoints, cPoints after FixCarCos; measured on all
 * 39 Driver 2 models of car_shadow.bin vs their pack bodies): length = the body's z extent (0.98-1.0, physics frame = -model z),
 * half width = 0.92 x the body's half width (median 0.923). CHI_C503=1 (runtime, default OFF): a Driver 1 pack in a Driver 2 map
 * takes that rect from its own clean model (pack MCLN = the scaled twin's vertices). Driver 1 maps unchanged (Driver 1's own
 * 370 x 1040 quad for every car there). Host-only (M8: the same 4 numbers per pack into its SHDW chunk at package time). */
static int ab_file_vbl(const char* path, uint32_t* vbl, int* st);
static int c503_on(void) {                              /* test aid CHI_C503_ABFILE: acts only while that file exists */
    static int v = -1, ab_st = -1;
    static const char* ab;
    static uint32_t ab_vbl;
    if (v < 0) { const char* e = getenv("CHI_C503"); v = e && *e == '1'; ab = getenv("CHI_C503_ABFILE"); }
    if (!v) return 0;
    if (ab && *ab) return ab_file_vbl(ab, &ab_vbl, &ab_st);
    return 1;
}
static const int16_t* c503_rect_pack(void) {
    static int16_t r[6];
    static const uint8_t* key; static uint32_t keyn; static int ok;
    uint32_t n; const uint8_t* c = pack_chunk("MCLN", &n);
    if (!c || n < 24u) return NULL;
    if (c != key || n != keyn) {
        key = c; keyn = n; ok = 0;
        uint32_t sz = le32(c); const uint8_t* d = c + 4;
        if (sz + 4u > n || sz < 20u) return NULL;
        int nv = (int16_t)le16(d + 12), k = 0, x0 = 32767, x1 = -32768, z0 = 32767, z1 = -32768;
        uint32_t vo = le32(d + 16);
        for (int i = 0; i < nv && i < 1024; i++) {
            uint32_t o = vo + 8u * (uint32_t)i;
            if (o + 6u > sz) break;
            int x = (int16_t)le16(d + o), z = (int16_t)le16(d + o + 4);
            if (x < x0) x0 = x; if (x > x1) x1 = x; if (z < z0) z0 = z; if (z > z1) z1 = z;
            k++;
        }
        if (k < 8 || x1 - x0 < 100 || z1 - z0 < 200) return NULL;
        double cx = (x0 + x1) / 2.0, hx = (x1 - x0) / 2.0 * 0.923;
        r[0] = (int16_t)lround(cx - hx); r[1] = (int16_t)lround(cx + hx); r[2] = (int16_t)-z1; r[3] = (int16_t)-z0; r[4] = 0; r[5] = 0;
        ok = 1;
        fprintf(stdout, "driver.chicago: C503 Driver 1 pack shadow from its body: x %d..%d z %d..%d (body x %d..%d z %d..%d)\n",
                r[0], r[1], r[2], r[3], x0, x1, z0, z1);
        fflush(stdout);
    }
    return ok ? r : NULL;
}
static const int16_t* c362_rect_car(uint32_t ci) {
    if (!psx_mod_game_started()) return NULL;
    uint32_t m = 0u, n;
    if (ci) {
        uint32_t rec = 0x80098950u + 0x50u * (ci - 1u);
        if (psx_mod_read_byte(rec + 1u) == 0u) return NULL;
        m = psx_mod_read_byte(rec + 0x10u);
    } else m = (uint32_t)chi_c204_player_model();
    if (m == 0u && ci != 0u && ci != 24u) return NULL;
    if (chi_c637_bus_model(m)) return c362_rect(s_c637_rc, s_c637_rm);  /* C637 (#208): models 1..4 = the bus (Havana 10; C650: this map's) */
    const uint8_t* inf = NULL;
    if (m == 0u && c503_on() && pack_active() && pack_game() == 1 && chicago_active()) {   /* C503 (#174) */
        const int16_t* r5 = c503_rect_pack();
        if (r5) return r5;
    }
    if (m == 0u && pack_active() && !s_pack_c210) {        /* the own car is a picked pack: its Driver 2 (city, model) */
        if (pack_game() != 2 || !(inf = pack_chunk("INFO", &n)) || n < 12u) return NULL;
        return c362_rect((int)le32(inf + 4), (int)le32(inf + 8));
    }
    if (!chicago_active()) return NULL;
    int t = s_chi_night ? 1 : 0, kind = m ? 0 : 1, idx = m ? (int)m : (int)(psx_mod_read_word(0x8009683Cu) & 3u);
    if (m == 5u && s_spc_cur) return c362_rect(s_assets_city, (int)s_spc_cur);
    for (int r = 0; r < s_cbx_n[t]; r++)
        if (s_cbx[t][r][0] == kind && s_cbx[t][r][1] == idx) return c362_rect(s_assets_city, s_cbx[t][r][2]);
    return NULL;
}
/* C363 (Infrastructure #117, user probe 48: 'some cars' wheels aren't correctly positioned'): a Driver 2 attract-demo puppet
 * (chicago/c309/c309_demo.c c309_pose: Driver 1 y = Driver 2 y x 1.32 + K) took ONE K (90, calibrated on the player's
 * civilian: Chicago 95 / Havana 88). Driver 2 rests every car's origin at (-wheelDisp[0].vy - 0.34) x 1.32 above the road
 * (wheelforces.c rest compression 14.34; all D2 models vy -30 -> 39), ours at -wheelDisp.y - 1 of its cosmetics row
 * (Driver 1 rest compression 21; the ride rows differ per model): K = 57 (Rio civilians) .. 291 (Rio fire truck). With 90
 * the specials were posed 50-200 below their rest height (Driver 1's suspension jammed: wheels up in the arches / body on
 * the road) and small cars up to 33 above it (wheels hanging). Per puppet K of its model (cbx / special -> Driver 2 model,
 * car_shadow.bin rest height, the runtime cosmetics row 0x800A0E20 + 100 model). CHI_C363 runtime, default ON since #117's window 11.11.; =0 off.
 * INT32_MIN = keep the caller's K. Host-only like C309. */
static int32_t c363_demo_yoff(uint32_t k) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C363"); on = !(e && *e == '0'); }   /* default ON since #117's window (11.11.); =0 off */
    if (!on || k == 0u || k > 23u) return INT32_MIN;
    uint32_t m = psx_mod_read_byte(0x80098950u + 0x50u * (k - 1u) + 0x10u);
    if (m < 1u || m > 5u) return INT32_MIN;
    const int16_t* r = c362_rect_car(k);
    if (!r || r[4] <= 0) return INT32_MIN;
    int32_t h1 = -(int32_t)(int16_t)psx_mod_read_half(0x800A0E20u + 100u * m + 66u) - 1;
    if (h1 < 40 || h1 > 600) return INT32_MIN;
    return h1 - r[4];
}
/* C839 (Infrastructure #354, user 09.12.: 'for bigger cars the shadow must match its size, some buses had a shadow too small under
 * them'): C638 (#208) marks a long car (bus / truck / limousine: Driver 2 model longer than 1100 or wider than 420) whose body
 * query points StepOneCar stretched in the last frame, and c362_place then left its shadow unstretched on the assumption that the
 * car's ground corners (car +0x88 .. +0xB8) had become the long ones too. They do not: the corners come from FUN_8001D3EC (Driver 1's
 * table 0x80086698 dropped onto the ground), C638 only moves StepOneCar's own query point on its stack. So with CHI_C638=1 (probe 61
 * on) EVERY drawn long car showed Driver 1's 370 x 1040 car quad (runner i354_shadow, Chicago school bus = the special in traffic:
 * 1041 x 371 under a 1724 x 546 body; Driver 2 draws its cPoints rect 1722 x 442, REDRIVER2 handling.c SetShadowPoints). CHI_C839=1
 * (runtime, default OFF): the corners are measured instead - their width / length (corner 0-1 / 0-2) closer to the Driver 1
 * table's than to the car's Driver 2 rect = not stretched -> the normal C362 placement; else (really long corners) no offsets,
 * as before. Shadow colour unchanged (Driver 1's CARSHAD texels / CLUT, colour 80, subtractive, in every map: measured).
 * Host-only like C362 (M8: the same corner test in the guest's per-car offset writer). */
static int c839_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C839"); v = e && *e == '1'; } return v; }
static int c839_table_corners(uint32_t car, const int16_t* r) {   /* 1 = car's ground corners are Driver 1's table, not r */
    if (!c839_on()) return 0;
    double x[3], z[3], qx[3], qz[3];
    for (uint32_t k = 0; k < 3u; k++) {
        x[k] = (double)(int32_t)psx_mod_read_word(car + 0x88u + 0x10u * k); z[k] = (double)(int32_t)psx_mod_read_word(car + 0x90u + 0x10u * k);
        qx[k] = (double)(int16_t)psx_mod_read_half(0x80086698u + 8u * k); qz[k] = (double)(int16_t)psx_mod_read_half(0x80086698u + 8u * k + 4u);
    }
    double w = hypot(x[0] - x[1], z[0] - z[1]), l = hypot(x[0] - x[2], z[0] - z[2]);
    double wt = hypot(qx[0] - qx[1], qz[0] - qz[1]), lt = hypot(qx[0] - qx[2], qz[0] - qz[2]);
    if (wt < 50.0 || lt < 50.0) { wt = 370.0; lt = 1040.0; }   /* Driver 1's table */
    double wr = r[1] - r[0], lr = r[3] - r[2];
    int tab = fabs(w - wt) + fabs(l - lt) < fabs(w - wr) + fabs(l - lr);
    static uint32_t told;
    if (tab && told < 8u) {
        told++;
        fprintf(stdout, "driver.chicago: C839 car %u: C638 long car, ground corners %.0f x %.0f = Driver 1's table -> shadow to its rect %d x %d\n",
                (unsigned)((car - 0x8009B0A4u) / 0x18Cu), l, w, (int)lr, (int)wr);
        fflush(stdout);
    }
    return tab;
}
/* the SHD offsets that put car `car`'s 4 corner points onto the physics-frame rect r (xmin, xmax, zmin, zmax) */
static int c362_place(uint32_t car, const int16_t* r, int16_t d[8]) {
    if (c638_corners_long(car) && !c839_table_corners(car, r)) { memset(d, 0, 16); return 1; }   /* C638 (#208): the corners are
                                                                 * already this model's (cPoints 0..3); C839 (#354): only if they really are */
    static const uint32_t off[4] = { 0x88u, 0x98u, 0xA8u, 0xB8u };
    static double q[4][2], qx, qz;
    static int qok = -1;
    if (qok < 0) {                                       /* Driver 1's local corner table (0x80086698: +-185, -80, +-520) */
        qx = qz = 0;
        for (int k = 0; k < 4; k++) {
            q[k][0] = (double)(int16_t)psx_mod_read_half(0x80086698u + 8u * (uint32_t)k);
            q[k][1] = (double)(int16_t)psx_mod_read_half(0x80086698u + 8u * (uint32_t)k + 4u);
            qx += q[k][0] / 4; qz += q[k][1] / 4;
        }
        qok = fabs(q[0][0] - qx) > 50 && fabs(q[0][1] - qz) > 50;
        if (!qok) {
            static const double dq[4][2] = { { 185, 520 }, { -185, 520 }, { 185, -520 }, { -185, -520 } };
            memcpy(q, dq, sizeof q); qx = qz = 0; qok = 1;
        }
    }
    double px[4], pz[4], cx = 0, cz = 0;
    for (int k = 0; k < 4; k++) {
        px[k] = (double)(int32_t)psx_mod_read_word(car + off[k]); pz[k] = (double)(int32_t)psx_mod_read_word(car + off[k] + 8u);
        cx += px[k] / 4; cz += pz[k] / 4;
    }
    double ax = (px[0] + px[1]) / 2 - cx, az = (pz[0] + pz[1]) / 2 - cz, bx = (px[0] + px[2]) / 2 - cx, bz = (pz[0] + pz[2]) / 2 - cz;
    double lax = (q[0][0] + q[1][0]) / 2 - qx, laz = (q[0][1] + q[1][1]) / 2 - qz, lbx = (q[0][0] + q[2][0]) / 2 - qx, lbz = (q[0][1] + q[2][1]) / 2 - qz;
    double det = lax * lbz - lbx * laz;
    if (fabs(det) < 1.0 || !(hypot(ax, az) < 5000 && hypot(bx, bz) < 5000)) return 0;
    double A00 = (ax * lbz - bx * laz) / det, A01 = (bx * lax - ax * lbx) / det;   /* local (x, z) -> ground (x, z) */
    double A10 = (az * lbz - bz * laz) / det, A11 = (bz * lax - az * lbx) / det;
    for (int k = 0; k < 4; k++) {
        double tx = (q[k][0] > qx ? r[1] : r[0]) - qx, tz = (q[k][1] > qz ? r[3] : r[2]) - qz;
        double dx = cx + A00 * tx + A01 * tz - px[k], dz = cz + A10 * tx + A11 * tz - pz[k];
        if (dx > 3000) dx = 3000; if (dx < -3000) dx = -3000; if (dz > 3000) dz = 3000; if (dz < -3000) dz = -3000;
        d[2 * k] = (int16_t)lround(dx); d[2 * k + 1] = (int16_t)lround(dz);
    }
    return 1;
}
/* C362: DrawCar's entry (before FUN_8002ADEC draws the shadow) = the corners of THIS frame: the vblank's offsets were a frame
 * old (a tumbling car's quad jittered: runner c250_shadow width spikes); the vblank pass stays for the first frame / no hook */
static uint32_t s_c362_vb, s_c362_dc;                  /* vblank count, the vblank of the last DrawCar-entry write */
static void c362_drawcar(uint32_t car) {
    if (!c362_on() || car < 0x8009B0A4u || car >= 0x8009B0A4u + 25u * 0x18Cu || (car - 0x8009B0A4u) % 0x18Cu) return;
    uint32_t ci = (car - 0x8009B0A4u) / 0x18Cu;
    const int16_t* r = c627_rect(ci, c362_rect_car(ci));   /* #204 C627 GIANT: x 1.5 for the own car */
    int16_t d[8];
    if (!r || !c362_place(car, r, d)) return;
    for (int k = 0; k < 4; k++)
        psx_mod_write_word(0x80093480u + 16u * ci + 4u * (uint32_t)k, (uint32_t)(uint16_t)d[2 * k] | ((uint32_t)(uint16_t)d[2 * k + 1] << 16));
    s_c362_dc = s_c362_vb;
}
static void player_shadow(int t) {
    static int had, en = -1;
    if (en < 0) { const char* e = getenv("CHI_C138_SHADOW"); en = !(e && *e == '0'); }
    const int32_t* q = s_pps[t];
    int16_t d[8] = {0};
    int use = 0;
    int pm = c280_on() && psx_mod_game_started() ? chi_c204_player_model() : 0;
    const int16_t* c362r = c362_on() ? c627_rect(0u, c362_rect_car(0u)) : NULL;   /* #204 C627 GIANT: x 1.5 */
    if (c362r) {
        if (s_c362_vb - s_c362_dc < 10u) { had = 1; return; }   /* DrawCar's entry writes it (this frame's corners) */
        use = c362_place(0x8009B0A4u, c362r, d);
    } else if (pm) {
        double hl = 0, hw = 0;
        if (en && pm == 5 && chicago_active() && sps_size(t, &hl, &hw))
            use = shadow_stretch(0x8009B0A4u, hl, hw, d);
    } else if (en && (chicago_active() || d1pack_now()) && psx_mod_game_started() && s_pps_n[t] >= 2u + 12u && q[0] == 0x31535050) {
        uint32_t ch = psx_mod_read_word(0x8009683Cu) & 3u;
        if ((int32_t)ch < q[1] && 2u + 12u * ch + 12u <= s_pps_n[t]) {
            const int32_t* e = q + 2 + 12 * ch;
            int32_t x0 = e[1], x1 = e[1], z0 = e[2], z1 = e[2];
            for (int c = 1; c < 4; c++) {
                if (e[1 + 2 * c] < x0) x0 = e[1 + 2 * c]; if (e[1 + 2 * c] > x1) x1 = e[1 + 2 * c];
                if (e[2 + 2 * c] < z0) z0 = e[2 + 2 * c]; if (e[2 + 2 * c] > z1) z1 = e[2 + 2 * c];
            }
            double hl = (z1 - z0) / 2.0 * c627_k(0u) / 1000.0, hw = (x1 - x0) / 2.0 * c627_k(0u) / 1000.0;   /* #204 C627 GIANT */
            use = hl > 0 && hw > 0 && shadow_stretch(0x8009B0A4u, hl, hw, d);
        }
    }
    if (!use && !pm && c627_k(0u) != 1000)              /* #204 C627 GIANT: Driver 1's own quad (520 / 185) x 1.5 */
        use = shadow_stretch(0x8009B0A4u, 780.0, 277.5, d);
    if (!use && !had) return;
    if (!use) memset(d, 0, sizeof d);
    for (int k = 0; k < 4; k++)
        psx_mod_write_word(0x80093480u + 4u * (uint32_t)k, (uint32_t)(uint16_t)d[2 * k] | ((uint32_t)(uint16_t)d[2 * k + 1] << 16));
    had = use;
}
/* C362 / C363 test aid (inert without env; runner c363_show): CHI_C363_SHOW=<file>. While the file exists, each line
 * "car x z dir [steer]" (Driver 1 world units, dir 0..4095) holds that AI car there as a parked Driver 1 car (record state 1,
 * road -1): x / z, the x16 copies and the yaw-only quaternion every vblank, horizontal velocity / spin 0, y left to the
 * physics (it settles on its wheels); steer -> car +0xF4 (the front wheel angle DrawCarWheels draws). */
static int32_t c285_rest_y(uint32_t model, int32_t x, int32_t z, int32_t vy2);
static void c363_show_vblank(void) {
    static int32_t placed[25][2];
    static const char* path = (const char*)-1;
    if (path == (const char*)-1) path = getenv("CHI_C363_SHOW");
    if (!path || !*path || !psx_mod_game_started()) return;
    FILE* g = fopen(path, "r");
    if (!g) return;
    char line[128];
    while (fgets(line, sizeof line, g)) {
        int ci, x, z, dir, steer = 0x7FFFFFFF;
        if (sscanf(line, "%d %d %d %d %d", &ci, &x, &z, &dir, &steer) < 4 || ci < 1 || ci > 24) continue;
        uint32_t rec = 0x80098950u + 0x50u * (uint32_t)(ci - 1), car = 0x8009B0A4u + 0x18Cu * (uint32_t)ci;
        if (psx_mod_read_byte(rec + 1u) == 0u) continue;
        psx_mod_write_byte(rec + 1u, 1u); psx_mod_write_word(rec + 0x28u, 0xFFFFFFFFu);
        if (placed[ci][0] != x || placed[ci][1] != z) {   /* a new spot: drop it from 40 above its rest height (C285 rule) */
            int32_t cy = (int32_t)psx_mod_read_word(car + 0x1Cu);
            int32_t ry = c285_rest_y(psx_mod_read_byte(rec + 0x10u), x, z, (int32_t)lround(-cy / 1.32));
            if (ry != INT32_MIN) {
                psx_mod_write_word(car + 0x1Cu, (uint32_t)(ry - 40)); psx_mod_write_word(car + 0x28u, (uint32_t)((ry - 40) << 4));
                psx_mod_write_word(car + 0xCCu, (uint32_t)(ry - 40)); psx_mod_write_word(car + 0x44u, 0u);
            }
            placed[ci][0] = x; placed[ci][1] = z;
        }
        int32_t p[2] = { x, z };
        for (uint32_t a = 0; a < 2u; a++) {
            psx_mod_write_word(car + 0x18u + 8u * a, (uint32_t)p[a]);
            psx_mod_write_word(car + 0x24u + 8u * a, (uint32_t)(p[a] << 4));
            psx_mod_write_word(car + 0xC8u + 8u * a, (uint32_t)p[a]);
        }
        psx_mod_write_word(car + 0x40u, 0u); psx_mod_write_word(car + 0x48u, 0u);
        for (uint32_t o = 0x4Cu; o < 0x58u; o += 4u) psx_mod_write_word(car + o, 0u);
        double h = (dir & 4095) * (3.14159265358979 / 4096.0);
        int32_t qv[4] = { 0, (int32_t)lround(4096.0 * sin(h)), 0, (int32_t)lround(4096.0 * cos(h)) };
        for (int i = 0; i < 4; i++) psx_mod_write_word(car + 0x30u + 4u * (uint32_t)i, (uint32_t)qv[i]);
        for (uint32_t o = 0xF0u; o <= 0x100u; o += 4u) if (o != 0xF4u && o != 0xF8u) psx_mod_write_word(car + o, 0u);
        if (steer != 0x7FFFFFFF) psx_mod_write_word(car + 0xF4u, (uint32_t)steer);
    }
    fclose(g);
}
static void shadow_vblank(void) {
    static uint8_t had[25];
    s_c362_vb++;
    c363_show_vblank();
    player_shadow(s_chi_night ? 1 : 0);
    int t = s_chi_night ? 1 : 0;
    const int32_t* q = s_sps[t];
    int ok = chicago_active() && psx_mod_game_started() && s_spc_cur && s_sps_n[t] >= 2u && q[0] == 0x31535053;
    double hl = 0, hw = 0;
    if (ok) {
        ok = 0;
        for (int32_t k = 0; k < q[1] && 2u + 9u * (uint32_t)k + 8u < s_sps_n[t]; k++) {
            const int32_t* e = q + 2 + 9 * k;
            if ((uint32_t)e[0] != s_spc_cur) continue;
            int32_t x0 = e[1], x1 = e[1], z0 = e[2], z1 = e[2];
            for (int c = 1; c < 4; c++) {
                if (e[1 + 2 * c] < x0) x0 = e[1 + 2 * c]; if (e[1 + 2 * c] > x1) x1 = e[1 + 2 * c];
                if (e[2 + 2 * c] < z0) z0 = e[2 + 2 * c]; if (e[2 + 2 * c] > z1) z1 = e[2 + 2 * c];
            }
            hl = (z1 - z0) / 2.0; hw = (x1 - x0) / 2.0; ok = hl > 0 && hw > 0;
            break;
        }
    }
    for (uint32_t ci = 1; ci < 25u; ci++) {
        uint32_t rec = 0x80098950u + 0x50u * (ci - 1u), car = 0x8009B0A4u + 0x18Cu * ci, shd = 0x80093480u + 16u * ci;
        int16_t d[8] = {0};
        int use = ok && psx_mod_read_byte(rec + 1u) != 0u && psx_mod_read_byte(rec + 0x10u) == 5u;
        const int16_t* c362r = c362_on() ? c627_rect(ci, c362_rect_car(ci)) : NULL;   /* C362: every car its Driver 2 model's quad (#204: giant own car x 1.5) */
        if (c362r && s_c362_vb - s_c362_dc < 10u) { had[ci] = 1; continue; }   /* written at DrawCar's entry */
        if (c362r) { use = c362_place(car, c362r, d); if (!use) memset(d, 0, sizeof d); }
        else if (use && !shadow_stretch(car, hl, hw, d)) { use = 0; memset(d, 0, sizeof d); }
        else if (!use && c627_k(ci) != 1000) use = shadow_stretch(car, 780.0, 277.5, d);   /* #204 C627 GIANT: the parked own car */
        if (!use && !had[ci]) continue;
        for (int k = 0; k < 4; k++)
            psx_mod_write_word(shd + 4u * (uint32_t)k, (uint32_t)(uint16_t)d[2 * k] | ((uint32_t)(uint16_t)d[2 * k + 1] << 16));
        had[ci] = (uint8_t)use;
    }
}

/* C313 (Infrastructure #101, user probe 46 review: 'the shadow of the cars ... doesn't fully or properly render in ... the
 * shadow doesn't hide under the ground', every Driver 2 map): Driver 1's car shadow (FUN_8002ADEC) is ONE PolyFT4 sorted at
 * its FARTHEST corner (OT slot = max SZ >> 3). Driver 1's own ground tiles sit far behind every object (road +0x280 / +0x180
 * slots), so nothing under the car ever beats that slot. In the Driver 2 maps C255 puts the tiles near their real depth
 * (road +0xA5 / +0x65, other +0x85 / +0x45, near band +0x32: Driver 2's tile.c rule, needed for the bridges) and Driver 2's
 * big ground quads / ramps / decks / kerbs reach far toward the camera: every tile piece whose centre is nearer than the
 * shadow's far corner minus its bias is drawn AFTER the shadow and paints over its near half (GPU frame, Chicago slope_ref:
 * 81 % of the shadow's pixels painted by later prims, 2 ramp-tile pieces alone 23 %; Miami start: only the car's own body /
 * wheels). Driver 2 (REDRIVER2 shadow.c PlaceShadowForCar, tile.c drawMesh) draws the shadow as a mesh whose pieces each
 * sort at their own depth (+20 slots vs the tiles' +133). Driver 1 has the same idea for its San Francisco hills: the branch
 * at 0x8002B058 (city 1 / 5 and a corner y flag) splits the quad into 8 screen pieces (FUN_8002A808), each sorted at its own
 * interpolated corner depth - 20. In a Driver 2 map that branch is taken for every car: the two branch words become nops
 * (their delay slots 'lui a1, 0xff' still run, as the plain path needs). Same corners / SHD stretch / C113 near guard /
 * CARSHAD texture; 8 x 40 B primitive buffer per drawn shadow (as Driver 1 in SF). Classic Driver 1 cities untouched.
 * CHI_C313 runtime, default ON (=0 off). Host-only (M8: guest = the same two words from a level-load flag, or an exe group). */
static int c313_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C313"); v = !(e && *e == '0'); }   /* default ON (#101 tests + gates 10.11.) */
    return v;
}
static int c313_ab_off(void) {                     /* test aid CHI_C313_ABFILE: while that file exists = Driver 1's path */
    static const char* f = (const char*)1;
    static int n, st;
    if (f == (const char*)1) f = getenv("CHI_C313_ABFILE");
    if (!f || !*f) return 0;
    if ((n++ & 7) == 0) { FILE* g = fopen(f, "rb"); st = g != NULL; if (g) fclose(g); }
    return st;
}
static void c313_vblank(void) {
    static const uint32_t A1 = 0x8002B064u, W1 = 0x1462004Fu;   /* bne v1, v0, 0x8002B1A4 (city != 5) */
    static const uint32_t A2 = 0x8002B090u, W2 = 0x10400044u;   /* beqz v0, 0x8002B1A4 (no corner flag) */
    static int was;
    int want = c313_on() && psx_mod_game_started() && chicago_active() && !c313_ab_off();
    if (!want && !was) return;
    uint32_t w1 = psx_mod_read_word(A1), w2 = psx_mod_read_word(A2);
    if ((w1 != W1 && w1 != 0u) || (w2 != W2 && w2 != 0u)) { was = 0; return; }   /* another exe: hands off */
    if (w1 != (want ? 0u : W1)) psx_mod_write_code_word(A1, want ? 0u : W1);
    if (w2 != (want ? 0u : W2)) psx_mod_write_code_word(A2, want ? 0u : W2);
    was = want;
}

/* C320 (Infrastructure #101, user probe 46 review: 'light reflections of cars in driver 2 look chopped: rectangular squares with
 * different brightness, on almost every car ... make every car consistent'): the env pass (C273R / C273T sky reflection,
 * FUN_8003DF94 additive FT3 before each body polygon) takes its strength per POLYGON INDEX from the bytes 0x800BC7AC[256],
 * which Driver 1 builds once per level (FUN_8004C1C8): 14 everywhere, 23 for the 36 indices of the list 0x8008A910 = the
 * polygons of ITS player car (chrome / glass). On any other model (Driver 2 cars in the Driver 2 maps, Driver 2 packs,
 * taken cars) those 36 indices are arbitrary body triangles: patches 64 % brighter than their neighbours (GPU frame, Chicago
 * own car: 55 env FT3s at 14, 15 at 23 scattered over the trunk / roof). Driver 2 has no env map; its body light is smooth
 * (cars.c plotCarPolyGT3, per-vertex). So for those models every byte = 14 (Driver 1's own base strength, one even sheen);
 * Driver 1's table (rebuilt from the exe list exactly as FUN_8004C1C8 does) whenever the map's own Driver 1 car or a Driver 1
 * pack drives (classic untouched). CHI_C320 runtime, default ON (=0 off). Host-only (M8: guest = a 64-word fill at the same moments). */
static int c320_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C320"); v = !(e && *e == '0'); }   /* default ON (#101 tests + gates 10.11.) */
    return v;
}
/* C472 (Infrastructure #165, user 16.11.: keep the shine on every car, but no dim patches / blocky facets): three parts, all
 * behind CHI_C472 (runtime, default OFF; test aid CHI_C472_ABFILE=path: acts only while that file exists).
 * (1) C320's even strength also for EVERY pack in a Driver 1 map (C320 kept Driver 1's table for Driver 1 packs): the table's 36
 *     x 23 polygon indices belong to the map's own player car; on a pack model (user snap 194940: d1_ny_m01 in LA, table 14 x 220 +
 *     23 x 36 in its RAM) they are arbitrary body triangles = the 'inconsistent blocks' (env pass alone: 64 % brighter triangles).
 * (2) C273R's sky UV scroll without the wrap jump: u = (4096 - nx) >> 8 + (x >> 8 & 31) jumps 31 texels across the panorama
 *     piece every 8192 units of x (the piece is not tileable, unlike Driver 1's BIGSKY); now a triangle wave of x >> 8 (period
 *     64: 0..31..0), same range, continuous (4 code words in FUN_8003BA7C, see k_c472).
 * (3) In the C364 drawer (Driver 2 lighting by day) the env prim is gouraud (POLY_GT3 / GT4 additive) with a per-vertex
 *     strength that falls where Driver 2's vertex light is already high (c364_look.c c472_envcol): the additive sky no longer
 *     pushes the lit triangles into white clipping = flat polygon-shaped plateaus with hard edges ('brighter patches').
 * Driver 1 classic (the map's own car, no pack) untouched. M8: (1) guest = C320's 64-word fill, (2) 4 exe words (guest-native),
 * (3) host drawer like C364 itself (guest: GT env prims from a per-normal intensity table). */
/* C519 (#178, /code-review 18.11.): the A/B test-aid file was opened on EVERY call (per vblank and per car draw in the C364
 * drawer); now once per vblank (s_vbl_n), cached. Without CHI_C472_ABFILE nothing changes. */
static int ab_file_vbl(const char* path, uint32_t* vbl, int* st) {   /* 1 while path exists, checked once per vblank */
    if (*st < 0 || *vbl != s_vbl_n) { FILE* f = fopen(path, "rb"); *st = f != NULL; if (f) fclose(f); *vbl = s_vbl_n; }
    return *st;
}
static int c472_on(void) {
    static int v = -1, ab_st = -1;
    static const char* ab;
    static uint32_t ab_vbl;
    if (v < 0) { const char* e = getenv("CHI_C472"); v = e && *e && *e != '0'; ab = getenv("CHI_C472_ABFILE"); }
    if (!v) return 0;
    if (ab && *ab) return ab_file_vbl(ab, &ab_vbl, &ab_st);
    return 1;
}
static void c320_vblank(void) {
    static int was;
    int want = c320_on() && psx_mod_game_started() &&
               (chicago_active() || (pack_active() && (pack_game() == 2 || c472_on())) || chi_c204_player_model() != 0);
    if (!want && !was) return;
    uint8_t t[256];
    memset(t, 14, sizeof t);
    if (!want) {                                     /* Driver 1's table: FUN_8004C1C8's list (value, idx.., -2 value, .., -1) */
        int16_t v = (int16_t)psx_mod_read_half(0x8008A910u);
        for (uint32_t a = 0x8008A912u, k = 0; k < 600u; k++, a += 2u) {
            int16_t i = (int16_t)psx_mod_read_half(a);
            if (i == -1) break;
            if (i == -2) { a += 2u; v = (int16_t)psx_mod_read_half(a); continue; }
            if (i >= 0 && i < 256) t[i] = (uint8_t)v;
        }
    }
    for (uint32_t k = 0; k < 64u; k++) {
        uint32_t w = (uint32_t)t[4 * k] | (uint32_t)t[4 * k + 1] << 8 | (uint32_t)t[4 * k + 2] << 16 | (uint32_t)t[4 * k + 3] << 24;
        if (psx_mod_read_word(0x800BC7ACu + 4u * k) != w) psx_mod_write_word(0x800BC7ACu + 4u * k, w);
    }
    was = want;
}


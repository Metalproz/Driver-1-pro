/* C268 #87 (Infrastructure #87): Driver 2's multicar events = M7's LORRY trucks (#included by u2_plugin.c after the state /
 * coordinate helpers; runs only with CHI_U2_BRIDGES=1 = Driver 2's M7 mission events, CHI_U2_TRUCKS=0 = trucks off).
 *
 * Driver 2 (REDRIVER2 event.c): SetUpEvents (Chicago) reserves 7 events for "Caine's compound trucks": flags 0x680, model
 * LORRY (FindModelIdxWithName), radius 0. MRCommand MultiCarEvent(target) -> MultiCarEvent(): for each MULTICAR_DATA of
 * the target (int x, z; u_char palette, model; short rot; x == 0x80000000 ends, max 5) the next event gets position
 * (x, -312, z) and rotation rot and goes into the visibility lists. Drawn as static models; they collide because
 * CheckScenaryCollisions also runs over EventCop[] (event.c: cop->pos = position, cop->yang = rotation >> 6, cop->type =
 * model). M7 calls MultiCarEvent(10) (2 trucks across bridge 5's north end) and (11) (5 trucks on the compound's east
 * road) at its start; they stay for the whole mission.
 *
 * Ours (Driver 1 engine, our Chicago = D2 x 1.32 through the d2sf transform):
 * - state: U2State.mc_n / mc[7][3] (D2 x, z, rotation) = guest memory (rewind / Quick Replay / save states restore it);
 * - collision: Driver 1 has the same EventCop list - the event stepper FUN_80032088 (main loop 0x800230FC) resets the count
 *   0x800971D0 and appends a 16-byte cell object per event (0x800A7ABC + 16 n: x, y, z, pad, yang, model index);
 *   CheckScenaryCollisions 0x8004AD94 loops the cell objects + these. GlobalTimeStep (0x800233C4, after the stepper) and
 *   FUN_8004C15C (0x800233E4) run every car / camera scenery test of the frame, so the trucks are appended at
 *   GlobalTimeStep's entry (u2_frame_entry) after the stepper's own; room for 8 entries (0x800A7ABC..0x800A7B3B);
 * - drawing: C240's extra event records (c240_events.c c240_extra_set: Driver 1's DrawEvents FUN_80031AE0 like the El
 *   trains), model = Driver 1's model table entry 1196 (LORRY keeps D2's id). LORRY is area-spooled in our levels
 *   (runner u2_trucks: loaded at both truck sites, a dummy in Caine's yard): a frame whose entry is not a 144-vertex model
 *   with a collision block shows and collides nothing (never an invisible wall).
 * PS1 path (M8): the same EventCop words + a 0x3C event record per truck from the mipsel core; nothing host-only but the
 * hook plumbing. */
#define U2_LORRY 1196u
#define U2_EVCOP_N 0x800971D0u
#define U2_EVCOP 0x800A7ABCu
static int u2_trucks_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_U2_TRUCKS"); v = u2_bridges_on() && !(e && *e == '0'); }
    return v;
}
/* MRCommand MultiCarEvent(target): append the target's trucks (event.c MultiCarEvent) */
static void u2_multicar(int ti) {
    if (!u2_trucks_on() || ti < 0 || ti >= U2_MAX_TARGETS) return;
    int32_t* t = u2_tgt(&s_u2, ti);
    if (t[T_TYPE] != TGT_MULTICAR) return;
    const uint8_t* b = (const uint8_t*)(t + 1);
    for (int k = 0; k < 5 && s_u2.mc_n < 7; k++) {
        int32_t x = (int32_t)le32(b + 12 * k), z = (int32_t)le32(b + 12 * k + 4);
        if ((uint32_t)x == 0x80000000u) break;
        int32_t rot = (int16_t)(b[12 * k + 10] | b[12 * k + 11] << 8);
        s_u2.mc[s_u2.mc_n][0] = x; s_u2.mc[s_u2.mc_n][1] = z; s_u2.mc[s_u2.mc_n][2] = rot & 4095;
        s_u2.mc_n++;
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d MultiCarEvent %d: truck %d at D2 (%d, %d) rot %d\n", (int)s_u2.frame, ti,
                              (int)s_u2.mc_n - 1, (int)x, (int)z, (int)(rot & 4095));
    }
}
static uint32_t u2_lorry_model(void) {                  /* Driver 1's model 1196 when it is LORRY (144 vertices, collision) */
    uint32_t m = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * U2_LORRY), a = m & 0x1FFFFFFFu;
    if (a < 0x10000u || a >= 0x200000u || !c999_real(U2_LORRY, m)) return 0;
    if (psx_mod_read_half(m + 0xCu) != 144u || !psx_mod_read_word(m + 0x20u)) return 0;
    return m;
}
/* C792 (Infrastructure #311, 03.12., user probe 70 snap 20261203-234914 'the train is supposed to be way longer' + 'the hitboxes are
 * there, the model is missing'): this frame cleared C240 extra records 0..7 every U2 mission frame in EVERY city (n = 0 outside
 * Chicago), after u2_events2.c u2e2_records had set them (u2e2_after runs earlier in the same frame) -> Las Vegas M22's train drew
 * only record 8 (the 9th carriage) while all 9 carriages kept their EventCop collision (u2e2_train_cop), and C512's parked
 * carriages (records 0 / 1) vanished in every Vegas mission (still colliding). Same clash as C531 / C615 (bombs, helicopter).
 * CHI_C792=1 (runtime, default OFF): the trucks clear only the records they set themselves (a bit per slot, as C615). PS1 path: the
 * same mask as one guest word (no host-only part). */
static uint32_t s_c792_own;
static int c792_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C792"); v = e && *e == '1'; } return v; }
/* GlobalTimeStep entry (after the mission frame): the trucks into the EventCop list + C240's draw records */
static void u2_trucks_frame(void) {
    if (!u2_trucks_on()) return;
    int n = (s_u2_run && s_u2.magic == U2_MAGIC && u2_hdr(&s_u2)[H_CITY] == 0) ? s_u2.mc_n : 0;
    uint32_t mdl = n ? u2_lorry_model() : 0;
    static uint32_t last_mdl = 1; static int last_n = -1;
    if (u2_log() && (mdl != last_mdl || n != last_n)) {
        fprintf(stdout, "driver.chicago: U2 trucks %d, LORRY model %08x%s\n", n, (unsigned)mdl, n && !mdl ? " (not loaded here: none shown)" : "");
        last_mdl = mdl; last_n = n;
    }
    uint32_t cnt = psx_mod_read_word(U2_EVCOP_N);
    for (int k = 0; k < 8; k++) {
        if (k >= n || !mdl) {
            if (!c792_on() || (s_c792_own & (1u << k))) c240_extra_set(k, 0u, 0, 0, 0, 0, 0u);   /* C792: only its own records */
            s_c792_own &= ~(1u << k);
            continue;
        }
        s_c792_own |= 1u << k;
        int32_t x = u2_to_d1(s_u2.mc[k][0], 0), z = u2_to_d1(s_u2.mc[k][1], 1), rot = s_u2.mc[k][2];
        int32_t y = (int32_t)(((int64_t)-312 * s_d2sf_scale) >> 16);         /* event.c: vy -312 (cell objects keep D2's sign) */
        /* C316 (#98, user: "trucks blocking the road ... face a different direction than they should"): Driver 1's DrawEvents
         * turns a record by RotMatrixY(+0x22 + 1024) (the El trains write D2 rot + 3072, c240_write_trains), Driver 2 draws the
         * multicar events with RotMatrixY(rotation): the records were a quarter turn off (the EventCop collision, yang =
         * rotation >> 6, was right). CHI_C316_ROT=0 = #87's rotation. */
        static int r316 = -1;
        if (r316 < 0) { const char* e = getenv("CHI_C316_ROT"); r316 = !(e && *e == '0'); }
        c240_extra_set(k, mdl, x, y, z, r316 ? (rot + 3072) & 4095 : rot, (uint16_t)U2_LORRY);
        if (cnt < 8u) {
            uint32_t e = U2_EVCOP + 16u * cnt;
            psx_mod_write_word(e, (uint32_t)x); psx_mod_write_word(e + 4u, (uint32_t)y); psx_mod_write_word(e + 8u, (uint32_t)z);
            psx_mod_write_word(e + 12u, (uint32_t)((rot >> 6) & 63) << 8 | (uint32_t)U2_LORRY << 16);   /* pad 0, yang, type */
            cnt++;
        }
    }
    if (n && mdl) psx_mod_write_word(U2_EVCOP_N, cnt);
}
/* C316 (Infrastructure #98, user probe 46: "a truck glitches out in the background - also bugged during free ride"): Driver 2's
 * one LORRY placement (D2 (-267466, 0, 247134), yang 32, Caine's yard) sits only in sub-list level 100, which Driver 2 never
 * draws or collides in play (cell.c GetFirstPackedCop level -1 stops at the first 0x4000 header): it only puts LORRY into the
 * area's model list so FindModelIdxWithName("LORRY") finds a loaded model for the multicar trucks. Our levels keep it in the
 * default lists (d2cells.extract flattens the sub-lists, CHI_C234_LEVEL100 keeps LORRY on purpose): it stood half-sunk
 * (y 0 = wheels 313 below the road) beside M7's T11 truck 4, and in free ride. The model must stay spooled, so the placement
 * is moved off the map (x + 2,000,000) whenever its region is loaded: neither drawn nor collided, the model still loads.
 * Runs in Chicago with or without a mission (c129_timestep_entry). CHI_C316_DUMMY=0 = off. PS1-native (one guest word). */
static uint32_t u2e2_find_obj(uint32_t id, int32_t x, int32_t z);   /* u2_events2.c */
static int32_t u2e2_rd(uint32_t a);
static int c658_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C658"); v = e && *e == '1'; } return v; }
/* C658 (#222): cull_objects 0x8002C5F0 entry (c235_draw_entry, after C240's event records): the LORRY level-100 placement
 * (a cell object: a0 inside the cell-object array 0x80097108, model 1196 at the yard) gets radius a1 = -2^31, so the
 * three plane tests fail and it is culled - covers a frame where a region unpack re-listed it before the next unlink.
 * Host-only hook (M8: a guest compare in cull_objects, or the converter listing LORRY in the area's spool model list
 * without a placement). */
static int c658_cull(struct CPUState* cpu) {
    if (!c658_on() || c240_city() != 0) return 0;
    uint32_t ob = cpu->gpr[4], objs = psx_mod_read_word(0x80097108u);
    uint32_t d = (ob & 0x1FFFFFFFu) - (objs & 0x1FFFFFFFu);
    if ((objs & 0x1FFFFFFFu) < 0x10000u || d >= 0x100000u || (d & 15u) || (psx_mod_read_word(ob + 12u) >> 16) != U2_LORRY) return 0;
    int32_t x = u2_to_d1(-267466, 0), z = u2_to_d1(247134, 1);
    if (labs(u2e2_rd(ob) - x) >= 1500 || labs(u2e2_rd(ob + 8u) - z) >= 1500) return 0;
    cpu->gpr[5] = 0x80000000u;
    return 1;
}
static void u2_lorry_dummy_frame(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C316_DUMMY"); on = !(e && *e == '0'); }
    if (!on || c240_city() != 0) return;
    int32_t x = u2_to_d1(-267466, 0), z = u2_to_d1(247134, 1);
    /* C658 (Infrastructure #222 25.11., user probe 60 'models at the screen corners near Caine's compound, the bridges?'): NOT
     * the bridges. C438's sunk placement (y 30000) is still DRAWN: Driver 1's object cull (cull_objects 0x8002C5F0) has no
     * top / bottom plane, so world_renderer 0x800307FC draws it below the screen, and LORRY has 144 vertices: indices 132..143
     * land past the 1 KB scratchpad point cache (C545 class 1; the recomp reads 0 there) = screen (0, 0) -> thin triangles
     * from the off-screen truck to the TOP-LEFT CORNER (the 'beam' of snaps 193711 / 193722 / 193903, GPU frames: object-batch
     * PolyFT3 with a (0, 0) corner, other corners at y 416..465 = the truck 30000 under the yard). Before C438 the x + 2,000,000
     * wrap showed the same spikes from the trailer at D1 ~(-161411, 239118) (C427's 'white triangles with LORRY's UVs', C593).
     * Driver 2 never draws or collides a level-100 object (REDRIVER2 cell.c GetFirstPackedCop: level -1 stops at the first
     * 0x4000 header). CHI_C658=1 (runtime, default OFF): the placement's listings in the 3 x 3 cells around it are unlinked
     * every frame (C244's way): neither the cell draw loop nor CheckScenaryCollisions sees it; the model table entry is
     * untouched, so LORRY stays spooled for M7's trucks (event-drawn, C545E). PS1-native (guest list writes, a short walk).
     * A region unpack (ControlMap, after GlobalTimeStep) re-lists it before the next unlink: c658_cull (below) keeps it out
     * of that frame's draw too. */
    if (c658_on()) {
        uint32_t heads = psx_mod_read_word(0x800970E0u), lst = psx_mod_read_word(0x800970D4u), objs = psx_mod_read_word(0x80097108u);
        if ((heads & 0x1FFFFFFFu) < 0x10000u || (lst & 0x1FFFFFFFu) < 0x10000u || (objs & 0x1FFFFFFFu) < 0x10000u) return;
        int n = 0;
        for (int dx = -1; dx <= 1; dx++) for (int dz = -1; dz <= 1; dz++) {
            int q, ld; int32_t reg, c = u2e2_cell_of(x + 3000 * dx, z + 3000 * dz, &q, &reg, &ld);
            if (c < 0 || !ld) continue;
            uint32_t k = psx_mod_read_half(heads + 2u * (uint32_t)c);
            for (int g = 0; k != 0xFFFFu && g < 0x400; g++) {
                uint32_t nx = psx_mod_read_half(lst + 4u * k + 2u), o = objs + 16u * psx_mod_read_half(lst + 4u * k);
                if ((psx_mod_read_word(o + 12u) >> 16) == U2_LORRY && labs(u2e2_rd(o) - x) < 1500 && labs(u2e2_rd(o + 8u) - z) < 1500) {
                    u2e2_unlink(c, k); n++;
                }
                k = nx;
            }
        }
        if (n && u2_log()) fprintf(stdout, "driver.chicago: C658 f%d LORRY level-100 placement: %d listing(s) unlinked (Driver 2 never draws it)\n",
                                   (int)psx_mod_read_word(0x800970D8u), n);
        return;
    }
    uint32_t ob = u2e2_find_obj(U2_LORRY, x, z);
    if (!ob) return;
    /* C438 (Infrastructure #143 14.11., user probe 52 snap 214214: 'this truck renders here although it isn't supposed to
     * be'): Driver 1 draws a cell object from a 16-bit object-to-camera vector (world_renderer gte_ldsv), so x + 2,000,000
     * wrapped to x + 33920 (2,000,000 mod 65536): the trailer stood across the Goose Island bridge approach at D1 about
     * (-161411, 239118). CHI_C438=1: the placement stays at its x / z and goes 30000 under the road instead (absolute y,
     * idempotent; C235's way for the bridge GATEs): out of every view, and CheckScenaryCollisions' |car y + obj y + box y|
     * test never meets it. The model still spools for the multicar trucks. Default OFF until the window. */
    static int c438 = -1;
    if (c438 < 0) { const char* e = getenv("CHI_C438"); c438 = e && *e == '1'; }
    if (c438) { if (u2e2_rd(ob + 4u) != 30000) psx_mod_write_word(ob + 4u, 30000u); return; }
    psx_mod_write_word(ob, (uint32_t)(u2e2_rd(ob) + 2000000));
    if (u2_log()) fprintf(stdout, "driver.chicago: C316 LORRY placement at D1 (%d, %d) moved off the map (Driver 2 never shows it)\n", (int)x, (int)z);
}

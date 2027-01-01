/* driver_chicago_15_peds_frame_register.c: part 15 of 15 of driver_chicago.c (C897).
 * #included by driver_chicago.c in this order, not compiled alone; it uses the statics of the parts before it.
 * Holds:
 *   - pedestrians on Driver 2's pavements (C274, C479, C786)
 *   - C129's spawn picker and its game-frame step, stream chases (C436), level-change resets (C419)
 *   - the feature files that need everything above (Driver 2 missions u2, demos C309, menus C857 / C869 / C873, lights C335 ...)
 *   - PSX_MOD_CONSTRUCTOR(driver_chicago_register): every hook and vblank registration
 ==== C897 end of the part header ==== */
/* C129 phase 3 spawns: entry of Driver 1's spawn picker FUN_80016B24 (dispatcher, once per free slot). Its candidates are
 * Driver 1 road-map cells on a ring round the player (FUN_800143CC), which the Driver 2 cities' axis-only network leaves empty
 * along diagonals and curves. In a phase-3 city the picker gets ONE candidate instead: Driver 2's PingIn point (a parked-type
 * entry: road -1, Driver 1 spawns exactly there; the post-physics pass adopts the car, turns it to the lane direction and
 * gives it Driver 2's state), or none when 13 cars run (Driver 2's maxCivCars - 1) or PingIn finds nothing this time. While
 * the felony wants a cop (0x80096FF4) Driver 1 keeps its own candidates (its cop conversion needs a road spawn). Host-only
 * (M8: an exe cave at the picker's candidate read). */
/* ---- C274 (Infrastructure #82 09.11., user probe 45): pedestrians in the Driver 2 cities walk Driver 2's pavements --------
 * Driver 1's pedestrian code is the ancestor of Driver 2's (REDRIVER2 pedest.c): its walker (FUN_8005F3F8 = CivPedWalk: look
 * ahead, turn 128 a frame up to 32 times, snap to a quarter after 9 frames on pavement) asks IsPavement FUN_80060AD4 (x, z),
 * and its ping-in FUN_8005F0EC takes candidates FUN_800143CC wrote (0x80099720 x / z pairs, count 0x80096FD8). Driver 1's
 * rules come from its road map: 'pavement' = a cell without a road with a road cell 300 diagonally away, candidates = the
 * centres of road-less 1500-cells on the spawn ring, direction from the road map 1500 away. In the Driver 2 cities that map is
 * the converter's axis rectangles (d1roads), so peds were placed in blocks / water and walked through walls and into the sea.
 * Driver 2's rules, ported (CHI_C274, runtime, default ON since #82 tests, =0 off; Driver 2 cities only, Driver 1 cities untouched):
 * - IsPavement (pedest.c): GetSurfaceIndex == -20 (surface 12) && RoadInCell != 0, on Driver 2's surface at the ped's level.
 *   Guest-native lookup: FUN_80060AD4's first 15 words become a bitmap read (toroidal 1024 x 1024 bits, 128 D1 units a bit,
 *   in mod memory); the host keeps the 4096-unit tiles round the player filled from the C37 surface asset (17 x 17 tiles).
 * - CivPedWalk's look-ahead: 128 D2 units (Driver 1: 500) -> 169 D1 (code word 0x8005F4E4).
 * - PingInPedestrians: 50 tries a frame, angle += 81, distance Random2 % 128 + 1536 (D2), MapHeight within 512 of the player,
 *   IsPavement, no ped within 4000 (D2), at most MAX_PLACED_PEDS 15 -> the ONE candidate Driver 1's ping-in gets (fed at the
 *   spawn picker hook, after FUN_800143CC); a ped Driver 1 spawned elsewhere (picker not called) is removed again.
 * - SetupCivPedRouteData + CalcPedestrianDirection: the start direction from pavement 128 away (N / S / E / W).
 * - IsPavement(.., pPed) on water / sea (-26 / -23 / -32) sets flags 1 -> DestroyPedestrian; PingOutPed also removes a ped
 *   more than 512 (D2) above / below the player.
 * Host-only parts (M8 list): the tile fill from the surface asset (PS1: Driver 2's RoadMapDataRegions in RAM + the same
 * lookup in guest code), the candidate feed and the post-spawn fixes (PS1: a cave in FUN_8005F0EC). */
#define C274_PEDS   0x800BFA7Cu
#define C274_W      512u                         /* 512 x 512 bits x 128 = a 64k toroidal window (32 KB mod memory) */
static uint32_t s_c274_bm;                           /* guest address of the bitmap (mod memory) */
static uint8_t s_c274_pave[C274_W * C274_W / 8u];    /* host copy */
static int32_t s_c274_owner[16 * 16];                /* world tile key per toroidal slot (INT32_MIN = empty) */
static int s_c274_city = -9, s_c274_words;
static int32_t s_c274_level = INT32_MIN;              /* the player's ground level (D2 vy) the tiles were made for */
static uint32_t s_c274_fed_fc; static int32_t s_c274_fx, s_c274_fz;   /* the candidate fed this frame (D1) */
static uint8_t s_c274_live[20];
static uint32_t s_c274_spawned, s_c274_culled, s_c274_drowned, s_c274_out, s_c274_tiles, s_c274_feeds, s_c274_found;
static uint32_t s_c274_chairs, s_c274_nchairs;        /* C274 seats: guest list (D1 SEATED records), count */
/* C479 (Infrastructure #175, user probe 54: 'pedestrians sit on benches facing the wrong way'): every Driver 2 seat (LUMP_CHAIR 33,
 * all four cities: 1460 records, each exactly on its CHAIR_TASTIC / CHAIR1_TASTIC / BENCH_TASTIC / FENCE_TASTIC marker with
 * rotation = marker yang x 64, offline devtest/infra175/benchrel.py) is copied verbatim, but Driver 1's sitting pedestrian
 * (FUN_80060F54 add_seated, drawn by its ped drawer) faces the seat rotation + a constant quarter turn compared with Driver 2's
 * (pedest.c add_seated: dir.vy = rotation, position = the seat). CHI_C479=1 (runtime, default OFF): rotation + C479_ROT and
 * the seat position pre-shifted by Driver 1's 90-unit 'back' offset so the ped sits ON Driver 2's seat point.
 * CHI_C479_ROT=n overrides the offset (test aid). Package / converter unchanged. M8: the same two lines in a guest chair copy. */
static int32_t c479_rot(void) {
    static int32_t v = -2;
    if (v == -2) {
        const char* e = getenv("CHI_C479");
        const char* r = getenv("CHI_C479_ROT");
        v = e && *e == '1' ? (r && *r ? (int32_t)(atoi(r) & 4095) : 1024) : -1;
    }
    return v;
}
static int c274_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C274"); on = !(e && *e == '0'); }   /* default ON since #82's tests (09.11.) */
    return on;
}
static int c274_city(void) { return c274_on() && chicago_active() && s_d2sf && s_assets_city >= 0 && s_assets_city < 4; }
static const uint32_t c274_orig[15] = { 0x27bdffc8u, 0xafb20028u, 0x00809021u, 0xafb3002cu, 0x00a09821u, 0x3c02000au, 0x2442b0a4u,
                                        0xafbf0030u, 0xafb10024u, 0xafb00020u, 0x8c4300c8u, 0x8c4400ccu, 0x8c4500d0u, 0x8c4600d4u, 0xafa30010u };
#define C274_LOOK   0x8005F4E4u                      /* addiu s0, zero, 500: the walker's look-ahead */
static void c274_words(int on) {
    uint32_t w[15];
    if (on) {
        uint32_t bm = s_c274_bm;
        w[0] = 0x3C080000u | (bm >> 16);           /* lui   t0, hi */
        w[1] = 0x35080000u | (bm & 0xFFFFu);       /* ori   t0, t0, lo */
        w[2] = 0x000421C3u;                        /* sra   a0, a0, 7 */
        w[3] = 0x308401FFu;                        /* andi  a0, a0, 511 */
        w[4] = 0x000529C3u;                        /* sra   a1, a1, 7 */
        w[5] = 0x30A501FFu;                        /* andi  a1, a1, 511 */
        w[6] = 0x00052A40u;                        /* sll   a1, a1, 9 */
        w[7] = 0x00852025u;                        /* or    a0, a0, a1 */
        w[8] = 0x000448C2u;                        /* srl   t1, a0, 3 */
        w[9] = 0x01094021u;                        /* addu  t0, t0, t1 */
        w[10] = 0x910A0000u;                       /* lbu   t2, 0(t0) */
        w[11] = 0x30840007u;                       /* andi  a0, a0, 7 */
        w[12] = 0x008A5006u;                       /* srlv  t2, t2, a0 */
        w[13] = 0x03E00008u;                       /* jr    ra */
        w[14] = 0x31420001u;                       /* andi  v0, t2, 1 (delay slot) */
    } else memcpy(w, c274_orig, sizeof w);
    for (uint32_t i = 0; i < 15u; i++)
        if (psx_mod_read_word(0x80060AD4u + 4u * i) != w[i]) psx_mod_write_code_word(0x80060AD4u + 4u * i, w[i]);
    uint32_t look = on ? 0x241000A9u : 0x241001F4u;
    if (psx_mod_read_word(C274_LOOK) != look) psx_mod_write_code_word(C274_LOOK, look);
    /* FUN_8005FFB0: Driver 1 frees a new ped whose road-map direction is 0 (no 0x8000 cell 1500 away: our converted maps
     * mark empty cells 0xFFFF, so every walker died at birth and only water cells (0x8000) got peds). Driver 2
     * (PedestrianActionInit_WalkToTarget) keeps the ped either way: bnez v0 -> b (the direction is set after the spawn) */
    uint32_t keep = on ? 0x1000001Fu : 0x1440001Fu;
    if (psx_mod_read_word(0x8005FFDCu) != keep) psx_mod_write_code_word(0x8005FFDCu, keep);
    s_c274_words = on;
}
/* Driver 2 surface id at a D2 point on the level picked by vy (GetSurfaceIndex + 32: the plane's surface), -1 = no plane (sea) */
static int c274_surface(int32_t x2, int32_t z2, int32_t vy2) {
    const uint8_t* pl = d2sf_cell(x2, z2, vy2);
    if (pl) pl = c235_event_plane(pl, x2, z2, vy2);
    return pl ? (int)(le16(pl) & 0xFFFF) : -1;
}
/* ---- C786 (Infrastructure #304 03.12., user probe 70 snapshot 20261203-230706-v144804: 'npcs walking on water') -----------
 * Driver 2's IsPavement (pedest.c: GetSurfaceIndex == -20 && RoadInCell) reads only the coarse surface planes: Havana's Malecon
 * pavement cell is ONE surface-12 plane up to the sea, but its drawn floor (PATH1) is the 261-unit strip at the road and the
 * sea wall (model 866) stands behind it, so PingInPedestrians / CivPedWalk put peds on the last ~520 units = on the sea in the
 * picture (Driver 2 does the same with the same data). CHI_C786=1 (runtime, default OFF; needs the package asset
 * c786_nofloor.bin, package CHI_C786=1, chicago/c786_floor.py): pavement sub-points (64 D2 units) next to real water (Driver 2's
 * overhead map / sea tiles) WITHOUT a drawn floor polygon at the pavement height are not pavement (tile fill + ping-in), and a
 * walker standing well inside such a patch is pinged out (IsPavement(.., pPed) -> flags 1 -> DestroyPedestrian, as on water).
 * Goes beyond Driver 2's rule (its data allows these spots). Host-only (M8 list): on PS1 the same bits would be cleared in
 * the per-region pavement bits when they are made. */
static int c786_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C786"); on = e && *e == '1'; }
    return on;
}
static uint8_t* s_c786_tab;                          /* n x { i16 cell x, i16 cell z (D2 >> 10), 32 bytes of 16 x 16 bits } */
static uint32_t s_c786_n, s_c786_freed;
static int s_c786_city = -9;
static void c786_load(int city) {
    if (city == s_c786_city) return;
    s_c786_city = city;
    free(s_c786_tab); s_c786_tab = NULL; s_c786_n = 0;
    if (city < 0 || !c786_on()) return;
    FILE* f = fopen(apath("c786_nofloor.bin"), "rb");
    uint8_t h[8];
    if (f && fread(h, 1, 8, f) == 8u && !memcmp(h, "C786", 4)) {
        uint32_t n = (uint32_t)le32(h + 4);
        if (n > 0u && n < 200000u && (s_c786_tab = (uint8_t*)malloc(36u * n)) != NULL) {
            if (fread(s_c786_tab, 36, n, f) == n) s_c786_n = n;
            else { free(s_c786_tab); s_c786_tab = NULL; }
        }
    }
    int have = f != NULL;
    if (f) fclose(f);
    fprintf(stdout, "driver.chicago: C786 %u no-floor cells by the water%s\n", (unsigned)s_c786_n, have ? "" :" (no c786_nofloor.bin: package CHI_C786=1)");
}
static int c786_nofloor(int32_t x2, int32_t z2) {    /* 1 = Driver 2 pavement by the water without a drawn floor */
    if (!s_c786_n) return 0;
    int32_t gx = x2 >> 10, gz = z2 >> 10;
    uint32_t lo = 0, hi = s_c786_n;
    while (lo < hi) {
        uint32_t mid = (lo + hi) >> 1;
        const uint8_t* r = s_c786_tab + 36u * mid;
        int32_t rx = le16(r), rz = le16(r + 2);
        if (rz < gz || (rz == gz && rx < gx)) lo = mid + 1u; else hi = mid;
    }
    if (lo >= s_c786_n) return 0;
    const uint8_t* r = s_c786_tab + 36u * lo;
    if (le16(r) != gx || le16(r + 2) != gz) return 0;
    uint32_t i = (uint32_t)(((z2 & 1023) >> 6) * 16 + ((x2 & 1023) >> 6));
    return (r[4u + (i >> 3)] >> (i & 7u)) & 1;
}
/* the point or a corner 48 away (half a pavement-map bit) is a no-floor point: a walker's map bit next to the patch is 0, so
 * CivPedWalk's look-ahead turns it before the floor edge (first test: 34-55 units over the edge at Havana night spot 1) */
static int c786_near(int32_t x2, int32_t z2) {
    return c786_nofloor(x2, z2) || c786_nofloor(x2 - 48, z2 - 48) || c786_nofloor(x2 + 48, z2 - 48) ||
           c786_nofloor(x2 - 48, z2 + 48) || c786_nofloor(x2 + 48, z2 + 48);
}
static int c274_is_pavement(int32_t x2, int32_t z2, int32_t vy2) {   /* pedest.c IsPavement (without the ped flag) */
    if (c786_on() && c786_near(x2, z2)) return 0;      /* C786: no drawn floor by the water (CHI_C786, default OFF) */
    if (c274_surface(x2, z2, vy2) != 12) return 0;
    return c261_road_in_cell(x2, z2) != 0;
}
static int c274_is_water(int32_t x2, int32_t z2, int32_t vy2) {      /* IsPavement(.., pPed): -26 / -23 / -32 -> flags 1 */
    int s = c274_surface(x2, z2, vy2);
    return s == 6 || s == 9 || s == -1;
}
static int32_t c274_d2x(int32_t x) { return (int32_t)(((int64_t)(x - s_d2sf_offx) << 16) / s_d2sf_scale); }
static int32_t c274_d2z(int32_t z) { return (int32_t)(((int64_t)(z - s_d2sf_offz) << 16) / s_d2sf_scale); }
static int32_t c274_d1x(int32_t x2) { return (int32_t)(((int64_t)x2 * s_d2sf_scale) >> 16) + s_d2sf_offx; }
static int32_t c274_d1z(int32_t z2) { return (int32_t)(((int64_t)z2 * s_d2sf_scale) >> 16) + s_d2sf_offz; }
static void c274_fill_tile(int32_t tx, int32_t tz) {
    uint32_t slot = (uint32_t)(tz & 15) * 16u + (uint32_t)(tx & 15);
    int32_t key = tz * 65536 + (tx & 0xFFFF);
    for (int32_t cz = 0; cz < 32; cz++) {
        int32_t z = tz * 4096 + cz * 128 + 64;
        uint32_t row = (uint32_t)((z >> 7) & 511);
        for (int32_t cx = 0; cx < 32; cx += 8) {
            uint32_t col = (uint32_t)(((tx * 4096 + cx * 128) >> 7) & 511);
            uint8_t b = 0;
            for (int k = 0; k < 8; k++) {
                int32_t x = tx * 4096 + (cx + k) * 128 + 64;
                if (c274_is_pavement(c274_d2x(x), c274_d2z(z), s_c274_level)) b |= (uint8_t)(1u << k);
            }
            s_c274_pave[(row * C274_W + col) >> 3] = b;
            psx_mod_write_byte(s_c274_bm + ((row * C274_W + col) >> 3), b);
        }
    }
    s_c274_owner[slot] = key;
    s_c274_tiles++;
}
/* keep the tiles within 7 of the player's tile filled (nearest first, `budget` tiles a call; 15 x 15 tiles = 61k < the
 * 64k window, the ped ping-out radius is 27k) */
static void c274_tiles(int32_t px, int32_t pz, int budget) {
    int32_t ptx = (int32_t)floor(px / 4096.0), ptz = (int32_t)floor(pz / 4096.0);
    for (int r = 0; r <= 7 && budget > 0; r++)
        for (int32_t dz = -r; dz <= r && budget > 0; dz++)
            for (int32_t dx = -r; dx <= r && budget > 0; dx++) {
                if (abs(dx) != r && abs(dz) != r) continue;
                int32_t tx = ptx + dx, tz = ptz + dz;
                if (s_c274_owner[(uint32_t)(tz & 15) * 16u + (uint32_t)(tx & 15)] == tz * 65536 + (tx & 0xFFFF)) continue;
                c274_fill_tile(tx, tz);
                budget--;
            }
}
static int c274_bit(int32_t x, int32_t z) {         /* the guest lookup, host side */
    uint32_t i = ((uint32_t)((z >> 7) & 511) << 9) | (uint32_t)((x >> 7) & 511);
    return (s_c274_pave[i >> 3] >> (i & 7u)) & 1;
}
static void c274_reset_tiles(void) { for (int i = 0; i < 16 * 16; i++) s_c274_owner[i] = INT32_MIN; }
/* C296 (#88 round 2): every game / Quick Replay start begins with the host ped state of a fresh start (the tile ring, the
 * per-ped spawned flags, the last fed point): a replay used to inherit the live run's last tiles (6 refilled per frame
 * instead of 225 at once) and flags, so its peds and the pavement map differed early -> a ped hit (felony +38 live / +1
 * replay at f1132) -> the cop director -> the civilian picker -> one traffic car split. Called from mission_parse_entry. */
static void c296_c274_reset(void) {
    /* a fresh start: C274's words out and its city-change init on the first frame again (the live game's first start
     * runs frame 0 without them: c274_feed returned early; a replay / second start fed a ped on frame 0) */
    if (s_c274_words) c274_words(0);
    s_c274_city = -9;
    c274_reset_tiles(); s_c274_level = INT32_MIN;
    memset(s_c274_live, 0, sizeof s_c274_live);
    s_c274_fed_fc = 0u; s_c274_fx = 0; s_c274_fz = 0;
    if (!c274_city()) return;
    /* Driver 1's InitPeds FUN_8005EF08 (level init runs it only while 0x800970D0 != 0, i.e. not for Take a Ride): a Quick Replay
     * started with the live run's last peds still alive (C190X ped hash: replay frame 0 had live peds, the live run none) ->
     * other peds -> a ped hit / felony -> the cop director -> the picker. Records cleared, free list 0x800C0340[i] = i and
     * record +0x42 = i, count 0x800976C0 = 0, 0x800976B8 = 0, 0x800976C8 = 1, the seated list's taken bytes cleared.
     * Host-only (M8: the guest calls FUN_8005EF08 at the replay start). */
    for (uint32_t o = 0; o < 20u * 0x58u; o += 4u) psx_mod_write_word(C274_PEDS + o, 0u);
    for (uint32_t i = 0; i < 20u; i++) {
        psx_mod_write_word(0x800C0340u + 4u * i, i);
        psx_mod_write_half(C274_PEDS + 0x58u * i + 0x42u, (uint16_t)i);
    }
    psx_mod_write_word(0x800976C0u, 0u);
    /* the ped ping-in FUN_8005F0EC reads the feed (count 0x80096FD8, point 0x80099720 / 24) before C274's picker hook writes
     * this frame's: a replay's frame 0 spawned a ped from the live run's last feed (C190P2: replay f0 ped at (159452,
     * -398011), live f0 none) -> the boot values (0) like a fresh start */
    psx_mod_write_word(0x80096FD8u, 0u); psx_mod_write_word(0x80099720u, 0u); psx_mod_write_word(0x80099724u, 0u);
    uint32_t seats = psx_mod_read_word(0x800976CCu);
    if ((seats & 0x1FFFFFFFu) >= 0x10000u && (seats & 0x1FFFFFFFu) < 0x200000u)
        for (uint32_t q = seats + 8u, n = 0; n < 4096u && psx_mod_read_half(q) != 9999u; q += 12u, n++) psx_mod_write_byte(q + 2u, 0u);
    /* the seat list pointer as at a first start: Driver 1's level value (none) until C274's frame-0 init installs ours (a replay
     * kept ours, so the seated spawner FUN_80060E4C ran one more pass before frame 0: cursor 0x800976B8 +3, a seated ped at f16) */
    psx_mod_write_word(0x800976CCu, 0u);
    psx_mod_write_word(0x800976B8u, 0u);
    psx_mod_write_byte(0x800976C8u, 1u);
}
/* the spawn picker hook (dispatcher, after FUN_800143CC wrote Driver 1's ped candidates): Driver 2's PingInPedestrians point */
static void c274_feed(void) {
    if (!c274_city() || !s_c274_words) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    psx_mod_write_word(0x80096FD8u, 0u);              /* none unless Driver 2 finds one */
    s_c274_feeds++;
    int32_t px = (int32_t)psx_mod_read_word(C129_CARS + 0x18u), pz = (int32_t)psx_mod_read_word(C129_CARS + 0x20u);
    int32_t py = (int32_t)psx_mod_read_word(C129_CARS + 0x1Cu);
    int live = 0;
    for (uint32_t k = 0; k < 20u; k++) if (psx_mod_read_word(C274_PEDS + 0x58u * k + 0x3Cu) & 0x10u) live++;
    if (live >= 15) return;                            /* MAX_PLACED_PEDS */
    int32_t bx = c274_d2x(px), bz = c274_d2z(pz), by = (int32_t)lround(py * 65536.0 / s_d2sf_scale);
    uint32_t ang = (fc * 50u * 81u) & 4095u;           /* pinginPedAngle, a function of the frame (replays) */
    for (int i = 0; i < 50; i++) {
        ang = (ang + 81u) & 4095u;
        uint32_t h = (fc * 2654435761u) ^ ((uint32_t)i * 2246822519u);
        h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
        int32_t dist = (int32_t)(h % 128u) + 1536;
        int32_t sn = (int32_t)lround(4096.0 * sin(ang * (2.0 * 3.14159265358979 / 4096.0)));
        int32_t cs = (int32_t)lround(4096.0 * cos(ang * (2.0 * 3.14159265358979 / 4096.0)));
        int32_t rx = bx + dist * ((sn * 8) >> 12), rz = bz + dist * ((cs * 8) >> 12);
        const uint8_t* pl = d2sf_cell(rx, rz, by);
        if (!pl) continue;
        int32_t gy = d2sf_height(pl, rx, rz);         /* randomLoc.vy = -MapHeight: the ground, y down */
        if (gy < by - 512 - 400 || gy > by + 512 + 400) continue;   /* within 512 of the player (car centre ~ 300 above) */
        if (!c274_is_pavement(rx, rz, gy)) continue;
        int near = 0;
        for (uint32_t k = 0; k < 20u && !near; k++) {
            uint32_t pp = C274_PEDS + 0x58u * k;
            if (!(psx_mod_read_word(pp + 0x3Cu) & 0x10u)) continue;
            double dx = c274_d2x((int32_t)psx_mod_read_word(pp)) - rx, dz = c274_d2z((int32_t)psx_mod_read_word(pp + 8u)) - rz;
            if (dx * dx + dz * dz <= 15999999.0) near = 1;
        }
        if (near) return;                              /* Driver 2 gives up for this frame */
        psx_mod_write_word(0x80099720u, (uint32_t)c274_d1x(rx));
        psx_mod_write_word(0x80099724u, (uint32_t)c274_d1z(rz));
        psx_mod_write_word(0x80096FD8u, 1u);
        s_c274_found++;
        s_c274_fed_fc = fc; s_c274_fx = c274_d1x(rx); s_c274_fz = c274_d1z(rz);
        return;
    }
}
static void c274_free(uint32_t k) {                 /* Driver 1's ped ping-out (FUN_8005F3F8's end) */
    uint32_t pp = C274_PEDS + 0x58u * k;
    psx_mod_write_word(pp + 0x3Cu, 0u);
    psx_mod_write_half(pp + 0x1Cu, 0u); psx_mod_write_half(pp + 0x1Au, 0u); psx_mod_write_half(pp + 0x18u, 0u);
    uint32_t n = psx_mod_read_word(0x800976C0u);
    if (n == 0u || n > 20u) return;
    psx_mod_write_word(0x800976C0u, n - 1u);
    psx_mod_write_word(0x800C0340u + 4u * (n - 1u), (uint32_t)(int32_t)(int16_t)psx_mod_read_half(pp + 0x42u));
}
/* after the ped control (GlobalTimeStep entry): tiles, the new ped's Driver 2 start direction, water / height ping-out */
static void c274_frame(void) {
    int city = c274_city() ? s_assets_city : -1;
    if (city != s_c274_city) {
        if (s_c274_words) c274_words(0);
        c274_reset_tiles(); s_c274_level = INT32_MIN;
        memset(s_c274_live, 0, sizeof s_c274_live);
        s_c274_city = city;
        s_c274_nchairs = 0;
        c786_load(city);                               /* C786: the no-floor patches by the water (CHI_C786) */
        if (city >= 0 && !s_c274_bm) {
            s_c274_bm = psx_mod_alloc_guest_memory(C274_W * C274_W / 8u + 16u, 16u);
            if (!s_c274_bm) fprintf(stdout, "driver.chicago: C274 no mod memory for the pavement map\n");
        }
        if (city >= 0) {                               /* Driver 2's seats (package c274_chairs.bin) -> a D1 SEATED list */
            FILE* f = fopen(apath("c274_chairs.bin"), "rb");
            uint8_t h[16];
            if (f && fread(h, 1, 16, f) == 16u && !memcmp(h, "C274", 4)) {
                int32_t ox = le32(h + 4), oz = le32(h + 8), n = le32(h + 12);
                if (n < 0) n = 0;
                if (n > 1023) n = 1023;
                if (!s_c274_chairs && c297_top_on()) {     /* C297 TOP: the most seats of any city's file (+ the end row) */
                    int32_t mx = n;
                    for (int c = 0; c < D2C_N; c++) {
                        char p[256]; uint8_t hc[16];
                        snprintf(p, sizeof p, "%s%sc274_chairs.bin", ASSET_ROOT, s_d2c[c].dir);
                        FILE* fc = fopen(p, "rb");
                        if (fc && fread(hc, 1, 16, fc) == 16u && !memcmp(hc, "C274", 4) && le32(hc + 12) > mx) mx = le32(hc + 12);
                        if (fc) fclose(fc);
                    }
                    if (mx > 1023) mx = 1023;
                    s_c274_chairs = c297_top_alloc(12u * (uint32_t)(mx + 1), "C274 chairs");
                }
                if (!s_c274_chairs) s_c274_chairs = psx_mod_alloc_guest_memory(1024u * 12u, 16u);
                int32_t k479 = c479_rot();
                for (int32_t i = 0; s_c274_chairs && i < n; i++) {
                    uint8_t r[12];
                    if (fread(r, 1, 12, f) != 12u) { n = i; break; }
                    uint32_t a = s_c274_chairs + 12u * (uint32_t)i;
                    int32_t sx = (int32_t)lround(le32(r) * 1.32) + ox, sz = (int32_t)lround(le32(r + 4) * 1.32) + oz;
                    uint32_t rot = (uint16_t)le16(r + 8);
                    if (k479 >= 0) {                       /* C479: Driver 1's sitting pose faces rotation + k479 */
                        rot = (rot + (uint32_t)k479) & 4095u;
                        /* Driver 1's add_seated (FUN_80060F54) sets the ped 90 back along its facing (rcossin 0x8008EAA8 x 45 >> 11);
                         * Driver 2's add_seated puts it ON the seat: pre-add the same offset so the two cancel */
                        sx += ((int32_t)(int16_t)psx_mod_read_half(0x8008EAA8u + 4u * rot) * 0x2D) >> 11;
                        sz += ((int32_t)(int16_t)psx_mod_read_half(0x8008EAAAu + 4u * rot) * 0x2D) >> 11;
                    }
                    psx_mod_write_word(a, (uint32_t)sx);
                    psx_mod_write_word(a + 4u, (uint32_t)sz);
                    psx_mod_write_word(a + 8u, rot);       /* rotation, index 0 (free), pad */
                }
                if (s_c274_chairs) { psx_mod_write_word(s_c274_chairs + 12u * (uint32_t)n + 8u, 9999u); s_c274_nchairs = (uint32_t)n + 1u; }
                fprintf(stdout, "driver.chicago: C274 %d Driver 2 seats\n", (int)n);
            }
            if (f) fclose(f);
        }
    }
    if (city < 0) return;
    if (s_c274_nchairs && psx_mod_read_word(0x800976CCu) != s_c274_chairs) psx_mod_write_word(0x800976CCu, s_c274_chairs);
    if (!s_c274_bm) {
        s_c274_bm = psx_mod_alloc_guest_memory(C274_W * C274_W / 8u + 16u, 16u);
        if (!s_c274_bm) return;
        c274_reset_tiles();
    }
    static uint32_t lf = 0xFFFFFFFFu;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == lf) return;
    lf = fc;
    int32_t px = (int32_t)psx_mod_read_word(C129_CARS + 0x18u), pz = (int32_t)psx_mod_read_word(C129_CARS + 0x20u);
    int32_t py = (int32_t)psx_mod_read_word(C129_CARS + 0x1Cu);
    int32_t lvl = (int32_t)lround(py * 65536.0 / s_d2sf_scale);
    if (s_c274_level == INT32_MIN || abs(lvl - s_c274_level) > 1000) { s_c274_level = lvl; c274_reset_tiles(); }
    uint32_t canary = s_c274_bm + C274_W * C274_W / 8u;
    if (psx_mod_read_word(canary) != 0xC274C274u) { c274_reset_tiles(); psx_mod_write_word(canary, 0xC274C274u); }   /* restore / new memory */
    {   int fresh = 0;
        for (int i = 0; i < 16 * 16; i++) fresh += s_c274_owner[i] == INT32_MIN;
        c274_tiles(px, pz, fresh == 16 * 16 ? 225 : 6); }
    if (!s_c274_words) c274_words(1);
    else if (psx_mod_read_word(0x80060AD4u) != (0x3C080000u | (s_c274_bm >> 16)) || psx_mod_read_word(C274_LOOK) != 0x241000A9u ||
             psx_mod_read_word(0x8005FFDCu) != 0x1000001Fu) c274_words(1);
    for (uint32_t k = 0; k < 20u; k++) {
        uint32_t pp = C274_PEDS + 0x58u * k, fl = psx_mod_read_word(pp + 0x3Cu);
        int alive = (fl & 0x10u) != 0;
        uint8_t ty = psx_mod_read_byte(pp + 0x56u);
        if (!alive) { s_c274_live[k] = 0; continue; }
        int32_t x = (int32_t)psx_mod_read_word(pp), z = (int32_t)psx_mod_read_word(pp + 8u);
        if (!s_c274_live[k]) {                        /* spawned this frame */
            s_c274_live[k] = 1;
            if (ty == 6u || ty == 7u) continue;       /* seated / scripted (C204's stand-in) */
            if (!(fc - s_c274_fed_fc <= 1u && abs(x - s_c274_fx) < 64 && abs(z - s_c274_fz) < 64)) {
                c274_free(k); s_c274_live[k] = 0; s_c274_culled++; continue;   /* not Driver 2's point (picker not called) */
            }
            s_c274_spawned++;
            /* SetupCivPedRouteData + CalcPedestrianDirection(0, ..) + PedestrianActionInit_WalkToTarget */
            int32_t x2 = c274_d2x(x), z2 = c274_d2z(z), g = s_c274_level;
            const uint8_t* pl = d2sf_cell(x2, z2, s_c274_level);
            if (pl) g = d2sf_height(pl, x2, z2);
            int w = c274_surface(x2 + 128, z2, g) == 12, e = c274_surface(x2 - 128, z2, g) == 12;
            int n = c274_surface(x2, z2 - 128, g) == 12, so = c274_surface(x2, z2 + 128, g) == 12;
            uint32_t mask = (uint32_t)w | (uint32_t)e << 1 | (uint32_t)n << 2 | (uint32_t)so << 3;
            int cnt = w + e + n + so;
            uint32_t num = mask;
            if (cnt > 1) {
                uint32_t h = fc * 2246822519u ^ k * 3266489917u; h ^= h >> 13;
                int c = (int)(h % (uint32_t)cnt) + 1;
                num = 16u;
                while (c) { num >>= 1; if (mask & num) c--; }
                num &= mask;
            }
            int32_t dir = -1, tx = (x2 & ~1023), tz = (z2 & ~1023);
            if (num == 1u) { dir = 1024; tx -= 512; tz += 512; }
            else if (num == 2u) { dir = 3072; tx += 1536; tz += 512; }
            else if (num == 4u) { dir = 0; tx += 512; tz += 1536; }
            else if (num == 8u) { dir = 2048; tx += 512; tz -= 512; }
            if (dir >= 0) {
                psx_mod_write_half(pp + 0x1Au, (uint16_t)dir);
                psx_mod_write_word(pp + 0x28u, (uint32_t)c274_d1x(tx)); psx_mod_write_word(pp + 0x2Cu, 0u);
                psx_mod_write_word(pp + 0x30u, (uint32_t)c274_d1z(tz));
                int32_t sp = psx_mod_read_byte(pp + 0x50u);
                uint32_t a = (uint32_t)(dir + 0x800) & 0xFFFu;
                int16_t sn = (int16_t)psx_mod_read_half(0x8008EAA8u + 4u * a), cs = (int16_t)psx_mod_read_half(0x8008EAA8u + 4u * a + 2u);
                psx_mod_write_half(pp + 0x20u, (uint16_t)(int16_t)((sp * sn) >> 12));
                psx_mod_write_half(pp + 0x24u, (uint16_t)(int16_t)((sp * cs) >> 12));
                psx_mod_write_byte(pp + 0x51u, 0u); psx_mod_write_byte(pp + 0x52u, 0u);
            }
            continue;
        }
        if (ty < 2u || ty > 4u) continue;             /* walkers / runners (and a jumping ped) only */
        /* CivPedWalk's IsPavement(.., pPed): the look-ahead point on water / sea -> DestroyPedestrian */
        int32_t x2 = c274_d2x(x), z2 = c274_d2z(z);
        uint32_t ft = psx_mod_read_byte(pp + 0x52u);
        uint32_t a = (uint32_t)((int16_t)psx_mod_read_half(pp + 0x1Au) + (ft == 9u ? 2048 : 1850)) & 0xFFFu;
        int16_t sn = (int16_t)psx_mod_read_half(0x8008EAA8u + 4u * a), cs = (int16_t)psx_mod_read_half(0x8008EAA8u + 4u * a + 2u);
        int32_t g = s_c274_level;
        const uint8_t* pl = d2sf_cell(x2, z2, s_c274_level);
        if (pl) g = d2sf_height(pl, x2, z2);
        if (!c274_bit(x + ((sn * 169) >> 12), z + ((cs * 169) >> 12)) && c274_is_water(x2 + (sn >> 5), z2 + (cs >> 5), g)) {
            c274_free(k); s_c274_live[k] = 0; s_c274_drowned++; continue;
        }
        if (abs(g - lvl) > 512 + 400) { c274_free(k); s_c274_live[k] = 0; s_c274_out++; continue; }   /* PingOutPed height */
        if (s_c786_n && c786_nofloor(x2, z2) && c786_nofloor(x2 + 96, z2) && c786_nofloor(x2 - 96, z2) &&
            c786_nofloor(x2, z2 + 96) && c786_nofloor(x2, z2 - 96)) {   /* C786: standing over the water beside the floor */
            c274_free(k); s_c274_live[k] = 0; s_c786_freed++; continue;
        }
    }
    {   static int lg = -1;
        if (lg < 0) { const char* e = getenv("CHI_C274_LOG"); lg = e && *e == '1'; }
        if (lg && fc % 300u == 0u) {
            int onp = 0, n = 0;
            for (uint32_t k = 0; k < 20u; k++) {
                uint32_t pp = C274_PEDS + 0x58u * k;
                if (!(psx_mod_read_word(pp + 0x3Cu) & 0x10u)) continue;
                n++; onp += c274_bit((int32_t)psx_mod_read_word(pp), (int32_t)psx_mod_read_word(pp + 8u));
            }
            fprintf(stdout, "driver.chicago: C274 f%u peds %d on pavement %d spawned %u culled %u drowned %u out %u tiles %u feeds %u found %u on %u\n", (unsigned)fc, n,
                    onp, (unsigned)s_c274_spawned, (unsigned)s_c274_culled, (unsigned)s_c274_drowned, (unsigned)s_c274_out, (unsigned)s_c274_tiles,
                    (unsigned)s_c274_feeds, (unsigned)s_c274_found, (unsigned)psx_mod_read_word(0x800976C8u));
            if (s_c786_n) fprintf(stdout, "driver.chicago: C786 f%u freed %u\n", (unsigned)fc, (unsigned)s_c786_freed);
        }
    }
}
static int c129_city_sync(void);
static int c211h_log(void) { static int l = -1; if (l < 0) { const char* e = getenv("CHI_C211_SLOG"); l = e && *e == '1'; } return l; }
static int c436_extra_ok(int live, int32_t px, int32_t pz);   /* C436 (#142, defined after the u2 include) */
static int c436_prep(int32_t px, int32_t pz);                 /* C436 (#146): seed + closer ring out of view */
static int c436_visible(const int* pos);
static void c436_done(void);
static void c436_pop_note(const int* pos);               /* C436 (#146) test aid CHI_C436_POP: an extra placed here */
static void c129_spawn_pick_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    c637_spawn_entry();                                    /* C637 (#208): the bus into models 1..4 before any spawn (CHI_C637) */
    c208_restore();                                        /* C208: the previous call's pick is spent */
    c274_feed();                                           /* C274: Driver 2's ped ping-in point (CHI_C274, D2 cities) */
    if (u2_c422_nospawn()) { psx_mod_write_word(0x80096FD4u, 0u); return; }   /* C422: no candidate = Driver 1 spawns nothing (incl. its cop / Nightmare road spawns) */
    if (c129_mode() != 1 || c129_city_sync() < 0) return;
    c686_pre(0);                                           /* C686 (#239): the parked cap before this pick's PingIn (replay-safe) */
    c3_restart_check(psx_mod_read_word(0x800970D8u));
    int nm = nightmare_active();
    if (c211h_log())                                       /* C211 test aid: the feed decision's inputs */
        fprintf(stdout, "driver.chicago: C211H f%u nm %d fd4 %u last %u ff4 %u cam %d\n", (unsigned)psx_mod_read_word(0x800970D8u), nm,
                (unsigned)psx_mod_read_word(0x80096FD4u), (unsigned)s_c184_last, (unsigned)psx_mod_read_word(0x80096FF4u), s_c3_cam);
    int copfeed = 0;
    if (psx_mod_read_word(0x80096FF4u)) {                  /* a cop wanted: Driver 1's road spawns (its cop conversion) */
        /* C261: Driver 2's requestCopCar ping-in instead (Driver 1's road cells along Las Vegas' diagonals are gone with
         * CHI_C261_ROADS, and its candidates there were the off-lane strips): a parked-type point, police model + paint from
         * the C208 tables, the cop conversion at the adoption (c261_make_cop). One per frame. */
        if (!c261_on() || psx_mod_read_word(0x800932C8u) != 0x8F87CC30u) return;
        if (s_c261_copset && psx_mod_read_word(0x800970D8u) - s_c261_copf <= 1u) return;
        copfeed = 1;
    }
    if (nm) {                                              /* Nightmare: Driver 1's road spawns first; C184: Driver 2's
                                                             * point when Driver 1 has none or none of them spawned for 2 s */
        uint32_t f = psx_mod_read_word(0x800970D8u);
        if (!c184_on()) return;
        if (!c261_on() && psx_mod_read_word(0x80096FD4u) != 0u && f >= s_c184_last && f - s_c184_last < 120u) return;
    }
    int live = 0;
    for (uint32_t i = 0; i < 22u; i++) live += psx_mod_read_byte(C129_REC + 0x50u * i + 1u) != 0u;
    psx_mod_write_word(0x80096FD4u, 0u);
    if (c211h_log()) fprintf(stdout, "driver.chicago: C211H live %d\n", live);
    if (live >= c573_cap() && !nm) return;               /* #191 C573 DENSE TRAFFIC: c573_cap (13 = Driver 2's maxCivCars - 1) */
    int32_t px = (int32_t)psx_mod_read_word(C129_CARS + 0x18u), pz = (int32_t)psx_mod_read_word(C129_CARS + 0x20u);
    int32_t py = (int32_t)psx_mod_read_word(C129_CARS + 0x1Cu);
    int32_t hx = 186, hz = 520;
    int16_t cx = (int16_t)psx_mod_read_half(CBXT + 16u), cz = (int16_t)psx_mod_read_half(CBXT + 18u);   /* model 2 */
    if (cx > 0 && cz > 0) { hx = cx; hz = cz; }
    int pos[3], dir;
    c129_set_frame(s_c3_cam);                         /* Random2 of this frame (the dispatcher runs before the control hook) */
    c300_ping_frame();                                /* C300 */
    /* C353 (#115, CHI_C353): during a Driver 2 stream chase the spot comes from the CUT sub's stored pings round the chase
     * car (replays.c GetPingInfo; Random2 relative to the chase start = InitCivCars' frameStart); none due = no spawn */
    int b353x = 0, b353z = 0, rel353 = 0, ck353 = -1, c353 = copfeed || nm ? -1 : u2_c353_spawn(&b353x, &b353z, &rel353, &ck353);
    int extra436 = 0;
    if (c353 == 0) {                                      /* C436 (#142): no recorded ping due - extra traffic off the chase path */
        if (!c436_extra_ok(live, px, pz)) return;
        c353 = -1; extra436 = 1;
    }
    if (c353 == 1) { c129_set_frame(rel353); c129_set_ping_cookie(ck353); }
    int near436 = extra436 ? c436_prep(px, pz) : 0;          /* C436 (#146): chase-number seed, closer ring out of view */
    c129_set_cop_ping(copfeed);
    int okp = c353 == 1 ? c129_pend_make(b353x, (int)lround(py / 1.32), b353z, (int)lround(hx / 1.32), (int)lround(hz / 1.32), s_c3_cam, pos, &dir)
                        : c129_pend_make(c3_d2(px, 0), (int)lround(py / 1.32), c3_d2(pz, 1), (int)lround(hx / 1.32), (int)lround(hz / 1.32),
                             s_c3_cam, pos, &dir);
    c129_set_cop_ping(0);
    if (near436) { c436_done(); if (okp && c436_visible(pos)) okp = 0; }   /* C436 (#146): a closer car never in view */
    int refused436 = 0;
    if (extra436 && okp && !u2_c353_spawn_ok(pos[0], pos[2])) okp = 0;   /* C436: never in the chase car's path either */
    if (extra436 && okp && getenv("CHI_C436_LOG"))
        fprintf(stdout, "driver.chicago: C436 extra PingIn (no recorded ping due, %d live) at D2 (%d, %d) f%u near %d\n", live, pos[0], pos[2],
                (unsigned)psx_mod_read_word(0x800970D8u), near436);
    if (extra436 && okp) c436_pop_note(pos);
    if (c353 == 1) { c129_set_ping_cookie(-1); if (okp && !u2_c353_spawn_ok(pos[0], pos[2])) { okp = 0; refused436 = 1; } }   /* (user rule: never in its path) */
    /* C436 (Infrastructure #142, 14.11., user probe 52: 'M2: ~10 cars in a 2-minute drive'; runner c436_traffic M2 with the
     * follow aid: 116 stored pings, 36 of the due ones refused by the path guard, near-player civilians mean 2.6 vs 6.1 in a
     * Chicago free ride). Driver 2 places EVERY recorded ping (no path rule); the guard (user rule beyond Driver 2, 11.11.)
     * dropped those cars without replacement. Now a refused ping is replaced by Driver 2's ordinary PingInCivCar point round
     * the player in the same frame (the free-roam rule: random lane / model by Random2 of the game frame), again only off the
     * chase path. Beyond Driver 2 (the user's 'reasonable traffic' rule). Deterministic (frame-relative inputs only).
     * CHI_C436 (runtime, default OFF until tested). Host-only like C353 (M8: the same retry in the guest picker). */
    if (refused436) {
        static int c436 = -1;
        if (c436 < 0) { const char* e = getenv("CHI_C436"); c436 = e && *e == '1'; }
        if (c436) {
            c129_set_frame(s_c3_cam);
            int n436 = c436_prep(px, pz);                     /* C436 (#146): the same seed / ring rule as the extras */
            okp = c129_pend_make(c3_d2(px, 0), (int)lround(py / 1.32), c3_d2(pz, 1), (int)lround(hx / 1.32), (int)lround(hz / 1.32),
                                 s_c3_cam, pos, &dir);
            if (n436) { c436_done(); if (okp && c436_visible(pos)) okp = 0; }
            if (okp && !u2_c353_spawn_ok(pos[0], pos[2])) okp = 0;
            if (okp) c436_pop_note(pos);
            if (okp && getenv("CHI_C436_LOG"))
                fprintf(stdout, "driver.chicago: C436 refused chase ping replaced by a free-roam PingIn at D2 (%d, %d) f%u\n", pos[0], pos[2],
                        (unsigned)psx_mod_read_word(0x800970D8u));
        }
    }
    if (c3_dlog())
        fprintf(stdout, "driver.chicago: C129DS fc %u cam %d live %d p %d %d -> %d %d %d\n", (unsigned)psx_mod_read_word(0x800970D8u), s_c3_cam,
                live, (int)px, (int)pz, okp, okp ? pos[0] : 0, okp ? pos[2] : 0);
    if (c211h_log()) fprintf(stdout, "driver.chicago: C211H pend %d %d %d\n", okp, okp ? pos[0] : 0, okp ? pos[2] : 0);
    if (!okp) return;
    psx_mod_write_half(0x80099180u, 0xFFFFu);                                   /* road -1: a 'parked' spawn at x / z */
    psx_mod_write_byte(0x80099182u, (uint8_t)(((dir + 512) >> 10) & 3));      /* Driver 1 heading quadrant */
    psx_mod_write_word(0x80099184u, (uint32_t)c3_d1(pos[0], 0));
    psx_mod_write_word(0x80099188u, (uint32_t)c3_d1(pos[2], 1));
    psx_mod_write_word(0x80096FD4u, 1u);
    if (copfeed) {
        c261_cop_pick();
        s_c261_copx = c3_d1(pos[0], 0); s_c261_copz = c3_d1(pos[2], 1); s_c261_copf = psx_mod_read_word(0x800970D8u); s_c261_copset = 1;
    } else
    c208_pick(c3_d1(pos[0], 0), c3_d1(pos[2], 1));        /* C208: Driver 2's random model + paint for this spawn */
    s_c3_fed++;
    if (nm) s_c184_fed++;
}
/* the city C129 runs in (-1: none); loads / drops the road blob on a change */
static int c129_city_sync(void) {
    int city = chicago_active() && c129_city_on(c860_on() ? d2_parent(s_assets_city) : s_assets_city) ? s_assets_city : -1;   /* C860: MP sets */
    if (city != s_c129_city) {
        if (s_c129_ok) c129_reset();
        s_c129_city = city;
        s_c129_ok = 0;
        memset(s_c3_mode, 0, sizeof s_c3_mode);
        memset(s_c3_last, 0, sizeof s_c3_last);
        for (int k = 1; k <= 22; k++) c129_release(k);
        c129_level_reset();
        s_c3_fc = 0xFFFFFFFFu; s_c3_seen = 0xFFFFFFFFu; s_c3_cam = 0;
        if (city >= 0) c129_load_city();
    }
    if (city < 0 || !s_c129_ok) { s_c3_city = -1; return -1; }
    return city;
}
/* C129 horns (Driver 2's civ_ai: a car whose look-ahead box touches the player and is not stopped honks; the horn voice
 * logic itself stays the sound code's step 6, one voice): -1 = car c is not driven by Driver 2 here, 1 = its horn wanted in
 * the last 8 game frames, 0 = not. CHI_C129_HORN=0: Driver 2-driven cars use the old closing-car rule. */
static int c129_horn_state(uint32_t c) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C129_HORN"); en = !(e && *e == '0'); }
    if (!en || c < 1u || c > 22u || s_c3_city < 0 || s_c3_mode[c - 1u] != 2u) return -1;
    uint32_t f = s_c3_hornf[c - 1u], fc = psx_mod_read_word(0x800970D8u);
    return f && fc - (f & ~1u) < 8u ? 1 : 0;
}
/* C200 test aid CHI_C200_LOG=1 (default off): per game frame, at GlobalTimeStep's entry (ph 0, after C129 phase 3 + the lift)
 * and post-physics (ph 1): every car whose AI record state / model changed in the last 4 frames = whole car struct + record
 * ('C200C'), and FNV hashes of the tables the physics reads (COS rows, damage / box tables 0x800A0000.., zero block 0x80093000..)
 * ('C200T', ph 0), to find a host write that lands at another game frame in a Quick Replay. */
static void c200_log(int ph) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C200_LOG"); en = e && *e == '1'; }
    if (!en) return;
    static uint8_t lst[24], lmd[24], age[24];
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    static char b[8192];
    if (ph == 0) {
        int k = snprintf(b, sizeof b, "driver.chicago: C200T f%u", (unsigned)fc);
        for (uint32_t a = 0x800A0000u; a < 0x800A2000u; a += 0x200u) {
            uint32_t h = 2166136261u;
            for (uint32_t o = 0; o < 0x200u; o += 4u) { h ^= psx_mod_read_word(a + o); h *= 16777619u; }
            k += snprintf(b + k, sizeof b - (size_t)k, " %x", (unsigned)h);
        }
        k += snprintf(b + k, sizeof b - (size_t)k, " |");
        for (uint32_t a = 0x80093000u; a < 0x80094000u; a += 0x100u) {
            uint32_t h = 2166136261u;
            for (uint32_t o = 0; o < 0x100u; o += 4u) { h ^= psx_mod_read_word(a + o); h *= 16777619u; }
            k += snprintf(b + k, sizeof b - (size_t)k, " %x", (unsigned)h);
        }
        fprintf(stdout, "%s\n", b);
        {   /* words of the watched blocks that changed since the last frame ('C200W') */
            static const uint32_t wb[] = { 0x800A1000u, 0x80093300u, 0x80093700u, 0x80093B00u };
            static uint32_t prev[4][128];
            k = snprintf(b, sizeof b, "driver.chicago: C200W f%u", (unsigned)fc);
            int any = 0;
            for (uint32_t r = 0; r < 4u; r++)
                for (uint32_t o = 0; o < (r ? 64u : 128u) && k < 8000; o++) {
                    uint32_t v = psx_mod_read_word(wb[r] + 4u * o);
                    if (v != prev[r][o]) { prev[r][o] = v; any = 1; k += snprintf(b + k, sizeof b - (size_t)k, " %x=%x", (unsigned)(wb[r] + 4u * o), (unsigned)v); }
                }
            if (any) fprintf(stdout, "%s\n", b);
        }
        for (uint32_t i = 0; i < 24u; i++) {
            uint32_t rec = 0x80098950u + 0x50u * i;
            uint8_t st = psx_mod_read_byte(rec + 1u), md = psx_mod_read_byte(rec + 0x10u);
            if (st != lst[i] || md != lmd[i]) age[i] = 4u; else if (age[i]) age[i]--;
            lst[i] = st; lmd[i] = md;
        }
    }
    for (uint32_t i = 0; i < 19u; i++) {
        if (!age[i]) continue;
        uint32_t rec = 0x80098950u + 0x50u * i, car = 0x8009B230u + 0x18Cu * i;
        int k = snprintf(b, sizeof b, "driver.chicago: C200C f%u ph %d car %u |", (unsigned)fc, ph, (unsigned)(i + 1u));
        for (uint32_t o = 0; o < 0x18Cu; o += 4u) k += snprintf(b + k, sizeof b - (size_t)k, " %x", (unsigned)psx_mod_read_word(car + o));
        k += snprintf(b + k, sizeof b - (size_t)k, " | rec");
        for (uint32_t o = 0; o < 0x50u; o += 4u) k += snprintf(b + k, sizeof b - (size_t)k, " %x", (unsigned)psx_mod_read_word(rec + o));
        fprintf(stdout, "%s\n", b);
    }
}
static void c530_begin(void);                            /* C530 (#183, chicago/c528/c528_secret.c) */
static void c528_frame(void);                            /* C528 / C529 (#183) */
static void c587_frame(void);                            /* C587 (#195) */
static void c590_power_frame(void);                      /* C590 (#195) */
static void c603_frame(void);                            /* C603 (#201): chicago/c603/c603_smash.c */
static void c686_frame(int d2city);                      /* C686 (#239): chicago/c686/c686_noparked.c */
static void c686_pre(int d2city);
/* C129 phase 3 runs at GlobalTimeStep's entry (after Driver 1's AI dispatcher and its spawns, before the physics): Driver 1's
 * FUN_80013D88 clears every AI car's thrust (+0xF0) before its state test, so the controls must be written after it */
static void c129_timestep_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address; g_psx_c999_step = 1;       /* C999: the net of the runtime (PSX_C999) */
    c718_pre_entry(cpu, address);                        /* C718 (#266): car 0 before StepCars (one hook per address, C270) */
    {   /* #119 C376 guard (log only, PSX_C374_DIAG=1): GlobalTimeStep must never start on intr.c's handler stack 0x80093310..0x80094378 */
        static int s_c376_n = 0;
        extern int psx_c374_diag(void);
        uint32_t sp = cpu->gpr[29] & 0x1FFFFFFFu;
        if (sp >= 0x93310u && sp < 0x94378u && s_c376_n < 6 && psx_c374_diag()) {
            extern void psx_c374_dump(const char *why, int n);
            extern int psx_get_in_exception(void);
            s_c376_n++;
            fprintf(stderr, "C376 GlobalTimeStep on the IRQ stack: sp=%08X ra=%08X in_exc=%d\n", cpu->gpr[29], cpu->gpr[31],
                    psx_get_in_exception());
            psx_c374_dump("C376 sp guard", 96);
        }
    }
    start_heading_frame();                               /* C188: the start turn, frame-synchronous */
    c236_pre_physics();                                  /* C236: Driver 1's drowning off in the Driver 2 cities */
    c249_frame();                                        /* C249: Driver 2's smash debris colour in the D2 cities */
    c606d_frame();                                       /* C606 debris (#199, CHI_C606D): Driver 2's shard sizes / colours */
    c603_frame();                                        /* C603 (#201): Driver 2's smash flight limit (player level; CHI_C603, default off) */
    c5_timestep();                                       /* #191: no new cheats in an attract demo */
    c627_timestep();                                     /* #204: round-3 cheats off in a demo; C630 HORN JUMP, C631 FREEZE TIMER (D1) */
    c642_timestep();                                     /* #215 C642 MIRROR: off in an attract demo */
    c861_timestep();                                     /* C861 (#370) NO DROWNING: DrawCar's centre-test words (CHI_C861) */
    c876_timestep();                                     /* C876 (#371) RETURN TO FAULTS: L1 drops the ground (CHI_C876) */
    c267_frame();                                      /* C267: Driver 2's gravity (x1.32) in the D2 cities */
    c235_frame();                                        /* C235: Chicago's lifting bridges (timers, leaf models) */
    c326_frame();                                        /* C326 (#404) test aid only (CHI_C326_TEST) */
    c409_frame();                                        /* C409 (#404): Driver 2's dent depth (CHI_C409, D2 cities) */
    c492_frame();                                        /* C492 (#171): Driver 2's wall-barrier push rule (CHI_C492, D2 cities) */
    m859_frame();                                       /* C859 (#360): an MP arena row's minimap shows only its arena (CHI_C859) */
    c240_frame();                                       /* C240: Driver 2's free-roam events (trains, wheel, boats) */
    c530_begin();                                        /* C530 (#183): this frame's gTannerActionNeeded starts at 0 */
    u2_frame_entry();                                    /* C268 U1: one Driver 2 mission frame (CHI_U2=1 + an armed mission only) */
    c528_frame();                                        /* C528 / C529 (#183): Driver 2's Take a Ride secret cars (default off) */
    c587_frame();                                        /* C587 (#195): Driver 2's Take a Ride switches / doors (CHI_C587, default off) */
    c590_power_frame();                                  /* C590 (#195): Havana's 'I have the power' easter egg (CHI_C590_POWER, default off) */
    u2_lorry_dummy_frame();                              /* C316 (#98): Driver 2's hidden LORRY placement off the map (Chicago) */
    c294_frame();                                        /* C294: Driver 2's cop speed x 1.32 in the D2 cities (after the mission's cop words) */
    c755_frame();                                        /* C755 (#276): Driver 2's cop cut-off (live pursuers only, power 2048; CHI_C755) */
    c237_frame();                                        /* C237: Driver 2's cop map + pursuing cops' targets */
    c204_timestep();                                     /* C204: the parked car joins the physics (option on only) */
    c274_frame();                                        /* C274: Driver 2's pavements for the peds (CHI_C274, D2 cities) */
    {
        int city = c129_mode() == 1 ? c129_city_sync() : -1;
        chi_c507_begin();                                /* C507: marks of this frame's C129 control pass (none = off) */
        c686_pre(city);                                  /* C686 (#239): the parked cap before phase 3's PingIns */
        if (city >= 0) c129_phase3_frame(city);
        c686_frame(city);                                /* C686 (#239, CHI_C686): no parked traffic under NIGHTMARE / HELL */
        c239_rb_frame();                                 /* C239 (#91, CHI_C239_RB): Driver 2's roadblocks (D2 cities) */
        if (city >= 0) u2_lead_frame();                  /* C268 #90: Driver 2's lead AI (CHI_U2_LEADAI, D2 missions only) */
        chi_c222_rest_frame(city >= 0);                  /* C222 (CHI_C222): Driver 2's rest rule for the Driver 2-driven cars */
    }
    c162_lift_frame();                                   /* C188: after the spawns / placements, before the physics */
    c200_specials_frame();                               /* C200: specials swap / spawn table / palette, frame-synchronous */
    c628_d1_frame();                                     /* C628 r2 (#205): the ALL BUSES bus in the Driver 1 cities (CHI_C628) */
    c637_frame();                                        /* C637 (#208): bus cars palette 0 (CHI_C637) */
    c638_pen_frame();                                    /* C638 (#208) test aid CHI_C638_PEN (inert without it) */
    c666_pen_frame();                                    /* C666 (#224) test aid CHI_C666_PEN (inert without it) */
    c200_log(0);                                         /* C200 test aid */
}
static void u2_post_physics(void);                        /* C268 #79 (chicago/u2/u2_plugin.c): the chase stream car */
static void c796d_post(void);                             /* C796 (a) (#318, chicago/u2/u2_c796d.c): Driver 2's physics on Rio's M35 ship (CHI_C796_D2PHYS) */
static void c129_post_physics_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address; g_psx_c999_step = 0;
    c796d_post();                                        /* C796 (a) (#318): first - the sim's state over Driver 1's step (CHI_C796_D2PHYS) */
    c718_post_entry(cpu, address);                       /* C718 (#266): Driver 2 gears for a Driver 2 car (first: right after StepCars) */
    c787_post_physics();                                 /* C787 (#305): Driver 2 burnout words for a Driver 2 car (CHI_C787) + log aid */
    c200_log(1);                                         /* C200 test aid (before the caps / Nightmare's pass) */
    c569_chaos_frame();                                  /* #191 C569 CHAOS (before the C180 caps) */
    c628_d1_post_physics();                              /* C628 r2 (#205): no Driver 1 damage texture shift on the bus */
    c637_post_physics();                                 /* C637 (#208): the same for the buses in models 1..4 */
    c180_post_physics();                                 /* C180 ping pong caps (any city) */
    c236_post_physics();                                 /* C236: Driver 2's water damage / deep-water end (player) */
    c204_post_physics();                                 /* C204 on foot: one Tanner game frame (option on only) */
    if (c876_on()) c876_unborrow();                      /* C876 (#371): the last ground answer's borrowed words back */
    c691_frame();                                        /* #238 C691 GTA VIEW: the top-down camera (after Tanner) */
    c701_garage_frame();                                 /* #255 C701 part B: the beta garage's camera (CHI_C701_GARAGE) */
    u2_post_physics();                                   /* C268 #79: chase stream car after physics (CHI_U2 only) */
    if (c190_nm_frame()) nightmare_frame();              /* C190: Nightmare's per-frame pass at a fixed point of the frame */
    {   /* C190 test aid CHI_C190_FLOG=1: one line per game frame (any city) = frame, player x / y / z / heading, a hash of
         * every car struct, to diff a live run against its replay (first frame that differs) */
        static int fl = -1; static uint32_t lf = 0xFFFFFFFFu;
        if (fl < 0) { const char* e = getenv("CHI_C190_FLOG"); fl = e && *e == '1' ? 1 : e && *e == '2' ? 2 : 0; }   /* 2 = + C190X (#88) */
        uint32_t fc = psx_mod_read_word(0x800970D8u);
        {   /* #224 test aid CHI_C190_RAMF=f1:f2:..: the whole RAM 0x80010000..0x80200000 after the physics of those game frames ->
             * c190_<pass>_f<f>.bin in the cwd (pass counts frame-counter restarts: 1 = live, 2 = replay) */
            static const char* rf = (const char*)1; static uint32_t pass, lfc2 = 0xFFFFFFFFu;
            if (rf == (const char*)1) rf = getenv("CHI_C190_RAMF");
            if (rf && fc != lfc2) {
                if (fc < lfc2 || lfc2 == 0xFFFFFFFFu) pass++;
                lfc2 = fc;
                for (const char* e = rf; e && *e; e = strchr(e, ':') ? strchr(e, ':') + 1 : NULL)
                    if ((uint32_t)atoi(e) == fc) {
                        char pth[64]; snprintf(pth, sizeof pth, "c190_%u_f%u.bin", (unsigned)pass, (unsigned)fc);
                        FILE* fo = fopen(pth, "wb");
                        if (fo) { for (uint32_t a = 0x80000000u; a < 0x80200000u; a += 4u) { uint32_t w = psx_mod_read_word(a); fwrite(&w, 4, 1, fo); } fclose(fo); }
                    }
            }
        }
        if (fl && fc != lf) {
            lf = fc;
            static int nc = 0;                           /* C579 (#192) test aid: CHI_C190_FLOGN=25 hashes cars 0..24 (Driver 1's mission car 23) */
            if (!nc) { const char* e = getenv("CHI_C190_FLOGN"); nc = e && atoi(e) > 20 && atoi(e) <= 25 ? atoi(e) : 20; }
            uint32_t h[25];
            for (uint32_t c = 0; c < (uint32_t)nc; c++) {
                uint32_t a = 2166136261u;
                /* C200: +0x16 = the MATRIX pad halfword (never read): a fresh car's matrix is written whole (pad = a stale
                 * 0x266) inside the physics live but by a later path in a replay (director camera); m22 below it is kept */
                for (uint32_t o = 0; o < 0x58u; o += 4u) { uint32_t w = psx_mod_read_word(0x8009B0A4u + c * 0x18Cu + o); if (o == 0x14u) w &= 0xFFFFu; a ^= w; a *= 16777619u; }   /* physics state: matrix, position, velocity, spin */
                h[c] = a;
            }
            char b[512]; int k = snprintf(b, sizeof b, "driver.chicago: C190F f%u p %d %d %d %d |", (unsigned)fc,
                                          (int)psx_mod_read_word(0x8009B0BCu), (int)psx_mod_read_word(0x8009B0C0u),
                                          (int)psx_mod_read_word(0x8009B0C4u), (int)psx_mod_read_word(0x8009B19Cu));
            for (int c = 0; c < nc && k < 480; c++) k += snprintf(b + k, sizeof b - (size_t)k, " %08x", h[c]);
            fprintf(stdout, "%s\n", b);
            static int xlo = -1, xhi = -1;               /* #224 test aid CHI_C190_XWIN=lo:hi: the C190X raw words only in that frame window */
            if (xlo < 0) { const char* e = getenv("CHI_C190_XWIN"); xlo = 0; xhi = 0; if (e && sscanf(e, "%d:%d", &xlo, &xhi) == 2) fl = 2; else xlo = xhi = 0; }
            if (fl == 2 && (!xhi || ((int)fc >= xlo && (int)fc <= xhi))) {   /* #88 test aid (C295P / C296): per car the raw physics words, a hash of the rest of the struct and of its
                              * AI record (0x80098900 + 0x50 * car), to see which state of a diverging traffic car splits first */
                static char x[8192];
                int q = snprintf(x, sizeof x, "driver.chicago: C190X f%u", (unsigned)fc);
                for (uint32_t c = 1; c < 20u && q < 8000; c++) {
                    uint32_t base = 0x8009B0A4u + c * 0x18Cu, hr = 2166136261u, ha = 2166136261u;
                    for (uint32_t o = 0x58u; o < 0x18Cu; o += 4u) { hr ^= psx_mod_read_word(base + o); hr *= 16777619u; }
                    for (uint32_t o = 0; o < 0x50u; o += 4u) { ha ^= psx_mod_read_word(0x80098900u + 0x50u * c + o); ha *= 16777619u; }
                    q += snprintf(x + q, sizeof x - (size_t)q, " |%u", (unsigned)c);
                    for (uint32_t o = 0x18u; o < 0x58u && q < 8000; o += 4u) q += snprintf(x + q, sizeof x - (size_t)q, " %x", (unsigned)psx_mod_read_word(base + o));
                    q += snprintf(x + q, sizeof x - (size_t)q, " r%x a%x", (unsigned)hr, (unsigned)ha);
                    static int xcar = -1;                /* #224 (XWIN + CHI_C190_XCAR=n): car n's whole struct 0x58..0x188, raw */
                    if (xcar < 0) { const char* e = getenv("CHI_C190_XCAR"); xcar = e ? atoi(e) : 0; }
                    if (xhi && (int)c == xcar) {
                        q += snprintf(x + q, sizeof x - (size_t)q, " w");
                        for (uint32_t o = 0x58u; o < 0x18Cu && q < 8000; o += 4u)
                            q += snprintf(x + q, sizeof x - (size_t)q, "%s%x", o == 0x58u ? "" : ",", (unsigned)psx_mod_read_word(base + o));
                    }
                }
                {   /* C296: Driver 1's cop director inputs (FUN_80064A64): felony, request counter / flag, cops, limits, wanted base,
                     * player record state / count, felony scale, cops-on, threshold */
                    static const uint32_t dw[] = { 0x80097708u, 0x80096FC8u, 0x80096FF4u, 0x80097764u, 0x80097714u, 0x80097760u,
                                                   0x80096E64u, 0x80099148u, 0x80099140u, 0x800C4C84u, 0x800976F8u, 0x800C4C98u };
                    q += snprintf(x + q, sizeof x - (size_t)q, " |D");
                    for (uint32_t k = 0; k < sizeof dw / sizeof dw[0] && q < 8100; k++) q += snprintf(x + q, sizeof x - (size_t)q, " %x", (unsigned)psx_mod_read_word(dw[k]));
                    uint32_t hp = 2166136261u;   /* C296: the 20 Driver 1 ped records (C274_PEDS, 0x58 each) */
                    for (uint32_t k = 0; k < 20u; k++) {   /* live records only (+0x3C & 0x10): free slots keep stale bytes */
                        uint32_t pp = C274_PEDS + 0x58u * k;
                        if (!(psx_mod_read_word(pp + 0x3Cu) & 0x10u)) continue;
                        for (uint32_t o = 0; o < 0x58u; o += 4u) { hp ^= psx_mod_read_word(pp + o); hp *= 16777619u; }
                    }
                    q += snprintf(x + q, sizeof x - (size_t)q, " %x", (unsigned)hp);
                    if (fc < 40u || (fc % 100u) == 0u) {   /* C296 (B): the live peds themselves (slot, x, z, type, flags, +0x40 word) */
                        static char pl[2048];
                        int pq = snprintf(pl, sizeof pl, "driver.chicago: C190P2 f%u", (unsigned)fc);
                        for (uint32_t k = 0; k < 20u && pq < 1900; k++) {
                            uint32_t pp = C274_PEDS + 0x58u * k, fl2 = psx_mod_read_word(pp + 0x3Cu);
                            if (!(fl2 & 0x10u)) continue;
                            pq += snprintf(pl + pq, sizeof pl - (size_t)pq, " |%u %d %d t%u f%x w%x d%x s%x", (unsigned)k, (int)psx_mod_read_word(pp),
                                           (int)psx_mod_read_word(pp + 8u), (unsigned)psx_mod_read_byte(pp + 0x56u), (unsigned)fl2,
                                           (unsigned)psx_mod_read_word(pp + 0x40u), (unsigned)psx_mod_read_word(pp + 0x18u), (unsigned)psx_mod_read_word(pp + 0x1Cu));
                        }
                        pq += snprintf(pl + pq, sizeof pl - (size_t)pq, " | n %u pf %u seats %x cur %u", (unsigned)psx_mod_read_word(0x800976C0u), (unsigned)psx_mod_read_word(0x800970D0u), (unsigned)psx_mod_read_word(0x800976CCu), (unsigned)psx_mod_read_word(0x800976B8u));
                        fprintf(stdout, "%s\n", pl);
                    }
                }
                fprintf(stdout, "%s\n", x);
            }
            if (fc < 40u) {   /* first frames: AI record state / slot bytes + used chaser slots */
                k = snprintf(b, sizeof b, "driver.chicago: C190R f%u", (unsigned)fc);
                for (uint32_t i = 0; i < 12u; i++)
                    k += snprintf(b + k, sizeof b - (size_t)k, " %u/%u", (unsigned)psx_mod_read_byte(0x80098950u + 0x50u * i + 1u),
                                  (unsigned)psx_mod_read_byte(0x80098950u + 0x50u * i + 5u));
                {
                    static const uint32_t gw[] = { 0x80097708u, 0x80097740u, 0x80096870u, 0x800976F8u, 0x80097744u, 0x8009770Cu,
                                                   0x80097764u, 0x80096E60u, 0x80097710u };
                    k += snprintf(b + k, sizeof b - (size_t)k, " | g");
                    for (uint32_t g = 0; g < sizeof gw / sizeof gw[0]; g++) k += snprintf(b + k, sizeof b - (size_t)k, " %x", (unsigned)psx_mod_read_word(gw[g]));
                }
                k += snprintf(b + k, sizeof b - (size_t)k, " | slots ");
                for (uint32_t s = 0; s < NM_SLOTS && s_nm_slots; s++)
                    k += snprintf(b + k, sizeof b - (size_t)k, "%c", psx_mod_read_word(s_nm_slots + s * NM_STRIDE + 0x78Cu) ? '1' : '0');
                fprintf(stdout, "%s\n", b);
            }
            static int dr = -2, d0, d1;   /* CHI_C190_DUMP=rec:f0:f1 = that AI record's chaser slot + record + car, per frame */
            if (dr == -2) { const char* e = getenv("CHI_C190_DUMP"); dr = -1; if (e && sscanf(e, "%d:%d:%d", &dr, &d0, &d1) != 3) dr = -1; }
            if (dr >= 0 && (int)fc >= d0 && (int)fc <= d1 && s_nm_slots) {
                uint32_t rec = 0x80098950u + 0x50u * (uint32_t)dr, sl = psx_mod_read_byte(rec + 5u);
                static char big[16384];
                int q = snprintf(big, sizeof big, "driver.chicago: C190D f%u rec", (unsigned)fc);
                for (uint32_t o = 0; o < 0x50u; o += 4u) q += snprintf(big + q, sizeof big - (size_t)q, " %x", (unsigned)psx_mod_read_word(rec + o));
                q += snprintf(big + q, sizeof big - (size_t)q, " | car");
                for (uint32_t o = 0; o < 0x18Cu; o += 4u) q += snprintf(big + q, sizeof big - (size_t)q, " %x", (unsigned)psx_mod_read_word(0x8009B0A4u + ((uint32_t)dr + 1u) * 0x18Cu + o));
                q += snprintf(big + q, sizeof big - (size_t)q, " | slot");
                for (uint32_t o = 0; sl && o < NM_STRIDE && q < 16000; o += 4u) q += snprintf(big + q, sizeof big - (size_t)q, " %x", (unsigned)psx_mod_read_word(s_nm_slots + (sl - 1u) * NM_STRIDE + o));
                fprintf(stdout, "%s\n", big);
                if ((int)fc <= d0 + 2) {   /* gp area + player car, for a whole-state diff */
                    q = snprintf(big, sizeof big, "driver.chicago: C190G f%u", (unsigned)fc);
                    for (uint32_t a = 0x80096770u; a < 0x80097A00u && q < 16300; a += 4u) q += snprintf(big + q, sizeof big - (size_t)q, " %x", (unsigned)psx_mod_read_word(a));
                    fprintf(stdout, "%s\n", big);
                    q = snprintf(big, sizeof big, "driver.chicago: C190H f%u", (unsigned)fc);   /* 1 KB chunk hashes of 0x80080000.. */
                    for (uint32_t a = 0x80080000u; a < 0x80100000u && q < 16300; a += 0x400u) {
                        uint32_t hh = 2166136261u;
                        for (uint32_t o = 0; o < 0x400u; o += 4u) { hh ^= psx_mod_read_word(a + o); hh *= 16777619u; }
                        q += snprintf(big + q, sizeof big - (size_t)q, " %x", (unsigned)hh);
                    }
                    fprintf(stdout, "%s\n", big);
                    q = snprintf(big, sizeof big, "driver.chicago: C190P f%u", (unsigned)fc);
                    for (uint32_t a = 0x800C4C00u; a < 0x800C4E40u; a += 4u) q += snprintf(big + q, sizeof big - (size_t)q, " %x", (unsigned)psx_mod_read_word(a));
                    fprintf(stdout, "%s\n", big);
                }
            }
        }
    }
    if (c129_mode() != 2) return;
    int city = c129_city_sync();
    if (city < 0) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == s_c129_fc) return;                    /* once per game frame */
    s_c129_fc = fc;
    c129_frame();
    for (uint32_t i = 0; i < 22u; i++) {
        uint32_t rec = C129_REC + 0x50u * i;
        uint32_t st = psx_mod_read_byte(rec + 1u), model = psx_mod_read_byte(rec + 0x10u);
        uint32_t car = C129_CARS + ((uint32_t)psx_mod_read_byte(rec) + 1u) * 0x18Cu;
        if (s_c129_on[i] && st != C129_STATE) { c129_detach((int)i); s_c129_on[i] = 0; s_c129_lost++; }
        if (!s_c129_on[i]) {
            if (st != 2u || model < 2u || model > 5u) continue;
            if (u2_rec_reserved((int)i)) { psx_mod_write_byte(rec + 1u, 1u); continue; }   /* C268: a D2 mission car stays parked */
            int32_t x = (int32_t)psx_mod_read_word(car + 0x18u), z = (int32_t)psx_mod_read_word(car + 0x20u);
            int32_t h = (int32_t)psx_mod_read_word(car + 0xF8u) & 4095;
            int ox, oz, od, road, lane;
            if (!c129_attach((int)i, c129_to_d2(x, 0), c129_to_d2(z, 1), h, 3000, &ox, &oz, &od, &road, &lane)) {
                s_c129_fail++;
                continue;
            }
            s_c129_on[i] = 1; s_c129_att++;
            s_c129_spd[i] = c129_speed_limit((int)i) / 2;
            s_c129_pos[i][0] = c129_to_d1(ox, 0); s_c129_pos[i][1] = c129_to_d1(oz, 1);
            psx_mod_write_byte(rec + 1u, (uint8_t)C129_STATE);
            psx_mod_write_word(car + 0x18u, (uint32_t)s_c129_pos[i][0]);
            psx_mod_write_word(car + 0x20u, (uint32_t)s_c129_pos[i][1]);
            psx_mod_write_word(car + 0x24u, (uint32_t)(s_c129_pos[i][0] << 4));
            psx_mod_write_word(car + 0x2Cu, (uint32_t)(s_c129_pos[i][1] << 4));
            c129_set_yaw(car, od);
            if (s_c129_att <= 8u)
                fprintf(stdout, "driver.chicago: C129 attach rec %u model %u road %#x lane %d (moved %d)\n", i, model, road, lane,
                        (int)lround(hypot((double)(s_c129_pos[i][0] - x), (double)(s_c129_pos[i][1] - z))));
            continue;
        }
        {   /* knocked (the player / another car hit it, physics moved it far off the commanded spot): Driver 2 stops a
             * confused civilian; here the car goes back to Driver 1's physics as a parked car (state 1) */
            int32_t px = (int32_t)psx_mod_read_word(car + 0x18u), pz = (int32_t)psx_mod_read_word(car + 0x20u);
            int32_t ex = s_c129_pos[i][0], ez = s_c129_pos[i][1];
            if ((int64_t)(px - ex) * (px - ex) + (int64_t)(pz - ez) * (pz - ez) > (int64_t)600 * 600) {
                c129_detach((int)i); s_c129_on[i] = 0; s_c129_lost++;
                psx_mod_write_byte(rec + 1u, 1u);
                continue;
            }
        }
        int lim = c129_speed_limit((int)i);
        if (s_c129_spd[i] < lim) s_c129_spd[i] += 2;
        if (s_c129_spd[i] > lim) s_c129_spd[i] -= 4;
        if (s_c129_spd[i] < 0) s_c129_spd[i] = 0;
        int ox, oz, od, road, lane, ctrl;
        if (!c129_step((int)i, s_c129_spd[i], &ox, &oz, &od, &road, &lane, &ctrl)) {
            c129_detach((int)i); s_c129_on[i] = 0; s_c129_lost++;
            psx_mod_write_byte(rec + 1u, 1u);          /* confused: parked (Driver 1's state 1, FUN_80013D88 idles it) */
            continue;
        }
        int32_t nx = c129_to_d1(ox, 0), nz = c129_to_d1(oz, 1);
        int32_t vx = nx - s_c129_pos[i][0], vz = nz - s_c129_pos[i][1];
        s_c129_pos[i][0] = nx; s_c129_pos[i][1] = nz;
        psx_mod_write_word(car + 0x18u, (uint32_t)nx);
        psx_mod_write_word(car + 0x20u, (uint32_t)nz);
        psx_mod_write_word(car + 0x24u, (uint32_t)(nx << 4));
        psx_mod_write_word(car + 0x2Cu, (uint32_t)(nz << 4));
        psx_mod_write_word(car + 0x40u, (uint32_t)(vx << 12));
        psx_mod_write_word(car + 0x48u, (uint32_t)(vz << 12));
        psx_mod_write_word(car + 0x50u, 0u);           /* no yaw spin from physics: the path sets the heading */
        c129_set_yaw(car, od);
    }
    static uint32_t vb;
    if (++vb % 1800u == 0u)
        fprintf(stdout, "driver.chicago: C129 attached %u, not on a D2 lane %u, released %u\n", s_c129_att, s_c129_fail, s_c129_lost);
}

static void c270_selftest_entry(struct CPUState* cpu, uint32_t address) { (void)cpu; (void)address; }   /* C270 test switch */
#include "chicago/u2/u2_plugin.c"   /* C268 U1: Driver 2 story missions (CHI_U2=1, default off) */
#include "chicago/c562/c562_spawn.c"   /* C560 / C561 / C562 (#189): one car list, cars in Select Mission, start points (default off) */
#include "chicago/m353/m353_maps.c"      /* #353 MAPS: Driver 2's multiplayer maps as their own sets + page (CHI_353_MP, default off) */
#include "chicago/c833/c833_paint.c"   /* C833 / C834 (#350): the player car's paint in Free Ride / Survival (default off) */
#include "chicago/c838/c838_start.c"   /* C838 (#354): Chicago / Havana start car = Driver 2's Take a Drive car (default off) */
#include "chicago/c705/c705_music.c"  /* C705 (#254): beta menu music (package CHI_C705, Mods beta music) */
#include "chicago/c706/c706_classic.c"   /* C706 (#256): beta skies in classic levels (CHI_C706_CLASSIC, default off) */
#include "chicago/c701/c701_pick.c"    /* C701 (#251): Undercover answerphone car pick, part A (CHI_C701, default off) */
#include "chicago/c239/c239_roadblock.c"   /* C239 (#91): Driver 2's roadblocks (CHI_C239_RB, default off) */
#include "chicago/c358/c358_replaycam.c" /* C358 (#116): replay / director chase camera per car (CHI_C358, default off) */
#include "chicago/c360/c360_director.c" /* C360 (#116): the Film Director in D2 cities (CHI_C360_ICONS / _EXIT, default off) */
#include "chicago/c373/c373_card.c"     /* C373 (#119): in-game card dialogs keep the font CLUT (CHI_C373, default off) */
#include "chicago/c287/c287_stamp.c" /* C287 (#86): the PRO stamp on the main menu (CHI_C287) */
#include "chicago/c857/c857_carousel.c" /* C857 (#367): car select carousel with pictures (CHI_C857, default off) */
#include "chicago/c873/c873_mapcard.c" /* C873 (#372): start-point map card (CHI_C873, default off) */
#include "chicago/c869/c869_colour.c"   /* C869 (#367): carousel colours, Up / Down (CHI_C869, default off) */
#include "chicago/c336/c336_lights.c"   /* C336 (#103): Driver 2's traffic-light cycle in D2 cities (CHI_C336, default off) */
#include "chicago/c916/c916_grid.c"      /* C916 (#423): the near grid ends on its corners (CHI_C916, default off) */
#include "chicago/c335/c335_coplight.c"   /* C335 (#103): Driver 2's cop light bar per city (CHI_C335, default off) */
#include "chicago/c851/c851_siren.c"      /* C851 (#361): emergency packs' own Driver 2 siren + lamp points (CHI_C851, default off) */
#include "chicago/c309/c309_demo.c"  /* C309 (#103): Driver 2 attract demos in the idle pool (CHI_C309) */
#include "chicago/c364/c364_look.c"  /* C364-C366 (#118): Driver 2 car lighting / headlight pools / light streaks (default off) */
#include "chicago/c383/c383_trainsnd.c" /* C383 (#126): Driver 2's El-train rumble (es_mobile; CHI_C383_SND, default off) */
#include "chicago/c528/c528_secret.c"   /* C528-C530 (#183): Driver 2's Take a Ride secret cars + Tanner's button press (default off) */
#include "chicago/c587/c587_interact.c" /* C587 (#195): Driver 2's Take a Ride switches / garage doors / gates (default off) */
#include "chicago/c590/c590_dormant.c"  /* C590 (#195): dormant Driver 2 content (foam, easter egg, seats, ambience; default off) */
#include "chicago/u2/u2_c590amb.c"     /* C590 D5 (#198 r3): Driver 2's city ambience zones, rule B (CHI_C590_AMB; default off) */
#include "chicago/c603/c603_smash.c"    /* C603 (#201): smashed objects fly in the Driver 2 tunnels / low areas (default off) */
#include "chicago/c676/c676_siren.c"    /* C676 (#239): a Driver 2 police pack's own siren in Driver 1 maps (CHI_C676, default off) */
#include "chicago/c902/c902_guards.c"   /* C902 (#401): log-only guards: primitive buffer fill, level heap end (CHI_C902, default off) */
#include "chicago/c682/c682_parkcop.c"  /* C682 (#239): Driver 2's parked police cars (PingInCivCar slot 12; CHI_C682, default off) */
#include "chicago/c686/c686_noparked.c"  /* C686 (#239): no parked traffic under NIGHTMARE / HELL (CHI_C686, default off) */
#include "chicago/c656/c656_tiles.c"     /* C656 / C740 / C738 (#278 helper): Driver 2 tile back-face cull / per-polygon far slots / C655 spike guard (default off) */
/* C419 (Infrastructure #142, 14.11., return-to-menu / load audit): host caches keyed by guest ADDRESSES that a new level can
 * reuse for other data (the C42M buffer s_pbuf, the model slots) are dropped at every parse (game / replay / demo start), so
 * the first draw of the new level rebuilds them from its own models: R33's low-model texture list (s_lod_model: wrong far-car
 * CLUTs after another city / time), C364's GT bitmap per slot (s_c364_gtkey: model address ^ polygon count), the C42 r3 wheel
 * size cache. Driver 2 rebuilds every per-model table at its level load (LoadCarModels / FixCarCos). Host-only, no guest
 * write. CHI_C419 (runtime, default OFF until tested). */
/* C436 (Infrastructure #142, 14.11.; Strategy GO 14.11.: user rule 'a reasonable amount of traffic still spawning, not reduced to a
 * high degree' = BEYOND Driver 2). During a Driver 2 stream chase (M2 / 4 / 6 / 10 / 11 / 13 / 18 / 19 / 26 / 38) Driver 2 pings in
 * ONLY the CUT sub's recorded pings (civ_ai.c PingInCivCar + replays.c GetPingInfo; C353); with the user's path guard that left
 * ~2.6 civilians near the player vs ~6 in a free ride (runner c436_traffic). Here, on frames with NO recorded ping due, an
 * ordinary PingIn round the player (Driver 2's free-roam PingInCivCar: Random2 lane / model / paint of the game frame) is
 * added while fewer than C436_TARGET civilians are within 20000 (D1) of the player, at most one per CHI_C436_RATE (2) game
 * frames, never while an in-game cutscene plays (kp_state 2), only while fewer than CHI_C436_CAP (12) records live (1 kept free for the recorded pings:
 * the recorded traffic stays identical) and never in the chase path (u2_c353_spawn_ok, the C353 guard). Deterministic (guest
 * words + the game frame). CHI_C436 (runtime, default OFF until tested); CHI_C436_TARGET (default 8). Host-only like C353
 * (M8: the same count + PingIn in the guest picker). */
static int c436_extra_ok(int live, int32_t px, int32_t pz) {
    static int on = -1, tgt = 8, rate = 2, cap = 12;
    if (on < 0) {
        const char* e = getenv("CHI_C436"); on = e && *e == '1';
        e = getenv("CHI_C436_TARGET"); if (e && atoi(e) > 0) tgt = atoi(e);
        e = getenv("CHI_C436_RATE"); if (e && atoi(e) > 0) rate = atoi(e);   /* one extra per <rate> game frames (default 2) */
        e = getenv("CHI_C436_CAP"); if (e && atoi(e) > 0 && atoi(e) <= 13) cap = atoi(e);   /* live records below (default 12) */
    }
    if (!on || !s_u2_run || s_u2.magic != U2_MAGIC || !c353_active() || s_u2.kp_state == 2 || live >= cap) return 0;
    if (psx_mod_read_word(0x800970D8u) % (uint32_t)rate) return 0;
    int n = 0;
    for (uint32_t i = 0; i < 22u; i++) {
        uint32_t rec = C129_REC + 0x50u * i, car = C129_CARS + 0x18Cu * (i + 1u);
        if (!psx_mod_read_byte(rec + 1u) || psx_mod_read_byte(rec + 5u)) continue;
        int64_t dx = (int32_t)psx_mod_read_word(car + 0x18u) - px, dz = (int32_t)psx_mod_read_word(car + 0x20u) - pz;
        if (dx * dx + dz * dz <= 20000LL * 20000LL) n++;
    }
    return n < tgt;
}
/* C436 round 3 (Infrastructure #146, 15.11.; Strategy 15.11.: mean 5-6 near the player; closer than Driver 2's ring ONLY where the
 * camera cannot see the car; traffic always matches its scripted drive = deterministic per chase variant). For every extra /
 * replacement PingIn: (1) the seed = the chase number (cs_sub, = #145's C437 variant when on) and the mission frame, never the
 * previous pings: Random2 frame = mission frame + 4099 x sub, the cookie ring search starts at (sub x 7 + mission frame) % 44;
 * (2) cookies whose direction from the player is outside the camera's view cone (the follow camera looks from 0x8008A8F0 at the
 * player; half angle acos(CHI_C436_VIEWCOS / 4096), default 1060 = 75 degrees) take the closer ring CHI_C436_NEAR x 2048 D2
 * (default 5 = 10240 D2 = 13.5k D1; Driver 2's own ring is 8 x 2048); (3) the placed lane point is checked again from the camera:
 * inside the cone and nearer than Driver 2's ring (16384 D2) = no spawn. Recorded CUT pings are never touched (this runs only on
 * the extra / replacement path). CHI_C436_NEAR=0 = #142's rule (Driver 2's ring everywhere). Host-only (M8: the same ring
 * choice in the guest picker; the camera words are guest words). */
static int s_c436_near = -1, s_c436_cos = 1060;
static int32_t s_c436_cx, s_c436_cz, s_c436_fx, s_c436_fz;
static int c436_prep(int32_t px, int32_t pz) {
    if (s_c436_near < 0) {
        const char* e = getenv("CHI_C436_NEAR"); s_c436_near = e && *e ? atoi(e) : 5;
        if (s_c436_near < 0 || s_c436_near > 8) s_c436_near = 5;
        e = getenv("CHI_C436_VIEWCOS"); if (e && *e) s_c436_cos = atoi(e);
    }
    if (!s_u2_run || s_u2.magic != U2_MAGIC) return 0;
    int32_t sub = s_u2.cs_sub & 0xFF, mf = s_u2.frame;
    c129_set_frame(mf + 4099 * sub);
    s_c436_cx = (int32_t)psx_mod_read_word(0x8008A8F0u); s_c436_cz = (int32_t)psx_mod_read_word(0x8008A8F8u);
    double fx = (double)px - s_c436_cx, fz = (double)pz - s_c436_cz, l = sqrt(fx * fx + fz * fz);
    if (l < 500.0) {                                          /* in-car / close camera: the car's own forward */
        fx = (int16_t)psx_mod_read_half(0x8009B0A4u + 8u); fz = (int16_t)psx_mod_read_half(0x8009B0A4u + 0x14u); l = sqrt(fx * fx + fz * fz);
        s_c436_cx = px; s_c436_cz = pz;
    }
    if (l < 1.0) { fx = 0; fz = 1; l = 1; }
    s_c436_fx = (int32_t)lround(fx * 4096.0 / l); s_c436_fz = (int32_t)lround(fz * 4096.0 / l);
    /* the ring search starts at a cookie derived from (sub, frame); CHI_C436_FWD (default 1): every second extra starts within
     * +-4 cookies (+-33 deg) of the view direction (Driver 2's ring ahead = just outside the view, the moving player meets the
     * car), the others anywhere round the player (behind / beside: the closer ring) */
    static int fwd = -1;
    if (fwd < 0) { const char* e = getenv("CHI_C436_FWD"); fwd = !(e && *e == '0'); }
    int ck = (int)((sub * 7 + mf) % 44);
    if (fwd && ((sub + (mf >> 1)) & 1) == 0) {
        int cf = (int)lround(atan2((double)s_c436_fx, (double)s_c436_fz) * 44.0 / (2.0 * 3.14159265358979));
        ck = ((cf + (sub * 3 + mf) % 9 - 4 - 1) % 44 + 88) % 44;   /* the loop steps once before its first try */
    }
    c129_set_c436_ping(s_c436_near, s_c436_fx, s_c436_fz, s_c436_cos, ck);
    return 1;
}
static void c436_done(void) { c129_set_c436_ping(0, 0, 0, 0, -1); }
/* 1 = the placed point (D2) lies inside the camera's view cone nearer than Driver 2's ring */
static int c436_visible(const int* pos) {
    double dx = c3_d1(pos[0], 0) - (double)s_c436_cx, dz = c3_d1(pos[2], 1) - (double)s_c436_cz, d = sqrt(dx * dx + dz * dz);
    if (d >= 16384.0 * 1.32) return 0;
    return (dx * s_c436_fx + dz * s_c436_fz) > (double)s_c436_cos * d;
}
/* C436 test aid (CHI_C436_POP=1, runner c436_traffic): every car Driver 1 makes during a stream chase is checked on the frame it
 * appears: distance from the render camera 0x8008A8F0, horizontal angle off the view direction (camera -> player), screen x
 * 256 + scr_z x tan(angle) (scr_z 0x800970E4), and whether it was one of C436's extras (placed within 2048 D2 of a noted point).
 * 'inview' = |angle| < atan(256 / scr_z) + 5 deg and nearer than 20000 D1 (Driver 1's / Driver 2's car view). Log only. */
static int c436_pop_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C436_POP"); v = e && *e == '1'; } return v; }
static int s_c436_px[16][2], s_c436_pn;
static void c436_pop_note(const int* pos) {
    if (!c436_pop_on()) return;
    s_c436_px[s_c436_pn & 15][0] = pos[0]; s_c436_px[s_c436_pn & 15][1] = pos[2]; s_c436_pn++;
}
static void c436_pop_check(uint32_t c, int32_t x1, int32_t z1) {
    if (!c436_pop_on() || !s_u2_run || s_u2.magic != U2_MAGIC || !c353_active()) return;
    int extra = 0, x2 = c3_d2(x1, 0), z2 = c3_d2(z1, 1);
    for (int k = 0; k < 16 && k < s_c436_pn; k++)
        if (abs(s_c436_px[k][0] - x2) < 2048 && abs(s_c436_px[k][1] - z2) < 2048) extra = 1;
    int32_t cx = (int32_t)psx_mod_read_word(0x8008A8F0u), cz = (int32_t)psx_mod_read_word(0x8008A8F8u);
    int32_t px = (int32_t)psx_mod_read_word(0x8009B0A4u + 0x18u), pz = (int32_t)psx_mod_read_word(0x8009B0A4u + 0x20u);
    double fx = (double)px - cx, fz = (double)pz - cz, fl = sqrt(fx * fx + fz * fz);
    if (fl < 500.0) { fx = (int16_t)psx_mod_read_half(0x8009B0A4u + 8u); fz = (int16_t)psx_mod_read_half(0x8009B0A4u + 0x14u); fl = sqrt(fx * fx + fz * fz); }
    if (fl < 1.0) { fx = 0; fz = 1; fl = 1; }
    double dx = (double)x1 - cx, dz = (double)z1 - cz, d = sqrt(dx * dx + dz * dz);
    double ang = atan2(fx * dz - fz * dx, fx * dx + fz * dz) * 180.0 / 3.14159265358979;   /* + = to the left of the view */
    double scr = (int16_t)psx_mod_read_half(0x800970E4u); if (scr < 64) scr = 256;
    double half = atan(256.0 / scr) * 180.0 / 3.14159265358979;
    int sx = fabs(ang) < 89.0 ? (int)lround(256.0 - scr * tan(ang * 3.14159265358979 / 180.0)) : (ang > 0 ? -9999 : 9999);
    int inview = fabs(ang) < half + 5.0 && d < 20000.0;
    fprintf(stdout, "driver.chicago: C436 POP f%u car %u extra %d dist %d ang %d sx %d inview %d\n", (unsigned)psx_mod_read_word(0x800970D8u),
            (unsigned)c, extra, (int)d, (int)lround(ang), sx, inview);
}
static void c419_parse_reset(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C419"); on = e && *e == '1'; }
    if (!on) return;
    memset(s_lod_model, 0, sizeof s_lod_model); memset(s_lod_n, 0, sizeof s_lod_n);
    memset(s_c364_gtkey, 0, sizeof s_c364_gtkey);
}

/* C904 (Infrastructure #408, CHI_C904=1, runtime, default OFF): a slot of another Driver 2 city stopped the host for good. A state resumes
 * in the middle of a frame; until the next vblank (restore_vblank: 'level variant (state restore)') the plugins still had the city that
 * ran before. When that rest of the frame held a game step (GlobalTimeStep's C129 hook) and the state's game counter was AHEAD of the
 * last one seen, c3_restart_check saw no restart either: the cars kept the old city's routes (car_data[i].ai.c.targetRoute), stood
 * at the new city's places, and CivFindStation's loop (civ_ai.c, no bound) looked for the route piece under the car for ever.
 * Now the runtime calls this once per load, before the guest runs again, wherever in the frame the slot was saved:
 *   (1) C311's lent city word: the lend of the session that ends is dropped, one inside the state (DECK set + city 1: only Pro Miami
 *       has decks) is taken over, so the next hook puts Miami back;
 *   (2) the state's own city (asset set, day / night, MP set) from the variant word, as restore_vblank does later;
 *   (3) C240's event list (Chicago's trains, the mission / foam records): Driver 1's list pointer of city 3 (0x80089E90) is the state's
 *       own, 'installed' was the session's. A Chicago slot loaded from Rio was installed a second time over its own list, so that list
 *       became 'Driver 1's list' and the next Rio slot got Chicago's trains: FUN_8002E6B8 drew a record of a model Rio does not
 *       have, ran over the scratchpad into DMA 4 and 250 KB of sound RAM over the code. Now: when the two differ, Driver 1's
 *       own list goes back and the plugin installs afresh at the next game step;
 *   (4) C129: a counter that jumped forward restarts Driver 2's traffic state like one that went back (cars re-sync on their spots),
 *       also within one city. A rewind goes back: nothing changes there.
 *   (5) C42's special: which of the city's specials sits in model 5 was known to the host only. Rio's bus (8) stayed 'loaded' after a
 *       Havana slot with special 11: the next rebuild pointed the far model past 11's data and FUN_8002E230 drew garbage over
 *       the hardware registers. Now it is looked up in the state: model 5's own bytes against the city's asset.
 * Host-only (M8: no slots on the PS1). */
static uint32_t c904_special(void) {                      /* the number of the special in model 5; 0 = none of this city's */
    int t = (s_chi_night ? 1 : 0) + (s_lvl_xd && s_spc[2 + (s_chi_night ? 1 : 0)] ? 2 : 0);
    const uint8_t* a = s_spc[t]; uint32_t an = s_spc_n[t], m5 = psx_mod_read_word(0x800A1AC4u), cnt, blk;
    if (!a || an < 28u || (m5 >> 24) != 0x9Fu) return 0;
    memcpy(&cnt, a + 4, 4);
    uint32_t p = spc_first(a, an, &blk);
    for (uint32_t i = 0; i < cnt && p + 32 + 820 <= an; i++) {
        int32_t h[8]; memcpy(h, a + p, 32);
        const uint8_t* q = a + p + 32 + 820;
        uint32_t c = (uint32_t)h[2], j = 0;
        for (; j + 4u <= c; j += 4u) {
            uint32_t w; memcpy(&w, q + j, 4);
            if (j >= 0x10u && j <= 0x1Cu) w += m5;        /* spc_put_model's section pointers */
            if (psx_mod_read_word(m5 + j) != w) break;
        }
        if (j + 4u > c) return (uint32_t)h[0];
        p += 32 + 820 + ((c + 3u) & ~3u) + (((uint32_t)h[3] + 3u) & ~3u) + (((uint32_t)h[4] + 3u) & ~3u) + blk;
    }
    return 0;
}
extern void (*psx_state_loaded_cb)(void);
static void c904_state_loaded(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C904"); on = e && *e == '1'; }
    if (!on) return;
    s_c311_pending = 0;
    if (psx_mod_read_word(CITY_WORD) == 1u && psx_mod_read_word(0x800939ECu) != 0u) {
        s_c311_city = 0u; s_c311_corner = psx_mod_read_word(0x8009B0A4u + 0x8Cu) & ~1u; s_c311_pending = 1;
    }
    uint32_t w = psx_mod_read_word(VARIANT_WORD), fc = psx_mod_read_word(0x800970D8u), v0 = cur_variant();
    int set0 = s_assets_city;
    if (variant_switch("CHI_VARIANT_STATE") && (w >> 24) == 0x56u && psx_mod_read_word(CITY_WORD) == 3u)
        apply_variant(w & 0xFFFFFFu, "state loaded");
    if (cur_variant() != v0 || s_assets_city != set0) {
        fprintf(stdout, "driver.chicago: C904 the loaded state's city: variant %u -> %u, set %d -> %d, f%u (seen f%u)\n", (unsigned)v0,
                (unsigned)cur_variant(), set0, s_assets_city, (unsigned)fc, (unsigned)s_c3_seen);
        fflush(stdout);
    }
    uint32_t ev = psx_mod_read_word(0x80089E90u);           /* DAT_80089E84[3]: city 3's event list, in the exe 0x00089E68 */
    if ((ev >> 24) == 0x9Fu ? !s240_installed || ev != s240_list_addr : s240_installed) {
        if ((ev >> 24) == 0x9Fu) psx_mod_write_word(0x80089E90u, 0x00089E68u);
        s240_installed = 0; s240_visible = 0; s240_cam = -1;
        fprintf(stdout, "driver.chicago: C904 event list %08x of the loaded state: installed afresh\n", (unsigned)ev); fflush(stdout);
    }
    if (!s_c628_d1 && psx_mod_read_word(CITY_WORD) == 3u) {
        uint32_t sp = c904_special();
        if (sp != s_spc_cur) {
            const uint8_t *pt[3], *co, *zn; uint32_t mk, sz[3]; int32_t wh = 0;
            fprintf(stdout, "driver.chicago: C904 special of the loaded state: %u (was %u)\n", (unsigned)sp, (unsigned)s_spc_cur); fflush(stdout);
            s_spc_cur = sp; s_spc_valid = 0; s_spc_built_area = 0xFFFFFFFFu; s_spc_free = 0;
            if (sp && spc_entry(s_spc[(s_chi_night ? 1 : 0) + (s_lvl_xd && s_spc[2 + (s_chi_night ? 1 : 0)] ? 2 : 0)],
                                s_spc_n[(s_chi_night ? 1 : 0) + (s_lvl_xd && s_spc[2 + (s_chi_night ? 1 : 0)] ? 2 : 0)], sp, &mk, pt, sz, &wh, &co, &zn)) {
                s_spc_wheel = (uint32_t)wh; s_spc_mem[sp & 15u] = psx_mod_read_word(0x800A1AC4u); s_spc_valid = 1;
            }
        }
    }
    if (s_c3_seen != 0xFFFFFFFFu && fc > s_c3_seen) s_c3_seen = 0xFFFFFFFEu;   /* c3_restart_check: 'went back' */
}
#include "chicago/c907/c907_slots.c"   /* C907 (#408): slots saved after some play load in a fresh session (CHI_C907, default off) */
PSX_MOD_CONSTRUCTOR(driver_chicago_register) {
    psx_c907_fit_cb = c907_fit;                          /* C907: returns at once while CHI_C907 is off */
    psx_state_loaded_cb = c907_state_loaded;             /* C904: returns at once while CHI_C904 is off */
    u2_register();                                       /* C268 U1 (hooks return at once while CHI_U2 is off) */
    psx_mod_register_activation_plugin("driver.model-table", model_table_activate);
    psx_mod_register_vblank_plugin("driver.model-table", area_switch_guard_vblank);   /* also runs surface_select_vblank */
    psx_mod_register_function_entry_plugin("driver.model-table", AREA_TEXTURE_QUEUE, area_switch_entry);
    psx_mod_register_activation_plugin("driver.chicago-slot", chicago_slot_activate);    psx_mod_register_function_entry_plugin("driver.chicago-slot", MISSION_PARSE, mission_parse_entry);
    psx_mod_register_function_entry_plugin("driver.chicago-slot", 0x80079B00u, c308_vsync_entry);   /* C308 (#103): PRO stamp at FRONTEND's present */
    psx_mod_register_function_entry_plugin("driver.model-table", MAPHEIGHT_FN, d2sf_entry);
    psx_mod_register_function_entry_plugin("driver.model-table", FINDSURF_FN, d2sf_entry);
    psx_mod_register_function_entry_plugin("driver.model-table", 0x8003B208u, wheels_entry);
    psx_mod_register_function_entry_plugin("driver.model-table", 0x8002E230u, lod_entry);   /* R33: far-car palettes */
    psx_mod_register_function_entry_plugin("driver.model-table", 0x8001B720u, nightmare_spawn_entry);   /* C88 r3 */
    psx_mod_register_function_entry_plugin("driver.model-table", 0x8004C15Cu, c129_post_physics_entry);   /* C129 */
    psx_mod_register_function_entry_plugin("driver.model-table", 0x80016B24u, c129_spawn_pick_entry);   /* C129 phase 3 spawns */
    psx_mod_register_function_entry_plugin("driver.model-table", 0x8001BAC0u, c129_timestep_entry);     /* C129 phase 3 control */
    psx_mod_register_function_entry_plugin("driver.model-table", 0x8003FF0Cu, c326_entry);   /* C326 thin walls */
    psx_mod_register_function_entry_plugin("driver.model-table", 0x8003A698u, drawcar_entry);   /* C148 light sizes */
    {   /* C305 (#95): MINIS effects, host-side entry hooks (in game.toml mod_function_entry_funcs since the C305 window) */
        const char* e = getenv("CHI_C305");
        if (!(e && *e == '0')) {
            psx_mod_register_function_entry_plugin("driver.model-table", 0x80043FDCu, c305_light_entry);
            psx_mod_register_function_entry_plugin("driver.model-table", 0x80047A90u, c305_smoke_entry);
            psx_mod_register_function_entry_plugin("driver.model-table", 0x80047FA4u, c305_sparks_entry);
            psx_mod_register_function_entry_plugin("driver.model-table", 0x80048660u, c305_update_entry);
            psx_mod_register_function_entry_plugin("driver.model-table", 0x80056A18u, c305_target_entry);
            psx_mod_register_function_entry_plugin("driver.model-table", 0x80056754u, c305_arrow_entry);
            psx_mod_register_function_entry_plugin("driver.model-table", 0x8002A084u, c305_skid_entry);
        }
        else psx_mod_register_function_entry_plugin("driver.model-table", 0x8002A084u, c696_skid_entry);   /* #246 C696 without C305 */
    }
    psx_mod_register_function_entry_plugin("driver.model-table", C902_SWAP, c902_swap_entry);   /* C902 log-only guards (game.toml hook list) */
    psx_mod_register_function_entry_plugin("driver.model-table", 0x80040BACu, beam_entry);      /* C148 light pool car */
    psx_mod_register_function_entry_plugin("driver.model-table", 0x8004E214u, soundbank_entry);  /* C155 bank sizes */
    psx_mod_register_function_entry_plugin("driver.model-table", 0x80067838u, boxsat_entry);   /* C159 box diagnostic */
    psx_mod_register_function_entry_plugin("driver.model-table", 0x800516E4u, pack_tex_entry);  /* C157 H-tex */
    psx_mod_register_function_entry_plugin("driver.model-table", 0x8003BBF8u, pack_model_entry); /* C157 H-model */
    psx_mod_register_function_entry_plugin("driver.model-table", 0x8004EAC0u, rotpoint_entry);  /* C148 light pool scale */
    psx_mod_register_function_entry_plugin("driver.model-table", 0x800307FCu, c235_draw_entry); /* C235 bridge leaves */
    psx_mod_register_function_entry_plugin("driver.model-table", 0x80026794u, c235_draw_entry); /* C235 leaf tiles */
    psx_mod_register_function_entry_plugin("driver.model-table", 0x8002680Cu, c235_draw_entry); /* C235 leaf tiles */
    psx_mod_register_function_entry_plugin("driver.model-table", 0x8002C5F0u, c235_draw_entry); /* C235 leaf cull */
    if (c239_sight_on()) psx_mod_register_function_entry_plugin("driver.model-table", 0x800397F4u, c239_vis_entry); /* C239 sight */
    /* C270 (#76) test switch CHI_C270_SELFTEST=1: a deliberate second 'driver.model-table' callback at 0x8001BAC0 (after
     * c129_timestep_entry, so the runtime drops it and logs 'C270 DUPLICATE ENTRY HOOK'; the runner's hooks check fails) */
    { const char* e = getenv("CHI_C270_SELFTEST"); if (e && *e == '1') psx_mod_register_function_entry_plugin("driver.model-table", 0x8001BAC0u, c270_selftest_entry); }
    c309_register();                                     /* C309 (#103): last, so its writes follow C129's / U2's in each hook */
}

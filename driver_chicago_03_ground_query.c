/* driver_chicago_03_ground_query.c: part 3 of 15 of driver_chicago.c (C897).
 * #included by driver_chicago.c in this order, not compiled alone; it uses the statics of the parts before it.
 * Holds:
 *   - the MapHeight / FindSurfaceD2 hook d2sf_entry: deck shadow (C311), grass (C332), long cars (C638, C666)
 *   - Tanner's ground and deep-water test (C204, C770, C889)
 *   - road surface choice per cell every vblank (C17), spool entries -> empty model
 ==== C897 end of the part header ==== */
/* C188 test aid: CHI_D2SF_TRACE=from:to (game frames) logs every MapHeight / FindSurfaceD2 query (caller, point) and the
 * polygon the type's surface holds afterwards */
/* ---- C311 (Infrastructure #100 11.11., user probe 46): car shadow + headlight pool on the Pro Miami decks (C277) ----------
 * Shadow: FUN_8002ADEC puts the player's shadow quad at OT max(corner SZ) >> 3; on a deck the deck-top sub-quads under the car
 * are nearer and paint over it (on the street the ground tiles sort far back). Driver 1 has its own cure for the same case: on
 * hills (city_index 1 / 5 with an odd corner y, 0x8002B058..B090) the shadow takes the subdivided path FUN_8002A808 with every
 * corner SZ - 20. Here, while the player's corners are on a deck (DECK 0x800939EC != 0, all 4 corner y > 500): from DrawCar's
 * entry (0x8003A698, hooked) city_index reads 1 and corner 0's y is odd; both are put back at DrawCarWheels' entry (0x8003B208,
 * right after the shadow + body; in between only FUN_8003B168's 'city != 3' reads it) and, as a guard, at the next DrawCar /
 * game frame (C113's near-skip also returns before DrawCarWheels). Draw-only words; nothing between DrawCar's entry and the shadow reads city_index
 * (Ghidra: FUN_80040BAC / 2DBB4 / 2C564 / 46C58 / 46A1C / 467DC / 217C8; DrawCar's own 'city == 1' only forces the shadow).
 * Light pool: FUN_80040BAC asks MapHeight with a car-local point whose y is ~0 (only x / z get the car position), so the
 * C277 deck query (y >= 1000 prefilter) never answered it -> the pool lay on the street under the deck; for its two calls (ra
 * 0x80040E10 / 0x80040EB0, s5 = the car) the query y becomes the car's y. Street / under the deck: corner y < 1000 / car y
 * at street level = unchanged. CHI_C311 (runtime, default ON since #100's window; =0 off). Host-only (M8: a ~11-word guest cave in the C113 GO
 * path + 4 words in the C277 GM cave; designed in NOTES '#100'). */
static int c343_ramp_height(int32_t x, int32_t z, int32_t* h);   /* C343 (#110): below, with C277's table */
static int c311_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C311"); on = !(e && *e == '0'); }   /* default ON since #100's window 11.11. */
    return on;
}
static int s_c311_pending; static uint32_t s_c311_city, s_c311_corner;
/* C918B (Infrastructure #425, 23.12.; black wedge over walls, sky and the car's own roof when the car's nose is at a wall of Havana's base):
 * the car shadow's quad stands on the car's 4 ground corners (FUN_8001D3EC: MapHeight per corner). A corner that reaches past the wall
 * can lie in a cell where the map has only the street ~4050 units above: that corner jumps up and the subtractive quad is stretched up to the
 * screen top. Driver 2 asks the same way and has no guard (REDRIVER2 handling.c:745-765 SetShadowPoints), so this goes beyond it.
 * CHI_C918B=1 (runtime, default OFF; Driver 2 cities only): while DrawCar draws a car, a corner whose ground is more than 600 above the car
 * body's own corner takes the body corner + the other corners' mean ground distance (normal: 38..58 below; in the air: far below,
 * left alone). The real words come back at DrawCarWheels / the next DrawCar / game frame (C311's restore points): physics never
 * sees it. PS1: the same test in the shadow path's C113 cave (~40 instructions). */
static int c918b_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C918B"); v = e && *e == '1'; } return v; }
static uint32_t s_c918b_car, s_c918b_y[4];
static void c918b_restore(void) {
    if (!s_c918b_car) return;
    for (uint32_t k = 0; k < 4u; k++) psx_mod_write_word(s_c918b_car + 0x8Cu + 16u * k, s_c918b_y[k]);
    s_c918b_car = 0;
}
static void c918b_corners(uint32_t id) {
    if (!c918b_on() || id >= 20u || !chicago_active()) return;
    uint32_t car = 0x8009B0A4u + 0x18Cu * id;
    int32_t by[4], d[4], sum = 0; int good = 0;
    for (uint32_t k = 0; k < 4u; k++) {                  /* the body's own corners: FUN_8001D3EC's table, matrix row 1, car y */
        int32_t v = 0;
        for (uint32_t j = 0; j < 3u; j++)
            v += (int32_t)(int16_t)psx_mod_read_half(car + 4u + 2u * (3u + j)) * (int32_t)(int16_t)psx_mod_read_half(0x80086698u + 8u * k + 2u * j);
        by[k] = fr32(car + 0x1Cu) + (v >> 12);
        d[k] = fr32(car + 0x8Cu + 16u * k) - by[k];
        if (d[k] <= 600) { sum += d[k]; good++; }
    }
    if (good == 0 || good == 4) return;
    for (uint32_t k = 0; k < 4u; k++) s_c918b_y[k] = psx_mod_read_word(car + 0x8Cu + 16u * k);
    s_c918b_car = car;
    for (uint32_t k = 0; k < 4u; k++) if (d[k] > 600) psx_mod_write_word(car + 0x8Cu + 16u * k, (uint32_t)(by[k] + sum / good));
    {   static int logs; if (logs < 12) { logs++;
            fprintf(stdout, "driver.chicago: C918B car %u shadow: %d corner(s) on another floor (%d %d %d %d above the body)\n", (unsigned)id, 4 - good, (int)d[0], (int)d[1], (int)d[2], (int)d[3]); } }
}
static void c311_restore(void) {
    c918b_restore();
    if (!s_c311_pending) return;
    psx_mod_write_word(0x80096834u, s_c311_city);
    psx_mod_write_word(0x8009B0A4u + 0x8Cu, s_c311_corner);
    s_c311_pending = 0;
}
static void c311_shadow_entry(struct CPUState* cpu, uint32_t address) {
    c311_restore();
    if (address == 0x8003A698u) c918b_corners(cpu->gpr[4]);   /* C918B */
    if (address != 0x8003A698u || !c311_on() || cpu->gpr[4] != 0u) return;
    {   static int lg = -1; static uint32_t n;
        if (lg < 0) { const char* e = getenv("CHI_C311_LOG"); lg = e && *e == '1'; }
        if (lg && (n++ % 60u) == 0u)
            fprintf(stdout, "driver.chicago: C311 shadow deck %08x city %u snear %u 96874 %u corners %d %d %d %d\n",
                    (unsigned)psx_mod_read_word(0x800939ECu), (unsigned)psx_mod_read_word(0x80096834u),
                    (unsigned)psx_mod_read_word(0x80093438u), (unsigned)psx_mod_read_word(0x80096874u),
                    (int)fr32(0x8009B0A4u + 0x8Cu), (int)fr32(0x8009B0A4u + 0x9Cu), (int)fr32(0x8009B0A4u + 0xACu),
                    (int)fr32(0x8009B0A4u + 0xBCu)); }
    if (!psx_mod_read_word(0x800939ECu) || psx_mod_read_word(0x80096834u) != 0u) return;   /* Pro Miami decks only */
    if (psx_mod_read_word(0x80096874u) == 1u) return;    /* the player's DrawCarWheels (restore point) is skipped then */
    const uint32_t car = 0x8009B0A4u;
    int32_t rh;                                          /* C343: on a ramp quad (above its surface - 100) = the deck's case */
    int ramp = c343_ramp_height(fr32(car + 0x18u), fr32(car + 0x20u), &rh) && fr32(car + 0xCCu) > rh - 100;
    if (!ramp) for (uint32_t k = 0; k < 4u; k++) if (fr32(car + 0x8Cu + 16u * k) <= 500) return;   /* deck corners read ~1001, street ~33 */
    s_c311_city = 0u; s_c311_corner = psx_mod_read_word(car + 0x8Cu);
    psx_mod_write_word(0x80096834u, 1u);
    psx_mod_write_word(car + 0x8Cu, s_c311_corner | 1u);
    s_c311_pending = 1;
}
static void c311_pool(struct CPUState* cpu, uint32_t address) {
    if (address != MAPHEIGHT_FN || !c311_on() || !psx_mod_read_word(0x800939ECu)) return;
    uint32_t ra = cpu->gpr[31];
    if (ra != 0x80040E10u && ra != 0x80040EB0u) return;
    uint32_t car = (cpu->gpr[21] & 0x1FFFFFFFu) | 0x80000000u;
    if (car < 0x8009B0A4u || (car - 0x8009B0A4u) % 0x18Cu || (car - 0x8009B0A4u) / 0x18Cu >= 20u) return;
    int32_t cy = fr32(car + 0xCCu), rh;
    if (cy > 1000 || (c343_ramp_height(fr32(car + 0x18u), fr32(car + 0x20u), &rh) && cy > rh))   /* C343: + the ramps */
        psx_mod_write_word(cpu->gpr[4] + 4u, (uint32_t)cy);
}
/* C332 (Infrastructure #107, user 11.11.: yes, Driver 2 cities only): Driver 2's grass. REDRIVER2 wheelforces.c
 * AddWheelForcesDriver1: a wheel on SURF_GRASS (plane surface 4) uses forcefac 2048 instead of 4096 (about half grip), its contact
 * height + (RSIN((x + z) x 2) >> 8) / 3 (bumps), wheel->onGrass = 1 (GetFrictionScalesDriver1: front scale x39/32 instead of
 * x35/32; pad rumble); StepOneCar's body points get the same bumps (line ~619). Sand (11): forcefac 4096 (no grip change; only
 * tyre noise / no skid marks in D2 = not ported). Driver 1 has the same code for its rough ground (water): FindSurfaceD2 reads the
 * rough flag 0x80096FFC (from the cell model's flags2 0x4000) at 0x8001F31C and then returns 0x800 + rcossin bumps (+-8 D1 =
 * D2's +-5 x 1.32 within 1 unit), and the wheel loop copies it into wheel onGrass at 0x8001E528. CHI_C332 (default ON since #107's window, =0 off): for the
 * wheel (ra 0x8001E488) and body (ra 0x8001D938) queries whose Driver 2 plane is grass, both reads become 'addiu v0, zero, 1'
 * (code words, written only when the wanted state changes; every other query = Driver 1's words). Driver 1 cities / classic:
 * c332_after sees no Driver 2 plane there -> Driver 1's words. Reads 0x8001F31C (plane hit) and 0x8001F3C0 (no plane: flat cell).
 * Host-only (M8: the same test in the guest FindSurface path). */
#define C332_A 0x8001F31Cu                                    /* plane hit:  lw  v0, 0x88c(gp) = 0x8F82088C */
#define C332_C 0x8001F3C0u                                    /* no plane:   lw  v1, 0x88c(gp) = 0x8F83088C */
#define C332_B 0x8001E528u                                    /* wheel loop: lbu v0, 0x88c(gp) = 0x9382088C */
static int c332_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C332"); v = !(e && *e == '0'); }   /* default ON since #107's window 11.11. */
    return v;
}
/* the Driver 2 plane under the query point is grass (D2 surface 4); grass at street level is a flat Driver 1 cell the d2sf hook
 * leaves alone (road map 0), so the plane is looked up here for every wheel / body query */
static void c332_after(struct CPUState* cpu, uint32_t address) {
    if (!c332_on()) return;
    uint32_t ra = cpu->gpr[31];
    int want = 0;
    if (address == FINDSURF_FN && (ra == 0x8001E488u || ra == 0x8001D938u) && s_d2sf && chicago_active()) {
        uint32_t pos = cpu->gpr[4];
        int32_t x2, z2, vy2;
        const uint8_t* pl = c236_d2_plane(fr32(pos), fr32(pos + 4u), fr32(pos + 8u), &x2, &z2, &vy2);
        want = pl && le16(pl) == 4;
    }
    uint32_t a = psx_mod_read_word(C332_A), b = psx_mod_read_word(C332_B), c = psx_mod_read_word(C332_C);
    if ((a != 0x8F82088Cu && a != 0x24020001u) || (b != 0x9382088Cu && b != 0x24020001u) || (c != 0x8F83088Cu && c != 0x24030001u))
        return;                                               /* unknown words: hands off */
    uint32_t wa = want ? 0x24020001u : 0x8F82088Cu, wb = want ? 0x24020001u : 0x9382088Cu, wc = want ? 0x24030001u : 0x8F83088Cu;
    if (a != wa) psx_mod_write_code_word(C332_A, wa);
    if (b != wb) psx_mod_write_code_word(C332_B, wb);
    if (c != wc) psx_mod_write_code_word(C332_C, wc);
}
/* C917 (Infrastructure #424 23.12., user probe 84 snap 20261223-183912-v37993: 'driving in this tunnel looks like i drive on water or
 * grass, its slippery and controller vibrates'): our road cells over Havana's tunnels are the converter's water (the sea is drawn above).
 * C37 / C889 give the car Driver 2's tunnel road as height, but Driver 1's FindSurfaceD2 still takes the ROUGH flag from the cell's model
 * (flags2 0x4000 = water, 0x8001F074..84): half the wheel force (0x800 instead of 0x1000: grip AND suspension), +-8 bumps, wheel onGrass,
 * and for the player 0x80097028 = 1 = the speed-dependent large pad motor (FUN_800359D0). Driver 2 asks the surface under the wheel
 * only (REDRIVER2 wheelforces.c 249-299: forcefac 2048 / onGrass for SURF_GRASS only; dr2roads.c sdGetCell 320-417).
 * CHI_C917=1 (runtime, default OFF): a FindSurfaceD2 query on our water cell whose Driver 2 plane is not grass / water / deep water /
 * an event leaf, and which is really there - the plane at or above the cell's water height (quays, shore roads), or a road (surface >=
 * 32) with the point within CHI_C889_NEAR (700) above it (tunnels under the water) - runs with the rough flag 0 ('andi v0, v0, 1' at
 * 0x8001F084 -> 'andi v0, v0, 0'; the original word again for every other query). A point past the tunnel wall (C480 / C421: no plane, the
 * centre's road continued) follows the car's centre. Under the water height without a road, C867-deep, sea: unchanged (water, drowning).
 * MapHeight (shadow, light pool, camera) adds the same bumps from the same model flag at 0x8001F904: same rule. The third reader is Driver
 * 1's AddTyreTrack FUN_80029C00 (0x80029CFC: a skidding player's tyre on our water cell = brown smoke, dirt, track type 2 and the rumble
 * flag 0x80097028 again; REDRIVER2 shadow.c AddTyreTrack 137-160 asks sdGetCell): c917_track at FUN_800299B8's track points takes the
 * answer of the car's rear wheels (1 / 3) in this step: all of them on Driver 2 ground -> no dirt (a wheel on grass / water: as before).
 * CHI_C917=3: + Driver 2's moving decks (lifting bridge leaves, ferries) over our water; not proposed (their jumps are tuned).
 * Host-only like the d2sf hook (M8: the guest FindSurfaceD2 takes the flag from the plane's surface it has just looked up). */
#define C917_W 0x8001F084u                                    /* andi v0, v0, 1 = 0x30420001 */
#define C917_M 0x8001F904u                                    /* andi v0, v0, 0x4000 = 0x30424000 (MapHeight) */
#define C917_T 0x80029CFCu                                    /* andi v0, v0, 0x4000 = 0x30424000 (AddTyreTrack) */
static int s_c917_wcell, s_c917_dry;                          /* this query: our water cell / Driver 2 ground there */
static uint8_t s_c917_wheel[25][4];                           /* per car and wheel, last step: 0 not our water, 1 water, 2 Driver 2 ground */
static int c917_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C917"); v = e && *e ? atoi(e) & 3 : 0; if (!(v & 1)) v = 0; }
    return v;
}
static void c917_word(uint32_t a, uint32_t orig, uint32_t off, int dry) {
    uint32_t w = psx_mod_read_word(a), want = dry ? off : orig;
    if (w != want && (w == orig || w == off)) psx_mod_write_code_word(a, want);   /* unknown word: hands off */
}
static void c917_after(struct CPUState* cpu, uint32_t address) {
    if (!c917_on()) return;
    if (address != FINDSURF_FN) { c917_word(C917_M, 0x30424000u, 0x30420000u, s_c917_dry); return; }
    c917_word(C917_W, 0x30420001u, 0x30420000u, s_c917_dry);
    if (cpu->gpr[31] != 0x8001E488u) return;                 /* StepOneCar's wheel query: car s5, wheel s7 (as c236_wheel) */
    uint32_t car = (cpu->gpr[21] & 0x1FFFFFFFu) | 0x80000000u;
    if (car < 0x8009B0A4u || (car - 0x8009B0A4u) % 0x18Cu || (car - 0x8009B0A4u) / 0x18Cu >= 25u) return;
    s_c917_wheel[(car - 0x8009B0A4u) / 0x18Cu][cpu->gpr[23] & 3u] = (uint8_t)(!s_c917_wcell ? 0 : s_c917_dry ? 2 : 1);
}
/* FUN_8004EAC0 entry (rotpoint_entry), ra 0x80029ADC = a track point of FUN_800299B8 (s6 = the car), right before AddTyreTrack */
static void c917_track(struct CPUState* cpu) {
    if (!c917_on() || cpu->gpr[31] != 0x80029ADCu) return;
    uint32_t car = (cpu->gpr[22] & 0x1FFFFFFFu) | 0x80000000u;
    if (car < 0x8009B0A4u || (car - 0x8009B0A4u) % 0x18Cu || (car - 0x8009B0A4u) / 0x18Cu >= 25u) return;
    const uint8_t* w = s_c917_wheel[(car - 0x8009B0A4u) / 0x18Cu];
    c917_word(C917_T, 0x30424000u, 0x30420000u, chicago_active() && w[1] != 1 && w[3] != 1 && (w[1] == 2 || w[3] == 2));
}
/* raw = d2sf_cell's plane at the D2 point, y = the point (D1, up), cell = our road-map word there (a water cell) */
static int c917_ground(const uint8_t* raw, int32_t x2, int32_t z2, int32_t y, uint32_t cell) {
    static int32_t nr = -1;
    if (!raw) return 0;
    int t = le16(raw);
    if (t < 0 || t == 4 || t == 6 || t == 9 || (t >= 16 && t < 32)) return 0;
    if (nr < 0) { const char* e = getenv("CHI_C889_NEAR"); nr = e && *e ? atoi(e) : 700; }
    int32_t h1 = (int32_t)lround(d2sf_height(raw, x2, z2) * ((double)s_d2sf_scale / 65536.0));
    if (h1 >= -(int32_t)(int16_t)(cell & 0xFFF8u)) return 1;
    return t >= 32 && y < h1 + nr;
}
static void c365_mapheight(struct CPUState* cpu); static void c366_lamp(struct CPUState* cpu);   /* C365 / C366 (#118) */
static void c891_mapheight(struct CPUState* cpu); static void c891_begin(struct CPUState* cpu);   /* C891 r2 (#370, CHI_C891, default off) */
/* C387 (Infrastructure #110 12.11.) test aid, inert without the env: CHI_C387_LOG=1 logs the player car's FindSurfaceD2 queries
 * (body points ra 0x8001D938 / wheels 0x8001E488) whose Driver 2 floor (chi_c204_d2_height, unsmoothed) lies more than 300 above
 * the query point = a lift Driver 1's StepOneCar applies in full (Driver 2: depths 1..799 only, along the normal). */
int chi_c204_d2_height(int32_t x, int32_t y, int32_t z, int32_t* out);
static void c387_log(struct CPUState* cpu, uint32_t address) {
    static int on = -1; static uint32_t n;
    if (on < 0) { const char* e = getenv("CHI_C387_LOG"); on = e && *e ? atoi(e) : 0; }
    if (!on || n > 20000u) return;
    static uint32_t pa2; static int32_t pq[3]; static uint32_t pra;
    if (on == 3 && pa2) {                                     /* the previous FindSurfaceD2's real answer (its out y) */
        fprintf(stdout, "driver.chicago: C387A ra %08x q %d %d %d out %d\n", (unsigned)pra, (int)pq[0], (int)pq[1], (int)pq[2], (int)fr32(pa2 + 4u));
        pa2 = 0;
    }
    uint32_t ra = cpu->gpr[31];
    if (on < 3 && (address != FINDSURF_FN || (ra != 0x8001D938u && ra != 0x8001E488u))) return;
    if (on == 3) {                                            /* 3 = every MapHeight / FindSurfaceD2 query near the C387 ramp top */
        int32_t cx_ = fr32(0x8009B0BCu);
        if (cx_ < -15600 || cx_ > -14300 || labs(fr32(0x8009B0C4u) + 553139) > 3000) return;
    }
    uint32_t pos = cpu->gpr[4];
    int32_t x = fr32(pos), y = fr32(pos + 4u), z = fr32(pos + 8u), a;
    int32_t px = fr32(0x8009B0BCu), pz = fr32(0x8009B0C4u);
    if (labs(x - px) + labs(z - pz) > 2500) return;           /* the player's points only */
    if (on == 3 && address == FINDSURF_FN) { pa2 = cpu->gpr[6]; pq[0] = x; pq[1] = y; pq[2] = z; pra = ra; }
    int got = chi_c204_d2_height(x, y, z, &a);
    if (!got) a = -99999;
    if (on == 1 && (!got || a - y < 300)) return;                /* 2 = every player query */
    n++;
    fprintf(stdout, "driver.chicago: C387 f%u %c%08x %s q %d %d %d floor %d lift %d car %d %d %d\n", (unsigned)psx_mod_read_word(0x800970D8u),
            address == FINDSURF_FN ? 'F' : 'M', (unsigned)ra, ra == 0x8001D938u ? "body" : "wheel", (int)x, (int)y, (int)z, (int)a, (int)(a - y), (int)px, (int)fr32(0x8009B0C0u), (int)pz);
}
#include "chicago/c638/c638_body.c"   /* C638 (#208): long cars (buses / trucks) test the ground at their own corners (CHI_C638, default off) */
#include "chicago/c666/c666_body.c"   /* C666 (#224): bus / truck ground + wall collision = Driver 2 (test aid CHI_C666_PEN) */
int chi_c204_u2_foot(void); int chi_c204_player_model(void);
#include "chicago/c231/c231_log.c"    /* C231 (#385): test aids CHI_C231_LOG / _AB (inert without them) */
#include "chicago/c231/c231_cam.c"    /* C231 (#385): Rio's Thunderbird: the chase camera's ground limit (CHI_C231, default off) */
static void d2sf_entry(struct CPUState* cpu, uint32_t address) {
    s_c917_wcell = s_c917_dry = 0;                                        /* C917 (#424): set by d2sf_entry_inner */
    c638_body(cpu, address);                                 /* C638 (#208): inert without CHI_C638 */
    c231_trace(cpu, address);                                /* C231 (#385): test aid, inert without CHI_C231_LOG */
    c311_pool(cpu, address);                                 /* C311 (Pro Miami decks; inert elsewhere) */
    if (address == MAPHEIGHT_FN) { c365_mapheight(cpu); c366_lamp(cpu); }   /* C365 / C366 (#118, default off) */
    if (address == MAPHEIGHT_FN) c231_cam(cpu);              /* C231 (#385, default off) */
    if (address == MAPHEIGHT_FN) c891_mapheight(cpu);       /* C891 r2 (#370): head-beam pool drawn clipped (inert unless CHI_C891=1) */
    static int tr = -2, t0, t1;
    if (tr == -2) { const char* e = getenv("CHI_D2SF_TRACE"); tr = e && sscanf(e, "%d:%d", &t0, &t1) == 2 ? 1 : 0; }
    if (address == FINDSURF_FN && cpu->gpr[31] == 0x8001E488u && c236_active()) c236_wheel(cpu);   /* C236 */
    c387_log(cpu, address);                                  /* C387 (#110) test aid, inert without CHI_C387_LOG */
    if (c876_on() && c876_entry(cpu, address)) { c332_after(cpu, address); c917_after(cpu, address); return; }   /* C876 (#371) RETURN TO FAULTS: the lowered ground / ground far above */
    uint32_t fc = tr ? psx_mod_read_word(0x800970D8u) : 0u;
    if (!tr || (int)fc < t0 || (int)fc > t1) { d2sf_entry_inner(cpu, address); c332_after(cpu, address); c917_after(cpu, address); return; }
    uint32_t pos = cpu->gpr[4], ra = cpu->gpr[31];
    int32_t x = fr32(pos), y = fr32(pos + 4u), z = fr32(pos + 8u);
    d2sf_entry_inner(cpu, address);
    c332_after(cpu, address);
    c917_after(cpu, address);
    uint32_t cell = road_cell_fast(x, z), ty = (cell >> 16) & 0x3FFu;
    uint32_t sp = ty < 900u ? psx_mod_read_word(SURF_PTRS + 4u * ty) : 0u;
    char b[256]; int k = snprintf(b, sizeof b, "driver.chicago: D2SFT f%u %c ra %08x q %d %d %d cell %08x sp %08x", (unsigned)fc,
                                  address == FINDSURF_FN ? 'F' : 'M', (unsigned)ra, (int)x, (int)y, (int)z, (unsigned)cell, (unsigned)sp);
    if (sp && (sp & 0x1FFFFFFFu) >= 0x10000u)
        for (uint32_t o = 0; o < 16u; o += 4u) k += snprintf(b + k, sizeof b - (size_t)k, " %d", (int)psx_mod_read_word(sp + 8u + 32u + o));
    fprintf(stdout, "%s\n", b);
}
/* C204 (Infrastructure #25): Driver 2's ground height for any point in a Driver 2 city, in MapHeight's convention (what
 * the d2sf hook makes MapHeight answer, without smoothing): 1 + *out, or 0 when Driver 1's own answer applies (no
 * Driver 2 city / data, Driver 1 water, off the road map). Used by the on-foot code (chicago/c204/c204_plugin.c). */
void c204_mission_start(void);   /* chicago/c204/c204_plugin.c */
void c204_timestep(void);
void c204_post_physics(void);
void chi_c222_rest_frame(int active);
void chi_c507_begin(void);       /* C507 (#175): parked Driver 2 cars hold on slopes (c204_plugin.c) */
void chi_c507_mark(int car, int on);
static int c507_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C507"); v = e && *e == '1'; } return v; }
static int c507_part(int bit) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C507_PART"); v = e && *e ? atoi(e) : 3; } return (v & bit) != 0; }   /* test aid: 1 lights, 2 hold */
/* C204 1c: which Driver 2 city runs in the D2 slot (0 Chicago .. 3 Rio), -1 = a Driver 1 city (Tanner's VRAM spot table) */
int chi_c204_d2_city(void) { return chicago_active() ? d2_parent(s_assets_city) : -1; }
/* C204 1b (Infrastructure #32): the resident model (1..5) car 0 drives after Tanner took a traffic car, else 0 (then every
 * per-player writer below keeps the own car's numbers: wheel, light ratio, player box, twist) */
int chi_c204_player_model(void);
int chi_c204_horn_hold(void);                            /* C292 (c204_plugin.c) */
int chi_c204_left_own_box(int32_t* hx, int32_t* hz, int32_t* reach);   /* C221 (c204_plugin.c) */
int chi_c204_left_car(void);       /* C204 1b: the traffic car slot Tanner last left (parked), else 0 */
/* C210: Tanner's scale in per mille: assets/c210.bin ('C210', factor x 1000; package CHI_C210=1) in the Driver 1 maps, else
 * 1000 (Driver 2 maps, no file, CHI_C210=0 at run time) */
int chi_c210_tanner_permille(void) {
    static int k = -1;
    if (k < 0) {
        k = 1000;
        const char* e = getenv("CHI_C210");
        FILE* f = e && *e == '0' ? NULL : fopen(ASSET_ROOT "c210.bin", "rb");
        if (f) {
            uint8_t b[8];
            if (fread(b, 1, 8, f) == 8u && !memcmp(b, "C210", 4)) {
                int v = (int)(b[4] | b[5] << 8 | b[6] << 16 | (uint32_t)b[7] << 24);
                if (v >= 500 && v <= 2000) k = v;
            }
            fclose(f);
            fprintf(stdout, "driver.chicago: C210 Tanner x %d / 1000 in the Driver 1 maps\n", k);
        }
    }
    return chi_c204_d2_city() >= 0 ? 1000 : k;
}
/* C210 audit (Infrastructure #33 06.11.): the package carries C210 (assets/c210.bin) and CHI_C210 is not 0 at run time */
static int chi_c210_on(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("CHI_C210");
        FILE* f = e && *e == '0' ? NULL : fopen(ASSET_ROOT "c210.bin", "rb");
        on = f != NULL;
        if (f) fclose(f);
    }
    return on;
}
int chi_c204_d2_height(int32_t x, int32_t y, int32_t z, int32_t* out) {
    static int tried = -1;
    if (!s_d2sf && tried != s_assets_city) { tried = s_assets_city; d2sf_load(); }
    if (!s_d2sf || !chicago_active() || s_d2sf_scale <= 0) return 0;
    uint32_t cell = road_cell_fast(x, z), type = (cell >> 16) & 0x3FFu;
    if (!cell || type >= 900u) return 0;
    uint32_t mdl = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * type);
    if (mdl && (psx_mod_read_half(mdl + 2u) & 0x4000u)) return 0;           /* Driver 1 water */
    int32_t x2 = (int32_t)(((int64_t)(x - s_d2sf_offx) << 16) / s_d2sf_scale);
    int32_t z2 = (int32_t)(((int64_t)(z - s_d2sf_offz) << 16) / s_d2sf_scale);
    int32_t vy2 = (int32_t)(((int64_t)y << 16) / s_d2sf_scale);
    const uint8_t* pl = d2sf_cell(x2, z2, vy2);
    if (!pl) return 0;
    if (s_assets_city == 1) { const uint8_t* q = c528_lift_plane(pl); if (q) pl = q; }   /* C529 (#183): Havana's lift (CHI_C529 only) */
    *out = (int32_t)lround(d2sf_height(pl, x2, z2) * ((double)s_d2sf_scale / 65536.0));
    return 1;
}
/* C889 (#372) r2: Tanner's ground on our water cell when he stands on Driver 2's tunnel road (c889_dry: a road plane, within
 * CHI_C889_NEAR above it). Called only by c204_plugin.c env_ground_c204 after chi_c204_d2_height said 'no height' (our water);
 * chi_c204_d2_height itself is unchanged for its other callers (C638 / C666 corners, c562 / u2 placement). CHI_C889=1 only. */
int chi_c889_tanner_ground(int32_t x, int32_t y, int32_t z, int32_t* out) {
    if (!c889_on() || !s_d2sf || !chicago_active() || s_d2sf_scale <= 0) return 0;
    uint32_t cell = road_cell_fast(x, z), type = (cell >> 16) & 0x3FFu;
    if (!cell || type >= 900u || !c236_water_type(type)) return 0;
    int32_t x2 = (int32_t)(((int64_t)(x - s_d2sf_offx) << 16) / s_d2sf_scale);
    int32_t z2 = (int32_t)(((int64_t)(z - s_d2sf_offz) << 16) / s_d2sf_scale);
    int32_t vy2 = (int32_t)(((int64_t)y << 16) / s_d2sf_scale);
    const uint8_t* pl = d2sf_cell(x2, z2, vy2);
    if (!c889_dry(pl, x2, z2, y)) return 0;
    *out = (int32_t)lround(d2sf_height(pl, x2, z2) * ((double)s_d2sf_scale / 65536.0));
    return 1;
}
/* ---- C770 (Infrastructure #308 03.12.): Tanner's deep-water test in the Driver 2 cities -----------------------------------
 * REDRIVER2 mission.c HandleGameOver: a PLAYER_TYPE_PEDESTRIAN on GetSurfaceIndex(pos) == -26 or -23 counts tannerDeathTimer;
 * dr2roads.c GetSurfaceIndex = sdGetCell(pos)->surface - 32, so -26 = SURF_WATER 6 (Rio's sea strips, Vegas pools: the 64
 * frames are the 'soak a little' delay) and -23 = SURF_DEEPWATER 9 (sea_plane: no road plane = Chicago river / lake, Havana
 * harbour, Vegas lake, Rio's open sea; event.c EventSurface's gap under a raised bridge leaf). Ours: the D2 plane at the point
 * (c235_event_plane = lifting bridges / ferry decks), no plane on our water cell (model flags2 0x4000) = the sea plane; no plane
 * on a non-water cell (C421 voids beside sunken roads) is NOT counted (Tanner can stand there in our map: no false death).
 * Before C770 c204_plugin.c's deep_water read Driver 1's sea flag 0x80, which C236 clears every frame in these cities.
 * Returns -1 outside the Driver 2 cities (caller: Driver 1's sea flag), else 0 / 1. Called only with CHI_C770=1. */
int chi_c770_d2_deep(int32_t x, int32_t y, int32_t z) {
    static int tried = -1;
    if (!s_d2sf && tried != s_assets_city) { tried = s_assets_city; d2sf_load(); }
    if (!s_d2sf || !chicago_active() || s_d2sf_scale <= 0) return -1;
    uint32_t cell = road_cell_fast(x, z), type = (cell >> 16) & 0x3FFu;
    if (!cell || type >= 900u) return 0;
    int32_t x2, z2, vy2;
    const uint8_t* pl = c236_d2_plane(x, y, z, &x2, &z2, &vy2);
    if (!pl) return c236_water_type(type);
    pl = c235_event_plane(pl, x2, z2, vy2);
    if (!pl) return c236_water_type(type);
    int s = le16(pl);
    return s == 6 || s == 9;
}

#include "chicago/c912/c912_wall.c"   /* C912 (#416): a car at a wall between two road heights keeps its own level (CHI_C912, default off) */
static void d2sf_entry_inner(struct CPUState* cpu, uint32_t address) {
    (void)address;
    LVL_BEAT();
    static int tried = -1;                            /* M3: the city whose asset was tried last */
    if (!s_d2sf && tried != s_assets_city) { tried = s_assets_city; d2sf_load(); }
    if (!s_d2sf || !chicago_active())
        return;
    {   static int stage = -1;
        if (stage < 0) { const char* e = getenv("CHI_D2SF_STAGE"); stage = e && *e ? atoi(e) : 99; }
        if (stage == 0) return;
        s_d2sf_stage = stage; }
    uint32_t pos = cpu->gpr[4];
    int32_t x = fr32(pos), y = fr32(pos + 4u), z = fr32(pos + 8u);
    int32_t ox = fr32(RM_HEADER + 8u), oz = fr32(RM_HEADER + 12u), w = fr32(RM_HEADER), h = fr32(RM_HEADER + 4u);
    int32_t sx = ox + x, sz = oz - (z - 750);
    if (sx < 0 || sz < 0 || w <= 0 || h <= 0 || sx / 1500 >= w || sz / 1500 >= h)
        return;
    uint32_t cell = road_cell_fast(x, z);
    if (s_d2sf_stage == 1) return;
    uint32_t type = (cell >> 16) & 0x3FFu;
    {   static int dbg = -1; static uint32_t n;
        if (dbg < 0) dbg = getenv("CHI_D2SF_DEBUG") != NULL;
        if (dbg && (n++ % 997u) == 0u) {
            double sc_ = (double)s_d2sf_scale / 65536.0;
            fprintf(stdout, "driver.chicago: d2sf q %d,%d,%d cell %08x type %u surf %08x d2pl %p\n", (int)x, (int)y, (int)z,
                    (unsigned)cell, (unsigned)type, (unsigned)(type < 900u ? psx_mod_read_word(SURF_PTRS + 4u * type) : 0u),
                    (const void*)d2sf_cell((int32_t)lround((x - s_d2sf_offx) / sc_), (int32_t)lround((z - s_d2sf_offz) / sc_), (int32_t)lround(y / sc_)));
        } }
    {   static int lg = -1; static uint32_t nl;                /* C421 (#143) test aid: body / wheel queries Driver 1 answers */
        if (lg < 0) { const char* e = getenv("CHI_C421_LOG"); lg = e && *e == '2'; }
        if (lg && (!cell || type >= 900u) && (cpu->gpr[31] == 0x8001D938u || cpu->gpr[31] == 0x8001E488u) && nl++ < 20000u)
            fprintf(stdout, "driver.chicago: C421E f%u pt %d,%d,%d cell %08x (Driver 1's own answer)\n",
                    (unsigned)psx_mod_read_word(0x800970D8u), (int)x, (int)y, (int)z, (unsigned)cell);
    }
    if (!cell || type >= 900u)
        return;
    int wcell = 0;
    {   /* Driver 1 water cells (model flags2 0x4000: waves, drowning) keep Driver 1's water: the converter decided
         * them (sea, river, banks below the water line, C28) */
        static uint8_t water[900]; static uint32_t calls;
        if ((calls++ & 4095u) == 0u) memset(water, 0, sizeof water);     /* refresh now and then (level loads) */
        if (!water[type]) {
            uint32_t mdl = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * type);
            water[type] = (mdl && (psx_mod_read_half(mdl + 2u) & 0x4000u)) ? 1 : 2;
        }
        if (water[type] == 1 && !c236_active())
            return;
        wcell = water[type] == 1;                    /* C236: Driver 2's plane / sea plane on our water too */
    }
    /* a cell without a ROADSURF surface borrows a one-polygon scratch surface in mod memory for this query (its
     * pointer goes back to 0 before any other query; only MapHeight / FindSurfaceD2 read the pointers), so a
     * Driver 2 slope never ends at such a cell's flat Driver 1 height (cars rolled at the border) */
    static uint32_t borrowed = 0xFFFFFFFFu;
    {   static uint32_t g616;                            /* C616: which pointer is lent / which surfaces hold Driver 2's plane comes from the loaded state */
        if (c616_new(&g616, 4)) {
            borrowed = 0xFFFFFFFFu;
            uint32_t nl = 0, nd = 0;
            for (uint32_t t = 0; t < 900u; t++) {
                uint32_t q = psx_mod_read_word(SURF_PTRS + 4u * t);
                if (q == D2SF_SCRATCH) { if (nl++) psx_mod_write_word(SURF_PTRS + 4u * t, 0u); else borrowed = t; continue; }
                if (!s_d2sf_isaved[t] || (q & 0x1FFFFFFFu) < 0x10000u || (q & 0x1FFFFFFFu) >= 0x200000u) continue;
                int d = 0;
                for (uint32_t k = 0; k < 52u && !d; k += 4u) d = psx_mod_read_word(q + 8u + k) != (uint32_t)le32(s_d2sf_saved[t] + k);
                nd += s_d2sf_dirty[t] != d; s_d2sf_dirty[t] = (uint8_t)d;
            }
            fprintf(stdout, "driver.chicago: C616 lent surface pointer %d (%u in the state), %u surface marks corrected\n", (int)borrowed, (unsigned)nl, (unsigned)nd);
        }
    }
    if (borrowed != 0xFFFFFFFFu && borrowed != type) {
        psx_mod_write_word(SURF_PTRS + 4u * borrowed, 0u);
        borrowed = 0xFFFFFFFFu;
    }
    uint32_t surf = fr32u(SURF_PTRS + 4u * type);
    int scratch = 0;
    if (surf == D2SF_SCRATCH || surf == 0u) {
        surf = D2SF_SCRATCH; scratch = 1;
    } else if ((surf & 0x1FFFFFFFu) < 0x10000u || (surf & 0x1FFFFFFFu) >= 0x200000u || fr16(surf + 6u) < 1) {
        static int lg = -1; static uint32_t nl;                 /* C421 (#143) test aid */
        if (lg < 0) { const char* e = getenv("CHI_C421_LOG"); lg = e && *e == '2'; }
        if (lg && (cpu->gpr[31] == 0x8001D938u || cpu->gpr[31] == 0x8001E488u) && nl++ < 20000u)
            fprintf(stdout, "driver.chicago: C421E f%u pt %d,%d,%d cell %08x surf %08x (Driver 1's own answer)\n",
                    (unsigned)psx_mod_read_word(0x800970D8u), (int)x, (int)y, (int)z, (unsigned)cell, (unsigned)surf);
        return;
    }
    uint32_t p0 = surf + 8u;
    /* Driver 2 coordinates */
    double sc = (double)s_d2sf_scale / 65536.0;
    int32_t x2 = (int32_t)(((int64_t)(x - s_d2sf_offx) << 16) / s_d2sf_scale);
    int32_t z2 = (int32_t)(((int64_t)(z - s_d2sf_offz) << 16) / s_d2sf_scale);
    int32_t vy2 = (int32_t)(((int64_t)y << 16) / s_d2sf_scale);
    const uint8_t* pl = d2sf_cell(x2, z2, vy2);
    const uint8_t* raw917 = pl; int deck917 = 0;      /* C917 (#424) */
    s_c321_body = c321_on() && address == FINDSURF_FN && cpu->gpr[31] == 0x8001D938u;   /* C321 r4 (below) */
    if (pl) pl = c235_event_plane(pl, x2, z2, vy2);   /* C235: Chicago's lifting bridges (NULL in a raised leaf's gap) */
    deck917 = pl != raw917 || (raw917 && le16(raw917) >= 16 && le16(raw917) < 32);
    if (wcell && address == FINDSURF_FN && cpu->gpr[7] == 0u && c253_sink()) {
        /* C253: the player on our water: deep (no D2 surface / sea / a raised leaf's gap) = Driver 1's own water (the
         * model's sea flag on: FindSurfaceD2's sea branch = land on the water, sink while drowning); shallow (D2 type 6)
         * = Driver 2's plane with the flag off (C236) */
        int dp = !pl || le16(pl) == 9, c867 = 0;
        if (!dp && !(c876_on() && c876_lowered(pl)) && !c889_dry(pl, x2, z2, y) && c867_deep(pl, x2, z2)) dp = c867 = 1;   /* C867 (#370): a Driver 2 bowl far under our water = deep */
        c253_water_flag(type, dp);
        if (dp) pl = (c867 && c861_now()) ? c867_flat() : NULL;   /* C867 + NO DROWNING: the flat surface, no wave dips */
    } else {
        if (!pl && wcell) pl = c236_sea;              /* C236: no surface over our water = Driver 2's sea plane */
        if (pl && le16(pl) == 9 && address == FINDSURF_FN && cpu->gpr[7] == 0u && y < 0xDC && c253_sink())
            pl = c253_sea_plane();                    /* C253: deep, not our water (a gap cell): Driver 1's sea ground */
    }
    int32_t c912_dx = 0, c912_dz = 0; int c912_own = 0;
    if (c912_on() && address == FINDSURF_FN) {   /* C912: the point is behind a wall on another road level: asked for on the car's own side */
        int32_t qx, qz;
        if (c912_own_level(cpu, pl, x2, z2, vy2, &qx, &qz)) {
            const uint8_t* q = d2sf_cell(qx, qz, vy2);
            if (c912_surf_ok(q)) { c912_own = 1; c912_dx = x2 - qx; c912_dz = z2 - qz; x2 = qx; z2 = qz; pl = q; raw917 = q; deck917 = 0; }
        }
    }
    int c421_forced = 0;
    if (c421_on() && (cpu->gpr[31] == 0x8001D938u || (cpu->gpr[31] == 0x8001E488u && c421_wheel())) && (!pl || le16(pl) == 9)
        && cpu->gpr[4] == cpu->gpr[29] + 0x88u) {
        /* C421 void: Driver 2 has NO ground here (sdGetCell -> its sea plane, surface 9 at -2048: e.g. the strip behind a
         * sunken highway's wall), so a Driver 2 body point / wheel there touches nothing; ours fell back to Driver 1's own
         * road-map height (the converter's street / water level beside the trench) or C253's sea ground and lifted the car
         * onto the wall (runner c421_hwall w741w). When that answer stands CHI_C421_VOID (D2, 64) or more above the plane
         * under the car's centre (continued to the point) and the centre is on real Driver 2 ground: no contact (a direct
         * height plane just under the point). Cars on / into real water (centre over sea) keep C253 / Driver 1's water. */
        int32_t cellh_ = (int16_t)(fr32u(0x80096858u) ? (cell & 0xFFFFu) : (cell & 0xFFF8u));
        double a1 = pl ? d2sf_height(pl, x2, z2) * sc : (double)(-cellh_);
        if (a1 > (double)y) {
            uint32_t spc = cpu->gpr[29];
            int32_t cx = fr32(spc + 0x34u), cy = fr32(spc + 0x38u), cz = fr32(spc + 0x3Cu);
            int32_t cx2 = (int32_t)(((int64_t)(cx - s_d2sf_offx) << 16) / s_d2sf_scale);
            int32_t cz2 = (int32_t)(((int64_t)(cz - s_d2sf_offz) << 16) / s_d2sf_scale);
            int32_t cy2 = (int32_t)(((int64_t)cy << 16) / s_d2sf_scale);
            const uint8_t* cpl = d2sf_cell(cx2, cz2, cy2);
            if (cpl && le16(cpl) != 9 && le16(cpl) != 6 && !(le16(cpl) >= 16 && le16(cpl) < 32)) {
                double ext = d2sf_height_from(cpl, cx2, cz2, x2, z2) * sc;
                if (a1 - ext >= (double)c421_void() * sc) {
                    static uint8_t o[2][12];
                    int w_ = cpu->gpr[31] == 0x8001E488u;
                    int32_t d = -(int32_t)lround(((double)y - (w_ ? 2.0 : 1.0)) / sc);
                    uint8_t* q = o[w_];
                    memset(q, 0, 12); q[5] = 0x40;           /* surface 0, a 0, b 0x4000 (direct height), c 0 */
                    q[8] = (uint8_t)d; q[9] = (uint8_t)(d >> 8); q[10] = (uint8_t)(d >> 16); q[11] = (uint8_t)(d >> 24);
                    pl = q; c421_forced = 1;
                    if (cpu->gpr[31] == 0x8001D938u && c421_is_player(cpu)) c421_wall_point(cpu, x2, z2, vy2);
                    if (wcell && c253_sink()) c253_water_flag(type, 0);   /* no Driver 1 sea ground for this query */
                    static int lg = -1; static uint32_t nl;
                    if (lg < 0) { const char* e = getenv("CHI_C421_LOG"); lg = e && *e ? *e - '0' : 0; }
                    if (lg && nl++ < 20000u)
                        fprintf(stdout, "driver.chicago: C421%s f%u pt %d,%d,%d answer %.0f floor %.0f -> void\n", w_ ? "W" : "",
                                (unsigned)psx_mod_read_word(0x800970D8u), (int)x, (int)y, (int)z, a1, ext);
                }
            }
        }
    }
    {   /* C480 (Infrastructure #177, 18.11., user probe 54 snap 4: 'the tunnel road tilts at its edges'): Driver 2's tunnel roads
         * (Rio's under the hill: D2 x -115192..-113144, flat 0, NO surface beyond) end at the wall line; a car beside the wall pokes
         * a wheel / body corner a little past it, that query found no Driver 2 plane and took Driver 1's own answer of that cell
         * (the converter's void / water level, 41 D1 lower in the Rio tunnel: the car rolled 1 deg toward the wall, its nose
         * dipped 5 deg into it). Driver 2 (REDRIVER2 dr2roads.c sdGetCell -> sea plane) gives such a point no ground at all - its
         * wall stops the car first. Here a StepOneCar body point / wheel (as C421: ra 0x8001D938 / 0x8001E488, a0 = sp + 0x88) with
         * no Driver 2 plane (or the sea plane), while the car's CENTRE is on real Driver 2 ground, answers the centre's plane
         * continued to the point (C387's d2sf_height_from): the road stays even up to the wall (tunnels, walled ramps, bridge
         * sides, quay edges until the centre is over the water - then C253's water as before). Beyond Driver 2 in effect only
         * (Driver 2: no contact; Driver 1's stiffer suspension tilted). CHI_C480 (runtime, default OFF; =1 on), CHI_C480_LOG=1. */
        static int c480l = -1;
        if (c480l < 0) { const char* l = getenv("CHI_C480_LOG"); c480l = l && *l == '1'; }
        int c480 = c480_on();
        if (c480 && !c421_forced && (!pl || le16(pl) == 9) && (cpu->gpr[31] == 0x8001D938u || cpu->gpr[31] == 0x8001E488u)
            && cpu->gpr[4] == cpu->gpr[29] + 0x88u) {
            uint32_t spc = cpu->gpr[29];
            int32_t cx = fr32(spc + 0x34u), cy = fr32(spc + 0x38u), cz = fr32(spc + 0x3Cu);
            int32_t cx2 = (int32_t)(((int64_t)(cx - s_d2sf_offx) << 16) / s_d2sf_scale);
            int32_t cz2 = (int32_t)(((int64_t)(cz - s_d2sf_offz) << 16) / s_d2sf_scale);
            int32_t cy2 = (int32_t)(((int64_t)cy << 16) / s_d2sf_scale);
            const uint8_t* cpl = d2sf_cell(cx2, cz2, cy2);
            if (cpl) cpl = c235_event_plane(cpl, cx2, cz2, cy2);
            if (cpl && le16(cpl) != 9 && le16(cpl) != 6 && !(le16(cpl) >= 16 && le16(cpl) < 32)) {
                int32_t ext = d2sf_height_from(cpl, cx2, cz2, x2, z2);
                static uint8_t o[2][12];
                uint8_t* q = o[cpu->gpr[31] == 0x8001E488u];
                int32_t d = -ext;
                memset(q, 0, 12); q[5] = 0x40;               /* surface 0, a 0, b 0x4000 (direct height), c 0 */
                q[8] = (uint8_t)d; q[9] = (uint8_t)(d >> 8); q[10] = (uint8_t)(d >> 16); q[11] = (uint8_t)(d >> 24);
                pl = q;
                if (wcell && c253_sink()) c253_water_flag(type, 0);   /* no Driver 1 sea ground for this query */
                static uint32_t nl;
                if (c480l && nl++ < 20000u)
                    fprintf(stdout, "driver.chicago: C480 f%u pt %d,%d,%d centre %d,%d -> continued %.0f\n",
                            (unsigned)psx_mod_read_word(0x800970D8u), (int)x, (int)y, (int)z, (int)cx, (int)cz, ext * sc);
            }
        }
    }
    s_c917_wcell = wcell;
    if (wcell && c917_on() && pl && le16(pl) != 9 && le16(pl) != 6) {   /* C917 (#424): not water under the car */
        if (deck917) s_c917_dry = (c917_on() & 2) != 0;
        else if (raw917 && le16(raw917) != 9) s_c917_dry = c917_ground(raw917, x2, z2, y, cell);
        else if (address == FINDSURF_FN) {            /* C421 / C480: no plane here, the car's centre decides */
            uint32_t spc = cpu->gpr[29];
            int32_t cx = fr32(spc + 0x34u), cy = fr32(spc + 0x38u), cz = fr32(spc + 0x3Cu), a2, b2, v2;
            const uint8_t* cpl = c236_d2_plane(cx, cy, cz, &a2, &b2, &v2);
            uint32_t cc = road_cell_fast(cx, cz);
            if (cpl && cc) s_c917_dry = c236_water_type((cc >> 16) & 0x3FFu) ? c917_ground(cpl, a2, b2, cy, cc) : le16(cpl) != 4;
        }
    }
    {   static int lg2 = -1; static uint32_t nq;                /* C480 (#177) test aid CHI_C480_LOG=2: the player's StepOneCar queries */
        if (lg2 < 0) { const char* e = getenv("CHI_C480_LOG"); lg2 = e && *e == '2'; }
        if (lg2 && (cpu->gpr[31] == 0x8001D938u || cpu->gpr[31] == 0x8001E488u) && c421_is_player(cpu) && nq++ < 40000u)
            fprintf(stdout, "driver.chicago: C480Q f%u %s pt %d,%d,%d cell %08x wcell %d surf %d h %.0f\n", (unsigned)psx_mod_read_word(0x800970D8u),
                    cpu->gpr[31] == 0x8001E488u ? "W" : "B", (int)x, (int)y, (int)z, (unsigned)cell, wcell, pl ? le16(pl) : -1, pl ? d2sf_height(pl, x2, z2) * sc : 0.0);
    }
    int c253_leaf = pl && c253_on() && c235_active() && le16(pl) >= 16 && le16(pl) < 32;   /* C253: a leaf plane */
    if (s_d2sf_stage == 2) { s_c321_body = 0; return; }
    if (!pl) {                                      /* sea / no data: Driver 1's own surface */
        {   static int lg = -1; static uint32_t nl;             /* C421 (#143) test aid */
            if (lg < 0) { const char* e = getenv("CHI_C421_LOG"); lg = e && *e == '2'; }
            if (lg && (cpu->gpr[31] == 0x8001D938u || cpu->gpr[31] == 0x8001E488u) && nl++ < 20000u)
                fprintf(stdout, "driver.chicago: C421N f%u pt %d,%d,%d cell %08x wcell %d (no D2 plane: Driver 1's answer)\n",
                        (unsigned)psx_mod_read_word(0x800970D8u), (int)x, (int)y, (int)z, (unsigned)cell, wcell);
        }
        if (scratch) {
            if (borrowed == type) { psx_mod_write_word(SURF_PTRS + 4u * type, 0u); borrowed = 0xFFFFFFFFu; }
            { s_c321_body = 0; return; }
        }
        if (s_d2sf_dirty[type]) {
            for (uint32_t k = 0; k < 52u; k += 4u)
                psx_mod_write_word(p0 + k, (uint32_t)le32(s_d2sf_saved[type] + k));
            s_d2sf_dirty[type] = 0;
        }
        { s_c321_body = 0; return; }
    }
    if (scratch) {
        /* borrowed below, once the plane is known */
    } else if (!s_d2sf_isaved[type]) {
        for (uint32_t k = 0; k < 52u; k += 4u) {
            uint32_t v = psx_mod_read_word(p0 + k);
            memcpy(s_d2sf_saved[type] + k, &v, 4);
        }
        s_d2sf_isaved[type] = 1;
    }
    /* C37 round 2 (17.10., user: janky at the joins of slopes): Driver 2's surface is flat planes meeting in creases
     * (ramp -> trench floor, ramp -> street); Driver 1's stiffer car bounced at each crease (pitch overshoot ~70 % at
     * slope_ref's foot, nose dive at its crest). Near the player the answer is the mean over a cross of radius
     * CHI_D2SF_SMOOTH (D2 units, default 512, 0 = exact planes) with central-difference gradients: a plane gives
     * exactly its own height and slope, a crease becomes a vertical curve of 2 R. Samples more than SMOOTH_LIM off the
     * centre plane's own extension (kerbs, walls, other levels) are replaced by that extension. */
    static int32_t smoothR = -1;
    if (smoothR < 0) { const char* e = getenv("CHI_D2SF_SMOOTH"); smoothR = e && *e ? atoi(e) : 512; }
    const uint8_t* npl[4] = { pl, pl, pl, pl };
    int smooth = 0;
    static const int32_t sdx[4] = { 1, -1, 0, 0 }, sdz[4] = { 0, 0, 1, -1 };
    static int c796sharp = -1;   /* #314 C796 (CHI_C796_SHARP, runtime, default OFF; Rio's ship with CHI_C796): the ship plane unsmoothed =
                                 * Driver 2's sharp deck -> stern-ramp crease (C37 / C493 SCALE rounded it over up to 2 x 1280 D2 at speed,
                                 * longer than the ~2000 D2 ramp: the car never met the ramp's full 160-pitch slope) */
    if (c796sharp < 0) { const char* e = getenv("CHI_C796_SHARP"); c796sharp = e && *e == '1'; }
    if (smoothR > 0 && !c421_forced && !(c796sharp && c796_boat_plane(pl))) {   /* C421: a forced no-contact plane is not smoothed */
        int32_t ppx = fr32(0x8009B0BCu), ppz = fr32(0x8009B0C4u);
        if (labs(x - ppx) + labs(z - ppz) < 3000)
            for (int k = 0; k < 4; k++) {
                npl[k] = d2sf_cell(x2 + sdx[k] * smoothR, z2 + sdz[k] * smoothR, vy2);
                if (npl[k]) npl[k] = c235_event_plane(npl[k], x2 + sdx[k] * smoothR, z2 + sdz[k] * smoothR, vy2);
                if (npl[k] != pl) smooth = 1;
            }
    }
    int32_t sR = smoothR;
    if (smooth && c493_fix() && c235_active()) {
        /* C493 (#179) SCALE: C253's street -> leaf crease curve (2 R) scaled with the player's speed for a leaf of <= 50 deg:
         * at full speed (~11.5k u/s, 375 D1 a physics step: Driver 1 steps once a frame) the 1024-D2 curve passed in 3-4 steps and
         * the car's body points struck the leaf (35 deg: pitch rate 3.5M, back-flip). R x clamp((v / CHI_C493_VREF)^CHI_C493_KPOW,
         * 1, CHI_C493_KMAX): below VREF (slow / medium, the user-approved feel) unchanged. Beyond Driver 2's code (Driver 2: a sharp
         * hinge, 4 sub-steps at half our speed); the curve per step stays what medium speed sees. */
        static double vref = -1.0, kpow, kmax;
        if (vref < 0.0) { vref = c493_sub("CHI_C493_VREF", 6000) * 4096.0 / 30.0; kpow = c493_sub("CHI_C493_KPOW", 1); kmax = c493_sub("CHI_C493_KMAX10", 25) / 10.0; }
        int leafc = 0;
        for (int k = -1; k < 4; k++) {
            const uint8_t* q = k < 0 ? pl : npl[k];
            if (q && le16(q) >= 16 && le16(q) < 32 && !c433_steep(q)) leafc = 1;
        }
        double vx = (double)fr32(0x8009B0E4u), vz = (double)fr32(0x8009B0ECu), kk = sqrt(vx * vx + vz * vz) / vref;
        if (kpow == 2) kk *= kk;
        if (kk > kmax) kk = kmax;
        if (leafc && kk > 1.0 && c493_sub("CHI_C493_SCALE", 1)) {
            sR = (int32_t)lround(smoothR * kk); smooth = 0;
            for (int k = 0; k < 4; k++) {
                npl[k] = d2sf_cell(x2 + sdx[k] * sR, z2 + sdz[k] * sR, vy2);
                if (npl[k]) npl[k] = c235_event_plane(npl[k], x2 + sdx[k] * sR, z2 + sdz[k] * sR, vy2);
                if (npl[k] != pl) smooth = 1;
            }
        }
    }
    if (smooth && c433_on() && c433_r() > 0 && c433_r() < smoothR
        && (c433_steep(pl) || c433_steep(npl[0]) || c433_steep(npl[1]) || c433_steep(npl[2]) || c433_steep(npl[3]))) {
        /* C433: at a leaf raised steeper than 50 deg the street -> leaf crease gets only a short curve (CHI_C433_R, D2,
         * default 0 = none: R 96 let the car climb a 70-deg leaf and flip, #143 runs) instead of C253 2 x 512: the car is not lifted before the hinge, its
         * front rolls a little onto the leaf base (Driver 2: the front wheels keep contact while compression <= 800,
         * wheelforces.c), then the steep part stops it */
        sR = c433_r(); smooth = 0;
        for (int k = 0; k < 4; k++) {
            npl[k] = d2sf_cell(x2 + sdx[k] * sR, z2 + sdz[k] * sR, vy2);
            if (npl[k]) npl[k] = c235_event_plane(npl[k], x2 + sdx[k] * sR, z2 + sdz[k] * sR, vy2);
            if (npl[k] != pl) smooth = 1;
        }
    }
    /* the polygon written for a plane depends only on the plane, the cell's rotation / height and the clamp: skip
     * the work (and the guest writes) when this surface already holds it */
    static const uint8_t* last_pl[900];
    static uint32_t last_key[900];
    uint32_t key = (cell & 0xC000FFFFu) ^ (address == FINDSURF_FN ? 0x00010000u : 0u) ^ (scratch ? 0x00020000u : 0u);
    static int32_t last_d[900];
    /* C188: NOT position-free: D is the plane through THIS query point (lround of the height, integer gradient), so a
     * skip answered with the plane of the type's previous query point (+-1, curves more). That made the answer depend on
     * which queries came before - and a replay asks other ones (ControlReplay / DoAutoDirect camera call MapHeight) ->
     * Driver 2 cities' replays drifted from the live game (cars, the player). Default: no skip (every query its own
     * plane, a pure function of the query); CHI_C188=0 or CHI_C188_SF=0 = the old skip. */
    static int c188sf = -1;
    if (c188sf < 0) { const char* e = getenv("CHI_C188"), *f = getenv("CHI_C188_SF"); c188sf = !((e && *e == '0') || (f && *f == '0')); }
    if (!c188sf && !smooth && last_pl[type] == pl && last_key[type] == key && (scratch || s_d2sf_dirty[type])
        && (scratch ? (int32_t)psx_mod_read_word(p0 + 44u) : fr32(p0 + 44u)) == last_d[type])               /* still ours (a level load restores the lump) */
        { s_c321_body = 0; return; }
    if (s_d2sf_stage == 3) { s_c321_body = 0; return; }
    /* y down (D1) at the point and its gradient along x / z (D1 units; the scale cancels) */
    int32_t h0 = d2sf_height(pl, x2, z2), hx = d2sf_height_from(pl, x2, z2, x2 + 32, z2), hz = d2sf_height_from(pl, x2, z2, x2, z2 + 32);   /* C387 */
    double T0 = h0 * sc, gx = (double)(hx - h0) / 32.0, gz = (double)(hz - h0) / 32.0;   /* sdHeightOnPlane is y down (d2surface.levels) */
    if (smooth) {
        /* R31 (user 18.10.: "a very slight bump while driving UP" slope_ref): CHI_D2SF_KERNEL=tri (default) adds the
         * half-radius cross: per axis weights 1 2 3 2 1 at -R, -R/2, 0, R/2, R (a triangle kernel: the crease becomes a
         * curve whose curvature also ramps in, no step at its ends); box = the R cross only (round 2) */
        static int tri = -1;
        if (tri < 0) { const char* e = getenv("CHI_D2SF_KERNEL"); tri = !(e && strcmp(e, "box") == 0); }
        int32_t hk[4], hh[4];
        for (int pass = 0; pass < (tri ? 2 : 1); pass++) {
            int32_t r = pass ? sR / 2 : sR;
            for (int k = 0; k < 4; k++) {
                int32_t qx = x2 + sdx[k] * r, qz = z2 + sdz[k] * r;
                const uint8_t* q = pass ? d2sf_cell(qx, qz, vy2) : npl[k];
                if (pass && q) q = c235_event_plane(q, qx, qz, vy2);
                int32_t ext = d2sf_height_from(pl, x2, z2, qx, qz);   /* C387: the centre plane continued, not re-wrapped */
                int32_t h = q ? d2sf_height(q, qx, qz) : ext;
                /* C253: the crease street -> leaf (up to 70 deg) is smoothed too (a vertical curve of 2 R instead of a
                 * sharp kink that Driver 1's impulse-only body contact hits like a wall); the sea in the gap is not */
                int lf = (q && c253_on() && c235_active() && le16(q) >= 16 && le16(q) < 32) || (c253_leaf && labs(h) < 300);
                /* C433 (#143, user probe 52 snaps 213139 / 213141: 'the bottom of the raised bridge works like an invisible
                 * ramp'): Driver 2 (event.c EventSurface) answers the leaf plane only from the pivot on - no curve before it.
                 * For a leaf steeper than 50 deg (C321's line) the crease is not smoothed any more (the 2 R vertical curve
                 * started 512 D2 before the hinge); <= 50 deg (the jumpable C253 case) unchanged. CHI_C433 (runtime, =1 on). */
                if (lf && c433_on() && c433_r() <= 0 && (c433_steep(q) || (c253_leaf && c433_steep(pl)))) lf = 0;
                if (lf && c493_sharp()) lf = 0;              /* C493 (#171) test knob: Driver 2's sharp hinge at every leaf angle */
                (pass ? hh : hk)[k] = (labs(h - ext) > 120 && !(lf && q && le16(q) != 9)) ? ext : h;   /* SMOOTH_LIM: a kerb / wall / other level */
            }
        }
        if (tri) {
            T0 = (6.0 * h0 + 2.0 * (hh[0] + hh[1] + hh[2] + hh[3]) + hk[0] + hk[1] + hk[2] + hk[3]) / 18.0 * sc;
            gx = 0.5 * (double)(hh[0] - hh[1]) / sR + 0.5 * (double)(hk[0] - hk[1]) / (2.0 * sR);
            gz = 0.5 * (double)(hh[2] - hh[3]) / sR + 0.5 * (double)(hk[2] - hk[3]) / (2.0 * sR);
        } else {
            T0 = (2.0 * h0 + hk[0] + hk[1] + hk[2] + hk[3]) / 6.0 * sc;
            gx = (double)(hk[0] - hk[1]) / (2.0 * sR);
            gz = (double)(hk[2] - hk[3]) / (2.0 * sR);
        }
    }
    if (c912_own) T0 += (gx * c912_dx + gz * c912_dz) * sc;   /* C912: that plane continued to the point */
    /* MapHeight's local coordinates: lx east, lz = rows (south); u / v by the rotation bits */
    int32_t lx = sx % 1500 - 750, lz = sz % 1500 - 750;
    int32_t u, v; double Tu, Tv;
    if (cell & 0x40000000u) { u = lz; v = lx; Tu = -gz; Tv = gx; }
    else                    { u = lx; v = -lz; Tu = gx; Tv = gz; }
    if (cell & 0x80000000u) { u = -u; v = -v; Tu = -Tu; Tv = -Tv; }
    {   static int gsign;
        if (!gsign) { const char* e = getenv("CHI_D2SF_GSIGN"); gsign = (e && *e == '-') ? -1 : 1; }
        Tu *= gsign; Tv *= gsign; }
    if (address == FINDSURF_FN) {   /* the car body's contact normal: Driver 1's physics rolls cars on Driver 2's 45 deg banks */
        static double maxg = -1.0;
        if (maxg < 0.0) { const char* e = getenv("CHI_D2SF_MAXTILT"); double deg = e && *e ? atof(e) : 30.0; maxg = tan(deg * 3.14159265358979 / 180.0); }
        double g = sqrt(Tu * Tu + Tv * Tv), mg = c253_leaf ? 5.671 : maxg;   /* C253: a leaf up to 80 deg (D2: no limit) */
        /* C433 roll-up (#143, Strategy 15.11.: 'drive up a very little, then a wall'): on the leaf's base (leaf height at the
         * point <= CHI_C433_CAP, D2, default 0 = off: no setting gave a small safe roll-up, see NOTES #143) a steep leaf's contact normal is tilted to at most CHI_C433_ROLL (deg, 35):
         * Driver 1's body impulse then lifts the nose instead of stopping it (Driver 2's front wheels ride that base up to
         * compression 800, wheelforces.c); above the base the leaf's real normal (C321 r4 contact) stops the car. The height is
         * the leaf's own (no ramp before the pivot), so the climb ends at the base's top. */
        if (c253_leaf && c433_on() && c433_cap() > 0 && c433_steep(pl) && d2sf_height(pl, x2, z2) <= c433_cap()
            && c421_is_player(cpu)) {
            if (c433_roll_ok()) mg = c433_roll();
        }
        if (g > mg && g > 0.0) { Tu *= mg / g; Tv *= mg / g; }
        /* C321 (Infrastructure #100 10.11., user probe 46: a fully raised Chicago leaf at full speed -> the car climbs and
         * flips): Driver 1's StepOneCar (0x8001D6E4) lifts the car straight UP by its deepest body point's depth (any
         * depth); Driver 2's (REDRIVER2 wheelforces.c StepOneCar) only takes depths 1..799 and moves the car along the
         * surface normal by depth x n_y. Same on a street (n_y ~ 1); on a 35-70 deg leaf Driver 1 jumped the car up the
         * wall. For a leaf plane and the body-point loop's query only (ra 0x8001D938): depth >= 800 (D2) = no contact
         * (answer = just under the point), else the vertical part of Driver 2's lift (depth x n_y^2); the normal stays
         * the leaf's (Driver 1's impulse along it pushes the car back). Wheels, streets, every other caller unchanged.
         * CHI_C321 (runtime, default ON since #100's window; =0 off). */
        if (c493_body(cpu, x, y, z, &T0, Tu, Tv, sc, c253_leaf && Tu * Tu + Tv * Tv <= 1.42)) {
            /* C493 (#179): Driver 2's deepest-point body contact at a lifting bridge (CHI_C493_FIX, c493_body) */
        } else if (c321_on() && c253_leaf && cpu->gpr[31] == 0x8001D938u && Tu * Tu + Tv * Tv > c493_g2()) {   /* r3: steeper than 50 deg only (C493: any)
             * (a 35-deg half-raised leaf keeps C253's jump exactly; 52+ deg is not jumpable anyway, #65) */
            double dep = T0 - (double)y;                        /* y UP: > 0 = the point is under the leaf */
            if (dep > 0.0) {
                double ny2 = 1.0 / (1.0 + Tu * Tu + Tv * Tv);
                double old = T0;
                /* r2: Driver 2 drops points >= 800 deep but steps 8x a frame (4 subframes x RK2) and pushes along the
                 * normal; Driver 1's coarser steps skipped the shallow hinge band (a 70-deg leaf is 800 deep 290 D2 past
                 * the hinge) and the car flew through the raised leaf. Here a deeper point keeps the contact, its depth
                 * capped at 799 (D2): the impulse along the leaf normal stops the car, the vertical lift stays small. */
                double dv = dep < 799.0 * sc ? dep : 799.0 * sc;
                T0 = (double)y + dv * ny2;
                static int lg = -1; static uint32_t nl;
                if (lg < 0) { const char* e = getenv("CHI_C321_LOG"); lg = e && *e == '1'; }
                if (lg && nl++ < 4000u)
                    fprintf(stdout, "driver.chicago: C321 f%u pt %d,%d,%d leaf %.0f -> %.0f (depth %.0f, ny2 %.2f)\n",
                            (unsigned)psx_mod_read_word(0x800970D8u), (int)x, (int)y, (int)z, old, T0, dep, ny2);
            }
        } else if (c421_on() && (cpu->gpr[31] == 0x8001D938u || (cpu->gpr[31] == 0x8001E488u && c421_wheel())) && !c253_leaf) {
            /* C421 (Infrastructure #143 14.11., user probe 50 snaps 210741 / 210826: touching a Chicago highway wall
             * teleports the car up onto the street above): Driver 2's walls along the sunken highways are plain steps of
             * its road surface (trench -1024 next to street 0, D2 units); the wall MODEL's collision box stops the car,
             * but a body corner that pokes past the step line asks for the street plane -> depth ~1350 (D1) -> Driver 1's
             * StepOneCar (0x8001D6E4, body loop 0x8001D930) lifted the whole car by it (any depth). Driver 2 (REDRIVER2
             * wheelforces.c StepOneCar) ignores body points 800+ under the surface ('(surfacePoint[1] - pointPos[1]) - 1U
             * < 799') and lets a wheel 800+ under one rest at compression 12 ('if (newCompression > 800) newCompression =
             * 12'). (1) the same here for every Driver 2 plane (body points: no contact = answer y - 1; wheels: answer
             * y - 2 = compression 18, Driver 1's rest 21 x 12 / 14.3; Driver 1's wheel loop 0x8001E480 pushed such a wheel
             * at full spring, the car rolled toward the wall and the corner rose back into the window). (2) beyond Driver 2,
             * needed for Driver 1's coarser steps (the car still tilted a corner into the window, and ramp walls are < 800):
             * a point whose surface stands CHI_C421_STEP (D2, 400) or more above the plane under the car's CENTRE, continued
             * to the point (StepOneCar's car position copy sp+0x34.., checked by a0 == sp+0x88), is over a wall's step = no
             * contact as in (1). Kerbs / ramps / creases (< 400 over a car length) and leaves (C321 / C433) unchanged;
             * wheels within CHI_C421_WHEEL. Shadow, MapHeight, Driver 1 cities untouched. CHI_C421 (runtime; =1 on). */
            int wheel = cpu->gpr[31] == 0x8001E488u;
            double dep = T0 - (double)y;
            int wall = 0; double step = 0.0;
            if (dep > 0.0) {
                if (dep >= 800.0 * sc) wall = 1;
                else if (c421_step() > 0 && cpu->gpr[4] == cpu->gpr[29] + 0x88u) {
                    uint32_t spc = cpu->gpr[29];
                    int32_t cx = fr32(spc + 0x34u), cy = fr32(spc + 0x38u), cz = fr32(spc + 0x3Cu);
                    int32_t cx2 = (int32_t)(((int64_t)(cx - s_d2sf_offx) << 16) / s_d2sf_scale);
                    int32_t cz2 = (int32_t)(((int64_t)(cz - s_d2sf_offz) << 16) / s_d2sf_scale);
                    int32_t cy2 = (int32_t)(((int64_t)cy << 16) / s_d2sf_scale);
                    const uint8_t* cpl = d2sf_cell(cx2, cz2, cy2);
                    if (cpl && (!(le16(cpl) >= 16 && le16(cpl) < 32) || c919_floor31())) {   /* C919: 16..31 are leaves only in Chicago */
                        step = (double)(d2sf_height(pl, x2, z2) - d2sf_height_from(cpl, cx2, cz2, x2, z2));
                        if (step >= (double)c421_step()) wall = 2;
                    }
                }
            }
            static int lg = -1; static uint32_t nl;
            if (lg < 0) { const char* e = getenv("CHI_C421_LOG"); lg = e && *e ? *e - '0' : 0; }
            if (((lg == 2 && dep > 100.0) || (lg == 1 && wall)) && nl++ < 20000u)
                fprintf(stdout, "driver.chicago: C421%s f%u pt %d,%d,%d floor %.0f depth %.0f step %.0f surf %d -> %s\n", wheel ? "W" : "",
                        (unsigned)psx_mod_read_word(0x800970D8u), (int)x, (int)y, (int)z, T0, dep, step, le16(pl),
                        wall == 1 ? "deep" : wall == 2 ? "step" : "contact");
            if (wall) T0 = (double)y - (wheel ? 2.0 : 1.0);
            if (wall && !wheel && c421_is_player(cpu)) c421_wall_point(cpu, x2, z2, vy2);   /* the player's push */
        }
    }
    if (s_c493_near && (cpu->gpr[31] == 0x8001D938u || cpu->gpr[31] == 0x8001E488u) && c421_is_player(cpu)) {
        static int lg = -1; static uint32_t nl;               /* C493 (#179) test aid CHI_C493_LOG=3: the player's queries at a leaf */
        if (lg < 0) { const char* e = getenv("CHI_C493_LOG"); lg = e && *e == '3'; }
        if (lg && nl++ < 200000u)
            fprintf(stdout, "driver.chicago: C493Q f%u %c pt %d,%d,%d T %.0f dep %.0f g %.3f,%.3f s %d%c", (unsigned)psx_mod_read_word(0x800970D8u),
                    cpu->gpr[31] == 0x8001E488u ? 'W' : 'B', (int)x, (int)y, (int)z, T0, T0 - (double)y, Tu, Tv, pl ? le16(pl) : -1, 10);
    }
    {   static int lg = -1; static uint32_t nl;               /* #314 C796 test aid CHI_C796_QLOG=1: the player's queries on Rio's ship */
        if (lg < 0) { const char* e = getenv("CHI_C796_QLOG"); lg = e && *e == '1'; }
        if (lg && nl < 400000u && address == FINDSURF_FN && (cpu->gpr[31] == 0x8001D938u || cpu->gpr[31] == 0x8001E488u)
            && c421_is_player(cpu) && c796_boat_plane(pl)) {
            nl++;
            fprintf(stdout, "driver.chicago: C796Q f%u %c pt %d,%d,%d h0 %.0f T %.0f dep %.0f g %.4f,%.4f sm %d sR %d\n",
                    (unsigned)psx_mod_read_word(0x800970D8u), cpu->gpr[31] == 0x8001E488u ? 'W' : 'B', (int)x, (int)y, (int)z,
                    h0 * sc, T0, T0 - (double)y, Tu, Tv, smooth, (int)sR);
        }
    }
    double k = 4096.0 / sqrt(1.0 + Tu * Tu + Tv * Tv);
    int32_t A = (int32_t)lround(Tu * k), B = (int32_t)lround(k), C = (int32_t)lround(Tv * k);
    if (B < 1) B = 1;
    int32_t cellh = (int16_t)(fr32u(0x80096858u) ? (cell & 0xFFFFu) : (cell & 0xFFF8u));   /* MapHeight's local_30 */
    int32_t D = (int32_t)(((int64_t)u * A + (int64_t)v * C) / B) - (int32_t)lround(T0) - cellh;
    int foot_ok = 0;
    if (scratch) {
        /* a cell without a surface: when Driver 2's plane gives Driver 1's own flat answer, leave it alone */
        /* C480 (#177): not for one of OUR water cells (wcell: the converter's water / void fill at a road edge, e.g. Rio's tunnel
         * walls): its own height is the water level (cell word 0x2C = 44 under the street), within the 40 of this shortcut, so a
         * car on Driver 2's road there sank 40 and tilted toward the wall; with CHI_C480 Driver 2's plane is written there too */
        /* #314 C796 (CHI_C796_FLAT, runtime, default OFF; Rio's ship with CHI_C796): Rio's ship deck is level for ~3 frames per
         * 128-frame pitch period (EventSurface data[1] = RSIN(cam x 32) >> 9 = 0 -> A = C = 0); over the converter's harbour
         * cells (no ROADSURF surface, height word 44) this shortcut then handed the query back to Driver 1's own cell answer
         * and the car on deck was kicked up ~24 D1 in one frame, then landed (M35 run-up lost ~11 D2 of speed). Driver 2
         * (REDRIVER2 event.c EventSurface) answers its deck plane in every frame: the ship's plane is written as any other */
        static int c796flat = -1;
        if (c796flat < 0) { const char* e = getenv("CHI_C796_FLAT"); c796flat = e && *e == '1'; }
        if (A == 0 && C == 0 && labs(lround(T0) + cellh) <= 40 && !(wcell && c480_on()) && !(c796flat && c796_boat_plane(pl))) {   /* the converter snaps the street (D2 ~22) to 0 */
            if (borrowed == type) { psx_mod_write_word(SURF_PTRS + 4u * type, 0u); borrowed = 0xFFFFFFFFu; }
            { s_c321_body = 0; return; }
        }
        static int scratch_foot;
        foot_ok = scratch_foot; scratch_foot = 1;
        if (borrowed != type || psx_mod_read_word(SURF_PTRS + 4u * type) != D2SF_SCRATCH) {
            psx_mod_write_word(D2SF_SCRATCH, type);       /* SURFACEINFO: type, info 0 */
            psx_mod_write_word(D2SF_SCRATCH + 4u, 1u << 16);   /* heading 0, one polygon */
            psx_mod_write_word(SURF_PTRS + 4u * type, D2SF_SCRATCH);
            borrowed = type;
        }
    } else
        foot_ok = s_d2sf_dirty[type];
    static const int32_t full[8] = { -760, -760, -760, 760, 760, 760, 760, -760 };
    if (!foot_ok) {
        for (int i = 0; i < 8; i++) psx_mod_write_word(p0 + 4u * (uint32_t)i, (uint32_t)full[i]);
        psx_mod_write_half(p0 + 48u, 4u);
    }
    psx_mod_write_word(p0 + 32u, (uint32_t)A);
    psx_mod_write_word(p0 + 36u, (uint32_t)B);
    psx_mod_write_word(p0 + 40u, (uint32_t)C);
    psx_mod_write_word(p0 + 44u, (uint32_t)D);
    {   static int lg = -1;                                   /* C387 (#110) test aid: the written plane near the ramp top */
        if (lg < 0) { const char* e = getenv("CHI_C387_LOG"); lg = e && *e == '3'; }
        int32_t cx_ = fr32(0x8009B0BCu);
        if (lg && cx_ > -15600 && cx_ < -14300 && labs(x - cx_) < 1500)
            fprintf(stdout, "driver.chicago: C387P q %d %d %d cell %08x scr %d sm %d h0 %d T0 %.0f g %.3f %.3f uv %d %d A %d B %d C %d D %d cellh %d" "\n",
                    (int)x, (int)y, (int)z, (unsigned)cell, scratch, smooth, (int)h0, T0, gx, gz, (int)u, (int)v, (int)A, (int)B, (int)C, (int)D, (int)cellh);
    }
    if (!scratch) s_d2sf_dirty[type] = 1;
    last_pl[type] = smooth ? NULL : pl; last_key[type] = key; last_d[type] = D;
    s_c321_body = 0;
}

/* Put the plane the car stands on first in the cell's surface (if marked).
 * Driver 2's rule (dr2roads.c sdGetCell, user 2026-10-12): planes from the top down;
 * the wheel stays on a plane until it is below that plane's switch height, then it
 * takes the next lower one. The switch is Driver 2's own per-level height where the
 * converter found one (SIPOLY pad, relative to the cell height), else the midpoint to
 * the next lower plane, never below that midpoint (an added guard plane must not lift
 * a car) and at least SWITCH_UNDER under the plane. A small hysteresis keeps the
 * current plane. A plane above the wheel never wins any more (the old rule took one
 * up to 100 above: cars rode 70-90 above the street at c20_p2n). */
/* SEL1 debug record (driver_personal_sel_debug): the last selection of this VBlank (the player's own cell) */
static int32_t s_dbg_top_s, s_dbg_best_hgt, s_dbg_y;
static uint32_t s_dbg_stacked, s_dbg_best, s_dbg_cell;
#define SWITCH_HYST  24
#define SWITCH_UNDER 64
#define NO_SWITCH    (-0x8000)
static void select_surface_d2(uint32_t cell, int32_t px, int32_t pz, int32_t y) {
    uint32_t type = (cell >> 16) & 0x3FFu;
    if (!cell || type >= 900u)
        return;
    uint32_t surf = psx_mod_read_word(SURF_PTRS + 4u * type);
    if ((surf & 0x1FFFFFFFu) < 0x10000u || (surf & 0x1FFFFFFFu) >= 0x200000u || rd16(surf + 2u) != 1)
        return;
    int32_t n = rd16(surf + 6u);
    if (n < 2 || n > 8)
        return;
    int32_t hcell = (int16_t)(cell & 0xFFF8u);
    int32_t hgt[8], sw[8], ord[8], cur = 0;
    for (int32_t i = 0; i < n; i++) {
        uint32_t p = surf + 8u + SIPOLY_BYTES * (uint32_t)i;
        int32_t a = rd32(p + 32u), c = rd32(p + 40u), d = rd32(p + 44u), pad = rd16(p + 50u);
        hgt[i] = ((a * px + c * pz) >> 12) - d - hcell;
        sw[i] = pad == NO_SWITCH || pad == 0 ? NO_SWITCH : pad - hcell;   /* 0: a level from before (none) */
        int32_t r = i;                                   /* insertion sort, top first */
        while (r > 0 && hgt[ord[r - 1]] < hgt[i]) { ord[r] = ord[r - 1]; r--; }
        ord[r] = i;
    }
    for (int32_t r = 0; r < n; r++)                      /* rank of the current plane (slot 0) */
        if (ord[r] == 0) cur = r;
    int32_t best = ord[n - 1];                           /* below every switch: the lowest */
    for (int32_t r = 0; r < n - 1; r++) {
        int32_t i = ord[r], mid = (hgt[i] + hgt[ord[r + 1]]) / 2;
        int32_t s = sw[i] == NO_SWITCH || sw[i] < mid ? mid : sw[i];
        if (s > hgt[i] - SWITCH_UNDER)
            s = hgt[i] - SWITCH_UNDER;
        if (r == cur) s -= SWITCH_HYST;                  /* stay on the current plane */
        else if (r < cur) s += SWITCH_HYST;              /* go up only clearly above the switch */
        if (r == 0) s_dbg_top_s = s;
        if (y >= s) { best = i; break; }
    }
    s_dbg_stacked = 1; s_dbg_best = (uint32_t)best; s_dbg_best_hgt = hgt[best];
    if (best == 0)
        return;
    /* The vblank hook runs from the interrupt check and can land inside the
     * engine's polygon loop. The generated polygons share corners and vertex
     * count and differ only in the plane, so only the 4 plane words and the
     * nverts/switch word are swapped (d before it): a torn read mixes at worst a
     * slope with the other plane's d, i.e. an error of a few tens of units, never
     * the other level; nverts is 4 in every polygon. */
    uint32_t p0 = surf + 8u + 32u, pb = surf + 8u + SIPOLY_BYTES * (uint32_t)best + 32u;
    for (uint32_t k = 0; k < 20u; k += 4u) {
        uint32_t w0 = psx_mod_read_word(p0 + k), wb = psx_mod_read_word(pb + k);
        psx_mod_write_word(p0 + k, wb);
        psx_mod_write_word(pb + k, w0);
    }
}

/* The old rule (levels from older converters: every SIPOLY pad is 0): the ground is
 * the highest plane that is not above the wheel (y = car centre minus CAR_CENTRE,
 * plus a tolerance for a compressed suspension): a lower plane can never catch a car
 * that bounced up (wallclimb), a higher one can never pull it down (rampwedge). A car
 * below every plane gets the lowest one. */
#define SELECT_TOLERANCE 100
static void select_surface_nearest(uint32_t cell, int32_t px, int32_t pz, int32_t y) {
    uint32_t type = (cell >> 16) & 0x3FFu;
    if (!cell || type >= 900u)
        return;
    uint32_t surf = psx_mod_read_word(SURF_PTRS + 4u * type);
    if ((surf & 0x1FFFFFFFu) < 0x10000u || (surf & 0x1FFFFFFFu) >= 0x200000u || rd16(surf + 2u) != 1)
        return;
    int32_t n = rd16(surf + 6u);
    if (n < 2 || n > 8)
        return;
    int32_t hcell = (int16_t)(cell & 0xFFF8u);
    int32_t best = -1, besth = -0x7FFFFFFF, lowest = 0, lowh = 0x7FFFFFFF;
    for (int32_t i = 0; i < n; i++) {
        uint32_t p = surf + 8u + SIPOLY_BYTES * (uint32_t)i;
        int32_t a = rd32(p + 32u), c = rd32(p + 40u), d = rd32(p + 44u);
        int32_t hgt = ((a * px + c * pz) >> 12) - d - hcell;
        if (hgt <= y + SELECT_TOLERANCE && hgt > besth) { besth = hgt; best = i; }
        if (hgt < lowh) { lowh = hgt; lowest = i; }
    }
    if (best < 0)
        best = lowest;
    if (best == 0)
        return;
    uint32_t p0 = surf + 8u + 32u, pb = surf + 8u + SIPOLY_BYTES * (uint32_t)best + 32u;
    for (uint32_t k = 0; k < 16u; k += 4u) {
        uint32_t w0 = psx_mod_read_word(p0 + k), wb = psx_mod_read_word(pb + k);
        psx_mod_write_word(p0 + k, wb);
        psx_mod_write_word(pb + k, w0);
    }
}

/* The rule follows the level: the converter writes a switch height or NO_SWITCH into
 * every SIPOLY pad since the Driver 2 rule (2026-10-12); older levels have 0 there and
 * keep the old rule (and loop order) exactly. Set per level, reset on every load. */
static int s_level_d2rule = 0;
static void select_surface(uint32_t cell, int32_t px, int32_t pz, int32_t y) {
    s_dbg_stacked = 0; s_dbg_cell = cell; s_dbg_y = y;
    uint32_t type = (cell >> 16) & 0x3FFu;
    if (!cell || type >= 900u)
        return;
    uint32_t surf = psx_mod_read_word(SURF_PTRS + 4u * type);
    if ((surf & 0x1FFFFFFFu) < 0x10000u || (surf & 0x1FFFFFFFu) >= 0x200000u || rd16(surf + 2u) != 1)
        return;
    int32_t n = rd16(surf + 6u);
    if (n < 2 || n > 8)
        return;
    int d2 = 0;
    for (int32_t i = 0; i < n; i++)
        if (rd16(surf + 8u + SIPOLY_BYTES * (uint32_t)i + 50u) != 0)
            d2 = 1;
    if (d2) {
        s_level_d2rule = 1;
        select_surface_d2(cell, px, pz, y);
    } else {
        select_surface_nearest(cell, px, pz, y);
    }
}

#define SPOOL_SECTORS_LEFT  0x800971F8u   /* > 0 while an area / region spool is in flight */
#define SELECT_IDLE_VBLANKS 60            /* stay idle this long after loading / spooling / restart */
static uint32_t s_select_idle = SELECT_IDLE_VBLANKS;
static int s_level_format = -1;                   /* -1 unknown, 0 old level, 1 with switch pads */

static void surface_select_inner(void) {
    if (getenv("CHI_NO_SELECT"))                  /* bisection switch */
        return;
    if (s_d2sf && chicago_active())               /* C37 phase 1: Driver 2's own lookup answers every query */
        return;
    if (!psx_mod_game_started())
        return;
    /* Never touch surface data while cell / level data is being (re)loaded: level
     * start, area switches, region spools and Play Again (C26 hardening). */
    /* the total is signed: a total stuck below 0 (seen after a teleport during a
     * load) used to keep the selection idle until the next load (stale planes) */
    if (psx_mod_read_word(AREA_LOADING_FLAG) || (int32_t)psx_mod_read_word(SPOOL_SECTORS_LEFT) > 0) {
        s_select_idle = SELECT_IDLE_VBLANKS;
        s_level_d2rule = 0;
        s_level_format = -1;
        return;
    }
    if (s_select_idle) {
        s_select_idle--;
        return;
    }
    int32_t x = rd32(PLAYER_POS), y = rd32(PLAYER_POS + 4u) - CAR_CENTRE, z = rd32(PLAYER_POS + 8u);
    /* Surfaces are shared by every cell with the same relative planes, so a
     * neighbour with the car cell's surface would override its choice: with the
     * Driver 2 rule the car's own cell goes last and wins (older levels: the old
     * order, centre fifth). */
    for (int k = 1; k <= 9; k++) {
        int kk = s_level_d2rule ? k : (k < 5 ? k : k == 5 ? 9 : k - 1);
        int dx = kk == 9 ? 0 : (kk - 1 + (kk > 4)) % 3 - 1, dz = kk == 9 ? 0 : (kk - 1 + (kk > 4)) / 3 - 1;
        int32_t px = 0, pz = 0;
        uint32_t cell = road_cell(x + dx * 1500, z + dz * 1500, &px, &pz);
        if (cell)
            select_surface(cell, px, pz, y);
    }
}

/* SEL1 record (C17 deck snap, 14.10.; driver_personal.c, 0x9F082440 with the Chicago slot on): +8 road-map word of
 * the player's own cell, +12 car y as the selector sees it, +16 idle countdown | D2 rule << 16 | stacked << 17,
 * +20 chosen plane index | its height << 16, +24 the top plane's switch threshold, +28 slot 0's plane d now */
static void surface_select_vblank(void) {
    s_dbg_stacked = 0; s_dbg_cell = 0; s_dbg_best = 0; s_dbg_best_hgt = 0; s_dbg_top_s = 0; s_dbg_y = 0;
    surface_select_inner();
    uint32_t d0 = 0, type = (s_dbg_cell >> 16) & 0x3FFu;
    if (s_dbg_cell && type < 900u) {
        uint32_t surf = psx_mod_read_word(SURF_PTRS + 4u * type);
        if ((surf & 0x1FFFFFFFu) >= 0x10000u && (surf & 0x1FFFFFFFu) < 0x200000u)
            d0 = psx_mod_read_word(surf + 8u + 44u);
    }
    uint32_t w[6] = { s_dbg_cell, (uint32_t)s_dbg_y,
                      (s_select_idle & 0xFFFFu) | ((uint32_t)s_level_d2rule << 16) | (s_dbg_stacked << 17),
                      (s_dbg_best & 0xFFu) | ((uint32_t)s_dbg_best_hgt << 16), (uint32_t)s_dbg_top_s, d0 };
    driver_personal_sel_debug(w);
}

static void surface_select_vblank(void);

/* Every table entry pointing into the area spool buffer -> the empty model.
 * Returns the number of entries redirected. */
static uint32_t redirect_spool_entries(void) {
    uint32_t lo = psx_mod_read_word(MODEL_SPOOL_BUFFER) & 0x1FFFFFFFu;
    uint32_t hi = lo + MODEL_SPOOL_BYTES, n = 0;
    if (!lo)
        return 0;
    for (uint32_t i = 0, c999n = c999_count(); i < c999n; i++) {
        uint32_t p = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * i) & 0x1FFFFFFFu;
        if (p >= lo && p < hi) {
            psx_mod_write_word(MODEL_TABLE_ADDR + 4u * i, s_empty_model);
            n++;
        }
    }
    return n;
}

/* One vblank callback per plugin id: this one also runs the surface selection. */
/* The sea level offset belongs to levels whose water sits at the sand base (the
 * converter since the Driver 2 level rule, 2026-10-12): their marked surfaces carry
 * switch pads (never 0). Older levels (pads 0, e.g. the shipped var_water_sea) keep
 * Driver 1's own sea level exactly. Checked once per load. */
static int level_has_switch_pads(void) {
    for (uint32_t t = 0; t < 900u; t++) {
        uint32_t surf = psx_mod_read_word(SURF_PTRS + 4u * t);
        if ((surf & 0x1FFFFFFFu) < 0x10000u || (surf & 0x1FFFFFFFu) >= 0x200000u || rd16(surf + 2u) != 1)
            continue;
        return rd16(surf + 8u + 50u) != 0;                  /* first polygon's pad */
    }
    return 0;
}


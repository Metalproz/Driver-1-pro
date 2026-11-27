/* C696 (Infrastructure #246, 27.11.; user: 'check all ground burnout trails left behind when doing a sharp turn or burnout with
 * every car, and measure if they actually fit the tyre positions, so they're always correctly positioned, not too wide or too
 * thin'). Included by driver_chicago.c right before c305_skid_entry. CHI_C696=1 (runtime, default OFF).
 *
 * Driver 1 (Ghidra): FUN_800299B8 = GetTyreTrackPositions puts a car's two tracks at the row's (wheel 0 x, -wheel 1 z) and
 * (wheel 2 x + 25, -wheel 3 z), rotated by FUN_8004EAC0 (ra 0x80029ADC) with the car matrix 0x800AF6A0 + 32 car; FUN_80029C00 =
 * AddTyreTrack lays a 40-wide strip from the track point to ONE side (p1 = old + 40 u, p2 = old, p3 = new + 40 u, p4 = new,
 * u = (vz, -vx) / |v|): driving forward the right track covers the outer 40 of the 50 tyre, the left one sits 20 outside its tyre
 * centre (15 past the outer face), reversing puts the right strip fully outside the tyre; the x comes from the FRONT wheels (Las
 * Vegas ambulance: rear axle 30 wider -> both tracks 25-30 inside the rear tyres); the player's row is SKC (C149), in a Driver 1
 * map row 1 = model 1's wheels (Driver 1 quirk; a Driver 1 car pack inherits it: up to 55 off in z). Driver 2 (REDRIVER2 shadow.c
 * GetTyreTrackPositions / AddTyreTrack): the REAR wheels' wheelDisp x -+ 17 = the tyre centre, the strip centred on it, half-width
 * FixHalfRound(35 sin, 13) = 17.5 for the 17 tyre (35 / 34).
 * C696 = Driver 2's rule on Driver 1's tracks for every car that is not a classic Driver 1 car (Driver 2 maps, car packs / twins,
 * the C628 / C637 buses in Driver 1 maps, MINIS, GIANT; classic Driver 1 cars only with CHI_C696_D1=1, user decision):
 *  - track point = the drawn rear tyre centre: the car's OWN row (car 0: row 0, a taken car row m; car 23: its model's row) wheel
 *    1 / 3, x -+ 25 (DrawCarWheels 0x8003B208 draws at +-25 - vx), z; MINIS x 1/4 (every car is drawn at 1/4); GIANT: row 0 holds
 *    the x 1.5 values already (C627 overlay, C251 rule) -> its tyre centre exactly. Written into the vector FUN_8004EAC0 is about to
 *    rotate (rotpoint_entry, ra 0x80029ADC), so Driver 1's own code rotates, offsets, takes the height (car 23: MapHeight at the
 *    tyre) and lays the smoke there (Driver 2: smoke at the track point too).
 *  - strip (FUN_8002A084 entry, before the strips are drawn; new records only): centred on the track line, half-width
 *    round(hw x 35 / 34) (x 1/4 MINIS), hw = the car's drawn tyre half-width noted by wheels_entry (22 Driver 2 car with C424,
 *    25 Driver 1 wheel model, x 1.5 GIANT); MINIS keeps C305's 3 above the road. C305 / C627's own width passes skip these tracks.
 * Off: no hook acts, no word is written (classic bit-exact). Host-only (M8: ~20 guest words: the rear-wheel / -+25 pick in
 * 299B8's loop and a centred strip in 29C00 = a cave; the tyre half-width per car as a guest byte table). */
static int c696_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C696"); v = e && *e == '1'; }
    if (!v) return 0;
    static int tw = -1; static uint32_t twa;                 /* test aid CHI_C696_WORD=1: on / off from a guest word (A/B in one run) */
    if (tw < 0) {
        const char* e = getenv("CHI_C696_WORD"); tw = e && *e == '1';
        if (tw && (twa = psx_mod_alloc_guest_memory(16u, 16u)) != 0u) {
            psx_mod_write_word(twa, 0u);
            fprintf(stdout, "driver.chicago: C696 test word at 0x%08X\n", (unsigned)twa); fflush(stdout);
        }
    }
    if (twa) return psx_mod_read_word(twa) != 0u;
    return 1;
}
static int c696_d1(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C696_D1"); v = e && *e == '1'; } return v; }
static int c696_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C696_LOG"); v = e && *e == '1'; } return v; }
static uint8_t s_c696_hw[25], s_c696_d2[25], s_c696_seen[25];     /* wheels_entry: drawn tyre half-width / Driver 2 car, per car */
static uint8_t s_c696_pair_on[2];                                 /* the pair's last track points were placed by C696 */
static uint8_t s_c696_pair_car[2];
static int8_t s_c696_pair_minis[2];
/* wheels_entry (DrawCarWheels entry, every drawn car): the tyre half-width it gives the shared wheel models */
static void c696_tyre(uint32_t car, int hw, int d2car) {
    if (car >= 25u) return;
    s_c696_hw[car] = (uint8_t)(hw > 0 && hw < 200 ? hw : 25);
    s_c696_d2[car] = (uint8_t)(d2car != 0);
    s_c696_seen[car] = 1;
}
/* a classic Driver 1 car = Driver 1's own car in a Driver 1 map, no cheat scaling, no pack, no Driver 2 bus slot */
static int c696_classic(uint32_t car) {
    if (d2_city() >= 0 || minis_now() || c627_giant_car(car)) return 0;
    if (car == 0u && !chi_c204_player_model() && d1pack_now()) return 0;   /* a car pack (C157) as the own car */
    if (s_c696_seen[car] && s_c696_d2[car]) return 0;                      /* C628 / C637 bus, a taken Driver 2 car */
    return 1;
}
/* rotpoint_entry (FUN_8004EAC0 entry): 1 = the vector was set (a track point of FUN_800299B8) */
static void c696_diag(int why, uint32_t a, uint32_t b) {             /* CHI_C696_LOG: why the track hook did not act (test aid) */
    static uint32_t n[8], tot;
    if (!c696_log()) return;
    static int lastwhy = -1;
    n[why & 7]++;
    if ((++tot % 600u) == 1u || why != lastwhy)
        fprintf(stdout, "driver.chicago: C696 diag calls %u on0 %u demo %u car %u classic %u row %u done %u (last %08X %08X)\n", (unsigned)tot,
                (unsigned)n[1], (unsigned)n[2], (unsigned)n[3], (unsigned)n[4], (unsigned)n[5], (unsigned)n[0], (unsigned)a, (unsigned)b);
    if (why != lastwhy) fflush(stdout);
    lastwhy = why;
}
static int c696_rot(struct CPUState* cpu, uint32_t ra) {
    if (ra != 0x80029ADCu) return 0;
    if (!c696_on()) { c696_diag(1, 0u, 0u); return 0; }
    if (psx_mod_read_word(0x80096844u) == 1u) { c696_diag(2, 0u, 0u); return 0; }   /* attract demo (= c5_demo; C309's recorded tracks) */
    uint32_t cp = (cpu->gpr[22] & 0x1FFFFFFFu) | 0x80000000u, side = cpu->gpr[17];   /* s6 = the car record (KUSEG 0x0009B0A4 here), s1 = 0 / 2 */
    if (cp < 0x8009B0A4u || (cp - 0x8009B0A4u) % 0x18Cu || side > 2u) { c696_diag(3, cp, side); return 0; }
    uint32_t car = (cp - 0x8009B0A4u) / 0x18Cu, pair = car ? 1u : 0u;
    if (car >= 25u) return 0;
    if (!c696_d1() && c696_classic(car)) { s_c696_pair_on[pair] = 0; c696_diag(4, car, 0u); return 0; }
    uint32_t row;
    if (car == 0u) {
        int pm = chi_c204_player_model();
        row = 0x800A0E20u + 100u * (uint32_t)(pm > 0 && pm < 8 ? pm : 0);
    } else
        row = (cpu->gpr[21] & 0x1FFFFFFFu) | 0x80000000u;                                                /* s5 = car_cosmetics[model] (Driver 1's own pick) */
    if ((row & 0x1FFFFFFFu) < 0x10000u || (row & 0x1FFFFFFFu) >= 0x200000u) { c696_diag(5, row, car); return 0; }
    uint32_t w = side ? 3u : 1u;                                             /* the REAR wheel of that side (Driver 2: wheels 1 / 3) */
    int32_t x = (int16_t)psx_mod_read_half(row + 0x40u + 8u * w), z = (int16_t)psx_mod_read_half(row + 0x44u + 8u * w);
    int32_t c = x >= 0 ? x - 25 : x + 25;                                   /* the drawn tyre centre (DrawCarWheels +-25 - vx) */
    int mini = minis_now();
    int32_t lx = mini ? (c >= 0 ? (c + 2) / 4 : -((2 - c) / 4)) : c;
    int32_t lz = mini ? -(z >= 0 ? (z + 2) / 4 : -((2 - z) / 4)) : -z;
    uint32_t v = cpu->gpr[4];
    psx_mod_write_word(v, (uint32_t)lx);
    psx_mod_write_word(v + 8u, (uint32_t)lz);
    if (c696_log() && (!s_c696_pair_on[pair] || s_c696_pair_car[pair] != car || s_c696_pair_minis[pair] != mini) && side == 2u)
        fprintf(stdout, "driver.chicago: C696 car %u row %08X tracks at the rear tyre centres (%d, %d) hw %d%s%s\n", (unsigned)car,
                (unsigned)row, (int)lx, (int)lz, (int)s_c696_hw[car], mini ? " MINIS" : "", c627_giant_car(car) ? " GIANT" : ""), fflush(stdout);
    c696_diag(0, row, (uint32_t)lx);
    if (side == 2u) { s_c696_pair_on[pair] = 1; s_c696_pair_car[pair] = (uint8_t)car; s_c696_pair_minis[pair] = (int8_t)mini; }
    return 1;
}
/* C305 / C627's FUN_8002A084 width passes: 1 = C696 owns track t's strips */
static int c696_managed(uint32_t t) { return t < 4u && c696_on() && s_c696_pair_on[t >> 1]; }
static int32_t c696_rd(uint32_t a) { return (int32_t)psx_mod_read_word(a); }
/* FUN_8002A084 entry (from c305_skid_entry, or its own entry plugin when C305 is off): centre every new strip on its track line */
static void c696_skid(void) {
    static uint32_t seen[4][64][2];
    if (!c696_on()) return;
    for (uint32_t t = 0; t < 4u; t++) {
        uint32_t pair = t >> 1, car = s_c696_pair_car[pair];
        int mini = s_c696_pair_minis[pair];
        int hw = s_c696_seen[car] ? s_c696_hw[car] : (d2_city() >= 0 && !c696_classic(car) ? 22 : 25);
        int32_t half = (hw * 35 * (mini ? 1 : 4) + 68) / 136;               /* round(hw x 35 / 34 (/ 4 MINIS)) */
        if (half < 1) half = 1;
        for (uint32_t i = 0; i < 64u; i++) {
            uint32_t s = 0x800A295Cu + 0xD00u * t + 0x34u * i;
            uint32_t w4 = psx_mod_read_word(s + 4u), w10 = psx_mod_read_word(s + 0x10u);
            if (seen[t][i][0] == w4 && seen[t][i][1] == w10) continue;
            if (s_c696_pair_on[pair]) {
                int32_t ox = c696_rd(s + 0x10u), oz = c696_rd(s + 0x18u), nx = c696_rd(s + 0x28u), nz = c696_rd(s + 0x30u);
                double dx = (double)(nx - ox), dz = (double)(nz - oz), l = sqrt(dx * dx + dz * dz);
                double ux = l >= 0.5 ? dz / l : 0.0, uz = l >= 0.5 ? -dx / l : 1.0;   /* Driver 1's u: (vz, -vx) / |v|, (0, 1) at rest */
                int32_t hx = (int32_t)lround(ux * half), hz = (int32_t)lround(uz * half);
                psx_mod_write_word(s + 0x04u, (uint32_t)(ox + hx)); psx_mod_write_word(s + 0x0Cu, (uint32_t)(oz + hz));
                psx_mod_write_word(s + 0x10u, (uint32_t)(ox - hx)); psx_mod_write_word(s + 0x18u, (uint32_t)(oz - hz));
                psx_mod_write_word(s + 0x1Cu, (uint32_t)(nx + hx)); psx_mod_write_word(s + 0x24u, (uint32_t)(nz + hz));
                psx_mod_write_word(s + 0x28u, (uint32_t)(nx - hx)); psx_mod_write_word(s + 0x30u, (uint32_t)(nz - hz));
                if (mini)                                                    /* C305: 10 -> 3 above the road */
                    for (uint32_t o = 8u; o <= 0x2Cu; o += 0xCu) psx_mod_write_word(s + o, (uint32_t)(c696_rd(s + o) + 7));
            }
            seen[t][i][0] = psx_mod_read_word(s + 4u); seen[t][i][1] = psx_mod_read_word(s + 0x10u);
        }
    }
}
static void c696_skid_entry(struct CPUState* cpu, uint32_t address) { (void)cpu; (void)address; c696_skid(); }

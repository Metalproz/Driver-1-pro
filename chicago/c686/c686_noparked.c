/* C686 (Infrastructure #239 26.11., user via Strategy): with NIGHTMARE (word 0x800933C8) or HELL (0x8009342C) on, no traffic car
 * is parked: none spawn parked, and every car already parked when the cheat comes on is replaced by driving traffic; all 8 maps.
 * Included at the end of driver_chicago.c; c686_frame runs at GlobalTimeStep's entry right after C129 phase 3 (a fixed guest
 * point after Driver 1's AI dispatcher and its spawns, before the physics and the draw: replay-safe, a fresh parked spawn goes
 * in the frame it appeared, never drawn).
 * The two parking paths:
 *  - Driver 1 (every map): FUN_800154A8's parked branch (param 3 == 1, or the road cell's byte +0xB = 0x81 / 0x83 = a parking
 *    spot) makes AI record state 1 (+0x28 road -1 for a car Tanner left); Driver 1's parked handler keeps it standing. Driver 1
 *    cities: such a record (state 1, no cop slot +5) is Driver 1-despawned (FUN_80017C50 = c208_pingout) and the dispatcher
 *    spawns driving traffic instead. Driver 2 cities: every phase-3 spawn takes that branch and C129 decides parked / driving
 *    (below); a state-1 record C129 did not adopt (C284B's Driver 1 parked patrol car) goes the same way.
 *  - Driver 2 (C129, Driver 2 cities): PingInCivCar's tryPingInParkedCars + CivControl's 'try parking it' both need
 *    numParkedCars < maxParkedCars -> maxParkedCars = 0 while the cheat is on (C284's 7 again when it goes off): no parked
 *    ping-in, no traffic car pulls over to park; a C129 car standing parked (thrustState STOP + ctrlState PARKED, or EMPTY =
 *    InitCivState's permanently parked car on a parking-only lane / an AttemptUnPark failure) is pinged out (c129_release + FUN_80017C50, as C208's ping-out) and a driving one pings in.
 * Kept: cars with a cop / chaser slot, the car Tanner left (C204), Driver 2 mission cars (u2_rec_reserved: steal targets, the
 * M33 limo, Caine's compound LORRY, ...), every Driver 1 mode other than Take a Ride / Survival (Undercover, Driving Games:
 * their scripted cars stay). CHI_C686=1 (runtime, default OFF). Host-only (M8: a guest check in the dispatcher's parked
 * branch + the C129 cap). */
static int c686_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C686"); v = e && *e == '1'; }
    return v;
}
static uint32_t s_c686_out[2];                            /* ping-outs: [0] Driver 1 parked records, [1] Driver 2 PARKED */
static int s_c686_was;
static int c686_active(void) {
    if (!c686_on()) return 0;
    if (psx_mod_read_word(0x800933C8u) == 0u && psx_mod_read_word(0x8009342Cu) == 0u) return 0;   /* NIGHTMARE / HELL */
    return 1;
}
/* test aid CHI_C686_LOG=1 (also with CHI_C686 off; reads only): every 30 game frames the parked traffic count = Driver 2 cars
 * standing parked (C129 core state, thrust STOP + ctrl PARKED / EMPTY) + Driver 1 records in the parked state 1 (no cop slot) */
static void c686_count(int d2city) {
    static int lg = -1;
    if (lg < 0) { const char* e = getenv("CHI_C686_LOG"); lg = e && *e == '1'; }
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (!lg || fc % 30u) return;
    int n2 = 0, n1 = 0;
    char ids[96]; size_t il = 0; ids[0] = 0;
    for (uint32_t i = 0; i < 22u; i++) {
        uint32_t rec = C129_REC + 0x50u * i, c = i + 1u;
        uint8_t st = psx_mod_read_byte(rec + 1u);
        if (st == 0u || psx_mod_read_byte(rec + 5u) != 0u) continue;
        if (st == 1u) n1++;
        int ctrl, thr, road, lane, mx;
        if (d2city >= 0 && s_c3_mode[i] == 2u && c129_state((int)c, &ctrl, &thr, &road, &lane, &mx) && (ctrl == 5 || ctrl == 7) && thr == 3) {
            n2++;
            if (il + 4u < sizeof ids) il += (size_t)snprintf(ids + il, sizeof ids - il, " %u", (unsigned)c);
        }
    }
    fprintf(stdout, "driver.chicago: C686 count f%u parked traffic: Driver 2 PARKED %d, Driver 1 state-1 %d (NIGHTMARE %u HELL %u, switch %d)\n",
            (unsigned)fc, n2, n1, (unsigned)psx_mod_read_word(0x800933C8u), (unsigned)psx_mod_read_word(0x8009342Cu), c686_on());
    if (d2city >= 0) {                                     /* C698 (#239): Driver 2's parked counter vs its cap (core) */
        extern void c129_park_stats(int* n, int* mx);
        int pn, pm; c129_park_stats(&pn, &pm);
        fprintf(stdout, "driver.chicago: C686 core f%u numParkedCars %d maxParkedCars %d cars%s\n", (unsigned)fc, pn, pm, ids);
    }
}
/* before C129 phase 3 (its PingIns read maxParkedCars): live and replay frame 0 see the same cap (a replay does not reload the
 * roads, so a cap set after phase 3 diverged at frame 0, c190 Rio NIGHTMARE) */
static void c686_pre(int d2city) {
    if (c686_on() && d2city >= 0) c129_set_max_parked(c686_active() ? 0 : (c284_on() ? 7 : 0));
}
static void c686_frame(int d2city) {
    c686_count(d2city);
    if (!c686_on()) return;
    int act = c686_active();
    if (act != s_c686_was) {
        s_c686_was = act;
        fprintf(stdout, "driver.chicago: C686 no parked traffic %s (%s city, f%u)\n", act ? "ON" : "off", d2city >= 0 ? "Driver 2" : "Driver 1",
                (unsigned)psx_mod_read_word(0x800970D8u));
    }
    if (!act) return;
    if (d2city < 0) {                                       /* Driver 1 maps: Take a Ride (0x17) / Survival (0x13) only */
        uint32_t ty = psx_mod_read_word(0x800967F4u);
        if (ty != 0x17u && ty != 0x13u) return;
    }
    int left = chi_c204_left_car();
    for (uint32_t i = 0; i < 22u; i++) {
        uint32_t rec = C129_REC + 0x50u * i, c = i + 1u;
        uint8_t st = psx_mod_read_byte(rec + 1u);
        if (st == 0u || psx_mod_read_byte(rec + 5u) != 0u || (int)c == left || u2_rec_reserved((int)i)) continue;
        if (d2city >= 0 && s_c3_mode[i] == 2u) {           /* a Driver 2-driven car standing parked (PARKED / EMPTY) */
            int ctrl, thr, road, lane, mx;
            if (!c129_state((int)c, &ctrl, &thr, &road, &lane, &mx) || (ctrl != 5 && ctrl != 7) || thr != 3) continue;
            if (!c208_pingout(i)) continue;
            c129_release((int)c);
            s_c3_mode[i] = 0; s_c3_last[i] = 0;
            c3_mirror(c, 0);
            if (s_c686_out[1]++ < 12u || getenv("CHI_C686_LOG"))
                fprintf(stdout, "driver.chicago: C686 f%u car %u: Driver 2 PARKED -> pinged out (%u)\n",
                        (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)c, (unsigned)s_c686_out[1]);
            continue;
        }
        if (st != 1u) continue;                             /* Driver 1's parked state */
        if (d2city >= 0 && s_c3_mode[i] == 1u) continue;    /* a fresh phase-3 spawn waiting for its Driver 2 lane (C129 decides) */
        if (!c208_pingout(i)) continue;
        if (d2city >= 0) { s_c3_mode[i] = 0; s_c3_last[i] = 0; c3_mirror(c, 0); }
        if (s_c686_out[0]++ < 12u || getenv("CHI_C686_LOG"))
            fprintf(stdout, "driver.chicago: C686 f%u car %u: Driver 1 parked record -> pinged out (%u)\n",
                    (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)c, (unsigned)s_c686_out[0]);
    }
}

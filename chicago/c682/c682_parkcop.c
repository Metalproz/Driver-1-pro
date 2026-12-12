/* C682 (Infrastructure #239 26.11., user probe 61 snapshot 200010, Rio: 'Driver 2 has a spot where only police cars park').
 * Included at the end of driver_chicago.c; called from c129_phase3_frame (Driver 2 cities) for every Driver 2 PingIn.
 *
 * Driver 2's data / rules checked for a police parking zone: REDRIVER2 civ_ai.c (PingInCivCar, CreateStationaryCivCar, the
 * 'try parking it' rule, CreateRoadblock), spool.c SpecialByRegion (Rio specials = models 8-12: bus, Dodge C-Series, GMC
 * Pumper, limousine, Fleetstar: no police vehicle), mission.c, MISSIONS.BLK 56 / 57 (Rio Take a Ride: 8 point targets + the
 * secret car, no car placements), the Rio LEV's 1,257 model names (no car / police props): there is NO zone. Driver 2's only
 * parked-police rule is in PingInCivCar (civ_ai.c 2153-2165): a car that pings in PARKED (thrustState STOP on a parking lane)
 * may be the cop model: modelRandomList[12] = 3 (residentCarModels[3] = the police car) when (Random2(0) & 0x40) == 0, reset
 * to 0 for a driving ping-in (and in mission 32), model = modelRandomList[Random2(0) & 15] -> about 1 in 32 parked cars, any
 * parking lane of the city, controlFlags 0 (a plain parked civilian car with the police body: no cop AI, no siren), palette
 * 0. Our port lets Driver 1 choose the model (SPAWN table) before PingIn decides parked / driving, so no parked car was ever a
 * police car (and C284B pings out Driver 1's own parked patrol cars, which sit at converted Driver 1 spots).
 * Fix (CHI_C682=1, runtime, default OFF): a fresh PARKED Driver 2 ping-in (not a cop ping, no cop slot, not a Driver 2 mission
 * car) becomes the city's police model (Driver 1 model 1, record +0x10 / +0x11, car +2; palette 1 = Driver 1's cop palette)
 * when the Driver 2 draw hits: (r & 0x40) == 0 && ((r >> 8) & 15) == 12, r = a guest-derived hash of the game frame and the
 * car (Random2 stand-in, as C518; stateless so a replay redraws the same cars; Driver 2's carry-over of slot 12 across
 * consecutive parked ping-ins is not reproduced). Driver 2 cities only (C129). Host-only like C129 (M8 list). */
static int c682_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C682"); v = e && *e == '1'; }
    return v;
}
static uint32_t s_c682_made, s_c682_parked;
static uint8_t s_c682_mark[23];                          /* C699: car c is a C682 parked police car (plain traffic, no cop) */
static uint32_t s_c682_markf[23];                        /* C699: the game frame it was made (a replay restarts the frame count) */
/* C699 (#239, CHI_C699 in c204_plugin.c's C248 rule): Driver 2 TannerCanEnterCar refuses only CONTROL_FLAG_COP /
 * COP_SLEEPING cars; a parked police-model civ car (controlFlags 0) is enterable (players.c then notes felony 11 for the
 * police model, as C204's CARFELONY does). 1 = car c is such a car (cleared when its record goes, changes model or gets a
 * cop slot). Exported for the C204 translation unit. */
int chi_c682_parked_police(int c) {
    if (c < 1 || c > 22 || !s_c682_mark[c]) return 0;
    uint32_t rec = 0x80098950u + 0x50u * (uint32_t)(c - 1);
    if (s_c682_markf[c] > psx_mod_read_word(0x800970D8u)   /* made later than now = left over from before a replay / restart */
        || psx_mod_read_byte(rec + 1u) == 0u || (psx_mod_read_byte(rec + 0x10u) & 7u) != 1u || psx_mod_read_byte(rec + 5u) != 0u) {
        s_c682_mark[c] = 0;
        return 0;
    }
    return 1;
}
/* C699 fix (Infrastructure #239 27.11., Strategy: 'the taken parked police car draws as a jagged, garbled shape'): Driver 1's
 * spawner FUN_800154A8 builds the car's deformable vertex copy for the model it spawned (FUN_8003EB0C(car, model): the clean
 * model's vertices 0x800A1AB0[m] + 0x10 (count + 0xC) -> 0x800B09BC + car x 0x400 (x / y / z per 8 bytes), the car's polygon
 * damage bytes (0x800AF97A + car x 0x96, count + 0xE) to 0). C682 turns the car into model 1 AFTER that, so the copy kept
 * the civilian model's vertices: an undamaged AI car draws from the clean model (looked right), but car 0 (taken, C204) and
 * any dented car draw model 1's polygons on those vertices = spikes. Driver 2 picks the model before InitCar (civ_ai.c
 * PingInCivCar: model = modelRandomList[...]; then InitCar(newCar, ..., model, ...)), so its car data always match. Here the
 * same FUN_8003EB0C work for model 1 at every C682 conversion (part of CHI_C682 since Strategy 27.11.; CHI_C699 only decides
 * whether Tanner may enter; host-side copy, M8: a guest call at the conversion). */
static void c682_dent_reset(uint32_t c, uint32_t m) {
    uint32_t h = psx_mod_read_word(0x800A1AB0u + 4u * m);
    if (!h) return;
    if (h < 0x00800000u) h |= 0x80000000u;                  /* KUSEG-style pointer (Driver 1 stores the physical address) */
    uint32_t v = psx_mod_read_word(h + 0x10u), n = psx_mod_read_half(h + 0xCu), np = psx_mod_read_half(h + 0xEu);
    if (!v) return;
    if (v < 0x00800000u) v |= 0x80000000u;
    if (n > 128u) n = 128u;
    uint32_t d = 0x800B09BCu + 0x400u * c;
    for (uint32_t k = 0; k < n; k++)
        for (uint32_t o = 0; o < 6u; o += 2u) psx_mod_write_half(d + 8u * k + o, psx_mod_read_half(v + 8u * k + o));
    uint32_t pb = 0x800AF97Au + 0x96u * c;
    for (uint32_t k = 0; k < np && k < 0x96u; k++) psx_mod_write_byte(pb + k, 0u);
}
static void c682_parked_ping(uint32_t i, uint32_t rec, uint32_t car, int parked, int cop) {
    if (i < 22u) s_c682_mark[i + 1u] = 0;                  /* C699: a fresh ping-in is no C682 car until converted below */
    if (!c682_on() || !parked || cop) return;
    if (psx_mod_read_byte(rec + 5u) != 0u || psx_mod_read_byte(car + 2u) == 1u || u2_rec_reserved((int)i)) return;
    s_c682_parked++;
    uint32_t h = psx_mod_read_word(0x800970D8u) * 2654435761u ^ (i + 1u) * 2246822519u;
    h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13;
    {   /* CHI_C682_EVERY=1: test aid, every parked ping-in is a police car (screenshots); never in a probe. =2 (#302 C782 test aid):
         * only odd car numbers (half police, half civilian parked cars: both unpark rules in one run) */
        static int every = -1;
        if (every < 0) { const char* e = getenv("CHI_C682_EVERY"); every = e && *e == '1' ? 1 : e && *e == '2' ? 2 : 0; }
        if (every == 2 && ((i + 1u) & 1u) == 0u) return;
        if (!every && !((h & 0x40u) == 0u && ((h >> 8) & 15u) == 12u)) return;
    }
    psx_mod_write_byte(rec + 0x10u, 1u); psx_mod_write_byte(rec + 0x11u, 1u); psx_mod_write_byte(car + 2u, 1u);
    s_c682_made++;
    if (i < 22u) { s_c682_mark[i + 1u] = 1u; s_c682_markf[i + 1u] = psx_mod_read_word(0x800970D8u); }
    c682_dent_reset(i + 1u, 1u);                           /* model 1's vertices in the car's dent copy (Strategy 27.11.: part of C682) */
    fprintf(stdout, "driver.chicago: C682 f%u car %u: parked ping-in -> police model (%u of %u parked)\n",
            (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)(i + 1u), (unsigned)s_c682_made, (unsigned)s_c682_parked);
}

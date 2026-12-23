/* C789 (Infrastructure #307, 03.12., user probe 70 Havana M15 'Escape to ferry': "the police cars or chasers are not supposed
 * to jump with you on the boat. also the ferrys platform sprites are not moving along the ferry"). #included by u2_plugin.c
 * after u2_events2.c. CHI_C789 (runtime getenv, default OFF; =1 on). Nothing here runs outside a Driver 2 mission.
 *
 * (1) gStopCops (REDRIVER2 mission.c MRProcessTarget, Target_Point with TARGET_FLAG_POINT_STOP_COPS_TRIGGER 0x200000: the
 *     flag is cleared and gStopCops = {radius, posX, 0, posZ} of the target; cop_ai.c CopControl1: a cop with
 *     |dx| + |dz| < radius x 3 / 2 and SquareRoot0(dx^2 + dz^2) < radius gets thrust 0, handbrake 1 and nothing else that
 *     frame; mission.c InitialiseMissionDefaults: radius 0). M15's T8 (425445, -3444) r 10000 is that target = the ferry jump
 *     point: the script starts its thread right after TriggerEvent(0) ('Make the jump to reach the ferry.'), so every cop
 *     within 10000 of the ramp brakes and none follows the player onto the leaving ferry (M7 has one too). Our core
 *     (u2_core.c process_target) cleared the flag and reported it unsupported (U2_NOTE_UNSUPPORTED, 9): the cops of Driver 1's
 *     pursuit drove on and jumped after the player. Ours: the note stores the zone in U2State.c789_stop (guest memory:
 *     rewind / replays / save states restore it; u2_load zeroes it = InitialiseMissionDefaults), and every game frame at
 *     GlobalTimeStep's entry (after Driver 1's AI wrote its controls, before the physics) every Driver 1 cop in pursuit
 *     (AI record +1 == 4, cop slot +5) inside the zone gets thrust +0xF0 = 0, handbrake +0xFC = 1 (D2's test on D2 units).
 * (2) Ferry 1's car deck (1484) and bow / stern ramps (1468 / 1469): Driver 2 keeps them in the ferry's level-0 cell sub-list
 *     and draws that list through the ferry's event camera (event.c DrawEvents -> SetCamera(ev): pitch data[1] about the x
 *     axis through (camera x, 111, ev z), offset BoatOffset = (0, -data[2], data[4] - position.vz); draw.c cellLevel /
 *     events.draw = 0), so they sail with the ferry; their collision is only for cars on the boat, in the boat's frame
 *     (EventCollisions: carsOnBoat cars shifted by boatOffset around the event-object test). #89's mission port moved only
 *     the FERRY stand-in (u2e2_boat_relink): the deck and ramps stayed at the dock (C737 bobbed them there). Ours: #89's
 *     relink for each of the three objects (cell object x / z = home + the boat's D1 step, cell-list entry relinked into the
 *     cell under it, Driver 1's own cell loop draws it), drawn with the FERRY's mission bob about the moving pivot (C737's
 *     rigid transform on #89's clock 0x800970D8). The three models have no Driver 1 collision block (model +0x20 = 0, in game):
 *     the deck plane (u2e2_plane = EventSurface) carries the cars on board, as before.
 * PS1 (M8): (1) = guest data (target table, U2State, car controls); the same test fits the guest mission code. (2) = guest
 * data writes (cell lists / objects) like #89's relink; the draw transform is C235's host hook (M8 list, as
 * C235 / C240 / C268). */
static int c789_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C789"); v = e && *e == '1'; } return v; }
static int c789_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C789_LOG"); v = e && *e == '1'; } return v; }

/* ---- (1) gStopCops ---- */
static void c789_stopcops_set(int ti) {                       /* MRProcessTarget: TARGET_FLAG_POINT_STOP_COPS_TRIGGER */
    if (!c789_on() || ti < 0 || ti >= U2_MAX_TARGETS || s_u2.magic != U2_MAGIC) return;
    const int32_t* t = u2_tgt(&s_u2, ti);
    s_u2.c789_stop[0] = t[T_D5]; s_u2.c789_stop[1] = t[T_X]; s_u2.c789_stop[2] = t[T_Z];
    if (u2_log() || c789_log())
        fprintf(stdout, "driver.chicago: C789 U2 f%d stop-cops zone from target %d: (%d, %d) r %d (D2)\n", (int)s_u2.frame, ti,
                (int)t[T_X], (int)t[T_Z], (int)t[T_D5]);
}
static int s_c789_held[2];                                     /* test log: cop frames held, cops held this second */
static void c789_stopcops_frame(void) {                        /* cop_ai.c CopControl1's gStopCops test */
    if (!c789_on() || s_u2.magic != U2_MAGIC || !s_u2.active || s_u2.c789_stop[0] <= 0) return;
    int32_t r = s_u2.c789_stop[0], sx = s_u2.c789_stop[1], sz = s_u2.c789_stop[2];
    int n = 0;
    for (int k = 1; k <= U2_NTRAFFIC; k++) {
        uint32_t rec = U2_REC(k - 1), car = U2_CAR(k);
        if (psx_mod_read_byte(rec + 1u) != 4u || !psx_mod_read_byte(rec + 5u)) continue;   /* Driver 1's pursuit cop */
        int32_t x = (int32_t)psx_mod_read_word(car + 0x18u), z = (int32_t)psx_mod_read_word(car + 0x20u);
        if (!(x || z)) continue;
        int32_t dx = u2e2_iabs(u2_to_d2(x, 0) - sx), dz = u2e2_iabs(u2_to_d2(z, 1) - sz);
        if (!(dx + dz < r * 3 / 2)) continue;
        if (!((int64_t)dx * dx + (int64_t)dz * dz < (int64_t)r * r)) continue;            /* SquareRoot0(..) < radius */
        psx_mod_write_word(car + 0xF0u, 0u);                   /* cp->thrust = 0 */
        psx_mod_write_word(car + 0xFCu, 1u);                   /* cp->handbrake = 1 */
        n++;
    }
    s_c789_held[0] += n; if (n > s_c789_held[1]) s_c789_held[1] = n;
    if ((u2_log() || c789_log()) && (s_u2.frame % 30) == 0 && s_c789_held[0]) {
        fprintf(stdout, "driver.chicago: C789 U2 f%d stop-cops: %d cop frame(s) held (max %d at once)\n", (int)s_u2.frame,
                s_c789_held[0], s_c789_held[1]);
        s_c789_held[0] = s_c789_held[1] = 0;
    }
}

/* ---- (2) the boat's level-0 sub-list objects sail with it (C789 Havana ferry 1; C796 Rio's ship) ----
 * REDRIVER2 cell.c / draw.c: the event's level-0 cell sub-list (d2cells.sublist_levels on the player's D2 discs): Havana
 * ferry 1 = FERRY 1476 + deck 1484 + ramps 1468 x 2 / 1469 x 2; Rio's ship = BOAT01 1229 + hull 1228 x 18 + stern ramp 1227
 * x 6 + CRATE 1234 x 13. #89 moves the FERRY / BOAT01 stand-in; these move here. */
static int c796_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C796"); v = e && *e == '1'; } return v; }
/* C888 (Infrastructure #369, 16.12., user probe 80 Havana M16 'Get to the docks and follow up the Rosanna Soto clue': "the
 * platforms doesn't move (the one that the player is standing on). like it's just placed there poorly"). Ferry 2 carries the
 * same level-0 cell sub-list as ferry 1 at its home (D2 (315750, 130740)): FERRY 1476 + deck 1484 + ramps 1468 / 1469 x 2,
 * and a level-100 copy of the docked ferry at its far end (FERRY + deck + ramps at (315723, 135960), d2cells.sublist_levels).
 * Driver 2 (REDRIVER2 event.c): M16's CutsceneEvent -> TriggerEvent(1) moves the one Havana ferry event to HavanaFerryData[6..]
 * (node = &data[10] = 130740); DrawEvents -> SetCamera(ev) draws the level-0 list (flags 0x800: events.draw = 0) through the
 * event camera with BoatOffset z = data[4] - position.vz, so ferry 2's home deck sails with it; level-100 lists are never drawn
 * in play (cell.c GetFirstPackedCop level -1 stops at the first 0x4000 header). Ours: #89 moves the FERRY stand-in, C789 only
 * handled ferry 1, so ferry 2's deck + ramps stayed at home and the level-100 deck + ramps at the dock end were drawn static
 * (the car rode the invisible EventSurface plane across them). Fix (CHI_C888, runtime getenv, default OFF; =1 on): C789's
 * learn / move / relink / bob for ferry 2 (boat 11 = Havana boat_set 1, home = HavanaFerryData[9] / [10]) and, during a Driver 2
 * mission in Havana, every listing of a level-100 deck / ramp at ferry 2's dock end unlinked from the cell lists each frame
 * (no collision block on those models: collision unchanged). PS1 (M8): guest data writes (cell lists / objects) as C789; the
 * bob is C235's host draw hook (M8 list). */
static int c888_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C888"); v = e && *e == '1'; } return v; }
static void c888_dock_frame(void);
#define C789_NOBJ 48
typedef struct { int ok; uint32_t model, e, o, next; int32_t c, ox, oz; } C789Obj;   /* model, entry, object, next, cell, home (D1) */
static C789Obj s_c789o[C789_NOBJ];
static int s_c789_n, s_c789_city;                              /* objects learnt at home this level, for city 1 / 3 */
static void c789_level_reset(void) { memset(s_c789o, 0, sizeof s_c789o); s_c789_n = 0; s_c789_city = 0; }
static int c789_model(int c, uint32_t m) {
    if (c == 1 || c == 11) return m == 1484u || m == 1468u || m == 1469u;         /* deck, bow / stern ramps (#278); 11 = ferry 2 (C888) */
    return m == 1227u || m == 1228u || m == 1234u;                                /* stern ramp, hull, crates */
}
/* C796 (b): the Rio boat plane u2e2_plane answers (EventSurface: deck / stern ramp) gives its height direct (d ^ 0x40000000,
 * #89 r4) - Driver 1's surface hook took the slope from that same plane at +32 (and C37 / C493's smoothing from its
 * continuation): a direct height continues flat, so the car saw a flat step where the ramp rises (no launch: the car
 * only got pushed up by the contact, ~0 vertical speed at the ramp's end). Driver 2 (wheelforces.c) pushes the wheels
 * along the plane's normal (a / b / c), so the car leaves the 160-pitch ramp with its slope. Ours: the plane continues
 * along its own a / b / c (driver_chicago.c d2sf_height_from), Rio only, CHI_C796. */
static int c796_boat_plane(const uint8_t* pl) {
    return pl >= &s_u2e2_ring[0][0] && pl < &s_u2e2_ring[0][0] + sizeof s_u2e2_ring && u2e2_city() == 3 && c796_on();
}
/* the boat that runs now: Havana ferry 1 (CHI_C789) or Rio's ship (CHI_C796); its home (D1) and learn box (D1 half sizes) */
static int c789_boat(int32_t* hx, int32_t* hz, int32_t* bw, int32_t* bl) {
    int c = u2e2_city();
    if (!s_u2.boat_on) return 0;
    if (c == 1 && c888_on() && s_u2.boat_set == 1) { *hx = u2_to_d1(u2e2_havana_ferry[9], 0); *hz = u2_to_d1(u2e2_havana_ferry[10], 1); *bw = 4000; *bl = 4000; return 11; }
    if (c == 1 && c789_on() && s_u2.boat_set == 0) { *hx = u2_to_d1(u2e2_havana_ferry[3], 0); *hz = u2_to_d1(u2e2_havana_ferry[4], 1); *bw = 4000; *bl = 4000; return 1; }
    if (c == 3 && c796_on()) { *hx = u2_to_d1(u2e2_rio_ferry[3], 0); *hz = u2_to_d1(u2e2_rio_ferry[4], 1); *bw = 2600; *bl = 7800; return 3; }
    return 0;
}
/* walk the cells around (x0, z0): learn (first time, at home: every listed object within the box around the boat's home) or
 * find again (a learnt object: same model and home x, z between its home and the boat); every other listing of a found
 * object is unlinked (one listing drawn) */
static void c789_walk(int city, int32_t x0, int32_t z0, int32_t hx, int32_t hz, int32_t bw, int32_t bl, int32_t dz, int learn) {
    uint32_t heads = psx_mod_read_word(0x800970E0u), lst = psx_mod_read_word(0x800970D4u), objs = psx_mod_read_word(0x80097108u);
    int ncx = bw / 3000 + 1, ncz = bl / 3000 + 1;
    for (int gx = -ncx; gx <= ncx; gx++) for (int gz = -ncz; gz <= ncz; gz++) {
        int q, ld; int32_t reg, c = u2e2_cell_of(x0 + 3000 * gx, z0 + 3000 * gz, &q, &reg, &ld);
        if (c < 0 || !ld) continue;
        uint32_t k = psx_mod_read_half(heads + 2u * (uint32_t)c);
        for (int g = 0; k != 0xFFFFu && g < 0x400; g++) {
            uint32_t nx = psx_mod_read_half(lst + 4u * k + 2u), o = psx_mod_read_half(lst + 4u * k), ob = objs + 16u * o;
            uint32_t m = psx_mod_read_word(ob + 12u) >> 16;
            if (c789_model(city, m)) {
                int32_t x = u2e2_rd(ob), z = u2e2_rd(ob + 8u);
                int hit = -1;
                for (int i = 0; i < s_c789_n; i++) {
                    C789Obj* d = &s_c789o[i];
                    if (d->model == m && d->ox == x && z >= d->oz - 1 && z <= d->oz + (dz > 0 ? dz : 0) + 1 &&
                        (!d->ok || d->o == o)) { hit = i; break; }
                }
                if (hit < 0 && learn && s_c789_n < C789_NOBJ && labs(x - hx) < bw && labs(z - hz) < bl) {
                    int dup = 0;                               /* the same object listed in two cells */
                    for (int i = 0; i < s_c789_n; i++) if (s_c789o[i].ok && s_c789o[i].o == o) { dup = 1; hit = i; break; }
                    if (!dup) { hit = s_c789_n++; s_c789o[hit].model = m; s_c789o[hit].ox = x; s_c789o[hit].oz = z; s_c789o[hit].ok = 0; }
                }
                if (hit >= 0) {
                    C789Obj* d = &s_c789o[hit];
                    if (!d->ok) { d->e = k; d->o = o; d->c = c; d->ok = 1; d->next = nx; }
                    else if (o == d->o && k != d->e) u2e2_unlink(c, k);   /* a second listing of the same object */
                }
            }
            k = nx;
        }
    }
}
static void c789_deck_frame(void) {                            /* after u2e2_boat_relink (GlobalTimeStep entry) */
    int32_t hx, hz, bw, bl;
    c888_dock_frame();                                         /* C888 (CHI_C888) */
    int city = c789_boat(&hx, &hz, &bw, &bl);
    if (!city) return;
    if (s_c789_city != city) { c789_level_reset(); s_c789_city = city; }
    int32_t bz = u2_to_d1(s_u2.boat_z, 1), dz = bz - hz;
    uint32_t objs = psx_mod_read_word(0x80097108u), lst = psx_mod_read_word(0x800970D4u), heads = psx_mod_read_word(0x800970E0u);
    {   static uint32_t g616; if (c616_new(&g616, 2)) for (int i = 0; i < s_c789_n; i++) s_c789o[i].ok = 0; }   /* C616 (2): found again after a rewind */
    int lost = 0;
    for (int i = 0; i < s_c789_n; i++) {
        C789Obj* d = &s_c789o[i];
        if (!d->ok) { lost = 1; continue; }
        int alive = psx_mod_read_half(lst + 4u * d->e) == d->o && (psx_mod_read_word(objs + 16u * d->o + 12u) >> 16) == d->model;
        if (!alive) {                                          /* its region reloaded: the entry is another one now */
            if (d->c >= 0 && psx_mod_read_half(heads + 2u * (uint32_t)d->c) == d->e)
                psx_mod_write_half(heads + 2u * (uint32_t)d->c, (uint16_t)d->next);
            d->ok = 0; lost = 1;
        } else if (d->c >= 0 && !u2e2_list_has(d->c, d->e)) d->c = -1;
    }
    if (!s_c789_n || lost) {                                   /* learn at home (idle) / find again at home and at the boat */
        c789_walk(city, hx, hz, hx, hz, bw, bl, dz, !s_c789_n && (!dz || city == 11));
        if (dz) c789_walk(city, hx, bz, hx, hz, bw, bl, dz, 0);
        if (c789_log()) fprintf(stdout, "driver.chicago: C789 U2 f%d city %d boat objects %d (step %d)\n", (int)s_u2.frame, city, s_c789_n, (int)dz);
    }
    for (int i = 0; i < s_c789_n; i++) {
        C789Obj* d = &s_c789o[i];
        if (!d->ok) continue;
        int32_t nx = d->ox, nz = d->oz + dz;
        int q, ld; int32_t reg, t = u2e2_cell_of(nx, nz, &q, &reg, &ld);
        if (t < 0 || !ld) t = -1;
        if (t != d->c) {
            if (d->c >= 0) u2e2_unlink(d->c, d->e);
            if (t >= 0) { d->next = psx_mod_read_half(heads + 2u * (uint32_t)t); u2e2_link(t, d->e); }
            d->c = t;
        }
        uint32_t ob = objs + 16u * d->o;
        if (u2e2_rd(ob) != nx) psx_mod_write_word(ob, (uint32_t)nx);
        if (u2e2_rd(ob + 8u) != nz) psx_mod_write_word(ob + 8u, (uint32_t)nz);
    }
    if (c789_log() && (s_u2.frame % 60) == 0 && s_c789_n)
        fprintf(stdout, "driver.chicago: C789 U2 f%d city %d %d boat objects, first model %u cell %d at %d %d (step %d)\n", (int)s_u2.frame,
                city, s_c789_n, (unsigned)s_c789o[0].model, (int)s_c789o[0].c, (int)s_c789o[0].ox, (int)(s_c789o[0].oz + dz), (int)dz);
}
/* C888: the level-100 copy of the docked ferry 2 (deck 1484, ramps 1468 / 1469 x 2 around D2 (315723, 135960)) is not drawn
 * during a Driver 2 mission in Havana (D2 never draws level-100 lists in play); ferry 2's own moving objects are kept */
static int s_c888_hid;
static void c888_dock_frame(void) {
    if (!c888_on() || u2e2_city() != 1 || s_u2.magic != U2_MAGIC || !s_u2.active) return;
    int32_t dx0 = u2_to_d1(315723, 0), dz0 = u2_to_d1(135960, 1);
    uint32_t heads = psx_mod_read_word(0x800970E0u), lst = psx_mod_read_word(0x800970D4u), objs = psx_mod_read_word(0x80097108u);
    int n = 0;
    for (int gx = -1; gx <= 1; gx++) for (int gz = -2; gz <= 2; gz++) {
        int q, ld; int32_t reg, c = u2e2_cell_of(dx0 + 3000 * gx, dz0 + 3000 * gz, &q, &reg, &ld);
        if (c < 0 || !ld) continue;
        uint32_t k = psx_mod_read_half(heads + 2u * (uint32_t)c);
        for (int g = 0; k != 0xFFFFu && g < 0x400; g++) {
            uint32_t nx = psx_mod_read_half(lst + 4u * k + 2u), o = psx_mod_read_half(lst + 4u * k), ob = objs + 16u * o;
            uint32_t m = psx_mod_read_word(ob + 12u) >> 16;
            if (m == 1484u || m == 1468u || m == 1469u) {
                int32_t x = u2e2_rd(ob), z = u2e2_rd(ob + 8u);
                int own = 0;                                   /* ferry 2's own (moving) deck / ramps */
                if (s_c789_city == 11) for (int i = 0; i < s_c789_n; i++) if (s_c789o[i].ok && s_c789o[i].o == o) { own = 1; break; }
                if (!own && labs(x - dx0) < 600 && labs(z - dz0) < 3000 && x != u2_to_d1(315660, 0) && x != u2_to_d1(315900, 0) &&
                    x != u2_to_d1(315750, 0)) { u2e2_unlink(c, k); n++; }
            }
            k = nx;
        }
    }
    if (n && (u2_log() || c789_log())) fprintf(stdout, "driver.chicago: C888 U2 f%d ferry 2 dock-end level-100 deck / ramps unlinked %d (D2: not drawn)\n", (int)s_u2.frame, n);
    s_c888_hid += n;
}
/* the boat's objects drawn with its mission bob (u2e2_boat_xform's clock and pitch / lift, + Rio's detonation rock) about the
 * moving pivot (camera x, 111 Havana / 256 Rio, boat z) = DrawEvents' SetCamera(ev) */
static int c789_xform(uint32_t model, int32_t x, int32_t y, int32_t z, double T[3][3], int32_t np[3]) {
    int32_t hx, hz, bw, bl;
    int city = c789_boat(&hx, &hz, &bw, &bl);
    if (!city || !c789_model(city, model)) return 0;
    double sc = (double)s_d2sf_scale / 65536.0;
    int32_t bx = u2_to_d1(s_u2.boat_x, 0), bz = u2_to_d1(s_u2.boat_z, 1), fy = (int32_t)lround((city == 3 ? 256.0 : 111.0) * sc);
    if (labs(x - bx) >= bw || labs(z - bz) >= bl) return 0;
    int32_t cam = (int32_t)psx_mod_read_word(0x800970D8u);
    double r = u2e2_bob_pitch(cam) * 6.283185307179586 / 4096.0, c = cos(r), s = sin(r);
    double R[3][3] = { { 1, 0, 0 }, { 0, c, -s }, { 0, s, c } };
    double dy = (double)(y - fy), dzz = (double)(z - bz);
    np[0] = x; np[1] = fy + (int32_t)lround(c * dy - s * dzz) - (int32_t)lround(u2e2_bob_lift(cam) * sc);
    np[2] = bz + (int32_t)lround(s * dy + c * dzz);
    memcpy(T, R, sizeof R);
    return 1;
}

/* driver_chicago_02_bridge_physics.c: part 2 of 15 of driver_chicago.c (C897).
 * #included by driver_chicago.c in this order, not compiled alone; it uses the statics of the parts before it.
 * Holds:
 *   - bridge contact and deep water (C253, C421, C433, C515), Las Vegas Lakes / tunnels (C867, C889)
 *   - cop pathing + car barriers (C237, C492), the bridge at full speed (C493)
 *   - debris (C249, C606), Driver 2 gravity (C267), cop speed (C294, C755), slope force (C321)
 ==== C897 end of the part header ==== */
/* ---- C253 (Infrastructure #65 08.11., user probe 44): bridge round 2 + deep water ------------------------------------
 * (1) Leaves: Driver 2's physics stands on a leaf's real slope (no tilt limit in FindSurfaceD2; EventSurface's plane).
 *     Ours clamped every FindSurfaceD2 normal to 30 deg (CHI_D2SF_MAXTILT, for D2's 45-deg banks), so on a 35-70 deg leaf
 *     the car met a 30-deg surface through each point: it stalled / bounced on the leaf, lost the speed it needs for the
 *     jump and dropped into the gap. C253: a leaf plane keeps its real normal (up to 80 deg). And Driver 1's body points
 *     (12 per car, impulses, no lift-out like D2's deepest-point 'lift') sink deeper into a slope than Driver 2's, so
 *     EventSurface's 'more than 200 under the leaf = sea' let points that hit the leaf fast fall through it: the margin
 *     is CHI_C253_MARGIN (D2 units, default 1000; anything under a raised leaf is >= 2048 below it).
 * (2) Deep water (Driver 2: no surface / sea plane / the gap under a raised leaf): the player car lands ON the water and
 *     Driver 1's own drowning runs (user: "land ON the water and then the regular water animation plays"): wheels get
 *     Driver 1's sea ground (FindSurfaceD2's sea branch: wave table 0x8008EAA8 + sea word SEA_LEVEL_ADDR, minus (100 - timer)
 *     / 2 once sinking), the centre test of FUN_8003A698 (25 frames 0x80097004 with the velocity damped >> 4, then the
 *     100-frame sequence of FUN_8002360C: control off, camera orbit, timer 0x800970DC, game over) - started here because
 *     Driver 1's test reads the CELL's water flag (the gap under a leaf is a road cell). Shallow water (D2 type 6) stays
 *     Driver 2's (C236). CHI_C253 (runtime, default ON; =0 off); CHI_C253_SINK=0 keeps C236's deep end. */
static int c480_on(void) {                                 /* C480 (#177): even Driver 2 road at our water / void cells (CHI_C480) */
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C480"); on = e && *e == '1'; }
    return on;
}
static int c253_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C253"); on = !(e && *e == '0'); }   /* default ON (tested 08.11., #65) */
    return on;
}
static int32_t c253_margin(void) {
    static int32_t m = -1;
    if (m < 0) { const char* e = getenv("CHI_C253_MARGIN"); m = c253_on() ? (e && *e ? atoi(e) : 1000) : 200; }
    return m;
}
static int c253_sink(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C253_SINK"); on = c253_on() && !(e && *e == '0'); }
    return on && c236_active();
}
/* Driver 1's sea ground for a wheel (FindSurfaceD2 0x8001EF9C..): a direct-height Driver 2 plane (b = 0x4000) */
static const uint8_t* c253_sea_plane(void) {
    static uint8_t o[12];
    uint32_t wa = 0x8008EAA8u + 4u * (psx_mod_read_word(0x800970FCu) & 0xFFFu);   /* lhu (idx << 2) - 0x1558 */
    int32_t wave = (int32_t)((uint32_t)psx_mod_read_half(wa) << 16) >> 23;
    int32_t H = wave + (int32_t)psx_mod_read_word(SEA_LEVEL_ADDR);           /* S4a sea word (Chicago -1084) */
    if (psx_mod_read_word(0x80097004u) == 0u) H -= (100 - (int32_t)psx_mod_read_word(0x800970DCu)) / 2;
    int32_t h2 = (int32_t)(((int64_t)H << 16) / s_d2sf_scale), d = -h2;
    o[0] = 9; o[1] = 0; o[2] = 0; o[3] = 0; o[4] = 0x00; o[5] = 0x40; o[6] = 0; o[7] = 0;
    o[8] = (uint8_t)d; o[9] = (uint8_t)(d >> 8); o[10] = (uint8_t)(d >> 16); o[11] = (uint8_t)(d >> 24);
    return o;
}
/* event.c EventSurface for a plane of leaf i (surface 16 + i): a tilted plane written in d2sf_height's form (b != 0, so
 * the hook's finite differences see the slope; Driver 2 keeps the slope in a / b / c too); c236_sea = GetSeaPlane() */
static const uint8_t* u2e2_plane(const uint8_t* pl, int32_t x2, int32_t z2, int32_t vy2);   /* C268 #89 (u2_events2.c) */
/* C321 (#100): set by the d2sf hook while it answers the body-point query of StepOneCar (ra 0x8001D938) with CHI_C321 on */
static int s_c321_body;
static int s_c493_near;                         /* C493 (#179) test aid: the player is at a leaf crossing (CHI_C493_TRACE) */
/* C433 (#143): closer to Driver 2 at a raised leaf's hinge (no smoothed crease, no extra velocity stop); default OFF */
static int c433_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C433"); on = e && *e == '1'; }
    return on;
}
static int32_t c433_r(void) {                  /* C433: crease curve radius at a steep leaf, D2 units (0 = none) */
    static int32_t v = -1;
    if (v < 0) { const char* e = getenv("CHI_C433_R"); v = e && *e ? atoi(e) : 0; }
    return v;
}
static int c493_r3_steep(void) {                /* C493 R3 STEEP (#179; defined early: c433_cap uses it) */
    static int on = -1;
    if (on < 0) { const char* f = getenv("CHI_C493_FIX"), *r = getenv("CHI_C493_R3"), *t = getenv("CHI_C493_R3_STEEP");
                  on = f && *f == '1' && r && *r == '1' && t && *t == '1'; }
    return on;
}
static int32_t c433_cap(void) {                /* C433: height of the leaf base a car may ride up (D2, 0 = off) */
    static int32_t v = -1;
    if (v < 0) { const char* e = getenv("CHI_C433_CAP"); v = e && *e ? atoi(e) : 0;
                 if (!(e && *e) && c493_r3_steep()) v = 250; }       /* C493 R3 STEEP (#179): Driver 2's roll-up of the base */
    return v;
}
static double c433_roll(void) {                /* C433: the base's contact tilt, as a gradient (CHI_C433_ROLL deg, 35) */
    static double g = -1.0;
    if (g < 0.0) { const char* e = getenv("CHI_C433_ROLL"); double d = e && *e ? atof(e) : 35.0; g = tan(d * 3.14159265358979 / 180.0); }
    return g;
}
/* C433 roll-up guards (#143 runs: an unguarded 35-deg base pitched the car 72 deg up / flipped it at 5000 u/s): the base
 * rolls only while the player is slower than CHI_C433_SPD (u/s, 6000) and pitched up less than CHI_C433_PITCH (deg, 25);
 * beyond that the base is the wall again (the flat stop) */
static int c433_roll_ok(void) {
    static double spd = -1.0, pc = -1.0;
    if (spd < 0.0) { const char* e = getenv("CHI_C433_SPD"); spd = (e && *e ? atof(e) : c493_r3_steep() ? 20000.0 : 6000.0) * 4096.0 / 30.0; }
    if (pc < 0.0) { const char* e = getenv("CHI_C433_PITCH"); pc = cos((e && *e ? atof(e) : c493_r3_steep() ? 60.0 : 25.0) * 3.14159265358979 / 180.0) * 4096.0; }   /* C493 R3 STEEP: the pitch cap does the guarding */
    double vx = (double)fr32(0x8009B0E4u), vz = (double)fr32(0x8009B0ECu);
    int32_t m11 = (int16_t)psx_mod_read_half(0x8009B0B0u);
    return sqrt(vx * vx + vz * vz) < spd && (double)m11 > pc;
}
/* C493 (Infrastructure #171 18.11., user probe 54: the lifting bridge at FULL speed throws the car or stops it dead; Driver 2
 * reference devtest/infra171/r2bfull): experiment knobs, all default OFF. CHI_C493=1: C321's Driver 2 body-point rule (depth
 * window 800, lift = depth x n_y along the normal) for a leaf of ANY slope (CHI_C493_DEG, default 0; C321 alone: > 50 deg);
 * CHI_C493_SHARP=1: no crease smoothing at a leaf of any angle (Driver 2 event.c EventSurface: the plane from the pivot on). */
static double c493_g2(void) {
    static double g2 = -1.0;
    if (g2 < 0.0) {
        const char* e = getenv("CHI_C493");
        if (e && *e == '1') { const char* d = getenv("CHI_C493_DEG"); double t = tan((d && *d ? atof(d) : 0.0) * 3.14159265358979 / 180.0); g2 = t * t; }
        else g2 = 1.42;
    }
    return g2;
}
static int c493_sharp(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C493_SHARP"); on = e && *e == '1'; }
    return on;
}
static int c433_steep(const uint8_t* q) {      /* a leaf plane (surface 16..31) raised steeper than 50 deg (rot > 569) */
    if (!q || le16(q) < 16 || le16(q) >= 32) return 0;
    int32_t r = s_c235_rot[(le16(q) & 0xFFEF) & 15];
    return (r < 0 ? -r : r) > 569;
}
static int c321_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C321"); on = !(e && *e == '0'); }   /* default ON since #100's window 11.11. */
    return on;
}
/* C421 (#143): Driver 2's body-point depth window (>= 800 D2 under the surface = no contact) for every Driver 2 plane */
static int c421_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C421"); on = e && *e == '1'; }   /* default OFF until tested + window */
    return on;
}
/* C421 push (beyond Driver 2): where Driver 2 has no collision box along a wall's step (e.g. a sunken highway's side
 * under a street-level block: the block's box stands above the street, CarBuildingCollision's |car y + box y| test
 * misses a car in the trench), its car would slide into the ground once its body points are ignored. Here a body point
 * of the player that sits over a wall (C421 deep / step / void) asks for a horizontal push: the distance from the point
 * back toward the car centre to the first Driver 2 ground within CHI_C421_STEP of the point's height (the wall line);
 * after the physics (c236_post_physics) the car moves that far away from the wall and loses its velocity into it
 * (C321 option B's way). Plus a rescue: a centre 800+ (D2) under the surface moves to the nearest ground at its height
 * within 1600 D2. CHI_C421_PUSH (within CHI_C421, default 1). Host-only like the d2sf hook (M8: guest StepOneCar). */
static int c421_on(void);
static int32_t c421_step(void);
static struct { uint32_t fc; double pen, dx, dz; } s_c421_req;
static int c421_push_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C421_PUSH"); on = !(e && *e == '0'); }
    return on && c421_on();
}
/* StepOneCar's query belongs to the player: its car position copy (sp+0x34 / 0x3C) is the player's (0x8009B0BC / C4)
 * and FindSurfaceD2's 4th argument (the car's first byte) is 0 (s-registers are not reliable at a hook) */
static int c421_is_player(struct CPUState* cpu) {
    uint32_t spc = cpu->gpr[29];
    return cpu->gpr[7] == 0u && cpu->gpr[4] == spc + 0x88u && fr32(spc + 0x34u) == fr32(0x8009B0BCu)
        && fr32(spc + 0x3Cu) == fr32(0x8009B0C4u);
}
#include "chicago/c919/c919_glide.c"   /* C919 (#426): the push goes along the wall's own normal (CHI_C919, default off) */
static void c421_wall_point(struct CPUState* cpu, int32_t x2, int32_t z2, int32_t vy2) {
    if (!c421_push_on()) return;
    uint32_t spc = cpu->gpr[29];
    int32_t cx = fr32(spc + 0x34u), cz = fr32(spc + 0x3Cu);
    int32_t cx2 = (int32_t)(((int64_t)(cx - s_d2sf_offx) << 16) / s_d2sf_scale);
    int32_t cz2 = (int32_t)(((int64_t)(cz - s_d2sf_offz) << 16) / s_d2sf_scale);
    double ddx = (double)(cx2 - x2), ddz = (double)(cz2 - z2), L = sqrt(ddx * ddx + ddz * ddz);
    if (L < 1.0) return;
    double ux = ddx / L, uz = ddz / L, pen = -1.0;
    int32_t lim = c421_step() > 0 ? c421_step() : 400;
    for (double t = 0.0; t <= L; t += 16.0) {
        int32_t sx = x2 + (int32_t)lround(ux * t), sz = z2 + (int32_t)lround(uz * t);
        const uint8_t* q = d2sf_cell(sx, sz, vy2);
        if (!q || le16(q) == 9 || le16(q) == 6) continue;
        int32_t h = d2sf_height(q, sx, sz);
        if (h - vy2 < lim && h - vy2 > -1000) { pen = t; break; }
    }
    if (pen > 0.0 && c919_on() && !c919_normal(x2, z2, vy2, lim, &ux, &uz, &pen)) return;
    if (pen <= 0.0 || pen > 400.0) return;           /* a body corner pokes a few hundred at most */
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (s_c421_req.fc != fc || pen > s_c421_req.pen) { s_c421_req.fc = fc; s_c421_req.pen = pen; s_c421_req.dx = ux; s_c421_req.dz = uz; }
}
static void c421_move(uint32_t car, double mx, double mz) {   /* D1 units; position + its copies, as c321_push */
    int32_t px = (int32_t)lround(mx), pz = (int32_t)lround(mz);
    if (px) { psx_mod_write_word(car + 0x18u, (uint32_t)(fr32(car + 0x18u) + px)); psx_mod_write_word(car + 0xC8u, (uint32_t)(fr32(car + 0xC8u) + px));
              psx_mod_write_word(car + 0x24u, (uint32_t)(fr32(car + 0x24u) + px * 16)); }
    if (pz) { psx_mod_write_word(car + 0x20u, (uint32_t)(fr32(car + 0x20u) + pz)); psx_mod_write_word(car + 0xD0u, (uint32_t)(fr32(car + 0xD0u) + pz));
              psx_mod_write_word(car + 0x2Cu, (uint32_t)(fr32(car + 0x2Cu) + pz * 16)); }
    double hn = sqrt(mx * mx + mz * mz);
    if (hn > 0.0) {                                   /* the velocity into the wall is removed */
        double nx = mx / hn, nz = mz / hn;
        double vx = (double)fr32(car + 0x40u), vz = (double)fr32(car + 0x48u), vn = vx * nx + vz * nz;
        if (vn < 0.0) {
            psx_mod_write_word(car + 0x40u, (uint32_t)(int32_t)lround(vx - vn * nx));
            psx_mod_write_word(car + 0x48u, (uint32_t)(int32_t)lround(vz - vn * nz));
        }
    }
}
static void c421_push(uint32_t car) {
    if (!c421_push_on() || !s_d2sf) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    double sc = (double)s_d2sf_scale / 65536.0;
    static int lg = -1;
    if (lg < 0) { const char* e = getenv("CHI_C421_LOG"); lg = e && *e ? *e - '0' : 0; }
    if (s_c421_req.fc == fc && s_c421_req.pen > 0.0) {
        /* only a car moving INTO the wall is pushed, at most 160 D1 a frame (a body point that stays over a wall while
         * the car moves along / away from it must not slide the car: the first sweep flung cars along void edges) */
        double vx = (double)fr32(car + 0x40u), vz = (double)fr32(car + 0x48u);
        double vin = vx * s_c421_req.dx + vz * s_c421_req.dz;    /* < 0: toward the wall */
        double d = (s_c421_req.pen + 8.0) * sc;
        if (d > 160.0) d = 160.0;
        if (vin < 0.0) {
            c421_move(car, s_c421_req.dx * d, s_c421_req.dz * d);
            if (lg) fprintf(stdout, "driver.chicago: C421P f%u push %.0f (%.2f, %.2f)\n", (unsigned)fc, d, s_c421_req.dx, s_c421_req.dz);
        }
        s_c421_req.pen = 0.0;
        return;
    }
    {   static int rs = -1;                          /* the rescue is a test option (CHI_C421_RESCUE=1), default off */
        if (rs < 0) { const char* e = getenv("CHI_C421_RESCUE"); rs = e && *e == '1'; }
        if (!rs) return; }
    /* rescue: the centre inside the ground (800+ D2 under the only / chosen surface at its height) */
    int32_t x2, z2, vy2;
    const uint8_t* pl = c236_d2_plane(fr32(car + 0x18u), fr32(car + 0x1Cu), fr32(car + 0x20u), &x2, &z2, &vy2);
    if (!pl || le16(pl) == 9 || le16(pl) == 6 || (le16(pl) >= 16 && le16(pl) < 32)) return;
    if (d2sf_height(pl, x2, z2) - vy2 < 800) return;
    for (int32_t r = 64; r <= 1600; r += 64)
        for (int k = 0; k < 16; k++) {
            double a = k * 3.14159265358979 / 8.0;
            int32_t sx = x2 + (int32_t)lround(cos(a) * r), sz = z2 + (int32_t)lround(sin(a) * r);
            const uint8_t* q = d2sf_cell(sx, sz, vy2);
            if (!q || le16(q) == 9 || le16(q) == 6) continue;
            int32_t h = d2sf_height(q, sx, sz);
            if (h - vy2 < 300 && h - vy2 > -600) {
                double d = (r + 64) * sc;
                c421_move(car, cos(a) * d, sin(a) * d);
                if (lg) fprintf(stdout, "driver.chicago: C421R f%u rescue %.0f dir %d\n", (unsigned)fc, d, k);
                return;
            }
        }
}
static int32_t c421_void(void) {
    static int32_t v = -1;
    if (v < 0) { const char* e = getenv("CHI_C421_VOID"); v = e && *e ? atoi(e) : 64; }   /* D2 units */
    return v;
}
static int32_t c421_step(void) {
    static int32_t v = -1;
    if (v < 0) { const char* e = getenv("CHI_C421_STEP"); v = e && *e ? atoi(e) : 400; }   /* D2 units, 0 = Driver 2's window only */
    return v;
}
static int c421_wheel(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C421_WHEEL"); on = !(e && *e == '0'); }   /* within CHI_C421 */
    return on;
}
static const uint8_t* c528_lift_plane(const uint8_t* pl);   /* C529 (#183, chicago/c528/c528_secret.c): Havana's LIFT surface */
static const uint8_t* c235_event_plane(const uint8_t* pl, int32_t x2, int32_t z2, int32_t vy2) {
    if (s_assets_city == 1) { const uint8_t* q = c528_lift_plane(pl); if (q) return q; }   /* C529: NULL unless CHI_C529 runs it */
    if (s_assets_city == 1) { const uint8_t* q = c737_plane(pl, x2, z2); if (q) return q; }   /* C737 r2 (#283): free-roam ferry 1 deck (CHI_C737) */
    if (s_assets_city != 0 && s_assets_city < D2C_N) return u2e2_plane(pl, x2, z2, vy2);   /* C268 #89: Havana / Rio's mission ferry / boat deck (#353: not the MP sets) */
    int s = le16(pl);
    if (s < 16 || s >= 32 || !c235_active()) return pl;
    int i = s & 0xFFEF, n = i >> 1;
    const int32_t* e = c235_tab[n];
    int32_t piv = (i & 1) ? e[2] : e[0], end = e[1];
    int32_t dist = e[3] ? x2 : z2;
    int32_t rot = s_c235_rot[i];
    int32_t sn = d2sf_rsin(rot), cs = d2sf_rcos(rot);
    int64_t d1 = (int64_t)(end - piv) * cs, d2 = dist - piv;
    if ((d1 < 0 ? -d1 : d1) < (d2 < 0 ? -d2 : d2) * 4096) return c236_sea;        /* GetSeaPlane() */
    int32_t h = (int32_t)(d2 * sn / cs);
    if (d2 > 1024 && vy2 + c253_margin() < h && !(s_c321_body && (rot < 0 ? -rot : rot) > 569))   /* C321 r4: body points under a leaf */
        return c236_sea;   /* D2: 200 (C253: Driver 1's body points sink deeper) */      /* steeper than 50 deg stay in contact */
    static uint8_t ring[16][12]; static unsigned rk;
    uint8_t* o = ring[rk++ & 15u];
    int32_t a = e[3] ? -sn * 4 : 0, b = cs * 4, c = e[3] ? 0 : -sn * 4;
    /* C515 cause (#179 r3, probe-55 snap 43 bridge 7: a car parked on the deck sank into the river as a lift started / ended):
     * for rotations 1..~10 (0.1-0.9 deg) rcos = 4096 -> b = 0x4000, which Driver 1's plane reader (and d2sf_height) take as the
     * 'direct height' marker -> height = -d = h + c x L / b, wrong by up to sin x 4 x 65536 / 16384 (bridge 7 crossing -39936,
     * L 59000: -77 D2 at rot 1, ~-900 at rot 10): the car dropped through the leaf for the first / last ~70 frames of every lift.
     * Driver 2 (event.c EventSurface) stores the height itself (plane->d = h ^ 0x40000000, sdHeightOnPlane returns it) and keeps
     * a / b / c for the normal only, so it has no such case. CHI_C493_PLANE=1 (default OFF): b 0x3FFF there (a / c / d with the
     * same b: the height at the point is h again, the normal unchanged to 1e-4). */
    if (b == 0x4000 && sn != 0) {
        static int pfix = -1;
        if (pfix < 0) { const char* ev = getenv("CHI_C493_PLANE"); pfix = ev && *ev == '1'; }
        if (pfix) b = 0x3FFF;
    }
    int64_t L = e[3] ? (int64_t)(((x2 - 512) & 0xFFFF) + 512) : (int64_t)(((z2 - 512) & 0xFFFF) + 512);
    int32_t d = (int32_t)(-((e[3] ? (int64_t)a : (int64_t)c) * L / b)) - h;   /* height = -d - (a lx + c lz) / b = h here */
    o[0] = (uint8_t)s; o[1] = 0;
    o[2] = (uint8_t)a; o[3] = (uint8_t)(a >> 8); o[4] = (uint8_t)b; o[5] = (uint8_t)(b >> 8);
    o[6] = (uint8_t)c; o[7] = (uint8_t)(c >> 8);
    o[8] = (uint8_t)d; o[9] = (uint8_t)(d >> 8); o[10] = (uint8_t)(d >> 16); o[11] = (uint8_t)(d >> 24);
    return o;
}
#include "chicago/c237/c237_pathfind.c"   /* C237: Driver 2's cop pathing (uses the d2sf / C235 / C236 statics) */
#include "chicago/c492/c492_barrier.c"    /* C492 (#171): Driver 2's carBarrierCollision in FUN_8003F658 (CHI_C492, default off) */
#include "chicago/c409/c409_dent.c"       /* C409 (#404): Driver 2's dent depth in DentCar (CHI_C409, default off) */
#include "chicago/c326/c326_wall.c"       /* C326 (#404): the player's car stays on its side of a thin wall (CHI_C326, default off) */
static void c239_rb_frame(void);   /* C239 (#91): chicago/c239/c239_roadblock.c (included after u2_plugin.c) */
/* ---- C493 (Infrastructure #179 19.11., user probe 54: the lift bridge at FULL speed throws the car / stops it dead) ----------
 * CHI_C493_FIX=1 (runtime, default OFF). Driver 1's StepOneCar (0x8001D6E4, one step a frame) and Driver 2's (REDRIVER2
 * wheelforces.c StepOneCar, 4 sub-steps) differ in the body-point contact: Driver 1 applies an impulse (with friction) for EVERY
 * body point under the surface and lifts the car straight up by the deepest depth (any depth); Driver 2 keeps only the point
 * with the largest lift ('if (lift < newLift)': deepest depth x n_y), only depths 1..799 ('(surfacePoint[1] - pointPos[1]) - 1U
 * < 799') and moves the car along the normal. At full speed (~11.5k u/s = 375 D1 a step, Driver 2's car ~4k u/s in 4 steps)
 * Driver 1's sum made two front points double the impulse at the hinge / a landing and let the front bumper scrape the leaf
 * (friction below the centre of mass pitches the nose down, the car climbed nose-low and lost half its speed, then flipped at
 * the landing). (1) D2BODY: for the player's body-point queries (ra 0x8001D938) near a lifting bridge crossing (c493_zone), all
 * points of this step are evaluated at the first query (cPoints 0x80086698 x the car matrix + position = GTE rt as StepOneCar),
 * only Driver 2's choice answers its surface (vertical part of Driver 2's lift: depth x n_y^2, C321's form), every other point
 * gets no contact. Host-only (M8: guest StepOneCar change). */
static int c493_fix(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C493_FIX"); on = e && *e == '1'; }
    return on;
}
static int c493_sub(const char* name, int def) {   /* sub-switches inside CHI_C493_FIX (=0 off) */
    const char* e = getenv(name);
    return e && *e ? atoi(e) : def;
}
/* C493 round 3 (#179 20.11., user probe 55: 'going in a good direction, not touched up perfectly yet'): CHI_C493_R3=1 (runtime,
 * default OFF, inside CHI_C493_FIX) = the REDRIVER2 side-by-side corrections (devtest/infra179/r3, NOTES '#179 r3'):
 * per-angle entry caps re-fitted to Driver 2's landing spots (CHI_C493_CAPJ3), Driver 2's stall at >= CHI_C493_R3_STALLLO deg
 * (38: Driver 2 held at 40 / 46 deg stalls at full speed; 35 deg still jumps), shallow body contacts on a <= 50 deg leaf ignored
 * (CHI_C493_R3_BTOL, D1 units: the front bumper scraped the leaf, Driver 2's car climbs on its wheels). */
static int c493_r3(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C493_R3"); on = e && *e == '1'; }
    return on;
}
static int c493_zone(int32_t x2, int32_t z2) {      /* on a bridge crossing's road within CHI_C493_ZONE (D2, 20000) of the pivots */
    static int32_t zl = -1;
    if (zl < 0) zl = c493_sub("CHI_C493_ZONE", 20000);
    for (int n = 0; n < 8; n++) {
        const int32_t* e = c235_tab[n];
        int32_t along = e[3] ? x2 : z2, other = e[3] ? z2 : x2;
        if (along < e[0] - zl || along > e[2] + zl) continue;
        for (int k = 1; k <= c235_cross[n][0]; k++) if (labs(other - c235_cross[n][k]) < 2500) return n + 1;
    }
    return 0;
}
static struct { uint32_t fc; int sel, n; int32_t pt[12][3]; double lift; } s_c493b;
static void c493_body_select(uint32_t fc) {
    const uint32_t car = 0x8009B0A4u;
    s_c493b.fc = fc; s_c493b.sel = -1; s_c493b.lift = 0.0;
    int16_t m[9];
    for (uint32_t k = 0; k < 9u; k++) m[k] = (int16_t)psx_mod_read_half(car + 4u + 2u * k);
    int32_t tx = fr32(car + 0x18u), ty = fr32(car + 0x1Cu), tz = fr32(car + 0x20u);
    s_c493b.n = m[4] > 2048 ? 4 : 12;                       /* StepOneCar: 12 points, 4 while m[1][1] > 2048 */
    double sc = (double)s_d2sf_scale / 65536.0;
    for (int i = 0; i < s_c493b.n; i++) {
        uint32_t cp = 0x80086698u + 8u * (uint32_t)i;
        int32_t vx = (int16_t)psx_mod_read_half(cp), vy = (int16_t)psx_mod_read_half(cp + 2u), vz = (int16_t)psx_mod_read_half(cp + 4u);
        int32_t px = (int32_t)(((int64_t)m[0] * vx + (int64_t)m[1] * vy + (int64_t)m[2] * vz) >> 12) + tx;
        int32_t py = (int32_t)(((int64_t)m[3] * vx + (int64_t)m[4] * vy + (int64_t)m[5] * vz) >> 12) + ty;
        int32_t pz = (int32_t)(((int64_t)m[6] * vx + (int64_t)m[7] * vy + (int64_t)m[8] * vz) >> 12) + tz;
        s_c493b.pt[i][0] = px; s_c493b.pt[i][1] = py; s_c493b.pt[i][2] = pz;
        int32_t x2 = (int32_t)(((int64_t)(px - s_d2sf_offx) << 16) / s_d2sf_scale);
        int32_t z2 = (int32_t)(((int64_t)(pz - s_d2sf_offz) << 16) / s_d2sf_scale);
        int32_t vy2 = (int32_t)(((int64_t)py << 16) / s_d2sf_scale);
        const uint8_t* pl = d2sf_cell(x2, z2, vy2);
        if (pl) pl = c235_event_plane(pl, x2, z2, vy2);
        if (!pl || le16(pl) == 9) continue;                  /* water / gap: Driver 1's (C253) */
        int32_t h = d2sf_height(pl, x2, z2);
        double dep = (double)(h - vy2);
        if (dep < 1.0 || dep > 799.0) continue;              /* Driver 2's window */
        double gx = (double)(d2sf_height_from(pl, x2, z2, x2 + 32, z2) - h) / 32.0, gz = (double)(d2sf_height_from(pl, x2, z2, x2, z2 + 32) - h) / 32.0;
        double lift = dep / sqrt(1.0 + gx * gx + gz * gz);   /* depth x n_y */
        if (lift > s_c493b.lift) { s_c493b.lift = lift; s_c493b.sel = i; }
    }
}
/* the d2sf hook's body-point answer T0 (D1, y up) for the player at a bridge: 1 = handled */
static int c493_body(struct CPUState* cpu, int32_t x, int32_t y, int32_t z, double* T0, double Tu, double Tv, double sc, int leaf) {
    if (!c493_fix() || !c235_active() || cpu->gpr[31] != 0x8001D938u || !c421_is_player(cpu)) return 0;
    static int mode = -1, btol = -1;
    if (mode < 0) { mode = c493_sub("CHI_C493_D2BODY", 0); btol = c493_sub("CHI_C493_BTOL", c493_r3() ? c493_sub("CHI_C493_R3_BTOL", 0) : 0); }
    double dep = *T0 - (double)y;
    if (btol > 0 && leaf && dep > 0.0 && dep < (double)btol) { *T0 = (double)y - 1.0; return 1; }   /* a shallow leaf contact: none */
    if (!mode) return 0;
    int32_t cx2 = (int32_t)(((int64_t)(fr32(0x8009B0BCu) - s_d2sf_offx) << 16) / s_d2sf_scale);
    int32_t cz2 = (int32_t)(((int64_t)(fr32(0x8009B0C4u) - s_d2sf_offz) << 16) / s_d2sf_scale);
    if (!c493_zone(cx2, cz2)) return 0;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (s_c493b.fc != fc) c493_body_select(fc);
    int me = -1;
    for (int i = 0; i < s_c493b.n; i++)
        if (labs(s_c493b.pt[i][0] - x) <= 3 && labs(s_c493b.pt[i][1] - y) <= 3 && labs(s_c493b.pt[i][2] - z) <= 3) { me = i; break; }
    if (me < 0) return 0;                                    /* not one of this step's points (other caller): unchanged */
    int pick = me == s_c493b.sel;
    if (!pick && mode == 2 && s_c493b.sel >= 0) {            /* =2: the chosen point's left / right partner too (same cPoint y, z) */
        uint32_t c0 = 0x80086698u + 8u * (uint32_t)s_c493b.sel, c1 = 0x80086698u + 8u * (uint32_t)me;
        pick = psx_mod_read_half(c0 + 2u) == psx_mod_read_half(c1 + 2u) && psx_mod_read_half(c0 + 4u) == psx_mod_read_half(c1 + 4u);
    }
    if (!pick || dep <= 0.0) { *T0 = (double)y - 1.0; return 1; }   /* no contact */
    double ny2 = 1.0 / (1.0 + Tu * Tu + Tv * Tv);
    double dv = dep < 799.0 * sc ? dep : 799.0 * sc;
    *T0 = (double)y + dv * ny2;
    return 1;
}
/* the wheel query of Driver 1's StepOneCar: Driver 2's water drag for this wheel */
static void c236_wheel(struct CPUState* cpu) {
    uint32_t car = (cpu->gpr[21] & 0x1FFFFFFFu) | 0x80000000u, k = cpu->gpr[23] & 3u, sp = cpu->gpr[29];   /* s5 is kuseg */
    if (car < 0x8009B0A4u || (car - 0x8009B0A4u) % 0x18Cu) return;
    uint32_t idx = (car - 0x8009B0A4u) / 0x18Cu;
    if (idx >= 20u) return;
    uint32_t pos = cpu->gpr[4];
    int32_t x = fr32(pos), y = fr32(pos + 4u), z = fr32(pos + 8u), x2, z2, vy2;
    int wet = 0;
    uint32_t cell = road_cell_fast(x, z), type = (cell >> 16) & 0x3FFu;
    const uint8_t* pl = c236_d2_plane(x, y, z, &x2, &z2, &vy2);
    if (pl) pl = c235_event_plane(pl, x2, z2, vy2);
    if (pl) { int s = le16(pl); wet = s == 6 || s == 9; }
    else wet = cell && c236_water_type(type);
    if (wet && (!pl || le16(pl) == 9) && cpu->gpr[7] == 0u && y < 0xDC && c253_sink())
        wet = 0;                                  /* C253: deep water = Driver 1's sea ground + drowning, no D2 drag */
    if (wet && idx == 0u && c861_now()) wet = 0;  /* C861 (#370) NO DROWNING: the player's wheels feel no water (CHI_C861) */
    if (wet && idx == 0u && c876_on() && c876_fallen()) wet = 0;   /* C876 (#371): nor under RETURN TO FAULTS (no drag / water damage / fade) */
    int32_t f = wet ? -87 : -12;
    psx_mod_write_word(sp + 0x12Cu, (uint32_t)(fr32(sp + 0x40u) * f));
    psx_mod_write_word(sp + 0x134u, (uint32_t)(fr32(sp + 0x48u) * f));
    if (wet) s_c236_wet[idx] |= (uint8_t)(1u << k); else s_c236_wet[idx] &= (uint8_t)~(1u << k);
}
/* GlobalTimeStep entry (before the physics) and the post-physics hook: Driver 1's drowning off (flag 0x80 of the water
 * models), then Driver 2's UpdatePlayerInformation water rules for the player car */
/* C849 (Infrastructure #360, 10.12., user probe 77 freezes 20:05 Chicago MP / 21:13 Las Vegas MP: 'GPU GP0 unknown command 0xF1'):
 * the table's unused entries (past the level's models) hold garbage such as 0x9FF0E001 / 0x81F0420D.
 * Those passed the '>= 0x10000' test and the flag clear below wrote half-words there; the runtime maps every address whose low 24
 * bits are 0xF0xxxx onto the GPU-DMA aperture (Extra draw's primitive buffers), so a link word lost its bit 15 (0x09F0DFD8 ->
 * 0x09F05FD8) and the GPU walked into level data. Without Extra draw those writes went nowhere. CHI_C849=1 (runtime, default OFF):
 * only word-aligned main-RAM model pointers (KSEG0 / KUSEG < 2 MB) are touched (= every real model; Driver 2's own
 * UpdatePlayerInformation reads only real models). M8: guest code would do the same range check. */
static int c849_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C849"); v = e && *e == '1'; } return v; }
static void c236_flags(void) {
    int c849 = c849_on();
    uint32_t c999n = c999_count(); int c999 = c999_on();
    for (uint32_t t = 0; t < 900u && t < c999n; t++) {
        uint32_t mdl = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * t);
        if (!mdl || (mdl & 0x1FFFFFFFu) < 0x10000u || (c999 && !c999_ram(mdl))) continue;
        if (c849 && ((mdl & 3u) || ((mdl >> 24) != 0x80u && (mdl >> 24) != 0x00u) || (mdl & 0x00FFFFFFu) >= 0x200000u))
            continue;                                    /* not a main-RAM model (the mod block's empty model has no flags) */
        uint32_t f0 = psx_mod_read_half(mdl), f2 = psx_mod_read_half(mdl + 2u);
        if ((f2 & 0x4000u) && (f0 & 0x80u)) psx_mod_write_half(mdl, f0 & ~0x80u);
    }
}
static void c236_pre_physics(void) {
    if (!c236_active()) return;
    c236_flags();
}
/* C253 deep water, player car: the address of the road-map word of (x, z) (road_cell_fast's lookup), 0 = none */
static uint32_t c253_cell_addr(int32_t x, int32_t z) {
    int32_t w = fr32(RM_HEADER), h = fr32(RM_HEADER + 4u);
    int32_t sx = x + fr32(RM_HEADER + 8u), sz = fr32(RM_HEADER + 12u) + 750 - z;
    if (sx < 0 || sz < 0 || w <= 0 || h <= 0) return 0;
    int32_t col = sx / 1500, row = sz / 1500;
    if (col >= w || row >= h) return 0;
    int32_t ca = (col & 0x7F) + ((col & ~0x7F) >> 4), ra = (row & 0x7F) + ((row & ~0x7F) >> 4);
    if (ca >= 120) ca -= 120;
    if (ra >= 120) ra -= 120;
    int32_t q = 0, par = fr32(RM_PARITY) & 1;
    if (ca >= 60) { ca -= 60; q = 1; }
    if (ra >= 60) { ra -= 60; if (!par) q += 2; }
    else if (par) q += 2;
    uint32_t table = fr32u(RM_TABLES + 4u * (uint32_t)q);
    if ((table & 0x1FFFFFFFu) < 0x10000u || (table & 0x1FFFFFFFu) >= 0x200000u) return 0;
    return table + 4u * (uint32_t)ca + 240u * (uint32_t)ra;
}
static void c253_water_flag(uint32_t type, int on) {   /* Driver 1's sea flag 0x80 of a water model (C236 clears it) */
    uint32_t mdl = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * type);
    if (!mdl || (mdl & 0x1FFFFFFFu) < 0x10000u || !c999_real(type, mdl)) return;
    uint32_t f0 = psx_mod_read_half(mdl);
    uint32_t f1 = on ? (f0 | 0x80u) : (f0 & ~0x80u);
    if (f1 != f0) psx_mod_write_half(mdl, (uint16_t)f1);
}
/* the gap under a raised leaf is a road cell: while the player sinks there, the centre's road-map word carries the
 * city's water type (Driver 1's centre test FUN_8003A698 and the sea branch then run natively); put back at the end,
 * at a restart / replay / rewind (frame counter going back) or when the car leaves the cell */
static uint32_t s_c253_cell, s_c253_word, s_c253_new, s_c253_wtype;
static void c253_cell_restore(void) {
    if (s_c253_cell && fr32u(s_c253_cell) == s_c253_new) psx_mod_write_word(s_c253_cell, s_c253_word);
    s_c253_cell = 0;
}
static uint32_t c253_water_model(void) {
    if (s_c253_wtype && c236_water_type(s_c253_wtype)) return s_c253_wtype;
    uint32_t c999n = c999_count();
    for (uint32_t t = 1; t < 900u && t < c999n; t++) if (c236_water_type(t)) return s_c253_wtype = t;
    return 0;
}
/* C515 (Infrastructure #171 18.11., user probe 54): at the start / end of a lift (< ~10 deg) a car on the deck dropped into
 * the water. Cause: c253_post started Driver 1's drowning as soon as the player's CENTRE was over a Driver 2 'sea' plane at
 * street level - i.e. over the narrow gap between two slightly raised leaves (2 x L (1 - cos a): 72 D1 at 5 deg, 288 at 10)
 * or over a leaf tip that has just retracted under the car, while the wheels still stood on the decks. Driver 2
 * (main.c UpdatePlayerInformation) kills only a car that has really dropped (water wheels off the ground AND car y < -1000).
 * Fix CHI_C515=1 (runtime, default OFF): a road-cell 'sea' (the gap, not real water cells) counts as deep only once the centre
 * is CHI_C515_DROP (D1, default 300) below the street rest height 164 - a car that falls in still drowns a few frames later,
 * a car whose wheels bridge the gap drives / stays on. Host-only like C253 (M8: one compare in the same guest path). */
static int c515_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C515"); on = e && *e == '1'; }
    return on;
}
static int32_t c515_y(void) {
    static int32_t v = 0x7FFFFFFF;
    if (v == 0x7FFFFFFF) { const char* e = getenv("CHI_C515_DROP"); v = 164 - (e && *e ? atoi(e) : 300); }
    return v;
}
/* C867 (Infrastructure #370 13.12., probe 78 known issue): Las Vegas' Lakes oval. Driver 2's bowl is SURF_GRASS sloping to D2 -937
 * under the lake model; on our water cells C253 took that plane (deep only for no plane / type 9), so the player drove down the slope
 * ~1100 under the drawn water, undamaged, and stopped at the deep edge where C253's Driver 1 sea ground stands 1100 above the car.
 * CHI_C867=1 (runtime, default OFF): for the player on our water cell, a non-water Driver 2 plane (not 6 / 9 / an event leaf) more
 * than CHI_C867_MARGIN (D1, 300) below the water height (SEA_LEVEL) counts as deep = Driver 1's sea ground at the surface + its
 * drowning (NO DROWNING: rests on the surface). Traffic keeps Driver 2's slope. Host-only like C253 (M8: one compare there). */
static int c867_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C867"); on = e && *e == '1'; }
    return on;
}
/* C889 (Infrastructure #372 16.12., user probe 80 snap 20261216-171715-v7386: 'driving under the water in havana should not kill
 * the player'): Havana's harbour tunnel (and its west tunnel, Chicago's sunken freeway) is a Driver 2 ROAD plane far under our water
 * cell (the harbour is drawn above it), so C867 took it for a deep bowl: Driver 1's sea flag, drowning countdown + 100-frame sink
 * ('Your vehicle's wrecked'), or with NO DROWNING the car lifted onto the water surface. Driver 2 decides water by the surface
 * type under the wheel only (wheelforces.c: surface |= 1 only for SURF_WATER / SURF_DEEPWATER; main.c UpdatePlayerInformation
 * 'fix for Havana tunnels and Chicago freeway'). CHI_C889=1 (runtime, default OFF): a point on a Driver 2 road plane (surface >= 32 =
 * GetSurfaceIndex >= 0, incl. curves 0x4000 + n) close above that road is never C867-deep; terrain bowls (grass 4 / sand 11 /
 * concrete 0: Vegas Lakes, the lake / sea floors) keep C867. M8: the plane height C867 computes anyway + two compares. */
static int c889_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C889"); on = e && *e == '1'; }
    return on;
}
/* the point (D1 y, up) on a Driver 2 road plane = within CHI_C889_NEAR (D1, 700) above it: the car drives on the tunnel's road
 * (Driver 2: the wheel touches that surface, not water). A car falling into the harbour above the tunnel meets the water surface
 * ~2400 above that road first, is C867-deep there and drowns as before (or rests on it with NO DROWNING). */
static int c889_dry(const uint8_t* pl, int32_t x2, int32_t z2, int32_t y) {
    static int32_t m = -1;
    if (!c889_on() || !pl || le16(pl) < 32u) return 0;
    if (m < 0) { const char* e = getenv("CHI_C889_NEAR"); m = e && *e ? atoi(e) : 700; }
    int32_t h1 = (int32_t)lround(d2sf_height(pl, x2, z2) * ((double)s_d2sf_scale / 65536.0));
    return y < h1 + m;
}
static int c867_deep(const uint8_t* pl, int32_t x2, int32_t z2) {
    static int32_t m = -1;
    if (!c867_on() || !pl) return 0;
    uint16_t t = le16(pl);
    if (t == 6u || t == 9u || (t >= 16u && t < 32u)) return 0;
    if (m < 0) { const char* e = getenv("CHI_C867_MARGIN"); m = e && *e ? atoi(e) : 300; }
    int32_t h1 = (int32_t)lround(d2sf_height(pl, x2, z2) * ((double)s_d2sf_scale / 65536.0));
    /* with NO DROWNING (C861) no margin: any such plane under the water height = the sea ground at the surface, so the player
     * never dips below the water (no nose-down slide, no bump onto the surface at the margin) */
    return h1 < (int32_t)psx_mod_read_word(SEA_LEVEL_ADDR) - (c861_now() ? 0 : m);
}
/* C867 + C861: the flat water surface (SEA_LEVEL, no Driver 1 waves: the Lakes' drawn water is Driver 2's flat lake model) as a
 * plain plane for the player's queries on a C867 deep cell while NO DROWNING is on (in d2sf_height's form, like c253_sea_plane) */
static const uint8_t* c867_flat(void) {
    static uint8_t o[12];
    int32_t h2 = (int32_t)(((int64_t)(int32_t)psx_mod_read_word(SEA_LEVEL_ADDR) << 16) / s_d2sf_scale), d = -h2;
    o[0] = 0; o[1] = 0; o[2] = 0; o[3] = 0; o[4] = 0x00; o[5] = 0x40; o[6] = 0; o[7] = 0;
    o[8] = (uint8_t)d; o[9] = (uint8_t)(d >> 8); o[10] = (uint8_t)(d >> 16); o[11] = (uint8_t)(d >> 24);
    return o;
}
/* C889 test aid CHI_C889_LOG=1: the player's water state (centre plane, deep, sea flag, drowning countdown / timer / end, wet
 * wheels, pad motors) on every change and every 30 game frames */
void sio_get_pad_rumble(int slot, uint8_t* small, uint8_t* large);
static void c889_log(uint32_t car, uint32_t fc, const uint8_t* pl, int deep, int water, uint32_t type) {
    static int lg = -1; static uint32_t last = 0xFFFFFFFFu, lfc = 0;
    if (lg < 0) { const char* e = getenv("CHI_C889_LOG"); lg = e && *e == '1'; }
    if (!lg) return;
    uint32_t mdl = type < 900u ? psx_mod_read_word(MODEL_TABLE_ADDR + 4u * type) : 0u;
    int flag = mdl && (mdl & 0x1FFFFFFFu) >= 0x10000u ? (psx_mod_read_half(mdl) & 0x80u) != 0 : 0;
    uint8_t sm = 0, lgm = 0; sio_get_pad_rumble(0, &sm, &lgm);
    int cd = (int)(int32_t)psx_mod_read_word(0x80097004u), tm = (int)(int32_t)psx_mod_read_word(0x800970DCu);
    int end = (int)psx_mod_read_word(0x8009709Cu);
    uint32_t key = (uint32_t)deep | (uint32_t)water << 1 | (uint32_t)flag << 2 | (uint32_t)(cd != 0) << 3 | (uint32_t)(end != 0) << 4
                 | (uint32_t)(s_c236_wet[0] & 15u) << 5 | (uint32_t)(sm != 0) << 9 | (uint32_t)(lgm != 0) << 10;
    if (key == last && fc - lfc < 30u) return;
    last = key; lfc = fc;
    fprintf(stdout, "driver.chicago: C889 f%u pos %d %d %d plane %d deep %d water %d flag %d cd %d timer %d end %d wet %x rumble %u %u dmg %d\n",
            (unsigned)fc, (int)fr32(car + 0x18u), (int)fr32(car + 0x1Cu), (int)fr32(car + 0x20u), pl ? (int)le16(pl) : -1, deep, water,
            flag, cd, tm, end, (unsigned)(s_c236_wet[0] & 15u), (unsigned)sm, (unsigned)lgm, (int)(int16_t)psx_mod_read_half(car + 0x17Cu));
}
static void c253_post(uint32_t car, uint32_t fc, int* fade) {
    static uint32_t cfc = 0xFFFFFFFFu;
    if (fc < cfc && cfc != 0xFFFFFFFFu) c253_cell_restore();
    cfc = fc;
    int32_t cx = (int32_t)psx_mod_read_word(car + 0xC8u), cy = (int32_t)psx_mod_read_word(car + 0xCCu),
            cz = (int32_t)psx_mod_read_word(car + 0xD0u), x2, z2, vy2;
    uint32_t ca = c253_cell_addr(cx, cz);
    if (s_c253_cell && (s_c253_cell != ca || psx_mod_read_word(0x8009709Cu))) c253_cell_restore();
    uint32_t cell = ca ? fr32u(ca) : 0u, type = (cell >> 16) & 0x3FFu;
    int water = cell && c236_water_type(type);
    const uint8_t* pl = c236_d2_plane(cx, cy, cz, &x2, &z2, &vy2);
    if (pl) pl = c235_event_plane(pl, x2, z2, vy2);
    int deep = pl ? le16(pl) == 9 : water;
    if (!deep && water && !(c876_on() && c876_lowered(pl)) && !c889_dry(pl, x2, z2, cy) && c867_deep(pl, x2, z2)) deep = 1;   /* C867 (#370): a bowl far under our water = deep */
    if (deep && !water && c515_on() && cy > c515_y())  /* C515 (#171): a gap the car has not dropped into is no water yet */
        deep = 0;
    if (water) c253_water_flag(type, deep);           /* the draw's centre test reads it after the physics */
    else if (deep && cy <= 0xDB && cell && !s_c253_cell) {
        uint32_t wt = c253_water_model();
        if (wt) {
            s_c253_cell = ca; s_c253_word = cell; s_c253_new = (cell & ~(0x3FFu << 16)) | (wt << 16);
            psx_mod_write_word(ca, s_c253_new);
            c253_water_flag(wt, 1);
        }
    }
    if (deep) *fade = 64;                              /* Driver 1's drowning instead of C236's death fade */
    c889_log(car, fc, pl, deep, water, type);          /* C889 test aid (CHI_C889_LOG=1) */
    {   static int lg = -1, ld = -1;
        if (lg < 0) { const char* e = getenv("CHI_C236_LOG"); lg = e && *e == '1'; }
        if (lg && deep != ld) {
            ld = deep;
            fprintf(stdout, "driver.chicago: C253 f%u deep %d water %d centre %d %d %d cell %08x swap %08x\n", (unsigned)fc, deep, water,
                    (int)cx, (int)cy, (int)cz, (unsigned)cell, (unsigned)s_c253_cell);
        }
    }
}
/* C249 (Infrastructure #65 08.11.): the second debris batch of a smashed object (FUN_8003FF0C: Setup_Debris(.., 5, 1 << 16))
 * takes colour 1 of Driver 1's table 0x8008A770 = (20, 20, 40): near-black shards on Driver 2's DEBRIS texture. Driver 2
 * (debris.c Setup_Debris / GetDebrisColour) colours it from debris_colour[GameLevel][car]; car model 0 = entry 1:
 * Chicago (214, 214, 244), Havana (83, 82, 97), Las Vegas (112, 110, 112), Rio (153, 149, 150). Written while a Driver 2
 * city runs, Driver 1's value otherwise (entry 1 is also the player's crash-debris colour in Driver 1). CHI_C249 (runtime,
 * default ON; =0 off). M8: one word per level load. */
static void c249_frame(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C249"); on = !(e && *e == '0'); }
    static const uint32_t d2col[4] = { 0x00F4D6D6u, 0x00615253u, 0x00706E70u, 0x00969599u };
    uint32_t want = 0x00281414u;                         /* Driver 1: (20, 20, 40) */
    if (on && chicago_active() && s_assets_city >= 0 && s_assets_city < D2C_NSET) want = d2col[d2_parent(s_assets_city)];
    if (psx_mod_read_word(0x8008A774u) != want) psx_mod_write_word(0x8008A774u, want);
}
/* C606 debris (Infrastructure #199 22.11., Strategy round 3; user probe 56 snaps 21-23: 'huge blue shards' on a cop hit in Rio;
 * CHI_C606D=1, runtime, default OFF). Driver 1's debris (Setup_Debris 0x80047824, drawn by FUN_800481C8 as one triangle from a
 * 32-step rotation table per shape, PTR 0x8008A75C -> 0x800BB5D0.., built by FUN_80042290 from the base shapes 0x8008A7B0..)
 * uses Driver 1's shapes: debris +-30, leaf 60, litter 50, small +-8, long shard +-160 x 30. REDRIVER2 debris.c has the same five
 * shapes at half that size (debris1 +-16, leaf 30, litter 25, debris2 +-4, debris3 +-80 x 15); our Driver 2 cities are x 1.32,
 * so Driver 1's shards were 1.5 x Driver 2's (the long shard 320 units = a third of a car, near the camera 'huge'). Colour: Driver
 * 1 colours car debris from table 0x8008A770[palette + 1] (7 entries: palette 1 = (94, 105, 159) blue); Driver 2 debris.c
 * GetDebrisColour takes debris_colour[GameLevel][(car_model - 1) x 6 + palette + 7] (the car's body colour). Here, while a Driver
 * 2 city runs: (1) the five rotation tables x 0.66 (= Driver 2's shapes x 1.32; Driver 1's originals kept on the host and put back
 * in a Driver 1 city), (2) table entries 2..6 (palettes 1..5) = Driver 2's debris_colour[city][7 + palette] (the first civilian
 * model's row: Driver 1 passes only the palette, not the model - an approximation, flagged). Entry 1 stays C249's. Guest data
 * writes only (no physics). M8: the same bytes from guest code at level load. */
static uint8_t s606d_bak[5][32 * 12]; static int s606d_scaled;
static void c606d_frame(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C606D"); on = e && *e == '1'; }
    if (!on) return;
    static const uint8_t d2col[4][6][3] = {
        { {203,180,121}, {132,145,103}, {168,143,122}, {107,107,107}, {192,110,110}, {130,130,130} },
        { {197,138,121}, {159,169,131}, {146,178,195}, {181,151,101}, {230,191,139}, {147,147,151} },
        { {206,108,88},  {220,136,107}, {97,97,97},    {139,116,150}, {173,173,173}, {104,133,173} },
        { {203,184,132}, {221,100,100}, {149,149,149}, {100,118,145}, {78,78,78},    {105,128,107} } };
    static const uint32_t d1col[5] = { 0x009F695Eu, 0x0090627Fu, 0x0075755Au, 0x005E899Fu, 0x007FBABAu };   /* entries 2..6 */
    int d2 = chicago_active() && s_assets_city >= 0 && s_assets_city < D2C_NSET, pc = d2 ? d2_parent(s_assets_city) : 0;   /* #353 */
    for (uint32_t e = 2; e <= 6; e++) {
        uint32_t want = d2 ? ((uint32_t)d2col[pc][e - 1][0] | (uint32_t)d2col[pc][e - 1][1] << 8 | (uint32_t)d2col[pc][e - 1][2] << 16) : d1col[e - 2];
        if (psx_mod_read_word(0x8008A770u + 4u * e) != want) psx_mod_write_word(0x8008A770u + 4u * e, want);
    }
    /* the rotation tables: rebuilt by FUN_80042290 from Driver 1's bases (entry 0 = the base itself, debris shape 0 (-30, 30, 0)) */
    uint32_t t0 = psx_mod_read_word(0x8008A75Cu);
    if ((t0 & 0x1FFFFFFFu) < 0x10000u || (t0 & 0x1FFFFFFFu) >= 0x200000u) return;
    int fresh = (int8_t)psx_mod_read_byte(t0) == -30 && (int8_t)psx_mod_read_byte(t0 + 1u) == 30;
    if (d2 && fresh) {                                    /* (re)built with Driver 1's sizes: keep them, scale to Driver 2's */
        for (uint32_t s = 0; s < 5u; s++) {
            uint32_t t = psx_mod_read_word(0x8008A75Cu + 4u * s);
            for (uint32_t i = 0; i < 32u * 12u; i++) {
                uint8_t b = psx_mod_read_byte(t + i);
                s606d_bak[s][i] = b;
                if ((i & 3u) == 3u) continue;                /* (pad byte of each point) */
                psx_mod_write_byte(t + i, (uint8_t)(int8_t)lround((int8_t)b * 0.66));
            }
        }
        s606d_scaled = 1;
        fprintf(stdout, "driver.chicago: C606D debris shapes x 0.66 (Driver 2's x 1.32), colours = Driver 2's city %d\n", s_assets_city);
    } else if (!d2 && s606d_scaled && !fresh) {           /* back in a Driver 1 city before a rebuild: Driver 1's tables */
        for (uint32_t s = 0; s < 5u; s++) {
            uint32_t t = psx_mod_read_word(0x8008A75Cu + 4u * s);
            for (uint32_t i = 0; i < 32u * 12u; i++) psx_mod_write_byte(t + i, s606d_bak[s][i]);
        }
        s606d_scaled = 0;
    } else if (!d2 && fresh) s606d_scaled = 0;
}
/* C267 (Infrastructure #65 08.11., user Q108 = yes): Driver 2's car gravity in the Driver 2 cities. REDRIVER2 wheelforces.c
 * GRAVITY_FORCE -7456 ('D1 has -10922') in a world 1.32x smaller = -9842 in ours. Exe c267 makes StepOneCar's normal gravity
 * -0x2AAA + GD (zero-block word 0x800939E0, every car: player, traffic, cops, the parked left car); GD = 1080 while a Driver
 * 2 city runs, 0 otherwise (= Driver 1's -10922; LOW GRAVITY keeps Driver 1's -0x1555). Written at every GlobalTimeStep
 * entry, before StepCars: a pure function of the city = replays exact. CHI_C267 (runtime, default ON; =0 off). */
static uint32_t c571_gd(uint32_t base);                 /* #191 (chicago/c569/c569_cheats.c) */
static void c267_frame(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C267"); on = !(e && *e == '0'); }   /* default ON (tested 08.11., #65) */
    uint32_t want = (on && chicago_active()) ? 1080u : 0u;
    want = c571_gd(want);                                /* #191 C571 HIGH GRAVITY: 1.5 x the city's gravity */
    if (psx_mod_read_word(0x800939E0u) != want) psx_mod_write_word(0x800939E0u, want);
}
/* C294 (Infrastructure #81 09.11., user Q112 = A): the cops in the Driver 2 cities as fast relative to the map as Driver 2's.
 * Driver 1's pursuit driver (0x80065BD0..0x80066000) is Driver 2's cop_ai.c CopControl1 except (a) its desired-speed tables
 * speed1 / speed2 (0x8008BBD8 / 0x8008BBE4: 290 300 310 / 340 380 420) are Driver 2's (203 210 217 / 238 266 294) x 10 / 7
 * and (b) its thrust lacks CopControl1's last 'thrust = thrust * 7 / 10'. In our x1.32 world Driver 2's numbers x 1.32 are
 * wanted: tables = Driver 2's x 1.32 (268 277 286 / 314 351 388; cut-off cops scale the same table), max power x 0.924
 * (= 1.32 x 7 / 10) through gCopMaxPowerScale 0x80097700 and its felony slope gCopData.autoMaxPowerScaleLimit 0x800C4C7C,
 * scaled from whatever value Driver 1 (mission script) or C268 (CHI_U2_D2COPS, written every mission frame just before)
 * put there: a value that is not the one written here is the new base. The desired-speed scale words keep their values.
 * Strategy 09.11. (Driver 2 functions first): Driver 2's free roam has no felony slope (cop_ai.c InitCops: both auto limits
 * 0 outside Survival) -> autoMaxPowerScaleLimit 0x800C4C7C and autoDesiredSpeedScaleLimit 0x800C4C80 = 0 in the D2 cities
 * (missions: U2 writes 0 too); Driver 1's cities keep Driver 1's 819 / 819.
 * The player car needs nothing: THRS (C35T) gives Driver 2's thrust x 1.32 and the free-roam curve measured equal to
 * Driver 2's x 1.32 within 1.5 % (NOTES 'C294'). Written at GlobalTimeStep's entry (after the mission frame); the level start
 * (mission parse) puts Driver 1's tables / words back, so play and Quick Replay start alike. CHI_C294 (runtime, default ON;
 * =0 off).
 * M8: the tables are exe data (a per-city 24-byte copy), the power words two stores per level. */
static const uint32_t c294_d1t[6] = { 290u, 300u, 310u, 340u, 380u, 420u }, c294_d2t[6] = { 268u, 277u, 286u, 314u, 351u, 388u };
static const uint32_t c294_pw[3] = { 0x80097700u, 0x800C4C7Cu, 0x800C4C80u };
static const int64_t c294_k[3] = { 3785, 0, 0 };   /* power x 0.924; felony slopes 0 (Driver 2's free roam) */
static uint32_t s_c294_base[3], s_c294_put[3];
static int s_c294_have[3];
static int c294_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C294"); on = !(e && *e == '0'); }   /* default ON (tested 09.11., #81) */
    return on;
}
static void c294_restore(void) {                         /* Driver 1's values back where this code wrote */
    for (uint32_t i = 0; i < 6u; i++)
        if (psx_mod_read_word(0x8008BBD8u + 4u * i) == c294_d2t[i]) psx_mod_write_word(0x8008BBD8u + 4u * i, c294_d1t[i]);
    for (int i = 0; i < 3; i++) {
        if (s_c294_have[i] && psx_mod_read_word(c294_pw[i]) == s_c294_put[i]) psx_mod_write_word(c294_pw[i], s_c294_base[i]);
        s_c294_have[i] = 0;
    }
}
/* C755 (Infrastructure #276, user probe 67 29.11. snapshot 154528, Chicago M5 'Escape to the Safehouse': 'the police cars that
 * should chase the player don't find a path and get stuck behind'). Cause (user RAM, frame 611, 3 cops, cap 2): both chasers on
 * the player's street desire speed 34 = the speed table 277 x the cut-off power 0x800C4C94 (512 = Driver 1's value) >> 12,
 * because the cut-off distance 0x800C4C98 is 0: Driver 1's ControlNumberOfCops FUN_80064A64 (0x80064BF0..0x80064C40) ranks the
 * distances (+0x10) of all 4 cop slots, free ones (+0x78C = 0, distance 0) included, so with 2 wanted cops the cut-off is 0 and
 * every live cop above 0 is cut off; the pathing (C237) is fine. Driver 2 (REDRIVER2 cop_ai.c ControlNumberOfCops 1043-1063:
 * only live pursuers ranked; CopControl1 634-639: beyond the cut-off speed x cutOffPowerScale; gCopData.cutOffPowerScale 2048,
 * cop_ai.c 36-46). CHI_C755=1 (runtime, default OFF, Driver 2 cities): every game frame before the cops run, the cut-off power =
 * 2048 (Driver 1's word saved / put back when the city is left) and each free cop slot's distance = 0x7FFFFFFF (never the
 * cut-off; the slot allocator FUN_80063B74 zeroes it for a new cop, as Driver 2). Host-only (M8: a 12-word guest rewrite of
 * 0x80064C04..0x80064C34 skipping inactive slots + the data word). */
static int c755_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C755"); v = e && *e == '1'; } return v; }
static uint32_t s_c755_saved; static int s_c755_have;
static void c755_frame(void) {
    if (!c755_on() || !chicago_active()) {
        if (s_c755_have) { psx_mod_write_word(0x800C4C94u, s_c755_saved); s_c755_have = 0; }
        return;
    }
    uint32_t cur = psx_mod_read_word(0x800C4C94u);
    if (cur != 2048u) {
        if (!s_c755_have || cur != 0u) { s_c755_saved = cur; s_c755_have = 1; }
        psx_mod_write_word(0x800C4C94u, 2048u);
    }
    uint32_t base = psx_mod_read_word(0x800933D8u);
    if ((base >> 24) != 0x9Fu && (base >> 24) != 0x80u) return;
    for (uint32_t k = 1; k <= 4u; k++) {
        uint32_t sl = base + k * 0x7A8u;
        if (psx_mod_read_word(sl + 0x78Cu) == 0u && psx_mod_read_word(sl + 0x10u) != 0x7FFFFFFFu) psx_mod_write_word(sl + 0x10u, 0x7FFFFFFFu);
    }
}
static void c294_frame(void) {
    if (!c294_on() || !chicago_active()) { c294_restore(); return; }
    for (uint32_t i = 0; i < 6u; i++)
        if (psx_mod_read_word(0x8008BBD8u + 4u * i) != c294_d2t[i]) psx_mod_write_word(0x8008BBD8u + 4u * i, c294_d2t[i]);
    for (int i = 0; i < 3; i++) {
        uint32_t cur = psx_mod_read_word(c294_pw[i]);
        if (!s_c294_have[i] || cur != s_c294_put[i]) { s_c294_base[i] = cur; s_c294_have[i] = 1; }
        uint32_t want = (uint32_t)(int32_t)(((int64_t)(int32_t)s_c294_base[i] * c294_k[i] + 2048) >> 12);
        s_c294_put[i] = want;
        if (cur != want) psx_mod_write_word(c294_pw[i], want);
    }
}
/* C321 option B (#100 11.11., Strategy OK): Driver 2's StepOneCar moves the car along the surface normal by lift = depth x n_y
 * (wheelforces.c, 'cp->hd.where.t[i] += lift * deepestNormal[i]'); Driver 1 only lifts it vertically, so a car hitting a
 * leaf raised steeper than 50 deg went over or through it. Here, once per game frame after the physics and only while one of
 * the player car's 12 body points (table 0x80086698, rotated by the car matrix) is under such a leaf: the horizontal part of
 * Driver 2's lift (deepest point, depth capped 799 D2: lift x n_xz) moves the car back out of the leaf, and the velocity
 * component into the leaf is removed (the leaf = a wall, as in Driver 2). Streets, half-raised (<= 50 deg) and lowered
 * leaves: nothing happens (bit-exact). Inside CHI_C321. Host-only (M8: the same push in the guest StepOneCar path). */
static void c321_push(uint32_t car) {
    if (!c321_on() || !c235_active() || !s_d2sf) return;
    int16_t m[9];
    for (uint32_t k = 0; k < 9u; k++) m[k] = (int16_t)psx_mod_read_half(car + 4u + 2u * k);
    int32_t tx = fr32(car + 0x18u), ty = fr32(car + 0x1Cu), tz = fr32(car + 0x20u);
    double sc = (double)s_d2sf_scale / 65536.0, best = 0.0, bnx = 0.0, bnz = 0.0;
    for (uint32_t i = 0; i < 12u; i++) {
        int32_t lx = (int16_t)psx_mod_read_half(0x80086698u + 8u * i), ly = (int16_t)psx_mod_read_half(0x8008669Au + 8u * i),
                lz = (int16_t)psx_mod_read_half(0x8008669Cu + 8u * i);
        int32_t wx = tx + ((m[0] * lx + m[1] * ly + m[2] * lz) >> 12);
        int32_t wy = ty + ((m[3] * lx + m[4] * ly + m[5] * lz) >> 12);
        int32_t wz = tz + ((m[6] * lx + m[7] * ly + m[8] * lz) >> 12);
        int32_t x2, z2, vy2;
        const uint8_t* pl = c236_d2_plane(wx, wy, wz, &x2, &z2, &vy2);
        if (!pl) continue;
        s_c321_body = 1;
        pl = c235_event_plane(pl, x2, z2, vy2);
        s_c321_body = 0;
        if (!pl) continue;
        int sf = le16(pl);
        if (sf < 16 || sf >= 32) continue;
        int li = sf & 0xFFEF;
        int32_t rot = s_c235_rot[li & 15], ar = rot < 0 ? -rot : rot;
        if (ar <= 569) continue;                                  /* <= 50 deg: Driver 1 as before */
        double dep = (double)(d2sf_height(pl, x2, z2) - vy2);     /* D2 units, y up: > 0 = under the leaf */
        if (dep <= 0.0) continue;
        if (c433_on() && c433_cap() > 0 && d2sf_height(pl, x2, z2) <= c433_cap() && c433_roll_ok()) continue;   /* C433: the base rolls, no push */
        if (dep > 799.0) dep = 799.0;
        double sn = d2sf_rsin(rot) / 4096.0, cs = d2sf_rcos(rot) / 4096.0;
        double lift = dep * cs;                                   /* Driver 2: lift = depth x n_y */
        if (lift > best) {
            best = lift;
            if (c235_tab[(li & 15) >> 1][3]) { bnx = -sn; bnz = 0.0; } else { bnx = 0.0; bnz = -sn; }   /* normal (a, c) / 4096 */
        }
    }
    if (best <= 0.0) return;
    int32_t px = (int32_t)lround(best * bnx * sc), pz = (int32_t)lround(best * bnz * sc);
    if (px) { psx_mod_write_word(car + 0x18u, (uint32_t)(tx + px)); psx_mod_write_word(car + 0xC8u, (uint32_t)(fr32(car + 0xC8u) + px));
              psx_mod_write_word(car + 0x24u, (uint32_t)(fr32(car + 0x24u) + px * 16)); }
    if (pz) { psx_mod_write_word(car + 0x20u, (uint32_t)(tz + pz)); psx_mod_write_word(car + 0xD0u, (uint32_t)(fr32(car + 0xD0u) + pz));
              psx_mod_write_word(car + 0x2Cu, (uint32_t)(fr32(car + 0x2Cu) + pz * 16)); }
    double hn = sqrt(bnx * bnx + bnz * bnz);
    if (hn > 0.0) {                                               /* velocity into the leaf removed (Driver 2's impulse stops it) */
        double nx = bnx / hn, nz = bnz / hn;
        double vx = (double)fr32(car + 0x40u), vz = (double)fr32(car + 0x48u), vn = vx * nx + vz * nz;
        if (vn < 0.0 && !c433_on()) {   /* C433: Driver 2 keeps only its impulse (= Driver 1's body-contact impulse, same formula) */
            psx_mod_write_word(car + 0x40u, (uint32_t)(int32_t)lround(vx - vn * nx));
            psx_mod_write_word(car + 0x48u, (uint32_t)(int32_t)lround(vz - vn * nz));
        }
    }
    static int lg = -1; static uint32_t nl;
    if (lg < 0) { const char* e = getenv("CHI_C321_LOG"); lg = e && *e == '1'; }
    if (lg && nl++ < 2000u)
        fprintf(stdout, "driver.chicago: C321B f%u lift %.0f push %d,%d car %d,%d,%d\n", (unsigned)psx_mod_read_word(0x800970D8u),
                best, (int)px, (int)pz, (int)tx, (int)ty, (int)tz);
}
/* C493 (#171) anti-tunnel, CHI_C493_TUNNEL=1 (default OFF; beyond Driver 2's code, for Driver 2's result): at full speed
 * (~11k u/s = ~360 D1 a frame) the player's car crossed a leaf raised steeper than 50 deg between two physics steps and
 * ended UNDER it (in the gap -> water; runner c493_bridge HOLD 1300 e V0 12000). Driver 2 steps 4 sub-frames and never skips
 * the hinge band: its car stops at the hinge (REDRIVER2 reference devtest/infra171/r2bfull: 64 / 70 deg at full speed ->
 * stops, climbs <= 600 D2, rolls back, upright). Here: the car centre is past the pivot (<= 1500 D2), not fallen (y > -400
 * D2), the leaf is steeper than 50 deg and the centre is under the leaf surface there (> 150 D2) -> the car goes back to 400 D2
 * (its half length) before the pivot and loses its velocity into the leaf (c421_move). */
static int c493_tunnel_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C493_TUNNEL"); on = e && *e == '1'; }
    return on;
}
static void c493_tunnel(uint32_t car) {
    static int32_t pal[16]; static uint32_t pfc;
    if (!c493_tunnel_on() || !c235_active() || !s_d2sf) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    int fresh = fc != pfc + 1u;
    pfc = fc;
    int32_t x2 = (int32_t)(((int64_t)(fr32(car + 0x18u) - s_d2sf_offx) << 16) / s_d2sf_scale);
    int32_t z2 = (int32_t)(((int64_t)(fr32(car + 0x20u) - s_d2sf_offz) << 16) / s_d2sf_scale);
    int32_t y2 = (int32_t)(((int64_t)fr32(car + 0x1Cu) << 16) / s_d2sf_scale);
    for (int n = 0; n < 8; n++) {
        const int32_t* e = c235_tab[n];
        int32_t along = e[3] ? x2 : z2, other = e[3] ? z2 : x2;
        int on = 0;
        for (int k = 1; k <= c235_cross[n][0]; k++) if (labs(other - c235_cross[n][k]) < 1500) on = 1;
        for (int l = 0; l < 2; l++) {
            int32_t piv = l ? e[2] : e[0], dir = l ? -1 : 1, i = 2 * n + l;
            int32_t d = (along - piv) * dir, dp = pal[i];
            pal[i] = d;
            (void)dp; (void)fresh;
            if (!on || d <= 0 || d > 1500 || y2 < -400) continue;   /* past the hinge, not fallen into the gap */
            int32_t rot = s_c235_rot[i], ar = rot < 0 ? -rot : rot;
            if (ar <= 569) continue;
            int32_t h = (int32_t)((int64_t)d * d2sf_rsin(ar) / d2sf_rcos(ar));
            {   static int lg2 = -1; static uint32_t n2;
                if (lg2 < 0) { const char* g = getenv("CHI_C493_LOG"); lg2 = g && *g == '2'; }
                if (lg2 && n2++ < 400u) fprintf(stdout, "driver.chicago: C493C f%u leaf %d d %d y %d leaf %d\n", (unsigned)fc, i, (int)d, (int)y2, (int)h); }
            if (y2 > h - 150) continue;                       /* on the leaf: a real climb */
            double sc = (double)s_d2sf_scale / 65536.0, back = (double)(d + 400) * sc;
            if (e[3]) c421_move(car, -dir * back, 0.0); else c421_move(car, 0.0, -dir * back);
            pal[i] = -400;
            static int lg = -1;
            if (lg < 0) { const char* g = getenv("CHI_C493_LOG"); lg = g && *g == '1'; }
            if (lg) fprintf(stdout, "driver.chicago: C493T f%u leaf %d tunnel %d past the pivot (y %d < leaf %d): back %.0f\n",
                            (unsigned)fc, i, (int)d, (int)y2, (int)h, back);
        }
    }
}
/* C493 (#179) ENTRY (inside CHI_C493_FIX; CHI_C493_ENTRY=0 off): the player's speed as it runs onto a raised leaf of
 * CHI_C493_CAPMIN (deg, 3) .. 50 deg is brought down to the speed whose outcome is Driver 2's full-speed outcome (REDRIVER2
 * reference, devtest/infra179/r2: <= 19 deg the jump lands on / near the far leaf, 35 deg it stalls on the leaf). Driver 1's
 * cars run ~2.1x Driver 2's full speed relative to the world (11.5k u/s = 284 D2 a frame vs Driver 2's ~125) in one physics step
 * a frame: unscaled they took off 2-4x further / higher, and the hinge strike at that speed back-flipped them (35 deg 5/6).
 * Driver 2's own hinge impact costs its car 20-60 % (19 deg 131 -> 102 within 9 frames, 35 deg 127 -> 50): here at most
 * CHI_C493_CAPRATE % (25) a frame while the car's centre is CHI_C493_WIN0 before .. CHI_C493_WIN1 after the pivot (D2 600 / 900),
 * velocity and angular velocity alike (the strike's spin scales with the speed). Cap (u/s) by angle: CHI_C493_CAPJ
 * 'deg:u/s,...' (jump), with CHI_C493_D2STALL=1 at >= CHI_C493_STALLLO deg (25) CHI_C493_CAPS (u/s) instead (Driver 2's stall).
 * Slower cars: untouched. Beyond Driver 2's code (its result at our speed); host-only (M8: the same in the guest GlobalTimeStep). */
static double c493_cap_of(double deg) {
    static double tab[16][2]; static int nt = -1;
    if (nt < 0) {
        const char* e = getenv("CHI_C493_CAPJ");
        if (!(e && *e) && c493_r3()) {                 /* R3: caps re-fitted to Driver 2's landing spots (CHI_C493_CAPJ3) */
            const char* e3 = getenv("CHI_C493_CAPJ3");
            e = e3 && *e3 ? e3 : "3:12000,5:7500,10:6500,15:6500,19:7600,25:8300,30:9000,37:9000,50:9000";
        }
        const char* d = "3:20000,6:11000,10:10000,19:8000,35:9000,50:9000";
        const char* q = e && *e ? e : d;
        nt = 0;
        while (*q && nt < 16) {
            double a, b; int used = 0;
            if (sscanf(q, "%lf:%lf%n", &a, &b, &used) != 2) break;
            tab[nt][0] = a; tab[nt][1] = b; nt++;
            q += used; if (*q == ',') q++;
        }
    }
    if (nt <= 0) return 1e9;
    if (deg <= tab[0][0]) return tab[0][1];
    for (int i = 1; i < nt; i++)
        if (deg <= tab[i][0]) return tab[i - 1][1] + (tab[i][1] - tab[i - 1][1]) * (deg - tab[i - 1][0]) / (tab[i][0] - tab[i - 1][0]);
    return tab[nt - 1][1];
}
static void c493_entry(uint32_t car) {
    if (!c493_fix() || !c235_active() || !s_d2sf) return;
    static int on = -1, stall, lg; static double capmin, rate, w0, w1, caps, stlo, r3lo, r3caps;
    if (on < 0) {
        on = c493_sub("CHI_C493_ENTRY", 1); stall = c493_sub("CHI_C493_D2STALL", 0); lg = c493_sub("CHI_C493_LOG", 0) == 4;
        capmin = c493_sub("CHI_C493_CAPMIN", 3); rate = c493_sub("CHI_C493_CAPRATE", 25) / 100.0;
        w0 = c493_sub("CHI_C493_WIN0", 600); w1 = c493_sub("CHI_C493_WIN1", 900);
        caps = c493_sub("CHI_C493_CAPS", 4000); stlo = c493_sub("CHI_C493_STALLLO", 25); r3lo = c493_sub("CHI_C493_R3_STALLLO", 38); r3caps = c493_sub("CHI_C493_R3_CAPS", 6000);
    }
    if (!on) return;
    int32_t x2 = (int32_t)(((int64_t)(fr32(car + 0x18u) - s_d2sf_offx) << 16) / s_d2sf_scale);
    int32_t z2 = (int32_t)(((int64_t)(fr32(car + 0x20u) - s_d2sf_offz) << 16) / s_d2sf_scale);
    double vx = (double)fr32(car + 0x40u), vz = (double)fr32(car + 0x48u);
    for (int n = 0; n < 8; n++) {
        const int32_t* e = c235_tab[n];
        int32_t along = e[3] ? x2 : z2, other = e[3] ? z2 : x2;
        int hit = 0;
        for (int k = 1; k <= c235_cross[n][0]; k++) if (labs(other - c235_cross[n][k]) < 3000) hit = 1;
        if (!hit) continue;
        for (int l = 0; l < 2; l++) {
            int32_t piv = l ? e[2] : e[0], dir = l ? -1 : 1;
            double d = (double)(along - piv) * dir;
            if (d < -w0 || d > w1) continue;
            int32_t rot = s_c235_rot[2 * n + l], ar = rot < 0 ? -rot : rot;
            double deg = ar * 360.0 / 4096.0;
            if (deg < capmin || ar > 569) continue;
            double va = (e[3] ? vx : vz) * dir;
            if (va <= 0.0) continue;                           /* not running onto this leaf */
            double sp = sqrt(vx * vx + vz * vz) * 30.0 / 4096.0;
            double cap = (stall && deg >= stlo) ? caps : (c493_r3() && !stall && deg >= r3lo) ? r3caps : c493_cap_of(deg);
            if (sp <= cap) continue;
            double f = cap / sp;
            if (f < 1.0 - rate) f = 1.0 - rate;
            for (uint32_t o = 0x40u; o <= 0x54u; o += 4u)     /* linear (0x40..0x48) and angular (0x4C..0x54) velocity */
                psx_mod_write_word(car + o, (uint32_t)(int32_t)lround((double)fr32(car + o) * f));
            if (lg) fprintf(stdout, "driver.chicago: C493E f%u leaf %d %.1f deg d %.0f speed %.0f cap %.0f x %.2f\n",
                            (unsigned)psx_mod_read_word(0x800970D8u), 2 * n + l, deg, d, sp, cap, f);
            return;
        }
    }
}
/* C493 (#179) D2STALL climb (inside CHI_C493_FIX + CHI_C493_D2STALL=1): Driver 2's car cannot climb a 35-deg leaf (its full
 * throttle ~900 D2/s^2 = gravity's pull along 35 deg: REDRIVER2 reference 127 -> 50 within 900 units, stalls, rolls back);
 * Driver 1's car pulls ~2.3x that (0 -> 11.5k u/s in ~4 s) and crawled up at full throttle to the tip and fell into the gap.
 * On a leaf of CHI_C493_STALLLO .. 50 deg (car within 400 D2 of its surface) gravity's pull along the leaf is scaled by
 * CHI_C493_STALLK10 / 10 (23): the car's climbing power relative to the slope is Driver 2's. Beyond Driver 2's code. */
/* C493 R3 VMIN (inside CHI_C493_R3): on the near leaf of CHI_C493_R3_VLO .. CHI_C493_R3_STALLLO deg (25 .. 38), past the hinge
 * zone and running up, the player's speed along the road axis is kept at >= CHI_C493_R3_VMIN u/s (2600): Driver 2 held at
 * 35 deg leaves the tip at 36 D2 / frame and lands exactly on the far tip (REDRIVER2 r3 sweep); ours left at 40-75 after the
 * hinge strike, and the slow ones (2 / 10) dropped into the gap. Beyond Driver 2's code (keeps its jump). */
static void c493_vmin(uint32_t car) {
    if (!c493_fix() || !c493_r3() || !c235_active() || !s_d2sf || c493_sub("CHI_C493_D2STALL", 0)) return;
    static double vmin = -1.0, vlo, vhi, w1;
    if (vmin < 0.0) { vmin = c493_sub("CHI_C493_R3_VMIN", 2600) * 4096.0 / 30.0; vlo = c493_sub("CHI_C493_R3_VLO", 25);
                      vhi = c493_sub("CHI_C493_R3_STALLLO", 38); w1 = c493_sub("CHI_C493_WIN1", 900); }
    if (vmin <= 0.0) return;
    int32_t x2 = (int32_t)(((int64_t)(fr32(car + 0x18u) - s_d2sf_offx) << 16) / s_d2sf_scale);
    int32_t z2 = (int32_t)(((int64_t)(fr32(car + 0x20u) - s_d2sf_offz) << 16) / s_d2sf_scale);
    int32_t y2 = (int32_t)(((int64_t)fr32(car + 0x1Cu) << 16) / s_d2sf_scale);
    for (int n = 0; n < 8; n++) {
        const int32_t* e = c235_tab[n];
        int32_t along = e[3] ? x2 : z2, other = e[3] ? z2 : x2;
        int hit = 0;
        for (int c = 1; c <= c235_cross[n][0]; c++) if (labs(other - c235_cross[n][c]) < 3000) hit = 1;
        if (!hit) continue;
        for (int l = 0; l < 2; l++) {
            int32_t piv = l ? e[2] : e[0], dir = l ? -1 : 1;
            int32_t rot = s_c235_rot[2 * n + l], ar = rot < 0 ? -rot : rot;
            double deg = ar * 360.0 / 4096.0;
            if (deg < vlo || deg >= vhi) continue;
            double d = (double)(along - piv) * dir, Lc = (double)labs(e[1] - piv) * d2sf_rcos(ar) / 4096.0;
            if (d <= w1 || d > Lc) continue;
            double h = d * d2sf_rsin(ar) / (double)d2sf_rcos(ar);
            if (fabs((double)y2 - h) > 400.0) continue;               /* on the leaf */
            uint32_t oh = e[3] ? 0x40u : 0x48u;
            double va = (double)fr32(car + oh) * dir;
            if (va <= 0.0 || va >= vmin) return;                     /* rolling back / fast enough */
            double add = vmin - va;
            psx_mod_write_word(car + oh, (uint32_t)(int32_t)lround((double)fr32(car + oh) + add * dir));
            psx_mod_write_word(car + 0x44u, (uint32_t)(int32_t)lround((double)fr32(car + 0x44u) + add * d2sf_rsin(ar) / (double)d2sf_rcos(ar)));
            return;
        }
    }
}
static void c493_climb(uint32_t car) {
    if (!c493_fix() || !c235_active() || !s_d2sf) return;
    static int on = -1; static double k, stlo;
    if (on < 0) { on = c493_sub("CHI_C493_D2STALL", 0); k = c493_sub("CHI_C493_STALLK10", 23) / 10.0; stlo = c493_sub("CHI_C493_STALLLO", 25);
                  if (!on && c493_r3()) { on = 1; stlo = c493_sub("CHI_C493_R3_STALLLO", 38); k = c493_sub("CHI_C493_R3_K10", 18) / 10.0; } }   /* R3: Driver 2's stall at 40-50 deg */
    if (!on || k <= 1.0) return;
    int32_t x2 = (int32_t)(((int64_t)(fr32(car + 0x18u) - s_d2sf_offx) << 16) / s_d2sf_scale);
    int32_t z2 = (int32_t)(((int64_t)(fr32(car + 0x20u) - s_d2sf_offz) << 16) / s_d2sf_scale);
    int32_t y2 = (int32_t)(((int64_t)fr32(car + 0x1Cu) << 16) / s_d2sf_scale);
    for (int n = 0; n < 8; n++) {
        const int32_t* e = c235_tab[n];
        int32_t along = e[3] ? x2 : z2, other = e[3] ? z2 : x2;
        int hit = 0;
        for (int c = 1; c <= c235_cross[n][0]; c++) if (labs(other - c235_cross[n][c]) < 3000) hit = 1;
        if (!hit) continue;
        for (int l = 0; l < 2; l++) {
            int32_t piv = l ? e[2] : e[0], dir = l ? -1 : 1;
            int32_t rot = s_c235_rot[2 * n + l], ar = rot < 0 ? -rot : rot;
            double deg = ar * 360.0 / 4096.0;
            if (deg < stlo || ar > 569) continue;
            double d = (double)(along - piv) * dir, L = (double)labs(e[1] - piv) * d2sf_rcos(ar) / 4096.0;
            if (d <= 0.0 || d > L) continue;
            double h = d * d2sf_rsin(ar) / (double)d2sf_rcos(ar);
            if (fabs((double)y2 - h) > 400.0) continue;               /* in the air / under the leaf */
            double sn = d2sf_rsin(ar) / 4096.0, cs = d2sf_rcos(ar) / 4096.0;
            double dv = (k - 1.0) * 2160.0 * sn / 30.0 * 4096.0 / 30.0; /* extra pull this frame (velocity units) */
            uint32_t oh = e[3] ? 0x40u : 0x48u;
            psx_mod_write_word(car + oh, (uint32_t)(int32_t)lround((double)fr32(car + oh) - dir * dv * cs));
            psx_mod_write_word(car + 0x44u, (uint32_t)(int32_t)lround((double)fr32(car + 0x44u) - dv * sn));
            return;
        }
    }
}
/* C493 (#179) PCLAMP (inside CHI_C493_FIX; CHI_C493_PCLAMP=0 off): while the player crosses a leaf pair of CHI_C493_CAPMIN ..
 * 50 deg (centre CHI_C493_WIN0 (D2, 600) before the near pivot .. CHI_C493_PWIN2 (3000) past the far one) its pitch rate is
 * limited so the pitch stays inside +-(steepest leaf + CHI_C493_PTOL (4) deg), and at the hinge (up to CHI_C493_WIN1, 900, past
 * the pivot) the roll / yaw rates are halved each frame. Driver 1's single physics step a frame let 2-4 body-point strikes in a
 * row add pitch rate 2-3.5M (11 deg a frame) at the hinge -> the car turned past the slope and over backwards (19 deg 1/6,
 * 35 deg 5/6 at full speed); landings nose-first on the far leaf / street tripped it forward. Driver 2's 4 sub-steps lift the
 * car out along the normal between strikes (wheelforces.c), its pitch follows the slope. Beyond Driver 2's code (its result). */
static void c493_pclamp(uint32_t car) {
    if (!c493_fix() || !c235_active() || !s_d2sf) return;
    static int on = -1; static double w0, w1, w2, tol, capmin;
    if (on < 0) { on = c493_sub("CHI_C493_PCLAMP", 1); w0 = c493_sub("CHI_C493_WIN0", 600); w1 = c493_sub("CHI_C493_PWIN1", 0);
                  w2 = c493_sub("CHI_C493_PWIN2", c493_r3() ? 9000 : 3000); tol = c493_sub("CHI_C493_PTOL", 4); capmin = c493_sub("CHI_C493_CAPMIN", 3); }
    if (!on) return;
    int32_t x2 = (int32_t)(((int64_t)(fr32(car + 0x18u) - s_d2sf_offx) << 16) / s_d2sf_scale);
    int32_t z2 = (int32_t)(((int64_t)(fr32(car + 0x20u) - s_d2sf_offz) << 16) / s_d2sf_scale);
    double vx = (double)fr32(car + 0x40u), vz = (double)fr32(car + 0x48u);
    for (int n = 0; n < 8; n++) {
        const int32_t* e = c235_tab[n];
        int32_t along = e[3] ? x2 : z2, other = e[3] ? z2 : x2;
        int hit = 0;
        for (int c = 1; c <= c235_cross[n][0]; c++) if (labs(other - c235_cross[n][c]) < 3000) hit = 1;
        if (!hit) continue;
        double va = e[3] ? vx : vz;
        if (va == 0.0) return;
        int dir = va > 0.0 ? 1 : -1;
        int32_t near = dir > 0 ? e[0] : e[2];
        double d = (double)(along - near) * dir, span = (double)labs(e[2] - e[0]);
        if (d < -w0 || d > span + w2) return;
        int32_t r0 = s_c235_rot[2 * n], r1 = s_c235_rot[2 * n + 1];
        int32_t ar = r0 < 0 ? -r0 : r0, ar1 = r1 < 0 ? -r1 : r1;
        if (ar1 > ar) ar = ar1;
        double deg = ar * 360.0 / 4096.0;
        if (ar > 569) {
            /* a leaf steeper than 50 deg (C433's flat stop): at the hinge (centre within CHI_C493_WIN0 of the near pivot) roll /
             * yaw rates halved a frame - a car held at full throttle against the leaf rocked there and slowly turned round
             * (dyaw 80 after 7 s, REDRIVER2 reference: rocks, dyaw <= 26) */
            if (d <= w0 && c493_sub("CHI_C493_STEEPDAMP", 1)) {
                uint32_t ra = e[3] ? 0x4Cu : 0x54u;
                psx_mod_write_word(car + ra, (uint32_t)(int32_t)lround((double)fr32(car + ra) * 0.5));
                psx_mod_write_word(car + 0x50u, (uint32_t)(int32_t)lround((double)fr32(car + 0x50u) * 0.5));
            }
            if (d <= w0 && c493_r3() && c493_sub("CHI_C493_R3_STEEPCLAMP", 1)) {
                /* R3 STEEPCLAMP: a car hitting the steep leaf at an angle (user probe 55 snap 13: bridge 8 at 70 deg, the taxi
                 * turned 73 deg at the hinge, damage 5397; runner HDG=20: one corner's strike gave yaw 2.4M / pitch 3.4M in one
                 * frame -> rolled onto its roof) - at the hinge yaw and roll rates are clipped to +-CHI_C493_R3_RMAX (300000,
                 * ~1 deg a frame) after the physics; the C433 / STEEP pitch rules stay as they are */
                double rm = c493_sub("CHI_C493_R3_RMAX", 300000), pm = c493_sub("CHI_C493_R3_PMAX", 1000000);   /* pitch ~3.4 deg a frame */
                uint32_t ra = e[3] ? 0x4Cu : 0x54u, pa = e[3] ? 0x54u : 0x4Cu;
                for (int q = 0; q < 3; q++) {
                    uint32_t o = q == 0 ? ra : q == 1 ? 0x50u : pa;
                    double lim = q == 2 ? pm : rm, v = (double)fr32(car + o);
                    if (v > lim) v = lim; else if (v < -lim) v = -lim;
                    psx_mod_write_word(car + o, (uint32_t)(int32_t)lround(v));
                }
            }
            if (d <= w0 && c493_r3() && c493_sub("CHI_C493_R3_SHADOW", 1)) {
                /* R3 SHADOW: Driver 1's shadow quad (FUN_8002ADEC) takes its 4 corners from the body-point surface answers
                 * StepOneCar stores at car + 0x88 + 16 i (x, y, z); at a > 50 deg leaf the front ones sit up the leaf and the
                 * shadow stood up it as a black slab in front of the car (sheet179r3: 64 / 70 deg). Driver 2's shadow stays on
                 * the ground there. After the physics (read only by the draw before the next step overwrites them): each
                 * corner at most 20 above the lowest one. */
                int32_t ymin = 0x7FFFFFFF;
                for (uint32_t q = 0; q < 4u; q++) { int32_t yq = fr32(car + 0x8Cu + 16u * q); if (yq < ymin) ymin = yq; }
                for (uint32_t q = 0; q < 4u; q++)
                    if (fr32(car + 0x8Cu + 16u * q) > ymin + 20) psx_mod_write_word(car + 0x8Cu + 16u * q, (uint32_t)(ymin + 20));
            }
            if (d <= w0 && c493_r3_steep()) {
                /* R3 STEEP: Driver 2 at a 56-70 deg leaf noses up its base (pitch 40-60, centre up 180-290 D2) and drops back;
                 * with C433's roll-up base (c433_cap / c433_roll, R3 default 250 / 35) the pitch is kept under CHI_C493_R3_STEEPP
                 * (60 deg) - C433 r2's 72-deg pitch-up / flips came from an unbounded pitch rate */
                double fy = (int16_t)psx_mod_read_half(car + 0xEu) / 4096.0;
                double fa = (e[3] ? (int16_t)psx_mod_read_half(car + 0x8u) : (int16_t)psx_mod_read_half(car + 0x14u)) / 4096.0 * dir;
                if (fa < 0.05) fa = 0.05;
                double pitch = atan2(fy, fa) * 180.0 / 3.14159265358979, k = 3.14159265358979 / 180.0 * 16777216.0;
                double hi = (c493_sub("CHI_C493_R3_STEEPP", 60) - pitch) * k;
                if (hi < 0.0) hi = 0.0;
                uint32_t pa = e[3] ? 0x54u : 0x4Cu; double sg = e[3] ? (double)dir : -(double)dir;
                double up = (double)fr32(car + pa) * sg;
                if (up > hi) psx_mod_write_word(car + pa, (uint32_t)(int32_t)lround(hi * sg));
            }
            return;
        }
        if (deg < capmin) return;
        double wy = w1 > 0.0 ? w1 : (double)labs(e[1] - e[0]) * d2sf_rcos(ar) / 4096.0;   /* roll / yaw damping: to the near tip */
        /* the pitch band [-(deg + tol), deg + tol] over the whole crossing: no strike (hinge, landing on the far leaf or
         * the street) turns the car past the steepest slope it meets; the forward vector = matrix column 2 (m02, m12, m22) */
        double fy = (int16_t)psx_mod_read_half(car + 0xEu) / 4096.0;
        double fa = (e[3] ? (int16_t)psx_mod_read_half(car + 0x8u) : (int16_t)psx_mod_read_half(car + 0x14u)) / 4096.0 * dir;
        if (fa < 0.05) fa = 0.05;
        double pitch = atan2(fy, fa) * 180.0 / 3.14159265358979, k = 3.14159265358979 / 180.0 * 16777216.0;
        double hi = (deg + tol - pitch) * k, lo = -(pitch + deg + tol) * k;   /* allowed pitch rate this frame (nose up +) */
        if (hi < 0.0) hi = 0.0;
        if (lo > 0.0) lo = 0.0;
        /* pitch axis: bridge along x -> z (nose up = +av_z heading +x), along z -> x (nose up = -av_x heading +z) */
        uint32_t pa = e[3] ? 0x54u : 0x4Cu; double sg = e[3] ? (double)dir : -(double)dir;
        double up = (double)fr32(car + pa) * sg, nu = up > hi ? hi : up < lo ? lo : up;
        if (nu != up) psx_mod_write_word(car + pa, (uint32_t)(int32_t)lround(nu * sg));
        {   /* roll band +-CHI_C493_RBAND deg (8) over the crossing (the strikes' roll tipped the car off the deck's side): roll
             * axis = the road axis, roll = asin(m10); a positive rate along the road axis x travel sign raises m10 */
            static double rband = -1.0;
            if (rband < 0.0) rband = c493_sub("CHI_C493_RBAND", 8);
            uint32_t ra = e[3] ? 0x4Cu : 0x54u;
            double rl = asin((int16_t)psx_mod_read_half(car + 0xAu) / 4096.0) * 180.0 / 3.14159265358979;
            double rr = (double)fr32(car + ra) * dir, rh = (rband - rl) * k, rlo = -(rl + rband) * k;
            if (rh < 0.0) rh = 0.0;
            if (rlo > 0.0) rlo = 0.0;
            double nr = rr > rh ? rh : rr < rlo ? rlo : rr;
            if (d <= wy) nr *= 0.5;                           /* at the hinge: the strikes' roll / yaw halved */
            if (nr != rr) psx_mod_write_word(car + ra, (uint32_t)(int32_t)lround(nr * dir));
            if (d <= wy) psx_mod_write_word(car + 0x50u, (uint32_t)(int32_t)lround((double)fr32(car + 0x50u) * 0.5));
        }
        return;
    }
}
/* C493 (#179) test aid CHI_C493_TRACE=1 (log only): the player's state once per game frame while it is on / near a
 * Chicago leaf crossing (position D1, velocity, angular velocity car+0x4C.., matrix row 1 = m10 m11 m12, the leaf rotation) */
static void c493_trace(uint32_t car, uint32_t fc) {
    static const char* kick = (const char*)1;    /* test aid CHI_C493_KICK=file: 'vx vz' (car velocity units) applied in one frame */
    if (kick == (const char*)1) kick = getenv("CHI_C493_KICK");
    if (kick && *kick && (fc & 1u) == 0u) {     /* (the runner's byte-wise RAM writes raced the physics: one-frame 120k u/s spikes) */
        FILE* kf = fopen(kick, "r");
        if (kf) {
            long kx = 0, kz = 0;
            int ok = fscanf(kf, "%ld %ld", &kx, &kz) == 2;
            fclose(kf); remove(kick);
            if (ok) { psx_mod_write_word(car + 0x40u, (uint32_t)(int32_t)kx); psx_mod_write_word(car + 0x48u, (uint32_t)(int32_t)kz);
                      fprintf(stdout, "driver.chicago: C493K f%u kick %ld %ld\n", (unsigned)fc, kx, kz); }
        }
    }
    static int32_t notraf = -1;                /* test aid CHI_C493_NOTRAF=R (D1): traffic within R of the player removed (record freed */
    if (notraf < 0) { const char* e = getenv("CHI_C493_NOTRAF"); notraf = e && *e ? atoi(e) : 0; }   /* as FUN_80017C50, car parked at 0) */
    if (notraf > 0) {
        int32_t px = fr32(car + 0x18u), pz = fr32(car + 0x20u);
        for (uint32_t r = 0; r < 22u; r++) {
            uint32_t rec = 0x80098950u + 0x50u * r, b = car + 0x18Cu * (r + 1u);
            uint32_t st = psx_mod_read_byte(rec + 1u);
            int32_t ox = fr32(b + 0x18u), oz = fr32(b + 0x20u);
            if (!st || st == 4u || labs(ox - px) + labs(oz - pz) > notraf) continue;
            psx_mod_write_byte(rec + 1u, 0); psx_mod_write_byte(rec + 8u, 0);
            uint32_t n = psx_mod_read_word(0x80096FC4u);
            if (n) { psx_mod_write_word(0x80096FC4u, n - 1u); psx_mod_write_byte(0x80099AF0u + n - 1u, (uint8_t)r); }
            static const uint32_t offs[6] = { 0x18u, 0x20u, 0xC8u, 0xD0u, 0x24u, 0x2Cu };
            for (int k = 0; k < 6; k++) psx_mod_write_word(b + offs[k], 0u);
        }
    }
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C493_TRACE"); on = e && *e == '1'; }
    s_c493_near = 0;
    if (!on || !c235_active() || !s_d2sf) return;
    int32_t x2 = (int32_t)(((int64_t)(fr32(car + 0x18u) - s_d2sf_offx) << 16) / s_d2sf_scale);
    int32_t z2 = (int32_t)(((int64_t)(fr32(car + 0x20u) - s_d2sf_offz) << 16) / s_d2sf_scale);
    for (int n = 0; n < 8; n++) {
        const int32_t* e = c235_tab[n];
        int32_t along = e[3] ? x2 : z2, other = e[3] ? z2 : x2;
        if (along < e[0] - 9000 || along > e[2] + 9000) continue;
        int k, hit = 0;
        for (k = 1; k <= c235_cross[n][0]; k++) if (labs(other - c235_cross[n][k]) < 8000) hit = 1;
        if (!hit) continue;
        s_c493_near = 1;
        int32_t px_ = fr32(car + 0x18u), pz_ = fr32(car + 0x20u), nd = 0x7FFFFFFF, ni = -1;
        for (uint32_t r = 1; r < 23u; r++) {                 /* nearest other car (slot, D1 distance) */
            uint32_t b = car + 0x18Cu * r;
            int32_t ox = fr32(b + 0x18u), oz = fr32(b + 0x20u);
            if (!(ox || oz)) continue;
            int32_t dd = (int32_t)(labs(ox - px_) + labs(oz - pz_));
            if (dd < nd) { nd = dd; ni = (int)r; }
        }
        fprintf(stdout, "driver.chicago: C493R f%u b%d a %d o %d y %d v %d %d %d av %d %d %d m %d %d %d r %d %d oc %d %d st %u yw %d %d dmg %d\n", (unsigned)fc, n + 1,
                (int)along, (int)other, (int)fr32(car + 0x1Cu), (int)fr32(car + 0x40u), (int)fr32(car + 0x44u), (int)fr32(car + 0x48u),
                (int)fr32(car + 0x4Cu), (int)fr32(car + 0x50u), (int)fr32(car + 0x54u), (int)(int16_t)psx_mod_read_half(car + 0xAu),
                (int)(int16_t)psx_mod_read_half(car + 0xCu), (int)(int16_t)psx_mod_read_half(car + 0xEu), (int)s_c235_rot[2 * n],
                (int)s_c235_rot[2 * n + 1], ni, (int)nd, ni > 0 ? (unsigned)psx_mod_read_byte(0x80098950u + 0x50u * (uint32_t)(ni - 1) + 1u) : 0u,
                (int)(int16_t)psx_mod_read_half(car + 0x8u), (int)(int16_t)psx_mod_read_half(car + 0x14u), (int)psx_mod_read_half(car + 0x17Cu));
        return;
    }
}
static void c236_post_physics(void) {
    static uint32_t last_fc = 0xFFFFFFFFu; static int fade;
    if (!c236_active()) { fade = 0; return; }
    c236_flags();
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc < last_fc && last_fc != 0xFFFFFFFFu) fade = 0;   /* restart / replay / rewind */
    if (fc == last_fc) return;                               /* once per game frame */
    last_fc = fc;
    const uint32_t car = 0x8009B0A4u;
    int in = 0, above = 0;
    for (uint32_t k = 0; k < 4u; k++)
        if (s_c236_wet[0] & (1u << k)) { if (psx_mod_read_byte(car + 0x78u + 4u * k)) in++; else above++; }
    /* gDieWithFade: Driver 2's car y < -1000 = ours below 164 - 1320 - 1.32 x ~100 (both cars' centre over the street) */
    int32_t y = (int32_t)psx_mod_read_word(car + 0x1Cu);
    if (!fade && above > 0 && y < -1288 && (d2_parent(s_assets_city) > 1 || above == 4) && !(c876_on() && c876_fallen())) fade = 1;   /* C876 (#371): not under RETURN TO FAULTS */
    else if (fade && fade < 64) fade++;
    if (fade == 16) {
        /* CheckForPause: gDieWithFade == 16 -> PAUSEMODE_GAMEOVER = Driver 1's end of a drowning (FUN_8002360C: timer < 0 ->
         * 0x8009709C = 1, player control off 0x80096878 = 1) without its 100-frame camera sequence */
        psx_mod_write_word(0x80096878u, 1u);
        psx_mod_write_word(0x8009709Cu, 1u);
    }
    {   /* C421 (#143) test aid CHI_C421_LOG=2: the player's height step per game frame (> 200 up) */
        static int lg = -1; static int32_t py = 0x7FFFFFFF;
        if (lg < 0) { const char* e = getenv("CHI_C421_LOG"); lg = e && *e == '2'; }
        if (lg) {
            if (py != 0x7FFFFFFF && y - py > 200)
                fprintf(stdout, "driver.chicago: C421Y f%u y %d -> %d at %d,%d\n", (unsigned)fc, (int)py, (int)y,
                        (int)fr32(car + 0x18u), (int)fr32(car + 0x20u));
            py = y;
        }
    }
    c321_push(car);                                          /* C321 option B (inside CHI_C321) */
    c493_tunnel(car);                                        /* C493 (#171): no tunnelling through a steep leaf (CHI_C493_TUNNEL) */
    c493_pclamp(car);                                        /* C493 (#179) no pitch-over at a <= 50 deg hinge */
    c493_vmin(car);                                          /* C493 R3 (#179): the 25-38 deg jump keeps Driver 2's take-off */
    c493_climb(car);                                         /* C493 (#179) D2STALL: Driver 2's climbing power on a 25-50 deg leaf */
    c493_entry(car);                                         /* C493 (#179): Driver 2's full-speed outcome at a raised leaf (CHI_C493_FIX) */
    c421_push(car);                                          /* C421 wall push / rescue (inside CHI_C421) */
    if (c253_sink()) c253_post(car, fc, &fade);
    c493_trace(car, fc);                                     /* C493 (#179) test aid CHI_C493_TRACE=1 */
    if (in == 4) {
        uint32_t mx = psx_mod_read_word(0x80096E7Cu);
        uint32_t dx = psx_mod_read_word(0x80093990u);        /* C286 (#84): DMGX TANK / ONE HIT scale this damage like exe c286 */
        int32_t d = (int16_t)psx_mod_read_half(car + 0x17Cu) + (int32_t)(dx & 1u ? mx / 400u : dx & 2u ? mx : mx / 80u);
        if (d > (int32_t)mx) d = (int32_t)mx;
        psx_mod_write_half(car + 0x17Cu, (uint16_t)d);
    }
    {   static int lg = -1; static int lin = -1, lab = -1;
        if (lg < 0) { const char* e = getenv("CHI_C236_LOG"); lg = e && *e == '1'; }
        if (lg && (in != lin || above != lab || fade == 1 || fade == 16)) {
            lin = in; lab = above;
            fprintf(stdout, "driver.chicago: C236 f%u in %d above %d y %d dmg %d fade %d\n", (unsigned)fc, in, above, (int)y,
                    (int)(int16_t)psx_mod_read_half(car + 0x17Cu), fade);
        }
    }
}

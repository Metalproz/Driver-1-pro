/* C326 (Infrastructure #404 23.12.2026): the player's car goes through a thin wall at speed (Driver 2 cities).
 * Cause (offline: the game's own GlobalTimeStep + FUN_8003FF0C out of a RAM snapshot, devtest/infra404/sim): a box pushes the
 * car out toward the side its CENTRE is on (FUN_8003F658 / bcollide.c bFindCollisionPoint). In the frame of the first touch the
 * test works at the time of impact (penetration ~0) and leaves the car at position + old speed - new speed, so the next frame
 * always starts at position + old speed: with the nose in the wall by up to one frame's way the centre can be past the wall's
 * middle, and the wall then pushes the car out at the far side. Driver 2 has the same test; its three checks a frame
 * (handling.c 398-401) only make it 2 - 4 x rarer and change EVERY wall contact (push, spin, damage), so they are not used.
 * CHI_C326=1 (runtime, default OFF; beyond Driver 2): at FUN_8003FF0C's entry, only for car 0 in a Driver 2 city and a solid
 * thin box (half <= CHI_C326_HALF, 420) at the car's height. The car's own side of the wall's middle plane = the side it was on
 * a frame ago: position - velocity, or the side noted last frame when its next position was going to cross (4 notes of 4 words,
 * valid for the next game frame only; #408: host-side, because a guest block taken at the first wall changed the C466 slot layout: every
 * slot saved after it was refused in a new session; a rewind clears them, a slot's next frame falls back to position - velocity). When the centre is on the other side now, inside the wall's length, the
 * car is put back to 1 unit on its own side; the game's own test then pushes it out there. Any other contact: nothing in the
 * car is written (bit-identical). PS1: ~120 instructions of guest code at the same entry + 64 bytes. */
#ifndef C326_HALF
#define C326_HALF 420
#endif
static uint32_t s_c326_n[25 * 16];   /* 4 notes per car (cars 1.. only with C912) */
static int s_c326_fwd = 1;            /* C912: 2 = noted when up to twice the velocity would cross: a hit moves the car by old + new velocity */
#ifdef C326_SIM
#define C326_RD(a) psx_mod_read_word(a)
#define C326_WR(a, v) psx_mod_write_word(a, v)
#else
#define C326_RD(a) s_c326_n[(a) >> 2]
#define C326_WR(a, v) (s_c326_n[(a) >> 2] = (v))
#endif
static int c326_box(uint32_t car, uint32_t box, int32_t half_max, uint32_t mem, uint32_t fc) {   /* 1 = the car was put back */
    int32_t xs = (int32_t)psx_mod_read_word(box + 16u), zs = (int32_t)psx_mod_read_word(box + 20u);
    uint32_t bx = psx_mod_read_word(box), bz = psx_mod_read_word(box + 8u), th = psx_mod_read_word(box + 24u) & 4095u;
    int k = zs < xs;
    int32_t s = k ? zs : xs, l = k ? xs : zs;
    if (s <= 0 || s > half_max) return 0;
    int32_t x = (int32_t)psx_mod_read_word(car + 0x18u), z = (int32_t)psx_mod_read_word(car + 0x20u);
    int32_t vx = ((int32_t)psx_mod_read_word(car + 0x40u) + 0x800) >> 12, vz = ((int32_t)psx_mod_read_word(car + 0x48u) + 0x800) >> 12;
    int32_t dx = x - (int32_t)bx, dz = z - (int32_t)bz;
    if (dx > 9000 || dx < -9000 || dz > 9000 || dz < -9000 || vx > 4000 || vx < -4000 || vz > 4000 || vz < -4000) return 0;
    uint32_t t = 0x8008EAA8u + 4u * th;
    int32_t sn = (int16_t)psx_mod_read_half(t), cs = (int16_t)psx_mod_read_half(t + 2u);
    int32_t ax = k ? cs : sn, az = k ? -sn : cs;                    /* the short axis (4096 = 1) */
    int32_t d = (dx * ax + dz * az) >> 12, v = (vx * ax + vz * az) >> 12;
    int32_t e = (dx * az - dz * ax) >> 12, ev = (vx * az - vz * ax) >> 12;   /* along the wall */
    int side = d - v > 0 ? 1 : d - v < 0 ? -1 : d > 0 ? 1 : -1;      /* its own side: a frame ago */
    int32_t c = v ? e - (int32_t)(((int64_t)ev * d) / v) : e;       /* where the middle plane is / was crossed */
    uint32_t key = (th << 1) | 0x10000u;
    for (uint32_t i = 0; i < 4u; i++) {
        uint32_t n = mem + 16u * i;
        if (s_c326_fwd == 2 && C326_RD(n) + 1u == fc && (((C326_RD(n + 12u) ^ key) >> 1) & 2047u) == 0u) {   /* C912: the same wall by its
             * middle plane: the game joins neighbouring boxes (FUN_8004BD48), so a wall's box middle differs from frame to frame */
            int32_t o = ((int32_t)(bx - C326_RD(n + 4u)) * ax + (int32_t)(bz - C326_RD(n + 8u)) * az) >> 12;
            if (o > 24 || o < -24) continue;
            side = ((C326_RD(n + 12u) & 1u) ? 1 : -1) * (((C326_RD(n + 12u) ^ key) >> 12) & 1u ? -1 : 1); c = e; break;
        }
        if (C326_RD(n) + 1u == fc && C326_RD(n + 4u) == bx && C326_RD(n + 8u) == bz && (C326_RD(n + 12u) & ~1u) == key) {
            side = (C326_RD(n + 12u) & 1u) ? 1 : -1; c = e; break;
        }
    }
    int put = 0;
    if ((side > 0 ? d < 0 : d > 0) && c <= l && c >= -l) {
        int32_t m = side - d;                                       /* back to 1 unit on its own side */
        psx_mod_write_word(car + 0x18u, (uint32_t)(x + ((m * ax) >> 12)));
        psx_mod_write_word(car + 0x20u, (uint32_t)(z + ((m * az) >> 12)));
        d = side; put = 1;
    }
    if ((side > 0 ? d + s_c326_fwd * v <= 0 : d + s_c326_fwd * v >= 0) && (side > 0 ? d >= 0 : d <= 0) && e <= l + 600 && e >= -l - 600)   /* the next position crosses */
        for (uint32_t i = 0; i < 4u; i++) {
            uint32_t n = mem + 16u * i;
            if (C326_RD(n) == fc) continue;
            C326_WR(n, fc); C326_WR(n + 4u, bx); C326_WR(n + 8u, bz); C326_WR(n + 12u, key | (side > 0 ? 1u : 0u));
            break;
        }
    return put;
}
#ifndef C326_SIM
static int c326_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C326"); v = e && *e == '1'; } return v; }
static int c912_on(void);                                             /* chicago/c912/c912_wall.c */
static void c326_entry(struct CPUState* cpu, uint32_t address) {      /* FUN_8003FF0C(car, box, cell object) */
    (void)address;
    /* the game passes 0x0009B0A4 (no KSEG0 bit): compare the physical address */
    uint32_t ci = 0;
    if ((cpu->gpr[4] & 0x1FFFFFFFu) != 0x0009B0A4u) {                 /* C912 (#416): the police cars too (record state 4) */
        uint32_t o = (cpu->gpr[4] & 0x1FFFFFFFu) - 0x0009B0A4u;
        if (!c912_on() || o % 0x18Cu || (ci = o / 0x18Cu) > 24u || psx_mod_read_byte(0x80098950u + 0x50u * (ci - 1u) + 1u) != 4u) return;
    }
    if (!c326_on() || !s_d2sf || !chicago_active()) return;
    s_c326_fwd = c912_on() ? 2 : 1;
    if (!ci && psx_mod_read_word(0x80096798u)) return;                /* NOCLIP / ghost */
    uint32_t car = 0x8009B0A4u + 0x18Cu * ci, box = cpu->gpr[5], cop = cpu->gpr[6];
    int32_t y = (int32_t)psx_mod_read_word(car + 0x1Cu) + (int32_t)psx_mod_read_word(box + 4u), h = (int32_t)psx_mod_read_word(box + 28u) / 2;
    if ((y < 0 ? -y : y) > h || (int32_t)psx_mod_read_word(cop) == -0x2B90140) return;    /* over / under it, smashed */
    uint32_t mdl = psx_mod_read_word(0x80115600u + 4u * psx_mod_read_half(cop + 14u));    /* the model table FUN_8003FF0C reads */
    if (!mdl || (psx_mod_read_half(mdl) & 0x10u) || (psx_mod_read_half(mdl + 2u) & 0x800u)) return;   /* not solid / smashable */
    static int hm = -1;
    if (hm < 0) { const char* e = getenv("CHI_C326_HALF"); hm = e && *e ? atoi(e) : C326_HALF; }
    int32_t x = (int32_t)psx_mod_read_word(car + 0x18u), z = (int32_t)psx_mod_read_word(car + 0x20u);
    static uint32_t last;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc < last) for (uint32_t i = 0; i < 100u; i++) s_c326_n[4u * i] = 0xFFFFFFF0u;   /* a new run / replay / rewind: no old notes */
    last = fc;
    if (c326_box(car, box, hm, 64u * ci, fc)) {
        static int n;
        if (n < 40) { n++; fprintf(stdout, "driver.chicago: C326 f%u car %u wall model %u (%d %d): centre %d %d -> %d %d\n", (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)ci,
            (unsigned)psx_mod_read_half(cop + 14u), (int)psx_mod_read_word(box), (int)psx_mod_read_word(box + 8u), (int)x, (int)z,
            (int)psx_mod_read_word(car + 0x18u), (int)psx_mod_read_word(car + 0x20u)); fflush(stdout); }
    }
}
#endif
#ifndef C326_SIM
/* test aid CHI_C326_TEST=file (test copies only): 'x z theta half len side n' in the file -> n attempts, 45 game frames each: car 0 is
 * put 900 - 1230 from the wall's middle plane (side = +1 / -1) and thrown at it (attempt number -> speed 200 - 330 a frame, angle,
 * slip and spin: the same list in every run); 30 frames later one log line = the side the centre is on + a hash of the car.
 * CHI_C326_TEST_AT='frame hold x z theta half len side n' (#408): the same, started at that game frame of every run (so a Quick Replay
 * gets the same throws); the car is held at the first throw's spot for 'hold' frames first (the streets load) */
static void c326_frame(void) {
    static const char* f = (const char*)1;
    static int32_t w[7], ta[2]; static int at, k = -1, tat = -1, hold;
    if (f == (const char*)1) f = getenv("CHI_C326_TEST");
    if (tat < 0) {
        const char* e = getenv("CHI_C326_TEST_AT");
        tat = e && sscanf(e, "%d %d %d %d %d %d %d %d %d", &ta[0], &ta[1], &w[0], &w[1], &w[2], &w[3], &w[4], &w[5], &w[6]) == 9;
    }
    if (tat) {
        int32_t fc = (int32_t)psx_mod_read_word(0x800970D8u);
        if (fc < ta[0]) { k = -1; return; }
        if (k < 0) { if (fc != ta[0]) return; k = 0; at = 0; }
        hold = at == 0 && k == 0 && fc < ta[0] + ta[1];
    } else if (!f || !*f) return;
    const uint32_t car = 0x8009B0A4u;
    if (k < 0) {
        if (psx_mod_read_word(0x800970D8u) & 7u) return;
        FILE* h = fopen(f, "r"); if (!h) return;
        int ok = fscanf(h, "%d %d %d %d %d %d %d", &w[0], &w[1], &w[2], &w[3], &w[4], &w[5], &w[6]) == 7;
        fclose(h); remove(f); if (!ok) return;
        k = 0; at = 0;
    }
    uint32_t t = 0x8008EAA8u + 4u * ((uint32_t)w[2] & 4095u);
    int32_t ax = (int16_t)psx_mod_read_half(t), az = (int16_t)psx_mod_read_half(t + 2u);     /* the short axis (theta given for it) */
    if (k == 0) {
        uint32_t r = 0x9E3779B9u * (uint32_t)(at + 1); r ^= r >> 15; r *= 0x85EBCA6Bu; r ^= r >> 13;
        double p[5]; for (int i = 0; i < 5; i++) { r = r * 1664525u + 1013904223u; p[i] = (double)(r >> 8) / 16777216.0; }
        double spd = 200.0 + 130.0 * p[0], phi = (p[1] - 0.5) * 1.6, slip = (p[2] - 0.5) * 2.0, av = (p[3] - 0.5) * 300.0, d = 900.0 + 330.0 * p[4];
        double nx = -w[5] * ax / 4096.0, nz = -w[5] * az / 4096.0;                             /* toward the wall */
        double vx = nx * cos(phi) - nz * sin(phi), vz = nz * cos(phi) + nx * sin(phi);
        double hd = atan2(vx, vz) + slip;
        double bx = w[0] - nx * d + nz * tan(phi) * d, bz = w[1] - nz * d - nx * tan(phi) * d;   /* aimed at the wall's middle */
        int32_t y = (int32_t)psx_mod_read_word(car + 0x8Cu) / 2 * 2 + 152, v[3] = { (int32_t)bx, y, (int32_t)bz };
        for (uint32_t i = 0; i < 3u; i++) { psx_mod_write_word(car + 0x18u + 4u * i, (uint32_t)v[i]); psx_mod_write_word(car + 0x24u + 4u * i, (uint32_t)(v[i] * 16)); }
        for (uint32_t a = 0x40u; a < 0x74u; a += 4u) psx_mod_write_word(car + a, 0u);
        int32_t q1 = (int32_t)lround(4096.0 * sin(hd / 2)), q3 = (int32_t)lround(4096.0 * cos(hd / 2)), ms = (int32_t)(4096.0 * sin(hd)), mc = (int32_t)(4096.0 * cos(hd));
        psx_mod_write_word(car + 0x30u, 0u); psx_mod_write_word(car + 0x34u, (uint32_t)q1); psx_mod_write_word(car + 0x38u, 0u); psx_mod_write_word(car + 0x3Cu, (uint32_t)q3);
        int32_t m[9] = { mc, 0, ms, 0, 4096, 0, -ms, 0, mc };
        for (uint32_t i = 0; i < 9u; i++) psx_mod_write_half(car + 4u + 2u * i, (uint16_t)m[i]);
        psx_mod_write_word(car + 0xF8u, (uint32_t)((int32_t)lround(hd * 2048.0 / 3.14159265358979)));
        psx_mod_write_word(car + 0x40u, (uint32_t)(int32_t)(vx * spd * 4096.0)); psx_mod_write_word(car + 0x48u, (uint32_t)(int32_t)(vz * spd * 4096.0));
        psx_mod_write_word(car + 0x50u, (uint32_t)(int32_t)(av * 4096.0));
        for (uint32_t i = 0; i < 6u; i++) psx_mod_write_word(car + 0x114u + 4u * i, 0u);
        psx_mod_write_half(car + 0x17Cu, 0u);
    }
    if (k == 30) {
        int32_t dx = (int32_t)psx_mod_read_word(car + 0x18u) - w[0], dz = (int32_t)psx_mod_read_word(car + 0x20u) - w[1];
        int32_t d = ((dx * ax + dz * az) >> 12) * w[5], e = (dx * az - dz * ax) >> 12; uint32_t hs = 2166136261u;
        for (uint32_t a = 4u; a < 0x74u; a += 4u) hs = (hs ^ psx_mod_read_word(car + a)) * 16777619u;
        fprintf(stdout, "driver.chicago: C326T %d d %d e %d y %d dmg %d hash %08x %s\n", at, (int)d, (int)e, (int)psx_mod_read_word(car + 0x1Cu),
                (int)psx_mod_read_half(car + 0x17Cu), (unsigned)hs, d < 0 ? (e > w[4] || e < -w[4] ? "round the end" : "THROUGH") : "held"); fflush(stdout);
    }
    if (!hold && ++k >= 45) { k = 0; if (++at >= w[6]) k = -1; }
}
#endif

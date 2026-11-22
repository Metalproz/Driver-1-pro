/* C383 arrow (Infrastructure #126, 12.11., user batch 12.11. probe 48 M3: 'the arrow should look upwards TO the train but still
 * be visible for the player. and it's a little slow, make it a little faster'). #included by u2_plugin.c inside C315's HUD
 * section (after s_c315_mk). CHI_C383_ARROW (runtime getenv, default 2 since #126's window 12.11.): 1 = Driver 2's arrow in Driver 2's
 * world distances (x 1.32), 2 = the same with the travel scaled to Driver 1's bigger arrow model (Driver 2's speed relative
 * to the arrow); 0 = C315 as before (Driver 1's arrow on the ground at every target, rising).
 *
 * Driver 2 (REDRIVER2 mdraw.c DrawWorldTarget + targets.c Draw3DTarget / DrawTargetArrowModel): the target's position tv =
 * point (posY when point.height != 0, else -MapHeight), car (-car y), EVENT = the event's own position (M3: the mission
 * train's engine on the El, y -1773; M40: the helicopter). display_flags 0x20 -> flag 1 = the arrow pointing DOWN with its tip
 * at tv.vy - 300 + (CameraCnt & 15) x 16 (from 300 above the target down to 60 above it, then back: a 16-frame sawtooth
 * TOWARD the target, 16 units per game frame); display_flags 0x80 -> flag 0x20 = the same arrow FLIPPED (vertices' y
 * negated: pointing UP) with its tip at tv.vy + 900 - (CameraCnt & 15) x 16 (from 900 below the target up to 660 below it).
 * Both with the shadow (flag 2: DrawStopZone on the ground). Driver 2's arrow model: 270 units (shaft 45 wide, head 180).
 * M3's train target (T1, event 1) has display 0xF0: both arrows, the minimap blip and the minimap arrow; from the street
 * under the El the flipped arrow hangs below the deck pointing up at the train (the down arrow sits in the train).
 * Driver 1 (FUN_80056A18, marker table 0x800C7034): its arrow model (0x8008B4F8: 768 units, tip at 0, pointing down) drawn at
 * the entry's vector (+0x10; y 0x7FFFFFFF = -MapHeight) + the entry offsets (+0x20 / +0x24 / +0x28), then y -= (frame_counter
 * & 15) x 64: rising 64 units per game frame AWAY from the target, 960 per cycle; flags 4 / 2 / 8 pick the other models
 * (0x8008B504 / 510 / 51C), 0x80 = no shadow (FUN_80057734).
 * Ours (C315 keeps Driver 1's look): the vector y = Driver 2's tv.vy for event / raised point targets (Driver 1 units), the
 * entry's +0x24 = Driver 2's sawtooth + Driver 1's own (frame_counter & 15) x 64 given back (written in the same game frame
 * the HUD draws it: u2_hud_entry); a flipped arrow = a second entry (no minimap dot, no second shadow) with flag 8 while the
 * 0x8008B51C model (Driver 1's stop-zone marker, never used by a Driver 2 mission) points at Driver 1's arrow with its y
 * negated (guest memory, 7 vertices; restored whenever no Driver 2 mission HUD runs). Host-only like C315 (M8: guest words). */
static int u2_c383_arrow(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C383_ARROW"); v = e && (*e == '0' || *e == '1' || *e == '2') ? *e - '0' : 2; }   /* default 2 since #126's window (=0 off) */
    return v;
}
#define C383_MDL_N  0x8008B4F8u               /* Driver 1's normal arrow model {verts, tris, n} */
#define C383_MDL_8  0x8008B51Cu               /* flag-8 model (the stop zone): the flipped arrow while a D2 mission runs */
static int32_t s383_y[U2_C315_N]; static uint8_t s383_kind[U2_C315_N];   /* D1 render y (0x7FFFFFFF = MapHeight), 1 = flipped */
static uint32_t s383_flip_verts, s383_saved[3]; static int s383_swapped;
static int32_t u2_c383_d1y(int32_t y2) { return (int32_t)(((int64_t)y2 * s_d2sf_scale) >> 16); }
/* Driver 2's tv.vy of target t in Driver 1 render units (up = negative); 0x7FFFFFFF = MapHeight */
static int32_t u2_c383_ty(const int32_t* t) {
    if (t[T_TYPE] == TGT_EVENT) {
        if (u2_hdr(&s_u2)[H_CITY] == 0 && s240_nev > 0) return u2_c383_d1y(s240_ev[0].y);         /* the mission train's engine */
        if (u2_hdr(&s_u2)[H_CITY] == 3 && t[T_X] == 7 && s_u2.heli_on) return u2_c383_d1y(s_u2.heli_y);   /* M40's helicopter */
        return 0x7FFFFFFF;
    }
    if (t[T_TYPE] == TGT_POINT && t[T_D7] != 0) return u2_c383_d1y(t[T_D6]);    /* point.height != 0: posY */
    return 0x7FFFFFFF;
}
/* one marked target -> 1 or 2 marker entries (C315's s_c315_mk + ours); w3d = DrawWorldTarget's test, dot = the blip */
static void u2_c383_add(const int32_t* t, int32_t x, int32_t z, int w3d, int dot) {
    int nrm = w3d && (t[T_DISP] & 0x20), flp = w3d && (t[T_DISP] & 0x80);
    int32_t y = u2_c383_ty(t);
    if (flp && u2_c489_on()) {
        /* C489 r2 (#172, 19.11., #181's M40 A/B + user snap 47): with Driver 1's shadow already off (flag 0x80) the red triangle on the
         * road under the arrow is Driver 2's FLIPPED arrow (Draw3DTarget flag 0x20 for display_flags 0x80: tip tv.vy + 900 - 16n,
         * pointing up): under M40's helicopter (heli_y -1000 = 1000 above the road) its tip hangs 100..340 above the road and its
         * 270-unit body reaches into it = a flat red triangle under the arrow. CHI_C489: a flipped arrow whose lowest point
         * (tv.vy + 900 + 270, Driver 2 units x 1.32) comes within 150 of the player's ground (car 0 y) is not drawn; when it was
         * the target's only 3D arrow (0x80 without 0x20) the normal down arrow above the target takes its place. M3's El train
         * (tv.vy -1773: the flipped arrow ends ~600 above the street, C383's 'look upwards TO the train') keeps it. Beyond D2. */
        uint32_t pc = 0x8009B0A4u + 0x18Cu * (psx_mod_read_word(0x80096888u) & 0xFFu);
        int32_t gy = (int32_t)psx_mod_read_word(pc + 0xCCu);
        int32_t ty = y == 0x7FFFFFFF ? gy : y;
        int32_t low = ty + (int32_t)(((int64_t)1170 * s_d2sf_scale) >> 16);
        if (low > gy - 150) { if (!nrm) nrm = 1; flp = 0; }
    }
    int k = s_c315_n;
    s_c315_mk[k].x = u2_to_d1(x, 0); s_c315_mk[k].z = u2_to_d1(z, 1);
    s_c315_mk[k].fl = 1u | (nrm || flp ? 0u : 0x20u) | (dot ? 0u : 0x10u);
    s383_y[k] = y; s383_kind[k] = (uint8_t)(!nrm && flp);
    s_c315_n++;
    if (nrm && flp && s_c315_n < U2_C315_N) {                 /* Draw3DTarget flag 0x20 too: the flipped one */
        k = s_c315_n++;
        s_c315_mk[k] = s_c315_mk[k - 1];
        s_c315_mk[k].fl = 1u | 0x10u | 0x80u;                 /* no second minimap dot, no second shadow */
        s383_y[k] = y; s383_kind[k] = 1;
    }
}
static void u2_c383_restore(void) {
    if (!s383_swapped) return;
    for (uint32_t i = 0; i < 3u; i++) psx_mod_write_word(C383_MDL_8 + 4u * i, s383_saved[i]);
    s383_swapped = 0;
}
static int u2_c383_swap(void) {
    if (s383_swapped) return 1;
    uint32_t vp = psx_mod_read_word(C383_MDL_N), tp = psx_mod_read_word(C383_MDL_N + 4u), nw = psx_mod_read_word(C383_MDL_N + 8u);
    uint32_t va = vp < 0x00200000u ? vp | 0x80000000u : vp;
    if (!vp || (nw & 0xFFu) != 3u || (va >> 24) != 0x80u) return 0;
    if (!s383_flip_verts) s383_flip_verts = psx_mod_alloc_guest_memory(8u * 7u, 16u);
    if (!s383_flip_verts) return 0;
    for (uint32_t i = 0; i < 7u; i++) {                       /* SVECTOR {x, y, z, pad}: y negated (DrawTargetArrowModel invert) */
        uint32_t w0 = psx_mod_read_word(va + 8u * i), w1 = psx_mod_read_word(va + 8u * i + 4u);
        int16_t yy = (int16_t)(w0 >> 16);
        psx_mod_write_word(s383_flip_verts + 8u * i, (w0 & 0xFFFFu) | ((uint32_t)(uint16_t)(int16_t)-yy << 16));
        psx_mod_write_word(s383_flip_verts + 8u * i + 4u, w1);
    }
    for (uint32_t i = 0; i < 3u; i++) s383_saved[i] = psx_mod_read_word(C383_MDL_8 + 4u * i);
    psx_mod_write_word(C383_MDL_8, s383_flip_verts);
    psx_mod_write_word(C383_MDL_8 + 4u, tp);
    psx_mod_write_word(C383_MDL_8 + 8u, (s383_saved[2] & ~0xFFu) | 3u);
    s383_swapped = 1;
    return 1;
}
/* entry e (marker k) after C315 wrote it: Driver 2's tip height + motion through +0x24 (Driver 1's own motion given back) */
static void u2_c383_entry(uint32_t e, int k) {
    uint32_t fc = psx_mod_read_word(U2_FRAME), n = fc & 15u;
    double s = (double)s_d2sf_scale / 65536.0;                /* Driver 2 world units -> Driver 1 (1.32) */
    double step = 16.0 * s, span = 15.0 * 16.0 * s;           /* mode 1: Driver 2's 16 units per frame */
    if (u2_c383_arrow() == 2) { step = 16.0 * 768.0 / 270.0; span = 15.0 * step; }   /* mode 2: relative to Driver 1's 768 arrow */
    double tip;                                               /* the tip relative to the target, up = negative */
    if (!s383_kind[k]) tip = -60.0 * s - span + n * step;     /* D2: -300 + 16n (closest: 60 above) */
    else tip = 660.0 * s + span - n * step;                   /* D2: +900 - 16n (closest: 660 below) */
    uint32_t fl = psx_mod_read_word(e + 0xCu);
    if (s383_kind[k] && u2_c383_swap()) fl |= 8u;
    else if (s383_kind[k]) fl |= 0x20u;                       /* (no flipped model: not drawn) */
    psx_mod_write_word(e + 0xCu, fl);
    psx_mod_write_word(e + 0x24u, (uint32_t)(int32_t)lround(tip + 64.0 * n));
}

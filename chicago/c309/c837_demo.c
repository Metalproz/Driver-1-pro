/* C837 (Infrastructure #355, user 09.12. option 1: "the Driver 2 attract demos must show Driver 2's own traffic"; CHI_C837=1
 * with CHI_C665, default OFF; #included by c665_demo.c). Before: C665's demo car (the PS1 path, posed, infinite mass) drove
 * through C129's traffic (seeded like Driver 2, but on Driver 1's physics and our own frame timing: 0-28 % of Driver 2's cars at
 * the same spot) -> 9 / 17 / 3 / 11 contact episodes in 400-403 against 2 / 4 / 0 / 1 in REDRIVER2 (#351).
 *
 * Driver 2's own mechanism: a replay = the pad streams + PlaybackCamera + the PingBuffer (replays.c LoadReplayFromBuffer;
 * civ_ai.c PingInCivCar takes GetPingInfo's car id / cookie while IsPingInfoAvailable, cutrecorder.c CutRec_StorePingInfo
 * records them), and the traffic then re-runs deterministically (civ_ai.c CivControl / cop_ai.c ControlCops, Random2 from
 * InitGameVariables' srand(0x1234)). The attract files hold no pings (all 0xFFFF): Driver 2 re-runs the traffic from the seed
 * round the player it simulates. Our cities run Driver 1's physics, so the same re-run cannot happen here (C129 = civ_ai.c's
 * rules on Driver 1's car physics); C309's rule applies: record what Driver 2 did once and replay it.
 *
 * The recording: REDRIVER2 (private trace build, devtest/infra355/r2, R2FORCE) plays ATTRACT.40N with its player car set after
 * every GlobalTimeStep to C665's demo-car state (offline devtest/infra355/tools/traj355.c = c665_build's loop: u2_carsim over
 * the pad stream + k_c665_pert; positions equal our in-game trajectory to the unit), so Driver 2's own civ / cop AI plays round
 * the path OUR demo car drives (REDRIVER2's unforced replay leaves that path at its first traffic contact). REDRIVER2's traffic is
 * not the PS1's (its civ_ai.c carries REDRIVER2's own '[A]' lane / yield / parking changes; reverting the visible ones moved 400's
 * first contact only from f360 to f366), so the PS1 path, driven against the PS1's traffic, still ran into 4 / 12 / 7 / 13 of
 * REDRIVER2's civ cars (+ 1 / 4 / 0 cop rams = Driver 2's pursuit AI). 'Clear path' (BEYOND Driver 2, flagged): the civ cars
 * that touch the demo car are never pinged in (R2BAN = slot@frame of each such ping-in; the car is pinged out again in its
 * ping-in frame with civ_ai.c PingOutCar; Driver 2 refills the slot with its own next ping-in, Random2 depends on CameraCnt
 * only), repeated until no civ car touches the demo car; pursuing cops are kept. The final R2DEMO trace -> make_tracks.py ->
 * assets/c309/attract40N.c837.trk (C309TRK1, same layout).
 *
 * Playback (this file): car 0 stays C665's (pose, camera records, music); every other recorded slot is a C309 puppet (c309_make /
 * c309_pose / C328's lights, damage, lit + siren pursuit cops) before and after Driver 1's physics; C129 phase 3 off and Driver
 * 1's picker empty while it plays (driver_chicago.c c129_mode, c309_pick_entry); C665 COPS' own chase is not made (the recorded
 * cop_ai.c pursuers are in the track); Driver 2's chase music at the first recorded pursuer (cop_ai.c CopControl1 ->
 * FunkUpDaBGMTunez(1)). Without the .c837 track file the C665 path plays as before.
 * Host-only (M8 list): the track file + puppet writes (PS1 path: C309's - the track on the disc, delta-packed, streamed like a
 * replay; the writes by a guest routine at the same two hook points). */
static int c837_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C837_LOG"); v = e && *e == '1'; } return v; }
static struct { int live, music, made, freed, maxn, contacts; } s_c837;
static int c837_live(void) { return c665_live() && s_c837.live; }
static void c837_begin(int d) {
    memset(&s_c837, 0, sizeof s_c837);
    s_c837.live = c837_on() && s_c837_trk[d & 3];
    if (s_c837.live) { fprintf(stdout, "driver.chicago: C837 demo %d: Driver 2's recorded traffic (forced-path REDRIVER2 track)\n", 400 + d); fflush(stdout); }
}
/* every recorded non-player car of track frame i -> its puppet (c309_apply's traffic part) */
static void c837_frame(int i, int post) {
    if (!c837_live() || s_c665.built <= 0) return;
    C309Trk* t = &s_c309_trk[s_c309_run];
    if (i < 1) i = 1;
    const uint8_t* f = c309_frame_ptr(t, i);
    int nc = f[26], n = 0, pursuit = 0;
    uint8_t seen[24] = { 0 };
    if (!s_c309_yset) { s_c309_yoff = s_c665.k; s_c309_yset = 1; }   /* K = C665's car height offset (c363_demo_yoff per model) */
    for (int c = 0; c < nc; c++) {
        const uint8_t* q = f + C309_FRM_B + C309_CAR_B * c;
        int slot = q[0];
        if (slot >= 24 || q[1] == 1) continue;               /* the player = C665's car 0 */
        seen[slot] = 1; n++;
        int k = s_c309_map[slot];
        if (k && (psx_mod_read_byte(U2_REC(k - 1) + 1u) == 0 || psx_mod_read_byte(U2_REC(k - 1)) + 1 != k)) {
            u2kp_keep(k);                                     /* a Driver 1 far ping-out is undone (cutscene rule) */
            if (psx_mod_read_byte(U2_REC(k - 1) + 1u) == 0 || psx_mod_read_byte(U2_REC(k - 1)) + 1 != k) { k = 0; s_c837.freed++; }
        }
        if (!k) {
            static const int8_t type_of[4] = { 1, 2, 3, 0 };   /* resident slot -> car type (missions 400..403: residentModels 1 2 3 0 10) */
            int model = q[2] < 4 ? u2_resident_of(type_of[q[2]]) : 5;
            int pal = (model >= 1 && model <= 4) ? (q[3] < 5 ? 1 + q[3] : 5) : 0;
            k = c309_make(model, pal);
            s_c309_map[slot] = (int8_t)k;
            if (!k) continue;
            s_c837.made++;
            if (c837_log()) fprintf(stdout, "driver.chicago: C837 f%d slot %d (ct %d, D2 model %d, palette %d) -> car %d model %d\n", i, slot, q[1], q[2], q[3], k, model);
        }
        s_c3_mode[k - 1] = 3;                                 /* never adopted by C129 */
        if (post) c328b_post_shift((uint32_t)k, q);
        c309_pose((uint32_t)k, q);
        uint32_t rec = U2_REC(k - 1);
        int cop = q[1] == 3 && psx_mod_read_byte(rec + 0x10u) == 1u;   /* a pursuing cop (cop_ai.c) = Driver 1's lit cop state 9 + siren */
        pursuit |= q[1] == 3;
        if (c328b_on()) { psx_mod_write_byte(rec + 1u, (uint8_t)(cop ? 9u : 1u)); psx_mod_write_byte(U2_CAR(k) + 0x12Eu, (uint8_t)(cop ? 1u : 0u)); }
        if (!post && !c328b_on()) c328_still((uint32_t)k);
        if (c328_on()) {                                      /* Driver 2's lights (track fx) -> Driver 1's AI light fields (C328 (e)) */
            int fx = c309_i16(q + 64);
            psx_mod_write_byte(rec + 0x15u, (uint8_t)(fx & 1));
            uint8_t fl = (uint8_t)(psx_mod_read_byte(rec + 0x17u) & ~0x31u);
            if (fx & 2) fl |= 0x10u; else if (fx & 4) fl |= 0x20u;
            if (c328c_on()) {
                uint8_t st = psx_mod_read_byte(rec + 1u);
                if (st == 1u || st == 10u) psx_mod_write_byte(rec + 1u, (fx & 16) ? 10u : 1u);
                fl = (uint8_t)((fl & ~0x40u) | ((fx & 16) ? 0x40u : 0u));
            }
            psx_mod_write_byte(rec + 0x17u, fl);
        }
    }
    for (int s = 0; s < 24; s++)
        if (s_c309_map[s] && !seen[s]) { c309_free(s_c309_map[s]); s_c309_map[s] = 0; }
    if (n > s_c837.maxn) s_c837.maxn = n;
    if (post && pursuit && !s_c837.music) {                   /* cop_ai.c CopControl1: FunkUpDaBGMTunez(1) at the pursuit start */
        s_c837.music = i;
        if (u2_music_on() && s_have_music) u2_music_chase(1, "C837 demo pursuit");
    }
    if (post && c837_log() && (i % 150) == 1) {
        fprintf(stdout, "driver.chicago: C837 f%d puppets %d (made %d, re-made %d) pool %d\n", i, n, s_c837.made, s_c837.freed, (int)psx_mod_read_word(U2_POOL_USED));
        fflush(stdout);
    }
}
static void c837_end(void) {
    if (!s_c837.live) return;
    fprintf(stdout, "driver.chicago: C837 demo %d: %d puppets made, %d re-made after a Driver 1 ping-out, max %d at once, pursuit music %d\n",
            400 + s_c665.demo, s_c837.made, s_c837.freed, s_c837.maxn, s_c837.music);
    fflush(stdout);
    s_c837.live = 0;
}

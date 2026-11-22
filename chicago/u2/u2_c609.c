/* C609 / C612 (Infrastructure #198, 21.11., user probe 56 F21 / F26). Included by u2_plugin.c; two hook lines in driver_chicago.c
 * (cam_vblank, c172_map_vblank).
 *
 * C609 ('after getting into the Havana secret car the camera position is wrong for every car afterwards', snapshot 184844: a
 * Cadillac (model 3, colBox z 465 = a regular car) behind the camera words 978 / -183 = the Mini's): C204 keeps the camera
 * words of the car Tanner leaves (b.cam_h / cam_d / cam_cur) and puts them back when he gets into the next car; C163
 * (cam_vblank) rewrites the chase words only while they hold Driver 1's init pair (1600 / -300) or the pair it wrote last.
 * The Mini's pair came back after C163 had written another one (on foot / the own car) -> neither test held -> the next car
 * kept the Mini's camera for good. Driver 2 (camera.c PlaceCameraFollowCar) computes the distance from the CURRENT car's
 * cosmetics every frame; nothing is remembered but the camera view (lastCarCameraView). CHI_C609=1 (runtime, default OFF):
 * C163 also rewrites a pair it wrote earlier (the last 8 distinct pairs, host list) = the per-car camera follows the car.
 *
 * C612 ('after Show Map and back the car's camera POV changed', snapshot 200740: Rio M31, the bus taken, camera 1441 / -270 =
 * a regular car's, specials words 0x800933AC..C0 all 0): the full-screen map stops the game frames, so the in-level hooks
 * (MapHeight / FindSurface / LOD) stop beating; after 31 vblanks specials_vblank took the level as gone ('C296 specials reset
 * in a level: beat gap 31', user log) and cleared the special's words (its box / camera size, 0x800933B0 = colBox z) and
 * slot: the taken bus (special, model 5) lost its box -> C163 framed a regular car; the special is not rebuilt in the level.
 * Driver 2 pauses its world under the map (nothing unloaded). CHI_C612=1 (runtime, default OFF): while the map screen is open
 * (0x800967E8) in a level that was running when it opened, the in-level heartbeat is kept (LVL_BEAT each vblank) - the map
 * is part of the level, as the pause menu (whose frozen world keeps beating). PS1 (M8): host-only bookkeeping (C163 / C84 /
 * specials are host-side). */
static int c609_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C609"); v = e && *e == '1'; } return v; }
static int c612_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C612"); v = e && *e == '1'; } return v; }
static int32_t s_c609_pair[8][2]; static int s_c609_n;
static void c609_note(int32_t d, int32_t h) {                 /* cam_vblank wrote (d, h) */
    if (!c609_on()) return;
    for (int i = 0; i < s_c609_n; i++) if (s_c609_pair[i][0] == d && s_c609_pair[i][1] == h) return;
    if (s_c609_n == 8) { memmove(s_c609_pair[0], s_c609_pair[1], sizeof s_c609_pair[0] * 7u); s_c609_n = 7; }
    s_c609_pair[s_c609_n][0] = d; s_c609_pair[s_c609_n][1] = h; s_c609_n++;
}
static int c609_known(int32_t d, int32_t h) {                 /* (cd, ch) is a pair C163 wrote for some car */
    if (!c609_on()) return 0;
    for (int i = 0; i < s_c609_n; i++) if (s_c609_pair[i][0] == d && s_c609_pair[i][1] == h) return 1;
    return 0;
}
static void c612_map_beat(int open) {                         /* c172_map_vblank: the map screen keeps the level alive */
    static int was;
    if (!c612_on()) return;
    if (open && s_lvl_seen && s_vbl_n - s_lvl_beat <= LVL_BEAT_MAX) {
        if (!was) fprintf(stdout, "driver.chicago: C612 map screen open: the level stays running (heartbeat kept)\n");
        s_lvl_beat = s_vbl_n;
    }
    was = open;
}

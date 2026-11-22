/* C358 (Infrastructure #116, 11.11.; included by driver_chicago.c before c360): the replay / director chase camera framed
 * for the car being followed, like the live chase camera (user probe 48: 'in demos and replays the camera focuses the wrong
 * height of the cars'). CHI_C358 (default ON since #116's window 11.11., =0 off).
 * Live play: C163 (cam_vblank) scales Driver 1's chase words (height 0x8008A1E0 = -300 above the physics origin, distance
 * 0x80096A64 / 0x80096A60 = 1600) by Driver 2's per-car distance ratio (2 box.z + box.y + 327) / (reference civilian), so a bus /
 * truck / Mini is framed like Driver 1's car (Driver 2: camera.c PlaceCameraFollowCar, carheight = colBox.vy x -3 + 85,
 * maxCameraDist = colBox.vz x 2 + colBox.vy + 248 - the replay cameras in Driver 2 run the same code with the same car).
 * In a replay Driver 1's auto director (DoAutoDirect 0x8005B784: height -(rand & 0xFF) - 100, distance (rand & 0x7E7) + 1000)
 * and the recorded camera cuts (FUN_80058DE0) write Driver 1's raw values; C163 leaves them alone, so a replay of a big or
 * small Driver 2 car was framed for a Driver 1-size car (bus: camera in the roof, car below the picture; Mini: car tiny).
 * Here: at the game loop's VSync (after the frame's camera cut, before the next frame places the camera), a NEW chase value
 * pair (a jump > 16 from the last pair = a cut, not the director's +-16 edit steps or the end zoom's +-8) is scaled by the same
 * ratio (c163_scale: regular-size cars x1 = Driver 1 exactly). Not in the attract demos (Driver 1's own cars / C309's puppeted
 * Driver 2 cameras) and not while the director edits the chase camera (0x80096DA8). Rendering only (the camera never reaches
 * the physics: c190 exact). Host-only (M8: the same scale in the camera-cut code from a per-car word, C163's M8 row). */
static int c358_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C358"); v = !(e && *e == '0'); }   /* default ON since #116's window */ return v; }
static int32_t s_c358_h = 0x7FFFFFFF, s_c358_d = 0x7FFFFFFF;
static void c358_replay_vsync(void) {
    if (!c358_on() || psx_mod_read_byte(0x80096899u) != 1u || psx_mod_read_word(0x80096844u) != 0u) { s_c358_h = s_c358_d = 0x7FFFFFFF; return; }
    if (!((chicago_active() && d2_city() >= 0) || d1pack_now()) || s_car_box_n != 12u) return;
    uint32_t c = psx_mod_read_word(0x8009683Cu) & 3u;
    int32_t by = s_car_box[3 * c + 1], bz = s_car_box[3 * c + 2];
    if (by <= 0 || bz <= 0) return;
    int32_t den = 2 * C163_REF_Z + C163_REF_Y + 327, num = c509_num(by, bz, den);   /* C509 (#173): C163's height term too */
    int32_t h = (int32_t)psx_mod_read_word(0x8008A1E0u), d = (int32_t)psx_mod_read_word(0x80096A64u), cur = (int32_t)psx_mod_read_word(0x80096A60u);
    if (psx_mod_read_word(0x80096DA8u) != 0u) { s_c358_h = h; s_c358_d = d; return; }   /* the director edits it: the user's values */
    if (s_c358_h != 0x7FFFFFFF && abs(h - s_c358_h) <= 16 && abs(d - s_c358_d) <= 16) { s_c358_h = h; s_c358_d = d; return; }
    if (h == c478_fit(c163_scale(-300, num, den)) && d == c478_fit(c163_scale(1600, num, den)) && (h != -300 || d != 1600)) { s_c358_h = h; s_c358_d = d; return; }   /* C163's own init pair (C478: x 1000 / 1110 in a D2 city) */
    int32_t h2 = c478_fit(c163_scale(h, num, den)), d2 = c478_fit(c163_scale(d, num, den)), c2 = c478_fit(c163_scale(cur, num, den));   /* C478 (#173, CHI_C478=1): replay cuts too */
    if (h2 > -40) h2 = -40;
    if (d2 < 600) d2 = 600;
    if (d2 > 4000) d2 = 4000;
    if (c2 < 600) c2 = 600;
    if (c2 > 4000) c2 = 4000;
    if (h2 != h) psx_mod_write_word(0x8008A1E0u, (uint32_t)h2);
    if (d2 != d) psx_mod_write_word(0x80096A64u, (uint32_t)d2);
    if (c2 != cur) psx_mod_write_word(0x80096A60u, (uint32_t)c2);
    static int lg;
    if ((h2 != h || d2 != d) && lg++ < 12) {
        fprintf(stdout, "driver.chicago: C358 replay chase camera cut: height %d -> %d, distance %d -> %d (car ratio %d / %d)\n",
                (int)h, (int)h2, (int)d, (int)d2, (int)num, (int)den);
        fflush(stdout);
    }
    s_c358_h = h2; s_c358_d = d2;
}

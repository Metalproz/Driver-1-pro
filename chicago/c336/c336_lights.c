/* C336 (Infrastructure #103, 11.11.; included by driver_chicago.c): Driver 2's traffic-light cycle in the Driver 2 cities
 * (CHI_C336, default ON since #103's window 11.11., =0 off). Driver 1 runs one global cycle (FUN_80021C10 every frame: NS 0x80097054 / WE 0x80097050 step
 * 1 red -> 2 red + amber -> 3 green -> 4 amber, 300 frames in 1 / 3, 100 in 2 / 4, timer 0x80097058); its AI, the player's
 * red-light check and the glows (helper 0x80053764: 3 green, 4 amber, 1 / 2 red) read those two words, and C129 maps them to
 * Driver 2's phases for its cars. Driver 2 (civ_ai.c TrafficLightCycle, SetUpTrafficLightPhase every frame) runs a 512-frame
 * cycle from the level start (frameStart = CameraCnt at InitCivCars): exit 0 = red for 256 frames, then green 150, amber 50,
 * red 56; exit 1 = the same shifted by 256. Here, while a Driver 2 city runs, the two words are written every frame from
 * Driver 2's rule on Driver 1's frame counter (0x800970D8, + the C309 demo shift; NS = Driver 2's phase 0, WE = phase 1:
 * NOTES C129 lights) as Driver 1 values (3 green -> 3, 2 amber -> 4, 1 red -> 1) and the timer is held high so Driver 1's own
 * step never fires. Driver 1 cities and classic: untouched. PS1-native: the same rule as a guest replacement of FUN_80021C10
 * (M8 host-only: the runtime write). */
static int c336_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C336"); v = !(e && *e == '0'); } return v; }
static int32_t c309_bridge_shift(void);
static int c336_cycle(int exit, uint32_t t) {          /* civ_ai.c TrafficLightCycle */
    int c = (int)(t & 511u);
    if (exit == 0) { if (c < 256) return 1; c -= 256; }
    else if (c > 255) return 1;
    if (c < 150) return 3;
    if (c >= 200) return 1;
    return 2;
}
static void c336_frame(void) {
    if (!c336_on() || d2_city() < 0) return;
    uint32_t t = psx_mod_read_word(0x800970D8u) + (uint32_t)c309_bridge_shift();
    static const uint8_t d1[4] = { 1, 1, 4, 3 };
    psx_mod_write_word(0x80097054u, d1[c336_cycle(0, t)]);
    psx_mod_write_word(0x80097050u, d1[c336_cycle(1, t)]);
    psx_mod_write_word(0x80097058u, 1000u);
}

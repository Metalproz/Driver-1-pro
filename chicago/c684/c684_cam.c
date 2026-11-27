/* C684 / C685 (Infrastructure #238, 26.11., user probe 61). Included by driver_chicago.c right after chicago/c627/c627_cheats.c
 * (before the Cheats screen code and cam_vblank). Both runtime, default OFF.
 *
 * C684 ('after switching from a van to a smaller car the camera keeps the van's distance / height', snapshot 20261126-200544 +
 * its log): LA (a Driver 1 map) with the Chicago Tradesman pack as the own car (d1pack_now), Tanner took a Driver 1 traffic car.
 * C204 puts the LEFT car's camera words back when he gets into the next car (b.cam_h / cam_d / cam_cur); C163 (cam_vblank) then
 * re-frames only for (a) a taken car in a DRIVER 2 city (ok == 2, the taken model's CBXT box) or (b) the own car's box: in a
 * Driver 1 map a taken car fell into (b) = the own van's pair 2215 / -414 stayed on the regular car. Same for a C637 ALL BUSES
 * bus taken in a Driver 1 map (CBXT 1..4 = the bus box, ignored there), and nothing ever put Driver 1's own pair back once the
 * per-car pair was not wanted any more (ok == 0: a Driver 1 car). Driver 2 (camera.c PlaceCameraFollowCar) computes the
 * distance / height from the CURRENT car's colBox every frame. CHI_C684=1: (1) a taken car is framed by its own model in every
 * map (its CBXT / special box when it has one, else = a Driver 1 car = Driver 1's 1600 / -300, eye 500); (2) when no per-car pair
 * is wanted, a pair C163 wrote (last / C609 list) goes back to Driver 1's (GIANT's x 1.5 when the own car is giant). Entering a car
 * on foot, C637's bus models, GIANT / MINIS and the car select all go through the same per-vblank choice.
 *
 * C685 WIDE VIEW (new cheat; BEYOND DRIVER 2): the chase camera further out, scaled to every car (the per-car pair x f, both
 * distance and height: similar triangles around the pivot keep Driver 1's 25-degree framing, every car simply smaller on
 * screen, so a Mini, a sedan, a van and a bus get the same 'wide' look). CHI_C685=1 = the menu row (needs the C662 layout) + the
 * camera; the cheat word = SPD2 0x800933CC bit 0x1000 (in exe c88's high-score OR like every SPD2 cheat). Live play only: not in
 * replays (the director / recorded cuts frame those, C358) and not in attract demos. The camera never reaches the physics (C358
 * note), so replays stay exact without a header bit (the header word has none left). Factor: CHI_C685_D / CHI_C685_H (permille,
 * default 1400 / 1400, user 26.11.); the 4000 distance cap becomes 6000 while it is on. The in-car / bumper eye is unchanged.
 * PS1 path (M8): host-only like C163 (the init site would read the per-car pair + the factor from a guest word). */
#define C6_WIDE 0x1000u
static int c684_on(void) { static int v = -1; return c5_sw("CHI_C684", &v); }
static int c685_on(void) { static int v = -1; return c5_sw("CHI_C685", &v) && c662_on(); }
static int32_t c685_fd(void) { static int v = -1; if (v < 0) { v = c5_env("CHI_C685_D", 1400); if (v < 1000) v = 1000; if (v > 2500) v = 2500; } return v; }
static int32_t c685_fh(void) { static int v = -1; if (v < 0) { v = c5_env("CHI_C685_H", 1400); if (v < 1000) v = 1000; if (v > 2500) v = 2500; } return v; }
/* WIDE VIEW in effect now: the row exists, the bit is set, a live game (no replay, no attract demo) */
static int c685_wide_now(void) {
    if (!c685_on() || c5_demo() || !psx_mod_game_started()) return 0;
    if (psx_mod_read_byte(0x80096899u) == 1u) return 0;       /* replay */
    static int force = -1;                                     /* test aid CHI_C685_FORCE=1: on without the menu (gates) */
    if (force < 0) force = c5_env("CHI_C685_FORCE", 0) != 0;
    return force || (psx_mod_read_word(C5_SPD2) & C6_WIDE) != 0u;
}
static int32_t c685_scale(int32_t v, int32_t f) { return (int32_t)(((int64_t)v * f + (v < 0 ? -500 : 500)) / 1000); }

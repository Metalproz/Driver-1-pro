/* C231 (Infrastructure #385, 23.12., user probe 43: 'the screen shakes with some cars', Rio's yellow car). Included by driver_chicago.c
 * before d2sf_entry.
 * Cause: the chase camera FUN_8003CFE8 (= Driver 2's PlaceCameraFollowCar, camera.c:485-500) compares the car's origin with the ground
 * under the camera + 100: below that the camera height stays put and the PITCH follows the car's height (25 + half the difference), so
 * every 1-2 unit bounce of the suspension turns the whole picture. Every car rests at 103 or higher except Rio's 1964 Ford
 * Thunderbird (Driver 2 model 1): 97, on a flat road always at the limit.
 * Fix (CHI_C231=1, runtime, default OFF): the limit is C231_LIM instead of 100 while the player drives that car. The function has just
 * stored 'camera base - ground - 100' in its scratch word 0x800973C4 when it calls MapHeight the second time (ra 0x8003D230) and reads
 * it back after the third call; the word is moved there, every frame anew. No code word is patched (no interpreter page), nothing is
 * kept between frames (rewind / state load / replay / car change need nothing). The car is known by its wheel row in guest RAM (row 0 =
 * the player's own car, row m = a taken car of model m): other cars, Tanner on foot and the x 1.11 twin (Driver 1 maps, rest 108) never
 * match. Car, physics and models untouched. M8 (PS1): the immediate of 'addiu v1,v1,-100' at 0x8003D220, set when the car is loaded. */
#define C231_LIM 70
static void c231_cam(struct CPUState* cpu) {
    static int v = -1;
    if (cpu->gpr[31] != 0x8003D230u) return;
    if (v < 0) { const char* e = getenv("CHI_C231"); v = e && *e == '1'; }
    int on = v, ab = c231_ab();                               /* test aid: switch changed during a run */
    if (ab >= 0) on = ab;
    if (!on || (cpu->gpr[4] & 0x1FFFFFFFu) != 0x0009B0A4u + 0xC8u || chi_c204_u2_foot()) return;   /* car 0 only (the function's pointers are 0x0009....) */
    int m = chi_c204_player_model();
    if (m < 0 || m > 7) return;
    static const int16_t w[12] = { 168, -97, 259, 169, -97, -239, -169, -97, 259, -170, -97, -239 };   /* d2_rio_m01's wheel points */
    uint32_t r = 0x800A0E20u + 100u * (uint32_t)m + 64u;
    for (uint32_t i = 0; i < 12u; i++) if ((int16_t)psx_mod_read_half(r + 8u * (i / 3u) + 2u * (i % 3u)) != w[i]) return;
    psx_mod_write_word(0x800973C4u, psx_mod_read_word(0x800973C4u) + (uint32_t)(100 - C231_LIM));
}

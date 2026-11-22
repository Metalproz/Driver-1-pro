/* C611 / C613 (Infrastructure #198, 21.11., user probe 56 F25 / F27: 'your car is wrecked' and 'well done you got him' overlap
 * when entering the car (Havana M19, snapshot 200221); 'You wrecked your vehicle!' over a second text after losing a mission
 * (Rio M31 bus, snapshots 200957 / 201013)). Included by u2_plugin.c.
 *
 * Cause: two mission HUDs. The second text is Driver 1's OWN: FUN_8006B4AC (Driver 1's mission HUD, argument = its mission
 * block 0x800C6F04) sets block +0x114 = 1 and prints its message table entry 0x15 (0x8008BD5C + 16 x 0x15 = 0x8008BEAC ->
 * 'You`ve wrecked your car!') centred at y 84 whenever block +0x104 is 0xFF0 / 0x7FFF (the player's car wrecked) - the same
 * place where C315 draws the Driver 2 mission message (Driver 1's mission-message look, y 84). M19: Tanner gets into
 * Jericho's car, which the rams left at full damage -> Driver 1's wreck text + the core's 'Well done you got him.' (Driver 2:
 * gGotInStolenCar, no death message); M31: the core's 'You wrecked your vehicle.' + Driver 1's 'You`ve wrecked your car!'.
 * Driver 2 (mdraw.c DrawMission) shows ONE message: message_string[0] of the mission core.
 * Fix (CHI_C611=1, runtime, default OFF): while a Driver 2 mission runs, Driver 1's own failure texts of that HUD (entries
 * 0x14 'Lose the tail!', 0x15 'You`ve wrecked your car!', 0x16 'You lost your target!', 0x24 'Slow down': both text pointers)
 * are 0 = FUN_8006B4AC's 'no text' path (iVar4 == 0 && next == 0 -> return); put back as soon as no Driver 2 mission runs
 * (menus, Take a Ride, Driver 1 missions, classic: never written there - the words are only restored when they are 0).
 * Driver 1's own end of the game (its wreck sequence -> the core's wrecked_by_engine) is unchanged: the core's Driver 2 message
 * is the one that shows. PS1 (M8): four data words (a guest write; PS1 build: the same writes from the mission code). */
static int c611_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C611"); v = e && *e == '1'; } return v; }
#define C611_TAB 0x8008BD5Cu                                   /* Driver 1's HUD message table: 16 B entries {text, text2, 0, flags} */
static const struct { uint32_t idx, text; } s_c611_ent[] = { { 0x14u, 0x00011000u }, { 0x15u, 0x00010FE4u }, { 0x16u, 0x00010FCCu }, { 0x24u, 0x00010FACu } };
static uint32_t s_c611_orig[4][2];
static void c611_sync(int in_mission) {
    if (!c611_on()) return;
    for (int i = 0; i < 4; i++) {
        uint32_t a = C611_TAB + 16u * s_c611_ent[i].idx, w0 = psx_mod_read_word(a), w1 = psx_mod_read_word(a + 4u);
        if (in_mission) {
            if (w0 || w1) {
                s_c611_orig[i][0] = w0; s_c611_orig[i][1] = w1;
                psx_mod_write_word(a, 0); psx_mod_write_word(a + 4u, 0);
                if (u2_log() && i == 1) fprintf(stdout, "driver.chicago: U2 C611 Driver 1's own HUD failure texts off (Driver 2 mission: one message)\n");
            }
        } else if (!w0 && !w1) {                               /* (only ever 0 by C611: the exe's own words) */
            uint32_t t0 = s_c611_orig[i][0] ? s_c611_orig[i][0] : s_c611_ent[i].text, t1 = s_c611_orig[i][1] ? s_c611_orig[i][1] : s_c611_ent[i].text;
            psx_mod_write_word(a, t0); psx_mod_write_word(a + 4u, t1);
        }
    }
}

/* C838 (Infrastructure #354, 09.12.; user 09.12. answer 1 "Driver 2's real start cars"; replaces the C124 decision of 30.10.):
 * #included by driver_chicago.c after c833_paint.c (uses s_cars, s_cars_n, c560_on, s_c833_own).
 * Driver 2 starts Take a Drive in the city's MISSIONS.BLK car: REDRIVER2 glaunch.c GAME_TAKEADRIVE -> mission 50 + 2 x city + night,
 * mission.c LoadMission: player car = MissionHeader->playerCarModel (1 in all four cities), palette = playerCarColour (Chicago 5 =
 * dark grey, Havana 0); the frontend car select starts on carNumLookup[city][0] = 1 (FEmain.c, wantedCar). Chicago = the
 * Oldsmobile 442, Havana = the Kingsway. Our Chicago / Havana own car (player choice 0 = level slot 5) is Driver 2's model 12, the
 * secret car (pause.c 'make our current car the secret car'; cityprofile d1_from_d2 {5: 12}, C124). Las Vegas / Rio already start
 * in model 1 (their own car, d1_from_d2 {5: 1}).
 * CHI_C838=1 (runtime, default OFF; needs C560's one car list): the Chicago / Havana group's TOP row - the row the car list opens on
 * (C560 / C213) = the start car - is Driver 2's model 1 (its car pack, as every listed car); the secret car (C560's 0x80 own row)
 * stays in the list at its index place and still loads the level's own car (c560_pick). The start row counts as the city's own car
 * for the paint: C833 gives it Driver 2's Take a Drive paint (Chicago v5 dark grey, Havana v0), C834's never-shown traffic paint is
 * not applied to it (Strategy 09.12.: the city's own / start car keeps D2's paint). Level data unchanged.
 * PS1 (M8): the list order and the pick are host plugin state like C157 / C560 (a FRONTEND table on a PS1 build). */
static int c838_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C838"); v = e && *e == '1'; } return v; }
/* the start car's row (Driver 2 model 1) of a Chicago / Havana group [first, first + n), else -1 */
static int c838_top(int game, int city, int first, int n) {
    if (!c838_on() || !c560_on() || game != 2 || city < 0 || city > 1) return -1;
    for (int i = first; i < first + n && i < s_cars_n; i++)
        if (s_cars[i].game == 2u && (int)s_cars[i].city == city && s_cars[i].model == 1u && !(s_cars[i].flags & 0xA0u)) return i;
    return -1;
}
/* on the car's cross (after c833_own): the picked row is a C838 start car -> it is the city's own car for C833 / C834 */
static void c838_own(int raw, int idx, int mis) {
    if (mis || idx < 0 || idx != raw || raw >= s_cars_n) return;
    if (c838_top(s_cars[raw].game, s_cars[raw].city, raw, 1) != raw) return;
    s_c833_own = raw;
    fprintf(stdout, "driver.chicago: C838 start car row %d '%s' (Driver 2's Take a Drive car, own-car paint)\n", raw, s_cars[raw].name);
    fflush(stdout);
}

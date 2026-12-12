#include "../c604/c604_sort.c"         /* C604 / C607 (#201): runtime words of the two exe groups (default off) */
#include "../c804/c804_pvs.c"          /* C804 (#325): PVS decoder negative-cell guard (CHI_C804, default off) */
/* C603 (Infrastructure #201, user probe 56 F14: 'Havana tunnel: destroying cones doesn't give the knock-off animation when
 * driving over them'). Driver 1's MoveSmashable FUN_80042BD0 keeps a smashed object flying only while its y (cell object +4,
 * y down) is < 50 ('slti v0, v0, 0x32' at 0x80042C08) = 50 under Driver 1's flat street level 0. Driver 2's own
 * MoveSmashable_object (REDRIVER2 debris.c) tests 'dam->cop.pos.vy < 50 - MainPlayer.pos[1]' = 50 under the PLAYER's level.
 * In the Driver 2 cities the ground is not at 0: in Havana's Morro tunnel (y down ~ +2700) every smashed cone is already
 * 'below 50' -> MoveSmashable clears it in the first frame (sparks / debris, the cone vanishes, no flight). CHI_C603=1
 * (runtime, default OFF): in a Driver 2 city (0x8009788C = 1) the immediate of that slti follows Driver 2's rule with the
 * player's ground level (car 0's wheel contact height +0x8C, y up; = Driver 2's pos[1] at rest): 50 - ground (clamped to
 * the signed 16-bit range); within +-100 of 0 the word stays Driver 1's own 0x32 (flat streets: Driver 1 exactly). Driver 1
 * cities: Driver 1's word, never touched. Host-only code word (M8 list: an exe group = lw the wheel height + sub in a cave). */
static void c603_frame(void) {
    c604_frame();                                     /* C604 / C607 (#201, default off) */
    c804_frame();                                     /* C804 (#325, default off) */
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C603"); on = e && *e == '1'; }
    if (!on) return;
    const uint32_t A = 0x80042C08u, D1W = 0x28420032u;   /* slti v0, v0, 0x32 */
    uint32_t cur = psx_mod_read_word(A);
    if ((cur & 0xFFFF0000u) != 0x28420000u) return;       /* not the slti v0, v0 (someone else's patch): leave it */
    uint32_t want = D1W;
    if (psx_mod_read_word(0x8009788Cu) == 1u) {
        int32_t g = (int32_t)psx_mod_read_word(0x8009B0A4u + 0x8Cu);   /* car 0 wheel 0 contact height (y up) */
        if (g > 100 || g < -100) {
            int32_t lim = 50 - g;
            if (lim > 32767) lim = 32767;
            if (lim < -32768) lim = -32768;
            want = 0x28420000u | ((uint32_t)lim & 0xFFFFu);
        }
    }
    if (cur != want) {
        static int logs = 0;
        psx_mod_write_code_word(A, want);
        if (logs < 8) { logs++; fprintf(stdout, "driver.chicago: C603 smash flight limit %d (Driver 1: 50)\n", (int)(int16_t)(want & 0xFFFFu)); }
    }
}

/* C231 (#385) test aid CHI_C231_LOG=<file> (never for probes): one line per physics step of the player's car, at StepOneCar's first
 * body point: frame, car x y z, velocity, angular velocity, camera x y z pitch yaw distance (as the last frame left them), ground
 * under the camera, m[1][1]; then the body points' lift and vertical impulse of this step. */
static void c231_log(struct CPUState* cpu, int body) {
    static int on = -1; static FILE* f; static int st; static int32_t y0, vy0; static char b[400]; static int k;
    if (on < 0) { const char* e = getenv("CHI_C231_LOG"); f = e && *e ? fopen(e, "w") : NULL; on = f != NULL; }
    if (!on) return;
    uint32_t sp = cpu->gpr[29], c = 0x8009B0A4u;
    if (body) {
        if (st) return;                                  /* first body point of this step: the state the last camera saw */
        st = 1; y0 = fr32(c + 0xCCu); vy0 = fr32(sp + 0x54u);
        k = snprintf(b, sizeof b, "%u %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d", (unsigned)psx_mod_read_word(0x800970D8u),
            (int)fr32(c + 0x18u), (int)y0, (int)fr32(c + 0x20u), (int)fr32(c + 0x40u), (int)fr32(c + 0x44u), (int)fr32(c + 0x48u),
            (int)fr32(c + 0x4Cu), (int)fr32(c + 0x50u), (int)fr32(c + 0x54u),
            (int)fr32(0x8008A8F0u), (int)fr32(0x8008A8F4u), (int)fr32(0x8008A8F8u), (int)(int16_t)psx_mod_read_half(0x80096C48u),
            (int)(int16_t)psx_mod_read_half(0x80096C4Au), (int)fr32(0x80096A60u), (int)fr32(0x800973BCu), (int)(int16_t)psx_mod_read_half(c + 0xCu));
    } else {
        if (!st) return;                                 /* first wheel after the body loop: lift + impulse of the body strikes */
        st = 0;
        fprintf(f, "%s %d %d\n", b, (int)(fr32(c + 0xCCu) - y0), (int)(fr32(sp + 0x54u) - vy0));
        static int nl; if (++nl % 30 == 0) fflush(f);
    }
}
static void c231_trace(struct CPUState* cpu, uint32_t address) {
    uint32_t ra = cpu->gpr[31];
    if (address != FINDSURF_FN || (ra != 0x8001D938u && ra != 0x8001E488u) || !psx_mod_game_started() || !c421_is_player(cpu)) return;
    c231_log(cpu, ra == 0x8001D938u);
}
/* test aid CHI_C231_AB=<file>: its first character 0 / 1 = CHI_C231 off / on from now (re-read every camera frame); -1 = not used */
static int c231_ab(void) {
    static const char* p = (const char*)1; static int last = -1;
    if (p == (const char*)1) p = getenv("CHI_C231_AB");
    if (!p || !*p) return -1;
    FILE* f = fopen(p, "r"); if (!f) return last < 0 ? 0 : last;
    int c = fgetc(f); fclose(f);
    if ((c == '0' || c == '1') && c - '0' != last) { last = c - '0'; fprintf(stdout, "driver.chicago: C231AB f%u %d\n", (unsigned)psx_mod_read_word(0x800970D8u), last); }
    return last < 0 ? 0 : last;
}

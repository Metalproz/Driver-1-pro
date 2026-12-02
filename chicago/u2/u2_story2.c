/* ==== #114 (C351 / C355): Driver 2's end-of-mission menus and its story ladder with the story FMVs ===================
 * #included by u2_plugin.c (after the C288 story section). Everything behind runtime switches, default OFF:
 *   CHI_U2_C351=1  the story's end menus (pause.c MissionCompleteItems / MissionFailedItems in Driver 1's menu engine) and
 *                  the story ladder (glaunch.c State_MissionLadder): Continue goes on to the next mission in story order,
 *                  any city / day-night level, without the frontend in between (as Driver 2: loading screen, mission).
 *   CHI_U2_FMV=1   (needs C351) Driver 2's own story FMVs at the ladder's places (glaunch.c MissionLadder DML_FMV steps,
 *                  the recap on a loaded game, the credits after the last mission), played by Driver 2's own FMV.EXE
 *                  (fmvplay.c PlayRender: Exec with RENDER_ARGS) from the player's Driver 2 disc image.
 *
 * Driver 2 (REDRIVER2):
 *   - pause.c MissionCompleteItems (PSX): Save Game, Continue, Film Director, Quick Replay, Save Replay, Restart (Are you
 *     sure?), Exit (Are you sure?) under 'Mission Complete' (EN_GAME.LTXT 29); MissionFailedItems: Film Director, Quick
 *     Replay, Save Replay, Retry Mission (Are you sure?), Exit (Are you sure?) under 'Mission Failed'.
 *   - main.c MENU_QUIT_NEXTMISSION -> glaunch.c State_MissionLadder: up to 4 FMV steps are queued into one RENDER_ARGS and
 *     played by PlayRender (FMV.EXE at 0x800FF800, Exec(0x800FF810, 1, args)), then the next DML_MISSION launches;
 *     DML_RECAP steps are markers only; DML_CREDITS plays render 28 with credits and returns to the frontend.
 *     A loaded game (newgame 0) first plays the recap (render 97 for chapters <= 11, else 98) cut at RecapFrameLength.
 *   - fmvplay.c PlayRender: args->screenx / screeny = the NTSC draw mode's frame (0, 0 on the USA disc), subtitle =
 *     gSubtitles (0 in the USA exe's image: CHI_U2_FMVSUB=1 turns Driver 2's SBN subtitles on).
 * Driver 1 (ghq / disassembly, NOTES '#114'):
 *   - the end-of-game menu FUN_8006C964 picks its element list / row table by game mode; Take a Ride (0x17, the Driver 2
 *     story's mode) = 'Game Over' (rows 0x8008C7F4, elements 0x8008C784, 6 rows; 0x80096F00 = 1: 0x8008C8C4 / 0x8008C854).
 *     Elements: 16 B (x, y, font byte (1 = centred), label, colour r g b), the list ends at label 0; rows: 16 B (highlight,
 *     leave, confirm, bytes left / right / up / down). The confirm handlers set done (gp+0x794) and the return (gp+0x7A0):
 *     Continue 0x8006BE3C (-1: the level loop ends), Film Director 0x8006C078 / Quick Replay 0x8006C12C (3), Save Replay
 *     0x8006C1E4, Save Game 0x8006C2BC (MCARD.BIN 0x800E7508(4, 0x800868DC, 0x1E00)), Exit 0x8006BF24 (Are You Sure?
 *     0x8008D064 / 0x8008D024, return 2 = quit), Restart = the in-game Play Again path 0x8006BEC4 (Are You Sure?, return 1).
 *   - the dispatcher FUN_80024754 case 0x17 (Take a Ride) runs the level loop FUN_80024F1C at 0x800247FC and then
 *     ReInitFrontend; D1's own ladder runs missions / movies the same way (case 5 / case 8: GetSp, PlayMovie, SetSp,
 *     0x80074158(0), FUN_8006D56C re-init).
 * Ours: while a Driver 2 story run is armed / running, 0x800247FC calls the ladder stub instead of the level loop. The stub
 * (guest code, interpreted) lives in Driver 1's ladder choice-screen function FUN_8006EEC4 (262 words, called only by Driver
 * 1's own ladder FUN_8006EB74, which never runs in a Take a Ride game; refscan: 1 jal + 1 coincidental data word), written
 * while the run is armed and Driver 1's words restored as soon as it is not. The stub asks the plugin (REQ) between levels
 * and does what it answers (CMD): 1 = the next mission (the dispatcher's own resets, then the level loop), 2 = an FMV batch
 * (PlayMovie's sequence with FMV.EXE + RENDER_ARGS, then Driver 1's movie re-init), 3 = done (back to the frontend).
 * The end menus: FUN_8006C964's 'Game Over' table words point at our tables while a story mission has ended.
 * Host-only (M8 list): the code words written at runtime (PS1: the same stub in the built exe / FRONTEND), the plugin's
 * answers, FMV.EXE written into RAM by the host (PS1: CdReadFile after Driver 2's own 'insert disc' prompt) and the disc
 * image swap (PS1: the player swaps the disc, as in Driver 2). */

static int s2_c351_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_C351"); v = !(e && *e == '0'); } return v; }
static int s2_fmv_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_FMV"); v = !(e && *e == '0'); } return v && s2_c351_on(); }
/* MCARD.BIN's init 0x800EC280(a0): Driver 1's in-game Save Game passes 1 (keep the game's draw / display env and font); in
 * our port its card dialogs then draw their text with a font page that is not in VRAM in a level (no text, the dialogs
 * looked stuck; Driver 1's own in-game Save Replay shows the same): 0 = the frontend's init (draw / display env, the card
 * screen's font + CLUT, as the Undercover screen's Load uses), Driver 1's own tail (0x8006C3B0: 0x8003A068 + 0x80033AF8)
 * puts the game's back. CHI_U2_MCINIT=1 = Driver 1's in-game way (test). */
static int s2_mcinit(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_MCINIT"); v = e && *e ? atoi(e) : 0; } return v; }
static int s2_fmvsub(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_FMVSUB"); v = e && *e == '1'; } return v; }

/* ---- glaunch.c MissionLadder (flags 1 FMV, 2 mission, 4 credits, 6 recap; recap chapter; data; disc) ---------------- */
static const uint8_t s2_ladder[][4] = {
    {1,0,1,0},{1,0,2,0},{2,0,1,0},{2,1,2,0},{2,1,3,0},{1,1,3,0},{1,1,4,0},{2,1,4,0},{1,2,5,0},{2,2,5,0},{1,3,6,0},{2,3,6,0},
    {1,4,7,0},{2,5,7,0},{6,5,0,0},{2,5,9,0},{1,5,8,0},{1,5,9,0},{2,6,10,0},{1,6,10,0},{1,6,11,0},{2,7,11,0},{6,7,0,0},
    {2,7,13,0},{2,7,14,0},{1,7,12,0},{2,8,15,0},{2,8,16,0},{1,8,13,0},{2,9,17,0},{2,9,18,0},{1,9,14,0},{2,10,19,0},
    {1,10,15,0},{2,11,20,0},{1,12,16,1},{1,12,17,1},{2,13,21,1},{2,13,22,1},{2,13,23,1},{2,13,24,1},{1,13,18,1},{2,14,25,1},
    {2,14,26,1},{1,14,19,1},{2,15,27,1},{2,15,28,1},{2,15,29,1},{2,15,30,1},{1,15,20,1},{1,15,21,1},{2,16,31,1},{2,16,32,1},
    {2,16,33,1},{2,16,34,1},{1,16,22,1},{2,17,35,1},{6,17,0,1},{2,17,37,1},{1,17,23,1},{2,18,38,1},{2,18,39,1},{1,18,24,1},
    {2,19,40,1},{1,19,25,1},{1,19,26,1},{1,19,27,1},{4,19,28,1} };
#define S2_NLADDER ((int)(sizeof s2_ladder / sizeof s2_ladder[0]))
static const uint16_t s2_recap_len[19] = { 515, 764, 962, 1174, 1389, 1558, 1748, 1806, 2048, 2253, 2458, 1072, 1360,
                                           1507, 1659, 2413, 2583, 2761, 2998 };
static int s2_ladder_of(int mission) {                  /* the ladder step of a mission, -1 = none */
    for (int i = 0; i < S2_NLADDER; i++) if (s2_ladder[i][0] == 2 && s2_ladder[i][2] == mission) return i;
    return -1;
}

/* ---- MIPS words ------------------------------------------------------------------------------------------------- */
enum { RZ = 0, RAT = 1, RV0 = 2, RV1 = 3, RA0 = 4, RA1 = 5, RA2 = 6, RT0 = 8, RT1 = 9, RS0 = 16, RS1 = 17, RGP = 28, RSP = 29, RRA = 31 };
#define MI_I(op, rs, rt, imm) (((uint32_t)(op) << 26) | ((uint32_t)(rs) << 21) | ((uint32_t)(rt) << 16) | ((uint32_t)(imm) & 0xFFFFu))
#define MI_ADDIU(rt, rs, imm) MI_I(9, rs, rt, imm)
#define MI_LUI(rt, imm)       MI_I(15, 0, rt, imm)
#define MI_ORI(rt, rs, imm)   MI_I(13, rs, rt, imm)
#define MI_LW(rt, off, b)     MI_I(35, b, rt, off)
#define MI_SW(rt, off, b)     MI_I(43, b, rt, off)
#define MI_SB(rt, off, b)     MI_I(40, b, rt, off)
#define MI_JAL(a)             (0x0C000000u | (((uint32_t)(a) >> 2) & 0x03FFFFFFu))
#define MI_J(a)               (0x08000000u | (((uint32_t)(a) >> 2) & 0x03FFFFFFu))
#define MI_JR(rs)             (((uint32_t)(rs) << 21) | 8u)
#define MI_MOVE(rd, rs)       (((uint32_t)(rs) << 21) | ((uint32_t)(rd) << 11) | 0x21u)
#define MI_NOP                0u
#define S2_HI(a) ((((uint32_t)(a)) + 0x8000u) >> 16)
#define S2_LO(a) ((uint32_t)(a) & 0xFFFFu)

/* a tiny assembler: words + branch fixups to labels */
typedef struct { uint32_t w[262]; int n; int lab[32]; int fix_at[64]; int fix_lab[64]; int nfix; } S2Asm;
static void a_(S2Asm* a, uint32_t w) { if (a->n < 262) a->w[a->n++] = w; }
static void a_label(S2Asm* a, int l) { a->lab[l] = a->n; }
static void a_br(S2Asm* a, int op, int rs, int rt, int l) {   /* beq 4 / bne 5 to label l (+ the caller's delay slot) */
    a->fix_at[a->nfix] = a->n; a->fix_lab[a->nfix++] = l; a_(a, MI_I(op, rs, rt, 0));
}
static void a_done(S2Asm* a) {
    for (int i = 0; i < a->nfix; i++) {
        int off = a->lab[a->fix_lab[i]] - (a->fix_at[i] + 1);
        a->w[a->fix_at[i]] |= (uint32_t)off & 0xFFFFu;
    }
}

/* ---- guest places ---------------------------------------------------------------------------------------------- */
#define S2_CODE       0x8006EEC4u          /* Driver 1's FUN_8006EEC4 (ladder choice screens), 262 words */
#define S2_CODE_WORDS 262
static uint32_t s2_cb;                     /* control block (mod memory, 64 bytes; the code region is all code) */
#define S2_CB         s2_cb
#define CB_REQ   0x00u   /* stub -> plugin: 1 = what next (a level ended / the run starts), 3 = an FMV batch returned */
#define CB_CMD   0x04u   /* plugin -> stub: 1 = mission, 2 = FMV batch, 3 = done, 4 = go on after the FMV */
#define CB_SP    0x08u   /* GetSp before Exec */
#define CB_CTL   0x0Cu   /* our Continue handler: 1 */
#define CB_ARGS  0x10u   /* RENDER_ARGS (20 bytes) */
#define CB_NASK  0x28u   /* asks (test hooks) */
#define CB_STEP  0x2Cu   /* last answered command | ladder pos << 8 (test hooks) */
#define CB_LREQ  0x30u   /* the Load stub: 1 = the card load returned */
#define CB_LANS  0x34u   /* plugin: 1 = a Driver 2 story save (armed), 2 = not one */
#define S2_HOOK       0x800247FCu          /* dispatcher case 0x17: jal 0x80024F1C (the level loop) */
#define S2_HOOK_ORIG  0x0C0093C7u
static const uint32_t s2_code_sig[4] = { 0x27BDFFB0u, 0xAFB50044u, 0x0080A821u, 0xAFBF004Cu };   /* FUN_8006EEC4's first words */
static uint32_t s2_code_orig[S2_CODE_WORDS];
static int s2_have_orig;
static S2Asm s2_asm;
static uint32_t s2_h_cont, s2_h_save, s2_h_restart, s2_h_load;   /* KSEG0 addresses of the handlers inside the region */
static int s2_uc_load;          /* the Undercover screen's 'Load Saved Game (Driver 2)' row is highlighted (C351: the card load) */

static void s2_build_code(void) {
    S2Asm* a = &s2_asm;
    memset(a, 0, sizeof *a);
    enum { L_ASK, L_WAIT, L_MISSION, L_MOVIE, L_MW, L_DONE };
    const uint32_t cb = S2_CB;
#define CBREG(r) a_(a, MI_LUI(r, S2_HI(cb))); a_(a, MI_ADDIU(r, r, S2_LO(cb)))
    /* LADDER (entered by the dispatcher's jal at 0x800247FC; returns like the level loop) */
    a_(a, MI_ADDIU(RSP, RSP, -0x20)); a_(a, MI_SW(RRA, 0x1C, RSP)); a_(a, MI_SW(RS0, 0x18, RSP));
    a_label(a, L_ASK);
    CBREG(RS0);
    a_(a, MI_ADDIU(RT0, RZ, 1)); a_(a, MI_SW(RZ, CB_CMD, RS0)); a_(a, MI_SW(RT0, CB_REQ, RS0));
    a_label(a, L_WAIT);                                   /* VSync(0) until the plugin answers (its vblank) */
    a_(a, MI_JAL(0x80079B00u)); a_(a, MI_MOVE(RA0, RZ));
    CBREG(RS0);
    a_(a, MI_LW(RT0, CB_CMD, RS0)); a_(a, MI_NOP);
    a_br(a, 4, RT0, RZ, L_WAIT); a_(a, MI_NOP);
    a_(a, MI_SW(RZ, CB_REQ, RS0));
    a_(a, MI_ADDIU(RT1, RZ, 1)); a_br(a, 4, RT0, RT1, L_MISSION); a_(a, MI_NOP);
    a_(a, MI_ADDIU(RT1, RZ, 2)); a_br(a, 4, RT0, RT1, L_MOVIE); a_(a, MI_NOP);
    a_label(a, L_DONE);
    a_(a, MI_LW(RRA, 0x1C, RSP)); a_(a, MI_LW(RS0, 0x18, RSP)); a_(a, MI_JR(RRA)); a_(a, MI_ADDIU(RSP, RSP, 0x20));
    /* MISSION: the dispatcher's own start (FUN_80024754 0x8002476C..0x800247C8, case 0x17), then the level loop */
    a_label(a, L_MISSION);
    a_(a, MI_JAL(0x800741F0u)); a_(a, MI_MOVE(RA0, RZ));
    a_(a, MI_JAL(0x80079B00u)); a_(a, MI_MOVE(RA0, RZ));
    a_(a, MI_SW(RZ, 0x58, RGP)); a_(a, MI_SW(RZ, 0xD4, RGP));            /* gInFrontend = 0, 0x80096844 = 0 */
    a_(a, MI_JAL(0x8004E170u)); a_(a, MI_NOP);
    a_(a, MI_JAL(0x8004E348u)); a_(a, MI_NOP);
    a_(a, MI_JAL(0x8006F4D8u)); a_(a, MI_NOP);
    a_(a, MI_MOVE(RA0, RZ)); a_(a, MI_MOVE(RA1, RZ)); a_(a, MI_JAL(0x800796F0u)); a_(a, MI_MOVE(RA2, RZ));   /* SsSetSerialVol(0, 0, 0) */
    a_(a, MI_JAL(0x8006F6E8u)); a_(a, MI_NOP);
    a_(a, MI_ADDIU(RV0, RZ, 1)); a_(a, MI_SB(RV0, 0x4C, RGP));           /* 0x800967BC = 1: the loading screen + full load */
    a_(a, MI_ADDIU(RV0, RZ, 5)); a_(a, MI_LUI(RAT, 9)); a_(a, MI_SW(RV0, 0x6F80, RAT));
    a_(a, MI_SB(RZ, 0x129, RGP)); a_(a, MI_SB(RZ, 0x128, RGP));          /* case 0x17 */
    a_(a, MI_JAL(0x80024F1Cu)); a_(a, MI_NOP);
    a_(a, MI_J(S2_CODE + 4u * (uint32_t)a->lab[L_ASK])); a_(a, MI_NOP);
    /* MOVIE: PlayMovie 0x8006D610 without its Loadfile (the plugin wrote FMV.EXE at 0x800FF800), as the dispatcher's case 8 */
    a_label(a, L_MOVIE);
    a_(a, MI_JAL(0x80079AE0u)); a_(a, MI_NOP);                           /* GetSp */
    CBREG(RS0); a_(a, MI_SW(RV0, CB_SP, RS0));
    a_(a, MI_JAL(0x8004E170u)); a_(a, MI_NOP);
    a_(a, MI_JAL(0x8004E348u)); a_(a, MI_NOP);
    a_(a, MI_JAL(0x8007EBF8u)); a_(a, MI_NOP);
    a_(a, MI_JAL(0x8007EC78u)); a_(a, MI_NOP);
    a_(a, MI_JAL(0x8007EBE8u)); a_(a, MI_NOP);                           /* FlushCache */
    a_(a, MI_JAL(0x8007EB34u)); a_(a, MI_NOP);
    CBREG(RA2); a_(a, MI_ADDIU(RA2, RA2, CB_ARGS));
    a_(a, MI_LUI(RA0, 0x800F)); a_(a, MI_ORI(RA0, RA0, 0xF810));
    a_(a, MI_JAL(0x8007EB24u)); a_(a, MI_ADDIU(RA1, RZ, 1));            /* Exec(0x800FF810, 1, args) */
    CBREG(RS0);
    a_(a, MI_LW(RA0, CB_SP, RS0)); a_(a, MI_NOP);
    a_(a, MI_JAL(0x80079AF0u)); a_(a, MI_NOP);                          /* SetSp */
    CBREG(RS0);
    a_(a, MI_ADDIU(RT0, RZ, 3)); a_(a, MI_SW(RZ, CB_CMD, RS0)); a_(a, MI_SW(RT0, CB_REQ, RS0));
    a_label(a, L_MW);                                     /* spin (Driver 1's VSync callback is not back yet): the plugin
                                                           * mounts Driver 1's disc again before any Driver 1 file read */
    a_(a, MI_LW(RT0, CB_CMD, RS0)); a_(a, MI_NOP);
    a_br(a, 4, RT0, RZ, L_MW); a_(a, MI_NOP);
    a_(a, MI_SW(RZ, CB_REQ, RS0));
    a_(a, MI_JAL(0x80074158u)); a_(a, MI_MOVE(RA0, RZ));
    a_(a, MI_JAL(0x8006D56Cu)); a_(a, MI_NOP);                          /* Driver 1's movie re-init (CdInit, sound, mladder) */
    a_(a, MI_J(S2_CODE + 4u * (uint32_t)a->lab[L_ASK])); a_(a, MI_NOP);
    /* Continue (MissionCompleteItems MENU_QUIT_NEXTMISSION): Driver 1's Continue 0x8006BE3C + CTL = 1 */
    s2_h_cont = S2_CODE + 4u * (uint32_t)a->n;
    a_(a, MI_ADDIU(RV0, RZ, 1)); a_(a, MI_SW(RV0, 0x794, RGP));
    a_(a, MI_LUI(RAT, S2_HI(cb + CB_CTL))); a_(a, MI_SW(RV0, S2_LO(cb + CB_CTL), RAT));
    a_(a, MI_LW(RV0, 0x798, RGP)); a_(a, MI_LUI(RAT, 9)); a_(a, MI_JR(RRA)); a_(a, MI_SW(RZ, 0x687C, RAT));
    /* Restart / Retry Mission (YesNoRestartHeader): Driver 1's in-game Restart 'Are You Sure?' path (0x8006BEC4, return 1) */
    s2_h_restart = S2_CODE + 4u * (uint32_t)a->n;
    a_(a, MI_ADDIU(RSP, RSP, -0x18)); a_(a, MI_SW(RRA, 0x14, RSP)); a_(a, MI_SW(RS0, 0x10, RSP));
    a_(a, MI_ADDIU(RS0, RZ, 1)); a_(a, MI_J(0x8006BEC4u)); a_(a, MI_LUI(RA0, 9));
    /* Save Game (MissionCompleteItems, PSX): Driver 1's Save Game 0x8006C2BC with the Driver 2 story buffer */
    s2_h_save = S2_CODE + 4u * (uint32_t)a->n;
    a_(a, MI_ADDIU(RSP, RSP, -0x20)); a_(a, MI_SW(RRA, 0x1C, RSP)); a_(a, MI_SW(RS0, 0x18, RSP));
    a_(a, MI_JAL(0x80074158u)); a_(a, MI_MOVE(RA0, RZ));
    a_(a, MI_JAL(0x80033AF8u)); a_(a, MI_NOP);
    a_(a, MI_JAL(0x800513D4u)); a_(a, MI_NOP);
    a_(a, MI_JAL(0x800513D4u)); a_(a, MI_NOP);
    a_(a, MI_JAL(0x800741F0u)); a_(a, MI_MOVE(RA0, RZ));
    a_(a, MI_LUI(RA0, 1)); a_(a, MI_ADDIU(RA0, RA0, 0x15E8));          /* "MCARD.BIN" */
    a_(a, MI_LUI(RA1, 0xE)); a_(a, MI_JAL(0x80050E28u)); a_(a, MI_ORI(RA1, RA1, 0x6600));
    a_(a, MI_JAL(0x800EC280u)); a_(a, MI_ADDIU(RA0, RZ, s2_mcinit()));   /* (C351 test: 1 = Driver 1 in-game, 0 = frontend init) */
    /* the card screen's draw buffers = Driver 1's own pair 0x800BDFA4 / +0x80, prim pointers reset (Save Replay 0x8006C238..;
     * Driver 1's Save Game takes the CURRENT pair, which in a Driver 2 city is not that pair: its card screen drew no text) */
    a_(a, MI_LUI(RA2, 0xC)); a_(a, MI_ADDIU(RS0, RA2, -0x205C));
    a_(a, MI_LW(RV0, 8, RS0)); a_(a, MI_LW(RV1, 0x88, RS0));
    a_(a, MI_LUI(RAT, 9)); a_(a, MI_SW(RS0, 0x7530, RAT));
    a_(a, MI_ADDIU(RT0, RS0, 0x80)); a_(a, MI_LUI(RAT, 9)); a_(a, MI_SW(RT0, 0x7524, RAT));
    a_(a, MI_SW(RV0, 0, RS0)); a_(a, MI_SW(RV1, 0x80, RS0)); a_(a, MI_ADDIU(RA0, RZ, 4));
    s2_asm.lab[31] = a->n;                                /* (the buffer address words, filled when the buffer exists) */
    a_(a, MI_LUI(RA1, 0)); a_(a, MI_ADDIU(RA1, RA1, 0));
    a_(a, MI_JAL(0x800E7508u)); a_(a, MI_ADDIU(RA2, RZ, 0x1E00));
    a_(a, MI_J(0x8006C3B0u)); a_(a, MI_NOP);             /* Driver 1's own tail: draw buffers, redraw, return the cursor */
    /* Load Saved Game (Driver 2) (Undercover screen row confirm, FRONTEND context): Driver 1's Load Saved Game 0x801C6F40
     * (MCARD.BIN 0x800E7508(0, 0x800A083C, 0x1E00) into Driver 1's load buffer), then the plugin looks for the Driver 2 story
     * block in what was loaded (CB_LREQ / CB_LANS): a Driver 2 save -> the story's game start (MISSION 0x7C, CITY 3, Take a
     * Ride's game 0x17, the dispatcher = the ladder at the saved place); anything else -> back to the list (no Driver 1 game
     * is started from this row; Driver 1's load flag 0x800967F0 cleared) */
    enum { L_LW = 10, L_LGO = 11, L_LEPI = 12 };
    s2_h_load = S2_CODE + 4u * (uint32_t)a->n;
    a_(a, MI_ADDIU(RSP, RSP, -0x18)); a_(a, MI_SW(RRA, 0x14, RSP)); a_(a, MI_SW(RS0, 0x10, RSP));
    a_(a, MI_MOVE(RA0, RZ)); a_(a, MI_LUI(RA1, 0x1D)); a_(a, MI_LW(RA1, -0x1618, RA1));            /* our list (UC_PL) */
    a_(a, MI_JAL(0x801C2114u)); a_(a, MI_MOVE(RA2, RZ));                                           /* wipe out */
    a_(a, MI_JAL(0x800EC280u)); a_(a, MI_MOVE(RA0, RZ));
    a_(a, MI_LUI(RA0, 0x1C)); a_(a, MI_ADDIU(RA0, RA0, 0x70C)); a_(a, MI_LUI(RA1, 0x1C)); a_(a, MI_ADDIU(RA1, RA1, 0x720));
    a_(a, MI_ADDIU(RA2, RZ, 1)); a_(a, MI_JAL(0x800E6D60u)); a_(a, MI_ADDIU(7, RZ, -2));
    a_(a, MI_JAL(0x8006F6E8u)); a_(a, MI_NOP);
    a_(a, MI_MOVE(RA0, RZ)); a_(a, MI_LUI(RA1, 0xA)); a_(a, MI_ADDIU(RA1, RA1, 0x83C));
    a_(a, MI_JAL(0x800E7508u)); a_(a, MI_ADDIU(RA2, RZ, 0x1E00));
    a_(a, MI_JAL(0x80074158u)); a_(a, MI_MOVE(RA0, RZ));
    CBREG(RS0); a_(a, MI_ADDIU(RT0, RZ, 1)); a_(a, MI_SW(RZ, CB_LANS, RS0)); a_(a, MI_SW(RT0, CB_LREQ, RS0));
    a_label(a, L_LW);
    a_(a, MI_JAL(0x80079B00u)); a_(a, MI_MOVE(RA0, RZ));
    CBREG(RS0); a_(a, MI_LW(RT0, CB_LANS, RS0)); a_(a, MI_NOP);
    a_br(a, 4, RT0, RZ, L_LW); a_(a, MI_NOP);
    a_(a, MI_SW(RZ, CB_LREQ, RS0));
    a_(a, MI_LUI(RAT, 9)); a_(a, MI_SW(RZ, 0x67F0, RAT));                                         /* Driver 1's 'loaded' flag */
    a_(a, MI_ADDIU(RT1, RZ, 1)); a_br(a, 4, RT0, RT1, L_LGO); a_(a, MI_NOP);
    /* not a Driver 2 save / nothing loaded: Driver 1's redraw (0x801C6FBC..), the list again, wipe in, stay in the menu */
    a_(a, MI_JAL(0x801C2DACu)); a_(a, MI_ADDIU(RA0, RZ, 0x280));
    a_(a, MI_JAL(0x801C2F78u)); a_(a, MI_NOP);
    a_(a, MI_JAL(0x801C1B4Cu)); a_(a, MI_NOP);
    a_(a, MI_LUI(RS0, 0xC)); a_(a, MI_ADDIU(RS0, RS0, -0x205C));
    a_(a, MI_LW(RA0, 4, RS0)); a_(a, MI_JAL(0x8007457Cu)); a_(a, MI_ADDIU(RA1, RZ, 0x1080));
    a_(a, MI_LW(RA0, 0x84, RS0)); a_(a, MI_JAL(0x8007457Cu)); a_(a, MI_ADDIU(RA1, RZ, 0x1080));
    a_(a, MI_JAL(0x80074158u)); a_(a, MI_ADDIU(RA0, RZ, 1));
    a_(a, MI_LUI(RA0, 0x1D)); a_(a, MI_LW(RA0, -0x1614, RA0));                                    /* our row table (UC_PT) */
    a_(a, MI_LUI(RV0, 0x1D)); a_(a, MI_LW(RA2, -0x15C8, RV0));                                    /* the cursor 0x801CEA38 */
    a_(a, MI_JAL(0x801C2644u)); a_(a, MI_ADDIU(RA1, RZ, 5));
    a_(a, MI_MOVE(RA0, RZ)); a_(a, MI_LUI(RA1, 0x1D)); a_(a, MI_LW(RA1, -0x1618, RA1));
    a_(a, MI_JAL(0x801C2114u)); a_(a, MI_ADDIU(RA2, RZ, 1));                                       /* wipe in */
    a_(a, MI_J(S2_CODE + 0u)); a_(a, MI_MOVE(RV0, RZ));                                            /* (patched: -> L_LEPI) */
    int j_epi = a->n - 2;
    a_label(a, L_LGO);                                    /* Driver 1's game start (0x801C703C..), Driver 2's story mode */
    a_(a, MI_JAL(0x800741F0u)); a_(a, MI_MOVE(RA0, RZ));
    a_(a, MI_JAL(0x80079B00u)); a_(a, MI_MOVE(RA0, RZ));
    a_(a, MI_JAL(0x801C11E4u)); a_(a, MI_NOP);
    a_(a, MI_LUI(RV1, 9)); a_(a, MI_ADDIU(RV0, RZ, 0x7C)); a_(a, MI_SW(RV0, 0x6808, RV1));
    a_(a, MI_ADDIU(RV0, RZ, 3)); a_(a, MI_SW(RV0, 0x6834, RV1)); a_(a, MI_ADDIU(RV0, RZ, 0x17)); a_(a, MI_SW(RV0, 0x67F4, RV1));
    a_(a, MI_MOVE(RA0, RZ)); a_(a, MI_LUI(RA1, 0x1D)); a_(a, MI_LW(RA1, -0x1618, RA1));
    a_(a, MI_JAL(0x801C2114u)); a_(a, MI_MOVE(RA2, RZ));                                           /* wipe out */
    a_(a, MI_JAL(0x80074158u)); a_(a, MI_MOVE(RA0, RZ));
    a_(a, MI_JAL(0x80024754u)); a_(a, MI_NOP);                                                     /* GameStart */
    a_(a, MI_ADDIU(RV0, RZ, 1));
    a_label(a, L_LEPI);
    a->w[j_epi] = MI_J(S2_CODE + 4u * (uint32_t)a->lab[L_LEPI]);
    a_(a, MI_LW(RRA, 0x14, RSP)); a_(a, MI_LW(RS0, 0x10, RSP)); a_(a, MI_JR(RRA)); a_(a, MI_ADDIU(RSP, RSP, 0x18));
#undef CBREG
    a_done(a);
}

/* ---- the end menus (mod memory: element lists, row tables, two strings, the save buffer) ------------------------ */
#define S2_NOPH 0x0006BD58u      /* highlight (nothing) */
#define S2_LEAVE 0x0006BD60u     /* leave: the row white again */
static uint32_t s2_mem, s2_el_ok, s2_rows_ok, s2_el_fail, s2_rows_fail, s2_str, s2_savebuf;
enum { S2_STR_COMPLETE = 0, S2_STR_RETRY = 32 };
static void s2_put_el(uint32_t at, int x, int y, uint32_t label, uint32_t col) {
    psx_mod_write_word(at, ((uint32_t)(uint16_t)y << 16) | (uint16_t)x);
    psx_mod_write_word(at + 4u, label ? 1u : 0u);
    psx_mod_write_word(at + 8u, label);
    psx_mod_write_word(at + 12u, col);
}
static void s2_put_row(uint32_t at, uint32_t hl, uint32_t lv, uint32_t cf, int self, int up, int down) {
    psx_mod_write_word(at, hl); psx_mod_write_word(at + 4u, lv); psx_mod_write_word(at + 8u, cf);
    psx_mod_write_word(at + 12u, (uint32_t)self | ((uint32_t)self << 8) | ((uint32_t)up << 16) | ((uint32_t)down << 24));
}
static int s2_tables(void) {
    if (s2_mem) return 1;
    s2_mem = psx_mod_alloc_guest_memory(0x400u + 0x1E00u, 16u);
    if (!s2_mem) return 0;
    s2_cb = s2_mem + 0x3C0u;
    s2_el_ok = s2_mem; s2_rows_ok = s2_mem + 0x90u; s2_el_fail = s2_mem + 0x110u; s2_rows_fail = s2_mem + 0x180u;
    s2_str = s2_mem + 0x200u; s2_savebuf = s2_mem + 0x400u;
    static const char* str[2] = { "Mission Complete", "Retry Mission" };
    for (int k = 0; k < 2; k++)
        for (int i = 0; i <= (int)strlen(str[k]); i++) psx_mod_write_byte(s2_str + 32u * (uint32_t)k + (uint32_t)i, (uint8_t)str[k][i]);
    return 1;
}
/* Driver 1's labels (exe strings, KUSEG as its own tables) */
#define D1S_SAVEGAME 0x00011578u
#define D1S_CONTINUE 0x00011464u
#define D1S_FILMDIR  0x0001151Cu
#define D1S_QUICKREP 0x0001150Cu
#define D1S_SAVEREP  0x00011554u
#define D1S_RESTART  0x00096F30u
#define D1S_EXIT     0x00096F38u
#define D1S_FAILED   0x00011594u
static void s2_fill_tables(void) {
    const uint32_t hdr = 0xFF40FFFFu, white = 0xFFFFFFFFu;   /* Driver 1's colours (header yellow, rows white) */
    /* Mission Complete (pause.c MissionCompleteItems, PSX order) */
    const uint32_t ok_lab[7] = { D1S_SAVEGAME, D1S_CONTINUE, D1S_FILMDIR, D1S_QUICKREP, D1S_SAVEREP, D1S_RESTART, D1S_EXIT };
    const uint32_t ok_cf[7] = { s2_h_save & 0x1FFFFFFFu, s2_h_cont & 0x1FFFFFFFu, 0x0006C078u, 0x0006C12Cu, 0x0006C1E4u,
                                s2_h_restart & 0x1FFFFFFFu, 0x0006BF24u };
    s2_put_el(s2_el_ok, 240, 98, s2_str + S2_STR_COMPLETE, hdr);
    s2_put_row(s2_rows_ok, 0x0006C4ACu, 0x0006C4B4u, 0x0006C4A4u, 1, 1, 1);
    for (int i = 0; i < 7; i++) {
        s2_put_el(s2_el_ok + 16u * (uint32_t)(i + 1), 0, 113 + 15 * i, ok_lab[i], white);
        s2_put_row(s2_rows_ok + 16u * (uint32_t)(i + 1), S2_NOPH, S2_LEAVE, ok_cf[i], i + 1, i == 0 ? 7 : i, i == 6 ? 1 : i + 2);
    }
    s2_put_el(s2_el_ok + 16u * 8u, -1, -1, 0, white);
    /* Mission Failed (MissionFailedItems: Film Director, Quick Replay, Save Replay, Retry Mission, Exit) */
    const uint32_t f_lab[5] = { D1S_FILMDIR, D1S_QUICKREP, D1S_SAVEREP, s2_str + S2_STR_RETRY, D1S_EXIT };
    const uint32_t f_cf[5] = { 0x0006C078u, 0x0006C12Cu, 0x0006C1E4u, s2_h_restart & 0x1FFFFFFFu, 0x0006BF24u };
    s2_put_el(s2_el_fail, 240, 98, D1S_FAILED, hdr);
    s2_put_row(s2_rows_fail, 0x0006C4ACu, 0x0006C4B4u, 0x0006C4A4u, 1, 1, 1);
    for (int i = 0; i < 5; i++) {
        s2_put_el(s2_el_fail + 16u * (uint32_t)(i + 1), 0, 113 + 15 * i, f_lab[i], white);
        s2_put_row(s2_rows_fail + 16u * (uint32_t)(i + 1), S2_NOPH, S2_LEAVE, f_cf[i], i + 1, i == 0 ? 5 : i, i == 4 ? 1 : i + 2);
    }
    s2_put_el(s2_el_fail + 16u * 6u, -1, -1, 0, white);
}

/* ---- code word management (only Driver 1's word or ours is ever replaced) --------------------------------------- */
static int s2_code_in;          /* 1 = the stub region + hook word are ours */
static void s2_code_install(void) {
    if (!s2_tables()) return;
    if (!s2_asm.n) s2_build_code();
    if (!s2_have_orig) {
        for (int i = 0; i < 4; i++) if (psx_mod_read_word(S2_CODE + 4u * (uint32_t)i) != s2_code_sig[i]) return;   /* not Driver 1's */
        for (int i = 0; i < S2_CODE_WORDS; i++) s2_code_orig[i] = psx_mod_read_word(S2_CODE + 4u * (uint32_t)i);
        s2_have_orig = 1;
    }
    if (!s2_tables()) return;
    uint32_t sb = s2_savebuf;                              /* the save buffer's address into the Save Game handler */
    s2_asm.w[s2_asm.lab[31]] = MI_LUI(RA1, S2_HI(sb)); s2_asm.w[s2_asm.lab[31] + 1] = MI_ADDIU(RA1, RA1, S2_LO(sb));
    if (s2_asm.n > S2_CODE_WORDS - 1) { fprintf(stdout, "driver.chicago: U2 C351 ERROR: stub %d words overlaps its control block\n", s2_asm.n); return; }
    int changed = 0;
    for (int i = 0; i < s2_asm.n; i++) {
        uint32_t a = S2_CODE + 4u * (uint32_t)i;
        if (psx_mod_read_word(a) != s2_asm.w[i]) { psx_mod_write_code_word(a, s2_asm.w[i]); changed = 1; }
    }
    uint32_t hk = MI_JAL(S2_CODE), w = psx_mod_read_word(S2_HOOK);
    if (w == S2_HOOK_ORIG) { psx_mod_write_code_word(S2_HOOK, hk); changed = 1; }
    if (changed) { s2_fill_tables(); if (u2_log()) fprintf(stdout, "driver.chicago: U2 C351 story ladder in place (stub %d words, handlers %08x %08x %08x)\n",
                                                           s2_asm.n, (unsigned)s2_h_cont, (unsigned)s2_h_save, (unsigned)s2_h_restart); }
    s2_code_in = 1;
}
static void s2_code_remove(void) {
    if (psx_mod_read_word(S2_HOOK) == MI_JAL(S2_CODE)) psx_mod_write_code_word(S2_HOOK, S2_HOOK_ORIG);
    if (s2_have_orig && s2_asm.n) {
        int any = 0;
        for (int i = 0; i < S2_CODE_WORDS; i++) {
            uint32_t a = S2_CODE + 4u * (uint32_t)i;
            if (psx_mod_read_word(a) != s2_code_orig[i]) { psx_mod_write_code_word(a, s2_code_orig[i]); any = 1; }
        }
        if (any && u2_log()) fprintf(stdout, "driver.chicago: U2 C351 Driver 1's ladder words back\n");
    }
    s2_code_in = 0;
}

/* FUN_8006C964's 'Game Over' selection words (Take a Ride): ours while a story mission's end menu is due */
static const uint32_t s2_mp_addr[9] = { 0x8006D274u, 0x8006D27Cu, 0x8006D280u, 0x8006D294u, 0x8006D298u, 0x8006D2D8u, 0x8006D2DCu,
                                        0x8006D2F0u, 0x8006D2F4u };
static const uint32_t s2_mp_orig[9] = { 0x24130006u, 0x3C020009u, 0x2442C8C4u, 0x3C020009u, 0x2442C854u, 0x3C020009u, 0x2442C7F4u,
                                        0x3C020009u, 0x2442C784u };
static int s2_menu_kind;        /* 0 none, 1 complete, 2 failed */
static void s2_menu_patch(int kind) {
    uint32_t rows = kind == 1 ? s2_rows_ok : s2_rows_fail, els = kind == 1 ? s2_el_ok : s2_el_fail;
    uint32_t want[9] = { MI_ADDIU(19, RZ, kind == 1 ? 8 : 6),
                         MI_LUI(RV0, S2_HI(rows)), MI_ADDIU(RV0, RV0, S2_LO(rows)), MI_LUI(RV0, S2_HI(els)), MI_ADDIU(RV0, RV0, S2_LO(els)),
                         MI_LUI(RV0, S2_HI(rows)), MI_ADDIU(RV0, RV0, S2_LO(rows)), MI_LUI(RV0, S2_HI(els)), MI_ADDIU(RV0, RV0, S2_LO(els)) };
    for (int i = 0; i < 9; i++) {
        uint32_t w = psx_mod_read_word(s2_mp_addr[i]);
        if (kind == 0) { if (w != s2_mp_orig[i]) psx_mod_write_code_word(s2_mp_addr[i], s2_mp_orig[i]); }
        else if (w != want[i]) psx_mod_write_code_word(s2_mp_addr[i], want[i]);
    }
    s2_menu_kind = kind;
}

/* ---- the story run ---------------------------------------------------------------------------------------------- */
static struct {
    int active;         /* the dispatcher entered the stub (first ask seen) */
    int pos;            /* ladder position of the next step */
    int newgame;        /* 1 = New Game (no recap), 0 = a loaded game (recap first) */
    int mission;        /* the mission the run plays now (0 = none yet) */
    int pend_cmd;       /* the answer being prepared */
    int d2disc;         /* 0 = Driver 1's image mounted, 1 / 2 = Driver 2's disc n */
    int fmv_count;      /* FMV batches played (test hooks) */
    int last_render[8]; int nlast;
} s2;
static int s2_load_pos(int mission) {                    /* a loaded game: the step after the mission before it */
    int i = s2_ladder_of(mission);
    if (i <= 0) return 0;
    int p = i - 1;
    while (p > 0 && s2_ladder[p][0] != 2) p--;
    return s2_ladder[p][0] == 2 ? p + 1 : 0;
}
/* called from the Undercover screen's arming (New Game / Load Saved Game (Driver 2)): the run that GameStart will begin */
static void s2_arm_run(int mission, int newgame) {
    if (!s2_c351_on()) return;
    if (s2.active) return;                                /* (a run in progress keeps its place) */
    s2.newgame = newgame;
    s2.pos = newgame ? 0 : s2_load_pos(mission);
    s2.mission = 0;
    /* test aid (CHI_U2_TEST, runner c351_end MODE=ladder; C357's FMV sweep): CHI_U2_TEST_LADDER=p starts the run at ladder
     * step p (as a loaded game reaches it; CHI_U2_TEST_RECAP=1 = with the recap) - no mission state written */
    if (u2_test() && newgame) {
        const char* e = getenv("CHI_U2_TEST_LADDER");
        if (e && *e) { s2.pos = atoi(e); if (s2.pos < 0 || s2.pos >= S2_NLADDER) s2.pos = 0; const char* r = getenv("CHI_U2_TEST_RECAP"); s2.newgame = !(r && *r == '1'); }
    }
}

static char s2_cue[2][1024];                             /* the Driver 2 disc images (game.toml discs / disc_serials) */
static int s2_find_discs(void) {
    static int done;
    if (done) return s2_cue[0][0] || s2_cue[1][0];
    done = 1;
    FILE* f = fopen("game.toml", "rb");
    if (!f) return 0;
    char line[4096], discs[8][1024], ser[8][32]; int nd = 0, ns = 0;
    while (fgets(line, sizeof line, f)) {
        char* p = line; while (*p == ' ' || *p == '\t') p++;
        int isd = !strncmp(p, "discs", 5) && strchr(p, '['), iss = !strncmp(p, "disc_serials", 12) && strchr(p, '[');
        if (!isd && !iss) continue;
        char* q = strchr(p, '[');
        while (q && (q = strchr(q, '"'))) {
            char* e = strchr(q + 1, '"'); if (!e) break;
            size_t n = (size_t)(e - q - 1);
            if (isd && nd < 8 && n < 1024) { memcpy(discs[nd], q + 1, n); discs[nd][n] = 0; nd++; }
            if (iss && ns < 8 && n < 32) { memcpy(ser[ns], q + 1, n); ser[ns][n] = 0; ns++; }
            q = e + 1;
            if (strchr(q, ']') && strchr(q, ']') < strchr(q, '"' ) ) break;
        }
    }
    fclose(f);
    for (int i = 0; i < nd && i < ns; i++) {
        if (!strcmp(ser[i], "SLUS-01161")) snprintf(s2_cue[0], sizeof s2_cue[0], "%s", discs[i]);
        if (!strcmp(ser[i], "SLUS-01318")) snprintf(s2_cue[1], sizeof s2_cue[1], "%s", discs[i]);
    }
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C355 Driver 2 discs: 1 %s, 2 %s\n", s2_cue[0][0] ? s2_cue[0] : "-", s2_cue[1][0] ? s2_cue[1] : "-");
    return s2_cue[0][0] || s2_cue[1][0];
}
static uint8_t* s2_fmvexe; static long s2_fmvexe_n = -1;
static int s2_fmv_ready(void) {
    if (s2_fmvexe_n < 0) {
        s2_fmvexe_n = 0;
        FILE* f = fopen(ASSET_ROOT "u2_fmv.exe", "rb");
        if (f) {
            fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
            if (n > 0x800 && n < 0x60000 && (s2_fmvexe = (uint8_t*)malloc((size_t)n)) && fread(s2_fmvexe, 1, (size_t)n, f) == (size_t)n
                && !memcmp(s2_fmvexe, "PS-X EXE", 8)) s2_fmvexe_n = n;
            fclose(f);
        }
        if (!s2_fmvexe_n) fprintf(stdout, "driver.chicago: U2 C355 no assets/u2_fmv.exe (package built without CHI_U2_FMV=1): no FMVs\n");
    }
    return s2_fmvexe_n > 0 && s2_find_discs();
}
static int s2_render_disc(int r) { return (r >= 16 && r <= 28) || r == 98 ? 2 : 1; }
/* one FMV batch: mount the disc, FMV.EXE at 0x800FF800, RENDER_ARGS; 0 = not possible (the run goes on without it) */
static int s2_movie(const int* render, const int* credits, const int* recap, int n) {
    if (n <= 0 || !s2_fmv_ready()) return 0;
    int disc = s2_render_disc(render[0]);
    const char* cue = s2_cue[disc - 1];
    if (!cue[0] || !psx_mod_swap_disc(cue)) { fprintf(stdout, "driver.chicago: U2 C355 Driver 2 disc %d not mounted (%s)\n", disc, cue); return 0; }
    s2.d2disc = disc;
    for (long i = 0; i + 4 <= s2_fmvexe_n; i += 4) {
        uint32_t w; memcpy(&w, s2_fmvexe + i, 4);
        psx_mod_write_word(0x800FF800u + (uint32_t)i, w);
    }
    uint32_t ar = S2_CB + CB_ARGS;
    psx_mod_write_word(ar, (uint32_t)n | ((uint32_t)(s2_fmvsub() ? 1 : 0) << 8));   /* nRenders, subtitle, screenx 0, screeny 0 */
    for (int i = 0; i < 4; i++)
        psx_mod_write_word(ar + 4u + 4u * (uint32_t)i, i < n ? ((uint32_t)render[i] | ((uint32_t)credits[i] << 8) | ((uint32_t)recap[i] << 16)) : 0u);
    s2.fmv_count++;
    s2.nlast = 0;
    for (int i = 0; i < n && s2.nlast < 8; i++) s2.last_render[s2.nlast++] = render[i];
    char b[96]; int m = 0;
    for (int i = 0; i < n; i++) m += snprintf(b + m, sizeof b - (size_t)m, " %d%s%s", render[i], credits[i] ? "(credits)" : "", recap[i] ? "(recap)" : "");
    fprintf(stdout, "driver.chicago: U2 C355 FMV batch%s (Driver 2 disc %d, subtitles %d)\n", b, disc, s2_fmvsub()); fflush(stdout);
    return 1;
}
static int s2_movie_vbl;         /* vblanks while a Driver 2 disc was mounted (the FMV batch's length, test evidence) */
static void s2_mount_d1(void) {
    if (!s2.d2disc) return;
    if (psx_mod_swap_disc(NULL)) { if (u2_log()) fprintf(stdout, "driver.chicago: U2 C355 Driver 1's disc mounted again (the batch ran %d vblanks)\n", s2_movie_vbl); s2.d2disc = 0; }
    else fprintf(stdout, "driver.chicago: U2 C355 ERROR: Driver 1's disc could not be mounted again\n");
}
/* C568 (Infrastructure #190, 20.11., user probe 55: 'loading a save plays the very first FMV instead of the one for that mission'):
 * the user's load (probe-55 log: 'Load Saved Game (Driver 2) ... next mission 10' -> batch 97(recap) 8 9, ran 349 vblanks = the
 * movies skipped) played Driver 2's own loaded-game order: State_MissionLadder(newgame 0) puts the recap render 97 (chapters <= 11,
 * else 98) cut at RecapFrameLength[chapter - 1] FIRST, then the ladder's FMVs before the saved mission (here 8, 9). The recap opens
 * with the story's first scenes (the morgue), so it reads as 'the first FMV again'. CHI_C568=1 (runtime, default OFF; beyond
 * Driver 2, user decision): a loaded game plays no recap, only the FMVs that lead into the saved mission. */
static int s2_c568_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C568"); v = e && *e == '1'; } return v; }
/* the ladder from s2.pos: an FMV batch (cmd 2), the next mission (cmd 1), or done (cmd 3: credits seen / end / quit) */
static int s2_next(void) {
    int render[4], cred[4], rec[4], n = 0, last = 0;
    if (!s2.newgame && s2.pos < S2_NLADDER && s2_ladder[s2.pos][0] != 0) {     /* State_MissionLadder(newgame 0): the recap */
        int ch = s2_ladder[s2.pos][1];
        if (ch >= 1 && ch <= 19 && s2_fmv_on() && !s2_c568_on()) { render[n] = ch > 11 ? 98 : 97; cred[n] = 0; rec[n] = s2_recap_len[ch - 1]; n++; }
        s2.newgame = 1;
    }
    while (s2.pos < S2_NLADDER) {
        const uint8_t* st = s2_ladder[s2.pos];
        if (st[0] == 2) {
            if (n && s2_movie(render, cred, rec, n)) return 2;   /* (the queue first; the mission step stays) */
            s2.pos++;
            s2.mission = st[2];
            return 1;
        }
        s2.pos++;
        if (st[0] == 1 || st[0] == 4) {
            if (!s2_fmv_on()) continue;
            if (n && s2_render_disc(render[0]) != s2_render_disc(st[2])) {   /* (never in the ladder: one disc per batch) */
                s2.pos--; if (s2_movie(render, cred, rec, n)) return 2; s2.pos++; n = 0;
            }
            render[n] = st[2]; cred[n] = st[0] == 4; rec[n] = 0; n++;
            last = st[0] == 4;
            if (n == 4 || last) { if (s2_movie(render, cred, rec, n)) return 2; n = 0; }
        }
    }
    if (n) { int k = s2_movie(render, cred, rec, n); if (k) return 2; }
    return 3;
}
/* the stub asks (REQ 1 / 3) */
static int s2_logged_ask;
static void s2_answer(void) {
    uint32_t req = psx_mod_read_word(S2_CB + CB_REQ), cmd = psx_mod_read_word(S2_CB + CB_CMD);
    if (!req || cmd) return;
    if (req == 3) {                                       /* an FMV batch returned: Driver 1's disc back before its re-init */
        s2_mount_d1();
        psx_mod_write_word(S2_CB + CB_CMD, 4u);
        return;
    }
    s2_mount_d1();
    uint32_t ctl = psx_mod_read_word(S2_CB + CB_CTL);
    psx_mod_write_word(S2_CB + CB_CTL, 0u);
    psx_mod_write_word(S2_CB + CB_NASK, psx_mod_read_word(S2_CB + CB_NASK) + 1u);
    int c;
    if (!s2.active) {                                     /* the run starts (GameStart from the Undercover screen) */
        s2.active = 1;
        c = s2_next();
    } else if (ctl == 1 && s2.mission) {                  /* Continue after a completed mission */
        c = s2_next();
    } else if (s2.pend_cmd == 2) {                        /* (an FMV batch returned: on along the ladder) */
        c = s2_next();
    } else c = 3;                                         /* Exit / quit / a failed mission's Exit: back to the frontend */
    if (c == 1) {                                         /* arm the mission as the Undercover screen does (city, level, car) */
        u2_arm(s2.mission);
        s_u2_story = s_u2_armed == s2.mission;
        if (!s_u2_story) { fprintf(stdout, "driver.chicago: U2 C351 mission %d could not be armed: back to the menu\n", s2.mission); c = 3; }
    }
    s2.pend_cmd = c;
    if (c == 3) { s2.active = 0; s_u2_story = 0; }
    psx_mod_write_word(S2_CB + CB_STEP, (uint32_t)c | ((uint32_t)s2.pos << 8) | ((uint32_t)s2.mission << 16));
    psx_mod_write_word(S2_CB + CB_CMD, (uint32_t)c);
    fprintf(stdout, "driver.chicago: U2 C351 ladder: %s (pos %d, mission %d)\n", c == 1 ? "mission" : c == 2 ? "FMV" : "done", s2.pos, s2.mission);
    fflush(stdout);
}

/* the mission ended (u2_story_end with C351): Driver 1's end menu shows Driver 2's items; the story's save data */
static void s2_savebuf_fill(int next, int finished);
static uint32_t s2_story_end(void) {
    if (!s2_c351_on() || !s_u2_story || !s2_tables()) return 0;
    if (!s2_code_in) s2_code_install();
    int ok = s_u2.over == U2_OVER_COMPLETE;
    if (ok) {
        int i = 0;
        while (i < U2_N_MISSIONS && s_u2_list[i].n != s_u2.mission) i++;
        int nx = i + 1 < U2_N_MISSIONS ? s_u2_list[i + 1].n : s_u2.mission;
        c288_save_write(nx, i + 1 >= U2_N_MISSIONS);        /* (#86's own save file stays the Undercover screen's source) */
        s2_savebuf_fill(nx, i + 1 >= U2_N_MISSIONS);
    }
    s2_menu_patch(ok ? 1 : 2);
    fprintf(stdout, "driver.chicago: U2 C351 mission %d %s: Driver 2's '%s' menu\n", s_u2.mission, ok ? "complete" : "failed",
            ok ? "Mission Complete" : "Mission Failed");
    fflush(stdout);
    return 1u;
}

/* the memory card save (Save Game): Driver 1's game-save block (its own fields as Driver 1's Save Game writes them, so the
 * card file stays a valid Driver 1 save) + the Driver 2 story block at +0x100 ('U2SV', version, next mission, finished,
 * ladder position, check) */
#define S2_SAVE_OFF 0x100u
#define S2_SAVE_MAGIC 0x56533255u   /* 'U2SV' */
static void c756_d2_save(int next, int finished);   /* C756 (#275, chicago/c756/c756_save.c, included at the end) */
static void c756_d2_load(int ok, int next, int fin);
static int c756_load_find(int* next, int* fin);
static void s2_savebuf_fill(int next, int finished) {
    for (uint32_t k = 0; k < 0x1E00u; k += 4u) psx_mod_write_word(s2_savebuf + k, psx_mod_read_word(0x800868DCu + k));
    psx_mod_write_word(s2_savebuf + 0u, psx_mod_read_word(0x800967E0u));
    psx_mod_write_word(s2_savebuf + 8u, psx_mod_read_word(0x80096F90u));
    psx_mod_write_word(s2_savebuf + 12u, psx_mod_read_word(0x800977E8u));
    int lp = s2_ladder_of(next);
    uint32_t w[6] = { S2_SAVE_MAGIC, 1u, (uint32_t)next, (uint32_t)finished, (uint32_t)(lp < 0 ? 0 : lp), 0u };
    w[5] = (w[0] ^ w[1] ^ w[2] ^ w[3] ^ w[4]) + 0x114u;
    for (int i = 0; i < 6; i++) psx_mod_write_word(s2_savebuf + S2_SAVE_OFF + 4u * (uint32_t)i, w[i]);
    c756_d2_save(next, finished);   /* C756 (#275): both progresses (CHI_C756, default OFF) */
}

/* the Load stub asked: a Driver 2 story block in Driver 1's load buffer (0x800A083C, 0x1E00 bytes; where MCARD puts the file's
 * data in it is found by the magic) -> arm the saved mission (the Undercover screen's arming does the rest: s_uc_save) */
static int s_uc_save;   /* (u2_plugin.c's Undercover screen: the mission Load Saved Game (Driver 2) arms) */
static void s2_load_answer(void) {
    if (psx_mod_read_word(S2_CB + CB_LREQ) != 1u || psx_mod_read_word(S2_CB + CB_LANS) != 0u) return;
    int next = 0, fin = 0, ok = 0;
    if (psx_mod_read_word(0x800967F0u) != 0u)
        for (uint32_t k = 0; k + 24u <= 0x1E00u && !ok; k += 4u) {
            if (psx_mod_read_word(0x800A083Cu + k) != S2_SAVE_MAGIC) continue;
            uint32_t w[6];
            for (int i = 0; i < 6; i++) w[i] = psx_mod_read_word(0x800A083Cu + k + 4u * (uint32_t)i);
            if (w[1] == 1u && w[5] == (w[0] ^ w[1] ^ w[2] ^ w[3] ^ w[4]) + 0x114u && s2_ladder_of((int)w[2]) >= 0) { ok = 1; next = (int)w[2]; fin = (int)w[3]; }
        }
    if (!ok && c756_load_find(&next, &fin) && s2_ladder_of(next) >= 0) ok = 1;   /* C756 (#275): the D2 part in the file's tail */
    if (ok) {
        s_uc_save = next;
        u2_arm(next);
        s_u2_story = s_u2_armed == next;
        if (!s_u2_story) ok = 0;
        else s2_arm_run(next, 0);
    }
    fprintf(stdout, "driver.chicago: U2 C351 Load Saved Game (Driver 2) from the card: %s", ok ? "Driver 2 story" : "no Driver 2 story save");
    if (ok) fprintf(stdout, ", next mission %d%s", next, fin ? " (story finished)" : "");
    fprintf(stdout, "\n"); fflush(stdout);
    c756_d2_load(ok, next, fin);   /* C756 (#275, CHI_C756, default OFF) */
    psx_mod_write_word(S2_CB + CB_LANS, ok ? 1u : 2u);
}

/* every vblank (u2_mainmenu_vblank) */
static void c619e_vblank(void);                           /* C619E (#198, below) */
static void s2_vblank(void) {
    if (!s2_c351_on() || !u2_on()) return;
    int want = (s_u2_story && s_u2_armed) || s2.active || s2_uc_load;
    if (want && !s2_code_in) s2_code_install();
    else if (want && s2_code_in && psx_mod_read_word(S2_HOOK) != MI_JAL(S2_CODE)) s2_code_install();   /* (a restored state) */
    if (!want && s2_code_in && psx_mod_read_word(IN_FRONTEND) != 0u) s2_code_remove();
    if (s2.d2disc) s2_movie_vbl++; else s2_movie_vbl = 0;
    if (s2_code_in) { s2_answer(); s2_load_answer(); }
    /* the end menu patch: off at the next level start (s2_level_start) or back in the frontend */
    if (s2_menu_kind && psx_mod_read_word(IN_FRONTEND) != 0u) s2_menu_patch(0);
    if (s2_menu_kind && !s2_code_in) s2_menu_patch(0);
    c619e_vblank();                                           /* C619E (#198): Driver 1's 'Game Over' title back in the frontend */
}
/* C619E (Infrastructure #198 round 2, Strategy: 'a completed M28 must show the mission-complete end, not Game Over'): a Driver 2
 * mission played from Select Mission (no story ladder) ends in Driver 1's Take a Ride end menu titled 'Game Over' (FUN_8006C964:
 * elements 0x8008C784 / 0x8008C854 with 0x80096F00, element 0 = the title). Driver 2 (pause.c) titles it 'Mission Complete' /
 * 'Mission Failed'. CHI_C619E=1 (runtime, default OFF): while such an ended Select Mission run shows the menu, element 0's label of
 * both Game Over lists = 'Mission Complete' (our string) / Driver 1's 'Mission Failed' (0x00011594); Driver 1's label back at the
 * next level start / in the frontend. The rows stay Driver 1's (Film Director, Quick Replay, Save Replay, Play Again, Exit = D2's
 * failed / replay items; no Save Game / Continue: no ladder). PS1 (M8): one data word per list. */
static int c619e_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C619E"); v = e && *e == '1'; } return v; }
static uint32_t s619e_orig[2]; static int s619e_on;
static void c619e_title(int kind) {                        /* 1 complete, 2 failed, 0 Driver 1's */
    static const uint32_t el[2] = { 0x8008C784u + 8u, 0x8008C854u + 8u };
    if (kind && !s619e_on) { if (!s2_tables()) return; for (int i = 0; i < 2; i++) s619e_orig[i] = psx_mod_read_word(el[i]); }
    if (!kind && !s619e_on) return;
    for (int i = 0; i < 2; i++) psx_mod_write_word(el[i], kind == 1 ? s2_str + S2_STR_COMPLETE : kind == 2 ? 0x00011594u : s619e_orig[i]);
    s619e_on = kind != 0;
    if (kind && u2_log()) fprintf(stdout, "driver.chicago: U2 C619E Select Mission end menu titled '%s'\n", kind == 1 ? "Mission Complete" : "Mission Failed");
}
static void c619e_end(void) { if (c619e_on() && !s_u2_story) c619e_title(s_u2.over == U2_OVER_COMPLETE ? 1 : 2); }
static void c619e_vblank(void) { if (s619e_on && psx_mod_read_word(IN_FRONTEND) != 0u) c619e_title(0); }
/* a new level (u2_level_start): no stale menu patch */
static void s2_level_start(void) { if (s2_menu_kind) s2_menu_patch(0); if (s619e_on) c619e_title(0); }
#include "../c756/c756_save.c"   /* C756 (#275): every save keeps both Driver 1 and Driver 2 progress (CHI_C756, default OFF) */

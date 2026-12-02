/* C388 (Infrastructure #126, 12.11., user batch 12.11. probe 48 M5: 'the 2 police cars should have sirens on ... they are
 * supposed to be already spawned behind the player and chase once the player gets control. at the start of the mission the
 * police-chase music must play'). #included by u2_plugin.c. CHI_C388 (runtime getenv, default ON since #126's window 12.11.; =0 off).
 *
 * Driver 2 (REDRIVER2): a mission car target with CARTARGET_FLAG_ISCOP (0x8) - Chicago M5 T0 / T1, M7 T0, Havana M11 T0,
 * Las Vegas M21 T2 / T3, M24 T3 / T4, M25 T6 / T9 / T10, M26 T1, M30 T4 / T5, Rio M33 T1 / T2 / T4 (offline: MISSIONS.BLK) -
 * is made by mission.c MRCreateCar -> civ_ai.c CreateStationaryCivCar(rotation, .., model, palette, CONTROL_FLAG_COP): a
 * CIV_AI car standing at the target (THRUST_STOP, CTRL_EMPTY; model 0 also CONTROL_FLAG_COP_SLEEPING), numCopCars++, then
 * Swap2Cars into the cop range. It is a cop at once: cop_ai.c ControlCopDetection looks for the player from every car with
 * CONTROL_FLAG_COP too (newPositionVisible from its position), and every frame civ_ai.c CivControl -> cop_ai.c
 * PassiveCopTasks(cp): felony > FELONY_PURSUIT_MIN_VALUE (658) and player_position_known >= 1 -> InitCopState = a PURSUER_AI
 * cop (siren, chase). No scripted driving: the cops wake into the cop AI. M5's script makes T0 / T1 right after the intro
 * (~4k behind the player's cutscene end, rotation 1024 = facing his way) and sets the felony (SetPlayerFelony 2000): they
 * see him and chase from the first frames of control; the chase music follows from cop_ai.c CopControl1 (copsWereInPursuit
 * -> FunkUpDaBGMTunez(1) = u2_music.c 'pursuit').
 * Before: u2_create_car made them plain parked Driver 1 cars (state 1, no road, no cop slot) that u2_car_info kept parked:
 * Driver 1's detection never counted them, so two police cars stood behind the player with no siren and no chase.
 * Ours = Driver 1's own cop machinery: at the creation the record gets a Driver 1 cop slot (c261_make_cop = FUN_80063B74 +
 * FUN_8001548C; the target's own model / palette kept: Driver 1's police model 1 / 1 for Driver 2 model 0) and stays parked
 * (state 1). Driver 1's AI loop runs FUN_80064FE0 for every record with a slot: the slot follows the car's probe (+0xC8 /
 * +0xD0, so C356's KEEPCAR probe copy skips these records), its sight check runs (= ControlCopDetection over cop-flagged
 * cars), and felony > 0x292 with 0x8009770C > 0 sets state 4 = pursuit (= PassiveCopTasks -> InitCopState: Driver 1's
 * siren channels 5 / 6, light bar, C237 pathing). u2_c388_frame does the same test (no wait for the record's AI turn) and
 * retries a slot that was not free at the creation. A woken cop is no longer held parked by u2_car_info. State = guest
 * words only (the target table + the record): replays / rewind re-derive it. (REDRIVER2's '[A]' Mission 24 sight condition
 * is its own addition, not ported.) Host-only (M8: FUN_80063B74 is guest code; the same calls from the guest mission code). */
static int c423_on(int bit);                               /* C423 (#144, u2_cutplay.c) */
static int c490_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C490"); v = e && *e == '1'; } return v; }   /* C490 (#176, default OFF) */
static int u2_c388_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C388"); v = !(e && *e == '0'); }   /* default ON since #126's window (=0 off) */ return v; }
#define C388_FELONY 0x80097708u
#define C388_PPK    0x8009770Cu
/* the ISCOP car target whose car is k (-1 = none) */
static int u2_c388_target_of(int k) {
    if (!u2_c388_on() || s_u2.magic != U2_MAGIC || !s_u2.active || k < 1 || k > U2_NTRAFFIC) return -1;
    for (int i = 0; i < U2_MAX_TARGETS; i++) {
        const int32_t* t = u2_tgt(&s_u2, i);
        if (t[T_TYPE] == TGT_CAR && (t[T_D10] & CF_ISCOP) && t[T_D6] == k) return i;
    }
    return -1;
}
static int u2_c388_slotted(int k) {
    if (!u2_c388_on() || k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k)) return 0;
    if (!psx_mod_read_byte(U2_REC(k - 1) + 5u)) return 0;
    return u2_c388_target_of(k) >= 0;
}
/* 1 = car k is a mission cop Driver 1's pursuit owns (InitCopState done) */
static int u2_c388_awake(int k) {
    return u2_c388_slotted(k) && psx_mod_read_byte(U2_REC(k - 1) + 1u) != 1u;
}
/* the cop slot for car k (model / palette of the target kept); 1 = done */
static int u2_c388_slot(int k, int ti) {
    uint32_t rec = U2_REC(k - 1), car = U2_CAR(k);
    uint8_t m = psx_mod_read_byte(rec + 0x10u), pal = psx_mod_read_byte(rec + 0x11u), cm = psx_mod_read_byte(car + 2u);
    if (!c261_make_cop(rec, car)) {
        static int told; if (u2_log() && told++ < 4) fprintf(stdout, "driver.chicago: C388 U2 f%d mission cop car %d: no free cop slot (retrying)\n", (int)s_u2.frame, k);
        return 0;
    }
    psx_mod_write_byte(rec + 0x10u, m); psx_mod_write_byte(rec + 0x11u, pal); psx_mod_write_byte(car + 2u, cm);
    if (u2_log()) fprintf(stdout, "driver.chicago: C388 U2 f%d mission cop target %d -> car %d (model %u palette %u): cop slot %u, parked until it sees the player\n",
                          (int)s_u2.frame, ti, k, (unsigned)m, (unsigned)pal, (unsigned)psx_mod_read_byte(rec + 5u));
    return 1;
}
/* u2_create_car: CreateStationaryCivCar(.., CONTROL_FLAG_COP) (the core sets the target's slot after this returns) */
static void u2_c388_made(int k, const int32_t* t) {
    if (!u2_c388_on() || !(t[T_D10] & CF_ISCOP) || k < 1 || k > U2_NTRAFFIC) return;
    u2_c388_slot(k, (int)((t - u2_tgt(&s_u2, 0)) / 16));
}
/* M5's intro: mc_snd.c DoCutsceneSound (gInGameCutsceneID 0, cutscene_timer = the cutscene frame): > 140 force_siren[1],
 * > 150 force_siren[1] + [2] (the two cop streams; force_siren is indexed by the car slot = the stream's player id:
 * cutscene.c InitInGameCutsceneVariables gives cutscene stream j the player / car slot CutsceneStreamIndex + j, 1 + j after
 * the mission's own player stream, so force_siren[1] / [2] = cutscene streams 0 / 1 = our kp_car[0] / [1]). cars.c / gamesnd.c: a CONTROL_TYPE_CUTSCENE car with a siren model and force_siren -> AddCopCarLight + the
 * siren sound. Ours: the stream's puppet (u2_cutplay.c kp_car[stream]) of the police model = Driver 1's lit cop state 9 +
 * car +0x12E = 1 (its siren channel; C328's demo rule), back to parked / 0 when not forced. Runs in the cutscene branch of
 * the mission frame (u2_cutplay frees the puppets at its end). */
static void u2_c388_cut_frame(void) {
    if (!u2_c388_on() || s_u2.magic != U2_MAGIC || s_u2.kp_state != 2) return;
    if (c423_on(1) && !(s_u2.mission == 5 && s_u2.kp_sub == 0)) return;   /* C423 (#144): other missions' forced sirens are u2_cutplay.c's (this M5 rule turned them off) */
    int f = s_u2.kp_frame;
    for (int k = 0; k <= 1; k++) {                         /* cutscene stream k = force_siren[k + 1] */
        int slot = s_u2.kp_car[k];
        if (slot < 1 || slot > U2_NTRAFFIC || !u2_rec_live(slot)) continue;
        uint32_t rec = U2_REC(slot - 1), car = U2_CAR(slot);
        if (psx_mod_read_byte(rec + 0x10u) != 1u || psx_mod_read_byte(rec + 5u)) continue;   /* CarHasSiren; not a real cop */
        int want = s_u2.mission == 5 && s_u2.kp_sub == 0 && (k == 0 ? f > 140 : f > 150)
                   && f + 2 < s_u2.kp_len;                     /* off before u2_cutplay frees the puppet */
        uint8_t st = psx_mod_read_byte(rec + 1u);
        if (c490_on()) {
            /* C490 (Infrastructure #176, 18.11., user probe 54 'Escape the safehouse: the police cars should switch on after a
             * few seconds like D2; worked before'): since probe 53 (run_env CHI_C422=3) C422 bit 2 (u2_cutplay.c c422_engines)
             * makes every moving stream car Driver 1's state 10 (engine noise) each cutscene frame, so the test above
             * (st == 1) never saw a parked puppet again: M5's force_siren cue (> 140 / > 150) never lit the two cops (user
             * snapshot 170906: both police puppets in state 10, +0x12E 0, bars dark). Keyed on the siren flag +0x12E like C423
             * (c422_engines leaves a car with +0x12E 1 alone): lit = state 9 + siren, released = the state C422 / Driver 1
             * wants (10 while C422's engines run, else parked 1). Guest words only (PS1-native). */
            uint8_t lit = psx_mod_read_byte(car + 0x12Eu) == 1u;
            if (want && !lit && (st == 1u || st == 10u)) {
                psx_mod_write_byte(rec + 1u, 9u); psx_mod_write_byte(car + 0x12Eu, 1u);
                if (u2_log()) fprintf(stdout, "driver.chicago: C490 U2 cut frame %d: stream %d (car %d, state %u) siren on (DoCutsceneSound force_siren)\n", f, k, slot, (unsigned)st);
            } else if (!want && lit && st == 9u) {
                psx_mod_write_byte(rec + 1u, 1u); psx_mod_write_byte(car + 0x12Eu, 0u);
            }
            continue;
        }
        if (want && st == 1u) {
            psx_mod_write_byte(rec + 1u, 9u); psx_mod_write_byte(car + 0x12Eu, 1u);
            if (u2_log()) fprintf(stdout, "driver.chicago: C388 U2 cut frame %d: stream %d (car %d) siren on (DoCutsceneSound force_siren)\n", f, k, slot);
        } else if (!want && st == 9u) {
            psx_mod_write_byte(rec + 1u, 1u); psx_mod_write_byte(car + 0x12Eu, 0u);
        }
    }
}
/* C428 (Infrastructure #144, user probe 52 M7: 'the van that waits for the player does not start chasing once the chase starts';
 * CHI_C428, runtime, default OFF until tested). M7's T0 (ISCOP, model 4 beside the escape road) woke into Driver 1's pursuit
 * (state 4, cop slot; user snapshot 212647: felony 665, ppk 2) but kept u2_create_car's parked handbrake (car +0xFC = 1, D2's
 * CreateStationaryCivCar THRUST_STOP): Driver 1's pursuit handler 0x80065424 writes thrust +0xF0 / steering +0xF4 only (scan of
 * 0x80065424..0x80066300: no +0xFC store; its own cop spawns start with 0), so the woken cop steered (wa -203) and stood.
 * Driver 2 (cop_ai.c PassiveCopTasks -> InitCopState): a fresh PURSUER_AI state, CopControl drives (no handbrake carried over).
 * On: the wake clears the handbrake (+0xFC) and the drive word +0x100. PS1-native (guest words). */
static int c428_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C428"); v = e && *e == '1'; } return v; }
static int c471_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C471"); v = e && *e == '1'; } return v; }   /* C471 (#166, default OFF) */
/* one mission frame: a slot not free at the creation; PassiveCopTasks for every sleeping mission cop */
static void u2_c388_frame(void) {
    if (!u2_c388_on() || s_u2.magic != U2_MAGIC || !s_u2.active || s_u2.over) return;
    int32_t fel = (int32_t)psx_mod_read_word(C388_FELONY), ppk = (int32_t)psx_mod_read_word(C388_PPK);
    for (int i = 0; i < U2_MAX_TARGETS; i++) {
        const int32_t* t = u2_tgt(&s_u2, i);
        if (t[T_TYPE] != TGT_CAR || !(t[T_D10] & CF_ISCOP)) continue;
        int k = t[T_D6];
        if (k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k)) continue;
        uint32_t rec = U2_REC(k - 1);
        if (psx_mod_read_byte(rec + 1u) != 1u) {             /* awake (Driver 1's pursuit / traffic owns it) */
            if (c428_on() && psx_mod_read_byte(rec + 1u) == 4u && psx_mod_read_word(U2_CAR(k) + 0xFCu) != 0u) {
                psx_mod_write_word(U2_CAR(k) + 0xFCu, 0u);   /* C428: Driver 1's own wake (FUN_80064FE0) kept the handbrake too */
                if (u2_log()) fprintf(stdout, "driver.chicago: C428 U2 f%d mission cop car %d in pursuit: parked handbrake released\n", (int)s_u2.frame, k);
            }
            continue;
        }
        if (c471_on() && !psx_mod_read_byte(rec + 5u) && psx_mod_read_byte(rec + 0x10u) != (uint8_t)u2_resident_of(t[T_D7])) {
            /* C471 (Infrastructure #166, 17.11.; CHI_C471 runtime, default OFF until reviewed): the target's record now holds
             * ANOTHER car (the cop was pinged out / despawned and Driver 1 or C204 reused the record: M11 sub 2 run 001719 - the
             * player's stolen truck left at the lock-up landed in record 6 = T0's old slot; 'mission cop target 0 -> car 7
             * (model 5)' made the truck a cop and Tanner could never get back in: 'TRIANGLE: nearest car 7 kind 2', out of
             * time). Driver 2 (civ_ai.c PingOutCar): the pinged-out car informs its target (slot gone); a later car in that
             * car_data slot is unrelated; MRRequestCar makes the cop again when the script needs it. Here: inform the target
             * (as C417 / u2_ping_out_civs) instead of slotting the stranger. Guest words only. */
            int32_t* tw = u2_tgt(&s_u2, i);
            tw[T_FLAGS] &= ~TF_CAR_PINGED; tw[T_D6] = -1;
            if (u2_log()) fprintf(stdout, "driver.chicago: C471 U2 f%d mission cop target %d: car %d is now another car (model %u, target model %d): target informed, no cop slot\n",
                                  (int)s_u2.frame, i, k, (unsigned)psx_mod_read_byte(rec + 0x10u), u2_resident_of(t[T_D7]));
            continue;
        }
        if (c490_on() && !psx_mod_read_byte(rec + 5u) && psx_mod_read_byte(rec + 0xDu) != 0u) {
            /* C490 (#176): a mission cop Driver 1 wrecked (FUN_80017xxx counts the record's dying byte +0xD up, frees the
             * slot, state 4 -> 2; u2_car_info then holds the target parked) was re-slotted and woken EVERY frame (M5 run
             * 20261118-191104: target 1 'woken' 461 times from f245 to the mission's end = a wrecked cop chasing again).
             * Driver 2: a wrecked PURSUER_AI cop stays dead (cop_ai.c ai.p.dying, CopControl1 only winds it down). */
            static int told; if (u2_log() && told++ < 4) fprintf(stdout, "driver.chicago: C490 U2 f%d mission cop target %d (car %d) wrecked (dying %u): left as a wreck\n", (int)s_u2.frame, i, k, (unsigned)psx_mod_read_byte(rec + 0xDu));
            continue;
        }
        if (!psx_mod_read_byte(rec + 5u) && !u2_c388_slot(k, i)) continue;
        if (fel <= 658 || ppk < 1) continue;                  /* PassiveCopTasks: not yet */
        psx_mod_write_byte(rec + 1u, 4u);                     /* InitCopState: pursuit (= FUN_80064FE0's own test) */
        if (c428_on()) {                                      /* C428 (#144): InitCopState = a driving pursuer (handbrake off) */
            uint32_t car = U2_CAR(k);
            psx_mod_write_word(car + 0xFCu, 0u); psx_mod_write_word(car + 0x100u, 0u);
        }
        if (u2_log()) fprintf(stdout, "driver.chicago: C388 U2 f%d mission cop target %d (car %d) woken: felony %d, ppk %d -> pursuit (cop slot %u)\n",
                              (int)s_u2.frame, i, k, (int)fel, (int)ppk, (unsigned)psx_mod_read_byte(rec + 5u));
    }
}
/* C518 (Infrastructure #176, 18.11., user probe 54: 'some missions: traffic cars (or specific cars) chase the player instead of
 * only police -> follow D2's mission code'; CHI_C518, runtime, default OFF). Driver 2: a pinged-in cop is civ_ai.c PingInCivCar
 * with requestCopCar -> model = 3 (the resident model SLOT 3), CONTROL_FLAG_COP, palette Random2(0) % 5 for a civilian model;
 * mission.c SetupResidentModels fills residentCarModels[0..4] from MissionHeader->residentModels, so a mission whose
 * residentModels[3] is not 0 (Driver 2's police model) gets ITS cars as the 'cops': gamesnd.c LoadLevelSFX lists these gang
 * missions (7, 9, 11, 20, 26, 31, 33, 40: gDoCopSpeech = 0, cop_model = the slot holding that model) and CarHasSiren gives a
 * siren only to resident model 0. MISSIONS.BLK (devtools/u2/d2_missions.py): residentModels[3] = 4 (M7, Caine's vans), 3 (M9,
 * M11, M40), 2 (M20, M31, M33); M31 / M33 allow no cops (0-0); M26 keeps 0 = real police. Driver 1 makes its cops model 1
 * (FUN_800154A8 after FUN_80063B74, C261's c261_make_cop): in such a mission every slotted record still on the police model
 * that is not one of the mission's own car targets (they keep their target model, C388) gets the slot-3 model (our resident
 * slot, u2_resident_of) and a Driver 2 palette. Driver 1 draws the light bar (FUN_80014A8C -> FUN_80046000) and keys the
 * siren (FUN_8004CA5C channels 5 / 6) only for model 1: the gang cars chase without siren / bar, as in Driver 2. Runs at the
 * mission frame (GlobalTimeStep entry: after Driver 1's spawns, before the frame is drawn). Guest words only (PS1-native). */
/* C732 (Infrastructure #276, user probe 67 29.11. M40: 'the chasers cars are bugged ... until they take damage'). Cause (user RAM
 * 20261129-143811, car 12 = the pursuing gang car, model 4, damage 0): its dent copy (0x800B09BC + car x 0x400) holds model 1's
 * vertices, 0 of 128 equal to model 4's - Driver 1's spawn FUN_800154A8 -> FUN_8003EB0C built it for the police model, C518 then
 * switched the model (C699's case, #239): model 4's polygons drawn on the police car's vertices until a hit makes DentCar rebuild
 * the copy from the current model. Driver 2 picks the model before InitCar (civ_ai.c PingInCivCar -> InitCar(.., model)).
 * CHI_C732=1 (runtime, default OFF): C518's switch also does FUN_8003EB0C's work for the new model (c682_dent_reset: clean
 * vertices + polygon damage bytes 0). Guest data only (M8: a guest call at the switch). */
static void c682_dent_reset(uint32_t c, uint32_t m);      /* chicago/c682/c682_parkcop.c (C699) */
static int c732_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C732"); v = e && *e == '1'; } return v; }
static int c518_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C518"); v = e && *e == '1'; } return v; }
static void u2_c518_frame(void) {
    if (!c518_on() || s_u2.magic != U2_MAGIC || !s_u2.active || s_u2.over) return;
    int r3 = u2_hdr(&s_u2)[H_RES3];
    if (r3 <= 0) return;                                    /* residentModels[3] == 0: Driver 2's police */
    int res = u2_resident_of(r3);
    if (res < 2 || res > 5) return;
    for (int k = 1; k <= U2_NTRAFFIC; k++) {
        if (!u2_rec_live(k)) continue;
        uint32_t rec = U2_REC(k - 1), car = U2_CAR(k);
        if (!psx_mod_read_byte(rec + 5u) || psx_mod_read_byte(rec + 0x10u) != 1u) continue;   /* a Driver 1 cop on the police model */
        int own = 0;                                        /* a mission car target keeps its model (C388 / C471) */
        for (int i = 0; i < U2_MAX_TARGETS && !own; i++) { const int32_t* t = u2_tgt(&s_u2, i); own = t[T_TYPE] == TGT_CAR && t[T_D6] == k; }
        if (own) continue;
        uint32_t h = psx_mod_read_word(0x800970D8u) * 2654435761u ^ (uint32_t)k * 2246822519u;   /* Random2(0) % 5 stand-in (guest-derived) */
        h ^= h >> 15;
        uint8_t pal = (uint8_t)u2_d1_palette(res, (int)(h % 5u));
        psx_mod_write_byte(rec + 0x10u, (uint8_t)res); psx_mod_write_byte(rec + 0x11u, pal); psx_mod_write_byte(car + 2u, (uint8_t)res);
        if (c732_on()) c682_dent_reset((uint32_t)k, (uint32_t)res);   /* C732: the new model's vertices in the dent copy */
        if (u2_log()) fprintf(stdout, "driver.chicago: C518 U2 f%d M%d cop car %d (slot %u, state %u) -> resident model %d palette %u (D2 residentModels[3] = %d: requestCopCar pings in model slot 3)\n",
                              (int)s_u2.frame, s_u2.mission, k, (unsigned)psx_mod_read_byte(rec + 5u), (unsigned)psx_mod_read_byte(rec + 1u), res, (unsigned)pal, r3);
    }
}

/* C540 (Infrastructure #185, 20.11., user probe 55: 'missions where ONLY traffic cars chase: no police radio voice lines';
 * CHI_C540, runtime, default OFF). Driver 2 gamesnd.c LoadLevelSFX: missions 7, 9, 11, 20, 26, 31, 33, 40 set gDoCopSpeech = 0
 * (CopSay / DoPoliceLoudhailer return at once) for the whole level. Driver 1's police radio = sound bank 3 (VOICES lump 1):
 * every queued entry < 100 of the speech queue 0x800BC9BC (felony callouts FUN_800650E4, pursuit director FUN_800635C0, the
 * pursuit chatter of FUN_8006A6C8) is played by FUN_8004CF50 -> FUN_8004D968(9, bank 3, sample), which plays nothing when the
 * sample's rate word (bank table 0x800BCA74 + bank x 0x200 + sample x 16 + 12) is 0 (pitch 0 -> voice -1). In those missions
 * the 32 bank-3 rate words are held at 0 every mission frame (the non-zero ones saved) and put back at the next level start.
 * Bank 4 (entries >= 100: Driver 2's own mission speech, C396 plays on its own voice) is untouched. Guest words only. */
#define C540_BANK3 (0x800BCA74u + 3u * 0x200u)
static int c540_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C540"); v = e && *e == '1'; } return v; }
static uint32_t s540_rate[32];
static int s540_have;
static int u2_c540_mission(int m) { return m == 7 || m == 9 || m == 11 || m == 20 || m == 26 || m == 31 || m == 33 || m == 40; }
static void u2_c540_restore(void) {
    if (!s540_have) return;
    for (uint32_t i = 0; i < 32u; i++)
        if (s540_rate[i] && psx_mod_read_word(C540_BANK3 + 16u * i + 12u) == 0u) psx_mod_write_word(C540_BANK3 + 16u * i + 12u, s540_rate[i]);
    memset(s540_rate, 0, sizeof s540_rate);
    s540_have = 0;
}
static void u2_c540_frame(void) {
    if (!c540_on() || s_u2.magic != U2_MAGIC || !u2_c540_mission(s_u2.mission)) return;
    int n = 0;
    for (uint32_t i = 0; i < 32u; i++) {
        uint32_t a = C540_BANK3 + 16u * i + 12u, r = psx_mod_read_word(a);
        if (!r) continue;
        s540_rate[i] = r; psx_mod_write_word(a, 0u); n++;
    }
    if (n) {
        s540_have = 1;
        if (u2_log()) fprintf(stdout, "driver.chicago: C540 U2 f%d M%d police radio muted (%d bank-3 samples; D2 gDoCopSpeech = 0)\n",
                              (int)s_u2.frame, s_u2.mission, n);
    }
}

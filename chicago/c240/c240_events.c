/* C240 (Infrastructure #60 07.11.): Driver 2's free-roam event animation in the Driver 2 cities.
 *
 * #included by driver_chicago.c after C235 (it uses d2sf_rsin / d2sf_rcos, s_d2sf_*, chicago_active, s_assets_city).
 * Driver 2 (REDRIVER2 event.c SetUpEvents / StepEvents / DrawEvents) animates in free roam (Take a Ride, no mission):
 *   - Chicago: 6 El trains (ElTrainData; carriages 5, then (Random2(0) >> n & 3) + 2 with Random2(0) = 0x6EF3 at the setup
 *     = 3, 2, 4, 5, 5; InitTrain / StepPathEvent / NextNode / SetElTrainRotation; height -1773, carriage 1600) and the
 *     Ferris wheel (chicagoDoor[2] at (195264, -3728, 74752): every 32 frames its speed 'active' steps +-2 between 0 and 30,
 *     rotation -= active; DrawFerrisWheel: FRAME rotated about x (and mirrored), HUB, 10 CARs upright on a 2677 circle at
 *     rotation + k x 410 and opposite). The lifting bridges are C235.
 *   - Havana: the FERRY (HavanaFerryData) and Rio: BOAT01 (RioFerryData) bob in place (flags 0x800: data[1] =
 *     RSIN(CameraCnt x 32) >> 9 = pitch about x, data[2] = (RCOS(CameraCnt x 16) + 4096) >> 7 = lift; their timer -1 keeps
 *     StepFromToEvent idle without a mission); the Havana LIFT and all doors stay put without a mission.
 *   - Las Vegas: nothing moves (the parked trains are held by flag 0x100; the monorail is a REDRIVER2 addition, '[A]').
 * State = a pure function of CameraCnt (= the game frame counter 0x800970D8): the trains are re-simulated from the level
 * start whenever the counter goes back (restart, replay, rewind), so replays see the same events.
 * Drawing: the trains are NEW objects (Driver 2 keeps them out of the cells): Driver 1's own event system draws them - its
 * per-city list 0x80089E84[CITY] (LA's 2 BOEINGs in the D2 slot) gets 24 extra event records (Driver 1 layout: +0x10 model,
 * +0x14 position (y down), +0x20 / +0x22 (+0x400 at the draw) / +0x24 angles, +0x28 model index; flags 0x1000000 | 0x400 =
 * DrawEvents FUN_80031AE0 draws them without the cell test). Driver 1's event stepper FUN_80032088 runs before the
 * GlobalTimeStep entry and nudges such records toward their (dummy) path node; the plugin rewrites every record there,
 * after the stepper and before the draw, so only Driver 2's motion shows. No collision (flag 1 unset, as in Driver 2).
 * The wheel and the boats are the static level-100 stand-ins in our cells (CHI_C234_LEVEL100 keeps them): the C235 draw
 * hooks (world_renderer / tile helpers / cull) give each a rigid transform per frame. No collision change (Driver 2: trains
 * and boats are not EventCop objects; the wheel's stand-ins keep their static boxes).
 * Sounds: Driver 2 has one, the El-train rumble (envsound es_mobile placed at the nearest train in DrawEvents); Driver 1
 * has no such sample: not wired. CHI_C240 runtime (default ON since #62 08.11.; =0 = Driver 1's static stand-ins, no trains). */

#define C240_PATH_WRAP    ((int32_t)0x80000000)
#define C240_PATH_CYCLE   ((int32_t)0x80000001)
#define C240_PATH_STATION ((int32_t)0x80000002)
#define C240_PATH_REVERSE ((int32_t)0x80000003)

static const int32_t c240_eltrain_src[83] = {
    6,
    80, 130, 0x8000,
    336284, -220364, 283420, C240_PATH_STATION,
    -204500, -158924, 247580, -123084, 188624, -158924, 73520, -138444, 17200, -124148, -39120, C240_PATH_STATION,
    -109276, -82131, -80103, -17628, -203568, -124712, -39728, -265000, 129620, -386012, C240_PATH_WRAP,
    80, 130, 0,
    -158928, 189219, -123684, 246995, C240_PATH_CYCLE,
    0, 90, 0x8000,
    188402, -425768, 354291, C240_PATH_WRAP,
    0, 90, 0x8000,
    354291, -425168, 188402, C240_PATH_WRAP,
    60, 110, 0,
    -386012, 130215, -264404, -39132, -124688, 16619, -139048, 72943, -159520, 282863, C240_PATH_STATION,
    -204991, -220964, 336284, C240_PATH_WRAP,
    70, 120, 0,
    -82719, -39712, C240_PATH_STATION,
    -115487, -124120, -202968, -18216, -80683, C240_PATH_CYCLE };

typedef struct { int32_t x, y, z; int16_t rotation, timer, flags; const int32_t* data; const int32_t* node; int next; } C240Ev;

static C240Ev s240_ev[32];
static int s240_nev, s240_speed;
static int32_t s240_cam = -1;                   /* frames simulated (CameraCnt of the state) */
static int s240_fw_active, s240_fw_rot;         /* Ferris wheel */

static int c240_switch(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C240"); on = !(e && *e == '0'); }   /* default ON (#62 08.11., tested); =0 off */
    return on;
}
static int c240_city(void) { return (c240_switch() && chicago_active() && s_d2sf && s_d2sf_scale > 0) ? s_assets_city : -1; }
static int32_t c240_atan(int32_t a, int32_t b) { return (int32_t)lround(atan2((double)a, (double)b) * 4096.0 / 6.283185307179586) & 4095; }

static void c240_set_rot(C240Ev* ev) {                   /* SetElTrainRotation */
    ev->rotation = (ev->flags & 0x8000) ? 1024 : 0;
    if (ev->node[0] < ev->node[2]) ev->rotation += 2048;
}
static void c240_init_train(C240Ev* ev, int count) {      /* InitTrain type 0 (El train) */
    ev->node = &ev->data[3];
    ev->timer = 0;
    ev->flags = (int16_t)(ev->data[2] | 0x2);
    c240_set_rot(ev);
    ev->y = -1773;
    ev->flags &= (int16_t)~0x7000;
    if (ev->node[3] != C240_PATH_WRAP && ev->node[3] != C240_PATH_REVERSE) ev->flags |= 0x3000;
    const int32_t* to = ev->node;
    int32_t mv = (to[2] == C240_PATH_STATION ? to[3] - to[0] : to[2] - to[0]) >> 31;
    if (ev->flags & 0x8000) { ev->z = to[0] + ((count * 1600 ^ mv) - mv); ev->x = to[1]; }
    else                    { ev->x = to[0] + ((count * 1600 ^ mv) - mv); ev->z = to[1]; }
}
static void c240_next_node(C240Ev* ev) {                  /* NextNode */
    if (ev->node[2] == C240_PATH_STATION || ev->node[2] == C240_PATH_REVERSE) ev->node = &ev->node[2];
    else { ev->node = &ev->node[1]; ev->flags ^= (int16_t)0x8000; }
    if (*ev->node == C240_PATH_CYCLE) ev->node = &ev->data[3];
    else if (ev->node[3] == C240_PATH_WRAP || ev->node[3] == C240_PATH_REVERSE) { ev->flags &= (int16_t)~0x7000; return; }
    ev->flags &= (int16_t)~0x7000;
    ev->flags |= 0x3000;
    c240_set_rot(ev);
}
static void c240_step_path(int idx) {                     /* StepPathEvent (Driver 2 original part; no 0x10000 / 0x80) */
    C240Ev* ev = &s240_ev[idx];
    if (ev->timer != 0) {
        if (ev->timer == 1) {
            ev->timer--;
            int16_t fl;
            int k = idx;
            do {
                c240_next_node(&s240_ev[k]);
                fl = s240_ev[k].flags;
                k = s240_ev[k].next;
                if (k < 0) { s240_speed = 0; return; }
            } while (s240_ev[k].flags == (int16_t)(fl & ~0x400));
        } else if (!(ev->flags & 0x100)) ev->timer--;
        s240_speed = 0;
        return;
    }
    int16_t flags = ev->flags;
    if (s240_speed == 0 && (flags & 0x400) == 0) return;
    const int32_t *from = ev->node, *to = &from[2], *i;
    enum { NO_STATION, LEAVING, APPROACHING } station;
    if (*from == C240_PATH_STATION) { station = LEAVING; i = &from[1]; }
    else {
        station = APPROACHING; i = &from[0];
        if (from[2] == C240_PATH_STATION) to = &from[3];
        else {
            station = NO_STATION;
            if (from[-1] == C240_PATH_STATION) i = &from[-2];
            else if (from[2] == C240_PATH_CYCLE) to = &ev->data[3];
            else if (from[1] == C240_PATH_CYCLE && &ev->data[3] < to) to = &ev->data[4];
        }
    }
    if ((flags & 0x7000) == 0x1000) {                    /* turning a corner */
        int32_t turn[4], direction; uint32_t loop;
        if (flags & 0x8000) { direction = -1; loop = 3; } else { direction = 1; loop = 0; }
        if (from[0] == C240_PATH_STATION) i = &from[-2];
        while (loop < 4) {
            if (*i == C240_PATH_CYCLE) i = &ev->data[3];
            else if (*i == C240_PATH_STATION) i += 2;
            turn[loop] = *i;
            i++;
            loop += (uint32_t)direction;
        }
        int32_t cx = turn[0] - turn[2] > -1 ? turn[2] + 2048 : turn[2] - 2048;
        int32_t cz = turn[3] - turn[1] > -1 ? turn[1] + 2048 : turn[1] - 2048;
        if (ev->flags & 0x400) s240_speed = ev->data[0];
        int32_t ox = (ev->z - cz) * s240_speed / 2048, oz = (cx - ev->x) * s240_speed / 2048;
        if (((turn[2] - turn[0]) * ox + (turn[3] - turn[1]) * oz) * direction < 0) { ox = -ox; oz = -oz; }
        ev->x += ox; ev->z += oz;
        ev->rotation = (int16_t)((c240_atan(ox, oz) + 1024) & 4095);
        if (ev->flags & 0x8000) {
            int32_t c = ev->x - cx;
            if (turn[0] - turn[2] < 0) { if (c > -1) return; } else { if (c < 1) return; }
            ev->z = turn[1];
            c240_next_node(ev);
        } else {
            int32_t c = ev->z - cz;
            if (turn[3] - turn[1] < 0) { if (c > -1) return; } else { if (c < 1) return; }
            ev->x = turn[2];
            c240_next_node(ev);
        }
        return;
    }
    int32_t* curr = (flags & 0x8000) ? &ev->z : &ev->x;
    int32_t d = *to - *curr, dir = d < 0 ? -1 : 1, d1;
    d = d < 0 ? -d : d;
    d1 = *curr - *i; d1 = d1 < 0 ? -d1 : d1;
    if (d1 > d) { if (station == LEAVING) station = NO_STATION; d1 = d; }
    else if (station == APPROACHING) station = NO_STATION;
    d = *curr - *i; d = d < 0 ? -d : d;
    if (d <= d1) d1 = d;
    if (ev->flags & 0x400) s240_speed = ev->data[1];
    if ((d1 < 6000 || (station == NO_STATION && d1 < 8048)) && (ev->flags & 0x400)) {
        if (station == NO_STATION) {
            if ((ev->flags & 0x7000) == 0x3000)
                s240_speed = ev->data[0] + (s240_speed - ev->data[0]) * d2sf_rsin(((d1 - 2048) * 1024) / 8048) / 4096;
        } else
            s240_speed = 5 + (s240_speed - 5) * d2sf_rsin((d1 << 10) / 6000) / 4096;
    }
    *curr += s240_speed * dir;
    int32_t dist = (*to - *curr) * dir;
    if (station == NO_STATION && (ev->flags & 0x7000)) {
        if (dist < 2048 && (ev->flags & 0x7000) == 0x3000) { ev->flags &= (int16_t)~0x7000; ev->flags |= 0x1000; }
        return;
    }
    if (dist < 0) {
        if (station == NO_STATION) {
            int16_t keep = (int16_t)(ev->flags & 0x600);
            c240_init_train(ev, 0);
            ev->flags |= keep;
        } else if (ev->flags & 0x400) ev->timer = 300;
    }
}
static void c240_setup(void) {                            /* SetUpEvents (Chicago trains), InitEvents' wheel state */
    s240_nev = 0; s240_speed = 0; s240_fw_active = 0; s240_fw_rot = 0;
    int32_t count = c240_eltrain_src[0];
    const int32_t* p = c240_eltrain_src;
    for (int n = 0; n < count; n++) {
        int i = n != 0 ? ((0x6EF3 >> (n & 31)) & 3) + 2 : 5;
        int first = 1;
        p++;
        while (--i >= 0 && s240_nev < 32) {
            C240Ev* ev = &s240_ev[s240_nev];
            memset(ev, 0, sizeof *ev);
            ev->data = p;
            c240_init_train(ev, i);
            if (first) { first = 0; ev->flags |= 0x400; }
            ev->next = s240_nev + 1;
            s240_nev++;
        }
        s240_ev[s240_nev - 1].next = -1;                  /* chains link only inside a train for the timer walk */
        do { } while ((uint32_t)*++p + 0x80000000u > 1u); /* to this train's WRAP / CYCLE (Driver 2: unsigned compare) */
    }
}
/* C268 #87: event.c TriggerEvent(0 / 1), GameLevel 0 = the mission El train (M3 'Train pursuit' calls 1 through its event
 * target T1). missionTrain[i] = { engine = the first train's engine (missionTrain[0 / 1].engine = &event[cEvents] at the
 * trains' setup), node = ElTrainData + 4 / + 7, cornerSpeed, initialStraightSpeed, finalStraightSpeed, start, startDir }:
 * the engine gets flags 0x180 (0x100 = held at the next station: its timer never counts down; 0x80's speed ramp is dead
 * code in StepPathEvent, speed = data[1]), every carriage of that train: position (nodePos, start + k x +-1600) along the
 * node's axis, node, data = the missionTrain speeds, timer 0, flags 0x3000, SetElTrainRotation. Stage > 0 (timer = 1 =
 * leave the station) is not used by Chicago's missions and not ported. The trigger frame comes from the mission state
 * (u2_train_trigger, chicago/u2/u2_plugin.c): StepEvents runs before HandleMission, so it applies before the next step. */
static const int32_t c240_mtrain[2][5] = { { 100, 150, 200, 289051, 32768 }, { 125, 145, 215, -204500, 0 } };
static const int c240_mtrain_node[2] = { 4, 7 };
static int u2_train_trigger(int* id, int32_t* frame, int32_t* adv);   /* chicago/u2/u2_plugin.c (included later) */
static void c240_step_path(int idx);
static void c240_mission_train(int i, int32_t adv) {
    if (i < 0 || i > 1 || s240_nev <= 0) return;
    const int32_t* node = &c240_eltrain_src[c240_mtrain_node[i]];
    int32_t start = c240_mtrain[i][3], offset = (node[0] - start > -1) ? 1600 : -1600;
    s240_ev[0].flags |= 0x180;
    int k = 0, loop = 0;
    do {
        C240Ev* e = &s240_ev[k];
        int32_t nodePos = node[0] == C240_PATH_STATION ? node[-1] : node[1];
        if (c240_mtrain[i][4] == 0x8000) { e->flags |= (int16_t)0x8000; e->x = nodePos; e->z = start + loop * offset; }
        else { e->flags &= (int16_t)~0x8000; e->z = nodePos; e->x = start + loop * offset; }
        e->node = node; e->data = c240_mtrain[i]; e->timer = 0;
        e->flags &= (int16_t)~0x7000; e->flags |= 0x3000;
        c240_set_rot(e);
        loop++;
        k = e->next;
    } while (k >= 0 && k < s240_nev && (s240_ev[k].flags & 0x400) == 0);
    /* #87: triggered by a skipped cutscene's CutsceneEvent: Driver 2 ran it for the cutscene's length before the mission
     * went on - this train's events stepped that often now (the engine first: its step sets the carriages' speed) */
    for (int32_t f = 0; f < adv && f < 4000; f++) {
        int q = 0;
        do { c240_step_path(q); q = s240_ev[q].next; } while (q >= 0 && q < s240_nev && (s240_ev[q].flags & 0x400) == 0);
    }
}
static int s240_mt_id = 0; static int32_t s240_mt_f = -1, s240_mt_adv = 0;   /* the mission train trigger in effect */
static void c240_step(int32_t cam) {                      /* one StepEvents for frame 'cam' */
    if (s240_mt_id && cam == s240_mt_f + 1) c240_mission_train(s240_mt_id - 1, s240_mt_adv);
    for (int k = 0; k < s240_nev; k++) c240_step_path(k);
    if ((cam & 0x1F) == 0) {                              /* Ferris wheel speed */
        if ((s240_fw_active & 1) == 0) { s240_fw_active += 2; if (s240_fw_active == 30) s240_fw_active = 31; }
        else { s240_fw_active -= 2; if (s240_fw_active == -1) s240_fw_active = 0; }
    }
    s240_fw_rot = (s240_fw_rot - s240_fw_active) & 4095;
}

/* ---- Driver 1 event records for the trains ---- */
#define C240_EV_SIZE 0x3Cu
static uint32_t s240_mem;                                 /* guest: list (40 words) + records + name + path */
static uint32_t s240_list_addr, s240_rec_addr, s240_orig_list;
static uint32_t s240_listsz = 160u; static int s240_cap = 32;   /* #89: the record block's list size / record capacity */
static int s240_installed, s240_visible;
/* C268 #87: up to 8 extra static records after the trains (Driver 2's M7 multicar LORRY trucks, chicago/u2/u2_trucks.c),
 * listed only while CHI_U2=1 and CHI_U2_BRIDGES=1 (no list change otherwise: c190 stays exact) */
#define C240_NEXTRA 8
static int s240_nextra;
static int c240_extra_wanted(void) {
    static int v = -1;
    if (v < 0) { const char* a = getenv("CHI_U2"); const char* b = getenv("CHI_U2_BRIDGES"); const char* c = getenv("CHI_U2_TRUCKS");
                 v = a && *a == '1' && b && *b == '1' && !(c && *c == '0'); }
    static int w = -1;                                    /* C268 #89: Havana / Vegas / Rio mission records (u2_events2.c) */
    if (w < 0) { const char* a = getenv("CHI_U2"); const char* d = getenv("CHI_U2_EVENTS2"); w = a && *a == '1' && !(d && *d == '0'); }
    return v || (w && s_assets_city > 0);
}
static int u2e2_records_wanted(void);                     /* C268 #89 (u2_events2.c): a D2 mission there draws event records */
static int c512_on(void);                                 /* C512 (#177): Las Vegas' parked trains (below) */
static void c512_frame(void);
static void c580_frame(void);                             /* C580 (#192): the Las Vegas monorail (below) */
static int c590_foam_wanted(int city);                    /* C590 (#195, chicago/c590/c590_dormant.c): the boat foam (CHI_C590_FOAM) */
static void c590_foam_frame(int city);
static void c240_install(int on) {
    const uint32_t tab = 0x80089E84u + 4u * 3u;           /* the D2 slot runs as CITY 3 */
    if (on && !s240_installed) {
        /* C268 #89: outside Chicago (no trains) only 13 records (M22 train, detonators, helicopter): the plugin guest pool is
         * nearly full in Las Vegas (C204's Tanner block failed after the full 2.1 KB block); Chicago needs the full one */
        static uint32_t cap;
        uint32_t want = s240_nev ? 32u : 13u;
        if (s240_mem && cap < want) { s240_mem = 0; }      /* a small block cannot hold Chicago's trains: a new one */
        if (!s240_mem) {
            uint32_t lsz = (8u + want + 2u) * 4u;
            s240_mem = psx_mod_alloc_guest_memory(lsz + want * C240_EV_SIZE + 64u, 16u);
            cap = s240_mem ? want : 0u;
            s240_listsz = lsz;
            if (!s240_mem) fprintf(stdout, "driver.chicago: C240 no guest memory for %u event records\n", (unsigned)want);
        }
        if (!s240_mem) return;
        s240_cap = (int)cap;
        s240_list_addr = s240_mem; s240_rec_addr = s240_mem + s240_listsz;
        uint32_t name = s240_rec_addr + cap * C240_EV_SIZE, path = name + 16u;
        static const char nm[8] = "ELTRAIN";
        for (uint32_t k = 0; k < 8u; k += 4u) psx_mod_write_word(name + k, (uint32_t)(uint8_t)nm[k] | (uint32_t)(uint8_t)nm[k + 1] << 8 |
                                                                  (uint32_t)(uint8_t)nm[k + 2] << 16 | (uint32_t)(uint8_t)nm[k + 3] << 24);
        for (uint32_t k = 0; k < 32u; k += 4u) psx_mod_write_word(path + k, 0u);
        s240_orig_list = psx_mod_read_word(tab);
        uint32_t n = 0, a = s240_orig_list;
        while (a && n < 8u) { uint32_t e = psx_mod_read_word(a + 4u * n); if (!e) break; psx_mod_write_word(s240_list_addr + 4u * n, e); n++; }
        for (int k = 0; k < s240_nev && n < 39u; k++, n++) {
            uint32_t r = s240_rec_addr + C240_EV_SIZE * (uint32_t)k;
            for (uint32_t o = 0; o < C240_EV_SIZE; o += 4u) psx_mod_write_word(r + o, 0u);
            psx_mod_write_word(r, path);
            psx_mod_write_word(r + 0xCu, name);
            psx_mod_write_word(s240_list_addr + 4u * n, r);
        }
        s240_nextra = 0;
        for (int k = s240_nev; c240_extra_wanted() && k < s240_cap && k < s240_nev + (s240_nev ? C240_NEXTRA : 16) && n < 39u; k++, n++) {   /* #89: 13 without trains */
            uint32_t r = s240_rec_addr + C240_EV_SIZE * (uint32_t)k;   /* #87: hidden (flags 0) until c240_extra_set */
            for (uint32_t o = 0; o < C240_EV_SIZE; o += 4u) psx_mod_write_word(r + o, 0u);
            psx_mod_write_word(r, path);
            psx_mod_write_word(r + 0xCu, name);
            psx_mod_write_word(s240_list_addr + 4u * n, r);
            s240_nextra++;
        }
        psx_mod_write_word(s240_list_addr + 4u * n, 0u);
        psx_mod_write_word(tab, s240_list_addr);
        s240_installed = 1;
    } else if (!on && s240_installed) {
        psx_mod_write_word(tab, s240_orig_list);
        s240_installed = 0; s240_visible = 0;
    }
}
/* C269 (Infrastructure #74 08.11.): the swapped city-3 list must not outlive the Chicago level. Driver 1's InitEvents
 * FUN_8003181C (called from the LEV lump loop 0x80022468 right after the car models FUN_800527BC -> 0x8003BBF8, and again
 * from the level init 0x80022C88) looks every record's model name up in the NEW level; Havana / LA have no ELTRAIN -> the
 * 'Model %s was not found' trap loop (#73: Chicago -> quit -> Havana / LA never left the loading screen). c240_frame only
 * put the original back at the next GlobalTimeStep in another city, i.e. after that InitEvents. Now the original goes back
 * (a) every vblank while Driver 1 is in its frontend (gInFrontend 0x800967C8 = 1: quit, game over -> quit, replay end,
 * Undercover / Driving Games screens, city change via the menus), (b) at the car-model load 0x8003BBF8 of EVERY level
 * (pack_model_entry; before both InitEvents calls: restart / retry / a direct level change), (c) at GlobalTimeStep in
 * another city (as before). Chicago reinstalls at its first GlobalTimeStep (after InitEvents, as on a fresh load), and
 * the trains are re-simulated from the level start (s240_cam -1). */
static void c240_level_end(void) {
    if (s240_installed) c240_install(0);
    s240_cam = -1;
}
#define C240_ELTRAIN 1158u                               /* D2 Chicago model ELTRAIN (ids kept by the converter) */
/* #62: the trains show only when the level carries ELTRAIN's own textures (converter CHI_C240_EVTEX=1): every textured
 * polygon's texture must be named ELTRAIN / _NDER in Driver 1's texture tables (GetTextureDetails 0x80052240: names
 * *0x80097568, pages *0x8009755C, details count 0x800BE2F8[page], details 0x800BE508[page] = {id, name offset, x, y, w, h}).
 * An older level (textures dropped: every polygon on the first remap entry, grey / pink trains) keeps the El empty. */
/* C753 (Infrastructure #276, user probe 67 29.11.: 'the El train and its sound are gone' in M2's end cutscene, M3 and free ride
 * Chicago). Cause: C651_UNDER (#217, converter, in the levels since var_m60) drops C240's _NDER copy and points ELTRAIN's 4
 * bottom polygons at the car set's resident UNDER (page 6) -> this guard saw 'UNDER', not ELTRAIN / _NDER, and kept every El
 * record empty (model 0, flags 0: no train, no rumble, no M3 mission train). CHI_C753=1 (runtime, default OFF): 'UNDER' counts
 * as one of the train's own textures (Driver 2: ELTRAIN's bottom = the city's UNDER texture as well). Guest data only. */
static int c753_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C753"); v = e && *e == '1'; } return v; }
static int c240_textured(uint32_t mdl) {
    static uint32_t last_mdl, last_names; static int last_ok;
    uint32_t names = psx_mod_read_word(0x80097568u);
    if (mdl == last_mdl && names == last_names) return last_ok;
    last_mdl = mdl; last_names = names; last_ok = 0;
    static const uint8_t sz[32] = { 8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0, 12, 12, 12, 16, 20, 20, 24, 24 };
    uint32_t npages = psx_mod_read_word(0x8009755Cu), np = psx_mod_read_half(mdl + 14u), q = psx_mod_read_word(mdl + 20u);
    if (!names || npages > 64u || !np || np > 512u || (q & 0x1FFFFFFFu) < 0x10000u || (q & 0x1FFFFFFFu) >= 0x200000u) return 0;
    int textured = 0;
    for (uint32_t k = 0; k < np; k++) {
        uint32_t t = psx_mod_read_byte(q) & 31u;
        if (!sz[t]) return 0;
        if (t == 4u || t == 5u || t == 7u || t == 9u || t == 10u || t == 11u || t == 17u || (t >= 20u && t <= 23u)) {
            uint32_t pg = psx_mod_read_byte(q + 1u), tx = psx_mod_read_byte(q + 2u);
            if (pg >= npages || tx >= psx_mod_read_word(0x800BE2F8u + 4u * pg)) return 0;
            uint32_t no = psx_mod_read_half(psx_mod_read_word(0x800BE508u + 4u * pg) + 8u * tx + 2u);
            char nm[8];
            for (uint32_t c = 0; c < 8u; c++) nm[c] = (char)psx_mod_read_byte(names + no + c);
            if (memcmp(nm, "ELTRAIN", 8) != 0 && memcmp(nm, "_NDER", 6) != 0 && !(c753_on() && memcmp(nm, "UNDER", 6) == 0)) return 0;
            textured++;
        }
        q += sz[t];
    }
    last_ok = textured > 0;
    return last_ok;
}
static void c240_write_trains(void) {
    double sc = (double)s_d2sf_scale / 65536.0;
    uint32_t mdl = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * C240_ELTRAIN);
    int ok = mdl && (mdl & 0x1FFFFFFFu) >= 0x10000u && (mdl & 0x1FFFFFFFu) < 0x200000u && c999_real(C240_ELTRAIN, mdl) && c240_textured(mdl);
    static int ys = 0, ro = -1;
    if (!ys) { const char* e = getenv("CHI_C240_YSIGN"); ys = e && *e == '-' ? -1 : 1; }
    if (ro < 0) { const char* e = getenv("CHI_C240_ROT"); ro = e && *e ? atoi(e) & 4095 : 3072; }   /* D2 yaw -> Driver 1 +0x22 */
    for (int k = 0; k < s240_nev; k++) {
        const C240Ev* ev = &s240_ev[k];
        uint32_t r = s240_rec_addr + C240_EV_SIZE * (uint32_t)k;
        psx_mod_write_word(r + 0x10u, ok ? mdl : 0u);
        psx_mod_write_word(r + 0x14u, (uint32_t)((int32_t)lround(ev->x * sc) + s_d2sf_offx));
        psx_mod_write_word(r + 0x18u, (uint32_t)((int32_t)lround(ev->y * sc) * ys));
        psx_mod_write_word(r + 0x1Cu, (uint32_t)((int32_t)lround(ev->z * sc) + s_d2sf_offz));
        psx_mod_write_word(r + 0x20u, (uint32_t)(uint16_t)((ev->rotation + ro) & 4095) << 16);   /* +0x20 x 0, +0x22 y */
        psx_mod_write_word(r + 0x24u, (uint32_t)C240_ELTRAIN << 16);                              /* +0x24 z 0, +0x26 */
        psx_mod_write_half(r + 0x28u, (uint16_t)C240_ELTRAIN);
        psx_mod_write_word(r + 4u, ok ? 0x01000400u : 0u);
        {   static int tp = -1; if (tp < 0) { const char* e = getenv("CHI_C240_TESTPOS"); tp = e && *e == '1'; }
            if (tp && k == 0) {                          /* test aid: carriage 0 in front of the player (draw check) */
                int32_t px = (int32_t)psx_mod_read_word(0x8009B0BCu), pz = (int32_t)psx_mod_read_word(0x8009B0C4u);
                uint32_t h = psx_mod_read_word(0x8009B0A4u + 0xF8u) & 4095u;
                psx_mod_write_word(r + 0x14u, (uint32_t)(px + (4000 * d2sf_rsin((int32_t)h) >> 12)));
                psx_mod_write_word(r + 0x18u, (uint32_t)(getenv("CHI_C240_TESTY") ? atoi(getenv("CHI_C240_TESTY")) : -600));
                psx_mod_write_word(r + 0x1Cu, (uint32_t)(pz + (4000 * d2sf_rcos((int32_t)h) >> 12)));
            }
        }
    }
    s240_visible = ok;
}

/* cull_objects 0x8002C5F0 entry (C235's hook): Driver 1's DrawEvents tests an event with a fixed radius 800 (a0 = the
 * record's position +0x14); a carriage is ~2100 long, so it dropped while still half on screen. Driver 2 (DrawEvents ->
 * FrustrumCheck(&ev->position, model->bounding_sphere)) uses the model's bounding sphere: a1 = ELTRAIN's (header +8). */
static int c240_cull_record(struct CPUState* cpu) {
    if (!s240_installed) return 0;
    uint32_t d = ((cpu->gpr[4] & 0x1FFFFFFFu) - (s240_rec_addr & 0x1FFFFFFFu) - 0x14u) & 0x1FFFFFFFu;
    if (d < C240_EV_SIZE * (uint32_t)(s240_nev + s240_nextra) && d % C240_EV_SIZE == 0u) {
        uint32_t mdl = psx_mod_read_word(s240_rec_addr + (d < C240_EV_SIZE * (uint32_t)s240_nev ? 0u : d) + 0x10u);   /* #87: extras: own model */
        int32_t bs = mdl ? (int16_t)psx_mod_read_half(mdl + 8u) : 0;   /* MODEL +8 bounding_sphere */
        if (bs > 800) cpu->gpr[5] = (uint32_t)bs;
        return 1;
    }
    return 0;
}

/* C244 (Infrastructure #93 10.11.): Havana's two extra FERRY placements, D2 (315750, 130740) / (315723, 135960) = the ends of
 * ferry 2 (HavanaFerryData[9] / [10] / [11]), are level-100 sub-list objects. Driver 2 never draws a cell's 0x4000 | level
 * lists in play (REDRIVER2 cell.c GetFirstPackedCop: level -1 stops at the first 0x4000 header); its one free-roam ferry is the
 * event SetUpEvents makes from HavanaFerryData[3] / [4] (event.c, GameLevel 1: (425555, -452)) = our first stand-in. Our cells
 * list the other two like any object (drawn + bobbing via C240, colliding). Fix: outside a Driver 2 mission (Take a Ride) their
 * cell-list entries (heads 0x800970E0, list 0x800970D4 {object, next}) in the 3 x 3 cells around each placement are unlinked
 * every frame = neither Driver 1's cell draw loop nor CheckScenaryCollisions sees them (draw + collision, per placement; the
 * model stays untouched); a region reload rebuilds the lists from the level (unlinked again the next frame). A U2 mission
 * (s_u2_run) keeps them for #89's ferry 2 events. Guest data writes only (PS1-native: a short list walk).
 * CHI_C244 runtime (default ON since #93's c244_ferries A/B 10.11.; =0 off). Test aid CHI_C244_LOG=1. */
static int32_t u2e2_cell_of(int32_t x, int32_t z, int* q, int32_t* reg, int* loaded);   /* u2_events2.c (#89) */
static void u2e2_unlink(int32_t c, uint32_t e);
static int u2_on(void);
static int s_u2_run;                                      /* u2_plugin.c (tentative definition, the same object) */
static int c244_switch(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C244"); on = !(e && *e == '0'); }   /* default ON (#93 10.11., c244_ferries A/B); =0 off */
    return on;
}
static void c244_frame(void) {
    if (!c244_switch() || !chicago_active() || s_assets_city != 1 || !s_d2sf || s_d2sf_scale <= 0) return;
    if (u2_on() && s_u2_run) return;                      /* a Driver 2 mission: the stand-ins are #89's ferry 2 */
    static const int32_t pos[2][2] = { { 315750, 130740 }, { 315723, 135960 } };
    uint32_t heads = psx_mod_read_word(0x800970E0u), lst = psx_mod_read_word(0x800970D4u), objs = psx_mod_read_word(0x80097108u);
    if ((heads & 0x1FFFFFFFu) < 0x10000u || (lst & 0x1FFFFFFFu) < 0x10000u || (objs & 0x1FFFFFFFu) < 0x10000u) return;
    int n = 0;
    for (int p = 0; p < 2; p++) {
        int32_t hx = (int32_t)(((int64_t)pos[p][0] * s_d2sf_scale) >> 16) + s_d2sf_offx;
        int32_t hz = (int32_t)(((int64_t)pos[p][1] * s_d2sf_scale) >> 16) + s_d2sf_offz;
        for (int dx = -1; dx <= 1; dx++) for (int dz = -1; dz <= 1; dz++) {
            int q, ld; int32_t reg, c = u2e2_cell_of(hx + 3000 * dx, hz + 3000 * dz, &q, &reg, &ld);
            if (c < 0 || !ld) continue;
            uint32_t k = psx_mod_read_half(heads + 2u * (uint32_t)c);
            for (int g = 0; k != 0xFFFFu && g < 0x400; g++) {
                uint32_t nx = psx_mod_read_half(lst + 4u * k + 2u), ob = objs + 16u * psx_mod_read_half(lst + 4u * k);
                if ((psx_mod_read_word(ob + 12u) >> 16) == 1476u &&
                    labs((int32_t)psx_mod_read_word(ob) - hx) < 1500 && labs((int32_t)psx_mod_read_word(ob + 8u) - hz) < 1500) {
                    u2e2_unlink(c, k); n++;
                }
                k = nx;
            }
        }
    }
    static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_C244_LOG"); lg = e && *e == '1'; }
    if (lg && n) fprintf(stdout, "driver.chicago: C244 f%d unlinked %d FERRY listing(s)\n", (int)psx_mod_read_word(0x800970D8u), n);
}

static void c737_cars_frame(void);   /* C737 r2 (#283): cars on the Havana ferry deck (below) */
/* GlobalTimeStep entry: bring the state to this frame, show the trains */
static void c240_frame(void) {
    c244_frame();                                         /* C244 #93: Havana's mission-only FERRY stand-ins out of free roam */
    int city = c240_city();
    int keep = city > 0 && c240_extra_wanted() && (u2e2_records_wanted() || (city == 2 && c512_on()) || c590_foam_wanted(city));   /* C268 #89: Vegas / Rio mission records only; C512 (#177): Vegas' parked trains */   /* C268 #89: Vegas / Rio mission records only; C512 (#177): Vegas' parked trains */
    if (city != 0 && s240_installed && !keep) c240_install(0);
    if (city < 0) { s240_cam = -1; return; }
    if (keep && !s240_installed) { s240_nev = 0; c240_install(1); }
    int32_t fc = (int32_t)psx_mod_read_word(0x800970D8u);
    {   static int32_t frz = -2;                          /* test aid CHI_C240_FREEZE=N: the events stay at frame N */
        if (frz == -2) { const char* e = getenv("CHI_C240_FREEZE"); frz = e && *e ? atoi(e) : -1; }
        if (frz >= 0 && fc > frz) fc = frz;
    }
    if (city == 2) c512_frame();                          /* C512 (#177): Driver 2's two parked TRAIN carriages (records + EventCop) */
    if (city == 2) c580_frame();                          /* C580 (#192): REDRIVER2's moving Luxor monorail (its 2 stand-ins relinked) */
    if (city == 1 || city == 3) c590_foam_frame(city);    /* C590 (#195): Driver 2's foam under the bobbing ferry / boat (CHI_C590_FOAM) */
    if (city != 0) { s240_cam = fc; if (city == 1) c737_cars_frame(); return; }   /* the boats are a function of CameraCnt only; C737 r2 */
    {   int id = 0; int32_t tf = -1;                       /* #87: a mission train trigger (new / gone after a rewind) */
        int32_t adv = 0;
        if (!u2_train_trigger(&id, &tf, &adv)) { id = 0; tf = -1; adv = 0; }
        if (id != s240_mt_id || tf != s240_mt_f || adv != s240_mt_adv) {
            if (s240_cam > tf || id != s240_mt_id) s240_cam = -1;   /* re-simulate from the level start with it */
            s240_mt_id = id; s240_mt_f = tf; s240_mt_adv = adv;
        }
    }
    if (s240_cam < 0 || fc < s240_cam || !s240_nev) { c240_setup(); s240_cam = 0; c240_step(0); }
    int guard = 0;
    while (s240_cam < fc && guard++ < 200000) c240_step(++s240_cam);
    c240_install(1);
    if (s240_installed) c240_write_trains();
    static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_C240_LOG"); lg = e && *e == '1'; }
    if (lg && (fc % 150) == 0)
        fprintf(stdout, "driver.chicago: C240 f%d train0 D2 (%d %d) rot %d flags %04x timer %d | wheel rot %d active %d\n", (int)fc,
                (int)s240_ev[0].x, (int)s240_ev[0].z, (int)s240_ev[0].rotation, (unsigned)(uint16_t)s240_ev[0].flags,
                (int)s240_ev[0].timer, s240_fw_rot, s240_fw_active);
}

/* C268 #87: extra record k (model pointer mdl, 0 = hidden; D1 position; D2 rotation; model index); written every frame
 * by u2_trucks.c after c240_frame */
static void c240_extra_set(int k, uint32_t mdl, int32_t x, int32_t y, int32_t z, int32_t rot_d2, uint16_t idx) {
    if (!s240_installed || k < 0 || k >= s240_nextra) return;
    static int ro = -1;
    if (ro < 0) { const char* e = getenv("CHI_U2_TRUCKROT"); ro = e && *e ? atoi(e) & 4095 : 0; }   /* D2 yaw -> +0x22 (test aid) */
    uint32_t r = s240_rec_addr + C240_EV_SIZE * (uint32_t)(s240_nev + k);
    psx_mod_write_word(r + 0x10u, mdl);
    psx_mod_write_word(r + 0x14u, (uint32_t)x);
    psx_mod_write_word(r + 0x18u, (uint32_t)y);
    psx_mod_write_word(r + 0x1Cu, (uint32_t)z);
    psx_mod_write_word(r + 0x20u, (uint32_t)(uint16_t)((rot_d2 + ro) & 4095) << 16);
    psx_mod_write_word(r + 0x24u, (uint32_t)idx << 16);
    psx_mod_write_half(r + 0x28u, idx);
    psx_mod_write_word(r + 4u, mdl ? 0x01000400u : 0u);
}

/* C512 (Infrastructure #177, 18.11., user probe 54 snap 42: 'Las Vegas railways: the trains at the start / end of the tracks
 * should fill the holes and block the entry, also in free ride'): Driver 2 (REDRIVER2 event.c SetUpEvents, GameLevel 2) always
 * sets up two TRAIN carriages parked at VegasParkedTrains (x -68855, z 975520 / 792317, y -734, rotation 0, flags 0x302 = held
 * + EventCop collision, VisibilityLists add): the two tunnel mouths of the railway are closed by a carriage in free ride and in
 * every mission; only M22's TriggerEvent(0) sets them moving (VegasTrainData, our U2State vt_on). Ours drew no train outside
 * M22's run. Here, in Las Vegas while no moving train runs: C240 extra records 0 / 1 = the parked carriages (model 672 TRAIN,
 * Driver 1's event drawer, as #89's M22 train) + Driver 1's EventCop entries (pad 0: they block cars; Tanner is not killed -
 * Driver 2's objcoll kills only on the moving train's pad). CHI_C512 (runtime, default OFF; =1 on). PS1 path: the same data
 * (2 fixed records + 2 EventCop words a frame) as guest data, no host-only part beyond C240's existing records (M8 note C240). */
static int u2e2_vegas_train_moving(void);                 /* u2_events2.c: M22's train is running (its records / cop own them) */
static int c512_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C512"); v = e && *e == '1'; }
    return v;
}
static void c512_frame(void) {
    if (!c512_on() || !s240_installed || u2e2_vegas_train_moving()) return;
    uint32_t m = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * 672u), a = m & 0x1FFFFFFFu;
    int ok = a >= 0x10000u && a < 0x200000u && c999_real(672u, m) && psx_mod_read_half(m + 0xCu) != 0 && psx_mod_read_half(m + 0xCu) <= 120u;
    static const int32_t pz[2] = { 975520, 792317 };
    int32_t x = (int32_t)(((int64_t)-68855 * s_d2sf_scale) >> 16) + s_d2sf_offx;
    int32_t y = (int32_t)(((int64_t)-734 * s_d2sf_scale) >> 16);
    uint32_t cnt = psx_mod_read_word(0x800971D0u);
    for (int k = 0; k < 2; k++) {
        int32_t z = (int32_t)(((int64_t)pz[k] * s_d2sf_scale) >> 16) + s_d2sf_offz;
        c240_extra_set(k, ok ? m : 0u, x, y, z, 3072, 672u);
        if (ok && cnt < 8u) {                              /* Driver 1's EventCop list (room for 8; the event stepper resets it) */
            uint32_t e = 0x800A7ABCu + 16u * cnt++;
            psx_mod_write_word(e, (uint32_t)x); psx_mod_write_word(e + 4u, (uint32_t)y); psx_mod_write_word(e + 8u, (uint32_t)z);
            psx_mod_write_word(e + 12u, (uint32_t)672 << 16);   /* pad 0, yang 0 */
        }
    }
    psx_mod_write_word(0x800971D0u, cnt);
    static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_C512_LOG"); lg = e && *e == '1'; }
    if (lg && (psx_mod_read_word(0x800970D8u) % 150u) == 0u)
        fprintf(stdout, "driver.chicago: C512 f%u TRAIN %08x ok %d parked at x %d z %d / %d, EventCop %u\n",
                (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)m, ok, (int)x,
                (int)((((int64_t)pz[0] * s_d2sf_scale) >> 16) + s_d2sf_offz), (int)((((int64_t)pz[1] * s_d2sf_scale) >> 16) + s_d2sf_offz), (unsigned)cnt);
}

/* C580 (Infrastructure #192, 20.11., user probe 55 snap 64 '005220': 'the Las Vegas train should move, it does in REDRIVER2'):
 * the train in the snapshot is the Luxor MONORAIL (D2 model 527). Driver 2 itself never moves it: its two MONORAIL placements
 * (D2 (-67518, -1150, -70870) and (-67518, -1150, -110866), yang 32) are level-100 event stand-ins that Driver 2 does not draw in
 * play; our cells keep them (C234), so they stood still at both stations. REDRIVER2 adds a moving monorail ('[A]', event.c
 * SetUpEvents GameLevel 2 'Init cut Vegas monorail': 2 events from VegasMonorailData {20, 70, 0x18000, -70500, -67510, -111000,
 * PATH_NODE_REVERSE, -70500, PATH_NODE_WRAP}, InitTrain type 1 (length 1850, height -1100, rotation 0), evt[0].flags |= 0x500;
 * StepPathEvent's '[A] completely custom code for Luxor Monorail' (data[2] & 0x10000): ease in / out by RSIN, 300-frame stops,
 * back and forth on z). User rule 21.11. (C590): Driver 2 content that exists but is switched off is turned on -> wanted (REDRIVER2's
 * path, cited). Ported here as a pure function of CameraCnt (re-simulated from the level start when the frame counter goes back,
 * as C240); drawn by moving the two stand-ins themselves (cell-list relink, see c580_frame below). Las Vegas only, free roam AND
 * missions. CHI_C580 (runtime, default OFF; =1 on). PS1 path: guest data writes only (M8: the simulation + relink as guest code,
 * like C240 / #89). Test aids: CHI_C580_LOG=1, CHI_C580_TESTZ=<D2 z> (hold the pair there). */
static int c580_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C580"); v = e && *e == '1'; }
    return v;
}
static const int32_t c580_data[9] = { 20, 70, 0x18000, -70500, -67510, -111000, C240_PATH_REVERSE, -70500, C240_PATH_WRAP };
typedef struct { int32_t x, z; int timer, flags, node; } C580Ev;   /* node = index into c580_data */
static C580Ev s580_ev[2];
static int32_t s580_cam = -1, s580_speed;
static void c580_setup(void) {                            /* SetUpEvents [A] monorail: InitTrain(&evt[i], i, 1), evt[0].flags |= 0x500 */
    for (int i = 0; i < 2; i++) {
        C580Ev* ev = &s580_ev[i];
        ev->node = 3; ev->timer = 0;
        ev->flags = (int16_t)(c580_data[2] | 0x2);        /* short: 0x8002 */
        const int32_t* to = &c580_data[ev->node];
        int32_t mv = (to[2] == C240_PATH_STATION ? to[3] - to[0] : to[2] - to[0]) >> 31;
        if (ev->flags & 0x8000) { ev->z = to[0] + ((i * 1850 ^ mv) - mv); ev->x = to[1]; }
        else                    { ev->x = to[0] + ((i * 1850 ^ mv) - mv); ev->z = to[1]; }
    }
    s580_ev[0].flags |= 0x500;
    s580_speed = 0;
}
static void c580_step_one(int idx) {                     /* StepPathEvent, the data[2] & 0x10000 part + the timer head */
    C580Ev* ev = &s580_ev[idx];
    if (ev->timer != 0) {
        if (ev->timer == 1) {
            ev->timer--;
            int fl, k = idx;
            do {                                          /* (no NextNode for the monorail) */
                fl = s580_ev[k].flags;
                k = k == 0 ? 1 : -1;                      /* evt[0].next = evt[1], evt[1].next = NULL */
                if (k < 0) { s580_speed = 0; return; }
            } while (s580_ev[k].flags == (fl & ~0x400));
        } else if (!(ev->flags & 0x100)) ev->timer--;
        s580_speed = 0;
        return;
    }
    int flags = ev->flags;
    if (s580_speed == 0 && (flags & 0x400) == 0) return;
    const int32_t *from = &c580_data[ev->node], *to = &from[2], *i = &from[0];
    int32_t* curr = (flags & 0x8000) ? &ev->z : &ev->x;
    int32_t d = *to - *curr, dir = d < 0 ? -1 : 1, d1;
    d = d < 0 ? -d : d;
    d1 = *curr - *i; d1 = d1 < 0 ? -d1 : d1;
    if (d1 > d) d1 = d;
    d = *curr - *i; d = d < 0 ? -d : d;
    if (d <= d1) d1 = d;
    if (ev->flags & 0x400) s580_speed = c580_data[1];
    if ((d1 < 6000 && d1 < 8048) && (ev->flags & 0x400))
        s580_speed = c580_data[0] + (s580_speed - c580_data[0]) * d2sf_rsin(((d1 - 2048) * 1024) / 8048) / 4096;
    *curr += s580_speed * dir;
    int32_t dist = (*to - *curr) * dir;
    if (dist < (-dir) * 2048 && (ev->flags & 0x400)) {
        for (int k = idx; k >= 0 && k < 2; k = k == 0 ? 1 : -1) {
            C580Ev* e = &s580_ev[k];
            e->flags &= ~0x100;
            e->timer = 300;
            do {                                          /* manually advance node */
                e->node += 1;
                if (c580_data[e->node + 2] == C240_PATH_WRAP) { e->node = 3; break; }
            } while (c580_data[e->node + 2] == C240_PATH_WRAP || c580_data[e->node + 2] == C240_PATH_REVERSE);
        }
    }
}
/* C580 drawing (#192 round 2, 21.11.; user rule C590: Driver 2 content that exists but is switched off gets turned on): Driver 1's
 * event drawer draws nothing for MONORAIL (a spooled area model with the area texture remap) and a resident copy crashed it, so
 * the two level-100 stand-ins themselves ARE the carriages, the way #89 moves the Havana / Rio boats (u2_events2.c
 * u2e2_boat_relink): each stand-in's cell object (0x80097108 + 16 o: x y z, yang | model) gets its carriage's z every frame and
 * its cell-list entry (0x800970D4 + 4 e: object, next) is relinked into the list of the cell under the carriage, so Driver 1's
 * own cell loop (per-cell PVS) draws it there with the static look (same model, area textures, yang, height). The whole track
 * (D1 cells z 97..117, x 242) lies in ONE region (8, 3) = both stand-ins' home region: an entry never leaves its home slot
 * (checked every frame). Its other listings (C314 span: every cell its circle reaches) are unlinked. A region reload rebuilds the
 * lists (objects back home): the entry is no longer in our cell -> found again at home. Model check as #89: the pointer / vertex
 * count must stay the ones found at home. Guest data writes only (PS1-native in form; M8: the CameraCnt simulation + this
 * relink as guest code, like C240 / #89). */
typedef struct { int ok; uint32_t e, o, mdl, nv; int32_t c, reg; } C580Rel;
static C580Rel s580_rel[2];
static int u2e2_list_has(int32_t c, uint32_t e);           /* u2_events2.c (#89) */
static void u2e2_link(int32_t c, uint32_t e);
static int c580_find(int k, int32_t hx, int32_t hz) {      /* stand-in k (model 527) around D1 (hx, hz); one listing kept */
    uint32_t heads = psx_mod_read_word(0x800970E0u), lst = psx_mod_read_word(0x800970D4u), objs = psx_mod_read_word(0x80097108u);
    if ((heads & 0x1FFFFFFFu) < 0x10000u || (lst & 0x1FFFFFFFu) < 0x10000u || (objs & 0x1FFFFFFFu) < 0x10000u) return 0;
    C580Rel* r = &s580_rel[k];
    int found = 0;
    for (int dx = -1; dx <= 1; dx++) for (int dz = -1; dz <= 1; dz++) {
        int q, ld; int32_t reg, c = u2e2_cell_of(hx + 3000 * dx, hz + 3000 * dz, &q, &reg, &ld);
        if (c < 0 || !ld) continue;
        uint32_t e = psx_mod_read_half(heads + 2u * (uint32_t)c);
        for (int g = 0; e != 0xFFFFu && g < 0x400; g++) {
            uint32_t nx = psx_mod_read_half(lst + 4u * e + 2u), o = psx_mod_read_half(lst + 4u * e), ob = objs + 16u * o;
            if ((psx_mod_read_word(ob + 12u) >> 16) == 527u && (k == 0 || !s580_rel[0].ok || o != s580_rel[0].o) &&
                labs((int32_t)psx_mod_read_word(ob) - hx) < 3000 && labs((int32_t)psx_mod_read_word(ob + 8u) - hz) < 3000) {
                if (!found) { r->e = e; r->o = o; r->c = c; r->reg = reg; found = 1; }
                else if (o == r->o) u2e2_unlink(c, e);          /* a second listing of the same object (C314 span) */
            }
            e = nx;
        }
    }
    if (found) {
        uint32_t m = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * 527u);
        r->mdl = m; r->nv = c999_real(527u, m) && (m & 0x1FFFFFFFu) >= 0x10000u && (m & 0x1FFFFFFFu) < 0x200000u ? psx_mod_read_half(m + 0xCu) : 0;
    }
    r->ok = found;
    return found;
}
static int32_t c616_cell_with(uint32_t e) {               /* C616: the loaded cell whose list holds entry e, -1 = none */
    int32_t N = (int32_t)psx_mod_read_word(0x8009733Cu);
    for (int32_t c = 0; c < 4 * N * N; c++) if (u2e2_list_has(c, e)) return c;
    return -1;
}
static void c580_frame(void) {
    if (!c580_on() || !s_d2sf || s_d2sf_scale <= 0) return;
    int32_t fc = (int32_t)psx_mod_read_word(0x800970D8u);
    if (s580_cam < 0 || fc < s580_cam) { c580_setup(); s580_cam = 0; c580_step_one(0); c580_step_one(1); }
    int guard = 0;
    while (s580_cam < fc && guard++ < 200000) { s580_cam++; s580_speed = 0; c580_step_one(0); c580_step_one(1); }   /* the parked TRAINs (held, timer 2) run first in Driver 2's list: speed 0 */
    static const int32_t home[2] = { -70870, -110866 };   /* D2 z of the two stand-ins (x -67518) */
    uint32_t objs = psx_mod_read_word(0x80097108u), lst = psx_mod_read_word(0x800970D4u);
    uint32_t m = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * 527u);
    static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_C580_LOG"); lg = e && *e == '1'; }
    static int32_t tzt = 1; if (tzt == 1) { const char* e = getenv("CHI_C580_TESTZ"); tzt = e && *e ? atoi(e) : 0; }   /* test aid: hold at D2 z */
    static uint32_t g616; int re616 = c616_new(&g616, 2);
    if (re616)                                                /* C616 (2): after a rewind the carriages are listed where the restored frame had them */
        for (int k = 0; k < 2; k++) if (s580_rel[k].ok) s580_rel[k].c = c616_cell_with(s580_rel[k].e);
    for (int k = 0; k < 2; k++) {
        C580Rel* r = &s580_rel[k];
        int32_t hx = (int32_t)(((int64_t)-67518 * s_d2sf_scale) >> 16) + s_d2sf_offx;
        int32_t hz = (int32_t)(((int64_t)home[k] * s_d2sf_scale) >> 16) + s_d2sf_offz;
        int32_t z2 = tzt ? tzt - 1850 * k : s580_ev[k].z;
        int32_t tz = (int32_t)(((int64_t)z2 * s_d2sf_scale) >> 16) + s_d2sf_offz;
        if (r->ok) {                                       /* still our entry / object, still listed where we put it? */
            int alive = psx_mod_read_half(lst + 4u * r->e) == r->o && (psx_mod_read_word(objs + 16u * r->o + 12u) >> 16) == 527u;
            if (!alive || (r->c >= 0 && !u2e2_list_has(r->c, r->e))) r->ok = 0;   /* region reloaded: lists rebuilt */
            if (r->ok && r->c < 0)                         /* hidden (unlinked): back in a home cell = the lists were rebuilt */
                for (int dx = -1; dx <= 1 && r->ok; dx++) for (int dz = -1; dz <= 1 && r->ok; dz++) {
                    int q2, ld2; int32_t reg2, hc = u2e2_cell_of(hx + 3000 * dx, hz + 3000 * dz, &q2, &reg2, &ld2);
                    if (hc >= 0 && ld2 && u2e2_list_has(hc, r->e)) r->ok = 0;
                }
        }
        if (!r->ok && !c580_find(k, hx, hz) && !(re616 && c580_find(k, hx, tz))) continue;
        /* the area model must be MONORAIL's own data now (pointer valid and its signature: 48 vertices, 52 polygons; the table
         * entry is the 'not loaded' marker 0x9F082000 while its area is out) */
        int model_ok = (m & 0x1FFFFFFFu) >= 0x10000u && (m & 0x1FFFFFFFu) < 0x200000u && psx_mod_read_half(m + 0xCu) == 48u &&
                       psx_mod_read_half(m + 0xEu) == 52u;
        uint32_t ob = objs + 16u * r->o;
        int q, ld; int32_t reg, t = u2e2_cell_of((int32_t)psx_mod_read_word(ob), tz, &q, &reg, &ld);
        if (!model_ok || t < 0 || !ld || reg != r->reg) t = -1;   /* never outside its home region slot */
        if (t != r->c) {
            if (r->c >= 0) u2e2_unlink(r->c, r->e);
            if (t >= 0) u2e2_link(t, r->e);
            r->c = t;
        }
        if (t >= 0) psx_mod_write_word(ob + 8u, (uint32_t)tz);
        if (lg && (fc % 60) == 0)
            fprintf(stdout, "driver.chicago: C580 f%d car %d D2 z %d -> D1 z %d obj %u entry %u cell %d (region %d) model ok %d speed %d timer %d node %d\n",
                    (int)fc, k, (int)s580_ev[k].z, (int)tz, (unsigned)r->o, (unsigned)r->e, (int)r->c, (int)r->reg, model_ok,
                    (int)s580_speed, s580_ev[0].timer, s580_ev[0].node);
    }
}

/* the stand-ins (level-100 objects in our cells): per object a rigid transform (D1 world, y down) for the C235 hooks.
 * Returns 1 with T (3 x 3) and the new position. */
#define C240_FW_X  (195264)
#define C240_FW_Y  (-3728)
#define C240_FW_Z  (74752)
static int u2e2_xform(uint32_t model, int32_t x, int32_t y, int32_t z, double T[3][3], int32_t np[3]);   /* C268 #89 (u2_events2.c) */
static void u2e2_colour_restore(void);                   /* C268 #89 r4: the burnt boat's facing colours put back */
static int c528_xform(uint32_t model, int32_t x, int32_t y, int32_t z, double T[3][3], int32_t np[3]);   /* C528 (#183): secret-area doors */
static int c587_xform(uint32_t model, int32_t x, int32_t y, int32_t z, double T[3][3], int32_t np[3]);   /* C587 (#195): Take a Ride switch doors */
static int c737_on(void) {   /* C737 (#278): ferry deck + ramps bob with the Havana ferry; runtime, default OFF (=1 on) */
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C737"); on = e && *e == '1'; }
    return on;
}
/* C737 r2 (#283, Strategy decision (A) after #278's proof: a car on the bobbing deck sank into it, up to 84): cars on ferry 1's
 * deck ride its pitch + lift like Driver 2. REDRIVER2 event.c: EventSurface (GameLevel 1, flags 0x800, surface 16 + 0 =
 * the ferry event): OnBoat (|x - ev x| < 853, |z - ev z| < 2431) -> a plane through the deck at height 200 + tan(data[1]) x
 * dist - data[2] - position.vy (the same pitch data[1] = RSIN(CameraCnt x 32) >> 9 and lift data[2] = (RCOS(CameraCnt x 16)
 * + 4096) >> 7 that DrawEvents / BoatOffset give the deck); EventCollisions moves the car by boatOffset (0, -data[2], 0)
 * around the event-object collision; StepEvents' carsOnBoat carry (pos += the boat's x / z step) is zero here (ferry 1
 * stays at its first node in free roam, timer -1). Ours: the mission port's plane form (u2_events2.c u2e2_plane, #89 r4:
 * the height direct, d ^ 0x40000000) for ferry 1 at HavanaFerryData[3] / [4] outside a mission, on the C240 clock
 * (s240_cam = the deck's draw); off the deck rectangle the static plane stays (Driver 2: the sea plane - unchanged here).
 * Driver 1 holds a car at rest (+0x108 = 0): a car parked on the deck is kept awake so the rising deck lifts it (#89 r4).
 * CHI_C737=1 (default OFF) with CHI_C737_CARS (default 1 = on; 0 = deck draw only). PS1: the same guest-side plane +
 * wake flag (host d2sf hook today = M8 list like C235 / C268). */
#define C737_BX 425555
#define C737_BZ (-452)
static int s_c737_n[3];                                    /* test log: deck planes answered, cars woken, frames */
static int c737_free(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C737_CARS"); on = !(e && *e == '0'); }
    return on && c737_on() && c240_city() == 1 && !(u2_on() && s_u2_run);
}
static const uint8_t* c737_plane(const uint8_t* pl, int32_t x2, int32_t z2) {
    if (!pl || le16(pl) != 16 || !c737_free()) return NULL;
    if (!(C737_BX - 853 < x2 && C737_BX + 853 > x2)) return NULL;            /* OnBoat (Havana: GameLevel 1) */
    int32_t dist = z2 - C737_BZ;
    if (!(dist > -2431 && dist < 2431)) return NULL;
    s_c737_n[0]++;
    int32_t cam = s240_cam < 0 ? 0 : s240_cam;
    int32_t p = d2sf_rsin(cam * 32) >> 9, lift = (d2sf_rcos(cam * 16) + 4096) >> 7;
    int32_t sn = d2sf_rsin(p), cs = d2sf_rcos(p);
    int32_t h = 200 + sn * dist / cs - lift - 111;                            /* height 200, position.vy 111 */
    int32_t b = cs * 4, cc = -sn * 4, d = h ^ 0x40000000;
    static uint8_t ring[16][12]; static unsigned rk;
    uint8_t* o = ring[rk++ & 15u];
    o[0] = 16; o[1] = 0; o[2] = 0; o[3] = 0;
    o[4] = (uint8_t)b; o[5] = (uint8_t)(b >> 8); o[6] = (uint8_t)cc; o[7] = (uint8_t)(cc >> 8);
    o[8] = (uint8_t)d; o[9] = (uint8_t)(d >> 8); o[10] = (uint8_t)(d >> 16); o[11] = (uint8_t)(d >> 24);
    return o;
}
static void c737_cars_frame(void) {                         /* GlobalTimeStep entry: cars on the deck stay awake */
    if (!c737_free()) return;
    double sc = (double)s_d2sf_scale / 65536.0;
    int32_t fx = (int32_t)lround(C737_BX * sc) + s_d2sf_offx, fz = (int32_t)lround(C737_BZ * sc) + s_d2sf_offz;
    int32_t hw = (int32_t)lround(853 * sc), hl = (int32_t)lround(2431 * sc);
    s_c737_n[2]++;
    for (uint32_t k = 0; k <= 24u; k++) {
        uint32_t a = 0x8009B0A4u + 0x18Cu * k;
        int32_t x = (int32_t)psx_mod_read_word(a + 0x18u), z = (int32_t)psx_mod_read_word(a + 0x20u);
        if (!(x || z) || labs(x - fx) >= hw || labs(z - fz) >= hl) continue;
        if (!psx_mod_read_word(a + 0x108u)) { psx_mod_write_word(a + 0x108u, 1u); s_c737_n[1]++; }
        /* #283 r2 hold (in game: a parked car crept forward ~1.2-3 units / frame while the deck rose and rolled 1219 units in 3
         * bob cycles): Driver 1's rest hold (GlobalTimeStep 0x8001BD40: speed 0 and |linear velocity| < 1000 -> zeroed) never
         * engages on a moving deck, and the rising pitched deck's contact pushes add up to rolling. A car on the deck without
         * thrust (+0xF0) and slower than CHI_C737_HOLD (default 8192 = 2 units / frame; 0 = off) keeps no x / z velocity
         * (+0x40 / +0x48) at the timestep entry = the rest hold relative to the deck; y (the ride) is Driver 2's plane. */
        static int32_t hv = -1;
        if (hv < 0) { const char* e = getenv("CHI_C737_HOLD"); hv = e && *e ? atoi(e) : 8192; }
        int32_t vx = (int32_t)psx_mod_read_word(a + 0x40u), vz = (int32_t)psx_mod_read_word(a + 0x48u);
        if (hv > 0 && !psx_mod_read_word(a + 0xF0u) && labs(vx) < hv && labs(vz) < hv && (vx || vz)) {
            psx_mod_write_word(a + 0x40u, 0u); psx_mod_write_word(a + 0x48u, 0u);
        }
    }
    static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_C737_LOG"); lg = e && *e == '1'; }
    if (lg && s_c737_n[2] % 150 == 0) {
        fprintf(stdout, "driver.chicago: C737 f%d deck planes %d, cars woken %d (lift %d)\n", (int)s240_cam, s_c737_n[0], s_c737_n[1],
                (d2sf_rcos((s240_cam < 0 ? 0 : s240_cam) * 16) + 4096) >> 7);
        s_c737_n[0] = s_c737_n[1] = 0;
    }
}
static int c240_xform(uint32_t model, int32_t x, int32_t y, int32_t z, double T[3][3], int32_t np[3]) {
    int city = c240_city();
    if (city < 0) return 0;
    if (c528_xform(model, x, y, z, T, np)) return 1;      /* C528 / C529 (#183): a Take a Ride secret-area door turning */
    if (c587_xform(model, x, y, z, T, np)) return 1;      /* C587 (#195): a Take a Ride switch door / gate turning (CHI_C587) */
    if (city != 0 && u2e2_xform(model, x, y, z, T, np)) return 1;   /* C268 #89: a mission door turning */
    if (city == 3 && model == 1244u) {                    /* C268 #89 r3: Rio's DETONATOR stand-ins (kept by CHI_U2_KEEPDET for the
                                                          * model data) are never shown: Driver 2 draws them only as M35 events */
        double I[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
        memcpy(T, I, sizeof I); np[0] = x; np[1] = y + 30000; np[2] = z;
        return 1;
    }
    double sc = (double)s_d2sf_scale / 65536.0;
    static int ys = 0; if (!ys) { const char* e = getenv("CHI_C240_FWSIGN"); ys = e && *e == '-' ? -1 : 1; }
    if (city == 0 && (model == 1162u || model == 907u || model == 1144u)) {   /* FRAME, HUB, CAR */
        int32_t cx = (int32_t)lround(C240_FW_X * sc) + s_d2sf_offx, cz = (int32_t)lround(C240_FW_Z * sc) + s_d2sf_offz;
        int32_t cy = (int32_t)lround(C240_FW_Y * sc);
        if (labs(x - cx) > 6000 || labs(z - cz) > 6000) return 0;
        double r = ys * s240_fw_rot * 6.283185307179586 / 4096.0, c = cos(r), s = sin(r);
        double R[3][3] = { { 1, 0, 0 }, { 0, c, -s }, { 0, s, c } };   /* about x (the wheel's axle) */
        double d[3] = { (double)(x - cx), (double)(y - cy), (double)(z - cz) };
        double q[3];
        for (int i = 0; i < 3; i++) q[i] = R[i][0] * d[0] + R[i][1] * d[1] + R[i][2] * d[2];
        np[0] = cx + (int32_t)lround(q[0]); np[1] = cy + (int32_t)lround(q[1]); np[2] = cz + (int32_t)lround(q[2]);
        if (model == 1144u) {                             /* the cars hang upright: position only */
            double I[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
            memcpy(T, I, sizeof I);
        } else memcpy(T, R, sizeof R);
        return 1;
    }
    if (city == 1 && (model == 1484u || model == 1468u || model == 1469u) && c737_on()) {
        /* C737 (#278): Havana ferry 1's car deck (1484) and its bow / stern ramps (1468 / 1469) bob with the ferry. Driver 2
         * keeps them in the ferry's level-0 cell sub-list and draws that list through the ferry's event camera (REDRIVER2
         * event.c DrawEvents -> SetCamera(ev): rotation -data[1] about the x axis through (camera x, 111, ev z), offset
         * BoatOffset = (0, -data[2], 0); draw.c cellLevel = events.draw = 0), i.e. the same pitch + lift as the FERRY model.
         * Ours: the same rigid transform about the ferry's pivot. Only ferry 1 (HavanaFerryData[3] / [4]); draw only. */
        int32_t fx = (int32_t)lround(425555.0 * sc) + s_d2sf_offx, fz = (int32_t)lround(-452.0 * sc) + s_d2sf_offz;
        int32_t fy = (int32_t)lround(111.0 * sc);
        if (labs(x - fx) < 4000 && labs(z - fz) < 4000) {
            int32_t cam = s240_cam < 0 ? 0 : s240_cam;
            int32_t pitch = d2sf_rsin(cam * 32) >> 9, lift = (d2sf_rcos(cam * 16) + 4096) >> 7;
            double r = pitch * 6.283185307179586 / 4096.0, c = cos(r), s = sin(r);
            double R[3][3] = { { 1, 0, 0 }, { 0, c, -s }, { 0, s, c } };
            double dy = (double)(y - fy), dz = (double)(z - fz);
            np[0] = x; np[1] = fy + (int32_t)lround(c * dy - s * dz) - (int32_t)lround(lift * sc);
            np[2] = fz + (int32_t)lround(s * dy + c * dz);
            memcpy(T, R, sizeof R);
            return 1;
        }
    }
    if ((city == 1 && model == 1476u) || (city == 3 && model == 1229u)) {   /* FERRY / BOAT01: bobbing */
        int32_t cam = s240_cam < 0 ? 0 : s240_cam;
        int32_t pitch = d2sf_rsin(cam * 32) >> 9, lift = (d2sf_rcos(cam * 16) + 4096) >> 7;
        double r = pitch * 6.283185307179586 / 4096.0, c = cos(r), s = sin(r);
        double R[3][3] = { { 1, 0, 0 }, { 0, c, -s }, { 0, s, c } };
        np[0] = x; np[1] = y - (int32_t)lround(lift * sc); np[2] = z;   /* DrawEvents: pos.vy -= data[2] (y down) */
        memcpy(T, R, sizeof R);
        return 1;
    }
    return 0;
}

// C129 phase 2: the Driver 2 civ-AI core (d2civ.cpp + compat.cpp, the same sources as the mipsel build) inside the
// driver.chicago plugin, host-side (Strategy 30.10.: no ~50 KB free guest RAM in D2 Take a Ride; M8 host-only list).
// Wrapped in a namespace so the core's globals (car_data, CameraCnt ...) cannot clash with the runtime / generated code.
// The plugin (driver_chicago.c) owns every guest read / write; this file only works in Driver 2 coordinates:
//   c129_roads_load()  the city's road blob ("D2RD", export_roads.py layout) + libgte's rcossin table (from guest RAM)
//   c129_attach()      put AI slot i on the nearest D2 lane point that runs along its heading (PingIn-like placement)
//   c129_step()        one frame of kinematic follow: CivSteerAngle (node upkeep) + CivFindStation + CivFindPointOnPath
//                      at station + speed, heading from the path 256 ahead (= route.h, the host / mipsel reference)
//   c129_detach()      slot free again
// Phase 3 (Driver 2's controller on Driver 1's physics; core index = Driver 1 car index, 0 = player):
//   c129_begin_frame() CameraCnt = the guest frame counter (replays / rewinds re-simulate the same choices)
//   c129_mirror()      one car's state (D2 units) into car_data: the player, obstacles, or a driven car (AI state kept)
//   c129_rules(ns, we) SetUpTrafficLightPhase (or the given phases) + SetUpCivCollFlags (car-ahead brake lengths)
//   c129_control()     CivControl -> wheel angle / thrust (D2 units) + brake light
//   c129_pingin()      Driver 2's PingIn placement for car i + InitCivState
//   c129_resync()      a driven car without core state (rewind / restore): InitCivState at its spot
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

namespace c129 {
#include "compat.cpp"
#include "d2civ.cpp"
#include "d2civ_ctrl.cpp"
#include "d2lead.cpp"                           // [C268 #90] Driver 2's lead AI (leadai.c), driven by chicago/u2/u2_plugin.c
}
using namespace c129;

#define C129_SLOTS 22                           // Driver 1 AI records 0..21 -> car_data[0..21] (kinematic path)

static char* s_roads;
static short s_tab[4096 * 2];
static int s_ready;
static uint8_t s_on[C129_SLOTS];

extern "C" void c129_level_reset(void);
extern "C" int c129_roads_load(const void* blob, uint32_t size, const int16_t* rcossin) {
    s_ready = 0;
    free(s_roads); s_roads = NULL;
    if (!blob || size < 16 || memcmp(blob, "D2RD", 4) != 0) return 0;
    const int* h = (const int*)((const char*)blob + 4);
    if (h[0] <= 0 || h[1] < 0 || h[2] < 0 || 16u + 28u * (uint32_t)(h[0] + h[1]) + 12u * (uint32_t)h[2] > size) return 0;
    s_roads = (char*)malloc(size);
    if (!s_roads) return 0;
    memcpy(s_roads, blob, size);
    memcpy(s_tab, rcossin, sizeof s_tab);
    if (s_tab[0] != 0 || s_tab[1] != 4096 || s_tab[2048] != 4096 || s_tab[2049] != 0) { free(s_roads); s_roads = NULL; return 0; }
    rcossin_tbl = s_tab;
    NumDriver2Straights = h[0]; NumDriver2Curves = h[1]; NumDriver2Junctions = h[2];
    char* p = s_roads + 16;
    Driver2StraightsPtr = (DRIVER2_STRAIGHT*)p; p += 28 * NumDriver2Straights;
    Driver2CurvesPtr = (DRIVER2_CURVE*)p; p += 28 * NumDriver2Curves;
    Driver2JunctionsPtr = (DRIVER2_JUNCTION*)p;
    static CAR_COSMETICS cos = { { 120, 0, 280, 0 } };
    ClearMem((char*)car_data, sizeof car_data);
    for (int i = 0; i < MAX_CARS + 2; i++) { car_data[i].ap.carCos = &cos; car_data[i].id = (u_char)i; }
    memset(s_on, 0, sizeof s_on);
    CameraCnt = 0; frameStart = 0;
    c129_level_reset();                         // C188: the same core state as every later level / replay start
    s_ready = 1;
    return 1;
}

extern "C" void c129_reset(void) {
    memset(s_on, 0, sizeof s_on);
    for (int i = 0; i < MAX_CARS + 2; i++) car_data[i].controlType = CONTROL_TYPE_NONE;
}

extern "C" void c129_frame(void) { CameraCnt++; }

static int heading_ok(int lane_dir, int heading) { return ABS(DIFF_ANGLES(lane_dir, heading)) < 1024; }

// Nearest AI lane point (not parking) whose travel direction is within 90 degrees of heading, within maxd. Returns 1 and
// the road / lane / distance along it.
static int find_lane(int x, int z, int heading, int maxd, int* oroad, int* olane, int* odist, int* opx, int* opz) {
    long long best = (long long)maxd * maxd + 1;
    int found = 0;
    for (int i = 0; i < NumDriver2Straights; i++) {
        DRIVER2_STRAIGHT* st = Driver2StraightsPtr + i;
        int dx = x - st->Midx, dz = z - st->Midz;
        if (ABS(dx) > st->length + 8192 || ABS(dz) > st->length + 8192) continue;
        int along = FIXEDH(dx * RSIN(st->angle) + dz * RCOS(st->angle)) + st->length / 2;
        if (along < 64 || along > (int)st->length - 64) continue;
        int lanes = ROAD_WIDTH_IN_LANES(st);
        for (int l = 0; l < lanes; l++) {
            if (!ROAD_IS_AI_LANE(st, l) || ROAD_IS_PARKING_ALLOWED_AT(st, l)) continue;
            int ldir = ROAD_LANE_DIR(st, l) ? (st->angle + 2048) & 4095 : st->angle;
            if (!heading_ok(ldir, heading)) continue;
            int px, pz;
            GetNodePos(st, NULL, NULL, along, NULL, &px, &pz, l);
            long long d = (long long)(px - x) * (px - x) + (long long)(pz - z) * (pz - z);
            if (d < best) { best = d; found = 1; *oroad = i; *olane = l; *odist = along; *opx = px; *opz = pz; }
        }
    }
    for (int i = 0; i < NumDriver2Curves; i++) {
        DRIVER2_CURVE* cv = Driver2CurvesPtr + i;
        int dx = x - cv->Midx, dz = z - cv->Midz;
        int outer = (cv->inside + (cv->NumLanes & 15)) * 1024 + 4096;
        if (ABS(dx) > outer || ABS(dz) > outer) continue;
        int span = (cv->end - cv->start) & 4095;
        int dist = (ratan2(dx, dz) - cv->start) & 4095;
        if (dist > span) continue;
        int lanes = ROAD_WIDTH_IN_LANES(cv);
        for (int l = 0; l < lanes; l++) {
            if (!ROAD_IS_AI_LANE(cv, l) || ROAD_IS_PARKING_ALLOWED_AT(cv, l)) continue;
            int ldir = ROAD_LANE_DIR(cv, l) == 0 ? (dist + cv->start + 1024) & 4095 : (dist + cv->start - 1024) & 4095;
            if (!heading_ok(ldir, heading)) continue;
            int px, pz;
            GetNodePos(NULL, NULL, cv, dist, NULL, &px, &pz, l);
            long long d = (long long)(px - x) * (px - x) + (long long)(pz - z) * (pz - z);
            if (d < best) { best = d; found = 1; *oroad = 0x4000 | i; *olane = l; *odist = dist; *opx = px; *opz = pz; }
        }
    }
    return found;
}

// Attach AI slot `slot` near (x, z) heading `heading` (D2 units / 4096 angle). Out: the lane point and its heading.
extern "C" int c129_attach(int slot, int x, int z, int heading, int maxd, int* ox, int* oz, int* odir, int* oroad, int* olane) {
    if (!s_ready || slot < 0 || slot >= C129_SLOTS) return 0;
    int road, lane, dist, px, pz;
    if (!find_lane(x, z, heading & 4095, maxd, &road, &lane, &dist, &px, &pz)) return 0;
    CAR_DATA* cp = &car_data[slot];
    CAR_COSMETICS* cos = cp->ap.carCos;
    ClearMem((char*)&cp->ai.c, sizeof cp->ai.c);
    cp->ap.carCos = cos;
    cp->controlType = 2;
    cp->ai.c.currentRoad = road;
    cp->hd.where.t[0] = px; cp->hd.where.t[2] = pz;
    cp->hd.oBox.location.vx = px; cp->hd.oBox.location.vz = pz;
    cp->ai.c.currentLane = (u_char)lane;
    cp->ai.c.ctrlState = CIV_AI_CTRL_DRIVE;
    cp->ai.c.turnNode = -1;
    cp->ai.c.ctrlNode = NULL;
    InitNodeList(cp, NULL);
    cp->ai.c.currentLane = (u_char)lane;
    cp->ai.c.pnode = cp->ai.c.targetRoute;
    cp->ai.c.currentNode = 0;
    cp->hd.direction = cp->ai.c.targetRoute[0].dir & 4095;
    s_on[slot] = 1;
    *ox = px; *oz = pz; *odir = cp->hd.direction; *oroad = road; *olane = lane;
    return 1;
}

extern "C" void c129_detach(int slot) {
    if (slot < 0 || slot >= C129_SLOTS) return;
    s_on[slot] = 0;
    car_data[slot].controlType = CONTROL_TYPE_NONE;
}

// One frame: advance `speed` D2 units along the path. Returns 0 when the car is confused (no road ahead: detach it).
extern "C" int c129_step(int slot, int speed, int* ox, int* oz, int* odir, int* oroad, int* olane, int* octrl) {
    if (!s_ready || slot < 0 || slot >= C129_SLOTS || !s_on[slot]) return 0;
    CAR_DATA* cp = &car_data[slot];
    cp->hd.wheel_speed = speed << 12;
    CivSteerAngle(cp);
    if (cp->ai.c.ctrlState == CIV_AI_CTRL_EMPTY) return 0;
    int station = CivFindStation(cp);
    VECTOR pt = { 0, 0, 0, 0 }, ahead = { 0, 0, 0, 0 };
    CivFindPointOnPath(cp, station + speed, &pt);
    CivFindPointOnPath(cp, station + speed + 256, &ahead);
    int dx = ahead.vx - pt.vx, dz = ahead.vz - pt.vz;
    if (dx || dz) cp->hd.direction = ratan2(dx, dz);
    cp->hd.where.t[0] = pt.vx; cp->hd.where.t[2] = pt.vz;
    cp->hd.oBox.location.vx = pt.vx; cp->hd.oBox.location.vz = pt.vz;
    *ox = pt.vx; *oz = pt.vz; *odir = cp->hd.direction; *oroad = cp->ai.c.currentRoad; *olane = cp->ai.c.currentLane;
    *octrl = cp->ai.c.ctrlState;
    return 1;
}

// The road's speed class limit (D2 speedLimits 56 / 97 / 138 units per frame) of the slot's current road.
extern "C" int c129_speed_limit(int slot) {
    if (slot < 0 || slot >= C129_SLOTS || !s_on[slot]) return 0;
    DRIVER2_ROAD_INFO ri;
    if (!GetSurfaceRoadInfo(&ri, car_data[slot].ai.c.currentRoad)) return speedLimits[1];
    return speedLimits[ROAD_SPEED_LIMIT(&ri) < 3 ? ROAD_SPEED_LIMIT(&ri) : 2];
}

// ---- phase 3 ----------------------------------------------------------------------------------------------------
static CAR_COSMETICS s_cos3[MAX_CARS + 1];

extern "C" void c129_begin_frame(int camcnt) {
    CameraCnt = camcnt; frameStart = 0;
    memset(c129_horn_req, 0, sizeof c129_horn_req);
    numParkedCars = 0;
    for (int i = 0; i < MAX_CARS; i++) {
        CAR_DATA* cp = &car_data[i];
        if (cp->controlType == CONTROL_TYPE_CIV_AI && cp->ai.c.ctrlState == CIV_AI_CTRL_PARKED && cp->ai.c.thrustState == CIV_AI_THRUST_STOP)
            numParkedCars++;
    }
    car_data[TANNER_COLLIDER_CARID].controlType = CONTROL_TYPE_NONE;
    c129_tanner_on = 0;
}

// C204 (g)/(i): Tanner on foot = Driver 2's Tanner collider (SetUpCivCollFlags: cars brake for his 60 x 60 box, wait
// CAR_PAUSE_START frames for him to get in, honk). D2 units; y = car y (up). Call after c129_begin_frame, before c129_rules.
extern "C" void c129_tanner(int x, int y, int z, int dir) {
    c129_tanner_on = 1;
    c129_tanner_pos[0] = x; c129_tanner_pos[1] = y; c129_tanner_pos[2] = z;
    c129_tanner_dir = dir & 4095;
    car_data[TANNER_COLLIDER_CARID].controlType = CONTROL_TYPE_PLAYER;
}

// type: 0 none, 1 player, 2 driven by this core (AI state kept), 3 another AI (obstacle)
extern "C" void c129_mirror(int i, int type, const int* pos, int dir, int wheel_speed, const short* m, int boxx, int boxz, int model, int damage) {
    if (i < 0 || i >= MAX_CARS) return;
    CAR_DATA* cp = &car_data[i];
    if (type == 0) {
        if (cp->controlType != CONTROL_TYPE_NONE) { ClearMem((char*)cp, sizeof *cp); cp->id = (u_char)i; }
        return;
    }
    if (type != 2 && cp->controlType == CONTROL_TYPE_CIV_AI) { ClearMem((char*)&cp->ai.c, sizeof cp->ai.c); }
    cp->id = (u_char)i;
    cp->controlType = (u_char)(type == 1 ? CONTROL_TYPE_PLAYER : type == 2 ? CONTROL_TYPE_CIV_AI : CONTROL_TYPE_PURSUER_AI);
    if (type == 2 && cp->ai.c.pnode == NULL && cp->ai.c.thrustState != CIV_AI_THRUST_STOP) cp->controlType = CONTROL_TYPE_PURSUER_AI;
    cp->hd.where.t[0] = pos[0]; cp->hd.where.t[1] = pos[1]; cp->hd.where.t[2] = pos[2];
    for (int k = 0; k < 9; k++) cp->hd.where.m[k / 3][k % 3] = m[k];
    cp->hd.direction = dir & 4095;
    cp->hd.wheel_speed = wheel_speed;
    cp->hd.oBox.location.vx = pos[0]; cp->hd.oBox.location.vy = pos[1]; cp->hd.oBox.location.vz = pos[2];
    s_cos3[i].colBox.vx = (short)boxx; s_cos3[i].colBox.vy = 0; s_cos3[i].colBox.vz = (short)boxz;
    s_cos3[i].cog.vx = s_cos3[i].cog.vy = s_cos3[i].cog.vz = 0;
    cp->ap.carCos = &s_cos3[i];
    cp->ap.model = model;
    if (gCurrentMissionNumber == 33 && limoId && i == limoId) cp->ap.model = SPECIAL_CAR_SLOT;   // [C268 #87] the limo (Driver 1: special 5)
    cp->totalDamage = (u_short)damage;
}

// lights: Driver 2's junctionLightsPhase (1 red, 2 amber, 3 green) for exits 0 / 2 (ns) and 1 / 3 (we); < 0 = Driver 2's own
// TrafficLightCycle (C129: the plugin passes Driver 1's drawn cycle, so cars stop at the reds the player sees)
static unsigned c129_light_enter[4];
static int c129_conf_dbg = getenv("CHI_C129_CONFDBG") != NULL;             // [phase 1 red / 2 amber / 3 green]: entries into light junctions
extern "C" void c129_light_stats(unsigned* red, unsigned* amber, unsigned* green) {
    *red = c129_light_enter[1]; *amber = c129_light_enter[2]; *green = c129_light_enter[3];
}
extern "C" void c129_rules(int ns, int we) {
    SetUpTrafficLightPhase();
    if (ns > 0 && we > 0) { junctionLightsPhase[0] = (char)ns; junctionLightsPhase[1] = (char)we; }
    SetUpCivCollFlags();
}

// CivControl for a driven car: returns 1 and the wheel angle / thrust / brake light (ctrl = ctrlState, thr = thrustState)
// ind = CivCarFX's indicator (-1 none, 0 left, 1 right): the turn at the next junction, else a lane change
// [C621 #197 ADDITIVE, CHI_C621_CIV] the C309 attract demo car runs at the top of D2's speedLimits table (56 / 97 / 138): -1 = none
static int c129_demo_fast = -1;
extern "C" void c129_set_demo_fast(int slot) { c129_demo_fast = slot; }
// [C649 #212 ADDITIVE, CHI_C649_DRIVE] the attract demo car is Driver 2's PLAYER in the original demo (pads, no civ rules): it
// never pulls over to park (civ_ai.c CivControl's 'try parking it' needs numParkedCars < maxParkedCars: held at the cap for this
// car's call) and does not wait at traffic lights (junctionLightsPhase seen green for its call; the yields / obstacle checks
// stay). 0 = off.
static int c129_demo_nopark = 0;
extern "C" void c129_set_demo_nopark(int on) { c129_demo_nopark = on ? 1 : 0; }
extern "C" int c129_control(int i, int* steer, int* thrust, int* brake, int* ctrl, int* thr, int* horn, int* ind) {
    if (i < 0 || i >= MAX_CARS) return 0;
    CAR_DATA* cp = &car_data[i];
    if (cp->controlType != CONTROL_TYPE_CIV_AI) return 0;
    int was7 = cp->ai.c.ctrlState == CIV_AI_CTRL_EMPTY;
    {   // light stats (test aid): a car leaving a straight into a light junction -> the phase its exit shows (1 red / 2 amber /
        // 3 green); junction areas answer -1 in c129_road_in_cell, the straight's end the car drives to = ConnectIdx 0 / 2
        static short prev[MAX_CARS];
        int r = c129_road_in_cell(cp->hd.where.t[0], cp->hd.where.t[2]);
        if (r == -1 && IS_STRAIGHT_SURFACE(prev[i])) {
            DRIVER2_STRAIGHT* st = GET_STRAIGHT(prev[i]);
            int jn_id = st->ConnectIdx[ABS(DIFF_ANGLES(st->angle, cp->hd.direction)) > 1024 ? 2 : 0];
            if (IS_JUNCTION_SURFACE(jn_id) && (GET_JUNCTION(jn_id)->flags & 1)) {
                DRIVER2_JUNCTION* jn = GET_JUNCTION(jn_id);
                for (int k = 0; k < 4; k++)
                    if (jn->ExitIdx[k] == prev[i]) { int p = junctionLightsPhase[k & 1]; if (p >= 1 && p <= 3) c129_light_enter[p]++; break; }
            }
        }
        prev[i] = (short)r;
    }
    int b_thr = cp->ai.c.thrustState, b_cn = cp->ai.c.ctrlNode ? GET_NODE_ID(cp, cp->ai.c.ctrlNode) : -99;
    int b_pt = cp->ai.c.ctrlNode && IS_NODE_VALID(cp, cp->ai.c.ctrlNode) ? cp->ai.c.ctrlNode->pathType : -1, b_ctrl = cp->ai.c.ctrlState;
    int b_cur = cp->ai.c.pnode ? GET_NODE_ID(cp, cp->ai.c.pnode) : -99;
    if (i == c129_demo_fast) cp->ai.c.maxSpeed = speedLimits[2];   // [C621 #197] the attract demo car: D2's top speed class (inert: -1)
    int np_keep = numParkedCars;                                    // [C649 #212] no parking for the demo car (inert: nopark 0)
    int lp_keep[2] = { junctionLightsPhase[0], junctionLightsPhase[1] };
    if (i == c129_demo_fast && c129_demo_nopark) { numParkedCars = maxParkedCars; junctionLightsPhase[0] = junctionLightsPhase[1] = 3; }
    CivControl(cp);
    if (i == c129_demo_fast && c129_demo_nopark) { numParkedCars = np_keep; junctionLightsPhase[0] = lp_keep[0]; junctionLightsPhase[1] = lp_keep[1]; }
    if (i == c129_demo_fast) cp->ai.c.maxSpeed = speedLimits[2];   // (a road change inside CivControl resets it)
    if (!was7 && cp->ai.c.ctrlState == CIV_AI_CTRL_EMPTY && c129_conf_dbg) {      // test aid: why a car got confused
        static int n;
        if (n++ < 60)
            fprintf(stdout, "driver.chicago: C129 confused car %d line %d before ctrl %d thr %d ctrlNode %d pt %d pnode %d ws %d | road %#x lane %d pos %d %d dir %d cam %d\n", i, c129_conf_line, b_ctrl, b_thr, b_cn, b_pt, b_cur, cp->hd.wheel_speed >> 12,
                    cp->ai.c.currentRoad, cp->ai.c.currentLane, (int)cp->hd.where.t[0], (int)cp->hd.where.t[2], cp->hd.direction, CameraCnt);
    }
    *steer = cp->wheel_angle; *thrust = cp->thrust; *brake = cp->ai.c.brakeLight;
    *ctrl = cp->ai.c.ctrlState; *thr = cp->ai.c.thrustState; *horn = c129_horn_req[i];
    *ind = -1;
    if (cp->ai.c.thrustState != CIV_AI_THRUST_STOP) {
        if (cp->ai.c.turnNode != -1) *ind = cp->ai.c.turnDir ? 1 : 0;
        else if (cp->ai.c.changeLaneIndicateCount != 0) *ind = cp->ai.c.changeLane ? 1 : 0;
    }
    return 1;
}

// Driver 2's PingIn placement for car i around (bx, by, bz); on success InitCivState (as InitCar) and the lane / place.
extern "C" int c129_pingin(int i, int bx, int by, int bz, int boxx, int boxz, int* pos, int* dir, int* parked, int* road, int* lane) {
    if (!s_roads || i <= 0 || i >= MAX_CARS) return 0;
    CAR_DATA* cp = &car_data[i];
    s_cos3[i].colBox.vx = (short)boxx; s_cos3[i].colBox.vz = (short)boxz;
    cp->ap.carCos = &s_cos3[i];
    EXTRA_CIV_DATA civDat;
    int ln = -1, d = 0;
    if (!c129_pingin_place(cp, bx, by, bz, &civDat, pos, &d, &ln)) return 0;
    ClearMem((char*)&cp->ai.c, sizeof cp->ai.c);
    cp->id = (u_char)i;
    cp->hd.where.t[0] = pos[0]; cp->hd.where.t[1] = pos[1]; cp->hd.where.t[2] = pos[2];
    cp->hd.oBox.location.vx = pos[0]; cp->hd.oBox.location.vz = pos[2];
    cp->hd.direction = d;
    cp->hd.wheel_speed = 0;
    cp->wheel_angle = 0; cp->thrust = 0;
    InitCivState(cp, &civDat);
    cp->ai.c.currentLane = (u_char)ln;          // PingInCivCar: 'set the lane' after InitCar
    *dir = d; *parked = cp->ai.c.thrustState == CIV_AI_THRUST_STOP; *road = civDat.surfInd; *lane = ln;
    return 1;
}

// a car the guest says is driven (state 10) but this core has no route for (rewind / savestate / plugin restart): Driver 2's
// InitCivState(cp, NULL) at its spot (road by position, nodes from there); 0 = not on a straight / curve
extern "C" int c129_resync(int i, const int* pos, int dir) {
    if (!s_roads || i <= 0 || i >= MAX_CARS) return 0;
    CAR_DATA* cp = &car_data[i];
    ClearMem((char*)&cp->ai.c, sizeof cp->ai.c);
    cp->hd.where.t[0] = pos[0]; cp->hd.where.t[1] = pos[1]; cp->hd.where.t[2] = pos[2];
    cp->hd.direction = dir & 4095;
    {   // InitNodeList takes a straight's lane from the position, a curve's from currentLane: set it from the radius
        int road = c129_road_in_cell(pos[0], pos[2]);
        if (IS_CURVED_SURFACE(road)) {
            DRIVER2_CURVE* cv = GET_CURVE(road);
            int dx = pos[0] - cv->Midx, dz = pos[2] - cv->Midz;
            int ln = (SquareRoot0(dx * dx + dz * dz) - cv->inside * 1024) / 512;
            cp->ai.c.currentLane = (u_char)(ln < 0 ? 0 : ln >= ROAD_WIDTH_IN_LANES(cv) ? ROAD_WIDTH_IN_LANES(cv) - 1 : ln);
        }
    }
    int ok = InitCivState(cp, NULL);
    if (ok && cp->ai.c.ctrlState != CIV_AI_CTRL_EMPTY) {
        // InitNodeList took the lane under the car; its first node's direction must run with the car (else confused)
        if (ABS(DIFF_ANGLES(cp->ai.c.targetRoute[0].dir, dir)) > 1024) { CIV_STATE_SET_CONFUSED(cp); return 0; }
        return 1;
    }
    return 0;
}

extern "C" void c129_release(int i) {
    if (i < 0 || i >= MAX_CARS) return;
    ClearMem((char*)&car_data[i].ai.c, sizeof car_data[i].ai.c);
    car_data[i].controlType = CONTROL_TYPE_NONE;
}

// C222 test aid (CHI_C129_LOGCAR): car i's SetUpCivCollFlags result (brakeLength), carPauseCnt and wheel angle (D2 units)
extern "C" int c129_dbg(int i, int* coll, int* pause, int* wa) {
    if (i < 0 || i >= MAX_CARS) return 0;
    *coll = brakeLength[i]; *pause = car_data[i].ai.c.carPauseCnt; *wa = car_data[i].wheel_angle;
    return car_data[i].controlType;
}

// C284 test aid (Infrastructure #82): the Driver 2 lane under a D2 point (RoadInCell as PingIn uses + dr2roads.c
// GetLaneByPositionOnRoad) and its kind: bit 0 = parking allowed (ROAD_IS_PARKING_ALLOWED_AT), bit 1 = AI lane; -1 = no
// straight / curve there (junction, off-road)
extern "C" int c129_lane_at(int x, int z, int* road, int* lane) {
    if (!s_roads) return -1;
    int r = c129_ric_fn ? c129_ric_fn(x, z) : c129_road_in_cell(x, z);
    DRIVER2_ROAD_INFO ri;
    if (!(IS_STRAIGHT_SURFACE(r) || IS_CURVED_SURFACE(r)) || !GetSurfaceRoadInfo(&ri, r)) return -1;
    int n = ROAD_WIDTH_IN_LANES(&ri), ln;
    if (ri.straight) {
        int dx = x - ri.straight->Midx, dz = z - ri.straight->Midz;
        ln = ROAD_LANES_COUNT(&ri) - (FIXEDH(dx * RCOS(ri.straight->angle) - dz * RSIN(ri.straight->angle)) + 512 >> 9);
    } else {
        int dx = x - ri.curve->Midx, dz = z - ri.curve->Midz;
        ln = (SquareRoot0(dx * dx + dz * dz) >> 9) - ri.curve->inside * 2;
    }
    if (ln < 0) ln = 0;
    if (ln >= n) ln = n - 1;
    *road = r; *lane = ln;
    return (ROAD_IS_PARKING_ALLOWED_AT(&ri, ln) ? 1 : 0) | (ROAD_IS_AI_LANE(&ri, ln) ? 2 : 0);
}

// [C576 #192] test aid: the car a YIELD-state car waits for (Driver 2's CivAccelTrafficRules obstacle scan), -1 none, -2 not yielding
extern "C" int c129_yield_obst(int i) {
    if (i < 0 || i >= MAX_CARS || car_data[i].controlType != CONTROL_TYPE_CIV_AI || car_data[i].ai.c.thrustState != CIV_AI_THRUST_YIELD) return -2;
    return c129_yobst[i];
}
// [C576 #192] CHI_C576: an obstacle car (mirror type 1 / 3) as Driver 2 would hold it in car_data: a parked / empty car is a CIV_AI
// car with THRUST_STOP + CTRL_PARKED / EMPTY (civ_ai.c InitCivState / ChangeCarPlayerToPed), which CivAccelTrafficRules' yield scan
// skips (lcp->ai.c.thrustState != CIV_AI_THRUST_STOP); our mirrors had ai.c zeroed = THRUST_ACCELERATE, so a parked / empty car up to
// 2048 ahead of a junction kept a turning car waiting until it went away. Only the yield scan reads another car's ai.c.
// [C576 #192] CHI_C576 gain for the STOP_AT_NODE approach floor (d2civ_ctrl.cpp) + the test aid distance / velRatio
extern "C" void c129_set_c576(int gain, int minv) { c129_c576 = gain; if (minv > 0) c129_c576min = minv; }
extern "C" int c129_dbg_node(int i, int* velratio) {
    if (i < 0 || i >= MAX_CARS) return 0;
    *velratio = car_data[i].ai.c.velRatio;
    return c129_dnode[i];
}
extern "C" void c129_mirror_parked(int i, int parked) {
    if (i < 0 || i >= MAX_CARS) return;
    CAR_DATA* cp = &car_data[i];
    if (cp->controlType == CONTROL_TYPE_NONE || cp->controlType == CONTROL_TYPE_CIV_AI) return;
    cp->ai.c.thrustState = parked ? CIV_AI_THRUST_STOP : CIV_AI_THRUST_ACCELERATE;
    cp->ai.c.ctrlState = parked ? CIV_AI_CTRL_PARKED : CIV_AI_CTRL_DRIVE;
}

// [C507U #199] an unparked car that never got away: Driver 2's own AttemptUnPark failure state (CIV_STATE_SET_CONFUSED =
// THRUST_STOP + CTRL_EMPTY: no lights, held like a parked car)
extern "C" void c129_set_confused(int i) {
    if (i < 0 || i >= MAX_CARS || car_data[i].controlType != CONTROL_TYPE_CIV_AI) return;
    CAR_DATA* cp = &car_data[i];
    CIV_STATE_SET_CONFUSED(cp);
}
// [C782 #302] CHI_C782 (runtime, default OFF): Driver 2's cop-model unpark guard on Driver 1's model index (d2civ_ctrl.cpp CivControl)
extern "C" void c129_set_c782(int on) { c129_c782 = on ? 1 : 0; }
// [C782 #302] a driven car back to Driver 2's parked state (PingInCivCar's parked ping-in: THRUST_STOP + CTRL_PARKED), for a
// parked police-model car that a re-sync (rewind / restore / restart: InitCivState = drive) would otherwise pull out
extern "C" void c129_set_parked(int i) {
    if (i < 0 || i >= MAX_CARS || car_data[i].controlType != CONTROL_TYPE_CIV_AI) return;
    car_data[i].ai.c.thrustState = CIV_AI_THRUST_STOP;
    car_data[i].ai.c.ctrlState = CIV_AI_CTRL_PARKED;
}
extern "C" int c129_state(int i, int* ctrl, int* thr, int* road, int* lane, int* maxspd) {
    if (i < 0 || i >= MAX_CARS) return 0;
    CAR_DATA* cp = &car_data[i];
    *ctrl = cp->ai.c.ctrlState; *thr = cp->ai.c.thrustState; *road = cp->ai.c.currentRoad; *lane = cp->ai.c.currentLane;
    *maxspd = cp->ai.c.maxSpeed;
    return cp->controlType == CONTROL_TYPE_CIV_AI;
}

// ---- phase 3 spawns: Driver 2's PingIn point handed to Driver 1's spawner, adopted when the car appears ---------------
struct C129Pend { int used, frame, pos[3], dir, lane; EXTRA_CIV_DATA civ; };
static C129Pend s_pend[8];
#define C129_VIRTUAL (MAX_CARS - 1)             // a car index Driver 1 never uses (its cars are 0..22)

// PingIn for a car that does not exist yet (colBox boxx / boxz): 1 + the D2 point / lane direction, kept as pending
extern "C" int c129_pend_make(int bx, int by, int bz, int boxx, int boxz, int frame, int* pos, int* dir) {
    if (!s_roads) return 0;
    int k = 0;
    while (k < 8 && s_pend[k].used) k++;
    if (k == 8) return 0;
    CAR_DATA* cp = &car_data[C129_VIRTUAL];
    ClearMem((char*)cp, sizeof *cp);
    cp->id = (u_char)C129_VIRTUAL;
    s_cos3[C129_VIRTUAL].colBox.vx = (short)boxx; s_cos3[C129_VIRTUAL].colBox.vz = (short)boxz;
    cp->ap.carCos = &s_cos3[C129_VIRTUAL];
    C129Pend* p = &s_pend[k];
    int d = 0, ln = -1;
    if (!c129_pingin_place(cp, bx, by, bz, &p->civ, p->pos, &d, &ln)) return 0;
    for (int j = 0; j < 8; j++)                  // a second ping in the same spot before the first car exists
        if (s_pend[j].used && ABS(s_pend[j].pos[0] - p->pos[0]) < 2048 && ABS(s_pend[j].pos[2] - p->pos[2]) < 2048) return 0;
    p->used = 1; p->frame = frame; p->dir = d; p->lane = ln;
    pos[0] = p->pos[0]; pos[1] = p->pos[1]; pos[2] = p->pos[2]; *dir = d;
    return 1;
}

// car i appeared within maxd (D2 units) of a pending point: InitCivState there (as PingInCivCar's InitCar)
extern "C" int c129_pend_take(int i, int x, int z, int maxd, int* pos, int* dir, int* parked, int* road, int* lane) {
    if (!s_roads || i <= 0 || i >= C129_VIRTUAL) return 0;
    for (int k = 0; k < 8; k++) {
        C129Pend* p = &s_pend[k];
        if (!p->used || ABS(p->pos[0] - x) > maxd || ABS(p->pos[2] - z) > maxd) continue;
        CAR_DATA* cp = &car_data[i];
        ClearMem((char*)&cp->ai.c, sizeof cp->ai.c);
        cp->id = (u_char)i;
        cp->hd.where.t[0] = p->pos[0]; cp->hd.where.t[1] = p->pos[1]; cp->hd.where.t[2] = p->pos[2];
        cp->hd.oBox.location.vx = p->pos[0]; cp->hd.oBox.location.vz = p->pos[2];
        cp->hd.direction = p->dir; cp->hd.wheel_speed = 0; cp->wheel_angle = 0; cp->thrust = 0;
        InitCivState(cp, &p->civ);
        cp->ai.c.currentLane = (u_char)p->lane;
        pos[0] = p->pos[0]; pos[1] = p->pos[1]; pos[2] = p->pos[2];
        *dir = p->dir; *parked = cp->ai.c.thrustState == CIV_AI_THRUST_STOP; *road = p->civ.surfInd; *lane = p->lane;
        p->used = 0;
        return 1;
    }
    return 0;
}

extern "C" void c129_pend_expire(int frame) {
    for (int k = 0; k < 8; k++)
        if (s_pend[k].used && (frame - s_pend[k].frame > 3 || frame < s_pend[k].frame)) s_pend[k].used = 0;
}

// a level (re)start, replay start or rewind (the guest frame counter went back): Driver 2's InitCivCars globals and the
// pending ping-ins, so a replay re-simulates the same ping-ins as the live game
extern "C" void c129_level_reset(void) {
    cookieCount = 0; closeEncounter = 3; roadSeg = 0; currentAngle = 0; CameraCnt = 0; frameStart = 0;
    makeNextNodeCtrlNode = -1;                  // C188: civ_ai.c's 'park at the next node' car id (a global, else carried over)
    numParkedCars = 0;                          // C188: recounted per frame, but the first frame's spawn picker runs before
                                                // that: it saw the LAST live frame's count (replay: parking lanes refused)
    for (int k = 0; k < 8; k++) s_pend[k].used = 0;
    // C188: every car wholly (the player too: the first picker call runs before the first mirror, PingIn's spacing checks
    // read positions), so a replay starts from the same core state as the live level start
    for (int i = 0; i < MAX_CARS + 2; i++) {
        ClearMem((char*)&car_data[i], sizeof car_data[i]);
        car_data[i].id = (u_char)i;
        car_data[i].ap.carCos = &s_cos3[i <= MAX_CARS ? i : MAX_CARS];
        car_data[i].controlType = CONTROL_TYPE_NONE;
    }
}

// C261 (Infrastructure #69): Driver 2's own RoadInCell for PingIn (fn = the plugin's port on the D2 surface data; NULL = the
// geometric c129_road_in_cell), and the requestCopCar variant of the next PingIn calls (1 = a cop: D2's wanted ring)
extern "C" void c129_set_ric(int (*fn)(int x, int z)) { c129_ric_fn = fn; }
extern "C" void c129_set_ric_y(int (*fn)(int x, int z, int* vy)) { c129_ric_y_fn = fn; }   /* C285 */
extern "C" void c129_set_cop_ping(int on) { c129_cop_ping = on ? 1 : 0; }
// C300 (#96): the Extra-draw forward ring for the next PingIn calls (mult 0 = Driver 2's rings); fx / fz = player forward x 4096
extern "C" void c129_set_xd_ping(int mult, int fx, int fz, int cos4096) { c129_xd_mult = mult; c129_xd_fx = fx; c129_xd_fz = fz; c129_xd_cos = cos4096; }
// [C436 #146] the closer ring out of the camera's view + the cookie start for one extra PingIn (near 0 / cookie -1 = off)
extern "C" void c129_set_c436_ping(int near_mult, int fx, int fz, int cos4096, int cookie) {
    c129_c436_near = near_mult; c129_c436_fx = fx; c129_c436_fz = fz; c129_c436_cos = cos4096; c129_c436_cookie = cookie;
}
// [C268 #87] Driver 2 mission 33 (Caine's Cash): gCurrentMissionNumber, limoId (the limo's car index, civ_ai.c PingInCivCar),
// MainPlayer (car 0, horn = Driver 1's siren word in cop mode) and CarHasSiren; mission -1 = none (InitCivCars: limo off)
extern "C" void c129_set_limo(int mission, int limo, int siren, int horn) {
    gCurrentMissionNumber = mission; limoId = (char)limo;
    MainPlayer.playerCarId = 0; MainPlayer.horn.on = horn; c129_player_siren = siren;
    if (mission != 33) makeLimoPullOver = 0;
}
extern "C" void c129_set_limo_ping(int on) { c129_limo_ping = on ? 1 : 0; }
extern "C" void c129_set_c769(int on) { c129_c769 = on ? 1 : 0; }   // [C769 #291] the limo on Driver 2's own ping-in ring (CHI_C769)
extern "C" void c129_set_ping_cookie(int c) { c129_ping_cookie = c >= 0 && c < 128 ? c : -1; }   // [C353 #115]
extern "C" void c129_limo_taken(void) { makeLimoPullOver = 0; }    // players.c: the player got into the limo
extern "C" int c129_limo_pullover(void) { return makeLimoPullOver; }
// C284 (Infrastructure #82): Driver 2's maxParkedCars (mission.c: 7 in free roam). compat.cpp left it 0 = no parked
// ping-ins, no parking traffic, so no unparking either; the plugin sets 7 with CHI_C284=1
extern "C" void c129_set_max_parked(int n) { maxParkedCars = n; }
extern "C" void c129_park_stats(int* n, int* mx) { *n = numParkedCars; *mx = maxParkedCars; }   // [C698 #239] test aid (reads only)
extern "C" void c129_set_frame(int camcnt) { CameraCnt = camcnt; frameStart = 0; }
// C211 #40: Driver 2's Random2(0) of frame camcnt (convert.c: RAND((CameraCnt - frameStart)^2) >> 8 & 0xFFFF; one value per
// frame, the one PingInCivCar draws its lane, model and palette from)
extern "C" int c129_random2(int camcnt) { CameraCnt = camcnt; frameStart = 0; return Random2(0); }

// C239 (Infrastructure #91 10.11.): civ_ai.c CreateRoadblock's road part (REDRIVER2 civ_ai.c 3275-3560) on the core's
// Driver 2 roads (RoadInCell = C261's port when set): the scan for a straight / curve round the player's heading at
// PINGIN_DIST_MULT 8 x 2048 (requestCopCar: PINGIN_DIST_WANTED_MULT 10; steps 93 / 73), the segment checks (straight:
// length >= 6 car lengths, the spot kept 3 lengths from both ends; curve: arc >= 6 lengths, the spot snapped by its radius),
// GetNodePos at lane 0 and the last lane, one car every 1024 from 256 across the road on an AI lane where empty(x, z, lbody)
// (objcoll.c CellEmpty, given by the plugin) says free, direction dir2NextRow + (Random2(0) * 0x10001 >> lane & 0x3FF) - 512;
// then (gCopDifficultyLevel != 0) the extra row 1500 behind on the player's side (numLanes / 2 - 1 cars, capped by spare =
// maxCivCars - numCivCars + 2, facing the player at difficulty 1). Out: roadblockLoc and the cars {x, z, dir, row} (D2
// units); the plugin makes the cars (CreateStationaryCivCar), runs the building check / ping-out and the timers.
struct C129Rb { int x, z, dir, row; };
extern "C" int c129_roadblock(int px, int pz, int pdir, int reqcop, int lbody, int diff, int spare, int rnd,
                              int (*empty)(int x, int z, int r), int* locx, int* locz, C129Rb* out, int max) {
    if (!s_ready) return 0;
    int road = -1, angle = 0, lx = 0, lz = 0, mult = reqcop ? 10 : 8;
    do {
        for (int side = 0; side < 2; side++) {
            int a = side ? pdir - angle : pdir + angle;
            lx = px + FIXEDH(RSIN(a) * mult) * 2048;
            lz = pz + FIXEDH(RCOS(a) * mult) * 2048;
            road = c129_ric_fn ? c129_ric_fn(lx, lz) : c129_road_in_cell(lx, lz);
            if (IS_STRAIGHT_SURFACE(road) || IS_CURVED_SURFACE(road)) break;
        }
        if (IS_STRAIGHT_SURFACE(road) || IS_CURVED_SURFACE(road)) break;
        angle += reqcop ? 73 : 93;
    } while (angle < 2048);
    *locx = lx; *locz = lz;
    if (!IS_STRAIGHT_SURFACE(road) && !IS_CURVED_SURFACE(road)) return -1;
    DRIVER2_STRAIGHT* str = NULL; DRIVER2_CURVE* crv = NULL;
    int distAlong = -5, numLanes;
    if (IS_STRAIGHT_SURFACE(road)) {
        str = GET_STRAIGHT(road);
        int dx = lx - str->Midx, dz = lz - str->Midz, len = str->length;
        distAlong = len / 2 + FIXEDH(RCOS(str->angle - ratan2(dx, dz)) * SquareRoot0(dx * dx + dz * dz));
        if (len < lbody * 6) return -2;
        if (distAlong < lbody * 3) distAlong = lbody * 3;
        if (len - distAlong < lbody * 3) distAlong = len - lbody * 3;
        numLanes = ROAD_WIDTH_IN_LANES(str);
    } else {
        crv = GET_CURVE(road);
        if ((((crv->end - crv->start) & 0xFFF) * crv->inside * 11) / 7 < lbody * 6) return -2;
        int ca = ratan2(lx - crv->Midx, lz - crv->Midz), minAlong;
        minAlong = crv->inside < 10 ? 128 : crv->inside < 20 ? 64 : 32;
        int theta = (ca & 0xFFF) - crv->start;
        distAlong = theta & (crv->inside < 10 ? 0xF80 : crv->inside < 20 ? 0xFC0 : 0xFE0);
        int seg = ((crv->end - crv->start) - minAlong) & 0xFFF;
        if (distAlong >= seg) distAlong = seg;
        numLanes = ROAD_WIDTH_IN_LANES(crv);
    }
    int sx, sz, ex, ez, n = 0, nomore = 0;
    GetNodePos(str, NULL, crv, distAlong, NULL, &sx, &sz, 0);
    GetNodePos(str, NULL, crv, distAlong, NULL, &ex, &ez, numLanes - 1);
    int d2n = ratan2(ex - sx, ez - sz);
    for (int delta = 256; delta < numLanes * 512; delta += 1024) {
        int lane = delta >> 9;
        int cx = sx + FIXEDH(delta * RSIN(d2n)), cz = sz + FIXEDH(delta * RCOS(d2n));
        if (!((str && ROAD_IS_AI_LANE(str, lane)) || (crv && ROAD_IS_AI_LANE(crv, lane)))) continue;
        if (!empty(cx, cz, lbody)) continue;
        if (n >= max) { nomore = 1; break; }
        out[n].x = cx; out[n].z = cz; out[n].row = 0;
        out[n].dir = (d2n + ((int)((unsigned)(rnd * 0x10001) >> lane) & 0x3FF) - 512) & 4095;
        n++;
    }
    if (!nomore && diff != 0) {
        int dA = ((ratan2(px - sx, pz - sz) - d2n) & 0xFFF) < 2048 ? -1024 : 1024;
        int face = diff == 1 ? d2n - dA : d2n, th = d2n + dA;
        int bx = sx + FIXEDH(RSIN(th) * 1500), bz = sz + FIXEDH(RCOS(th) * 1500);
        int spots = numLanes / 2 - 1, add = spots < spare ? spots : spare;
        for (int c = 0; c < add && n < max; c++) {
            int delta = ((spots * (c * 2 + 1)) / (add * 2)) * 1024 + 768;
            out[n].x = bx + FIXEDH(delta * RSIN(d2n)); out[n].z = bz + FIXEDH(delta * RCOS(d2n)); out[n].row = 1;
            out[n].dir = (face + ((int)((unsigned)(rnd * 0x10001) >> (delta >> 9 & 0x1F)) & 0x3FF) - 512) & 4095;
            n++;
        }
    }
    return n;
}

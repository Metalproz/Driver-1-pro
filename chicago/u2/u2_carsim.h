/* C268 U2 (Infrastructure #78): Driver 2's car simulation for stream cars (chase / cutscene cars, CONTROL_TYPE_CUTSCENE).
 *
 * A port of REDRIVER2 (src_rebuild/Game/C) - the functions are Driver 2's own, cited per function in u2_carsim.c:
 *   replays.c cjpPlay / Get (PADRECORD run-length pad stream), handling.c ProcessCarPad, StepCarPhysics (cutscene car),
 *   InitCarPhysics, RebuildCarMatrix, LongQuaternion2Matrix, initOBox, GlobalTimeStep (the single-car path: a stream car
 *   has infinite mass against other cars, so car-car contacts never change its state), wheelforces.c StepOneCar,
 *   AddWheelForcesDriver1, GetFrictionScalesDriver1, ConvertTorqueToAngularAcceleration, objcoll.c CheckScenaryCollisions,
 *   bcollide.c CarBuildingCollision, bcollided2d, bFindCollisionPoint, bFindCollisionTime, cosmetic.c FixCarCos.
 * Integer only, no libc, no pointers kept in the state (the M8 path: the same source builds for mipsel); Driver 2 units.
 * The world comes in through callbacks (surface = dr2roads.c FindSurfaceD2, boxes = the collision cop list), so the same
 * core runs offline (u2_simtest.c, the regression oracle over every chase stream) and in the plugin. Not ported (no effect
 * on a stream car's path): sounds, sparks / debris, damage / denting, tyre tracks, event surfaces / event collisions
 * (Chicago's raised bridges), the player's rubber band.
 * #79: verified bit-exact frame by frame against a private REDRIVER2 trace build (Driver 2's own code, the user's disc):
 * M2 chases 2..14 (12 of 13 for the whole stream; see NOTES 'U2 (C268)' #79). */
#ifndef U2_CARSIM_H
#define U2_CARSIM_H
#include <stdint.h>

typedef struct { int16_t vx, vy, vz, pad; } U2SV;
typedef struct { int16_t m[3][3]; int16_t pad_; int32_t t[3]; } U2MAT;          /* libgte MATRIX */

typedef struct {                       /* dr2types.h CAR_COSMETICS (236 bytes, the LCF layout) */
    U2SV headLight, frontInd, backInd, brakeLight, revLight, policeLight, exhaust, smoke, fire;
    U2SV wheelDisp[4];
    int16_t extraInfo, powerRatio, cbYoffset, susCoeff, traction, wheelSize;
    U2SV cPoints[12];
    U2SV colBox, cog;
    int16_t twistRateX, twistRateY, twistRateZ, mass;
} U2Cos;

typedef struct { int8_t susCompression, locked, onGrass; uint8_t surface; } U2Wheel;

typedef struct {
    /* HANDLING_DATA */
    U2MAT where;
    int32_t acc[4], aacc[4];
    U2Wheel wheel[4];
    int32_t wheel_speed, speed, direction, front_vel, rear_vel, mayBeColliding;
    int8_t changingGear, autoBrake, gear; int16_t revs;
    int32_t obox_loc[3]; int16_t obox_radii[3][3], obox_len[3];
    /* RigidBodyState */
    int32_t fposition[3], orientation[4], linearVelocity[3], angularVelocity[3];
    /* CAR_DATA */
    int32_t hndType, thrust, wheel_angle, lastPad;
    int8_t handbrake, wheelspin;
    /* the car's cosmetics (car_cosmetics[ap.model] after FixCarCos) */
    U2Cos cos;
    /* replay stream position (REPLAY_STREAM PadRecordBuffer / playbackrun) */
    int32_t rec, run, frames;
    int32_t was_on_ground;             /* #87: CAR_DATA wasOnGround (handling.c jump_debris; civ_ai.c InitCar sets 1) */
} U2SimCar;

typedef struct {                       /* objcoll.c BUILDING_BOX + what CarBuildingCollision reads of the model / cop */
    int32_t x, y, z;                   /* bbox.pos (cop pos + rotated box offset; y = cop y + ypos) */
    int32_t xsize, zsize, height, theta;
    int32_t flags2, shape_flags;       /* model flags (SMASHABLE 0x800, NOCOLLIDE shape 0x10) */
    int32_t smashed;                   /* cop->pos.vx == OBJECT_SMASHED_MARK */
    int32_t obj;                       /* #79: the cell object's id for the world's smash callback */
} U2Box;

typedef struct {
    void* u;
    /* FindSurfaceD2(pos) -> normal, point; returns the plane's surface type (-1: no plane = the sea default) */
    int (*surface)(void* u, const int32_t pos[3], int32_t normal[3], int32_t point[3]);
    /* the collision cop list round (x, z) for a car of speed `speed`: Driver 2's sphere test already applied
     * (bounding_sphere + 580 + speed); returns the box count */
    int (*boxes)(void* u, int32_t x, int32_t z, int32_t speed, U2Box* out, int max);
    const int16_t* rcossin;            /* libgte rcossin_tbl (4096 x sin, cos) */
    const int16_t* ratan;              /* libgte ratan_tbl (1025) */
    int32_t wetness;                   /* main.c wetness (rain) */
    /* #79: bcollide.c CarBuildingCollision smashes a SMASHABLE object on a strike (damage_object: cop->pos.vx =
     * OBJECT_SMASHED_MARK -> no more collisions); NULL = the world keeps no smash state */
    void (*smash)(void* u, int32_t obj);
    int32_t cutscene;                  /* gInGameCutsceneActive (1 = an in-game cutscene: a smashable gets no error
                                        * correction); a chase = 0 */
} U2SimWorld;

/* the stream's pad records: n x (pad, analogue, run) bytes, as in the CUT file; length = REPLAY_STREAM_HEADER Length
 * (cutscene.c: CutsceneLength = stream->length; at CutsceneFrameCnt == CutsceneLength ReleaseInGameCutscene drops the
 * cutscene streams -> Get returns the handbrake pad 0x10 from the length-th step on; 0 = no limit) */
typedef struct { const uint8_t* rec; int32_t n; int32_t length; } U2Stream;

void u2sim_init(U2SimCar* cp, const U2Cos* cos, int ext_model, int32_t x, int32_t y, int32_t z, int32_t direction,
                const U2SimWorld* w);
/* one game frame: cjpPlay + ProcessCarPad + StepCarPhysics + GlobalTimeStep (StepOneCar, integration) + DoScenaryCollisions.
 * returns 0 once the stream has no pad left (Get's 0x10 = handbrake pad from then on) */
int u2sim_step(U2SimCar* cp, const U2Stream* st, const U2SimWorld* w);
/* #87: handling.c CheckCarEffects -> jump_debris's physics part (nose_down when the car leaves the ground), main.c runs it
 * after the frame's GlobalTimeStep for MainPlayer.targetCarId (= the chase / tail target): call once per step, after it */
void u2sim_effects(U2SimCar* cp);

#endif

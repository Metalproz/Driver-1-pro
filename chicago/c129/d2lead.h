// C268 #90: the lead AI's data shared by the C129 core (d2lead.cpp, C++ in namespace c129 / mipsel) and the C binding
// (chicago/u2/u2_plugin.c). Plain C structs, Driver 2 units; see d2lead.cpp.
#ifndef C129_D2LEAD_H
#define C129_D2LEAD_H
#define LEAD_NUM_RAND_STATES 17
typedef struct { short vx, vy, vz, pad; } LEAD_SVEC;
typedef struct LEAD_PARAMETERS
{
	int tEnd, tAvelLimit, tDist, tDistMul, tWidth, tWidthMul, tWidth80, tWidth80Mul;
	int hEnd, dEnd, hDist, hDistMul, hWidth, hWidthMul, hWidth80, hWidth80Mul;
} LEAD_PARAMETERS;

typedef struct LEAD_CAR                   // dr2types.h LEAD_CAR (cp->ai.l), types kept
{
	char dstate;
	char ctt;
	short targetDir;
	int targetX;
	int targetZ;
	int currentRoad;
	int lastRoad;
	int nextJunction;
	int nextTurn;
	int nextExit;
	int stuckCount;
	int panicCount;
	int recoverTime;
	int roadPosition;
	int roadForward;
	int boringness;
	int avoid;
	int lastTarget;
	int offRoad;
	int width;
	int d;
	int base_Normal;
	int base_Angle;
	int base_Dir;
	int outsideSpoolRegion;
	int direction;
	int lastDirection;
	char takeDamage;
} LEAD_CAR;

// what persists between frames (the binding keeps it in guest memory with the mission state: rewind / replays / save
// states restore it): the LEAD_CAR + leadai.c's random generator
typedef struct LEAD_SAVE
{
	LEAD_CAR l;
	int randState[LEAD_NUM_RAND_STATES];
	int randIndex;
} LEAD_SAVE;

typedef struct LEAD_COS { LEAD_SVEC colBox; int powerRatio; } LEAD_COS;

// the parts of CAR_DATA leadai.c / ProcessCarPad read and write (Driver 2 units)
typedef struct LEAD_CARDATA
{
	struct {
		struct { short m[3][3]; int t[3]; } where;
		int direction;
		int speed;
		int wheel_speed;
		char autoBrake;
		struct { int surface; } wheel[4];
	} hd;
	struct { struct { int linearVelocity[3]; int angularVelocity[3]; } n; } st;
	struct { LEAD_COS* carCos; } ap;
	struct { LEAD_CAR l; } ai;
	int id;                                // index in car_data (the obstacle loop skips it)
	int wheel_angle;
	int thrust;
	char handbrake;
	char wheelspin;
	int totalDamage;
} LEAD_CARDATA;

// a cell object's collision box (COLLISION_PACKET + the unpacked CELL_OBJECT), from the binding
typedef struct LEAD_BOX
{
	int x, y, z, yang;                     // CELL_OBJECT pos (y as Driver 2's cell object) / yang (0..63)
	int type, xpos, ypos, zpos, cyang, xsize, ysize, zsize;   // COLLISION_PACKET
	int flags2;                            // the model's flags2
} LEAD_BOX;

// binding inputs for one frame
typedef struct LEAD_ENV
{
	int (*cell_boxes)(void* u, int cell_x, int cell_z, LEAD_BOX* out, int max);   // the objects of one map cell
	void* u;
	int (*surface_index)(int x, int z);   // dr2roads.c GetSurfaceIndex (Driver 2's road id, junctions 0x2000 | j; < 0 none)
	int units_across_halved, units_down_halved;
	int player_x, player_z;               // MainPlayer.pos
	int player_car;                       // MainPlayer.playerCarId (-1 on foot)
	int player_car_x, player_car_z, player_car_speed;
	int camera_cnt;                       // CameraCnt (re-randomize at 100)
	int region_ok;                        // valid_region(car) at InitLead (the binding computes Driver 2's 2 x 2 regions)
	const unsigned int* junction_flags;          // the mission's ROUTE_INFO junction words (NULL = the LEV's)
	int n_junction_flags;
	int mirror_y_neg;                     // 1 = car_data (C129's mirror) holds y with the opposite sign (Driver 1's up)
} LEAD_ENV;


#ifdef __cplusplus
extern "C" {
#endif
void c129_lead_init(LEAD_SAVE* sv, LEAD_CARDATA* cp, const LEAD_ENV* env, const LEAD_PARAMETERS* lv);
unsigned int c129_lead_step(LEAD_SAVE* sv, LEAD_CARDATA* cp, const LEAD_ENV* env, const LEAD_PARAMETERS* lv, int* restart);
#ifdef __cplusplus
}
#endif
#endif

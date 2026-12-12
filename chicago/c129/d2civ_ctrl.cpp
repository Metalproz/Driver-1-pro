// C129 phase 3: Driver 2's civ control, cut from REDRIVER2 src_rebuild/Game/C/civ_ai.c (verbatim unless marked [C129]):
// InitCivState 1495-1550, TrafficLightCycle / SetUpTrafficLightPhase 1648-1678, AttemptUnPark 2449-2467,
// CivAccelTrafficRules 2470-2726, SetUpCivCollFlags 2727-2930 (horns dropped: Driver 1 keeps its own sounds; the GTE box
// displacement written out), CivAccel 2931-3031, CivControl 3569- (debug drawing / PassiveCopTasks / CheckPingOut dropped:
// Driver 1 owns cops and the far despawn). PingInCivCar's placement part (1875-2448) is in c129_pingin_place below.
// Host (plugin) and mipsel (PS1 path) build. See NOTES "C129 phase 3 design".
#include "compat.h"

int InitCivState(CAR_DATA * cp, EXTRA_CIV_DATA * extraData)
{
	CIV_STATE* cs = &cp->ai.c;

	cp->controlType = CONTROL_TYPE_CIV_AI;

	if (extraData == NULL)
		cp->ai.c.thrustState = CIV_AI_THRUST_ACCELERATE;
	else
		cp->ai.c.thrustState = extraData->thrustState;

	// not moving in that state
	if (cp->ai.c.thrustState == CIV_AI_THRUST_STOP)
	{
		if (extraData == NULL)
			cp->ai.c.ctrlState = CIV_AI_CTRL_DRIVE;
		else
			cp->ai.c.ctrlState = extraData->ctrlState;

		return 1;
	}

	if (extraData == NULL)
		cs->currentRoad = GetSurfaceIndex((VECTOR*)cp->hd.where.t);	// [C129] geometric (c129_road_in_cell)
	else
		cs->currentRoad = extraData->surfInd;

	// init road and nodes
	if (cs->currentRoad > -1)
	{
		DRIVER2_ROAD_INFO roadInfo;

		cp->ai.c.currentNode = 0;
		cp->ai.c.pnode = NULL;
		cp->ai.c.ctrlNode = NULL;
		cp->ai.c.turnNode = -1;

		if(GetSurfaceRoadInfo(&roadInfo, cs->currentRoad))
		{
			cp->ai.c.maxSpeed = speedLimits[ROAD_SPEED_LIMIT(&roadInfo)];
			
			InitNodeList(cp, extraData);

			cp->ai.c.pnode = &cp->ai.c.targetRoute[0];
			cp->hd.where.t[0] = cp->ai.c.pnode->x;
			cp->hd.where.t[2] = cp->ai.c.pnode->z;

			return 1;
		}
	}

	CIV_STATE_SET_CONFUSED(cp);

	return 0;
}


void SetUpTrafficLightPhase(void)
{
	junctionLightsPhase[0] = TrafficLightCycle(0);
	junctionLightsPhase[1] = TrafficLightCycle(1);
}

// [D] [T]
int TrafficLightCycle(int exit)
{
	int timeCnt;

	timeCnt = CameraCnt - frameStart & 511;

	if (exit == 0 || exit == 2)
	{
		if (timeCnt < 256)
			return 1;

		timeCnt -= 256;
	}
	else if (timeCnt > 255)
		return 1;

	if (timeCnt < 150)
		return 3;
	else if (timeCnt >= 200)
		return 1;

	return 2;
}


void AttemptUnPark(CAR_DATA * cp)
{
	unsigned char oldLane;
	DRIVER2_ROAD_INFO roadInfo;

	InitCivState(cp, NULL);

	oldLane = cp->ai.c.currentLane;
	
	if(GetSurfaceRoadInfo(&roadInfo, cp->ai.c.currentRoad))
	{
		cp->ai.c.currentLane = CheckChangeLanes(roadInfo.straight, roadInfo.curve, cp->ai.c.targetRoute[0].distAlongSegment, cp, 0);

		if (oldLane == cp->ai.c.currentLane || ROAD_IS_AI_LANE(&roadInfo, cp->ai.c.currentLane) == 0)
		{
			// shut off. Unknown intention
			CIV_STATE_SET_CONFUSED(cp);
		}
	}
}

int sideMul = 10;
int c129_c576 = 0;              // [C576 #192] CHI_C576 STOP_AT_NODE approach floor gain (0 = Driver 2 exactly; plugin sets it)
int c129_c782 = 0;              // [C782 #302] CHI_C782: CivControl's 'never unpark the cop model' on Driver 1's model index (plugin sets it)
int c129_c576min = 24000;       // [C576 #192] its minimum (wheel_speed units, ~6 D2 units / frame)
int c129_dnode[MAX_CARS + 2];   // [C576 #192] test aid: distToNode at the last CivAccelTrafficRules
int c129_yobst[MAX_CARS + 2];   // [C576 #192] test aid: the car a YIELD-state car waits for (-1 none), read by the plugin log
int collDat = 0;
int carnum = 0;
const int newAccel = 2000;

// [D] [T]
int CivAccelTrafficRules(CAR_DATA * cp, int* distToNode)
{
	CAR_COSMETICS* car_cos;
	CAR_DATA* lcp;
	int tangent;
	int normal;
	int lbody;
	int wbody;

	car_cos = cp->ap.carCos;
	lbody = car_cos->colBox.vz;
	wbody = car_cos->colBox.vx;
	c129_dnode[cp->id] = *distToNode;	// [C576 #192] test aid only

	// why only first car must die?
	// P.S. it's the only one with the music
	if (cp->id == 1 && cp->ai.c.carMustDie == 1)
	{
		cp->ai.c.thrustState = CIV_AI_THRUST_STOP;
		cp->ai.c.ctrlState = CIV_AI_CTRL_DIED_WITH_MUSIC;
		cp->ai.c.carMustDie = 0;
	}

	switch (cp->ai.c.thrustState)
	{
		case CIV_AI_THRUST_ACCELERATE:
		{
			cp->ai.c.brakeLight = 0;

			if (cp->ai.c.ctrlNode)
			{
				int properVel;
				int brakeDist;

				if (!IS_NODE_VALID(cp, cp->ai.c.ctrlNode))
				{
					CIV_STATE_SET_CONFUSED(cp);
					return 0;
				}

				properVel = cp->hd.wheel_speed;
				brakeDist = (properVel * FIXEDH(properVel)) / (newAccel * 2);

				if (ABS(brakeDist) > *distToNode)
				{
					properVel -= 120000;
					brakeDist = *distToNode - lbody * 3;

					if (brakeDist < 0)
					{
						if (lbody * 3 - *distToNode > 2)
						{
							properVel /= *distToNode - lbody * 3;
						}
					}
					else if (brakeDist > 2)
					{
						properVel /= *distToNode - lbody * 3;
					}

					cp->ai.c.velRatio = properVel;
					cp->ai.c.thrustState = CIV_AI_THRUST_STOP_AT_NODE;
				}
			}


			if (FIXEDH(cp->hd.wheel_speed) > cp->ai.c.maxSpeed)
				return newAccel >> 2;

			return newAccel;
		}
		case CIV_AI_THRUST_STOP_AT_NODE:
		{
			int properVel;
			int distToEnd;
			int accelRatio;

			if (cp->ai.c.ctrlState == CIV_AI_CTRL_PARKED || cp->ai.c.ctrlState == CIV_AI_CTRL_STOP_AT_NODE)
				distToEnd = 100;
			else
				distToEnd = lbody * 3;

			cp->ai.c.brakeLight = 1;

			if (cp->ai.c.ctrlNode != NULL && cp->ai.c.ctrlNode->pathType != 127)
			{
				if (cp->ai.c.ctrlState == CIV_AI_CTRL_WAIT_TRAFFIC_LIGHT && junctionLightsPhase[cp->ai.c.trafficLightPhaseId] == 3)
				{
					cp->ai.c.thrustState = CIV_AI_THRUST_ACCELERATE;
					cp->ai.c.ctrlNode = NULL;

					return newAccel;
				}

				if (*distToNode < distToEnd + 32) // [A] add some number to make Havana cops not getting stuck while yielding
				{
					if (cp->ai.c.ctrlState == CIV_AI_CTRL_YIELD_STRAIGHT)
					{
						cp->ai.c.thrustState = CIV_AI_THRUST_ACCELERATE;
						cp->ai.c.ctrlNode = NULL;

						return newAccel;
					}

					accelRatio = (-cp->hd.wheel_speed) / 4;

					cp->ai.c.thrustState = CIV_AI_THRUST_STOP;
				}
				else
				{
					if (cp->ai.c.ctrlState == CIV_AI_CTRL_YIELD_STRAIGHT)
					{
						properVel = (*distToNode - distToEnd) * cp->ai.c.velRatio + 70000;
					}
					else if (distToEnd < *distToNode)
					{
						properVel = cp->ai.c.velRatio * ((*distToNode - distToEnd) + 100);
						// [C576 #192] beyond Driver 2 (CHI_C576): a car that entered STOP_AT_NODE slowly gets a tiny velRatio, so this target speed
						// stays near 0 far from the stop point; Driver 2's smooth wheel speed still creeps there, Driver 1's noisy wheel speed near
						// 0 makes the controller jitter between +newAccel and -2 newAccel and the car stands short of the node for seconds (yield
						// turns at outward junctions). Floor: (distance left) x c129_c576 (FIXEDH -> units / frame = distance / (4096 / gain)),
						// 0 at the stop point -> it still stops exactly where Driver 2 stops.
						if (c129_c576 > 0 && (cp->ai.c.ctrlState == CIV_AI_CTRL_YIELD_TURN || cp->ai.c.ctrlState == CIV_AI_CTRL_WAIT_TRAFFIC_LIGHT))	// junction stops only (not parking)
						{
							int fl = (*distToNode - distToEnd) * c129_c576;	// + a minimum creep above the wheel-speed noise (like
							if (fl < c129_c576min)								// YIELD_STRAIGHT's own + 70000 floor just above)
								fl = c129_c576min;
							if (properVel < fl)
								properVel = fl;
						}
					}
					else
					{
						properVel = 0;
					}

					accelRatio = ((properVel - cp->hd.wheel_speed) * newAccel) / 15;
				}

				if (IS_NODE_VALID(cp, cp->ai.c.ctrlNode))
				{
					if (accelRatio <= newAccel)
					{
						if (accelRatio < newAccel * -2)
							return newAccel * -2;
						else
							return accelRatio;
					}

					return newAccel;
				}
			}

			CIV_STATE_SET_CONFUSED(cp);
			return 0;
		}
		case CIV_AI_THRUST_STOP:
		{
			break;
		}
		case 5:	// unused state
		case CIV_AI_THRUST_YIELD:
		{
			int distToObstacle;
			int checkObstDist;
			int carDir;
			int dx, dz;

			cp->ai.c.brakeLight = 1;

			if (cp->ai.c.ctrlState == CIV_AI_CTRL_YIELD_TURN)
				checkObstDist = 2048;
			else
				checkObstDist = 512;

			carDir = cp->hd.direction;
			distToObstacle = 0x7fffff;
			c129_yobst[cp->id] = -1;	// [C576 #192] test aid only

			lcp = &car_data[MAX_CARS-1];
			while (lcp >= car_data)
			{
				if (lcp->ai.c.thrustState != CIV_AI_THRUST_STOP &&
					lcp->ai.c.ctrlState != CIV_AI_CTRL_YIELD_TURN &&		// [A] don't check cars that are yielding
					lcp != cp && 
					lcp->controlType != CONTROL_TYPE_NONE)
				{
					dx = lcp->hd.where.t[0] - cp->hd.where.t[0];
					dz = lcp->hd.where.t[2] - cp->hd.where.t[2];

					tangent = FIXEDH(dx * RSIN(carDir) + dz * RCOS(carDir));
					normal  = FIXEDH(dx * RCOS(carDir) - dz * RSIN(carDir));

					if (tangent > 0)
					{
						// keep it 6. Does work alright
						if (ABS(normal) < wbody * sideMul * 6 && tangent < distToObstacle)
						{
							distToObstacle = tangent;
							c129_yobst[cp->id] = (int)(lcp - car_data);	// [C576 #192] test aid only
						}
					}
				}
				lcp--;
			}

			if (distToObstacle <= checkObstDist)
			{
				int speed;
				speed = (-cp->hd.wheel_speed) / 4; // is that a brake dist?

				if (speed <= newAccel)
				{
					if (speed < newAccel * -2)
						return newAccel * -2;
					else
						return speed;
				}

				return newAccel;
			}

			cp->ai.c.ctrlState = CIV_AI_CTRL_DRIVE;
			cp->ai.c.thrustState = CIV_AI_THRUST_ACCELERATE;
			cp->ai.c.ctrlNode = 0;

			return newAccel;
		}
		default:
		{
			CIV_STATE_SET_CONFUSED(cp);
			return 0;
		}
	}

	// switch lights
	switch (cp->ai.c.ctrlState)
	{
		case CIV_AI_CTRL_WAIT_TRAFFIC_LIGHT:
			if (junctionLightsPhase[cp->ai.c.trafficLightPhaseId] == 3)
				cp->ai.c.thrustState = CIV_AI_THRUST_ACCELERATE;
		case 2:	// unused state
			cp->ai.c.brakeLight = 1;
			return 0;
		case 3:	// unused state
			cp->ai.c.thrustState = 5;
			cp->ai.c.brakeLight = 1;
			break;
		case CIV_AI_CTRL_YIELD_TURN:
			cp->ai.c.thrustState = CIV_AI_THRUST_YIELD;
			cp->ai.c.brakeLight = 1;
			break;
		default:
			cp->ai.c.brakeLight = 0;
			break;
	}

	return 0;
}

int brakeLength[MAX_CARS];

int CAR_PAUSE_START = 100;
// [C129] horns: Driver 2 starts a horn here (2 channels); the plugin may play one from c129_horn_req (car index)
int c129_horn_req[MAX_CARS + 1];
// [C204 g/i] Driver 2's Tanner collider (TANNER_COLLIDER_CARID): on foot = 1, position (D2 units, y as car y) / direction
int c129_tanner_on, c129_tanner_pos[3], c129_tanner_dir;

// [D] [T]
void SetUpCivCollFlags(void)
{
	CAR_DATA* cp0;
	CAR_DATA* cp1;
	CAR_COSMETICS* car0_cos;
	CAR_COSMETICS* car1_cos;
	SVECTOR boxDisp;
	int cp0Length;
	int cp0Computed;
	int i;

	CDATA2D cd[2];

	ClearMem((char*)brakeLength, sizeof(brakeLength));

	for (cp0 = &car_data[MAX_CARS - 1]; cp0 >= car_data; cp0--)
	{
		int extraLength;
		int cp0BrakeLength;

		if (cp0->controlType != CONTROL_TYPE_CIV_AI)
		{
			continue;
		}

		extraLength = FIXEDH(cp0->hd.wheel_speed);

		if (cp0->wheel_angle < 61)
			extraLength *= 13;
		else
			extraLength *= 4;

		extraLength = ABS(extraLength);

		car0_cos = cp0->ap.carCos;
		cp0Length = car0_cos->colBox.vz;

		cd[0].length[0] = cp0Length + extraLength + 93;
		cd[0].x.vx = cp0->hd.where.t[0];
		cd[0].x.vy = cp0->hd.where.t[1];
		cd[0].x.vz = cp0->hd.where.t[2];

		cp0Computed = 0;
		cp0BrakeLength = brakeLength[cp0->id];

		for (cp1 = &car_data[MAX_CARS];  cp1 >= car_data; cp1--)
		{
			int dist, isTanner;
			int brake, boxOverlap;

			if (cp1->controlType == CONTROL_TYPE_NONE || cp1 == cp0)
			{
				continue;
			}

			car1_cos = cp1->ap.carCos;

			isTanner = 0;
			if (CAR_INDEX(cp1) == TANNER_COLLIDER_CARID)	// [C204 g/i] Tanner on foot (c129_tanner; MainPlayer.pos / dir)
			{
				if (!c129_tanner_on)
				{
					continue;
				}

				cd[1].length[0] = 60;
				cd[1].length[1] = 60;
				cd[1].x.vx = c129_tanner_pos[0];
				cd[1].x.vy = c129_tanner_pos[1];
				cd[1].x.vz = c129_tanner_pos[2];
				cd[1].theta = c129_tanner_dir;

				isTanner = 1;
			}
			else
			{
				cd[1].length[0] = car1_cos->colBox.vz;
				cd[1].length[1] = car1_cos->colBox.vx;
				cd[1].x.vx = cp1->hd.oBox.location.vx;
				cd[1].x.vy = cp1->hd.oBox.location.vy;
				cd[1].x.vz = cp1->hd.oBox.location.vz;
				cd[1].theta = cp1->hd.direction;
			}

			dist = ((cd[0].length[0] + cd[1].length[0]) * 3) / 2;

			if (ABS(cd[0].x.vx - cd[1].x.vx) >= dist ||
				ABS(cd[0].x.vz - cd[1].x.vz) >= dist ||
				ABS(cd[0].x.vy - cd[1].x.vy) >= 500)
			{
				continue;
			}

			if (cp0Computed == 0)
			{
				cd[0].length[1] = car0_cos->colBox.vx;
				cd[0].theta = cp0->hd.direction;

				boxDisp.vx = -car0_cos->cog.vx;
				boxDisp.vy = -car0_cos->cog.vy;
				boxDisp.vz = (extraLength - car0_cos->cog.vz) + 93;

				// [C129] gte rtv0tr with the car's rotation + translation (where.m, where.t), as the GTE (>> 12)
				{
					const short (*m)[3] = cp0->hd.where.m;
					cd[0].x.vx = cp0->hd.where.t[0] + ((m[0][0] * boxDisp.vx + m[0][1] * boxDisp.vy + m[0][2] * boxDisp.vz) >> 12);
					cd[0].x.vy = cp0->hd.where.t[1] + ((m[1][0] * boxDisp.vx + m[1][1] * boxDisp.vy + m[1][2] * boxDisp.vz) >> 12);
					cd[0].x.vz = cp0->hd.where.t[2] + ((m[2][0] * boxDisp.vx + m[2][1] * boxDisp.vy + m[2][2] * boxDisp.vz) >> 12);
				}
				cp0Computed = 1;
			}

			// do overlap test between boxes
			if (!bcollided2d(cd, &boxOverlap))
			{
				continue;
			}

			brake = MAX(1, (cd[0].length[0] - cp0Length) - boxOverlap);

			if (cp0BrakeLength == 0 || brake < cp0BrakeLength)
			{
				cp0BrakeLength = brake;
				brakeLength[cp0->id] = cp0BrakeLength;
			}

			// don't do anything further when it tries to park
			if (cp0->ai.c.thrustState == CIV_AI_THRUST_STOP)
			{
				continue;
			}

			// wait for Tanner to get into car
			if (isTanner)
			{
				cp0->ai.c.carPauseCnt = CAR_PAUSE_START;
			}

			// do horns ([C129] request only; Driver 2's two-channel horn logic is the plugin's)
			if (cp0->ai.c.thrustState != CIV_AI_THRUST_STOP && (isTanner || cp1->controlType == CONTROL_TYPE_PLAYER))
				c129_horn_req[cp0->id] = 1;
		} // for cp1
	} // for cp0
}

// [D] [T]

int CivAccel(CAR_DATA * cp)
{
	CIV_ROUTE_ENTRY* node;
	int distToNode;
	int ret;

	node = cp->ai.c.ctrlNode;
	carnum = CAR_INDEX(cp);

	// [C129] a car that drives on at a green light after stopping for it (thrust ACCELERATE, ctrlNode still the stop node)
	// leaves the light through STOP_AT_NODE's green branch (ctrlNode = NULL) once brakeDist exceeds the distance to the node;
	// on Driver 1's physics the take-off is slower, so the car can pass the node first: the node is then invalidated and
	// STOP_AT_NODE gets confused (car stands in the junction). A car past its light's node leaves the light the same way.
	if (node && cp->ai.c.thrustState == CIV_AI_THRUST_ACCELERATE && cp->ai.c.ctrlState == CIV_AI_CTRL_WAIT_TRAFFIC_LIGHT)
	{
		int past = !IS_NODE_VALID(cp, node) || node->pathType == 127;

		if (!past)
			past = FIXEDH((node->x - cp->hd.where.t[0]) * RSIN(cp->hd.direction) + (node->z - cp->hd.where.t[2]) * RCOS(cp->hd.direction)) < 0;

		if (past)
		{
			cp->ai.c.ctrlNode = NULL;
			node = NULL;
		}
	}

	if (node == NULL || cp->ai.c.thrustState == CIV_AI_THRUST_STOP)
	{
		distToNode = -1;
	}
	else
	{
		int dx, dz;
		dx = cp->hd.where.t[0] - node->x;
		dz = cp->hd.where.t[2] - node->z;

		distToNode = SquareRoot0(dx * dx + dz * dz);
	}

	if (cp->ai.c.thrustState != CIV_AI_THRUST_STOP && node && node->pathType == 127)
	{
		distToNode = -distToNode;
	}

	ret = CivAccelTrafficRules(cp, &distToNode);

	if (cp->ai.c.thrustState != CIV_AI_THRUST_STOP)
	{
		int lbd2;
		int lbody;
		int tmpret;
		int brakeDist;

		collDat = brakeLength[cp->id];

		lbody = cp->ap.carCos->colBox.vz;

		// brake in front of obstacles
		if (collDat != 0)
		{
			int sf, c1, c2;
			sf = lbody / 2;

			if (collDat < lbody * 2)
			{
				if (/*lbody * 2 < collDat &&*/ sf <= collDat)	// [A] ancient bug fix
				{
					sf = sf - lbody * 2;
					tmpret = ((collDat + lbody * -2) * -100) / sf + 100;
				}
				else if (sf < collDat && (lbody / 4) <= collDat)
				{
					c2 = (lbody / 4) - sf;
					tmpret = ((collDat - sf) * -300) / c2 + 400;
				}
				else
				{
					tmpret = 100;
				}
			}
			else
			{
				tmpret = 0;
			}

			tmpret = (newAccel * tmpret) / 100;
			brakeDist = (-cp->hd.wheel_speed) / 4;

			if (tmpret >= brakeDist)
			{
				if (brakeDist < tmpret * -2)
					tmpret *= -2;
				else
					tmpret = brakeDist;
			}

			if (ret > tmpret)
				ret = tmpret;
		}

		// stop car if interrupted by pedestrian Tanner
		if (cp->ai.c.carPauseCnt > 0 && collDat == 0)
		{
			int spd;
			spd = cp->hd.wheel_speed;

			if (ABS(FIXEDH(spd)) < 3)
			{
				ret = (-spd) / 4;
				cp->ai.c.carPauseCnt -= 1;
			}
		}
	}

	return ret;
}

// [D] [T]  (civ_ai.c 3569-; [A] changes kept as in REDRIVER2, debug drawing / PassiveCopTasks / CheckPingOut dropped)
int CivControl(CAR_DATA* cp)
{
	int thrust;
	int steer;

	if (cp->controlType == CONTROL_TYPE_CIV_AI)
	{
		if (cp->ai.c.changeLaneIndicateCount != 0)
			cp->ai.c.changeLaneIndicateCount--;

		if (cp->ai.c.ctrlState == CIV_AI_CTRL_PARKED && cp->ai.c.thrustState == CIV_AI_THRUST_STOP &&
			cp->totalDamage < 4 && (cp->ap.model != (c129_c782 ? 1 : 3) && (Random2(0) + (25 - cp->id) * 16 & 0xff8) == 0xf00))
			// [C782 #302] Driver 2's model 3 = residentCarModels[3] = the police car (civ_ai.c 3580-3581: a parked cop body never
			// unparks); ap.model here is Driver 1's index (c129_mirror: car +2), whose police model is 1 and whose model 3 is a
			// civilian -> with CHI_C782 the test reads Driver 1's police model (0 = the verbatim index, today's behaviour)
		{
			AttemptUnPark(cp);
		}

		steer = cp->wheel_angle;

		if (cp->ai.c.thrustState != CIV_AI_THRUST_STOP)
			steer = CivSteerAngle(cp);

		thrust = CivAccel(cp);
		if (thrust != 0) // [A] reduce acceleration when steering is applied
			thrust = CivAccel(cp) - MAX(ABS(steer), 4) * 3;

		// [A] fix backwards crawl
		if (thrust < 0 && cp->hd.wheel_speed < 100)
			thrust = 0;

		cp->wheel_angle = steer;
		cp->thrust = thrust;
	}

	return 1;
}

// [C129] RoadInCell / GetSurfaceIndex without Driver 2's surface regions: the straight or curve whose lanes cover the
// point (straight: |along| <= length / 2 and |side| <= lanes * 512; curve: radius within its lanes and the angle within
// start..end). Junction areas and off-road answer -1 (PingIn wants straights / curves only; InitCivState gets confused
// there as Driver 2 does on a junction surface).
int c129_road_in_cell(int x, int z)
{
	int i;

	for (i = 0; i < NumDriver2Straights; i++)
	{
		DRIVER2_STRAIGHT* st = Driver2StraightsPtr + i;
		int dx = x - st->Midx, dz = z - st->Midz;
		int half = st->length / 2, w = ROAD_LANES_COUNT(st) * 512;

		if (ABS(dx) > half + w || ABS(dz) > half + w)
			continue;

		int along = FIXEDH(dx * RSIN(st->angle) + dz * RCOS(st->angle));
		int side = FIXEDH(dx * RCOS(st->angle) - dz * RSIN(st->angle));

		if (ABS(along) <= half && ABS(side) <= w)
			return i;
	}

	for (i = 0; i < NumDriver2Curves; i++)
	{
		DRIVER2_CURVE* cv = Driver2CurvesPtr + i;
		int dx = x - cv->Midx, dz = z - cv->Midz;
		int r0 = cv->inside * 1024, r1 = (cv->inside + ROAD_LANES_COUNT(cv)) * 1024;

		if (ABS(dx) > r1 || ABS(dz) > r1)
			continue;

		int r = SquareRoot0(dx * dx + dz * dz);

		if (r < r0 || r > r1)
			continue;

		if (((ratan2(dx, dz) - cv->start) & 4095) <= ((cv->end - cv->start) & 4095))
			return 0x4000 | i;
	}

	return -1;
}

int GetSurfaceIndex(VECTOR* pos)
{
	return c129_road_in_cell(pos->vx, pos->vz);
}

char cookieCount = 0;
int closeEncounter = 3;
// [C261] (Infrastructure #69): c129_ric_fn = Driver 2's own RoadInCell (dr2roads.c, on the D2 surface data the plugin holds;
// NULL = the geometric c129_road_in_cell above); c129_cop_ping = this PingIn is Driver 2's requestCopCar one (civ_ai.c
// PingInCivCar: ring of 56 cookies at PINGIN_DIST_WANTED_MULT, no parking lanes, no minDistAlong clamp)
int (*c129_ric_fn)(int x, int z) = 0;
// [C285] (Infrastructure #82): Driver 2's RoadInCell also sets pos->vy = sdHeightOnPlane(pos, road plane) + 256 (the
// road's level), which PingInCivCar keeps as pos[1] (InitCar: MapHeight at that level) and uses in its dy < 800 spacing
// check; NULL = randomLoc.vy stays baseY (the player's y, as before C285)
int (*c129_ric_y_fn)(int x, int z, int* vy) = 0;
int c129_cop_ping = 0;
// [C268 #87] c129_limo_ping = this PingIn is mission.c MRCreateCar's PingInCivCar(666) (car target type 2, M33's limo):
// lane 1 (2048 ring as every civilian; REDRIVER2's [A] 1024 ring is not Driver 2's)
int c129_limo_ping = 0;
// [C769 #291] c129_c769 != 0: the limo's PingInCivCar(666) takes Driver 2's own ring only (civ_ai.c PingInCivCar: cookie
// (cookieCount * 4096) / 44 x PINGIN_DIST_MULT 8 x 2048 round the player), never C300's Extra-draw forward ring (14 x 2048 =
// 28-30k D2, past CheckPingOut's 24000: M33 failed 'you let him get away' at core f96) nor C436's chase ring (both user rules
// beyond Driver 2, meant for ordinary traffic). 0 = as before (CHI_C769, runtime, default OFF; set by u2_plugin.c)
int c129_c769 = 0;
// [C353 #115] c129_ping_cookie >= 0: this PingIn takes its spot from a stored ping packet (replays.c GetPingInfo during an
// in-game chase: civ_ai.c PingInCivCar's IsPingInfoAvailable branch = one cookie, no ring search); -1 = the randomized ring
int c129_ping_cookie = -1;
#define PINGIN_DIST_WANTED_MULT	(10)
int roadSeg = 0;
int currentAngle = 0;

#define PINGIN_DIST_MULT		(8)

// [C300 #96] Extra draw distance (Driver 1 Pro option; Driver 2 has none): its view reaches ~29500 D2 units, past Driver 2's
// ping-in ring (8 / 10 x 2048), so new cars appeared in plain view ahead. While c129_xd_mult != 0 a cookie whose direction lies
// within the player's forward cone (dot with (c129_xd_fx, c129_xd_fz), 4096 scale, above c129_xd_cos x 4096) takes the ring
// c129_xd_mult instead (set by the plugin: outside the drawn car range); every other cookie keeps Driver 2's ring.
int c129_xd_mult = 0, c129_xd_fx = 0, c129_xd_fz = 0, c129_xd_cos = 0;
// [C436 #146] extra chase-mission PingIns (user rule beyond Driver 2): while c129_c436_near != 0 a cookie whose direction lies
// OUTSIDE the camera's view cone (dot with (c129_c436_fx, c129_c436_fz), 4096 scale, at or below c129_c436_cos x 4096) takes the
// closer ring c129_c436_near x 2048; c129_c436_cookie >= 0 = the ring search starts after that cookie (derived from the chase
// number + mission frame by the plugin, not from the previous pings). 0 / -1 = Driver 2's ring as before.
int c129_c436_near = 0, c129_c436_fx = 0, c129_c436_fz = 0, c129_c436_cos = 0, c129_c436_cookie = -1;

// [C129] PingInCivCar (civ_ai.c 1875-2448) up to InitCar, for the car `newCar` (Driver 1 chose the slot, model and
// palette): the randomized cookie ring around (baseX, baseZ) at y baseY, RoadInCell, the lane pick (parking lanes while
// numParkedCars < maxParkedCars), straight / curve bounds, the spacing checks against every car, then the car's position
// (lane point), direction and EXTRA_CIV_DATA. Returns 1 with *civDatOut / pos / dir / lane filled, 0 when Driver 2 would
// not ping in this time (the caller tries again next frame, as Driver 2's main loop does).
int c129_pingin_place(CAR_DATA* newCar, int baseX, int baseY, int baseZ, EXTRA_CIV_DATA* civDatOut, int* pos, int* dirOut, int* laneOut)
{
	DRIVER2_ROAD_INFO roadInfo;
	EXTRA_CIV_DATA civDat;
	u_char possibleLanes[12];
	VECTOR randomLoc;
	int dir;
	int lane;
	int tryPingInParkedCars;
	int lbody;
	int i;
	char cookieCountStart;
	u_int retDistSq;
	CAR_DATA* carCnt;
	int count;

	civDat.distAlongSegment = -5;
	lane = -1;
	dir = 0xffffff;

	tryPingInParkedCars = 0;

	if (c129_cop_ping == 0 && numParkedCars < maxParkedCars)
		tryPingInParkedCars = 1;

	if (c129_ping_cookie >= 0)
	{
		// [C353 #115] civ_ai.c PingInCivCar, IsPingInfoAvailable: the stored cookie round the world centre (the chase car)
		int angle;
		int dx, dz;

		cookieCount = (char)c129_ping_cookie;
		angle = (cookieCount * 4096) / 44;
		dx = RSIN(angle) * PINGIN_DIST_MULT;
		dz = RCOS(angle) * PINGIN_DIST_MULT;

		randomLoc.vx = baseX + FIXEDH(dx) * 2048;
		randomLoc.vy = baseY;
		randomLoc.vz = baseZ + FIXEDH(dz) * 2048;

		if (c129_ric_y_fn)
			roadSeg = c129_ric_y_fn(randomLoc.vx, randomLoc.vz, &randomLoc.vy);
		else
			roadSeg = c129_ric_fn ? c129_ric_fn(randomLoc.vx, randomLoc.vz) : c129_road_in_cell(randomLoc.vx, randomLoc.vz);
	}
	else
	// randomized pings
	{
		int angle;
		int dx, dz;

		const int maxCookies = c129_cop_ping ? 55 : 43;

		if (c129_cop_ping == 0 && cookieCount > 43)
			cookieCount -= 25;

		if (c129_c436_cookie >= 0 && !(c129_c769 && c129_limo_ping))
			cookieCount = (char)(c129_c436_cookie % 44);	// [C436 #146] ([C769] not for the limo)

		cookieCountStart = cookieCount;

		do {
			if (cookieCount < maxCookies)
				cookieCount++;
			else
				cookieCount = 0;

			if (cookieCount == cookieCountStart)
			{
				break;
			}

			if (c129_cop_ping)
			{
				angle = (cookieCount * 4096) / 56;
				dx = RSIN(angle) * PINGIN_DIST_WANTED_MULT;
				dz = RCOS(angle) * PINGIN_DIST_WANTED_MULT;
			}
			else
			{
				angle = (cookieCount * 4096) / 44;
				dx = RSIN(angle) * PINGIN_DIST_MULT;
				dz = RCOS(angle) * PINGIN_DIST_MULT;
			}

			if (c129_xd_mult && !(c129_c769 && c129_limo_ping) && RSIN(angle) * c129_xd_fx + RCOS(angle) * c129_xd_fz > c129_xd_cos * 4096)
			{
				dx = RSIN(angle) * c129_xd_mult;	// [C300 #96]
				dz = RCOS(angle) * c129_xd_mult;
			}

			if (c129_c436_near && !(c129_c769 && c129_limo_ping) && RSIN(angle) * c129_c436_fx + RCOS(angle) * c129_c436_fz <= c129_c436_cos * 4096)
			{
				dx = RSIN(angle) * c129_c436_near;	// [C436 #146] out of the camera's view: the closer ring
				dz = RCOS(angle) * c129_c436_near;
			}

			randomLoc.vx = baseX + FIXEDH(dx) * 2048;
			randomLoc.vy = baseY;
			randomLoc.vz = baseZ + FIXEDH(dz) * 2048;

			if (c129_ric_y_fn)
				roadSeg = c129_ric_y_fn(randomLoc.vx, randomLoc.vz, &randomLoc.vy);
			else
				roadSeg = c129_ric_fn ? c129_ric_fn(randomLoc.vx, randomLoc.vz) : c129_road_in_cell(randomLoc.vx, randomLoc.vz);

		} while (!IS_STRAIGHT_SURFACE(roadSeg) && !IS_CURVED_SURFACE(roadSeg));
	}

	if (!GetSurfaceRoadInfo(&roadInfo, roadSeg))
		return 0;

	{
		int numPossibleLanes;
		int numLanes;
		int allowedToPark;

		if (ROAD_LANES_COUNT(&roadInfo) == 0) // BAD ROAD
			return 0;

		numLanes = ROAD_WIDTH_IN_LANES(&roadInfo);

		numPossibleLanes = 0;

		// Caine's Cash limo spawned always on lane 1 (PingInCivCar(666)). [C268 #87] a road narrower than 2 lanes: next try
		if (c129_limo_ping)
		{
			if (numLanes < 2)
				return 0;
			lane = 1;
		}
		else
		{
		for (i = 0; i < numLanes && numPossibleLanes < 12; i++)
		{
			allowedToPark = ROAD_IS_PARKING_ALLOWED_AT(&roadInfo, i);

			// pick only non-parkable driveable lanes if parked cars not requested
			if (tryPingInParkedCars && allowedToPark || ROAD_IS_AI_LANE(&roadInfo, i) && !allowedToPark)
				possibleLanes[numPossibleLanes++] = i;
		}

		if (numPossibleLanes == 0)
			return 0;

		lane = possibleLanes[(Random2(0) >> 8) % numPossibleLanes];
		}

		ClearMem((char*)&civDat, sizeof(civDat));

		// check if need to make a parked car
		if (ROAD_IS_PARKING_ALLOWED_AT(&roadInfo, lane))
		{
			civDat.thrustState = CIV_AI_THRUST_STOP;
			civDat.ctrlState = CIV_AI_CTRL_EMPTY;

			// set to drive off
			if (ROAD_IS_AI_LANE(&roadInfo, lane))
				civDat.ctrlState = CIV_AI_CTRL_PARKED;
		}
		else
		{
			// Car is not active. Permanently parked
			if (ROAD_IS_AI_LANE(&roadInfo, lane) == 0)
				return 0;

			civDat.thrustState = CIV_AI_THRUST_ACCELERATE;
			civDat.ctrlState = CIV_AI_CTRL_DRIVE;
		}
	}

	lbody = newCar->ap.carCos->colBox.vz;

	// check bounds
	if (IS_STRAIGHT_SURFACE(roadSeg))
	{
		int theta;
		int minDistAlong;
		int scDist;
		int dx, dz;

		scDist = lbody * 2;
		minDistAlong = c129_cop_ping ? 0 : lbody * 3;

		if (roadInfo.straight->length <= (scDist + lbody) * 2) // don't spawn outside straight
			return 0;

		dx = randomLoc.vx - roadInfo.straight->Midx;
		dz = randomLoc.vz - roadInfo.straight->Midz;

		theta = roadInfo.straight->angle - ratan2(dx, dz);

		civDat.distAlongSegment = (roadInfo.straight->length / 2) + FIXEDH(RCOS(theta) * SquareRoot0(dx * dx + dz * dz));

		if (c129_cop_ping == 0)
		{
			if (civDat.distAlongSegment < minDistAlong)
				civDat.distAlongSegment = minDistAlong;

			if (roadInfo.straight->length - civDat.distAlongSegment < minDistAlong)
				civDat.distAlongSegment = roadInfo.straight->length - minDistAlong;
		}

		if (ROAD_LANE_DIR(roadInfo.straight, lane) == 0)
			dir = roadInfo.straight->angle;
		else
			dir = roadInfo.straight->angle + 2048U & 0xfff;
	}
	else if (IS_CURVED_SURFACE(roadSeg))
	{
		int minDistAlong;
		int segmentLen;
		int curveLength;

		currentAngle = ratan2(randomLoc.vx - roadInfo.curve->Midx, randomLoc.vz - roadInfo.curve->Midz);
		minDistAlong = 0;

		if (c129_cop_ping == 0)
		{
			if (roadInfo.curve->inside < 10)
				minDistAlong = 128;
			else if (roadInfo.curve->inside < 20)
				minDistAlong = 64;
			else
				minDistAlong = 32;
		}

		segmentLen = (roadInfo.curve->end - roadInfo.curve->start) - minDistAlong & 0xfff;

		if (roadInfo.curve->inside < 10)
			civDat.distAlongSegment = (currentAngle & 0xfffU) - roadInfo.curve->start & 0xf80;
		else if (roadInfo.curve->inside < 20)
			civDat.distAlongSegment = (currentAngle & 0xfffU) - roadInfo.curve->start & 0xfc0;
		else
			civDat.distAlongSegment = (currentAngle & 0xfffU) - roadInfo.curve->start & 0xfe0;

		if (civDat.distAlongSegment <= minDistAlong)
			civDat.distAlongSegment = minDistAlong;

		if (civDat.distAlongSegment >= segmentLen)
			civDat.distAlongSegment = segmentLen;

		if (ROAD_LANE_DIR(roadInfo.curve, lane) == 0)
			dir = civDat.distAlongSegment + roadInfo.curve->start + 1024;
		else
			dir = civDat.distAlongSegment + roadInfo.curve->start - 1024;

		curveLength = ((roadInfo.curve->end - roadInfo.curve->start & 0xfffU) * roadInfo.curve->inside * 11) / 7;

		if (lbody * 6 > curveLength) // don't spawn outside curve
			return 0;
	}

	// too many parked cars?
	if (civDat.thrustState == CIV_AI_THRUST_STOP && civDat.ctrlState == CIV_AI_CTRL_PARKED && numParkedCars >= maxParkedCars)
		return 0;

	if (dir == 0xffffff || lane < 0 || civDat.distAlongSegment < 0)
		return 0;

	GetNodePos(roadInfo.straight, NULL, roadInfo.curve, civDat.distAlongSegment, NULL, &pos[0], &pos[2], lane);

	retDistSq = 0x7fffffff;
	pos[1] = randomLoc.vy;

	count = 0;

	carCnt = car_data;
	while (carCnt < &car_data[MAX_CARS])
	{
		if (carCnt->controlType != CONTROL_TYPE_NONE && carCnt != newCar)
		{
			int dx, dy, dz;
			u_int sqDist;

			dy = randomLoc.vy - carCnt->hd.where.t[1];
			dy = ABS(dy);

			if (dy < 800)
			{
				dx = pos[0] - carCnt->hd.where.t[0];
				dz = pos[2] - carCnt->hd.where.t[2];

				sqDist = (dx * dx + dz * dz);

				if (ABS(dx) < 4096 && ABS(dz) < 4096 && sqDist < retDistSq)
				{
					retDistSq = sqDist;
				}

				// check if this car's route is too close to others
				if (ABS(dx) < 0x7000 && ABS(dz) < 0x7000 && sqDist < 9000000)
				{
					count++;

					if (count > closeEncounter)
						return 0;
				}
			}
		}
		carCnt++;
	}

	if (retDistSq < (u_int)(lbody * lbody * 8 * 8))
		return 0;

	civDat.surfInd = roadSeg;

	if (roadSeg < 0)
		return 0;

	civDat.angle = dir;

	*civDatOut = civDat;
	*dirOut = dir & 4095;
	*laneOut = lane;
	return 1;
}

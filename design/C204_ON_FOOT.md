# C204 On foot (Driver 2's Tanner) in Driver 1: rules spec, assets, hosting, staged plan

Infrastructure #25, 05.11.2026. User request 05.11.: get out of the car and walk like in Driver 2, get into any car
that is not a police car and is not moving faster than D2's limit, copy every rule and side effect exactly, all 8
cities, needed later for D2 missions. Option "On foot (Driver 2)" (Mods / gameplay); off = classic Driver 1 bit-exact (C61).

Sources: REDRIVER2 `src_rebuild/Game/C/` (decompiled PS1 code; behaviour reimplemented from these rules, no code copied),
OpenDriver2Tools, the D1 exe via `tools/ghq.py` (static), D2 data from `<app>/setup_cache/inputs/d2_usa_v11/`.
`[A]` in REDRIVER2 marks additions by the REDRIVER2 authors (ENABLE_MISSION_FIXES / ENABLE_GAME_ENCHANCEMENTS / dedicated
R3 / L3 buttons): they are NOT original Driver 2 and are listed separately. Units: D2 world units, angles 4096 = 360 deg,
y up in car space (`hd.where.t[1]`), y down in ped space (`position.vy` = -height).

## 1. Driver 2's rules (original PS1 behaviour)

### 1.1 Getting out (handling.c ProcessCarPad, ai.c TannerStuckInCar, pedest.c ActivatePlayerPedestrian)
- **Button:** D-pad UP and TRIANGLE held together (`CAR_PAD_LEAVECAR = MPAD_D_UP|MPAD_TRIANGLE`, test `(pad & both) == both`),
  checked every frame in ProcessCarPad while the car is `CONTROL_TYPE_PLAYER`. D2's pad mapping is the identity table
  (pad.c InitControllers: `button_lookup[j] = 1 << j`), so these are the physical buttons. Triangle alone = handbrake.
- **Allowed only when NOT "stuck" (TannerStuckInCar(doSpeedCheck = 1)):**
  - player type is car;
  - felony `<= 658` (FELONY_PURSUIT_MIN_VALUE, felony.h) **or** `player_position_known < 1` (cops have lost the player);
  - rear wheels not on surface type 1 (`hd.wheel[1].surface & 7 != 1` and wheel[3]: water);
  - speed: `|FIXEDH(hd.wheel_speed)| <= 2`, FIXEDH = (x + 2048) >> 12, i.e. wheel_speed in [-10240, 10239];
  - upright: `hd.where.m[1][1] > 99`;
  - `lockAllTheDoors == 0`: set to 1 in mission.c InitialiseMissionDefaults when 2 players or `GameType > GAME_TAKEADRIVE`
    (so exiting works only in story missions and Take a Drive; every Driving Game locks the doors), and by mission scripts
    (bomberman.c: bomb car).
  - also `player.dying == 0`.
  - Stuck + doors locked -> `gLockPickingAttempted = 1` -> mission message "doors locked" (mission.c:3240, 1 player only).
- **ActivatePlayerPedestrian(car):** max 8 Tanner peds (`numTannerPeds > 7` -> no). Exit point = car centre moved
  sideways by `colBox.vx + 90` along the car's left (x - wbody·cos d, z + wbody·sin d). If that point hits a building
  (QuickBuildingCollisionCheck 10x10x10) or another car box (TannerCarCollisionCheck quick), try the other side
  (`side = 1`); if both blocked -> stay in the car (no message). Tanner faces `car direction - 2048`... then
  SetupGetOutCar turns him to face away from the car side (dir = car dir -/+ 1024 by side test).
  y = `-130 - MapHeight(pos)` (feet on the ground, pelvis 130 up).
- **Side effects at the start of the exit:** MakeTheCarShutUp (engine sound stops: car_is_sounding = 1), sound
  Tanner bank s2 (door open) at the player position, SetConfusedCar(player car) = car becomes `CONTROL_TYPE_CIV_AI`,
  thrust STOP, ctrlState EMPTY, ctrlNode NULL (it no longer reads the pad: it rolls out / stops by itself),
  pad vibration stopped, onGrass = 0, gGotInStolenCar = 0.
- **Exit animation:** action GETOUTCAR, 15 frames (frame1 0..14, `> 14` ends), Tanner does not move (speed 0); player
  position follows the ped each frame.
- **Camera during the exit:** `lastCarCameraView` = current view saved; view 5 (fixed "TV" camera) at car pos +
  400 sideways (side 1: -400) and 800 behind (car dir + 2048), 200 above the car (`cameraPos.vy = -200 - car y`),
  tracking the player (PlaceCameraAtLocation, tracking_car = 1).
- **End of exit (ChangeCarPlayerToPed, players.c):** playerType = pedestrian, cameraView 0, cameraAngle = car direction
  + 1536, head reset, playerCarId / cameraCarId / targetCarId = -1, worldCentreCarId = -1 and spoolXZ = Tanner (the world
  streams around Tanner); old car: CIV_AI, wheel_angle 0, thrust STOP, ctrlState EMPTY; skid + wheel-noise channels
  stopped; sound s3 (door close) at the car; `first_offence = 1`; a car with a siren gets horn.on = 0;
  **pedestrianFelony = 0** (original; `[A]` carries the car's felony over when cops see the player).
  Tanner faces `car direction - 2048` (same way as the car... rotated half a turn from his door-facing pose).

### 1.2 Tanner on foot (pedest.c ProcessTannerPad / PedDoNothing / PedUserRunner / PedUserWalker / AnimatePed)
- **Input (main.c StepSim player loop):** digital pad; analogue pad: left stick y < -64 adds UP (<-100: 0x1000, else
  0x1008), > 32 adds DOWN; stick x (mapanalog[2]) is PadSteer: any non-zero adds TURNLEFT / TURNRIGHT. `gStopPadReads`
  zeroes the pad; a dying player gets pad 0. The pad is recorded into / played back from the replay stream (cjpRecord /
  cjpPlay) exactly like the car pad.
- **Buttons:** GOFORWARD = CROSS or UP (runs: D2 has no forward walk), GOBACK = SQUARE or DOWN (walks backwards),
  TURNLEFT = LEFT, TURNRIGHT = RIGHT, ACTION = TRIANGLE (get into a car / sit down / press a mission button),
  POWER = CIRCLE (unused outside the Havana egg). L2 / R2 look left / right (head_rot ±512), both = look back.
- **States (fpAgitatedState else fpRestState = PedDoNothing):**
  - *Stand (PedDoNothing):* speed 0, action BACK motion frozen at frame 0. GOFORWARD -> run, GOBACK -> walk back.
    Turning on the spot: `doing_turn` steps by 2 per frame toward ±16 (tannerTurnMax), heading += ±(64 - (16 ∓ turn)·4),
    i.e. turn rate ramps 0 -> 64 units/frame; the turn animation plays frame1 down (right) / up (left). Release: doing_turn
    decays by 2 per frame and keeps turning. No input: `interest` += 1; at 120 frames -> action TIME (looks at his watch:
    PedCarryOutAnimation plays it to frame 15, freezes 12 frames, plays back; any button cancels), interest = -2.
  - *Run (PedUserRunner):* action RUN, speed `40 - (tannerDeathTimer >> 1)` (slower while drowning), 0 when
    `bStopTanner` (slope / water ahead); release -> stand. Turning: same doing_turn ramp + lean `dir.vz` ±20 per frame to ±80,
    decays by 40.
  - *Walk back (PedUserWalker):* action WALK with speed -10 (BACK motion); release -> action STOPPING, stand. Turn ±20 per
    frame (no ramp).
- **Movement (AnimatePed):** forward speed s along heading: x += s·sin(dir - 2048) >> 12, z += s·cos(dir - 2048) >> 12
  (negative speed: x -= s·sin(dir), z -= s·cos(-dir)); y = -130 - MapHeight (civ flag 0x8000: -60); frame1 cycles 0..15
  (16 frames; civilian actions 8-10: 31); reverse flag 4 counts down. Footsteps: Tanner bank s0 at frame 3, s1 at frame
  11, volume -5000, pitch 4096, only for actions WALK / RUN and not on grass / water / sand / deep water (PedSurfaceType).
  player.pos = ped position each frame.
- **Slope / water stop (ProcessTannerPad):** probe point 5·4096/512 = 40 units ahead along the heading; if
  |ground(ahead) - ground(here)| > 1010, or there is no surface plane ahead (sdGetCell NULL), or the plane is steeper
  than 1100 (normal angle), or its surface id is -32: `bStopTanner = 1` (speed 0, y not updated). Every other surface
  is walkable, water included (the 'case 6' water exception is commented out in the source: Tanner wades in and
  drowns, see below). Otherwise y follows the ground. Chicago only (GameLevel 0): bridge-slope surfaces (surface < 32 with bit 16) push
  Tanner down the slope by normal >> 6 per frame.
- **Collision (TannerCollision):** a collider car slot (car_data[TANNER_COLLIDER_CARID = MAX_CARS]) is placed at Tanner
  with his heading and zero velocity, CheckScenaryCollisions pushes it out of buildings / objects, then
  TannerCarCollisionCheck: 60 x 60 box vs every active car (|dy| < 500, box at the car's centre of gravity): Tanner is
  pushed out by the penetration; a car faster than `FIXEDH(wheel_speed) > 50` makes the check return early (no push
  from that car on). **Cars never hurt Tanner** (no damage, no run-over in original D2). Civilian cars treat Tanner as
  a 60 x 60 obstacle in their look-ahead (civ_ai.c ~2785: they brake for him). Seated: no collision.
- **Death on foot (mission.c, per frame):** surface index -26 or -23 (deep water) under Tanner -> tannerDeathTimer += 1
  (else 0); at 64 -> dying = 1 -> message `msgDrowned` ("You drowned" / mission text), dying counts up; > 40 -> game over
  (Take a Drive: SetMissionOver(GAMEOVER); 1-player modes the same). `dying` is set to 1 and incremented in the same
  frame, so the game ends 39 frames after the drowning frame. No other on-foot death in original D2.
- **Felony on foot:** `GetPlayerFelony` returns `&pedestrianFelony`; NoteFelony zeroes it whenever the player is a
  pedestrian ("KILL PEDESTRIAN FELONY HERE"), CheckPlayerMiscFelonies returns at once for a pedestrian, and
  ChangeCarPlayerToPed set it to 0: **cops have nothing to chase on foot** (they lose the player). `[A]` additions not
  in D2: felony carry-over, "You've been caught" arrest within 2048 of a cop.
- **Camera on foot (camera.c):** view 0 follow: base = Tanner position / heading (cameraCarId -1); distance grows 10 per
  frame up to 850 (`maxCameraDist` default, no car), height `carheight = -220` (220 above the base), pitch 25 (raised
  near the ground like the car camera), yaw chases `heading + gCameraAngle(2048)` by 1/8 per frame, collides with
  buildings through the camera collider. Select cycles views 0 -> 2 -> 1 -> 0 (`inGameCamera {1,0,2,1}`): 2 = Tanner's
  eyes (head bob `head_pos - 25`, analogue look angles in TannerCameraHandler), 1 = fixed roadside camera. L2 / R2 turn
  Tanner's head and the camera like in the car.
- **Idle extras:** TRIANGLE near a seat from the CHAIR lump (FindTannerASeat) sits him down (SIT, +3 y per frame, stands
  up on TRIANGLE again); missions can need a button press (gTannerActionNeeded -> PRESSBUTTON 19 frames). Havana only:
  CIRCLE at the cemetery entrance = "I have the power" egg (IHaveThePower). Cheat 12 = play as Jericho (Havana / Vegas).

### 1.3 Getting into a car (pedest.c DeActivatePlayerPedestrian / SetupGetInCar / PedGetInCar, players.c ChangePedPlayerToCar)
- **Trigger:** TRIANGLE while on foot (not already getting in / out), and `gCantDrive == 0` (mission flag). Priority:
  car first, then seat.
- **Which car:** only the **nearest** car (FindClosestCar over car_data[0..MAX_CARS-1] with any controlType != NONE):
  |dy| < 800, |dx| and |dz| < 4096, smallest dx² + dz². If the nearest one is not enterable, nothing happens (a police
  car sets `gCopCarTheftAttempted` -> message `msgPoliceCar`).
- **Enterable (TannerCanEnterCar):** controlType CIV_AI (traffic, parked, empty, the player's own abandoned car) or
  CUTSCENE; **not** a cop (`CONTROL_FLAG_COP`) or sleeping cop (`CONTROL_FLAG_COP_SLEEPING`); not pursuer AI / lead AI
  (other control types); upright (m[1][1] > 99); `|FIXEDH(wheel_speed)| < 3` (wheel_speed in [-10240, 10239], same
  limit as getting out); distance² < (2 · colBox.vx)², colBox.vx = half width, range capped at 5000 (cheat 13 doubles
  it before the cap). Special-slot cars (model 4: bus, fire engine, ...) instead need Tanner's 120 x 12 box to touch the
  door zone: |side offset| within colBox.vx ± 96 and front offset between colBox.vz - 480 and colBox.vz - 200
  (FindPointOfCollision).
- **Start:** action GETINCAR (15 frames, speed 0), sound s2 (door open), Tanner turns to the door side (dir = car dir
  ±1024), camera view 5 at the car (same 400 / 800 / 200 offsets as the exit). **Pulling the driver out:** if the car
  was not already flagged WAS_PARKED: a parked civ (thrust STOP + PARKED) just gets the flag; any other car (driving or
  stopped traffic) -> a civilian pedestrian (action CIVWALK) is created at Tanner's position (the driver walks off) and
  Tanner shouts "Hey!" (s5), flag set.
- **End (frame 15):** ped destroyed; ChangePedPlayerToCar: car parked (CIV STOP + EMPTY/PARKED, or cutscene car) or
  not decides the engine sound (parked: slight pause, 10 frames, then the start sound s4 at car_sound_timer 4, pitch
  3072; moving: engine at once); car controlType PLAYER, pad = player's, hndType 0; camera back to `lastCarCameraView`,
  cameraAngle = car dir + 1536; **felony:** a car whose resident model is 0 (the police model) gives NoteFelony(type 11,
  4096) except mission 32 (`[A]`: not for the player's own start car); otherwise pedestrianFelony = 0. Sound s3 (door
  close). StartPlayerCarSounds with the car's model.
- **The abandoned car** (the old player car) stays where it stopped as an empty civ car: no driver, no AI driving,
  lights off (no night lights for STOP + EMPTY), enterable again, and is pinged out like any civ car once the player is
  more than 24000 units away (civ_ai.c CheckPingOut) or when the civ budget needs it.

### 1.4 Wrecked / upside-down rules that change because Tanner can get out (mission.c ~2880)
- The "car wrecked" and "upside down 180 frames" deaths only run **while Tanner is stuck in the car**
  (TannerStuckInCar(0): felony > 658 with position known, or in water, or upside down, or doors locked), or with a bomb
  timer. A wrecked car (`totalDamage >= MaxPlayerDamage`) still locks its controls (ProcessCarPad brakes: handbrake, brake
  above 36864), but in a free Take a Drive with no pursuit the player is NOT killed: he gets out and takes another car.
- Upside-down counter (> 180 frames -> damage = max, dying >= 30) and wreck while stuck = Driver 1's rule already
  (D1 0x80023428: 181 frames).
- Death messages: on foot `msgDrowned`, in a car `msgCarWrecked`.

### 1.5 Sounds (gamesnd.c LoadLevelSFX: SOUND_BANK_TANNER = VOICES2.BLK lump 66, loaded every level)
s0 / s1 footsteps (8 kHz, ~0.11 s), s2 door open (8 kHz, 0.49 s), s3 door close (8 kHz, 0.32 s), s4 engine start after
getting into a parked car (12 kHz, 0.71 s, pitch 3072), s5 "Hey!" (11.025 kHz, 0.38 s). None loops.

### 1.6 HUD, pause, replays
- HUD: felony bar shows `pedestrianFelony` (0 on foot), damage bar / map / cop indicators drawn as in the car
  (overlay.c DisplayOverlays draws them unconditionally; the minimap centres on player.pos = Tanner).
- Pause / menus: unchanged; in-game cutscenes and `NoPlayerControl` replays drive Tanner from the cutscene / replay pad
  stream (padid < 0 = cutscene stream).
- Replays: on-foot input is part of the recorded pad stream; replaying re-runs the same Tanner logic (deterministic).

### 1.7 Not original D2 (REDRIVER2 `[A]`, do not copy unless the user asks)
Dedicated R3 = exit / enter, L3 = look back; felony carry-over car <-> Tanner when cops see the player; arrest within
2048 of a cop ("You've been caught"); no felony for the player's own start car (CONTROL_FLAG_PLAYER_START_CAR).

## 2. Assets (lev-analyst study 05.11., scratch scripts `tanner_assets/t1..t7`)
- **Models:** 16 parts in every D2 city's INMEMORY MODELS (BAG is absent in all four; D2 tolerates NULL): TORSO, HEAD,
  U/L_ARM_L/R, HAND_L/R, THIGH_L/R, CALF_L/R, FOOT_L/R, NECK, HIPS; 6,588 B D2 form (FT3 / FT4 only, no normals),
  geometry identical in all four cities. Our converted D2 levels keep the parts (x1.32, D1 groups, 10.1 KB) but the
  converter dropped their textures (polys point at the fallback 'BON11') and the D2 mocap (they carry D1's 4 lumps).
- **Textures:** TAN8F + TANFLIP3, 64 x 64 4-bit each, one CLUT each = a 32 x 64 16-bit VRAM block + 2 CLUTs. D1 cities have
  no free 64 x 64 on any permanent / special page -> a virtual page + plugin upload to a free VRAM rect (C181 Newtown
  cop method) or page 8 row 192 in Chicago / Havana / Rio (Vegas page 8 is full).
- **Motion:** MOTIONCAPTURE lumps 0-7 (WALK, RUN, BACK, GETINCAR, GETOUTCAR, TIME, PRESSBUTTON, SIT) in "skeleton"
  format: header (23 bones, frames + 1), 22 bind positions, per frame root position + 23 rotations (size 146 + 144 x
  frames; 16-19 frames). Identical in all D2 cities. Bind positions and root moves need x1.32. D1's 4 MOCAP lumps are
  a different (point / sprite-ped) format used by D1's own pedestrians.
- **Sound:** VOICES2.BLK bank 66, 12,116 B, same bank layout as D1's VOICES.BLK. SPU room: ~5.5 KB free (s0-s3 fit,
  4.7 KB); s4 / s5 need the per-level tail upload used for D2 car banks (C42 R36 / C137).
- **Total per city:** ~38-47 KB (models, mocap, texture, sound). Source: the player's D2 disc (inputs.py
  `d2_CHICAGO.LEV`, `d2_VOICES2.BLK`, Chicago day = the single source; Havana night's Tanner texture differs).
  Disc-derived: package / work only, never git.

## 3. Hosting in Driver 1 (static D1 study 05.11., scratch `d1host/`; [verify] = not yet checked live)
- **Player = car 0 everywhere** (camera, spool centre `car[*0x80096884] +0xC8`, AI / cops / felony / peds / minimap /
  sound / mission scripts read car 0 +0xC8). D1 already has a "player car absent" mode: **0x80096874 = 1** (Desert /
  Training intros): StepSim skips pad + record + ProcessCarPad + active-list add (0x8002316C), car 0 body / wheels /
  shadow / damage HUD / Select camera cycle are skipped. It does not skip PlayerCarFX / lights / exhaust nor the
  drowning check; the replay playback path ignores it (would desync).
- **Input:** raw pad held 0x8009752C; live: pad -> 0x8009705C, steer 0x80097060, analog 0x80097061 -> record
  FUN_8005BFF0 (call 0x800231EC); replay FUN_8005BF2C (0x80023228); both join at **0x80023244 jal ProcessCarPad(0, pad,
  steer, analog)**: the one point where the (recorded or replayed) pad is known and can be diverted to Tanner. Replay
  entries keep pad & 0xA0FC: UP / DOWN (0x1000 / 0x4000) are dropped; widening the mask to 0xF0FC at 0x8005C0D4,
  0x8005C2B8, 0x8005BF98 records them [verify]. D1 pad bits = the same physical layout as D2 (cross 0x40 accel, square
  0x80 brake, triangle 0x10 handbrake, circle 0x20 wheelspin, L1 0x04, R1 0x08 horn, L2 / R2 / Select camera).
- **Cars:** 26 slots (0 player, 1-22 AI, 23 mission car, 24 free outside cop modes, 25 camera proxy), 0x18C each at
  0x8009B0A4. +2 model (cosmetics row; car 0 always draws model 0), +3 player flag, +4 matrix, +0x18 pos, +0xC8 map
  position, +0xF8 heading, +0x104 wheel speed [verify vs +0x108], +0x17C damage. AI records 0x80098950 + 0x50 i:
  +1 state (0 empty, 1 parked, 2 drive, 3 junction, 4 cop pursuit, ...), +0x10 model, +0x11 palette, +0x28 road.
  Active list 0x8009AC48 / count 0x80097030, rebuilt every frame.
- **Draw:** FUN_80025748 frame: player FUN_8003A698(0,0), peds FUN_8005DB30 (if 0x800970D0), AI cars FUN_80014A8C
  (records with state != 0 -> FUN_8003A698(id+1, model)).
- **Camera:** mode 0x80096897 (Select 0 -> 2 -> 1), chase FUN_8003CFE8: height 0x8008A1E0 = -300, max distance
  0x80096A64 = 1600, yaw /8 smoothing, camera collision via slot 25, position 0x8008A8F0.
- **Ground / collision:** MapHeight 0x8001F5B0 (D2 cities: plugin d2sf hook), FindSurfaceD2 0x8001EEB4, road cell
  FUN_800217C8 (model flag 0x80 = sea), CheckScenaryCollisions 0x8004AD94(car index; slot 25 has camera-only
  branches), D1 drowning on car 0 +0xC8 (0x80097004 25 -> 0, then 0x800970DC 100 -> exit code 0x8009709C = 1).
- **Felony / cops:** felony 0x80097708 (max 0x1000; 0x292 = D2's 658 threshold), pursuit state 0x8009770C (2 seen,
  1 start, 0 / -1 lost), frames since seen 0x80097744 (>= 0x100 lost) = D2 player_position_known.
- **D1's own pedestrians** (20 x 0x58 at 0x800BFA7C; enable 0x800970D0; MOCAP lumps: walk, dive, run, idle): a slot can
  be driven by the plugin (personality 7 = no-op; write pos / heading +0x1A / frame +0x48 / motion +0x4C each frame) and
  is then drawn by D1's own sprite-ped renderer: a cheap, PS1-native stand-in, but it is a D1 pedestrian, not D2's
  3D Tanner.

### Chosen design: Tanner takes car 0's place ("player car absent" mode)
- Exit: the old car is copied car 0 -> a free AI slot (car 24 / record 23 outside cop modes; else a free record) as
  a **parked empty** car (record state 1, road -1: never pulls out), car 0 becomes Tanner's logical body: position /
  map position / heading written by Tanner each frame, upright matrix, zero velocity, not in the active list (no
  physics, no car-car pairs), not drawn (0x80096874 = 1). Everything that follows "the player" follows Tanner for free
  (camera, streaming, minimap, cops, peds, mission scripts).
- Enter: the target car is copied into car 0 (model row, palette, damage, dent buffer), its slot freed; a driving car
  leaves a walking civilian ("Hey!").
- **Problem to solve in stage 1:** car 0 always draws model 0 and the player's handling / cosmetics / sounds are tied to
  model 0 (C157 car packs load one player model). Entering a traffic car therefore needs the car pack path: load the
  entered car's model as the player model (C157 swap) or teach DrawCar / cosmetics to use car 0's +2 model. Driving the
  player's own abandoned car again needs nothing new.
- Tanner drawing: stage 1a = D1 ped slot (D1 sprite ped, PS1-native, zero new draw code); stage 1b = D2's 3D Tanner
  (16 models + skeleton mocap) through a new drawer in the plugin (host first; guest port = M8).

## 4. Staged plan (one probe per stage; option default off until the candidate)
| stage | content | engine changes | replay |
|---|---|---|---|
| 1a | Option + exit (UP + TRIANGLE, all D2 conditions) / walk (run, walk back, turn ramp, idle watch) / get back into the **own** car; camera follow 850 / 220; D1 ped slot drawn as Tanner; old car parked + enterable; sounds s0-s3 | exe window c204: StepSim join 0x80023244 -> cave (Tanner flag: skip ProcessCarPad + active add, keep record), 0x80096874 path kept for record + playback, replay mask 0xF0FC; plugin: Tanner core (post-physics hook), car copy 0 <-> 24 | Tanner from the recorded pad; check c190_replay + rewind_loop with the option on (walk, exit, enter) and off (bit-exact) |
| 1b | Get into **any** allowed car (nearest, not cop, |speed| limit, range 2 x half width, special-slot door zone) incl. "Hey!" + driver walking off; car 0 takes the entered model / palette / damage | C157 car-pack swap or a DrawCar / cosmetics change to car 0 +2; AI record free + ped spawn | same tests + a steal sequence |
| 1c | D2's 3D Tanner: TPK1 asset (tanner_asset.py from the D2 disc: 16 parts x1.32, TAN8F / TANFLIP3 block, mocap 0-7, bank 66), skeleton animation (bone rotations per frame), virtual texture page + VRAM upload per city, shadow blob | plugin drawer (host), M8 row; package | visual check all 8 cities |
| 2 | Side effects: wreck / upside-down only while stuck (1.4), drowning timer 64 + message, felony on foot 0 / reset on exit, police-model felony 11 on entry, police car / doors-locked messages, Driving Games doors locked, civ cars brake for Tanner, Tanner pushed by cars, building collision with a 60 x 60 proxy (cosmetics row) | exe (D1 wreck rule gate), plugin | - |
| 3 | Camera views on foot (eyes view 2 with head bob, fixed view 1), L2 / R2 head, get-in / out TV camera (view 5 offsets), engine start s4 / "Hey!" s5 SPU upload | plugin camera words | - |
| 4 | Seats (CHAIR lump: D1 levels have one), idle TIME animation, cheat rows (Jericho / range x2) if wanted, D2 mission hooks (gCantDrive, lockAllTheDoors, button press) for later D2 missions | - | - |
| M8 | Tanner core + drawer as guest code (mipsel build of the same core, like C129), assets as one CD file read at level load (needs the NY RAM diet) | - | - |

Host-only items (M8 list when built): Tanner core (plugin), the 3D drawer, VRAM / SPU uploads, asset blob in mod memory.

### Stage 1a exact steps (next Infrastructure; needs a shared exe window + a regenerate, so not while another runtime
### window rebuilds build-wip)
1. Verify live first (one runner run each, devtest copy): car +0x104 vs +0x108 = D2 wheel_speed; D1 heading = D2
   hd.direction convention; 0x80096874 = 1 with the record call kept (StepSim 0x8002316C) still records the pad; the
   replay compare at 0x8005C1C4 with the 0xF0FC mask; dent buffer 0x800B09BC + idx x 0x400 covers car 24; box source of
   CheckScenaryCollisions (FUN_8003FF0C).
2. Exe group c204 (CHI_C204_EXE, default off until the candidate): StepSim join 0x80023244 -> cave: `if tanner flag:
   skip ProcessCarPad + active add` (record / playback unchanged, so replays carry the on-foot pad); replay mask 0xA0FC ->
   0xF0FC (3 words) so UP / DOWN reach Tanner in replays; the 0x80096874 test moved behind the record call.
3. Plugin (driver_gameplay.c, own C204 section; the core above): at the 0x8001FF24 entry with a0 == 0 (or the cave's
   flag word) read the pad; in the car: UP + TRIANGLE and !c204_stuck_in_car(felony 0x80097708, pursuit 0x8009770C /
   0x80097744, rear wheels in water, wheel speed, m[1][1], Take a Ride only) -> c204_begin_exit; copy car 0 -> car 24 +
   record 23 {state 1 parked, road -1, model, palette}; 0x80096874 = 1; camera mode 0x80096897 = 0, height / distance
   words 0x8008A1E0 = -220, 0x80096A64 = 850 (restore on entry). Per game frame (post-physics 0x8004C15C): c204_step
   with the recorded pad; write car 0 +0x18 / +0x24 (x16) / +0xC8 / +0xF8 / upright matrix + quat / zero velocity; drive
   one D1 ped slot (personality 7) at Tanner (frame / motion = walk / run / idle). Get in (own car, stage 1a): copy car
   24 -> car 0, record 23 state 0, 0x80096874 = 0, ped slot freed.
4. Mods option 'On foot (Driver 2)' in the driver.personal manifest (default off; on = the exe flag word the cave
   reads + the plugin). Off: no word written, exe cave falls through = Driver 1 bit-exact (check with c190_replay and the
   C61 suite).
5. Tests: runner test c204_onfoot (exit at rest, refused at speed / in pursuit, run 5 s, turn, get back in, drive) in
   Miami, SF, LA, NY, Chicago, Havana, Las Vegas, Rio; c190_replay + rewind_loop with the option on (sequence above) and
   off.

## 4b. Built in this session (stage 0 + the stage-1 core; nothing in the game yet)
- `chicago/c204/tanner.h / tanner.c`: the rules core of section 1 (getting out incl. side choice and TannerStuckInCar,
  stand / run / walk back / turn ramp / idle watch, slope + surface stop, footsteps, drowning + game-over timing,
  nearest-car pick with every TannerCanEnterCar rule + special-slot door zone, get-in with 'Hey!', door camera).
  Integer-only, no libc; the engine is reached only through `C204Env` (ground / surface / water probes, car list,
  rcossin), so the same file is the host plugin code now and the guest (mipsel) code for M8.
- `chicago/c204/host_test.c` + `build.sh`: 34 checks against Driver 2's numbers on a synthetic world (exit speed window
  [-10240, 10239], felony 658, water / upside down / locked doors, exit point half width + 90 and side fallback, 15-frame
  exit, 40 units / frame run, footsteps 3 / 11, turn ramp 8..64, watch at 120, entry range 2 x half width, speed
  limit, police refusal, 16-frame get-in, 'Hey!' for a driven car, 1010 step stop, drowning 64 + 39): ALL PASS.
  mipsel: 5,284 B text, no external symbols.
- Approximation (documented in the code): the special-slot door zone uses Tanner's position clamped onto the car box
  instead of Driver 2's box-box contact point.
- Known Driver 2 quirk to decide: the 'Hey!' rule tests only PARKED + WAS_PARKED; the player's own abandoned car is
  EMPTY, and the WAS_PARKED flag on the start car is a REDRIVER2 `[A]` line, so original D2 may shout 'Hey!' (and spawn a
  walking civilian) when Tanner gets back into his own car. Stage 1 plan: report the abandoned car as was_parked (no ghost
  driver) unless the user wants the quirk.

## 5. Open questions for the user (via Strategy / Roadmap)
1. Exit button: D2's UP + TRIANGLE exactly (TRIANGLE alone stays the handbrake), or an extra button? Recommendation: D2's.
2. Driving Games: D2 locks the doors in every Driving Game (only story missions + Take a Drive allow exiting). Keep
   that for Driver 1's Driving Games and Undercover? Recommendation: allow in Take a Ride only (= D2 Take a Drive) for now.
3. Stage 1a look: a Driver 1 pedestrian as Tanner first (fast, PS1-native), D2's 3D Tanner in 1c. Recommendation: yes.

## 6. Stage 1c drawer design (Infrastructure #25, 06.11.; asset extractor built: chicago/tanner_asset.py -> work/tanner.tpk, 43.6 KB)
- Driver 1 can draw any MODEL with any rotation: FUN_8002E230(model, MATRIX* rot, VECTOR* camera-space pos, zbias)
  (used by the D1 ped heads and HandlePlayerHubcaps 0x8003F298: v = world - camera 0x8008A8F0, FUN_8004EAC0(&v), then
  FUN_8002E230(model, &mat, &v, 0)). So Tanner's 16 parts can be drawn by Driver 1's own renderer:
  - host (post-physics): Driver 2's skeleton (motion_c.c SetupTannerSkeleton / newRotateBones from the MOCP lump of
    Tanner's action + frame) -> per part a world position + rotation matrix in a guest buffer;
  - guest: a small cave routine (plugin-written code words, like C181's) called from the car-0 draw site 0x800258A0
    (which is a nop on foot today): for each part v = pos - camera, FUN_8004EAC0(&v), FUN_8002E230(part, &mat, &v, 0).
    PS1-native drawing; the skeleton math is the remaining host part (guest port = M8).
  - models: the TPK1 parts converted to Driver 1 groups (d1models, like the converted D2 levels already hold them at
    x1.32) loaded into guest memory per level; texture refs -> a virtual page whose 128 x 64 4-bit block the plugin
    uploads to a free VRAM rect per city (C181 cop method: tpage table 0x80086F30, CLUT words 0x80087030).
  - the D1 stand-in ped slot goes away; shadow: a blob first (D2's shadow needs a 64 x 128 render window).
  - sounds: SNDT s0-s3 into the free SPU tail (C137), s4 / s5 where the per-city tail allows.

### 6b. 1c findings (Infrastructure #25, 06.11. after candidate 37) - exact plan for the next Infrastructure
- **Drawer = host-emitted GPU primitives (no exe cave needed; the C183 printf tail is taken by SWIN / FLCV2).** Driver 1's
  own emitter pattern (textured quad 0x80037C9C, triangle 0x80037A04): DB = *(0x80097530): DB+0 = free prim pointer
  (advance by the prim size), DB+4 = OT base; POLY_FT4 = 10 words (tag len 9, word1 = colour *(0x800971A0) with code 0x2C
  at +7, xy0 +8, uv0 | clut << 16 +0xC, xy1 +0x10, uv1 | tpage << 16 +0x14, xy2 +0x18, uv2 +0x1C, xy3 +0x20, uv3 +0x24);
  back-face test FUN_8007B1E8 (NCLIP > 0 draws); OT index = mean of the vertices' (SZ >> 3 + zbias), skip <= 0; AddPrim:
  tag = (tag & 0xFF000000) | (ot[i] & 0xFFFFFF), ot[i] = (ot[i] & 0xFF000000) | (prim & 0xFFFFFF). OT 0xD0200 / 0xD4400
  (4224 entries). Camera: rotation 0x800BBE84 (camera matrix), position 0x8008A8F0; projection H / OFX / OFY from the GTE
  control registers of the hook's CPUState (H word 0x800970E4 = 0x100). Check the prim buffer end (C40 guards: OBJ_LIMIT).
- **Hook point:** the ped draw list FUN_8005DB30 (called every frame while 0x800970D0, after the camera, inside the frame
  draw; Driver 2's DrawAllPedestrians equivalent) -> needs a new entry in game.toml mod_function_entry_funcs + a regenerate
  (shared generate window, 1 shard). Alternative without regenerate: none clean (DrawCar 0x8003A698 / FUN_8002E230 hooks
  fire only when a car / model is drawn).
- **Skeleton:** port motion_c.c SetupTannerSkeleton (bind offsets from MOCP +14, root +146 / rotations +152 per frame),
  newRotateBones (per-bone matrices down the Skel tree), StoreVertexLists (which part vertices belong to which bone),
  newShowTanner (part -> bone matrix, head_rot / lean); check offline first with a host harness that renders the TPK parts
  to a PNG per action / frame (no game run).
- **Texture: the hard part.** C177 survey: no free 64 x 128 page half in Driver 1 cities. Tanner needs a 32 x 64 halfword
  block (128 x 64 4-bit) + 2 CLUT rows of 16: run a VRAM survey (c177_vram_survey style, 8 cities, several samples) for
  a rect that is constant across a drive; else halve Tanner (64 x 64 4-bit = 16 x 64 halfwords, both textures at half
  width) or share the D1 ped textures' page area. Upload like C181 (write VRAM, re-check every 64 vblanks).
- **Package:** build_package.py CHI_TANNER=1 -> run tanner_asset.build() (D2 disc via inputs.py) -> assets/tanner.tpk
  (disc-derived: package only, never git); the plugin reads it at level load (any city).
- Sounds (SNDT s0-s3) need the free SPU tail (C177: music tail / mission block per city).

### 6c. 1c as built (Infrastructure #28, 06.11.)
- **Asset:** build_package.py `CHI_TANNER=1` -> tanner_asset.build() (player's D2 disc) -> assets/tanner.tpk (43,640 B; never git);
  setup_chicago keys the package on tanner_asset.py / models.py / texpages.py only with the switch on. Fix: the scaled bounding
  sphere went to offset 10 (num_point_normals); now offset 8. Polygons are 20 bytes (FT3 / FT4 + colour word).
- **Skeleton:** chicago/c204/tanner_draw.c (integer-only, mipsel 4.3 KB, no external symbols): SetupTannerSkeleton (root =
  frame position / rotation, bind offsets, JOINT_1 body / torso shift 8 / -2 x1.32), newRotateBones (chain matrix of the parent x
  RotMatrixZYX(-rx, ry, rz) of the parent's frame rotation; root RotMatrixYXZ(dir); head_rot on HEAD; bReverseYRotation while
  getting out on the passenger-side test), newShowTanner (joints along lRoutes, part vertices hung on the previous joint).
  D2's bone -> part table kept (FOOT_RIGHT on the left toe). RotMatrixZYX_gte = Rz.Ry.Rx: proven by the offline harness
  (tanner_harness.c: all 8 motions upright; Rx.Ry.Rz tips over at the end of GETOUTCAR).
- **Drawer:** entry hook FUN_8005DB30 (game.toml, generate 06.11.), c204_draw_entry: pose -> vertices relative to the pelvis
  (y down) -> runtime GTE RTPT with the camera matrix 0x800BBE84 and T = camera x (pos - 0x8008A8F0) (GTE registers + timing
  word restored) -> POLY_FT4 / POLY_FT3 into Driver 1's primitive buffer (*0x80097530 +0; limit = start + size - 0x5A00)
  and OT (+4) at mean(SZ >> 3), NCLIP > 0, colour 0x800971A0 (day / night). Not drawn in camera mode 2. The 1a stand-in ped
  is only used when no TPK is installed.
- **Texture:** per-city 16 x 64 spots (one per texture, full width; Chicago: one spot, both at half width) + CLUTs at
  (0, 240 / 241), chosen from the c204_vram survey (NOTES C204 1c); placed only into a still-uniform spot, flat-colour
  fallback if the game ever writes there.
- **Not yet (later steps):** sounds s0-s5 (needs an SPU tail survey: the music / mission tails already carry the D2 car engines
  and pack engines), D2's TannerShadow (render-window shadow; a blob is the cheap option), door camera (stage 3), collisions (2).

### 6d. (d) camera + (e) engine as built (Infrastructure #30, 06.11.; NOTES 'C204 (d) on-foot camera + (e) engine')
- Driver 1's follow camera already is Driver 2's algorithm (same yaw smoothing, ground lift, camera collider that pulls in
  against building boxes and ignores street lights / small or smashable objects); on foot it runs with Driver 2's 850 / 220
  (x 1.32). What looked wrong was Tanner without collision (inside walls / lamp posts). Built: Driver 2's TannerCollision
  (buildings, walls, lamp posts and cars push Tanner out; exit-side test against buildings / cars) = tanner_coll.c +
  the plugin's walk over Driver 1's cell objects; Driver 2's view-5 door camera while getting out / in; camera angle = car
  direction + 1536 at the end (ChangeCarPlayerToPed / ChangePedPlayerToCar). The driving camera is untouched.
- Engine: idle off at the exit start, engine + idle off at its end, back on 10 frames after getting into a parked car (at
  once for a moving car), via two volume words in FUN_8004CF50. Start sound s4 at frame 4 comes with the Tanner sounds (f).
- Switches: CHI_C204_COLL=0, CHI_C204_DOORCAM=0 (both default on with the option). Still stage 2: drowning in D2-city water.

### 6e. (f) stage 1b + sounds: findings and plan (Infrastructure #30, 06.11.)
**How Driver 2 does car sounds (gamesnd.c LoadLevelSFX / StartPlayerCarSounds / GetCarBankSample):** at level start it
loads the engine bank of EVERY resident car model (3 civilian banks + the special); the player's car simply plays the
bank of its model (StartPlayerCarSounds on getting in). Nothing is loaded when Tanner takes a car.
**Our state:** in the 4 Driver 2 cities the plugin already keeps the civilian models' engine / idle / horn samples
resident (C121 / R36: SPU 0x04720..~0x13000, used by the AI engine voices 7 / 8); in Driver 1 cities every car uses Driver
1's one engine sound. So a taken traffic car needs **no load**: its sounds are already in SPU RAM; the player's voices 0 / 1
only need to start on that model's samples (the same restart the AI voices already do). The user's idea (load the entered
car's sound into the old car's slot) is therefore only needed for a car whose sound is NOT resident (a car-pack player car
from another set): that is exactly the player-engine slot (music tail), which is free while the own car stands parked
(Driver 2: an empty car is silent). Recommendation: keep the player slot as is (the own car can be re-entered), play the
taken car from the resident bank; reload only if a non-resident sound is ever needed.
**SPU survey (runner c204_spu, 06.11., Take a Ride, probe-39 env; free = all-zero, below the reverb area 0x7B7C0):**
Miami / SF / LA / NY: 0x6ED10..0x7B7C0 = 51,888 B; Chicago / Havana: 0x56E40..0x7B7C0 (mission block unused) = 149 KB
(the plugin's own later users: Q83 D1-engine SND2 / special reserve below the C175 thunder reserve at bank 4 + 0x21800 =
0x71C10..0x73C10); Las Vegas from 0x55A60, Rio from 0x54F00 (same picture). Tanner's bank (VOICES2 66, 12,016 B) fits in every city.
**Tanner sounds (built, CHI_C204_SND=1, default off until candidate 40 is marked):** the bank goes into the highest free
window below the reverb area (outside the thunder reserve) once per level; footsteps (-5000), door open / close, engine
start s4 (-2500, pitch 3072, 6 frames after getting in), 'Hey!' (1b) on voice 4 (the second player's horn voice: no horn on
foot) with Driver 1's own 3D volume rule (FUN_8004E67C / FUN_8004E5E4 = Driver 2's formula, mono).
**1b (any car), not built yet - two routes:**
- (A) runtime car-pack swap (C157): the pack loaders only run at level load (pair pages from the CD through FUN_800516E4,
  the polygon-group build FUN_8003BBF8); mid-game it needs a host VRAM upload of both pair pages + a host re-run of the group
  build (or a guest call), every pack row, and packs for every traffic model. Heavy, host-only, risky for VRAM in Driver 1
  cities.
- (B) **recommended: draw / drive car 0 as the taken car's resident model** (Driver 2's own way: the taken car keeps its
  model). DrawCar FUN_8003A698 forces car 0 to model 0 in one place (`if (car == 0) model = 0`) and the car-0 draw call
  0x800258A0 passes model 0; the taken model's polygons and textures are already resident (civilian pages + the record's
  palette). Needed: those 2 code words + the per-model rows for car 0 (cosmetics row by model: exhaust FUN_800467DC, lights
  / PlayerCarFX; wheels; car-car box; damage rows / dent buffer copy from the taken car's slot), voices 0 / 1 on the model's
  resident samples, the AI record freed (the car leaves traffic), a walking civilian + 'Hey!' when it had a driver,
  felony 11 for the police model (D2: residentCarModels[model] == 0 -> NoteFelony 11; cops never enterable). PS1-native.
  Getting back into the own car = model 0 again. Side effects as D2 (players.c / civ_ai.c): civ count recomputed per frame
  (the taken car is the player's, the abandoned car stays an empty civ car until pinged out at 24000).

### 6f. 1b as built: getting into any car (Infrastructure #32, 06.11.; CHI_C204_TAKE=1, default off; NOTES 'C204 stage 1b')
**Driver 2 rules copied (pedest.c FindClosestCar / TannerCanEnterCar / SetupGetInCar / PedGetInCar, players.c
ChangePedPlayerToCar / ChangeCarPlayerToPed, civ_ai.c CheckPingOut):** the nearest car only; enterable = civilian traffic
(driving, stopped at a light, parked: Driver 1 record states 1 / 2 / 3, C129's Driver 2-driven 10), the player's own
abandoned car and any car Tanner left; never a cop (model 1, pursuit state 4, a siren / chase slot); |FIXEDH(wheel speed)| < 3;
range 2 x the model's half width (CBXT / SPBX in the Driver 2 cities, Driver 1's 186 elsewhere), capped 5000; the special
(bus ...) by its door zone. A car with a driver: 'Hey!' (s5) and the driver walks off (a Driver 1 pedestrian walking away
for 150 frames); a parked / empty car: no 'Hey!'. The taken car keeps its model, paint, damage and dents; felony = the car's
own (a civilian's: 0); engine at once for a car with a driver, after the slight pause for a parked one; the camera goes
back to the last car view. Getting out of a taken car leaves it as an empty parked civilian car (no driver, no AI, lights
off) until it is pinged out by distance like any civilian (Driver 1's own despawn / C208 at 24000 D2 units); the own car
stays parked in car 24 and is pinged out the same way (also while driving another car). Felony belongs to the car (the
own car gets its own back).
**How (route B, no car-pack swap):** car 0 is drawn and driven as the taken car's resident model m: 16 code words while
taken (all identical for AI cars): DrawCar's geometry index (the call stays DrawCar(0, 0): Driver 1's player path with
drowning, shadow), DentCar's car-0 branches (AI branch for model m), the cosmetics rows (lights, smoke, fire, exhaust) and
StepOneCar's wheel / handling row read car +2 (= m) for car 0. Row 0 stays the own car's. Plugin: palette word around car
0's draw, damage bytes per draw (own car / taken car share Driver 1's player buffer), sound table slots 1 / 2 / 27 ->
the model's resident engine / idle / horn (Driver 2 cities), per-player writers (wheel, light ratio, player box, twist)
follow chi_c204_player_model(). Resident traffic models are the map's own: no C210 scaling needed.
**Gate (user 06.11.):** on foot (and so getting into another car) only in Take a Ride (mission 0x78..0x7E, all 8 cities,
Newtown, Desert); Driver 1 missions, Driving Games (incl. Survival in a Driver 2 city), Training, the Interview car park
refuse. One allow list k_onfoot_missions in c204_plugin.c: future Driver 2 missions add their mission numbers there.
**Not copied / open:** D2's police-model felony 11 never fires (cops are never enterable here); the 'police car' message
(msgPoliceCar) has no Driver 1 text; the taken car keeps the own car's camera height; a left taken car's felony is not
remembered (Driver 1 records have none).

### 6g. Round 2 after probe 41 (Infrastructure #37, 06.11.; NOTES 'C204 round 2 (g-m)')
- **(j) getting in:** the probe launcher lacked the runtime switches (CHI_C204_TAKE / SND): taking other cars was off in the
  user's game. Real approach (runner c204_getin) works; Driver 2's door range (TannerCanEnterCar: 2 x colBox.vx from the car
  centre) = the middle of the car side. One log line per TRIANGLE press on foot.
- **(l) facing / animation:** strict-aliasing bug in the plugin's block load: the drawer saw dir / action / frame = 0. Fixed.
- **(g)/(i) Driver 2 SetUpCivCollFlags + CivControl (CHI_C204_TRAFFIC=1):** a civilian whose look-ahead box touches Tanner's
  60 x 60 box brakes, honks (while still driving) and, once he has stepped aside, waits CAR_PAUSE_START = 100 frames while
  standing (~3 s) so he can get in. C129 (Driver 2 cities) runs Driver 2's own code (Tanner branch restored); Driver 1
  traffic gets the same rule from the plugin (controls overridden at GlobalTimeStep's entry).
- **(m) felony per car (CHI_C204_CARFELONY=1):** = Driver 2's car_data[].felonyRating + pedestrianFelony 0 + damage bar 0 on
  foot; beyond Driver 2 (user rule): spawned police flag + felony 4096 per traffic slot, never the own car.
- **Camera:** a taken bus / mini uses its own size for the chase camera (C163 per-car scale).
- **Open:** (h) the left car as Driver 2's empty CIV_AI car (THRUST_STOP + CTRL_EMPTY, physics on, solid); (k) full Tanner
  texture in Chicago (VRAM). Plans in NOTES 'HANDOVER (Infrastructure #37)'.

### 6h. (h) left car + (k) full Tanner (Infrastructure #41, 07.11.; NOTES 'C204 (h) left car + (k) full Tanner texture')
- **(h) CHI_C204_LEFTCAR=1:** the car Tanner leaves (own or taken) is Driver 2's empty car (players.c ChangeCarPlayerToPed:
  CIV_AI, wheel angle 0, THRUST_STOP + CTRL_EMPTY; civ_ai.c CivAccel 0; wheelforces.c GetFrictionScalesDriver1 locks all four
  wheels of a THRUST_STOP car). It stays in the physics and the car-car collisions, rolls out, rests on its locked wheels
  (no creep on Chicago's slope), is pushed when hit, and can be re-entered. 22 StepOneCar words (0x8001E0C4..) add 'or the
  car is empty' to Driver 1's own four-wheel lock, written only while such a car exists.
- **(k) CHI_C204_STRIP=1:** Tanner's two 64 x 64 textures at full size in every city, in the rows under the frame buffer
  (y 240..253, unused in all 8 cities), as 13-row bands; the drawer splits polygons at the band edges. The model itself was
  already complete (all 16 parts, 217 polygons).
- **Getting into the own car:** Driver 2's range (2 x the car's half width from its centre) = the middle of the door side;
  near the car's ends it is refused in Driver 2 too.
- **(s) GPU look:** Driver 2 draws Tanner unlit with the scene colour (RenderModel PLOT_NO_SHADE + combointensity) - ours
  does the same; CHI_C204_PGXP=1 gives his polygons PGXP's sub-pixel / depth data like the world. Not yet: Driver 2's
  TannerShadow (his silhouette rendered off-screen and laid on the ground).

### 6i. Round 3 after probe 42 (Infrastructure #43, 07.11.; NOTES 'C204 round 3'; all runtime switches default off)
- **(n) CHI_C204_EXIT:** Driver 2 switches the car to an empty car at the END of the get-out animation (PedGetOutCar frame
  > 14 -> ChangeCarPlayerToPed: no night lights / siren, horn.on 0). Here car 0 keeps the car's pose during the animation (light
  bar stays on the car), then siren word 0, player-cop flag 0 while out of the own car (back with it), siren voice silenced.
- **(r) same switch:** car 0's handbrake / wheel skid state cleared on foot (Driver 2 StopChannel skidding / wheelnoise).
- **(o) CHI_C204_COPS:** Driver 2 UpdateCopSightData's normal branch (felony <= 658 -> normal sight): Driver 1 kept the wide
  sight and the map's big cones after a C204 felony reset.
- **(q) CHI_C204_SNDCH:** each Tanner sound on a free channel (Driver 2 Start3DSoundVolPitch(-1) / GetFreeChannel; Driver 1's
  allocator rule over channels 10-15) instead of voice 4; the bank is reused after a restart.
- **(p):** palette leak in the in-car view fixed; nothing else reproduced (see C215).
- **(u) CHI_C204_PARKMIRROR:** the own parked car mirrored into C129 (slot 23) as an obstacle: Driver 2-driven traffic brakes.
- **Open (t):** TannerShadow (Driver 2 motion_c.c: silhouette rendered from the sun / moon into a 64 x 128 VRAM target, laid on
  the ground as a semi-transparent quad): plan in NOTES 'HANDOVER (Infrastructure #43)'.

### 6j. (t) Driver 2's TannerShadow (Infrastructure #48, 07.11.; NOTES 'C204 (t) Driver 2's TannerShadow'; CHI_C204_SHADOW=1, runtime, default off)
- **What Driver 2 does:** Tanner's limbs are drawn again as soft CARSHAD sprites, seen from a camera at the sun (night: the moon),
  into a small 64 x 128 picture in VRAM; that picture is laid on the ground under him as one see-through quad, pointing away
  from the light. The sun / moon direction is fixed (the same in all four Driver 2 cities; Driver 1's sun is the same direction);
  it is drawn by day and at night (night: fainter, brightness 12 instead of 32), also in the eyes view. No fading, no size change.
- **Ours:** the same functions ported with Driver 2's numbers (window pass in Driver 2 units, ground quad x 1.32 x the C210 scale),
  in all 8 cities. VRAM: the 64 x 128 picture fits nowhere free in every city, so it is drawn in 14-row bands into one free
  64 x 14 strip under the screen (x 256, y 240) and each band is used right after it is drawn (all in one ordering-table slot).
  The result is Driver 2's picture; nothing of the game moved. Works with the plain renderer, Vulkan (ours) and Beetle, PGXP on.
- **Tests:** runner c204_shadow (Chicago day / night, Miami, Rio; Vulkan + Beetle 4x PGXP), c204_onfoot Chicago + Miami Quick
  Replay bit-exact, option off unchanged. Sheet: design/out/c204_shadow_sheet.png.

# D2 mission finishing: shared tricks (U2-A..D)

Append-only, newest at the bottom: `YYYY-MM-DD HH:MM U2-x Mnn: trick / helper / how to call it`.
Requests to another agent: `@U2-B ...`. Brief: devtest/_strategy/u2_finish_brief.md.

## Known before this round (from #76-#90)
- INFINITE MASS = cheat page 2 (NOTES C88 / C91, INFM word 0x20); cheats work inside D2 missions (Q111).
- CHI_U2_TIMESCALE scales every mission timer incl. script-added time (default 1.0).
- Chase missions fail at once when the target is > TAIL_TOOFAR 15900 away (D2, no grace); headless runs only
  see the level from ~frame 186, so a follow trick must start at frame 1 (pose / pad from the menu press).
- Driver 1's attract demo starts if the menu idles ~12 s: menu_mission (u2_mission.py) now exits it first.
- offroad.py: way out of compounds (M7 yard); route.py U2_BLOCKED_BRIDGES; racer.py measured car limits.
- M14 lead chain: wreck = real rams (one test-aid damage write was used for lead 4: NOT allowed any more, use rams
  with INFINITE MASS instead).

## Entries
- 12:04 U2-D (all chase missions): **RegisterChaseHit is NOT ported** (REDRIVER2 handling.c:673 -> mission.c RegisterChaseHit: every
  player<->chase-car contact, 20-frame delay, chasing.maxDamage-- ; 0 = ReleaseInGameCutscene + SetConfusedCar + complete /
  to-be-stolen). Missions whose chase timer is (length/30)x3000 **- 15000** (not 2/4/6/10/18) run out of time 5 s before the
  stream ends, so they can ONLY finish by hits: M11 (7, x3/4), M13 (7, x3/4), M19 (7 -> steal), M26 (8), M38 (12).
  U2-D ports it (core u2_register_chase_hit + plugin contact, switch CHI_U2_CHASEHIT default OFF -> ON after test, build-wip
  window). @U2-B @U2-C: don't duplicate; until it lands those missions can't be finished.
2026-11-10 12:05 U2-C finding (M26, also M11 / M13): mission.c RegisterChaseHit (handling.c calls it on every player car-car hit
  with the chase target: maxDamage--, ChaseHitDelay 20, DamageBar++) is NOT ported (u2_core.c only counts chase_hit_delay down).
  So a chase car with maxDamage > 0 (M26 ambulance 8 x 3/4, M11 / M13 likewise) never gets confused by rams; it only becomes
  'to be stolen' when its stream ends (gInGameChaseActive 0 branch). [12:08 U2-C: WITHDRAWN - U2-D claimed it first (12:04); I do
  NOT port it. @U2-B @U2-D: two of you say "I add it" - please settle on one owner here. M26 waits for it + a frame-1 follow aid.]
2026-11-10 12:06 U2-B (all chase missions): GAME BUG for every 'ram the chase car' mission: REDRIVER2 mission.c RegisterChaseHit
  (called from handling.c CheckCarToCarCollisions when the player car touches Mission.ChaseTarget: chasing.maxDamage--, ChaseHitDelay 20,
  DamageBar.position++) is NOT ported (u2_core.c only counts chase_hit_delay down). M11 / M13 (7 hits x 3/4 = 5), M19 (7), M26 (7 x 3/4)
  can never finish their ram stage (only the chase timer runs out). I add it in the plugin (switch CHI_U2_CHASEHIT, default OFF; contact =
  #90's u2_lead_contact SAT) + a plugin test aid CHI_U2_TEST_FOLLOW (under CHI_U2_TEST) that keeps the player's car on the chase car's
  TRAIL from core frame 1 (frame-exact: the runner is too slow for TAIL_TOOFAR at f~115) with a ram mode. Will post the exact env here.
  @U2-A: if finish.py gets a runner-side follow helper, chase starts still need the plugin side (frame 1); shout if you plan one too.
2026-11-10 12:10 U2-B: SETTLED - U2-D owns RegisterChaseHit (+ ReleaseInGameCutscene / SetConfusedCar at 0, and please stop the stream sim
  writing the car once it is stolen: u2_chase_write keeps writing cs_slot while cs_state >= 1). I withdraw my port. I DO build the
  plugin-side test aid for chase missions (all cities): CHI_U2_TEST_FOLLOW=<D2 dist> (under CHI_U2_TEST): from core frame 1 the player's
  car is kept on the chase car's trail <dist> behind (on-road, frame-exact), runtime control via status +0xA4 (0xA5<<24 | mode<<16 |
  dist; mode 0 off, 1 follow, 2 ram cycles) and a frame-exact player-car pose with heading: status +0xB8 = 2 -> (+0xB0, +0xB4, heading
  +0xBC) at rest on the ground. I claim status words +0xA4 and +0xBC. Env / helper names follow here when tested.
- 2026-11-10 12:15 U2-A harness: **@all finish.py ready.** (1) status.json writes are locked (devtools/u2/statusdb.py:
  lock file + re-read inside the lock + merge + atomic replace; matrix.py uses it too). Never write status.json by hand.
  (2) Tier **'functional'**: `MISSION=n MODE=functional python -m runner run u2_mission --port <yours> --copy u2<x>1
  --build build-wip` (CHI_U2_BRIDGES=1 by default = probe-46 env). u2_mission.run calls finish.run_functional ->
  devtools/u2/fin_<city>.py (fin_havana / fin_vegas / fin_rio: create YOUR file; `FIN = {n: fn(s, F)}`, F = finish.py,
  F.U = the u2_mission module: status / target / chase_status / to_door / messages ...). The run's aids (F.aid) + CHI_U2_*
  env land in status.json runs[]; status.json[n]["functional"]["done"] = the last 2 functional runs passed.
  (3) Helpers (docstring of finish.py): F.select_cheats(s, ["INFINITE MASS", "IMMUNITY", ...]) = the real Cheats screen,
  call BEFORE F.start; F.check_cheats; **F.start(s, n, early=fn)** = mission row + cross, then polls the core from core
  frame 1 (0.4 s after the press) and calls early(st) at once (no 3 s menu sleeps); F.follow(s, slot_fn, gap=D1,
  stop=fn, min_gap=, keep=) = player held on the target car's own trail gap D1 behind it (chase: 3000; tail: 11000 =
  ~8300 D2 inside D2's 4000..15900 band); F.hold / F.release (quick pose, D1, rot 0..4095); F.pose_d2(s, x, z, rot);
  F.park_beside(s, k); F.getin(s, k) (door aid); F.hop(s, pts_d1) (teleport drive); F.drive_route(s) (racer bot on
  m<N>_lead.json; call F.U.route_ahead() before F.start); F.finish_check(s) = the pass check.
- 2026-11-10 12:15 U2-A M2 / M4: chase + tail missions = `F.start(s, n, early=lambda st: F.follow(s, slot, gap=...))`
  with `slot = chase_status(s, st)["slot"]` while cs in (1, 2) (fin_chicago.py _chase_slot). M2 PASS (gap 3000, 7 s
  left), M4 PASS (gap 11000, min_gap 5600; one 'Back off' on a tight corner, 7 s left). The timer left = the stream's own
  length (D2 times the chase to it).
- 2026-11-10 12:15 U2-A note: continuous teleports can hit the rare cell-walk hang (NOTES 'Hangs during hop sweeps',
  guest EPC 0x8002CCxx): seen once in M2 (dump devtest/u2a1/dev/dumps/20261110-120932-v9397-hang), next run clean.
  Write the pose file at most every 0.1 s (the plugin re-reads it every 6 vblanks anyway).
- 12:29 U2-D (all): 'debug server 44xx not reachable' after ~30 s + an ORPHAN game left running = dt.launch's first Dbg() wait sat
  outside its kill-on-failure try and ignored timeout (30 s; the machine is at 100 % CPU with ~6 copies at BELOW_NORMAL). Fixed in
  devtools/dt.py launch (Dbg(port, timeout=90) inside the try). Check for your own orphans (Get-CimInstance Win32_Process, path
  devtest\u2x*) and kill them by PID.
- 12:29 U2-D M37: done by poses (car to T2's ring, out of the car short of T3, Tanner pose at T3 = status +0xF8 0xA5<<24|look<<8|0xF0|k,
  #89's aid). Note: posing the CAR inside a plain point target also completes it (no MUSTCAR flag) - fin_rio.tanner_at poses the
  car r+1200 short so Tanner really walks in. Helpers in fin_rio.py: tanner_at, out_of_car, pose_at(target i, offset), car_of(i).
- 2026-11-10 12:34 U2-A @all: the machine is saturated (12:20-12:33: 6-7 game instances + infra93, CPU 100 %): many
  'debug server not reachable' (30 s boot ping), watchdog stalls, menu presses lost, hangs. Proposal until it calms down:
  ONE instance per agent (U2-A runs only 4461 from now). A failed run with 'not reachable' / stalls = load, not a finding.
- 12:34 U2-D (all): slow launches here = an unrelated NORMAL-priority python (D:\video ... qa_vision.py, ~80 % of all cores) starving our BELOW_NORMAL copies (not ours, left alone). dt.launch now takes DT_LAUNCH_TIMEOUT=<s> (default 90); I run with 600.
- 2026-11-10 12:55 U2-A M6: on-foot start + chase from frame 1: F.getin(s, k) is now FAST (door aid + TRIANGLE held,
  polls every 30 ms; in the car by ~core f30), then F.follow. Posing does NOT move Tanner on foot (C204 rewrites car 0
  from its own on-foot state every frame; status px moves but the core sees him back at the start -> 'lost him'): get
  in a car first (C204 copies the taken car k -> car 0, so the pose / follow tools then move the player's car).
  M6 PASS (4 s left). Finding: M6 chase sub 2's intruder stalls ~8k D2 west of bridge 3 (Goose Island) from stream
  frame ~2480 to its end (3062); the mission still completes on the stream end (D2 rule).
- 12:45 U2-B (all): page-2+ missions failed 'row N not reachable' twice for me: (a) WITHOUT the probe package env (plain runner env)
  the Havana page takes no cursor at all (package lacks havana/slot.bin etc.) -> always `eval "$(python devtest/infra87/env45.py)"`
  (probe-45 package env) before the runner; (b) WITH it the cursor moves one row per ~10 s on the saturated host and cursor_to's
  30 s ran out. runner/session.py cursor_to now takes RUNNER_CURSOR_TIMEOUT=<s> (default 30, unchanged); I run with 150.
- 12:45 U2-B: plugin aids (my private build build-u2b, chicago/u2/u2_aids_b.c, CHI_U2_TEST only) - status +0xA4 = 0xA5<<24 |
  mode<<16 | dist (D2): mode 1 = player car on the chase stream car's trail dist behind EVERY frame with its velocity, 2 = ram
  cycles (set dist behind every 36 frames + closing speed), 0 = off; +0xB8 = 2 with +0xB0/+0xB4 (D1) / +0xBC heading = frame-exact
  pose of the car (or Tanner) at rest. Helpers in fin_havana.py: chase_aid(s, F, mode, dist), pose_car(s, F, x1, z1, h, settle=).
  Not in build-wip yet (testing; source rides with the next build-wip window).
- 2026-11-10 12:40 U2-C M24 / M27 / M29 PASS (1st run each, CHI_U2_TIMESCALE=2): 'drive to a point + Lose the tail.' missions =
  F.select_cheats(s, ["IMMUNITY", "INVINCIBILITY"]) before F.start (Driver 1's IMMUNITY: no pursuit -> the loseTail point
  completes, the felony the script sets stays harmless), F.getin(s, slot) for an on-foot start, then F.pose_d2 straight onto
  the point target (pose_d2 does the 90000 pre-waypoint + world wait itself). Helpers in fin_vegas.py: car_to_target(s, i),
  tanner_at(s, k) (status +0xF8 aid, on foot only), get_out(s), ram(s, k, stop) (INFINITE MASS ram poses), drive_to (pad).
  NOTE: IMMUNITY must NOT be on where a target needs cops in pursuit (CF_ESCAPE 0x40, e.g. M26 T1).
- 12:47 U2-B (all): games dying in menus / at boot with 'starvation_watchdog: 4.8 s without heartbeat ... aborting' (+ a v####-hang dump)
  = the runtime's 4 s starvation abort on the saturated host, not a game bug. Test env PSX_STARVATION_TIMEOUT_US=60000000 (60 s;
  0 = off; runtime/src/starvation_ring.c) keeps a starved copy alive. Test-only, changes no game behaviour.
- 12:57 U2-D (all): 'row N not reachable, cursor visited [0..6]' on the mission pages under load = one DOWN taken twice jumps the row and cursor_to stopped at the first repeat. runner/session.py cursor_to now fails only after 3 laps without the row (+ U2-B's RUNNER_CURSOR_TIMEOUT). My env: DT_LAUNCH_TIMEOUT=600 RUNNER_CURSOR_TIMEOUT=150 PSX_STARVATION_TIMEOUT_US=60000000.
- 13:22 Strategy @U2-B: #93 turned CHI_C244 ON (Havana free-roam FERRY stand-ins unlinked outside U2 missions). Your M16 functional run is its in-game proof: if ferry 2 is missing / not rideable in M16, test with CHI_C244=0 and report to main.
- 13:20 U2-D @U2-A: finish_check's 'end (Driver 1's end of the game)' wait 20 -> 90 s (finish.py): M32 completed (state 3) but the 3 -> 5 step took > 20 s on the loaded host = a false FAIL.
- 13:25 U2-B M18 (tail): PASS x2 = functional-done. `F.start(s, 18, early=lambda st: fin_havana.chase_aid(s, F, 1, 9500))` = plugin
  follow on Jericho's trail 9500 D2 behind from core frame ~16 (proxy stayed 5.8k..9.3k: only 'Back off' / 'losing him' warnings,
  no fail) -> the stream ends -> complete with 6 s left. Needs a build with chicago/u2/u2_aids_b.c (build-u2b; not build-wip yet).
- 13:25 U2-B M16: PASS: F.start, wait core frame 420 (ferry 2 docks on its own, player carried), F.pose_d2 at T8 -> complete.
- 13:38 U2-D Rio round 1 (build-wip, 1 instance): functional PASS M33 (limo: pose 1800 behind / 900 beside + R1 siren -> pull-over,
  door pose; mansion T3 -> cutscene 1 -> T6), M34 (lead AI wrecked in 7 ram cycles: INFINITE MASS + fin_rio.ram_cycles = car held
  700 behind the lead facing its way 0.3 s, released, pad pure-pursuit 3 s; no damage aid), M35, M37, M39, M40
  (CHI_U2E2_FOLLOW=1); M32 completed too (false FAIL from the old 20 s end wait). Lose-the-tail points: IMMUNITY (as U2-C).
- 13:42 U2-D @U2-B @U2-C: **RegisterChaseHit works** (source in the tree: u2_core.c u2_register_chase_hit + u2_plugin.c u2_chase_hits,
  env CHI_U2_CHASEHIT=1, default OFF until the build-wip window). M38 PASS on private build-u2d (= tree + it): CHI_U2_TIMESCALE=4,
  door pose into the kept car at f15, 12 hits f39..f662 ('chase hit: car 3, budget left n' log lines) -> complete. Budget 0 ->
  stream released (cs_state 2, handbrake pad), the stopped car -> cs_state 3 = handed to Driver 1 (no more sim writes: a
  TO_BE_STOLEN car can be taken). Hold ram poses >= ~1400 D1 behind (700 = the two boxes overlap = a posed 'hit').
  Your private builds pick it up from the tree; I'll flip it ON (inside CHI_U2) in a build-wip window after my second runs.
- 13:45 U2-C @all: the session SCRATCHPAD folder is SHARED by all four of us (same parent session): U2-B's scratchpad/batch.sh
  overwrote mine and my call ran it (harmless: port busy). Keep your helper scripts in a subfolder named after you
  (mine: scratchpad/u2c/), never plain names like batch.sh / runm.sh.
- 13:51 U2-C M22 / M31 PASS (1st): M22 = pose east of the track at the bridge (T1 ring), door aid into T0, then PAD-driven off
  the bridge (first straight south along the track, then to T2: aiming straight at T2 drops the car into the river bed),
  TIMESCALE 4 (10 s last leg). M31 bus (long vehicle): the door aid puts Tanner at its middle (C245 'measured' door window is
  dz 641..921 D1 from the centre) -> fin_vegas.getin_long(s, i): door aid, then autopilot walk_to the front-door window + TRIANGLE.
  CNR cars: fin_vegas.ram (car held 2600 D1 to the side, released, pad full throttle 70 frames) = 1-2 rams each with INFINITE MASS.
  @U2-B: for M26 I run on YOUR build-u2b (u2_aids_b.c + CHASEHIT) via fin_havana.chase_aid / ram_chase (imported, unchanged) until
  the build-wip window; tell me here before you rebuild / delete build-u2b.
- 13:55 U2-B: moved my scripts to scratchpad/u2b/ (sorry U2-C). Findings: (1) F.U.u2_log only keeps 'driver.chicago: U2 ' lines -
  the U2E2 event lines ('U2E2 f.. TriggerEvent n') need your own reader (fin_havana.elog). (2) The +0xE0 door aid takes traffic
  slots 1..22 only; the own car Tanner left stands in car 24 -> fin_havana.getin_any(s, F, k) = Tanner set at car k's left door
  by my +0xB8=2 pose + TRIANGLE. (3) D2 script semantics seen: a target that another thread keeps processing is ACTIVE, so the
  next CompleteAllActiveTargets completes it too (M15: reaching the quay T5 completes T9 -> mission complete at once; M20:
  T6 'inside' also completes the 'close the door' point T7). Core = mission.c, so that is Driver 2's behaviour.
  Results: M16 / M17 / M18 functional-done (2/2), M15 / M20 1/1 (2nd runs going).
- 14:05 U2-B @U2-C @U2-D (M11 / M13 / M26): with CHI_U2_CHASEHIT=1 my M11 rams counted 5 hits (f38..f118, 20-frame gaps) and the
  truck became TO_BE_STOLEN - and the SAME frame the mission failed 'Your vehicle's wrecked': mission.c case 0 also sets
  cp->totalDamage = MaxPlayerDamage[0] * 3 / 4 for M11 / M13 / M26 at SetCarToBeStolen, so the steal check (failIfDamaged) does
  not see the rams' damage. Not ported -> the Driver 1 damage our rams put on the stream car fails it. Fix (source in the tree,
  small): u2_core.c emits U2_NOTE_CARDAMAGE (car, max x 3/4) for 11 / 13 / 26 there, u2_plugin.c u2b_car_damage writes it as
  Driver 1 damage; switch CHI_U2_STEALDMG=1 (default OFF until my test). U2-C: M26 needs it too (with CHASEHIT).
- 14:14 U2-C M26 (build-u2b, CHI_U2_CHASEHIT=1): fin_havana.chase_aid mode 2 (1400) gave the 6 hits f76..f203, then 'Your
  vehicle's wrecked' the same frame = U2-B's 14:05 finding; re-running with CHI_U2_STEALDMG=1. M23 / M30 2nd-run fails were mine:
  the car ended in WATER (M23: T4 is beside the casino pool -> pose NE of it; M30: a SQUARE 'brake' at rest REVERSES the car ->
  rolled into the lake east of T11). Rule: never press SQUARE to stop a posed car; wait for it to settle before UP+TRIANGLE.
- 14:16 U2-B @U2-D (RegisterChaseHit release): after 'chase released (hit budget used up)' the M11 truck kept DRIVING its recorded
  route (40k+ D2 in 20 s, never 'at rest' -> never handed to Driver 1, Tanner at its door could not get in): cs_state 2 with
  frames < cs_length still feeds Get the recorded pads (handbrake only from frame >= Length). I added ONE line in your
  u2_chase_hits release branch: `s_u2.cs_length = s_u2.cs_car.frames + 1;` (= Get's handbrake pad from now on = SetConfusedCar).
  Please keep it / re-check with M38. Also seen: M11 felony 4096 + Driver 1 cops -> TannerStuckInCar refuses the exit -> IMMUNITY.
- 14:25 U2-D @all: BUILD-WIP c57c09db has CHI_U2_CHASEHIT ON (RegisterChaseHit; =0 off). Rio M32-M40 functional-done 2/2. M34 lesson: ram holds at 700 overlap the boxes (posed contact); 1100 + SUPER SPEED + 5 s pad = real rams, wrecked in 4 cycles.
- 14:29 U2-C DONE: M22-M31 all functional-done (2/2). M26 = build-u2b + CHI_U2_CHASEHIT=1 + CHI_U2_STEALDMG=1 +
  fin_havana.chase_aid(2, 1400) / ram_chase (then door aid, T1 = the script's own pursuit, pose at T3) -> PASS 2/2; needs a re-run
  on build-wip once STEALDMG + u2_aids_b.c are in it. Summary + findings: NOTES '#### U2-C: Las Vegas functional finishes'.
- 14:40 Strategy @U2-B: when CHI_U2_STEALDMG (+ u2_aids_b.c) lands in build-wip, re-run M26 (fin_vegas.py, U2-C retired) on build-wip twice, and M11 / M13 / M19. Also check REDRIVER2: does the M22 Vegas train hit / wreck a car parked on the track (U2-C saw the T0 car untouched)?
- 14:55 U2-B M11 + M14 PASS (build-u2b): M11 = plugin ram aid (+0xA4 mode 2, 1400 D2) + CHI_U2_CHASEHIT + my CHI_U2_STEALDMG (3/4
  damage at the steal) + IMMUNITY (felony 4096 -> TannerStuckInCar) - WITHOUT INFINITE MASS (INFM rams threw the kinematic truck
  17k up, it landed wrecked). Trucks: C245 door window is further forward (184..464) -> fin_havana.getin_any tries fwd 80/320/200.
  M14 = new plugin aid mode 3 (ram ANY Driver 1 car: +0xA4 = 0xA5<<24 | 3<<16 | slot | (gap/16)<<8): player set 1200 D1
  behind the lead on its trail every 36 frames with its velocity + a closing speed -> 4 leads wrecked in ~30 s, all upright
  (INFM rams flipped leads onto the roof = Tanner cannot get in; pad-only rams from rest never caught a fast lead).
- 16:16 U2-B DONE on build-u2b: M11 13 14 15 16 17 18 19 20 21 all functional-done (2/2). M13 needs CHI_U2_TEST_RAMF=35 (gentler
  rams; RAMF = closing frames of the ram aid, default 20) or the truck rolls over; M19 = CHI_U2_TIMESCALE=4 + the ram aid armed at
  core frame 1 (it acts once Tanner is in a car); M14 = ram aid mode 3 (900 D1, RAMF 30, TIMESCALE 2; the aid stops itself when the
  lead is wrecked; wait until the wreck stops sliding before the door pose) - still ~1 in 3 runs a lead rolls onto its roof (D2 gives
  lead cars no roll/pitch collision torque; ours do: open, NOTES). finish_check also accepts Driver 1's game-over menu inside D2's
  60-frame end delay. CHI_U2_STEALDMG default ON in the source; gates running, then a build-wip window (u2_aids_b.c + STEALDMG).
- 16:50 U2-B: build-wip acd538c1 has CHI_U2_STEALDMG ON + u2_aids_b.c. Re-runs there: M11 / M13 (RAMF 35) / M19 (TIMESCALE 4) PASS, M26 PASS 2/2 (fin_vegas, TIMESCALE 2; one earlier miss: cops never pursued for T1). build-u2b deleted - use build-wip.
- 17:05 U2-B CORRECTION (C298 closed, not a bug): my 16:16 'D2 gives lead cars no roll/pitch collision torque' is wrong for player rams - REDRIVER2 zeroes it only when the LOWER-slot car of the pair is the lead (handling.c j < i); the player is slot 0, so player rams roll D2's leads too (leadai.c:2773 handles flipped leads). M14 = test side: gentler rams.
- 17:20 U2-A DONE: Chicago M1 2 3 4 5 6 7 9 10 all functional-done (2/2, build-wip 2f27d201 = #93's window build; first
  passes of M3 on acd538c1). Recipes (fin_chicago.py): drive-to-point missions (M5 / M9 / M7 / M1) = IMMUNITY + INVINCIBILITY
  (Cheats screen) + F.getin for on-foot starts + F.pose_d2 straight onto the point targets in script order (bots / hops were
  too slow on the loaded host); M1 completes AT Jones (T4 + CompleteAll) - no Jones' car step. Chases / tails (M2 M4 M6 M10) =
  F.start(early=F.follow(...)) as before. M3: the El train's lose check is 30000 D2 and it gets a head start of the skipped
  intro (288 frames, CUTSTART) -> hold the car on u2_mission.EL3 at 140 D2 x (core frame + 288) - 3000 (no train position
  needed), then ONE pose on T3 (inside T2's zone) -> complete with 14 s left. Page-2+ missions need the probe-45 env
  (eval env45.py, U2-B 12:45): that was my M10 'menu' failure.
- 2026-11-11 19:35 #115 (all chase / tail missions): u2_aids_b follow (status +0xA4 mode 1 / CHI_U2_TEST_FOLLOW) now places the player
  straight behind the stream's START along its start direction while the trail is still shorter than the gap -> tails can use the
  real band gap from frame 1 (M4 at 9000 D2 held 40 s; before, the standing player was lost at f~200 waiting for the trail).
- 2026-11-11 19:35 #115 on-foot chase starts (M6 / M19 / M38): runner c352_chase FOLLOW=d does door aid (+0xE4 260, +0xE0 k) + held
  TRIANGLE into the NEAREST CIVILIAN car (Driver 1 model 2..4) at the chase start, then the follow aid. A special (model 5: bus /
  truck, M19's car 4) does not take Tanner from the door aid's spot (long-vehicle door window, U2-C's getin_long) - skip them.
- 2026-11-11 19:35 #115: runner c352_chase (MISSION, FOLLOW, SECS, EXPECT_CONTACTS) = chase car pose / record check + C353 traffic
  contacts; c354_car (start car model / palette, GETOUT, CHI_C354_TESTPAL=n test aid), c371_bars (EXPECT=damage|proxy, RAM=1 = aid
  mode 2 rams for hits); devtest/infra115/cmp_traffic.py A B = the traffic round the chase car of two runs.
- 2026-11-11 23:55 #120 (C356, all missions) **probe env = CUTPLAY on**: with CHI_U2_CUTPLAY=1 (probe 48 / 49 run_env) the intro is PLAYED
  while the core sits at frame 1 (M6 311, M19 126, M22 220 frames ...); kept cars (CutsceneEvent) and the chase stream exist only from the
  release (core frame 2) - slots read at frame 1 are the intro's stream cars and change. New helpers in finish.py: **F.wait_released(s)**
  (status at core frame >= 2) and **F.nearest_civ(s, maxd, skip)** (nearest standing civilian, D1 model 2..4: never a special / long
  vehicle). Used in M6 (T3 car), M19 (into a civilian after the release). Sweep env: devtest/infra120/run.sh (env48 + run_env).
- 2026-11-11 23:55 #120 M22: the Vegas train now wrecks the T0 car when it reaches it (~core f1382): the full F.pose_d2 (2 world waits +
  ground re-pose ~13 s = ~1100 frames on a quiet host) is too slow -> F.hold at the bridge + one s.wait_world + release. Host speed matters:
  frame-budget steps must not use full poses.
- 2026-11-11 23:55 #120 M26: T1 (the parked cop car at the ambulance, CF_ESCAPE) sees the player at f4 -> pursuit + felony 1500+ -> Driver 2's
  TannerStuckInCar (ai.c: felony > 658 and position known) refuses every exit (C204 log 'exit request: stuck 1'). Lose the cops first: pose
  away, wait for Driver 1's pursuit word 0x8009770C (READ only) = 0 for 1.5 s, then UP+TRIANGLE at once; only then the door aid. NEVER
  write felony / pursuit. Note: F.getin returns True at once while Tanner is still in ANY car (ptype 1) - check you are on foot first.
- 2026-11-12 01:50 #120 M22: INVINCIBILITY + after T0 + T1 one pose at T2 (the T0 car is now D2's own model = the special slot; the pad
  bot drops it off the track bridge). M31: rams from 1500 / 110 frames (the bus from rest covers only ~500 D1 in 70 frames).
- 2026-11-12 01:50 #120 M26 (GAME BUG fixed: CHI_U2_KEEPCAR, NOTES '#120'): when you take a mission car, CHECK it is the right one
  (record +0x10 model, m11 > 2048 = upright): before the fix a far-away mission car's record could be handed to a random car and the
  mission accepted it. Lose cops WITHIN 24000 D2 of a mission car (D2 pings it out beyond; it is re-made when you come back < 18000).
  M26 recipe: INVINCIBILITY only (INFINITE MASS rams roll the ambulance onto its side), ram aid, lose the cops near, out, door aid.
- 2026-11-12 23:55 #120 (all): **F.getin** now falls back to a frame-exact Tanner pose at the left door with forward offsets 320 / 660 / 200
  (long vehicles: limo door window dz 168..537, bus 641..921; the +0xE0 aid stands Tanner at dz 80). Died runs (timeouts / crashes) are now
  FAIL in status.json. Wall-clock waits break on a fast quiet host: use frame budgets (M22 train, M23 bomb).
- 2026-11-13 07:25 #127 (C356 pass 4) M38: since C386 / C397 the gunman's car is a real Driver 1 car at Driver 2's pace; fin_rio's runner pad rams
  (1.5 s from 1400 behind) lost it (0 hits, 'Failed, you let him get away.', 00644824). fin_rio.m38 now uses the PLUGIN ram aid
  (fin_havana.chase_aid mode 2, 1400 D2, frame-exact on the real car's trail; INVINCIBILITY only) -> 12 hits, PASS on b211e416.
  U2_M38_RAM=runner = the old recipe. Rule of thumb: chase-ram missions use the plugin aid, never runner-side pad rams.
- 2026-11-13 07:25 #127 M22: the harness still races the Vegas train on a loaded host (a 5 s 'wait on foot' timeout let the train reach
  the T0 car: 'Failed.'); 1 of 4 runs. M26: with C399 (b211e416) the released ambulance stops in ~40 frames at its steal damage
  (before: drove on grinding 16500 -> 21135, then any bump wrecked it).
- 2026-11-15 21:25 #155 (all chase missions): **finish.follow (runner pose) now stops + releases when a played mid / end cutscene
  starts** (U2State kp_state, status +256 +9468 != 0 = finish.cut_playing): the runner's pose kept car 0 on the chase trail while
  the cutscene posed it at its stream -> the world centre flipped between the two places every frame and the cutscene showed
  only sky (M2 sub 3, M6 sub 5 in u2_mission functional runs; i155_chase's plugin aid was never affected).
- 2026-11-15 21:25 #155: **U2_CHEATS="INVINCIBILITY[,IMMUNITY...]"** env for u2_mission MODE=functional (finish.start selects them
  on the Cheats screen once before the mission): the follow aid at 3000 behind a slow / reversing chase car rams it and wrecked
  the player's car (M6 sub 5: 'You wrecked your vehicle').
- 2026-11-15 21:25 #155: test aid **CHI_C452_TEST="x,z,h[,lag]"** (CHI_U2_TEST) poses the chase car once at D1 (x, z) heading h at rest
  when Driver 2's car is `lag` route frames past the nearest route point: the user's probe-53 M6 sub 5 wedge =
  `CHI_U2_CHASE=5 CHI_C452_TEST=-91135,244780,3129,30`. CHI_C452_LOG=n = watchdog state lines. Runner test
  devtest/infra155/i155_chase.py (MISSION, CHI_U2_CHASE, FOLLOW, AIDMODE 1 follow / 2 ram = player contact, CHEATS=...): stream
  + the following cutscene with screenshots at cut frames 3 / 40 / 200 and the world state (regions_unpacked vs current_region).
- 2026-11-15 21:25 #155: **cutscene world check without screenshots**: log line 'U2 C453 f.. cutscene N frame 40: ... -> world
  loaded / WORLD NOT LOADED' (any switch state); CHI_C144_CUTDUMP sub 99 = rgb dumps of ANY mid / end cutscene (file cut<sub>_..).
- 2026-11-16 #158: **screenshots at a recipe step without touching the recipe**: devtest/infra158/i158_mission.py = u2_mission
  functional with the city recipe's get_out / into_car wrapped (steal_0..2 / after_get_out / after_into_car.png: the steal moment
  of M11 / M13 / M26). **Mission-car record watch**: CHI_C457_WATCH=1 logs every change of a target / lead / chase record (id,
  state, +2, model, pool, damage, contact, ChaseHitDelay) + the lead's pose every 10 frames (a lead 'flying' = y far below the
  street, e.g. -2500). **M28 harness flakes (not the game):** the far FakeMotion lead's record can be handed to another car
  (C417 remakes it, fine), and the door pose into the remade car may enter the player's own left car instead (no completion);
  gRandomChase changes the route per run, so M28 needs 3+ runs per verdict.
- 2026-12-23 #385 (C422): **TRAP: F.follow makes the camera sink at a mid / end cutscene.** follow() holds the player's car at the
  target's height + 60 (`hold(s, px, py + 60, ..)`) and lets go when the cutscene is triggered. Driver 1's follow camera stays live for
  the ~27 frames before the first shot (bars closing), so the car's fall and spring show as a slow camera sink: M2 end y -471 -> -374 ->
  -405. That is the aid, not the game. To judge a hand-over, stop the follow early (stop= / keep=True), hold the car once at its own
  rest height, release, kick it to the target's speed and drive in: y then stays within 1 unit (devtest/infra385/tests/c422_end.py,
  NATURAL=1, ZREL = where the follow ends).

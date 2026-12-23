/* driver_chicago.c — engine support for the Chicago port (package driver.chicago).
 *
 * model-table: Driver 1 keeps model pointers in an 800-entry table at
 * 0x800A0E20. The package's main_exe patches (chicago/exe_patches.py) point
 * every reference at a 2048-entry table at 0x9F000000; this activation
 * callback allocates that table in mod (Expansion 1) memory before boot, plus
 * the 512 KB cell object buffer (InitCellData patch, see exe_patches.py).
 * Save states include mod memory (local runtime change), so rewind works.
 *
 * area-switch guard: when Driver 1 starts loading another area it streams the
 * new area's textures and models over the same buffer, but objects keep being
 * drawn through the model table entries that point into it, i.e. through
 * half-overwritten data (freezes in the model renderer, stray primitives,
 * crashes). Driver 1's own levels avoid this by layout; Chicago's visibility
 * based area sets cannot. On the frame the "area loading" flag goes up, every
 * entry pointing into the streaming buffer is redirected to an empty model, so
 * those objects are skipped until the loader (0x80033E54) writes the new
 * pointers when the load completes. A switch is recognised by the flag rising
 * or by the current area changing while it is up.
 *
 * placeholders: models of areas that are not loaded are stored as size-0
 * entries in the in-memory model lump, so their table entries point at the
 * next model's size word. Objects of the incoming area are drawn through them
 * while its load is pending, and the group renderer runs off into garbage
 * until it reaches its trap (0x80030B00, a j-self loop: frozen picture, music
 * still playing). Every VBlank those entries are pointed at the empty model. */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "chicago/c895/c895_env.c"
#include "chicago/c895/c895_env.h"   /* C895 (#392): getenv through a table (CHI_C895_ENV=1, default off) */

#include "mod_plugins.h"
#include "cpu_state.h"
#include "driver_personal.h"
#include "gpu.h"
#include "chicago/c209/c209_textref.c"   /* C209 (#39): patched exe words into the text guard reference (end-user installs) */

/* ==== C897 parts of this file (pure move, one translation unit) ====
 * Everything below was cut out of this file word for word. The order matters (later parts use the statics of earlier
 * ones): keep it, and add new code to the part it belongs to. None of the parts compiles alone; CMake lists only
 * this file. A compiler message names the part and the line in it. Join / check: chicago/split_chicago.py.
 *
 * driver_chicago_01_surface.c
 *     asset sets per Driver 2 city, beta disc check (C702), model table + empty model, mod memory layout (C297)
 *     Driver 2's road surface lookup d2sf_* (C37), RoadInCell (C261), water (C236)
 *     Chicago's lifting bridges: leaves, their drawing and tiles (C235), Driver 2 events (C240), depth bias (C481)
 * driver_chicago_02_bridge_physics.c
 *     bridge contact and deep water (C253, C421, C433, C515), Las Vegas Lakes / tunnels (C867, C889)
 *     cop pathing + car barriers (C237, C492), the bridge at full speed (C493)
 *     debris (C249, C606), Driver 2 gravity (C267), cop speed (C294, C755), slope force (C321)
 * driver_chicago_03_ground_query.c
 *     the MapHeight / FindSurfaceD2 hook d2sf_entry: deck shadow (C311), grass (C332), long cars (C638, C666)
 *     Tanner's ground and deep-water test (C204, C770, C889)
 *     road surface choice per cell every vblank (C17), spool entries -> empty model
 * driver_chicago_04_slot_carpacks.c
 *     the Driver 2 city slot: level table, city assets, day / night sets (C147), damage and shadow tables
 *     car packs CPK1 (C157, C177, C715, C790), Newtown's cop (C181), low-poly cars (C227)
 * driver_chicago_05_menu_cities.c
 *     which city runs (chicago_active, d2_city, select_virtual), ground tile depth bias (C255)
 *     Take a Ride city pages, Undercover pages, Driving Games / Survival / Dirt Track (C181), MP maps page (#353)
 *     city pictures (C206, C843)
 * driver_chicago_06_cheats_variants_weather.c
 *     cheat files (C569, C627, C684, C691, C861, C876, C642, C695) and the Cheats screen pages (C88, C252, C641, C662)
 *     level table entry of the chosen city, day / night variants, the mission parse of a variant
 *     weather per map (C174, C689), Pro Miami decks (C342, C343)
 * driver_chicago_07_car_select.c
 *     car select screen, groups by city, names (C157, C172, C177, C210, C213, C704)
 *     race and Survival menu patches, own score tables (C181), chicago_slot_vblank = the frontend's per-vblank step
 * driver_chicago_08_map_camera_sky.c
 *     traffic light glows (C185), day words of CITY 3, minimap and map screen (C12, C483, C494, C510, C511, C565)
 *     chase camera (C163, C478, C509), turning (C165), car boxes (C150)
 *     sky, music per weather, rain / snow / night look (C10, C132, C174, C301, C689), neon colour cycles (C147)
 * driver_chicago_09_specials.c
 *     Driver 2's special vehicles: slot swap, spawn table, damage (C42, C200, C316, C578)
 *     ALL BUSES (C628, C637)
 * driver_chicago_10_sound.c
 *     engine and horn banks in SPU memory (C42, C121, C137, C177, C583), thunder (C175), horns (C143, C191, C440)
 *     gears / burnout / revs (C664, C688, C692, C718, C787), crash samples (C581, C669, C731)
 * driver_chicago_11_draw_cops_shadows.c
 *     car LOD and draw distance words (C40, C94, C113), the 24 cop slots, NIGHTMARE chasers (C88)
 *     car shadows and wheel positions (C102, C138, C250, C313, C362, C363, C503, C839)
 * driver_chicago_12_lights_reflections.c
 *     state load step (C107), light glows (C138, C148), head beams and pools (C281, C414, C500, C678, C891), tracks (C696)
 *     score card cleanup (C183), MINIS (C252), car reflections (C273, C455, C472, C553, C777)
 * driver_chicago_13_loading.c
 *     the always-on vblank area_switch_guard_vblank, area switch and carried models (C30, C33), wheel sizes (C42)
 *     the mission parse hook and its script rewrites (C50, C181, C360)
 * driver_chicago_14_traffic.c
 *     Driver 2 traffic: lanes and controller (C129), ping-in / ping-out, placement and parking (C284, C285, C507)
 *     PING PONG (C180), test aids C193 / C197 / C278, taken cars (C204), traffic options (C300, C782, C860)
 * driver_chicago_15_peds_frame_register.c
 *     pedestrians on Driver 2's pavements (C274, C479, C786)
 *     C129's spawn picker and its game-frame step, stream chases (C436), level-change resets (C419)
 *     the feature files that need everything above (Driver 2 missions u2, demos C309, menus C857 / C869 / C873, lights C335 ...)
 *     PSX_MOD_CONSTRUCTOR(driver_chicago_register): every hook and vblank registration
 */
#include "driver_chicago_01_surface.c"
#include "driver_chicago_02_bridge_physics.c"
#include "driver_chicago_03_ground_query.c"
#include "driver_chicago_04_slot_carpacks.c"
#include "driver_chicago_05_menu_cities.c"
#include "driver_chicago_06_cheats_variants_weather.c"
#include "driver_chicago_07_car_select.c"
#include "driver_chicago_08_map_camera_sky.c"
#include "driver_chicago_09_specials.c"
#include "driver_chicago_10_sound.c"
#include "driver_chicago_11_draw_cops_shadows.c"
#include "driver_chicago_12_lights_reflections.c"
#include "driver_chicago_13_loading.c"
#include "driver_chicago_14_traffic.c"
#include "driver_chicago_15_peds_frame_register.c"

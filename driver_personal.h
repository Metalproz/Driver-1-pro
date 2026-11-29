/* driver_personal.h — shared bits of the local-only Driver plugins. */
#pragma once
#include <stdint.h>

#define DP_PACKAGE_ID "driver.personal"

/* <app>/ folder (exe folder without a trailing build-* component). */
const char* dp_app_dir(void);
/* 1 when a boolean option of this package's feature is true. */
int dp_option_enabled(const char* feature, const char* option);
int chi_beta_mask(void);
int chi_beta_on(const char* toggle);   /* C702 (#252): Mods 'Beta content' toggle on AND its disc present (driver_chicago.c) */   /* C702 (#252): optional beta discs present (1 V4.11, 2 Euro Demo 43, 4 Euro Demo 44), driver_chicago.c */
int chi_c705_clip_slot(int clip);   /* C705 (#256): 0 = V4.11 MV3 garage music, 1 = NC answerphone clips -> XA table slot 6, -1 off */
uint32_t dp_unlock_all_calls(void);   /* C288 (#86): vblank calls of Unlock All so far (it is on while this grows) */
/* FPS / EMU measurement (the overlay's numbers + the stats block for test tools), once per
 * VBlank: called by every always-on vblank plugin with its own id; the first caller owns it. */
void driver_personal_fps_tick(int caller);
void driver_personal_sel_debug(const uint32_t w[6]);   /* SEL1 record (C17 test tools) */

// launcher_input.h — live gamepad enumeration for the launcher (shared core).
//
// Polls SDL for currently-connected gamepads every frame, so a controller
// turned on AFTER the launcher opens shows up without a relaunch (and one
// turned off disappears). Game-agnostic; both backends use it to populate the
// per-player input-source dropdown with real device names.

#ifndef LAUNCHER_NG_INPUT_H
#define LAUNCHER_NG_INPUT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LNG_MAX_PADS 8

typedef struct {
    uint32_t id;        // SDL_JoystickID (stable while connected)
    char     name[64];  // e.g. "PS5 Controller", "Xbox Series Controller"
    char     guid[40];  // SDL_JoystickGetGUIDString (persists across reconnects)
    int      has_gyro;  // bool: angular-rate sensor opened and enabled
    float    gyro_z;    // radians/second around the controller face normal
} LauncherPad;

// Fill `out` (capacity `max`) with the gamepads SDL currently sees. Returns the
// count. `enable_gyro` is a game/build capability: when 0, sensors are neither
// enabled nor read and the gyro fields remain zero.
int launcher_input_poll(LauncherPad* out, int max, int enable_gyro);

// 1 if every button is up and every axis is near rest on the open pad with
// this SDL instance id. Used by bind capture to wait for a full release before
// accepting the next mapping (sticks otherwise re-fire on every axis tick).
int launcher_input_gamepad_at_rest(uint32_t id);

// Bit mask of currently held standard game-controller buttons on the open pad.
// Bit N corresponds to SDL button N. Unknown/missing id returns 0.
uint32_t launcher_input_gamepad_button_mask(uint32_t id);

// Close controller handles retained for live input/sensor polling. Call before
// the launcher tears down SDL.
void launcher_input_shutdown(void);

// ---- C675 (driver_personal #234, additive): controller facts + rumble for the reworked controller page ----------
// Families decide button names / glyphs: PlayStation (Cross / Circle ...), Xbox (A / B ...), Nintendo (positional
// B / A / Y / X), generic (Xbox names).
enum { LNG_PADFAM_GENERIC = 0, LNG_PADFAM_XBOX = 1, LNG_PADFAM_PS = 2, LNG_PADFAM_NINTENDO = 3 };
typedef struct {
    int      family;              // LNG_PADFAM_*
    int      type;                // SDL gamepad type value
    int      ps_gen;              // 3 / 4 / 5 for PlayStation pads, else 0
    int      connection;          // 0 unknown, 1 wired (USB), 2 wireless (Bluetooth / dongle)
    int      battery;             // 0..100, -1 unknown / not on battery
    int      charging;            // 1 while charging
    int      has_rumble;
    int      has_trigger_rumble;
    int      has_touchpad;
    int      has_gyro;
    int      is_virtual;          // a test pad (LNG_SCRIPT c675:vpad)
    uint16_t vendor, product;
} LauncherPadInfo;
// Facts for a connected pad (id = LauncherPad.id). Returns 0 when the pad is not connected / not open yet.
int launcher_input_pad_info(uint32_t id, LauncherPadInfo* out);
// Rumble the pad (low = big motor, high = small motor) for `ms` milliseconds. Returns 1 when SDL accepted it.
int launcher_input_rumble(uint32_t id, uint16_t low, uint16_t high, uint32_t ms);
// Trigger motors (Xbox One / Series impulse triggers). Returns 1 when SDL accepted it.
int launcher_input_rumble_triggers(uint32_t id, uint16_t left, uint16_t right, uint32_t ms);

// Test aids (LNG_SCRIPT only; never called otherwise): SDL virtual controllers that look like real pads to SDL
// (vendor / product ids -> type detection, rumble callback records what the launcher sent).
// kind: 1 DualSense, 2 Xbox Series, 3 DualShock 4, 4 Switch Pro. Returns the SDL instance id (0 = failed).
uint32_t launcher_input_test_attach(int kind);
int launcher_input_test_detach(uint32_t id);
int launcher_input_test_button(uint32_t id, int gamepad_button, int down);
int launcher_input_test_axis(uint32_t id, int gamepad_axis, int value);
// Last rumble the virtual pad received (+ number of rumble calls). Returns 0 for an unknown id.
int launcher_input_test_rumble(uint32_t id, uint16_t* low, uint16_t* high, int* calls);

#ifdef __cplusplus
}
#endif

#endif // LAUNCHER_NG_INPUT_H

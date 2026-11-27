// launcher_input.c — live gamepad enumeration (SDL2 + SDL3).

#include "launcher_input.h"
#include "launcher_platform.h"   // pulls the right SDL header for this build

#include <stdio.h>
#include <string.h>

typedef struct {
    uint32_t id;
#if defined(LNG_SDL3)
    SDL_Gamepad* handle;
#else
    SDL_GameController* handle;
#endif
    int has_gyro;
} OpenPad;

static OpenPad s_open[LNG_MAX_PADS];

static OpenPad* find_open(uint32_t id) {
    for (int i = 0; i < LNG_MAX_PADS; ++i)
        if (s_open[i].handle && s_open[i].id == id) return &s_open[i];
    return NULL;
}

static OpenPad* free_open_slot(void) {
    for (int i = 0; i < LNG_MAX_PADS; ++i)
        if (!s_open[i].handle) return &s_open[i];
    return NULL;
}

static int id_is_live(const LauncherPad* pads, int count, uint32_t id) {
    for (int i = 0; i < count; ++i)
        if (pads[i].id == id) return 1;
    return 0;
}

static void close_open(OpenPad* pad) {
    if (!pad || !pad->handle) return;
#if defined(LNG_SDL3)
    if (pad->has_gyro)
        SDL_SetGamepadSensorEnabled(pad->handle, SDL_SENSOR_GYRO, false);
    SDL_CloseGamepad(pad->handle);
#else
#if SDL_VERSION_ATLEAST(2, 0, 14)
    if (pad->has_gyro)
        SDL_GameControllerSetSensorEnabled(
            pad->handle, SDL_SENSOR_GYRO, SDL_FALSE);
#endif
    SDL_GameControllerClose(pad->handle);
#endif
    memset(pad, 0, sizeof(*pad));
}

void launcher_input_shutdown(void) {
    for (int i = 0; i < LNG_MAX_PADS; ++i) close_open(&s_open[i]);
}

int launcher_input_gamepad_at_rest(uint32_t id) {
    OpenPad* pad = find_open(id);
    if (!pad || !pad->handle) return 1;  // no handle → don't block capture
    // Stick rest band; well below the capture commit threshold (20000).
    const int kRest = 8000;
#if defined(LNG_SDL3)
    for (int b = 0; b < (int)SDL_GAMEPAD_BUTTON_COUNT; ++b) {
        if (SDL_GetGamepadButton(pad->handle, (SDL_GamepadButton)b))
            return 0;
    }
    for (int a = 0; a < (int)SDL_GAMEPAD_AXIS_COUNT; ++a) {
        const int v = (int)SDL_GetGamepadAxis(pad->handle, (SDL_GamepadAxis)a);
        if (v <= -kRest || v >= kRest) return 0;
    }
#else
    for (int b = 0; b < (int)SDL_CONTROLLER_BUTTON_MAX; ++b) {
        if (SDL_GameControllerGetButton(
                pad->handle, (SDL_GameControllerButton)b))
            return 0;
    }
    for (int a = 0; a < (int)SDL_CONTROLLER_AXIS_MAX; ++a) {
        const int v = (int)SDL_GameControllerGetAxis(
            pad->handle, (SDL_GameControllerAxis)a);
        if (v <= -kRest || v >= kRest) return 0;
    }
#endif
    return 1;
}

uint32_t launcher_input_gamepad_button_mask(uint32_t id) {
    OpenPad* pad = find_open(id);
    uint32_t mask = 0;
    if (!pad || !pad->handle) return 0;
#if defined(LNG_SDL3)
    const int max_buttons = (int)SDL_GAMEPAD_BUTTON_COUNT;
    for (int b = 0; b < max_buttons && b < 32; ++b) {
        if (SDL_GetGamepadButton(pad->handle, (SDL_GamepadButton)b))
            mask |= (uint32_t)1u << b;
    }
#else
    const int max_buttons = (int)SDL_CONTROLLER_BUTTON_MAX;
    for (int b = 0; b < max_buttons && b < 32; ++b) {
        if (SDL_GameControllerGetButton(
                pad->handle, (SDL_GameControllerButton)b))
            mask |= (uint32_t)1u << b;
    }
#endif
    return mask;
}

int launcher_input_poll(LauncherPad* out, int max, int enable_gyro) {
    int n = 0;
    if (!out || max <= 0) return 0;
    if (max > LNG_MAX_PADS) max = LNG_MAX_PADS;
    memset(out, 0, (size_t)max * sizeof(*out));

#if defined(LNG_SDL3)
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    if (ids) {
        for (int i = 0; i < count && n < max; ++i) {
            out[n].id = (uint32_t)ids[i];
            const char* nm = SDL_GetGamepadNameForID(ids[i]);
            snprintf(out[n].name, sizeof(out[n].name), "%s", nm ? nm : "Gamepad");
            out[n].guid[0] = '\0';
            {
                SDL_GUID g = SDL_GetGamepadGUIDForID(ids[i]);
                SDL_GUIDToString(g, out[n].guid, (int)sizeof(out[n].guid));
            }
            OpenPad* opened = find_open(out[n].id);
            if (!opened) {
                opened = free_open_slot();
                if (opened) {
                    opened->handle = SDL_OpenGamepad(ids[i]);
                    opened->id = out[n].id;
                    if (enable_gyro && opened->handle &&
                        SDL_GamepadHasSensor(opened->handle, SDL_SENSOR_GYRO) &&
                        SDL_SetGamepadSensorEnabled(
                            opened->handle, SDL_SENSOR_GYRO, true)) {
                        opened->has_gyro = 1;
                    }
                }
            }
            if (!enable_gyro && opened && opened->handle && opened->has_gyro) {
                SDL_SetGamepadSensorEnabled(
                    opened->handle, SDL_SENSOR_GYRO, false);
                opened->has_gyro = 0;
            } else if (enable_gyro && opened && opened->handle &&
                       !opened->has_gyro &&
                       SDL_GamepadHasSensor(
                           opened->handle, SDL_SENSOR_GYRO) &&
                       SDL_SetGamepadSensorEnabled(
                           opened->handle, SDL_SENSOR_GYRO, true)) {
                opened->has_gyro = 1;
            }
            if (enable_gyro && opened && opened->handle && opened->has_gyro) {
                float rate[3] = {0};
                if (SDL_GetGamepadSensorData(
                        opened->handle, SDL_SENSOR_GYRO, rate, 3)) {
                    out[n].has_gyro = 1;
                    out[n].gyro_z = rate[2];
                }
            }
            ++n;
        }
        SDL_free(ids);
    }
#else
    // SDL2 uses a device-index model. SDL_NumJoysticks() re-scans on each call
    // (fed by SDL's event pump), so a pad powered on after launch shows up here
    // without a relaunch — same hot-plug behaviour as the SDL3 path.
    const int count = SDL_NumJoysticks();
    for (int i = 0; i < count && n < max; ++i) {
        if (!SDL_IsGameController(i)) continue;   // mapped gamepads only
        // Report the stable instance id, not the volatile device index, so a
        // selection survives other pads connecting/disconnecting.
        SDL_JoystickID inst = SDL_JoystickGetDeviceInstanceID(i);
        if (inst < 0) continue;

        out[n].id = (uint32_t)inst;
        const char* nm = SDL_GameControllerNameForIndex(i);
        snprintf(out[n].name, sizeof(out[n].name), "%s", nm ? nm : "Gamepad");
        out[n].guid[0] = '\0';
        {
            SDL_JoystickGUID g = SDL_JoystickGetDeviceGUID(i);
            SDL_JoystickGetGUIDString(g, out[n].guid, (int)sizeof(out[n].guid));
        }
        OpenPad* opened = find_open(out[n].id);
        if (!opened) {
            opened = free_open_slot();
            if (opened) {
                opened->handle = SDL_GameControllerOpen(i);
                opened->id = out[n].id;
#if SDL_VERSION_ATLEAST(2, 0, 14)
                if (enable_gyro && opened->handle &&
                    SDL_GameControllerHasSensor(
                        opened->handle, SDL_SENSOR_GYRO) &&
                    SDL_GameControllerSetSensorEnabled(
                        opened->handle, SDL_SENSOR_GYRO, SDL_TRUE) == 0) {
                    opened->has_gyro = 1;
                }
#endif
            }
        }
#if SDL_VERSION_ATLEAST(2, 0, 14)
        if (!enable_gyro && opened && opened->handle && opened->has_gyro) {
            SDL_GameControllerSetSensorEnabled(
                opened->handle, SDL_SENSOR_GYRO, SDL_FALSE);
            opened->has_gyro = 0;
        } else if (enable_gyro && opened && opened->handle &&
                   !opened->has_gyro &&
                   SDL_GameControllerHasSensor(
                       opened->handle, SDL_SENSOR_GYRO) &&
                   SDL_GameControllerSetSensorEnabled(
                       opened->handle, SDL_SENSOR_GYRO, SDL_TRUE) == 0) {
            opened->has_gyro = 1;
        }
        if (enable_gyro && opened && opened->handle && opened->has_gyro) {
            float rate[3] = {0};
            if (SDL_GameControllerGetSensorData(
                    opened->handle, SDL_SENSOR_GYRO, rate, 3) == 0) {
                out[n].has_gyro = 1;
                out[n].gyro_z = rate[2];
            }
        }
#endif
        ++n;
    }
#endif

    for (int i = 0; i < LNG_MAX_PADS; ++i)
        if (s_open[i].handle && !id_is_live(out, n, s_open[i].id))
            close_open(&s_open[i]);

    return n;
}

// ---- C675 (driver_personal #234, additive): controller facts, rumble, virtual test pads --------------------------------
static int family_of_type(int t, int* ps_gen) {
    *ps_gen = 0;
#if defined(LNG_SDL3)
    switch ((SDL_GamepadType)t) {
    case SDL_GAMEPAD_TYPE_PS3: *ps_gen = 3; return LNG_PADFAM_PS;
    case SDL_GAMEPAD_TYPE_PS4: *ps_gen = 4; return LNG_PADFAM_PS;
    case SDL_GAMEPAD_TYPE_PS5: *ps_gen = 5; return LNG_PADFAM_PS;
    case SDL_GAMEPAD_TYPE_XBOX360:
    case SDL_GAMEPAD_TYPE_XBOXONE: return LNG_PADFAM_XBOX;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return LNG_PADFAM_NINTENDO;
    default: return LNG_PADFAM_GENERIC;
    }
#else
#if SDL_VERSION_ATLEAST(2, 0, 14)
    switch ((SDL_GameControllerType)t) {
    case SDL_CONTROLLER_TYPE_PS3: *ps_gen = 3; return LNG_PADFAM_PS;
    case SDL_CONTROLLER_TYPE_PS4: *ps_gen = 4; return LNG_PADFAM_PS;
    case SDL_CONTROLLER_TYPE_PS5: *ps_gen = 5; return LNG_PADFAM_PS;
    case SDL_CONTROLLER_TYPE_XBOX360:
    case SDL_CONTROLLER_TYPE_XBOXONE: return LNG_PADFAM_XBOX;
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO: return LNG_PADFAM_NINTENDO;
    default: return LNG_PADFAM_GENERIC;
    }
#else
    (void)t;
    return LNG_PADFAM_GENERIC;
#endif
#endif
}

int launcher_input_pad_info(uint32_t id, LauncherPadInfo* out) {
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    out->battery = -1;
    OpenPad* pad = find_open(id);
    if (!pad || !pad->handle) return 0;
#if defined(LNG_SDL3)
    out->type = (int)SDL_GetGamepadType(pad->handle);
    out->family = family_of_type(out->type, &out->ps_gen);
    out->vendor = SDL_GetGamepadVendor(pad->handle);
    out->product = SDL_GetGamepadProduct(pad->handle);
    out->is_virtual = SDL_IsJoystickVirtual((SDL_JoystickID)id) ? 1 : 0;
    const SDL_JoystickConnectionState cs = SDL_GetGamepadConnectionState(pad->handle);
    out->connection = cs == SDL_JOYSTICK_CONNECTION_WIRED ? 1 : cs == SDL_JOYSTICK_CONNECTION_WIRELESS ? 2 : 0;
    int pct = -1;
    const SDL_PowerState ps = SDL_GetGamepadPowerInfo(pad->handle, &pct);
    if (ps == SDL_POWERSTATE_ON_BATTERY || ps == SDL_POWERSTATE_CHARGING || ps == SDL_POWERSTATE_CHARGED)
        out->battery = pct;
    out->charging = ps == SDL_POWERSTATE_CHARGING ? 1 : 0;
    const SDL_PropertiesID pr = SDL_GetGamepadProperties(pad->handle);
    out->has_rumble = SDL_GetBooleanProperty(pr, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false) ? 1 : 0;
    out->has_trigger_rumble = SDL_GetBooleanProperty(pr, SDL_PROP_GAMEPAD_CAP_TRIGGER_RUMBLE_BOOLEAN, false) ? 1 : 0;
    out->has_touchpad = SDL_GetNumGamepadTouchpads(pad->handle) > 0 ? 1 : 0;
    out->has_gyro = SDL_GamepadHasSensor(pad->handle, SDL_SENSOR_GYRO) ? 1 : 0;
#else
#if SDL_VERSION_ATLEAST(2, 0, 14)
    out->type = (int)SDL_GameControllerGetType(pad->handle);
    out->has_rumble = SDL_GameControllerHasRumble(pad->handle) ? 1 : 0;
    out->has_trigger_rumble = SDL_GameControllerHasRumbleTriggers(pad->handle) ? 1 : 0;
#endif
    out->family = family_of_type(out->type, &out->ps_gen);
    out->vendor = SDL_GameControllerGetVendor(pad->handle);
    out->product = SDL_GameControllerGetProduct(pad->handle);
#endif
    return 1;
}

int launcher_input_rumble(uint32_t id, uint16_t low, uint16_t high, uint32_t ms) {
    OpenPad* pad = find_open(id);
    if (!pad || !pad->handle) return 0;
#if defined(LNG_SDL3)
    return SDL_RumbleGamepad(pad->handle, low, high, ms) ? 1 : 0;
#else
    return SDL_GameControllerRumble(pad->handle, low, high, ms) == 0 ? 1 : 0;
#endif
}

int launcher_input_rumble_triggers(uint32_t id, uint16_t left, uint16_t right, uint32_t ms) {
    OpenPad* pad = find_open(id);
    if (!pad || !pad->handle) return 0;
#if defined(LNG_SDL3)
    return SDL_RumbleGamepadTriggers(pad->handle, left, right, ms) ? 1 : 0;
#elif SDL_VERSION_ATLEAST(2, 0, 14)
    return SDL_GameControllerRumbleTriggers(pad->handle, left, right, ms) == 0 ? 1 : 0;
#else
    (void)left; (void)right; (void)ms;
    return 0;
#endif
}

#if defined(LNG_SDL3)
typedef struct {
    SDL_JoystickID id;
    SDL_Joystick* joy;
    int btn_index[SDL_GAMEPAD_BUTTON_COUNT];   // gamepad button -> virtual joystick button (-1 = none)
    Uint16 lo, hi;
    int calls;
} TestPad;
static TestPad s_test[4];

static bool SDLCALL test_rumble_cb(void* ud, Uint16 lo, Uint16 hi) {
    TestPad* t = (TestPad*)ud;
    t->lo = lo;
    t->hi = hi;
    t->calls++;
    fprintf(stderr, "[c675] virtual pad %u rumble low=%u high=%u (call %d)\n", (unsigned)t->id, lo, hi, t->calls);
    return true;
}
static bool SDLCALL test_trig_cb(void* ud, Uint16 l, Uint16 r) {
    (void)ud;
    fprintf(stderr, "[c675] virtual pad trigger rumble left=%u right=%u\n", l, r);
    return true;
}
static TestPad* test_find(uint32_t id) {
    for (int i = 0; i < 4; ++i)
        if (s_test[i].id && s_test[i].id == (SDL_JoystickID)id) return &s_test[i];
    return NULL;
}
#endif

uint32_t launcher_input_test_attach(int kind) {
#if defined(LNG_SDL3)
    TestPad* t = NULL;
    for (int i = 0; i < 4; ++i)
        if (!s_test[i].id) { t = &s_test[i]; break; }
    if (!t) return 0;
    memset(t, 0, sizeof(*t));
    SDL_VirtualJoystickDesc d;
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    Uint32 mask = 0;
    for (int b = 0; b <= (int)SDL_GAMEPAD_BUTTON_DPAD_RIGHT; ++b) mask |= 1u << b;
    switch (kind) {
    case 1: d.vendor_id = 0x054C; d.product_id = 0x0CE6; d.name = "DualSense Wireless Controller";
            mask |= 1u << SDL_GAMEPAD_BUTTON_TOUCHPAD; break;
    case 3: d.vendor_id = 0x054C; d.product_id = 0x09CC; d.name = "PS4 Controller";
            mask |= 1u << SDL_GAMEPAD_BUTTON_TOUCHPAD; break;
    case 4: d.vendor_id = 0x057E; d.product_id = 0x2009; d.name = "Nintendo Switch Pro Controller"; break;
    default: d.vendor_id = 0x045E; d.product_id = 0x0B12; d.name = "Xbox Series X Controller"; break;
    }
    static const SDL_VirtualJoystickTouchpadDesc kTouch = {2, {0, 0, 0}};
    static const SDL_VirtualJoystickSensorDesc kSens[2] = {{SDL_SENSOR_GYRO, 250.0f}, {SDL_SENSOR_ACCEL, 250.0f}};
    if (kind == 1 || kind == 3) {   // PlayStation pads: touchpad + motion sensors, like the real ones
        d.ntouchpads = 1;
        d.touchpads = &kTouch;
        d.nsensors = 2;
        d.sensors = kSens;
    }
    d.button_mask = mask;
    d.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1u;
    int nb = 0;
    for (int b = 0; b < (int)SDL_GAMEPAD_BUTTON_COUNT; ++b) t->btn_index[b] = (mask & (1u << b)) ? nb++ : -1;
    d.nbuttons = (Uint16)nb;
    d.naxes = (Uint16)SDL_GAMEPAD_AXIS_COUNT;
    d.userdata = t;
    d.Rumble = test_rumble_cb;
    d.RumbleTriggers = test_trig_cb;
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
    if (!id) {
        fprintf(stderr, "[c675] virtual pad attach failed: %s\n", SDL_GetError());
        return 0;
    }
    t->id = id;
    t->joy = SDL_OpenJoystick(id);
    if (!t->joy) fprintf(stderr, "[c675] virtual pad open failed: %s\n", SDL_GetError());
    fprintf(stderr, "[c675] virtual pad attached id=%u kind=%d (%s)\n", (unsigned)id, kind, d.name);
    return (uint32_t)id;
#else
    (void)kind;
    return 0;
#endif
}

int launcher_input_test_detach(uint32_t id) {
#if defined(LNG_SDL3)
    TestPad* t = test_find(id);
    if (!t) return 0;
    if (t->joy) SDL_CloseJoystick(t->joy);
    SDL_DetachVirtualJoystick(t->id);
    memset(t, 0, sizeof(*t));
    return 1;
#else
    (void)id;
    return 0;
#endif
}

int launcher_input_test_button(uint32_t id, int gamepad_button, int down) {
#if defined(LNG_SDL3)
    TestPad* t = test_find(id);
    if (!t || !t->joy || gamepad_button < 0 || gamepad_button >= (int)SDL_GAMEPAD_BUTTON_COUNT) return 0;
    if (t->btn_index[gamepad_button] < 0) return 0;
    const bool ok = SDL_SetJoystickVirtualButton(t->joy, t->btn_index[gamepad_button], down != 0);
    SDL_UpdateJoysticks();   // apply now (test path only)
    fprintf(stderr, "[c675] virtual pad %u button %d (joystick %d) %s -> %s %s\n", (unsigned)id, gamepad_button,
            t->btn_index[gamepad_button], down ? "down" : "up", ok ? "ok" : "FAILED", ok ? "" : SDL_GetError());
    return ok ? 1 : 0;
#else
    (void)id; (void)gamepad_button; (void)down;
    return 0;
#endif
}

int launcher_input_test_axis(uint32_t id, int gamepad_axis, int value) {
#if defined(LNG_SDL3)
    TestPad* t = test_find(id);
    if (!t || !t->joy || gamepad_axis < 0 || gamepad_axis >= (int)SDL_GAMEPAD_AXIS_COUNT) return 0;
    return SDL_SetJoystickVirtualAxis(t->joy, gamepad_axis, (Sint16)value) ? 1 : 0;
#else
    (void)id; (void)gamepad_axis; (void)value;
    return 0;
#endif
}

int launcher_input_test_rumble(uint32_t id, uint16_t* low, uint16_t* high, int* calls) {
#if defined(LNG_SDL3)
    TestPad* t = test_find(id);
    if (!t) return 0;
    if (low) *low = t->lo;
    if (high) *high = t->hi;
    if (calls) *calls = t->calls;
    return 1;
#else
    (void)id; (void)low; (void)high; (void)calls;
    return 0;
#endif
}

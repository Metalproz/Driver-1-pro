// launcher_platform_sdl3.c — SDL3 implementation of the shared platform layer.

#include "launcher_platform.h"
#include "launcher_boot_timing.h"
#include "launcher_gl.h"

#include <stdio.h>
#include <stdlib.h>

static bool s_quit_sdl = true;

void launcher_platform_set_quit_sdl(bool quit_sdl) {
    s_quit_sdl = quit_sdl;
}

/* driver_personal C853 (Infrastructure #366, 12.12.): the GDI generic driver (Basic Display Adapter, Hyper-V Video, some
 * Remote Desktop sessions) hands out a legacy OpenGL 1.1 context although 3.3 core was asked for, so SDL_GL_CreateContext
 * succeeds, the ImGui GL3 backend then fails and the launcher crashed (NULL font texture, C812 box). The real version
 * decides: major < 3 = no launcher window (UNAVAILABLE -> the host's C811 'needs OpenGL 3.3 or Vulkan' box). CHI_C853=0 =
 * the old behaviour. Test hooks: LNG_TEST_GL_VERSION=<text> replaces the driver's version string; LNG_TEST_GL_SOFTWARE=1
 * asks for a non-accelerated pixel format (Windows: the GDI generic 1.1 driver, like a PC without a GPU driver). */
#if defined(_WIN32) && !defined(_WIN64)
#define C853_GLAPI __stdcall
#else
#define C853_GLAPI
#endif
static bool c853_gl_version_ok(void) {
#ifdef LNG_GLES2
    return true;
#else
    const char* off = SDL_getenv("CHI_C853");
    if (off && off[0] == '0') return true;
    typedef const unsigned char* (C853_GLAPI *c853_get_string_fn)(unsigned int);
    c853_get_string_fn gs = (c853_get_string_fn)SDL_GL_GetProcAddress("glGetString");
    const char* ver = gs ? (const char*)gs(0x1F02 /* GL_VERSION */) : NULL;
    const char* fake = SDL_getenv("LNG_TEST_GL_VERSION");
    if (fake && fake[0]) ver = fake;
    int major = 0;
    if (ver) {
        const char* s = ver;
        while (*s && (*s < '0' || *s > '9')) ++s;
        major = atoi(s);
    }
    fprintf(stderr, "[launcher] C853: GL_VERSION '%s' (major %d)\n", ver ? ver : "(none)", major);
    return major >= 3;
#endif
}

/* C653 (driver_personal #219): offscreen test mode + DPI-scaled open size (see launcher_platform.h). */
static int  s_lng_hidden = -1;
static int  s_off_w = 0, s_off_h = 0;
static bool s_open_dpi = false;
bool launcher_platform_offscreen(void) {
    if (s_lng_hidden < 0) {
        const char* e = getenv("LNG_HIDDEN");
        s_lng_hidden = (e && e[0] == '1') ? 1 : 0;
    }
    return s_lng_hidden == 1;
}
void launcher_platform_set_offscreen_size(LauncherPlatform* p, int w, int h) {
    s_off_w = w > 0 ? w : 0;
    s_off_h = h > 0 ? h : 0;
    launcher_platform_refresh_metrics(p);
}
void launcher_platform_set_open_size_dpi(bool on) { s_open_dpi = on; }

static bool forced_usable_bounds(SDL_Rect* out) {
    const char* value = getenv("LNG_FORCE_USABLE_BOUNDS");
    if (!value || !value[0] || !out) return false;
    int w = 0, h = 0;
    if (sscanf(value, "%dx%d", &w, &h) != 2 || w <= 0 || h <= 0)
        return false;
    out->x = 0;
    out->y = 0;
    out->w = w;
    out->h = h;
    return true;
}

static void fit_initial_window_to_display(int* width, int* height) {
    if (!width || !height || *width <= 0 || *height <= 0) return;

    SDL_Rect usable = {0};
    bool have_bounds = forced_usable_bounds(&usable);
    if (!have_bounds) {
        SDL_DisplayID display = SDL_GetPrimaryDisplay();
        have_bounds = display != 0 && SDL_GetDisplayUsableBounds(display, &usable);
    }
    if (!have_bounds || usable.w <= 0 || usable.h <= 0) return;

    // Leave room for desktop panels/title bars. Normal desktop sizes keep the
    // default 1100x880 window; only cramped displays get a smaller launch size.
    const int margin = 64;
    int max_w = usable.w - margin;
    int max_h = usable.h - margin;
    if (max_w <= 0 || max_h <= 0) return;
    if (*width <= max_w && *height <= max_h) return;

    float scale_w = (float)max_w / (float)*width;
    float scale_h = (float)max_h / (float)*height;
    float scale = scale_w < scale_h ? scale_w : scale_h;
    if (scale <= 0.0f || scale >= 1.0f) return;

    const int min_w = 820;
    const int min_h = 600;
    int fitted_w = (int)((float)*width * scale);
    int fitted_h = (int)((float)*height * scale);
    if (fitted_w < min_w && max_w >= min_w) fitted_w = min_w;
    if (fitted_h < min_h && max_h >= min_h) fitted_h = min_h;
    if (fitted_w > max_w) fitted_w = max_w;
    if (fitted_h > max_h) fitted_h = max_h;
    if (fitted_w > 0) *width = fitted_w;
    if (fitted_h > 0) *height = fitted_h;
}

bool launcher_platform_open(LauncherPlatform* p, const char* title,
                            int logical_w, int logical_h) {
    if (!p) return false;
    SDL_zerop(p);
    launcher_boot_timing_mark("rui:platform_open:begin");

    SDL_SetMainReady();   // we built with SDL_MAIN_HANDLED (real main() is entry)
    SDL_SetHint("SDL_JOYSTICK_HIDAPI_PS5", "1");
    {   /* C675 (driver_personal #234, CHI_C675=1, default off): the same joystick hints as the game (psxrecomp main.cpp
         * SDL init: HIDAPI on, RAWINPUT off, HIDAPI Xbox on, PS5 enhanced reports = rumble over Bluetooth), so the
         * launcher sees every pad through the same driver -> the same GUID -> a controller's saved buttons
         * (input.ini [mapping.<guid>]) are the ones the game uses. */
        const char* e = SDL_getenv("CHI_C675");
        if (e && e[0] && e[0] != '0') {
            SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "1");
            SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "0");
            SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX, "1");
            SDL_SetHint(SDL_HINT_JOYSTICK_ENHANCED_REPORTS, "1");
            /* tests only: a hidden launcher (LNG_HIDDEN=1) never has focus, and SDL ignores pad presses of an
             * unfocused app; the game itself runs with background pad events on (main.cpp) */
            const char* hid = SDL_getenv("LNG_HIDDEN");
            if (hid && hid[0] == '1') SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        }
    }
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_SENSOR)) {
        fprintf(stderr, "[launcher] SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);

    // HIGH_PIXEL_DENSITY is the linchpin: it asks SDL for a native-resolution
    // backbuffer on fractional-scale displays (esp. Wayland) instead of a
    // logical-size buffer the compositor blurs up. RESIZABLE lets us exercise
    // the live-resize requirement.
    SDL_WindowFlags flags =
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (launcher_platform_offscreen()) flags |= SDL_WINDOW_HIDDEN;   /* C653: LNG_HIDDEN=1 tests */

    int win_w = logical_w;
    int win_h = logical_h;
    if (s_open_dpi && !launcher_platform_offscreen()) {   /* C653: design size x the display's content scale */
        const float cs = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
        if (cs > 1.0f && cs <= 4.0f) { win_w = (int)(win_w * cs); win_h = (int)(win_h * cs); }
    }
    if (launcher_platform_offscreen() && s_off_w <= 0) { s_off_w = win_w; s_off_h = win_h; }
    fit_initial_window_to_display(&win_w, &win_h);
    {   /* C853 test hook: a non-accelerated pixel format (the GDI generic OpenGL 1.1 on Windows) */
        const char* sw = SDL_getenv("LNG_TEST_GL_SOFTWARE");
        if (sw && sw[0] == '1') SDL_GL_SetAttribute(SDL_GL_ACCELERATED_VISUAL, 0);
    }

    p->window = SDL_CreateWindow(title ? title : "Launcher",
                                 win_w, win_h, flags);
    if (!p->window) {
        fprintf(stderr, "[launcher] SDL_CreateWindow failed: %s\n", SDL_GetError());
        if (s_quit_sdl) SDL_Quit();
        return false;
    }

    p->gl = SDL_GL_CreateContext(p->window);
    if (!p->gl) {
        fprintf(stderr, "[launcher] SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(p->window);
        p->window = NULL;
        if (s_quit_sdl) SDL_Quit();
        return false;
    }

    SDL_GL_MakeCurrent(p->window, p->gl);
    if (!c853_gl_version_ok()) {   /* C853: a GL 1.1 context = no launcher window */
        fprintf(stderr, "[launcher] C853: no OpenGL 3.3 context: launcher unavailable\n");
        SDL_GL_DestroyContext(p->gl);
        p->gl = NULL;
        SDL_DestroyWindow(p->window);
        p->window = NULL;
        if (s_quit_sdl) SDL_Quit();
        return false;
    }
    SDL_GL_SetSwapInterval(1);   // vsync — a launcher has no reason to spin

    launcher_platform_refresh_metrics(p);
    launcher_boot_timing_mark("rui:platform_open:window+gl_ready");
    return true;
}

void launcher_platform_set_icon(LauncherPlatform* p, const char* image_path) {
    if (!p || !p->window || !image_path || !image_path[0]) return;
    int w = 0, h = 0;
    unsigned char* pixels = launcher_image_load_rgba(image_path, &w, &h);
    if (!pixels) return;
    /* SDL copies the pixels into its own icon storage, so the decoded buffer
     * is ours to free as soon as SetWindowIcon returns. */
    SDL_Surface* surf =
        SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, pixels, w * 4);
    if (surf) {
        SDL_SetWindowIcon(p->window, surf);
        SDL_DestroySurface(surf);
    }
    launcher_image_free(pixels);
}

void launcher_platform_refresh_metrics(LauncherPlatform* p) {
    if (!p || !p->window) return;

    SDL_GetWindowSize(p->window, &p->logical_w, &p->logical_h);
    SDL_GetWindowSizeInPixels(p->window, &p->pixel_w, &p->pixel_h);

    float s = SDL_GetWindowDisplayScale(p->window);
    if (s <= 0.0f) s = 1.0f;
    p->display_scale = s;
    if (launcher_platform_offscreen() && s_off_w > 0 && s_off_h > 0) {   /* C653: offscreen size */
        p->logical_w = p->pixel_w = s_off_w;
        p->logical_h = p->pixel_h = s_off_h;
        p->display_scale = 1.0f;
    }
}

void launcher_platform_present(LauncherPlatform* p) {
    if (p && p->window) SDL_GL_SwapWindow(p->window);
}

void launcher_platform_close(LauncherPlatform* p) {
    if (!p) return;
    if (p->gl)     { SDL_GL_DestroyContext(p->gl); p->gl = NULL; }
    if (p->window) { SDL_DestroyWindow(p->window); p->window = NULL; }
    /* Soft-return rematch hosts that skip SDL_Quit (s_quit_sdl=false) keep the
     * subsystem alive across launcher↔game transitions. When we do quit, hosts
     * MUST re-SDL_Init (video+audio+gamecontroller) before recreating the game
     * window — see docs/HOST_NETPLAY.md. */
    if (s_quit_sdl)
        SDL_Quit();
}

/* driver_personal.c — personal, local-only trusted plugins for Driver (SLUS-00842).
 *
 * Features (toggled in the launcher's Mods list, package "driver.personal"):
 *   dev-mode     session log file + F9 / L3+R3 snapshot (RAM, scratchpad, mod memory, CPU regs,
 *                screenshot, heartbeat) under <app>/dev/, plus an automatic
 *                "-hang" snapshot when the game stops handling VBlank;
 *                top-right overlay (F10: game FPS, emulation speed, position,
 *                area); L3+Triangle / F5 puts the player's car back on its wheels
 *                and repairs it (all damage reset).
 *   unlock-all   see driver_unlock.c.
 *   skip-intro   see driver_intro.c.
 *
 * Linked through CODEGEN_SETUP_SOURCES in the root CMakeLists.txt. Not part of
 * the upstream driver-recomp project; re-apply after updating (see README.md). */

#include "driver_personal.h"

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>

#include "mod_plugins.h"
#include "cpu_state.h"
#include "gpu.h"
#include "host_osd.h"
#include "psx_rewind.h"
#include "../psxrecomp/runtime/src/png_write.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <io.h>
#define dp_mkdir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define dp_mkdir(p) mkdir((p), 0755)
#define VK_F5  0
#define VK_F10 0
#endif

extern uint8_t* g_psx_ram;
extern int present_shot_request(const char* path);
extern void gl_renderer_sync_cpu(void);
extern void vk_renderer_sync_cpu(void);
#ifndef PSX_NO_DEBUG_TOOLS
extern CPUState* debug_cpu_ptr;
#endif

static char s_app_dir[1024];
static uint32_t s_vblanks;

/* ---- shared helpers ---------------------------------------------------- */

/* <app>/ : the exe's folder, minus a trailing build-* folder. */
const char* dp_app_dir(void) {
    if (s_app_dir[0])
        return s_app_dir;
#if defined(_WIN32)
    GetModuleFileNameA(NULL, s_app_dir, sizeof(s_app_dir));
#else
    snprintf(s_app_dir, sizeof(s_app_dir), ".");
#endif
    char* slash = strrchr(s_app_dir, '\\');
    if (!slash) slash = strrchr(s_app_dir, '/');
    if (slash) *slash = '\0';
    slash = strrchr(s_app_dir, '\\');
    if (!slash) slash = strrchr(s_app_dir, '/');
    if (slash && strncmp(slash + 1, "build-", 6) == 0)
        *slash = '\0';
    return s_app_dir;
}

int dp_option_enabled(const char* feature, const char* option) {
    char v[16];
    if (!psx_mod_option_value(DP_PACKAGE_ID, feature, option, v, sizeof(v)))
        return 0;
    return strcmp(v, "true") == 0 || strcmp(v, "1") == 0;
}

/* ---- dev-mode ---------------------------------------------------------- */

static int s_dump_key_was_down;

static void dp_timestamp(char* out, size_t cap) {
    time_t t = time(NULL);
    struct tm tmv;
#if defined(_WIN32)
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    strftime(out, cap, "%Y%m%d-%H%M%S", &tmv);
}

static int write_file(const char* path, const void* data, size_t len) {
    FILE* f = fopen(path, "wb");
    if (!f) return 0;
    int ok = fwrite(data, 1, len, f) == len;
    return fclose(f) == 0 && ok;
}

static void copy_file(const char* from, const char* to) {
    FILE* in = fopen(from, "rb");
    if (!in) return;
    FILE* out = fopen(to, "wb");
    if (out) {
        char buf[8192];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
            fwrite(buf, 1, n, out);
        fclose(out);
    }
    fclose(in);
}

/* C459 (Infrastructure #164, latent-bug audit; runtime, default OFF until tested): the freeze watchdog's "-hang" /
 * "-hoststall" snapshot runs on the WATCHDOG thread; the renderer syncs below record / submit Vulkan work (ensure_cpu:
 * flush_cpu_upload / flush_tex_batch / flush_geometry) and clear the main thread's g_gr_fence_needed while the emulation
 * thread and the C225 worker keep drawing (Vulkan has no cross-thread locking; GL has no context on that thread) -> a
 * snapshot taken while the title bar is held >= 3 s or a guest hang could crash the game. CHI_C459=1: off the emulation
 * thread the image is read from the CPU VRAM copy without a renderer sync (a hang snapshot may show a slightly older frame). */
/* Default ON since C519 (#178, Strategy 18.11.): host-stall snapshot with C459 off crashed 4/5 (0xC0000005 in the renderer
 * sync on the watchdog thread), on 5/5 alive. CHI_C459=0 turns it off. */
static int c459_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C459"); v = !(e && *e == '0'); } return v; }
/* Native-resolution capture of the display area from VRAM (works headless). */
static void write_native_png(const char* path, int main_thread) {
    GpuDisplayInfo di;
    gpu_get_display_info(&di);
    if (di.disabled || di.width == 0 || di.height == 0) return;
    if (!di.depth24 && (main_thread || !c459_on())) {
        gl_renderer_sync_cpu();
        vk_renderer_sync_cpu();
    }
    uint32_t w = di.width > 640 ? 640 : di.width;
    uint32_t h = di.height > 512 ? 512 : di.height;
    uint8_t* rgb = (uint8_t*)malloc((size_t)w * h * 3);
    if (!rgb) return;
    for (uint32_t y = 0; y < h; y++)
        for (uint32_t x = 0; x < w; x++) {
            uint8_t* p = rgb + ((size_t)y * w + x) * 3;
            gpu_display_pixel_rgb(&di, x, y, &p[0], &p[1], &p[2]);
        }
    FILE* f = fopen(path, "wb");
    if (f) {
        png_write_rgb(f, rgb, w, h);
        fclose(f);
    }
    free(rgb);
}

static void write_regs_json(const char* path) {
    FILE* f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "{\n  \"vblanks_since_boot\": %u", s_vblanks);
#ifndef PSX_NO_DEBUG_TOOLS
    const CPUState* c = debug_cpu_ptr;
    if (c) {
        fprintf(f, ",\n  \"pc\": \"0x%08X\", \"hi\": \"0x%08X\", \"lo\": \"0x%08X\",\n"
                   "  \"sr\": \"0x%08X\", \"cause\": \"0x%08X\", \"epc\": \"0x%08X\",\n"
                   "  \"gpr\": [",
                c->pc, c->hi, c->lo, c->cop0[12], c->cop0[13], c->cop0[14]);
        for (int i = 0; i < 32; i++)
            fprintf(f, "%s\"0x%08X\"", i ? ", " : "", c->gpr[i]);
        fprintf(f, "],\n  \"badvaddr\": \"0x%08X\"", c->cop0[8]);
    }
#endif
    {   /* C68 (16.10.): the interrupted guest context. When a hang sits in the BIOS exception handler, the CPU registers
         * above are the handler's; the BIOS saved the game's registers in the current thread's TCB
         * (0x108 -> process control block -> TCB; +8 r0..r31, +0x88 EPC, +0x8C hi, +0x90 lo, +0x94 SR, +0x98 cause).
         * Also the 64 words at the guest's sp (locals of the faulting function, e.g. a model index). */
        uint32_t pcb = psx_mod_read_word(0x80000108u), tcb = pcb ? psx_mod_read_word(0x80000000u | (pcb & 0x1FFFFFu)) : 0;
        if (tcb) {
            uint32_t t = 0x80000000u | (tcb & 0x1FFFFFu), g[32];
            for (int i = 0; i < 32; i++) g[i] = psx_mod_read_word(t + 8u + 4u * (uint32_t)i);
            fprintf(f, ",\n  \"guest_tcb\": \"0x%08X\", \"guest_epc\": \"0x%08X\", \"guest_sr\": \"0x%08X\", "
                       "\"guest_cause\": \"0x%08X\",\n  \"guest_sp\": \"0x%08X\", \"guest_gp\": \"0x%08X\", \"guest_ra\": \"0x%08X\",\n"
                       "  \"guest_gpr\": [", t, psx_mod_read_word(t + 0x88u), psx_mod_read_word(t + 0x94u),
                    psx_mod_read_word(t + 0x98u), g[29], g[28], g[31]);
            for (int i = 0; i < 32; i++) fprintf(f, "%s\"0x%08X\"", i ? ", " : "", g[i]);
            fputs("],\n  \"guest_stack\": [", f);
            uint32_t sp = g[29];
            int ok = (sp >= 0x80000000u && sp < 0x80200000u - 0x100u) || (sp >= 0x1F800000u && sp < 0x1F800400u - 0x100u);
            for (int i = 0; ok && i < 64; i++) fprintf(f, "%s\"0x%08X\"", i ? ", " : "", psx_mod_read_word(sp + 4u * (uint32_t)i));
            fputs("]", f);
        }
    }
    fputs("\n}\n", f);
    fclose(f);
}

static char s_last_dump_dir[1200];   /* the newest snapshot dir (the watchdog renames a recovered "-hang" to "-stall") */
static void dev_dump(const char* tag, int main_thread) {
    char ts[32], dir[1200], path[1300];
    dp_timestamp(ts, sizeof(ts));
    snprintf(dir, sizeof(dir), "%s/dev", dp_app_dir());
    dp_mkdir(dir);
    snprintf(dir, sizeof(dir), "%s/dev/dumps", dp_app_dir());
    dp_mkdir(dir);
    snprintf(dir, sizeof(dir), "%s/dev/dumps/%s-v%u%s", dp_app_dir(), ts, s_vblanks, tag);
    dp_mkdir(dir);
    snprintf(s_last_dump_dir, sizeof(s_last_dump_dir), "%s", dir);

    /* C79 (23.10.): RAM and mod memory first, each write's result in dump.txt (a probe hang dump arrived without ram.bin /
     * mod.bin: a failed or skipped write must leave a trace) */
    int ok_ram, ok_sp, ok_mod = -1;
    snprintf(path, sizeof(path), "%s/ram.bin", dir);
    ok_ram = write_file(path, g_psx_ram, 2u * 1024u * 1024u);
    {
        enum { MOD_DUMP_BYTES = 0x90000u };
        uint8_t* mod = (uint8_t*)malloc(MOD_DUMP_BYTES);
        if (mod) {
            for (uint32_t i = 0; i < MOD_DUMP_BYTES; i += 4u) {
                uint32_t w = psx_mod_read_word(0x9F000000u + i);   /* cell objects (Chicago), carry, specials; model table: RAM 0x80115600 since S4a */
                memcpy(mod + i, &w, 4);
            }
            snprintf(path, sizeof(path), "%s/mod.bin", dir);
            ok_mod = write_file(path, mod, MOD_DUMP_BYTES);
            free(mod);
        }
    }
    uint8_t sp[1024];
    for (uint32_t i = 0; i < sizeof(sp); i++)
        sp[i] = psx_mod_read_byte(0x1F800000u + i);
    snprintf(path, sizeof(path), "%s/scratchpad.bin", dir);
    ok_sp = write_file(path, sp, sizeof(sp));
    snprintf(path, sizeof(path), "%s/dump.txt", dir);
    {
        FILE* df = fopen(path, "w");
        if (df) {
            fprintf(df, "tag %s vblanks %u\nram.bin %s\nmod.bin %s\nscratchpad.bin %s\n", tag, s_vblanks,
                    ok_ram ? "ok" : "FAILED", ok_mod < 0 ? "no memory" : (ok_mod ? "ok" : "FAILED"), ok_sp ? "ok" : "FAILED");
            fclose(df);
        }
    }
    fprintf(stdout, "driver.personal: dump %s: ram %s, mod %s\n", dir, ok_ram ? "ok" : "FAILED", ok_mod > 0 ? "ok" : "FAILED");

    snprintf(path, sizeof(path), "%s/regs.json", dir);
    write_regs_json(path);
    snprintf(path, sizeof(path), "%s/screen_native.png", dir);
    write_native_png(path, main_thread);
    /* What the player sees (filters/upscale); fulfilled on the next present. */
    snprintf(path, sizeof(path), "%s/screen.png", dir);
    if (main_thread)
        present_shot_request(path);

    /* The heartbeat lives in the working directory; check the build folder too. */
    char hb[1200];
    snprintf(path, sizeof(path), "%s/heartbeat.json", dir);
    copy_file("psx_freeze_heartbeat.json", path);
    snprintf(hb, sizeof(hb), "%s/build-release/psx_freeze_heartbeat.json", dp_app_dir());
    snprintf(path, sizeof(path), "%s/heartbeat_build.json", dir);
    copy_file(hb, path);

    fprintf(stdout, "driver.personal: dev dump written to %s\n", dir);
    fflush(stdout);
    if (main_thread)
        host_osd_push("DEV: snapshot saved (dev/dumps)", 2500);
}

/* runtime (local change, main.cpp): L3 + R3 held on any game controller */
int psx_host_controller_l3r3_held(void);

/* F9 (game window focused) or both stick buttons on a controller. */
static int dump_key_down(void) {
    if (psx_host_controller_l3r3_held())
        return 1;
#if defined(_WIN32)
    /* Only while one of our windows has focus. */
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (!fg) return 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid != GetCurrentProcessId()) return 0;
    return (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
#else
    return 0;
#endif
}

#if defined(_WIN32)
static DWORD WINAPI freeze_watchdog_thread(LPVOID arg);
#endif

/* Local runtime change (debug_server.c): in-process write guard, prints the
 * storing code to the log. Armed on what the Chicago freeze corrupts: the OT /
 * primitive-base fields of both draw buffer structs and libetc's interrupt
 * chain node (see chicago/NOTES.md). */
extern void psx_debug_add_write_guard(uint32_t lo, uint32_t hi);

/* C116 (user 27.10.): "Developer recording tools" (feature dev-tools, default on) owns the runtime's developer tools:
 * TCP debug server, recorders / rings, freeze heartbeat (psx_mod_request_dev_tools). Off = none of that background
 * work, and no F9 / dump.request snapshot (it needs the recorders). Developer Mode keeps its log, overlay and keys. */
/* C179 (user 01.11.): each option does exactly what it says. Developer recording tools = ALL recording: runtime tools above,
 * the session log, the freeze watchdog thread, the write guards, snapshots (F9 / L3 + R3, dev/dump.request) and the test
 * requests (dev/flip.request). Developer Mode = only the info panel + the car reset (dev_mode_vblank). Rewind = its own. */
static int s_dev_tools_on;
static void dev_session_log_start(void);
static void dev_tools_activate(void) {
    s_dev_tools_on = 1;
    psx_mod_request_dev_tools();
    dev_session_log_start();
}

/* C130 (user R65): "Rewind" is its own Mods setting (feature rewind, default on). The runtime applies the launcher's rewind
 * switch after mod activation, so the choice is applied on the first vblank by driver_personal_rewind_vblank() (called from
 * driver.chicago's always-on model-table vblank): feature on = rewind on, off = rewind off, whatever the launcher says. */
static int s_rewind_feature;
/* C224 (user 07.11.): the launcher's Settings rows Rewind / Rewind buffer / Rewind interval are gone; the buffer and the
 * interval are options of this Mods feature ('depth' 50 / 100 / 150 / 200, 'interval' 1 / 4 / 8 / 12 / 15 frames; the
 * Mods values, default 50 / 15, replace settings.toml's; an older manifest without the options = settings.toml as before).
 * PSX_REWIND_DEPTH / PSX_REWIND_INTERVAL (env) still win. */
static uint32_t s_rewind_depth, s_rewind_interval;
static uint32_t rewind_option(const char* id) {
    char v[16] = {0};
    if (!psx_mod_option_value(DP_PACKAGE_ID, "rewind", id, v, sizeof v)) return 0;
    return (uint32_t)strtoul(v, NULL, 10);
}
static void rewind_activate(void) {
    s_rewind_feature = 1;
    s_rewind_depth = rewind_option("depth");
    s_rewind_interval = rewind_option("interval");
}
/* C778 (user 03.12., CHI_C778=1, default OFF): rewind depth by PC memory when the player has not chosen one in Mods
 * (no depth value in the Mods state) and PSX_REWIND_DEPTH is unset: more than 8 GB installed RAM = 50 snapshots (as
 * today), 8 GB or less = 20 (~3.5 MB each, about 100 MB less). A depth the player chose is never changed.
 * CHI_C778_RAM_MB=N pretends N MB installed (tests). Host-only (M8: rewind is a host feature). */
static uint32_t c778_auto_depth(void) {
    const char* e = getenv("CHI_C778");
    if (!(e && e[0] == '1') || getenv("PSX_REWIND_DEPTH")) return 0;
    if (psx_mod_option_is_set(DP_PACKAGE_ID, "rewind", "depth")) return 0;
    unsigned long long mb = 0;
    const char* t = getenv("CHI_C778_RAM_MB");
    if (t && t[0]) mb = strtoull(t, NULL, 10);
#if defined(_WIN32)
    if (!mb) { ULONGLONG kb = 0; if (GetPhysicallyInstalledSystemMemory(&kb)) mb = kb / 1024; }
    if (!mb) { MEMORYSTATUSEX ms; ms.dwLength = sizeof ms;   /* reported total is a little under the installed size */
               if (GlobalMemoryStatusEx(&ms)) mb = ms.ullTotalPhys / (1024 * 1024) + 512; }
#endif
    if (!mb) return 0;
    uint32_t d = mb > 8192 ? 50u : 20u;
    fprintf(stdout, "driver.personal: C778 rewind depth %u (installed RAM %llu MB, no depth chosen)\n", (unsigned)d, mb);
    return d;
}

void driver_personal_rewind_vblank(void) {
    static int done;
    if (done) return;
    done = 1;
    uint32_t c778 = s_rewind_feature ? c778_auto_depth() : 0;
    if (c778) {
        psx_rewind_apply_enabled(0);
        psx_rewind_set_depth_exact(c778);
        if (s_rewind_interval && !getenv("PSX_REWIND_INTERVAL")) psx_rewind_set_interval(s_rewind_interval);
        s_rewind_depth = c778;
    } else if (s_rewind_feature && (s_rewind_depth || s_rewind_interval)) {
        psx_rewind_apply_enabled(0);                  /* free a ring the launcher's values may have sized */
        if (s_rewind_depth && !getenv("PSX_REWIND_DEPTH")) psx_rewind_set_depth(s_rewind_depth);
        if (s_rewind_interval && !getenv("PSX_REWIND_INTERVAL")) psx_rewind_set_interval(s_rewind_interval);
    }
    psx_rewind_apply_enabled(s_rewind_feature);   /* C179: configure or free the ring */
    fprintf(stdout, "driver.personal: rewind %s (Mods setting, depth %u, interval %u)\n", s_rewind_feature ? "on" : "off",
            (unsigned)s_rewind_depth, (unsigned)s_rewind_interval);
}

/* C224 (user 07.11.): Skip Intro starts straight at the loading screen. The guest part is the manifest's guarded exe
 * patches (PS1-native); this plugin adds the host part: the PlayStation BIOS start-up logo is skipped too (the runtime's
 * HLE boot-skip, as settings.toml fast_boot = true). Host-only (M8: a real PS1 always shows the BIOS logo). */
static void skip_intro_activate(void) {
    psx_mod_request_boot_skip();
    fprintf(stdout, "driver.personal: skip intro (BIOS logo skipped)\n");
}

static int s_dev_mode_on;
static void dev_mode_activate(void) { s_dev_mode_on = 1; }
static void dev_session_log_start(void) {
    char ts[32], path[1300];
    dp_timestamp(ts, sizeof(ts));
    snprintf(path, sizeof(path), "%s/dev", dp_app_dir());
    dp_mkdir(path);
    snprintf(path, sizeof(path), "%s/dev/logs", dp_app_dir());
    dp_mkdir(path);
    snprintf(path, sizeof(path), "%s/dev/logs/driver-%s.log", dp_app_dir(), ts);
    /* Unbuffered: the tail of the log must survive a crash. */
    if (freopen(path, "a", stdout))
        setvbuf(stdout, NULL, _IONBF, 0);
#if defined(_WIN32)
    _dup2(_fileno(stdout), _fileno(stderr));
#endif
    setvbuf(stderr, NULL, _IONBF, 0);
    fprintf(stdout, "driver.personal: developer recording tools on, log %s\n", path);
    fprintf(stdout, "driver.personal: F9 or L3+R3 (controller) = snapshot; TCP debug server on 127.0.0.1:4370 (if built in)\n");
#if defined(_WIN32)
    CreateThread(NULL, 0, freeze_watchdog_thread, NULL, 0, NULL);
#endif
    psx_debug_add_write_guard(0x800BDFA8u, 0x800BDFB0u);
    psx_debug_add_write_guard(0x800BE028u, 0x800BE030u);
    psx_debug_add_write_guard(0x800CFFCCu, 0x800CFFDCu);
}

/* <app>/dev/dump.request (any content) asks for a snapshot from outside the
 * game, e.g. while someone else is watching the log. Polled twice a second. */
static int dump_requested(void) {
    if (s_vblanks % 30u != 0u)
        return 0;
    char path[1200];
    snprintf(path, sizeof(path), "%s/dev/dump.request", dp_app_dir());
    if (remove(path) != 0)
        return 0;
    fprintf(stdout, "driver.personal: snapshot requested via dev/dump.request\n");
    return 1;
}

/* Freeze watchdog: libetc counts VBlank interrupts in the global VSync(-1)
 * returns (0x80095250). It keeps counting in menus, pauses and loading, and
 * stops when the game no longer handles interrupts (the Chicago freezes and
 * crashes). A background thread checks it twice a second, independent of the
 * emulation loop, and writes one "-hang" snapshot (no screen.png) once it has
 * been stuck for WATCHDOG_MS after having counted; it re-arms when it moves. */
#define VSYNC_COUNTER    0x80095250u
#define WATCHDOG_MS      3000u
#define WATCHDOG_POLL_MS 500u

#if defined(_WIN32)
/* C412 (#140, user probe 50 14.11. 02:08): the counter also stops when the HOST stops running the guest: the emulation
 * thread blocked in Windows (~5 s in PeekMessage while the game sat in the pause menu) or the runtime shutting down. Then
 * the guest's cycle counter stands still too, unlike a guest hang (a guest loop keeps burning cycles). With the switch on
 * such a snapshot is tagged '-hoststall' (the runner notes it like '-stall' instead of failing), and nothing is written
 * once the process is exiting (atexit). CHI_C412_WD: 1 on, 0 off; default ON since the #140 test (=0 off). */
#define C412_WD_DEFAULT 1
static volatile int s_c412_exiting;
static void c412_wd_atexit(void) { s_c412_exiting = 1; }
static int c412_wd_on(void) {
    static int v = -1;
    if (v < 0) {
        const char* e = getenv("CHI_C412_WD");
        v = (e && *e) ? (*e != '0') : C412_WD_DEFAULT;
    }
    return v;
}
extern uint64_t psx_get_cycle_count(void);

/* C703 (Infrastructure #256, 27.11.): every story FMV left one recovered '-stall' snapshot (Q42): Driver 1's PlayMovie
 * loads NFMV\NFMV.EXE (with its PS-X EXE header) at 0x800FF800, which runs its own libetc, so the game's VSync counter
 * 0x80095250 stands still for the whole movie. With the switch on, while NFMV is resident (header + main's first two words
 * 0x80100B14 'addiu sp, sp, -0x50; sw s1, 0x3C(sp)') its frame counter 0x801268BC counts as progress too: a movie that
 * plays is no stall; a movie (or a game with a stale NFMV image) that stops still is. Host-only (M8: n/a, PC watchdog).
 * CHI_C703_WD=1 on; default OFF. */
static int c703_wd_on(void) {
    static int v = -1;
    if (v < 0) {
        const char* e = getenv("CHI_C703_WD");
        v = (e && *e == '1');
    }
    return v;
}
static uint32_t c703_nfmv_frames(void) {
    uint32_t w[4];
    memcpy(&w[0], g_psx_ram + 0xFF800u, 4);
    memcpy(&w[1], g_psx_ram + 0xFF804u, 4);
    memcpy(&w[2], g_psx_ram + 0x100B14u, 4);
    memcpy(&w[3], g_psx_ram + 0x100B18u, 4);
    if (w[0] != 0x582D5350u || w[1] != 0x45584520u || w[2] != 0x27BDFFB0u || w[3] != 0xAFB1003Cu)
        return 0;                                        /* "PS-X EXE" + NFMV main: not resident */
    memcpy(&w[0], g_psx_ram + 0x1268BCu, 4);
    return w[0];
}

/* C752 (Infrastructure #275, 29.11., user probe 67 snapshots 20261129-153326 (Driver 2 M1's intro, FMV batch 1 2) and 154344 (batch
 * 5 after M4): '-hang' -> '-stall' dumps in Driver 2's story FMVs. The U2 C355 batch runs DRIVER 2's FMV.EXE at 0x800FF800 (header
 * pc0 0x801274E4, t_addr 0x80100000, size 0x2A000), not Driver 1's NFMV, so C703's NFMV counter never matched and the game's VSync
 * counter stands still for the whole batch (runner c752_fmv: dump in a plain batch, no rewind involved). FMV.EXE's own counters
 * (same run, 4 s of RAM): 0x801299F8 / 0x80129C0C count the movie's frames (29.8 / s), 0x801299DC its vblanks (60 / s).
 * CHI_C752=1 (runtime, default OFF): while that FMV.EXE is resident its two frame counters count as progress (C703's rule: a movie
 * that plays is no stall; one that stops still is). Host-only (M8: n/a, PC watchdog). */
static int c752_wd_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C752"); v = (e && *e == '1'); }
    return v;
}
static uint32_t c752_d2fmv_frames(void) {
    uint32_t w[4];
    memcpy(&w[0], g_psx_ram + 0xFF800u, 4);
    memcpy(&w[1], g_psx_ram + 0xFF810u, 4);
    memcpy(&w[2], g_psx_ram + 0xFF818u, 4);
    memcpy(&w[3], g_psx_ram + 0xFF81Cu, 4);
    if (w[0] != 0x582D5350u || w[1] != 0x801274E4u || w[2] != 0x80100000u || w[3] != 0x0002A000u)
        return 0;                                        /* "PS-X" + Driver 2's FMV.EXE header: not resident */
    memcpy(&w[0], g_psx_ram + 0x1299F8u, 4);
    memcpy(&w[1], g_psx_ram + 0x129C0Cu, 4);
    return w[0] ^ (w[1] << 16);
}

static DWORD WINAPI freeze_watchdog_thread(LPVOID arg) {
    (void)arg;
    uint32_t last = 0, still_ms = 0, moves = 0, host_still_ms = 0;   /* C412: guest cycles frozen for host_still_ms */
    uint64_t cyc_prev = 0;
    int fired = 0;
    if (c412_wd_on()) atexit(c412_wd_atexit);
    for (;;) {
        Sleep(WATCHDOG_POLL_MS);
        if (!g_psx_ram || !psx_mod_game_started())
            continue;
        if (s_c412_exiting)            /* C412: the process is exiting: no snapshot of the teardown */
            continue;
        if (psx_rewind_is_open()) {   /* rewind browser pauses the game */
            still_ms = 0;
            continue;
        }
        uint32_t cur;
        memcpy(&cur, g_psx_ram + (VSYNC_COUNTER & 0x1FFFFFu), 4);
        if (c703_wd_on())
            cur ^= c703_nfmv_frames() * 2654435761u;   /* C703: a playing FMV counts as a moving game */
        if (c752_wd_on())
            cur ^= c752_d2fmv_frames() * 40503u;       /* C752 (#275): Driver 2's FMV.EXE (U2 story batches) too */
        uint64_t cyc = psx_get_cycle_count();
        host_still_ms = (cyc == cyc_prev) ? host_still_ms + WATCHDOG_POLL_MS : 0;
        cyc_prev = cyc;
        if (cur != last) {
            last = cur;
            still_ms = 0;
            if (moves < 1000u) moves++;
            if (fired) {
                /* Q42 (23.10.): the counter also stands still while an FMV plays (Undercover's intro): a snapshot whose
                 * game recovered is a stall, not a hang -> "-hang" becomes "-stall" (real hangs keep "-hang") */
                char stall[1200];
                size_t n = strlen(s_last_dump_dir);
                if (n > 5 && strcmp(s_last_dump_dir + n - 5, "-hang") == 0 && n + 1 < sizeof(stall)) {
                    snprintf(stall, sizeof(stall), "%.*s-stall", (int)(n - 5), s_last_dump_dir);
                    if (MoveFileA(s_last_dump_dir, stall))
                        snprintf(s_last_dump_dir, sizeof(s_last_dump_dir), "%s", stall);
                }
                fprintf(stdout, "driver.personal: game VBlank counter moving again (snapshot kept as %s)\n", s_last_dump_dir);
                fired = 0;
            }
            continue;
        }
        if (moves < 4u || fired || (still_ms += WATCHDOG_POLL_MS) < WATCHDOG_MS)
            continue;
        fired = 1;
        moves = 0;
        if (c412_wd_on() && host_still_ms + WATCHDOG_POLL_MS >= WATCHDOG_MS) {
            /* C412: the guest's cycle counter stood still as well: the host is not running the emulation (blocked in
             * an OS call / suspended / shutting down), not a guest hang */
            fprintf(stdout, "driver.personal: game VBlank counter stuck for %u ms and the emulation thread ran no guest "
                    "cycles for %u ms (host stall, not a game hang), writing a snapshot\n", WATCHDOG_MS, host_still_ms);
            dev_dump("-hoststall", 0);
            continue;
        }
        fprintf(stdout, "driver.personal: game VBlank counter stuck for %u ms, writing a snapshot\n", WATCHDOG_MS);
        dev_dump("-hang", 0);
    }
    return 0;
}
#endif

/* ---- dev overlay + car flip ------------------------------------------- */

#define DRAWBUF_CUR   0x80097530u  /* -> current draw buffer; swaps once per game frame */
#define CUR_AREA      0x800972C0u
#define CUR_REGION    0x8009732Cu
#define AREA_LOADING  0x800969E8u
/* Player car (same layout as Driver 2's hd.where + RigidBodyState). */
#define PLAYER_MAT    0x8009B0A8u  /* 3x3 rotation, s16, 4096 = 1 */
#define PLAYER_POS    0x8009B0BCu  /* x, y, z (y up; street level = 0, car centre ~164) */
#define PLAYER_FPOS   0x8009B0C8u  /* rigid body position << 4 */
#define PLAYER_QUAT   0x8009B0D4u  /* orientation x, y, z, w (4096 = 1) */
#define PLAYER_LINVEL 0x8009B0E4u
#define PLAYER_ANGVEL 0x8009B0F0u
/* 0x80023428: while m[1][1] < 100 this counts game frames; at 181 the car's
 * damage (0x8009B220) is set to max + 100 = wrecked (game over). Upright
 * resets it to 0. */
#define UPSIDE_FRAMES 0x80096920u
#define UPSIDE_WRECK  181
/* Damage: six zone values (int, clamped to 0xFFF) at car+0x114 and the total
 * (u16, HUD bar; wrecked when >= max at 0x80096E7C) at car+0x17C. The game's
 * damage routine 0x8003FB98 adds to both; the Invincibility cheat path
 * 0x80025AC0 zeroes both every frame (= undamaged car), so a repair is the
 * same writes. */
#define PLAYER_ZONEDMG 0x8009B1B8u  /* car 0x8009B0A4 + 0x114, 6 words */
#define PLAYER_DAMAGE  0x8009B220u  /* car + 0x17C, u16 */
#define FLIP_LIFT     150          /* drop the car onto its wheels from this high */
#define FLIP_HOLD     3            /* vblanks the upright state is re-applied */
/* Chicago port: Driver 1 -> Driver 2 coordinates (chicago/worldscale.py). */
#define D2_SCALE      1.32
#define D2_OFFSET_X   157724
#define D2_OFFSET_Z   (-87099)

static int s_overlay_on = 1, s_overlay_key_was_down;
static int s_flip_key_was_down, s_flip_hold;
static int32_t s_flip_state[10];   /* fpos[3], quat[4], pos[3] */
static uint32_t s_fps_last_buf, s_fps_frames, s_fps_vblanks, s_fps, s_emu_pct;
/* FPS stats for test tools (C40, 13.10.): the overlay's own numbers in mod memory, so testers
 * read what the user sees. 8 words, allocated on the first frame (after the plugins' fixed
 * blocks: 0x9F082310 with the Chicago slot on; the address is logged): +0 magic "FPS1",
 * +4 FPS and +8 EMU % (the overlay's, updated once a second), +12 frames drawn and +16 VBlanks
 * since boot (running sums), +20 one-second updates so far. */
#define FPS_STATS_MAGIC 0x31535046u
static uint32_t s_stats_addr, s_tot_frames, s_tot_vblanks, s_stats_updates;
/* Stall ring for test tools (C45, 13.10.), right after the FPS block (+0x20 = 0x9F082330):
 * +0 magic "STL1", +4 stalls (in game: >= STALL_VBLANKS VBlanks between two game frames),
 * +8 longest gap (VBlanks), +12 stalls recorded (ring slot = (n - 1) % 8), +16 ring of 8 x 32 B:
 * gap, player x, z (when the frame came), area before, area after, region before, region after,
 * flags (1 = area loading flag 0x800969E8 set during the gap, 2 = spool sectors left 0x800971F8
 * > 0 during the gap, 4 = a spool / CD read was active at the gap's start). */
#define STALL_MAGIC     0x314C5453u
#define STALL_VBLANKS   6u
#define STALL_RING      8u
/* Plane-selection record for test tools (C17 deck snap, 14.10.), after the stall ring (+0x130 = 0x9F082440):
 * written by driver_chicago.c every VBlank via driver_personal_sel_debug: +0 magic "SEL1", +4 VBlank count,
 * then the 6 words the caller passes (see driver_chicago.c surface_select_vblank). */
#define SEL_MAGIC       0x314C4553u
#define SEL_OFFSET      (0x20u + 16u + 32u * STALL_RING)
#define STATS_BYTES     (SEL_OFFSET + 32u)
#define AREA_WORD       0x800972C0u
#define REGION_WORD     0x8009732Cu
#define LOADING_FLAG    0x800969E8u
#define SPOOL_LEFT      0x800971F8u
static uint32_t s_gap, s_gap_flags, s_last_area, s_last_region, s_stalls, s_longest;
static uint64_t s_fps_t0;

/* runtime (local change, main.cpp): L3 + face button (3 = Triangle) */
int psx_host_controller_l3_combo_held(int face);

static uint64_t now_ms(void) {
#if defined(_WIN32)
    return GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
#endif
}

/* Key held while one of our windows has focus. */
static int key_down(int vk) {
#if defined(_WIN32)
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (!fg) return 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid != GetCurrentProcessId()) return 0;
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
#else
    (void)vk;
    return 0;
#endif
}

static int32_t rd32(uint32_t a) { return (int32_t)psx_mod_read_word(a); }
static int16_t rd16(uint32_t a) { return (int16_t)psx_mod_read_half(a); }

/* <app>/dev/<name> (any content) triggers an action; polled twice a second. */
static int file_requested(const char* name) {
    if (s_vblanks % 30u != 0u)
        return 0;
    char path[1200];
    snprintf(path, sizeof(path), "%s/dev/%s", dp_app_dir(), name);
    if (remove(path) != 0)
        return 0;
    fprintf(stdout, "driver.personal: dev/%s found\n", name);
    return 1;
}

/* Reset all damage (zones + total), like the Invincibility cheat does. */
static void repair_car(void) {
    for (uint32_t i = 0; i < 6; i++)
        psx_mod_write_word(PLAYER_ZONEDMG + 4u * i, 0);
    psx_mod_write_half(PLAYER_DAMAGE, 0);
}

static void flip_apply(void) {
    const int32_t* st = s_flip_state;
    for (uint32_t i = 0; i < 3; i++) {
        psx_mod_write_word(PLAYER_FPOS + 4u * i, (uint32_t)st[i]);
        psx_mod_write_word(PLAYER_POS + 4u * i, (uint32_t)st[7 + i]);
        psx_mod_write_word(PLAYER_LINVEL + 4u * i, 0);
        psx_mod_write_word(PLAYER_ANGVEL + 4u * i, 0);
    }
    for (uint32_t i = 0; i < 4; i++)
        psx_mod_write_word(PLAYER_QUAT + 4u * i, (uint32_t)st[3 + i]);
    psx_mod_write_word(UPSIDE_FRAMES, 0);
    repair_car();
    /* Rotation matrix for the same yaw; the game rebuilds it from the
     * quaternion anyway, this only avoids one frame drawn upside down. */
    int32_t s = st[4], c = st[6];   /* sin/cos of half the heading */
    int16_t sn = (int16_t)((2 * s * c) >> 12), cs = (int16_t)((c * c - s * s) >> 12);
    const int16_t m[9] = { cs, 0, sn,  0, 4096, 0,  (int16_t)-sn, 0, cs };
    for (uint32_t i = 0; i < 9; i++)
        psx_mod_write_half(PLAYER_MAT + 2u * i, (uint16_t)m[i]);
}

/* Upright with the current heading, still, slightly above where it is. */
static void flip_car(void) {
    double qn = 0;
    for (uint32_t i = 0; i < 4; i++) {
        double q = rd32(PLAYER_QUAT + 4u * i);
        qn += q * q;
    }
    if (!psx_mod_game_started() || qn < 3000.0 * 3000.0 || qn > 5000.0 * 5000.0) {
        host_osd_push("DEV: no car to flip", 1500);
        return;
    }
    /* Heading as Driver 2 derives it: ratan2(m[0][2], m[2][2]). */
    double h = atan2((double)rd16(PLAYER_MAT + 4u), (double)rd16(PLAYER_MAT + 16u));
    int32_t* st = s_flip_state;
    for (uint32_t i = 0; i < 3; i++) {
        st[i] = rd32(PLAYER_FPOS + 4u * i);
        st[7 + i] = rd32(PLAYER_POS + 4u * i);
    }
    st[1] += FLIP_LIFT * 16;
    st[8] += FLIP_LIFT;
    st[3] = 0;
    st[4] = (int32_t)lround(sin(h / 2) * 4096.0);
    st[5] = 0;
    st[6] = (int32_t)lround(cos(h / 2) * 4096.0);
    s_flip_hold = FLIP_HOLD;
    fprintf(stdout, "driver.personal: car flipped upright + repaired at %d,%d,%d (m11 was %d, damage was %d)\n",
            st[7], st[8], st[9], rd16(PLAYER_MAT + 8u), (int)psx_mod_read_half(PLAYER_DAMAGE));
    host_osd_push("DEV: car flipped upright + repaired", 1500);
}

void driver_personal_sel_debug(const uint32_t w[6]) {
    if (!s_stats_addr)
        return;
    psx_mod_write_word(s_stats_addr + SEL_OFFSET, SEL_MAGIC);
    psx_mod_write_word(s_stats_addr + SEL_OFFSET + 4u, s_tot_vblanks);
    for (uint32_t i = 0; i < 6u; i++) psx_mod_write_word(s_stats_addr + SEL_OFFSET + 8u + 4u * i, w[i]);
}

/* C115: the overlay's emulation speed (VBlanks per wall second vs 59.94, updated once a second; 0 before the first
 * second) and how many one-second updates there were, for the overclock governor (driver_gameplay.c). */
uint32_t driver_personal_emu_pct(uint32_t* updates) {
    if (updates) *updates = s_stats_updates;
    return s_emu_pct;
}

void driver_personal_fps_tick(int caller) {
    static int owner = -1;
    if (owner < 0) owner = caller;
    if (caller != owner) return;
    uint32_t buf = psx_mod_read_word(DRAWBUF_CUR);
    int in_game = psx_mod_game_started();
    uint32_t loading = psx_mod_read_word(LOADING_FLAG), left = psx_mod_read_word(SPOOL_LEFT);
    if (buf != s_fps_last_buf) {
        s_fps_last_buf = buf;
        s_fps_frames++;
        s_tot_frames++;
        uint32_t area = psx_mod_read_word(AREA_WORD), region = psx_mod_read_word(REGION_WORD);
        if (in_game && s_gap >= STALL_VBLANKS && s_stats_addr && s_last_region != 0u) {   /* not boot / level load */
            uint32_t slot = s_stats_addr + 0x20u + 16u + 32u * (s_stalls % STALL_RING);
            const uint32_t rec[8] = { s_gap, psx_mod_read_word(PLAYER_POS), psx_mod_read_word(PLAYER_POS + 8u),
                                      s_last_area, area, s_last_region, region, s_gap_flags };
            for (int i = 0; i < 8; i++) psx_mod_write_word(slot + 4u * (uint32_t)i, rec[i]);
            s_stalls++;
            if (s_gap > s_longest) s_longest = s_gap;
        }
        s_gap = 0;
        s_gap_flags = (loading || (int32_t)left > 0) ? 4u : 0u;
        s_last_area = area;
        s_last_region = region;
    } else {
        s_gap++;
        if (loading) s_gap_flags |= 1u;
        if ((int32_t)left > 0) s_gap_flags |= 2u;
    }
    s_fps_vblanks++;
    s_tot_vblanks++;
    uint64_t t = now_ms();
    if (!s_fps_t0) s_fps_t0 = t;
    if (t - s_fps_t0 >= 1000u) {
        double sec = (double)(t - s_fps_t0) / 1000.0;
        s_fps = (uint32_t)(s_fps_frames / sec + 0.5);
        s_emu_pct = (uint32_t)(s_fps_vblanks / sec / 59.94 * 100.0 + 0.5);
        s_fps_frames = s_fps_vblanks = 0;
        s_fps_t0 = t;
        s_stats_updates++;
    }
    if (!s_stats_addr) {
        s_stats_addr = psx_mod_alloc_guest_memory(STATS_BYTES, 16u);
        fprintf(stdout, "driver.personal: FPS stats at 0x%08X\n", (unsigned)s_stats_addr);
    }
    if (s_stats_addr) {
        const uint32_t w[6] = { FPS_STATS_MAGIC, s_fps, s_emu_pct, s_tot_frames, s_tot_vblanks, s_stats_updates };
        for (int i = 0; i < 6; i++) psx_mod_write_word(s_stats_addr + 4u * (uint32_t)i, w[i]);
        const uint32_t h[4] = { STALL_MAGIC, s_stalls, s_longest, s_stalls };
        for (int i = 0; i < 4; i++) psx_mod_write_word(s_stats_addr + 0x20u + 4u * (uint32_t)i, h[i]);
    }
}

static void overlay_update(void) {
    driver_personal_fps_tick(0);
    if (!s_overlay_on)
        return;
    char text[256];
    int n = snprintf(text, sizeof(text), "FPS %u  EMU %u%%", s_fps, s_emu_pct);
    if (psx_mod_game_started()) {
        int32_t x = rd32(PLAYER_POS), y = rd32(PLAYER_POS + 4u), z = rd32(PLAYER_POS + 8u);
        int dir = (int)lround(atan2((double)rd16(PLAYER_MAT + 4u),
                                    (double)rd16(PLAYER_MAT + 16u)) * 180.0 / 3.14159265358979);
        if (dir < 0) dir += 360;
        char flipped[48] = "";
        int32_t upside = rd32(UPSIDE_FRAMES);
        if (upside > 0 && upside < UPSIDE_WRECK)
            snprintf(flipped, sizeof(flipped), "\nFLIPPED - wreck in %.1fs (L3+TRI/F5)",
                     (UPSIDE_WRECK - upside) / (double)(s_fps ? s_fps : 30));
        snprintf(text + n, sizeof(text) - (size_t)n,
                 "%s\nX %d  Y %d  Z %d\nD2 %d,%d  HDG %d\nAREA %d  REG %d%s",
                 rd32(AREA_LOADING) ? "  LOADING" : "",
                 x, y, z,
                 (int)lround((x - D2_OFFSET_X) / D2_SCALE),
                 (int)lround((z - D2_OFFSET_Z) / D2_SCALE),
                 dir, rd32(CUR_AREA), rd32(CUR_REGION), flipped);
    }
    host_osd_set_panel(text);
}

/* C179: snapshots and the test request files belong to Developer recording tools (works without Developer Mode) */
static void dev_tools_vblank(void) {
    if (!s_dev_tools_on) return;
    s_vblanks++;
    int down = dump_key_down();
    if ((down && !s_dump_key_was_down) || dump_requested())
        dev_dump("", 1);
    s_dump_key_was_down = down;
    if (file_requested("flip.request"))
        flip_car();
    if (!s_dev_mode_on && s_flip_hold > 0) {           /* the reset's hold frames without Developer Mode's vblank */
        s_flip_hold--;
        flip_apply();
    }
}

static void dev_mode_vblank(void) {
    if (!s_dev_mode_on) return;
    int down = key_down(VK_F10);
    if (down && !s_overlay_key_was_down) {
        s_overlay_on = !s_overlay_on;
        if (!s_overlay_on)
            host_osd_set_panel(NULL);
    }
    s_overlay_key_was_down = down;

    down = psx_host_controller_l3_combo_held(3) || key_down(VK_F5);
    if (down && !s_flip_key_was_down)
        flip_car();
    s_flip_key_was_down = down;
    if (s_flip_hold > 0) {
        s_flip_hold--;
        flip_apply();
    }
    overlay_update();
}

/* C820 (Infrastructure #338, 06.12.; always on): the plugins open their package assets ("mods/packages/driver.chicago/..."),
 * game.toml, settings.toml and their small save files (driver2_story.sav dir, oc_host_*.txt) relative to the WORKING folder,
 * while the runtime finds mods/ next to the exe. Started from another working folder (a shortcut's 'Start in', a third-party
 * launcher) every Driver 2 asset was 'missing' and the saves were looked for in the wrong folder. Now, before main: when the
 * working folder has no driver.chicago package but the exe's folder has one, the working folder becomes the exe's folder.
 * Every start that works today (bats, shortcuts, test copies: the working folder holds the package) is left alone.
 * Host-only (M8: a PS1 build reads its data from the disc). */
static void dp_c820_anchor_cwd(void) {
#if defined(_WIN32)
    static const wchar_t rel[] = L"mods\\packages\\driver.chicago\\0.1.0\\assets";
    if (GetFileAttributesW(rel) != INVALID_FILE_ATTRIBUTES) return;
    wchar_t exe[4096], cand[4200];
    DWORD n = GetModuleFileNameW(NULL, exe, 4096);
    if (!n || n >= 4096) return;
    wchar_t* s = wcsrchr(exe, L'\\');
    if (!s) return;
    *s = 0;
    _snwprintf(cand, 4200, L"%ls\\%ls", exe, rel);
    cand[4199] = 0;
    DWORD a = GetFileAttributesW(cand);
    if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) return;
    if (SetCurrentDirectoryW(exe))
        fprintf(stdout, "driver.personal: C820 working folder had no driver.chicago package: now the exe's folder\n"), fflush(stdout);
#endif
}

PSX_MOD_CONSTRUCTOR(driver_personal_register) {
    dp_c820_anchor_cwd();   /* C820 (#338) */
    psx_mod_register_activation_plugin("driver.dev-tools", dev_tools_activate);
    psx_mod_register_activation_plugin("driver.rewind", rewind_activate);
    psx_mod_register_activation_plugin("driver.skip-intro", skip_intro_activate);   /* C224 */
    psx_mod_register_activation_plugin("driver.dev-mode", dev_mode_activate);
    psx_mod_register_vblank_plugin("driver.dev-mode", dev_mode_vblank);
    psx_mod_register_vblank_plugin("driver.dev-tools", dev_tools_vblank);   /* C179 */
}

#include "chicago/c391/c391_prefetch.c"   /* C391 (#148): package prefetch off the emulation thread (CHI_C391_PREFETCH, default off) */
#include "chicago/c840/c840_gate.c"       /* C840 (#357): cold-function table of the C781 hook gate (PSX_C840_GATE, default off) */
#include "chicago/c872/c872_hostio.c"     /* C872 (#360): small game-folder rewrites off the window thread (CHI_C872, default off) */

/* launcher_c653.h - C653 (driver_personal #219, 24.11.): opt-in host hook for the Driver-themed first-run wizard +
 * main screen (recomp-ui launcher_c653.inl / launcher_c653_core.cpp).
 *
 * Additive and inert: nothing changes unless a host calls recomp_launcher_c653_configure() with enabled = 1 before
 * recomp_launcher_run_window(). Driver Recompiled's main.cpp does that unless CHI_C653=0 (the old launcher, fallback);
 * default ON since C661 (25.11.). */
#ifndef RECOMP_LAUNCHER_C653_H
#define RECOMP_LAUNCHER_C653_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RecompLauncherC653Config {
    int         enabled;        /* 1 = the C653 UI replaces the launcher's dashboard for this session */
    const char* game_toml;      /* absolute path of the game.toml the runtime read ([game] discs = the disc roster) */
    const char* exe_dir;        /* the running exe's folder (package check, prelaunch --build-dir) */
    const char* project_root;   /* where the prelaunch command runs (game.toml [game] prelaunch cwd) */
    const char* prelaunch;      /* game.toml [game] prelaunch ("" = none: the city package ships prebuilt) */
    int         require_discs;  /* game.toml [game] require_discs (0 = only the Driver 1 disc is required) */
    int         fresh;          /* test / review aid CHI_C653_FRESH=1: start as a fresh install (configured discs hidden) */
    int         safe;           /* bisect aid CHI_C653_SAFE=1: old 1100x880 window, no canvas scaling, fonts at 1x */
    int         c661;           /* C661: grouped plain-language Settings + Mods pages (CHI_C661=0 = the old pages) */
    int         diag;           /* CHI_C653_DIAG=1: back / front buffer dumps at 0/1/3/10 s + window facts -> c653_diag.log */
    const char* install_root;   /* C670 (#232): the launcher SHELL of an installed / portable Driver 1 Pro (no game code):
                                   ROOT with tools/ + driver_personal/install. Adds the Tools step; Prepare builds the game
                                   (backend.py prepare) and PLAY starts ROOT/game's game exe. NULL / "" = off. */
    int         autoplay;       /* C670: CHI_C653_AUTOPLAY=1 (set by the shell for its child): press PLAY once ready */
} RecompLauncherC653Config;

/* Copies every string; call before recomp_launcher_run_window(). */
void recomp_launcher_c653_configure(const RecompLauncherC653Config* cfg);
/* 1 while a host enabled the C653 UI. */
int  recomp_launcher_c653_active(void);
/* 1 when the wizard rewrote game.toml's disc roster during the last launcher session (the host re-reads it). */
int  recomp_launcher_c653_roster_written(void);
/* 1 when the host asked for the bisect mode (old window size, no canvas scaling). */
int  recomp_launcher_c653_safe(void);

#ifdef __cplusplus
}
#endif
#endif

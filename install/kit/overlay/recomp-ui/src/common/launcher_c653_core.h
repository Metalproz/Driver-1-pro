// launcher_c653_core.h - C653 (driver_personal #219): non-UI part of the Driver-themed wizard: config, disc-image
// identification (ISO volume id + boot exe MD5, exactly as driver_personal/chicago/inputs.py identify()), the game.toml
// disc roster (read / write, same rules as inputs.write_roster), the city-preparation runner (the game.toml prelaunch
// command, hidden, with progress) and the drag & drop queue. Inert unless the host enabled C653.
#pragma once
#include <string>

namespace c653 {

enum { kSlots = 6 };   // 0 Driver 1, 1 Driver 2 disc 1, 2 Driver 2 disc 2, 3 optional bonus disc (C173 Euro Demo 43),
                       // 4 / 5 optional C702 beta discs (Driver beta V4.11, Euro Demo 44)

struct Cfg {
    bool        enabled = false;
    std::string game_toml, exe_dir, project_root, prelaunch;
    int         require_discs = 0;
    bool        fresh = false;
    bool        safe = false;   // CHI_C653_SAFE=1
    bool        diag = false;   // CHI_C653_DIAG=1
    bool        c661 = false;   // C661 Settings / Mods pages
    std::string install_root;   // C670: shell of an installed / portable Driver 1 Pro ("" = off)
    bool        autoplay = false;   // C670: press PLAY once ready (the shell's hand-over to the game exe)
};
bool install_mode();            // C670: install_root set
const Cfg& cfg();
bool active();
void note_roster_written();

// ---- disc identification ------------------------------------------------------------------------------------
enum DiscState { DISC_EMPTY = 0, DISC_OK, DISC_BAD, DISC_MISSING };
struct DiscCheck {
    DiscState   state = DISC_EMPTY;
    int         profile = -1;     // kC653Discs index the image IS (volume matched), -1 = none of ours
    bool        exe_ok = false;   // boot exe MD5 matches that profile
    std::string path;             // the path to store (the .cue when one goes with a .bin)
    std::string headline;         // plain one-liner
    std::string detail;           // what is wrong + what to do (plain)
    std::string volume, region, exe_md5;   // technical facts (Advanced area)
};
DiscCheck identify(const std::string& utf8_path);
int  slot_of_profile(int profile);           // kC653Discs index -> slot
int  profile_of_slot(int slot);              // slot -> kC653Discs index (-1 none)
std::string region_of_volume(const std::string& volume);   // "USA" / "Europe" / "Japan" / ""

// ---- roster (game.toml [game] discs / disc_serials / boot_discs) ----------------------------------------------
// Reads the slots from cfg().game_toml (by disc_serials; relative paths against the toml's folder, then the
// project root). Returns false when the file has no [game] section.
bool read_roster(std::string out[kSlots]);
// Writes the roster (only when slot 0 = Driver 1 is set: it is the disc that boots). Atomic (tmp + rename).
bool write_roster(const std::string in[kSlots], std::string* err);

// ---- city preparation (game.toml prelaunch = setup_chicago.py --auto) ---------------------------------------------
enum PrepPhase { PREP_IDLE = 0, PREP_CHECKING, PREP_DUE, PREP_CURRENT, PREP_BUILDING, PREP_DONE, PREP_FAILED,
                 PREP_SHIPPED, PREP_NOT_INSTALLED, PREP_NO_TOOL };
struct PrepState {
    PrepPhase   phase = PREP_IDLE;
    float       frac = 0.0f;       // 0..1 while building
    std::string status;            // plain
    std::string last_line;         // last tool line (Advanced)
    double      started = 0.0;     // seconds (SDL ticks) when the build started
};
PrepState prep_state();
bool prep_busy();
void prep_check_async();   // --check (hidden); without a prelaunch: the shipped-package check
void prep_build_async();   // the build (hidden, progress from its "[i/N] City by day" lines)
void prep_shutdown();      // kill a running build (launcher closed); never leaves a half-installed package (the tool
                           // installs atomically)

// ---- C670 tools (installed / portable shell): embeddable Python, framework, kit, wheels, build tools -------------------
enum ToolsPhase { TOOLS_UNKNOWN = 0, TOOLS_MISSING, TOOLS_READY, TOOLS_INSTALLING, TOOLS_FAILED };
struct ToolsState {
    ToolsPhase  phase = TOOLS_UNKNOWN;
    float       frac = 0.0f;
    std::string status;            // plain
    std::string missing;           // plain list of what is missing
    std::string fail;              // the backend's plain @@FAIL text
    std::string last_line;
    int         step_n = 4;
};
ToolsState tools_state();
void tools_check();             // file checks only (instant)
void tools_install_async();     // bootstrap.ps1 (hidden PowerShell): Python, then backend.py tools; @@ progress lines
bool tools_busy();
std::string game_exe();         // ROOT/build-release/Driver_Recompiled.exe ("" when not built)
bool start_game(bool autoplay); // C670: start the built game exe (cwd ROOT, --launcher, CHI_C653_AUTOPLAY) -> true
void set_tool_env(const char* key, const char* value);   // C670: for the tools / Prepare children ("" = unset)

// ---- drag & drop -----------------------------------------------------------------------------------------------
void push_drop(const char* utf8_path);
bool pop_drop(std::string* out);

// ---- tiny MD5 (RFC 1321) ------------------------------------------------------------------------------------------
std::string md5_hex(const unsigned char* data, size_t len);

// ---- CHI_C653_DIAG=1 ---------------------------------------------------------------------------------------------
void diag_log(const std::string& line);              // appends "<ms since first call> | line" to <exe dir>/c653_diag.log
std::string diag_path(const char* name);             // <exe dir>/<name>
std::string diag_window_info(void* hwnd);            // visible / iconic / styles / swap-target window of the current GL DC

}  // namespace c653

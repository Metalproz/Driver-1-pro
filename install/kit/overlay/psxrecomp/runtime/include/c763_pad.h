/* driver_personal C763 part 2 (Infrastructure #405, 23.12.; user: a controller is recognised by itself). CHI_C763_PAD=1
 * (default OFF). driver1pro_player1.txt next to settings.toml = "player 1 is on the keyboard only because the first start
 * put it there; nobody chose it". Written once, together with a new player's first settings.toml. While it is there, a
 * controller connected later becomes player 1 (launcher: launcher_c762.inl c762_pick_pad; in the game: main.cpp
 * c763_pad_takeover). It goes away for good as soon as player 1 has a controller or the player picks a device in the
 * launcher (D1P_C763_P1_CHOSEN). An existing settings.toml never gets the file, so nothing changes there. The keyboard
 * keys always work next to a controller (main.cpp pad_sources_for). Host-only (M8). */
#pragma once
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

static inline bool c763_pad_on() { const char* e = std::getenv("CHI_C763_PAD"); return e && e[0] == '1'; }
static inline std::filesystem::path c763_p1_file(const std::filesystem::path& dir) { return dir / "driver1pro_player1.txt"; }
static inline void c763_p1_forget(const std::filesystem::path& dir) {
    std::error_code ec;
    std::filesystem::remove(c763_p1_file(dir), ec);
}
static inline void c763_p1_mark(const std::filesystem::path& dir) {
    std::ofstream(c763_p1_file(dir), std::ios::binary)
        << "player1 = automatic\n# Nobody has chosen a device for player 1 yet: the first controller you connect is used.\n";
}
/* start: is player 1 still automatic? A saved device other than the keyboard means it was settled: the file goes. */
static inline bool c763_p1_start(const std::filesystem::path& dir, bool has_device, const std::string& device) {
    std::error_code ec;
    if (!c763_pad_on() || !std::filesystem::exists(c763_p1_file(dir), ec)) return false;
    if (!has_device || device == "keyboard") return true;
    c763_p1_forget(dir);
    return false;
}
/* the launcher closed with PLAY (before its choices are saved): src = player 1's source, 1 = keyboard */
static inline bool c763_p1_played(const std::filesystem::path& dir, bool automatic, int src) {
    if (!automatic) return false;
    const char* c = std::getenv("D1P_C763_P1_CHOSEN");
    if (src == 1 && !(c && c[0] == '1')) return true;
    c763_p1_forget(dir);
    return false;
}

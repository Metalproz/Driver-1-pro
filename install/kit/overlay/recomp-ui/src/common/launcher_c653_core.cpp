// launcher_c653_core.cpp - C653 (driver_personal #219, 24.11.): see launcher_c653_core.h. Additive; nothing here runs
// unless the host called recomp_launcher_c653_configure() with enabled = 1 (Driver Recompiled: CHI_C653=1).
#include "launcher_c653_core.h"
#include "launcher_c653.h"
#include "backends/imgui/launcher_c653_discs.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;

namespace c653 {

static Cfg  g_cfg;
static bool g_roster_written = false;

const Cfg& cfg() { return g_cfg; }
bool active() { return g_cfg.enabled; }
bool install_mode() { return g_cfg.enabled && !g_cfg.install_root.empty(); }
void note_roster_written() { g_roster_written = true; }

static fs::path upath(const std::string& s) {
#if defined(__cpp_char8_t)
    return fs::path(std::u8string(s.begin(), s.end()));
#else
    return fs::u8path(s);
#endif
}
static std::string ustr(const fs::path& p) {
#if defined(__cpp_char8_t)
    const std::u8string u = p.u8string();
    return std::string(u.begin(), u.end());
#else
    return p.u8string();
#endif
}
static std::string lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
static std::string upper(std::string s) {
    for (auto& c : s) c = (char)std::toupper((unsigned char)c);
    return s;
}
static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// ---- MD5 (RFC 1321) -------------------------------------------------------------------------------------------------
namespace {
struct Md5 {
    uint32_t a = 0x67452301, b = 0xefcdab89, c = 0x98badcfe, d = 0x10325476;
    uint64_t len = 0;
    unsigned char buf[64];
    size_t used = 0;
    static uint32_t rol(uint32_t x, int s) { return (x << s) | (x >> (32 - s)); }
    void block(const unsigned char* p) {
        static const uint32_t K[64] = {
            0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
            0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
            0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
            0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
            0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
            0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
            0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
            0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
        static const int S[64] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
                                  5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20,
                                  4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
                                  6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};
        uint32_t M[16];
        for (int i = 0; i < 16; ++i)
            M[i] = (uint32_t)p[i * 4] | ((uint32_t)p[i * 4 + 1] << 8) | ((uint32_t)p[i * 4 + 2] << 16) |
                   ((uint32_t)p[i * 4 + 3] << 24);
        uint32_t A = a, B = b, C = c, D = d;
        for (int i = 0; i < 64; ++i) {
            uint32_t F;
            int g;
            if (i < 16) { F = (B & C) | (~B & D); g = i; }
            else if (i < 32) { F = (D & B) | (~D & C); g = (5 * i + 1) & 15; }
            else if (i < 48) { F = B ^ C ^ D; g = (3 * i + 5) & 15; }
            else { F = C ^ (B | ~D); g = (7 * i) & 15; }
            const uint32_t t = D;
            D = C;
            C = B;
            B = B + rol(A + F + K[i] + M[g], S[i]);
            A = t;
        }
        a += A; b += B; c += C; d += D;
    }
    void update(const unsigned char* p, size_t n) {
        len += n;
        while (n) {
            const size_t k = std::min(n, (size_t)64 - used);
            std::memcpy(buf + used, p, k);
            used += k; p += k; n -= k;
            if (used == 64) { block(buf); used = 0; }
        }
    }
    std::string hex() {
        const uint64_t bits = len * 8;
        unsigned char pad = 0x80;
        update(&pad, 1);
        unsigned char z = 0;
        while (used != 56) update(&z, 1);
        unsigned char L[8];
        for (int i = 0; i < 8; ++i) L[i] = (unsigned char)(bits >> (8 * i));
        update(L, 8);
        char out[33];
        const uint32_t v[4] = {a, b, c, d};
        for (int i = 0; i < 16; ++i)
            std::snprintf(out + i * 2, 3, "%02x", (unsigned)((v[i / 4] >> (8 * (i % 4))) & 0xff));
        return std::string(out, 32);
    }
};
}  // namespace

std::string md5_hex(const unsigned char* data, size_t len) {
    Md5 m;
    m.update(data, len);
    return m.hex();
}

// ---- disc identification --------------------------------------------------------------------------------------------
std::string region_of_volume(const std::string& vol) {
    // Same prefixes as main.cpp region_label_from_serial (SCUS/SLUS -> USA, SCES/SLES -> Europe, SCPS/SLPS/SLPM -> Japan).
    const std::string u = upper(vol);
    const std::string p4 = u.substr(0, std::min<size_t>(4, u.size()));
    if (p4 == "SCUS" || p4 == "SLUS") return "USA";
    if (p4 == "SCES" || p4 == "SLES" || p4 == "SCED") return "Europe";
    if (p4 == "SCPS" || p4 == "SLPS" || p4 == "SLPM") return "Japan";
    return std::string();
}

int slot_of_profile(int profile) {
    if (profile < 0 || profile >= kC653DiscCount) return -1;
    const std::string k = kC653Discs[profile].key;
    if (k == "d1") return 0;
    if (k == "d2_disc1") return 1;
    if (k == "d2_disc2") return 2;
    if (k == "d1demo") return 3;
    if (k == "d1beta411") return 4;   // C702 (#252): optional beta discs
    if (k == "d1demo44") return 5;
    return -1;
}
int profile_of_slot(int slot) {
    for (int i = 0; i < kC653DiscCount; ++i)
        if (slot_of_profile(i) == slot) return i;
    return -1;
}

namespace {
constexpr size_t kRaw = 2352;

struct Bin {
    std::ifstream f;
    uint64_t nsec = 0;
    bool user(uint64_t lba, unsigned char out[2048]) {
        if (lba >= nsec) return false;
        f.clear();
        f.seekg((std::streamoff)(lba * kRaw + 24), std::ios::beg);
        f.read((char*)out, 2048);
        return (size_t)f.gcount() == 2048;
    }
};

// .cue -> the BINARY FILE of track 1 ("" + reason when the cue is unusable)
std::string cue_bin(const fs::path& cue, std::string* why) {
    std::ifstream f(cue, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::string name;
    bool mode2 = false;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        std::string t = trim(line), u = upper(t);
        if (name.empty() && u.rfind("FILE", 0) == 0) {
            size_t q1 = t.find('"');
            if (q1 != std::string::npos) {
                size_t q2 = t.find('"', q1 + 1);
                if (q2 != std::string::npos) name = t.substr(q1 + 1, q2 - q1 - 1);
            } else {
                std::istringstream w(t);
                std::string kw;
                w >> kw >> name;
            }
        }
        if (u.find("TRACK 01") != std::string::npos && u.find("MODE2/2352") != std::string::npos) mode2 = true;
    }
    if (name.empty()) { *why = "nofile"; return std::string(); }
    if (!mode2) { *why = "notmode2"; return std::string(); }
    fs::path bin = cue.parent_path() / upath(name);
    return ustr(bin);
}
}  // namespace

static const char* game_noun(int profile) {
    if (profile < 0) return "this disc";
    const std::string k = kC653Discs[profile].key;
    if (k == "d1") return "Driver";
    if (k == "d1demo") return "the Euro Demo 43 bonus disc";
    if (k == "d1beta411") return "the Driver beta V4.11 bonus disc";   // C702 (#252)
    if (k == "d1demo44") return "the Euro Demo 44 bonus disc";
    return "Driver 2";
}

DiscCheck identify(const std::string& in_path) {
    DiscCheck r;
    r.path = in_path;
    if (in_path.empty()) return r;
    std::error_code ec;
    fs::path p = upath(in_path);
    if (!fs::exists(p, ec)) {
        r.state = DISC_MISSING;
        r.headline = "The disc image is no longer there";
        r.detail = "It was moved, renamed or deleted (" + ustr(p.filename()) +
                   "). Choose it again with the button above.";
        return r;
    }
    if (fs::is_directory(p, ec)) {
        r.state = DISC_BAD;
        r.headline = "That is a folder, not a disc image";
        r.detail = "Open the folder and choose the .cue file inside it.";
        return r;
    }
    const std::string ext = lower(ustr(p.extension()));
    if (ext == ".zip" || ext == ".7z" || ext == ".rar") {
        r.state = DISC_BAD;
        r.headline = "This is a packed (compressed) file";
        r.detail = "Unpack it first (right-click it, then 'Extract all'), then choose the .cue file that comes out.";
        return r;
    }
    if (ext == ".chd" || ext == ".pbp" || ext == ".ecm" || ext == ".ape" || ext == ".mdf" || ext == ".mds" ||
        ext == ".nrg" || ext == ".ccd" || ext == ".sub") {
        r.state = DISC_BAD;
        r.headline = "This image type is not supported";
        r.detail = "Please make a BIN/CUE copy of your disc instead (see 'Where do I get this?' below).";
        return r;
    }
    fs::path bin = p;
    if (ext == ".cue") {
        std::string why;
        std::string b = cue_bin(p, &why);
        if (b.empty()) {
            r.state = DISC_BAD;
            r.headline = "This .cue file cannot be used";
            r.detail = why == "notmode2"
                ? "Its first track is not a PlayStation data track (MODE2/2352). Copy the disc again as BIN/CUE in raw mode."
                : "It does not name a .bin file. Copy the disc again as BIN/CUE.";
            return r;
        }
        bin = upath(b);
        if (!fs::exists(bin, ec)) {
            r.state = DISC_BAD;
            r.headline = "The .bin file that belongs to this .cue is missing";
            r.detail = "The .cue points to '" + ustr(bin.filename()) +
                       "', but it is not in the same folder. Keep the .cue and the .bin file together.";
            return r;
        }
    } else {
        // a .bin / .img / .iso: prefer the .cue next to it when it names this file
        fs::path cue = p;
        cue.replace_extension(".cue");
        if (fs::exists(cue, ec)) {
            std::string why;
            std::string b = cue_bin(cue, &why);
            if (!b.empty() && fs::equivalent(upath(b), p, ec)) r.path = ustr(cue);
        }
    }
    const uint64_t size = (uint64_t)fs::file_size(bin, ec);
    if (ec || size < 17 * kRaw) {
        r.state = DISC_BAD;
        r.headline = "This file is too small to be a disc image";
        r.detail = "Choose the large .bin file (several hundred MB) or the .cue file next to it.";
        return r;
    }
    if (size % kRaw) {
        r.state = DISC_BAD;
        if (size % 2048 == 0) {
            r.headline = "This copy lost the game's music and videos";
            r.detail = "It is a plain ISO (2048 bytes per sector). Copy the disc again as BIN/CUE in raw mode "
                       "(2352 bytes per sector), see 'Where do I get this?'.";
        } else {
            r.headline = "This is not a PlayStation disc image";
            r.detail = "Choose the .cue file (or the .bin file) of a BIN/CUE copy of your disc.";
        }
        return r;
    }
    Bin b;
    b.f.open(bin, std::ios::binary);
    b.nsec = size / kRaw;
    unsigned char pvd[2048];
    if (!b.f.is_open() || !b.user(16, pvd) || std::memcmp(pvd + 1, "CD001", 5) != 0) {
        r.state = DISC_BAD;
        r.headline = "This is not a PlayStation disc image";
        r.detail = "The file has no disc file system. Copy the disc again as BIN/CUE in raw mode.";
        return r;
    }
    r.volume = trim(std::string((const char*)pvd + 40, 32));
    r.region = region_of_volume(r.volume);
    for (int i = 0; i < kC653DiscCount; ++i)
        if (r.volume == kC653Discs[i].volume) r.profile = i;
    if (r.profile < 0) {
        r.state = DISC_BAD;
        r.headline = "This is a different disc";
        r.detail = "The image says it is '" + r.volume + "'" + (r.region.empty() ? "" : " (" + r.region + " version)") +
                   ". This game needs Driver (USA) and Driver 2 (USA), discs 1 and 2. Other regions (Europe, Japan) "
                   "do not work.";
        return r;
    }
    // boot exe in the root directory, Form 1 user data
    const uint32_t root_lba = (uint32_t)pvd[156 + 2] | ((uint32_t)pvd[156 + 3] << 8) | ((uint32_t)pvd[156 + 4] << 16) |
                              ((uint32_t)pvd[156 + 5] << 24);
    const uint32_t root_size = (uint32_t)pvd[156 + 10] | ((uint32_t)pvd[156 + 11] << 8) |
                               ((uint32_t)pvd[156 + 12] << 16) | ((uint32_t)pvd[156 + 13] << 24);
    const std::string want = upper(kC653Discs[r.profile].exe);
    uint32_t exe_lba = 0, exe_size = 0;
    bool found = false;
    for (uint32_t s = 0; s < (root_size + 2047) / 2048 && s < 64 && !found; ++s) {
        unsigned char d[2048];
        if (!b.user(root_lba + s, d)) break;
        size_t o = 0;
        while (o < 2048) {
            const unsigned L = d[o];
            if (L == 0 || o + L > 2048) break;
            const unsigned nl = d[o + 32];
            std::string name((const char*)d + o + 33, std::min<size_t>(nl, L - 33));
            const size_t semi = name.find(';');
            if (semi != std::string::npos) name = name.substr(0, semi);
            if (upper(name) == want) {
                exe_lba = (uint32_t)d[o + 2] | ((uint32_t)d[o + 3] << 8) | ((uint32_t)d[o + 4] << 16) |
                          ((uint32_t)d[o + 5] << 24);
                exe_size = (uint32_t)d[o + 10] | ((uint32_t)d[o + 11] << 8) | ((uint32_t)d[o + 12] << 16) |
                           ((uint32_t)d[o + 13] << 24);
                found = true;
                break;
            }
            o += L;
        }
    }
    const C653DiscProfile& prof = kC653Discs[r.profile];
    if (found && exe_size > 0 && exe_size < (8u << 20)) {
        Md5 m;
        unsigned char sec[2048];
        uint32_t left = exe_size;
        for (uint32_t s = 0; left > 0; ++s) {
            if (!b.user(exe_lba + s, sec)) { left = 0; found = false; break; }
            const uint32_t k = std::min<uint32_t>(left, 2048);
            m.update(sec, k);
            left -= k;
        }
        if (found) r.exe_md5 = m.hex();
    }
    r.exe_ok = !r.exe_md5.empty() && r.exe_md5 == prof.exe_md5;
    if (!r.exe_ok) {
        r.state = DISC_BAD;
        r.headline = std::string("This is ") + game_noun(r.profile) + ", but a different release";
        r.detail = std::string("Its game program differs from ") + prof.title + ", the only version this game is "
                   "built for. Other releases (for example the first edition or a re-release with changed files) "
                   "do not work. A re-release with identical files would be accepted automatically.";
        return r;
    }
    r.state = DISC_OK;
    r.headline = std::string(prof.title) + " - correct disc";
    r.detail = std::string("Serial ") + prof.serial + ", checked.";
    return r;
}

// ---- roster ---------------------------------------------------------------------------------------------------------
namespace {
std::string read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
std::vector<std::string> split_lines(const std::string& raw) {
    std::vector<std::string> out;
    size_t a = 0;
    while (a <= raw.size()) {
        size_t e = raw.find('\n', a);
        if (e == std::string::npos) { out.push_back(raw.substr(a)); break; }
        std::string l = raw.substr(a, e - a);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        out.push_back(l);
        a = e + 1;
    }
    return out;
}
std::vector<std::string> quoted_strings(const std::string& s) {
    std::vector<std::string> v;
    size_t a = 0;
    while ((a = s.find('"', a)) != std::string::npos) {
        size_t b = s.find('"', a + 1);
        if (b == std::string::npos) break;
        v.push_back(s.substr(a + 1, b - a - 1));
        a = b + 1;
    }
    return v;
}
// [game] array value (single- or multi-line) of key
bool game_array(const std::vector<std::string>& lines, const std::string& key, std::vector<std::string>* out) {
    bool in_game = false;
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string t = trim(lines[i]);
        if (t.empty() || t[0] == '#') continue;
        if (t[0] == '[') { in_game = t.rfind("[game]", 0) == 0; continue; }
        if (!in_game) continue;
        const size_t eq = t.find('=');
        if (eq == std::string::npos || trim(t.substr(0, eq)) != key) continue;
        std::string val = t.substr(eq + 1);
        if (val.find('[') != std::string::npos) {
            std::string acc = val;
            size_t j = i;
            while (acc.find(']') == std::string::npos && ++j < lines.size()) acc += lines[j];
            *out = quoted_strings(acc.substr(0, acc.find(']')));
        } else {
            *out = quoted_strings(val);
        }
        return true;
    }
    return false;
}
}  // namespace

bool read_roster(std::string out[kSlots]) {
    for (int i = 0; i < kSlots; ++i) out[i].clear();
    if (g_cfg.game_toml.empty()) return false;
    const fs::path toml = upath(g_cfg.game_toml);
    const std::string raw = read_file(toml);
    if (raw.find("[game]") == std::string::npos) return false;
    const auto lines = split_lines(raw);
    std::vector<std::string> discs, serials;
    if (!game_array(lines, "discs", &discs)) game_array(lines, "disc", &discs);
    game_array(lines, "disc_serials", &serials);
    std::error_code ec;
    for (size_t i = 0; i < discs.size(); ++i) {
        fs::path d = upath(discs[i]);
        if (d.is_relative()) {
            fs::path a = toml.parent_path() / d;
            fs::path b = upath(g_cfg.project_root) / d;
            d = (fs::exists(a, ec) || g_cfg.project_root.empty()) ? a : b;
        }
        int slot = -1;
        if (i < serials.size())
            for (int k = 0; k < kC653DiscCount; ++k)
                if (serials[i] == kC653Discs[k].serial) slot = slot_of_profile(k);
        if (slot < 0) slot = slot_of_profile(identify(ustr(d)).profile);
        if (slot < 0 && i == 0) slot = 0;       // the first roster entry is the disc that boots
        if (slot >= 0 && out[slot].empty()) out[slot] = ustr(d.lexically_normal());
    }
    return true;
}

bool write_roster(const std::string in[kSlots], std::string* err) {
    if (g_cfg.game_toml.empty()) { if (err) *err = "no game.toml"; return false; }
    if (in[0].empty()) { if (err) *err = "the Driver 1 disc comes first"; return false; }
    const fs::path toml = upath(g_cfg.game_toml);
    const std::string raw = read_file(toml);
    if (raw.empty()) { if (err) *err = "cannot read game.toml"; return false; }
    const std::string nl = raw.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    const auto lines = split_lines(raw);
    auto q = [](const std::vector<std::string>& v) {
        std::string s = "[";
        for (size_t i = 0; i < v.size(); ++i) s += (i ? ", \"" : "\"") + v[i] + "\"";
        return s + "]";
    };
    std::vector<std::string> paths, serials;
    for (int slot = 0; slot < kSlots; ++slot) {
        if (in[slot].empty()) continue;
        std::string p = in[slot];
        std::replace(p.begin(), p.end(), '\\', '/');
        paths.push_back(p);
        serials.push_back(kC653Discs[profile_of_slot(slot)].serial);
    }
    const std::vector<std::string> roster = {
        "discs = " + q(paths), "disc_serials = " + q(serials),
        "# driver_personal (Option A): only disc 1 boots; the Driver 2 discs are setup inputs (city data)",
        "boot_discs = 1"};
    std::vector<std::string> out;
    std::string section;
    bool skipping = false, done = false;
    for (const std::string& line : lines) {
        const std::string t = trim(line);
        if (skipping) { skipping = t.find(']') == std::string::npos; continue; }
        if (!t.empty() && t[0] == '[') section = t;
        if (section.rfind("[game]", 0) == 0) {
            const size_t eq = t.find('=');
            const std::string key = eq == std::string::npos ? std::string() : trim(t.substr(0, eq));
            if (key == "disc" || key == "discs" || key == "disc_serials" || key == "boot_discs" ||
                t.rfind("# driver_personal (Option A): only disc 1 boots", 0) == 0) {
                skipping = (key == "discs" || key == "disc_serials") && t.find(']') == std::string::npos;
                continue;
            }
            out.push_back(line);
            if (key == "exe" && !done) {
                out.insert(out.end(), roster.begin(), roster.end());
                done = true;
            }
            continue;
        }
        out.push_back(line);
    }
    if (!done) { if (err) *err = "game.toml has no [game] exe line"; return false; }
    std::string text;
    for (size_t i = 0; i < out.size(); ++i) text += out[i] + (i + 1 < out.size() ? nl : "");
    const fs::path tmp = upath(g_cfg.game_toml + ".c653tmp");
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        f << text;
        if (!f.good()) { if (err) *err = "cannot write game.toml"; return false; }
    }
    std::error_code ec;
    fs::rename(tmp, toml, ec);
    if (ec) { fs::remove(tmp, ec); if (err) *err = "cannot replace game.toml"; return false; }
    g_roster_written = true;
    return true;
}

// ---- city preparation -----------------------------------------------------------------------------------------------
namespace {
std::mutex        g_prep_mu;
PrepState         g_prep;
std::atomic<bool> g_prep_busy{false};
std::thread       g_prep_thread;
#if defined(_WIN32)
HANDLE            g_prep_job = nullptr;
std::wstring wide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}
#endif

void set_prep(PrepPhase ph, float frac, const std::string& status) {
    std::lock_guard<std::mutex> lk(g_prep_mu);
    g_prep.phase = ph;
    if (frac >= 0.0f) g_prep.frac = frac;
    if (!status.empty()) g_prep.status = status;
}

// progress from setup_chicago.py --auto's own lines ("[3/16] Chicago by night (Extra draw)", "car packs", ...)
void parse_line(const std::string& line) {
    std::lock_guard<std::mutex> lk(g_prep_mu);
    const std::string t = trim(line);
    if (t.empty()) return;
    g_prep.last_line = t.substr(0, 160);
    int i = 0, n = 0;
    char city[64] = {0}, tod[32] = {0};
    // C670: the installer backend's protocol (backend.py prepare): '@@STEP i/N text', '@@PCT n' (overall), '@@INFO text',
    // '@@FAIL text' (plain, shown as is)
    if (t.rfind("@@STEP ", 0) == 0) {
        if (std::sscanf(t.c_str() + 7, "%d/%d", &i, &n) == 2 && n > 0) {
            const size_t sp = t.find(' ', 7);
            g_prep.status = sp == std::string::npos ? std::string() : t.substr(sp + 1);
            // the percentage comes from '@@PCT' only (the backend weights its steps; step 5/5 is most of the time)
        }
        return;
    }
    if (t.rfind("@@PCT ", 0) == 0) {
        g_prep.frac = std::min(1.0f, std::max(0.0f, (float)std::atof(t.c_str() + 6) / 100.0f));
        return;
    }
    if (t.rfind("@@INFO ", 0) == 0) { g_prep.last_line = t.substr(7, 160); return; }
    if (t.rfind("@@FAIL ", 0) == 0) { g_prep.status = t.substr(7); return; }
    if (t.rfind("@@", 0) == 0) return;
    if (t[0] == '[' && std::sscanf(t.c_str(), "[%d/%d] %63s by %31s", &i, &n, city, tod) >= 2 && n > 0) {
        g_prep.frac = 0.02f + 0.83f * (float)(i - 1) / (float)n;
        std::string c = city;
        if (c == "Vegas") c = "Las Vegas";
        g_prep.status = "Preparing " + c + (tod[0] ? std::string(" (") + tod + ")" : std::string()) + "  -  part " +
                        std::to_string(i) + " of " + std::to_string(n);
    } else if (t == "Los Angeles by day") {
        g_prep.frac = 0.86f;
        g_prep.status = "Preparing Los Angeles by day";
    } else if (t == "car packs") {
        g_prep.frac = 0.90f;
        g_prep.status = "Preparing the Driver 2 cars";
    } else if (t == "installing the package") {
        g_prep.frac = 0.95f;
        g_prep.status = "Installing the cities";
    } else if (t.find("Chicago is not available") != std::string::npos) {
        g_prep.status = "The Driver 2 discs are missing: only Driver 1's cities will be ready";
    }
}

// run a command hidden (cwd = project root), every output line to `parse`; returns the exit code (-1 = could not start)
long run_cmd(const std::string& cmd, void (*parse)(const std::string&));

// run the prelaunch command hidden; returns the exit code (-1 = could not start)
long run_tool(bool check) {
    const Cfg& c = g_cfg;
    std::string cmd = c.prelaunch + " --build-dir \"" + c.exe_dir + "\"" + (check ? " --check" : "");
    return run_cmd(cmd, parse_line);
}

long run_cmd(const std::string& cmd, void (*parse)(const std::string&)) {
    const Cfg& c = g_cfg;
#if defined(_WIN32)
    SetEnvironmentVariableW(L"CHI_GAME_TOML", wide(c.game_toml).c_str());   // the registry the wizard wrote
    SetEnvironmentVariableW(L"PYTHONUNBUFFERED", L"1");
    SetEnvironmentVariableW(L"PYTHONIOENCODING", L"utf-8");
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi{};
    std::wstring wcmd = wide(cmd);
    std::wstring wcwd = wide(c.project_root);
    if (!g_prep_job) {
        g_prep_job = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (g_prep_job) SetInformationJobObject(g_prep_job, JobObjectExtendedLimitInformation, &li, sizeof(li));
    }
    BOOL ok = CreateProcessW(nullptr, &wcmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr,
                             wcwd.empty() ? nullptr : wcwd.c_str(), &si, &pi);
    CloseHandle(wr);
    if (!ok) { CloseHandle(rd); return -1; }
    if (g_prep_job) AssignProcessToJobObject(g_prep_job, pi.hProcess);
    ResumeThread(pi.hThread);
    std::string acc;
    char buf[4096];
    DWORD got = 0;
    while (ReadFile(rd, buf, sizeof(buf), &got, nullptr) && got > 0) {
        acc.append(buf, got);
        size_t e;
        while ((e = acc.find_first_of("\r\n")) != std::string::npos) {
            parse(acc.substr(0, e));
            acc.erase(0, e + 1);
        }
    }
    if (!acc.empty()) parse(acc);
    CloseHandle(rd);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (long)code;
#else
    std::string full = "cd \"" + c.project_root + "\" && CHI_GAME_TOML=\"" + c.game_toml + "\" PYTHONUNBUFFERED=1 " + cmd +
                       " 2>&1";
    FILE* f = popen(full.c_str(), "r");
    if (!f) return -1;
    char line[1024];
    while (std::fgets(line, sizeof(line), f)) parse(line);
    int st = pclose(f);
    return st == -1 ? -1 : (WIFEXITED(st) ? WEXITSTATUS(st) : 1);
#endif
}

bool shipped_package() {
    std::error_code ec;
    return fs::exists(upath(g_cfg.exe_dir) / "mods" / "packages" / "driver.chicago" / "0.1.0" / "manifest.toml", ec);
}

void start(void (*fn)()) {
    if (g_prep_busy.exchange(true)) return;
    if (g_prep_thread.joinable()) g_prep_thread.join();
    g_prep_thread = std::thread([fn] { fn(); g_prep_busy = false; });
}
}  // namespace

PrepState prep_state() {
    std::lock_guard<std::mutex> lk(g_prep_mu);
    return g_prep;
}
bool prep_busy() { return g_prep_busy.load(); }

void prep_check_async() {
    if (g_cfg.prelaunch.empty()) {
        if (shipped_package())
            set_prep(PREP_SHIPPED, 1.0f, "The Driver 2 cities are installed and ready");
        else
            set_prep(PREP_NOT_INSTALLED, 0.0f, "The Driver 2 cities are not installed in this copy");
        return;
    }
    set_prep(PREP_CHECKING, 0.0f, "Checking the Driver 2 cities...");
    start([] {
        const long rc = run_tool(true);
        if (rc == 0) set_prep(PREP_CURRENT, 1.0f, "The Driver 2 cities are ready");
        else if (rc == 10) set_prep(PREP_DUE, 0.0f, "The Driver 2 cities need to be prepared (one time)");
        else if (rc < 0) set_prep(PREP_NO_TOOL, 0.0f, "A helper program (Python 3) is missing on this PC");
        else set_prep(PREP_FAILED, 0.0f, "Could not check the Driver 2 cities");
    });
}

void prep_build_async() {
    if (g_cfg.prelaunch.empty()) { prep_check_async(); return; }
    {
        std::lock_guard<std::mutex> lk(g_prep_mu);
        g_prep.phase = PREP_BUILDING;
        g_prep.frac = 0.01f;
        g_prep.status = "Starting...";
        g_prep.started = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    start([] {
        const long rc = run_tool(false);
        if (rc == 0) set_prep(PREP_DONE, 1.0f, "The Driver 2 cities are ready");
        else if (rc < 0) set_prep(PREP_NO_TOOL, 0.0f, "A helper program (Python 3) is missing on this PC");
        else set_prep(PREP_FAILED, 0.0f, "Preparing the Driver 2 cities did not work");
    });
}

// ---- C670 tools (installed / portable shell) ---------------------------------------------------------------------------
namespace {
std::mutex        g_tools_mu;
ToolsState        g_tools;
std::atomic<bool> g_tools_busy{false};
std::thread       g_tools_thread;

fs::path root_path() { return upath(g_cfg.install_root); }
bool rexists(const char* rel) {
    std::error_code ec;
    return fs::exists(root_path() / upath(rel), ec);
}
void parse_tools(const std::string& line) {
    std::lock_guard<std::mutex> lk(g_tools_mu);
    const std::string t = trim(line);
    if (t.empty()) return;
    g_tools.last_line = t.substr(0, 160);
    int i = 0, n = 0;
    if (t.rfind("@@STEP ", 0) == 0 && std::sscanf(t.c_str() + 7, "%d/%d", &i, &n) == 2 && n > 0) {
        const size_t sp = t.find(' ', 7);
        if (sp != std::string::npos) g_tools.status = t.substr(sp + 1);
        g_tools.frac = (float)(i - 1) / (float)n;
        g_tools.step_n = n;
    } else if (t.rfind("@@INFO ", 0) == 0) {
        g_tools.status = t.substr(7);
    } else if (t.rfind("@@PCT ", 0) == 0) {
        // download progress of the current item: an advance inside the current step
        const float f = std::min(1.0f, std::max(0.0f, (float)std::atof(t.c_str() + 6) / 100.0f));
        const float step = 1.0f / (float)std::max(1, g_tools.step_n);
        g_tools.frac = (float)(int)(g_tools.frac / step + 0.001f) * step + f * step * 0.95f;
    } else if (t.rfind("@@FAIL ", 0) == 0) {
        g_tools.fail = t.substr(7);
    }
}
}  // namespace

ToolsState tools_state() {
    std::lock_guard<std::mutex> lk(g_tools_mu);
    return g_tools;
}
bool tools_busy() { return g_tools_busy.load(); }

void tools_check() {
    if (!install_mode() || g_tools_busy.load()) return;
    std::string miss;
    auto need = [&](const char* rel, const char* what) {
        if (!rexists(rel)) miss += std::string(miss.empty() ? "" : ", ") + what;
    };
    need("tools/python/python.exe", "Python");
    need("tools/state/wheels.done", "the Python packages");
    need("tools/state/upstream.done", "Driver Recompiled 0.3.6");
    need("tools/state/kit.done", "Driver 1 Pro's framework changes");
    need("tools/cmake-clang-v1/bin/cmake.exe", "the build tools");
    std::lock_guard<std::mutex> lk(g_tools_mu);
    g_tools.missing = miss;
    if (miss.empty()) {
        g_tools.phase = TOOLS_READY;
        g_tools.frac = 1.0f;
        g_tools.status = "All tools are installed";
    } else if (g_tools.phase != TOOLS_FAILED) {
        g_tools.phase = TOOLS_MISSING;
        g_tools.status = "Some tools still need to be installed";
    }
}

void tools_install_async() {
    if (!install_mode() || g_tools_busy.exchange(true)) return;
    {
        std::lock_guard<std::mutex> lk(g_tools_mu);
        g_tools.phase = TOOLS_INSTALLING;
        g_tools.frac = 0.01f;
        g_tools.fail.clear();
        g_tools.status = "Starting...";
    }
    if (g_tools_thread.joinable()) g_tools_thread.join();
    g_tools_thread = std::thread([] {
        const std::string r = g_cfg.install_root;
        const std::string cmd = "powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"" + r +
                                "\\driver_personal\\install\\bootstrap.ps1\" -Root \"" + r + "\"";
        const long rc = run_cmd(cmd, parse_tools);
        {
            std::lock_guard<std::mutex> lk(g_tools_mu);
            if (rc == 0) {
                g_tools.phase = TOOLS_READY;
            } else {
                g_tools.phase = TOOLS_FAILED;
                if (g_tools.fail.empty())
                    g_tools.fail = rc < 0 ? "Windows PowerShell could not be started on this PC."
                                          : "The tools could not be installed. The details are in install_log.txt.";
            }
        }
        g_tools_busy = false;
        if (rc == 0) tools_check();
    });
}

std::string game_exe() {
    if (!install_mode()) return std::string();
    std::error_code ec;
    const fs::path p = root_path() / "game" / "Driver_Recompiled.exe";   // the installed game build (backend GAME_DIR)
    return fs::exists(p, ec) ? ustr(p) : std::string();
}

void set_tool_env(const char* key, const char* value) {
#if defined(_WIN32)
    SetEnvironmentVariableW(wide(key ? key : "").c_str(), (value && value[0]) ? wide(value).c_str() : nullptr);
#else
    if (value && value[0]) setenv(key, value, 1); else unsetenv(key);
#endif
}

bool start_game(bool autoplay) {
#if defined(_WIN32)
    const std::string exe = game_exe();
    if (exe.empty()) return false;
    if (autoplay) SetEnvironmentVariableW(L"CHI_C653_AUTOPLAY", L"1");
    std::wstring cmd = L"\"" + wide(exe) + L"\" --launcher";
    std::wstring cwd = wide(g_cfg.install_root);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, cwd.c_str(), &si, &pi);
    if (autoplay) SetEnvironmentVariableW(L"CHI_C653_AUTOPLAY", nullptr);
    if (!ok) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
#else
    (void)autoplay;
    return false;
#endif
}

void prep_shutdown() {
#if defined(_WIN32)
    if (g_prep_job) { CloseHandle(g_prep_job); g_prep_job = nullptr; }   // KILL_ON_JOB_CLOSE ends a running build
#endif
    if (g_prep_thread.joinable()) g_prep_thread.join();
    if (g_tools_thread.joinable()) g_tools_thread.join();
}

// ---- CHI_C653_DIAG=1 ----------------------------------------------------------------------------------------------------
std::string diag_path(const char* name) {
    return ustr(upath(g_cfg.exe_dir.empty() ? std::string(".") : g_cfg.exe_dir) / name);
}
void diag_log(const std::string& line) {
    static const auto t0 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::ofstream f(upath(diag_path("c653_diag.log")), std::ios::app);
    char b[32];
    std::snprintf(b, sizeof(b), "%9.1f ms | ", ms);
    f << b << line << '\n';
}
std::string diag_window_info(void* hwnd_ptr) {
#if defined(_WIN32)
    HWND h = (HWND)hwnd_ptr;
    char b[512];
    HWND swap = nullptr;
    if (HMODULE gl = GetModuleHandleW(L"opengl32.dll")) {
        typedef HDC(WINAPI * GetDC_t)(void);
        if (auto f = (GetDC_t)(void*)GetProcAddress(gl, "wglGetCurrentDC"))
            if (HDC dc = f()) swap = WindowFromDC(dc);
    }
    RECT cr{};
    GetClientRect(h, &cr);
    unsigned dpi = 0;
    typedef UINT(WINAPI * DpiFn)(HWND);
    if (auto f = (DpiFn)(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow")) dpi = f(h);
    std::snprintf(b, sizeof(b),
                  "hwnd=%p swap_target_hwnd=%p same=%d visible=%d iconic=%d foreground=%d style=0x%08lX exstyle=0x%08lX "
                  "client=%ldx%ld dpi=%u",
                  (void*)h, (void*)swap, h == swap, IsWindowVisible(h), IsIconic(h), GetForegroundWindow() == h,
                  (unsigned long)GetWindowLongW(h, GWL_STYLE), (unsigned long)GetWindowLongW(h, GWL_EXSTYLE),
                  (long)cr.right, (long)cr.bottom, dpi);
    return b;
#else
    (void)hwnd_ptr;
    return "hwnd info: n/a";
#endif
}

// ---- drag & drop ----------------------------------------------------------------------------------------------------
static std::mutex              g_drop_mu;
static std::deque<std::string> g_drops;
void push_drop(const char* p) {
    if (!p || !p[0]) return;
    std::lock_guard<std::mutex> lk(g_drop_mu);
    g_drops.emplace_back(p);
}
bool pop_drop(std::string* out) {
    std::lock_guard<std::mutex> lk(g_drop_mu);
    if (g_drops.empty()) return false;
    *out = g_drops.front();
    g_drops.pop_front();
    return true;
}

}  // namespace c653

// ---- C ABI ------------------------------------------------------------------------------------------------------------
extern "C" void recomp_launcher_c653_configure(const RecompLauncherC653Config* c) {
    c653::Cfg& g = c653::g_cfg;
    g = c653::Cfg();
    if (!c) return;
    g.diag = c->diag != 0;                       // diagnostics also for the old launcher (enabled = 0)
    g.exe_dir = c->exe_dir ? c->exe_dir : "";
    if (!c->enabled) return;
    g.enabled = true;
    g.game_toml = c->game_toml ? c->game_toml : "";
    g.exe_dir = c->exe_dir ? c->exe_dir : "";
    g.project_root = c->project_root ? c->project_root : "";
    g.prelaunch = c->prelaunch ? c->prelaunch : "";
    g.require_discs = c->require_discs;
    g.fresh = c->fresh != 0;
    g.safe = c->safe != 0;
    g.c661 = c->c661 != 0;
    g.diag = c->diag != 0;
    g.install_root = c->install_root ? c->install_root : "";
    g.autoplay = c->autoplay != 0;
    c653::g_roster_written = false;
}
extern "C" int recomp_launcher_c653_active(void) { return c653::g_cfg.enabled ? 1 : 0; }
extern "C" int recomp_launcher_c653_roster_written(void) { return c653::g_roster_written ? 1 : 0; }
extern "C" int recomp_launcher_c653_safe(void) { return c653::g_cfg.safe ? 1 : 0; }

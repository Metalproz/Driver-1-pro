#include "mod_runtime.h"

#include "disc_path.h"
#include "iso_reader.h"
#include "mod_packages.h"
#include "mod_plugins.h"
#include "gpu.h"
#include "psx_sha256.h"

#if defined(RECOMP_LAUNCHER)
#include "recomp_launcher.h"
#endif

#include <chrono>
#include <thread>
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

extern "C" uint8_t psx_read_byte(uint32_t addr);
extern "C" void psx_write_byte(uint32_t addr, uint8_t value);
extern "C" uint16_t psx_read_half(uint32_t addr);
extern "C" void psx_write_half(uint32_t addr, uint16_t value);
extern "C" uint32_t psx_read_word(uint32_t addr);
extern "C" void psx_write_word(uint32_t addr, uint32_t value);
extern "C" uint32_t psx_mod_memory_alloc(uint32_t size, uint32_t alignment);
extern "C" uint32_t psx_mod_gpu_dma_memory_alloc(uint32_t size,
                                                  uint32_t alignment);
extern "C" int psx_ws_x_margin(void);
extern "C" void dirty_ram_mark_executable_range(uint32_t phys, uint32_t len);
extern "C" int fntrace_is_game_started(void);

namespace PSXRecompV4 {
namespace {

struct RuntimeMods {
    ModPackageManager manager;
    ModResolution plan;
    ModResolution validation;
    std::map<uint32_t, std::vector<size_t>> raw_disc_index;
    std::map<uint32_t, std::vector<size_t>> user_disc_index;
    std::map<uint32_t, std::vector<size_t>> raw_overlay_index;
    std::map<uint32_t, std::vector<size_t>> user_overlay_index;
    std::string game_id;
    std::string error;
    std::string exe_sha256;
    std::string disc_sha256;
    std::filesystem::path disc_path;
    std::filesystem::path effective_disc_path;
    uint32_t entry_phys = 0;
    bool initialized = false;
    bool main_applied = false;
    bool disc_enabled = false;
    bool disc_guard_failed = false;
    const ModResolution::Plugin* current_plugin = nullptr;
};

RuntimeMods& state() {
    static RuntimeMods value;
    return value;
}

struct FunctionEntryPlugin {
    std::string id;
    uint32_t address = 0;
    PSXModFunctionEntryCallback callback = nullptr;
};

std::vector<FunctionEntryPlugin>& function_entry_plugins() {
    static std::vector<FunctionEntryPlugin> value;
    return value;
}

const ModPackage* selected_package(const std::string& id) {
    return state().manager.selected_package(id);
}

bool package_has_enabled_feature(const ModPackage& package) {
    return std::any_of(
        package.features.begin(), package.features.end(),
        [&](const ModFeature& feature) {
            return state().manager.feature_enabled(package.id, feature.id);
        });
}

std::string selected_value(const ModPackage& package, const ModOption& option) {
    const auto selection = state().manager.selections().find(package.id);
    if (selection != state().manager.selections().end()) {
        const auto value = selection->second.values.find(option.id);
        if (value != selection->second.values.end()) return value->second;
    }
    return option.default_value;
}

/* driver_personal C880 (Infrastructure #368, user 14.12.: "a setting where we CANT turn it off ever - its like a greyed out
 * option that is just on"): CHI_C880=1 (default OFF) keeps the Driver 1 Pro features on. They are forced on after
 * mods/state.toml is read, after every launcher change and before every start, so an old or edited state file cannot start
 * the plain game; the launcher greys the entry (RecompLauncherCModFeature.locked_on). A damaged state.toml is kept as
 * state.toml.broken and the defaults are used (before: no mods at all = the plain game). All other selections stay as they
 * are. Developers only: CHI_FEATURES_OFF=driver.chicago:chicago-slot (the runner's variable, comma list) switches a locked
 * feature off for that start. Host-only (a PS1 disc has no Mods page). */
struct C880Lock { const char* package; const char* feature; };
const C880Lock kC880Locks[] = {{"driver.chicago", "model-table"}, {"driver.chicago", "chicago-slot"}};

bool c880_on() {
    static int v = -1;
    if (v < 0) { const char* e = std::getenv("CHI_C880"); v = (e && e[0] == '1') ? 1 : 0; }
    return v == 1;
}

bool c880_dev_off(const C880Lock& lock) {
    const char* e = std::getenv("CHI_FEATURES_OFF");
    if (!e || !*e) return false;
    const std::string list = std::string(",") + e + ",";
    return list.find(std::string(",") + lock.package + ":" + lock.feature + ",") != std::string::npos;
}

bool c880_locked(const std::string& package_id, const std::string& feature_id) {
    if (!c880_on()) return false;
    for (const C880Lock& lock : kC880Locks)
        if (package_id == lock.package && feature_id == lock.feature) return !c880_dev_off(lock);
    return false;
}

void c880_enforce() {
    if (!c880_on()) return;
    ModPackageManager& manager = state().manager;
    for (const C880Lock& lock : kC880Locks) {
        const auto installed = manager.packages().find(lock.package);
        if (installed == manager.packages().end() || installed->second.empty()) continue;
        std::string error;
        if (!manager.selected_package(lock.package))   /* the state names a version that is not installed */
            manager.select_version(lock.package, installed->second.rbegin()->first, &error);
        const bool want = !c880_dev_off(lock);
        if (!manager.selected_feature(lock.package, lock.feature) ||
            manager.feature_enabled(lock.package, lock.feature) == want) continue;
        const bool ok = manager.set_feature_enabled(lock.package, lock.feature, want, &error);
        std::fprintf(stdout, "driver_personal C880: %s/%s switched %s%s%s\n", lock.package, lock.feature,
                     want ? "on (always on)" : "off (CHI_FEATURES_OFF, developer)", ok ? "" : " FAILED: ",
                     ok ? "" : error.c_str());
        std::fflush(stdout);
    }
}

bool s_c880_keep_file = false;   /* #381: state.toml could neither be read nor copied: this session runs on the defaults and never writes it */

/* load_state failed (damaged mods/state.toml): keep a copy, start from the defaults */
bool c880_recover_state(const std::filesystem::path& root, std::string* error) {
    if (!c880_on()) return false;
    /* review 22.12. (#386): a sync or virus tool may only hold the file: try again before anything is reset */
    for (int k = 0; k < 10; k++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        std::string again;
        if (state().manager.load_state(&again)) { error->clear(); return true; }
    }
    std::error_code ec;
    std::filesystem::copy_file(root / "state.toml", root / "state.toml.broken",
                               std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) {   /* no copy = no reset: the next save would replace the player's choices for good */
        std::fprintf(stderr, "driver_personal C880: %s; state.toml cannot be copied (%s): left as it is, defaults for this session\n",
                     error->c_str(), ec.message().c_str());
        s_c880_keep_file = true;   /* (returning false here = no mods at all = the plain game, Driver 1 Pro off) */
    } else
        std::fprintf(stderr, "driver_personal C880: %s -> defaults (copy: state.toml.broken)\n", error->c_str());
    state().manager.set_root(root);   /* drops the half-read selections */
    error->clear();
    return state().manager.scan(error);
}

/* Resolve the manifest's disabled_by link against the CURRENT selection: the
 * named boolean sibling being true makes this option inert. Both the launcher
 * (greys the control) and psx_mod_option_value (returns the default instead of
 * a stale value) go through this, so the UI and the plugins can never disagree
 * about whether a control counts. */
bool option_is_disabled(const ModPackage& package, const ModOption& option) {
    if (option.disabled_by.empty()) return false;
    for (const ModOption& other : package.options) {
        if (other.feature_id != option.feature_id ||
            other.id != option.disabled_by)
            continue;
        return selected_value(package, other) == "true";
    }
    return false;
}

void build_disc_index(RuntimeMods& s) {
    s.raw_disc_index.clear();
    s.user_disc_index.clear();
    s.raw_overlay_index.clear();
    s.user_overlay_index.clear();
    for (size_t i = 0; i < s.plan.writes.size(); ++i) {
        const ModResolution::Write& write = s.plan.writes[i];
        if (write.target == ModPatchTarget::DiscRaw)
            s.raw_disc_index[(uint32_t)(write.location / 2352)].push_back(i);
        else if (write.target == ModPatchTarget::DiscUser)
            s.user_disc_index[(uint32_t)(write.location / 2048)].push_back(i);
    }
    for (size_t i = 0; i < s.plan.overlays.size(); ++i) {
        const ModResolution::Overlay& overlay = s.plan.overlays[i];
        const uint64_t sector_size =
            overlay.target == ModPatchTarget::DiscRaw ? 2352 : 2048;
        auto& index = overlay.target == ModPatchTarget::DiscRaw
            ? s.raw_overlay_index : s.user_overlay_index;
        const uint64_t first = overlay.location / sector_size;
        const uint64_t last =
            (overlay.location + overlay.payload.size() - 1) / sector_size;
        for (uint64_t lba = first; lba <= last; ++lba)
            index[(uint32_t)lba].push_back(i);
    }
}

void set_error(const std::string& error) {
    state().error = error;
}

/* C166 (driver_personal, Infrastructure #6 31.10.): mark a range executable-dirty only when the write CHANGES RAM. After a
 * savestate restore / rewind the plan is re-applied over RAM that already holds the patched bytes (= the compiled image);
 * marking every patched page dirty sent ~all of the game's text to the interpreter for the rest of the session, where
 * local jal chains skipped the mod function-entry hooks (car packs: H-tex / H-model never ran -> 'loads the Buick'). */
static int c166_off(void) {     /* PSX_C166_OFF=1: the old behaviour (A/B tests) */
    static int v = -1;
    if (v < 0) { const char* e = std::getenv("PSX_C166_OFF"); v = (e && e[0] == '1') ? 1 : 0; }
    return v;
}
static bool write_bytes_changed(uint32_t at, const std::vector<uint8_t>& bytes) {
    bool changed = c166_off() != 0;
    for (size_t i = 0; i < bytes.size(); ++i) {
        if (psx_read_byte(at + (uint32_t)i) != bytes[i]) changed = true;
        psx_write_byte(at + (uint32_t)i, bytes[i]);
    }
    return changed;
}

void apply_main_write(const ModResolution::Write& write) {
    if (write.fields.empty()) {
        if (write_bytes_changed((uint32_t)write.location, write.replacement))
            dirty_ram_mark_executable_range(
                (uint32_t)write.location & 0x1FFFFFFFu,
                (uint32_t)write.replacement.size());
        return;
    }
    for (const ModResolution::Write::Field& field : write.fields) {
        if (write_bytes_changed((uint32_t)write.location + (uint32_t)field.offset,
                                field.replacement))
            dirty_ram_mark_executable_range(
                ((uint32_t)write.location +
                 (uint32_t)field.offset) & 0x1FFFFFFFu,
                (uint32_t)field.replacement.size());
    }
}

bool restored_main_matches_plan(const RuntimeMods& s, uint32_t& failed_at) {
    std::map<uint32_t, uint8_t> desired;
    for (const ModResolution::Write& write : s.plan.writes) {
        if (write.target != ModPatchTarget::MainExe) continue;
        if (write.fields.empty()) {
            for (size_t i = 0; i < write.replacement.size(); ++i)
                desired[(uint32_t)write.location + (uint32_t)i] =
                    write.replacement[i];
        } else {
            for (const ModResolution::Write::Field& field : write.fields) {
                for (size_t i = 0; i < field.replacement.size(); ++i)
                    desired[
                        (uint32_t)write.location +
                        (uint32_t)field.offset + (uint32_t)i] =
                        field.replacement[i];
            }
        }
    }

    for (const ModResolution::Write& write : s.plan.writes) {
        if (write.target != ModPatchTarget::MainExe) continue;
        for (size_t i = 0; i < write.expected.size(); ++i) {
            const uint32_t address =
                (uint32_t)write.location + (uint32_t)i;
            const uint8_t observed = psx_read_byte(address);
            if (observed == write.expected[i]) continue;
            const auto replacement = desired.find(address);
            if (replacement != desired.end() &&
                observed == replacement->second)
                continue;
            failed_at = address;
            return false;
        }
    }
    return true;
}

bool sha256_file(const std::filesystem::path& path, std::string& out,
                 std::string* error) {
    out.clear();
    if (path.empty()) return true;
    const DiscPathResolution resolved = resolve_disc_path(path);
    const std::filesystem::path input = resolved.data;
    psx_sha256_ctx hash;
    psx_sha256_init(&hash);
    std::string extension = resolved.mount.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
        [](unsigned char c) { return (char)std::tolower(c); });
    if (extension == ".chd") {
        PS1::ISOReader disc;
        if (!disc.Open(resolved.mount.string())) {
            if (error) *error =
                "cannot decode image fingerprint: " + resolved.mount.string();
            return false;
        }
        std::array<uint8_t, 2352> sector{};
        for (uint32_t lba = 0; lba < disc.GetSectorCount(); ++lba) {
            if (!disc.ReadRawSector(lba, sector.data())) {
                if (error) *error =
                    "cannot finish decoding image fingerprint: " +
                    resolved.mount.string();
                return false;
            }
            psx_sha256_update(&hash, sector.data(), sector.size());
        }
        uint8_t digest[32];
        psx_sha256_final(&hash, digest);
        std::ostringstream text;
        for (uint8_t byte : digest)
            text << std::hex << std::setw(2) << std::setfill('0')
                 << (unsigned)byte;
        out = text.str();
        return true;
    }

    std::array<uint8_t, 1024 * 1024> buffer{};
    std::ifstream file(input, std::ios::binary);
    if (!file) {
        if (error) *error = "cannot fingerprint image: " + input.string();
        return false;
    }
    while (file) {
        file.read((char*)buffer.data(), (std::streamsize)buffer.size());
        const std::streamsize got = file.gcount();
        if (got > 0) psx_sha256_update(&hash, buffer.data(), (size_t)got);
    }
    if (!file.eof()) {
        if (error) *error =
            "cannot finish fingerprinting image: " + input.string();
        return false;
    }
    uint8_t digest[32];
    psx_sha256_final(&hash, digest);
    std::ostringstream text;
    for (uint8_t byte : digest)
        text << std::hex << std::setw(2) << std::setfill('0') << (unsigned)byte;
    out = text.str();
    return true;
}

std::filesystem::path raw_image_path(const std::filesystem::path& path,
                                     std::string* error) {
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
        [](unsigned char c) { return (char)std::tolower(c); });
    if (extension != ".cue") return path;
    std::ifstream cue(path);
    if (!cue) {
        if (error) *error = "cannot open disc CUE: " + path.string();
        return {};
    }
    std::string line;
    while (std::getline(cue, line)) {
        size_t at = line.find_first_not_of(" \t");
        if (at == std::string::npos || line.size() - at < 4) continue;
        std::string keyword = line.substr(at, 4);
        std::transform(keyword.begin(), keyword.end(), keyword.begin(),
            [](unsigned char c) { return (char)std::toupper(c); });
        if (keyword != "FILE") continue;
        at = line.find_first_not_of(" \t", at + 4);
        if (at == std::string::npos) continue;
        std::string name;
        if (line[at] == '"') {
            const size_t end = line.find('"', at + 1);
            if (end == std::string::npos) continue;
            name = line.substr(at + 1, end - at - 1);
        } else {
            const size_t end = line.find_first_of(" \t", at);
            name = line.substr(at, end - at);
        }
        return (path.parent_path() / name).lexically_normal();
    }
    if (error) *error = "disc CUE has no source file: " + path.string();
    return {};
}

bool sha256_disc_range(const std::filesystem::path& image,
                       ModPatchTarget target, uint64_t location, size_t size,
                       std::string& out, std::string* error) {
    std::string extension = image.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
        [](unsigned char c) { return (char)std::tolower(c); });
    if (extension == ".chd") {
        PS1::ISOReader disc;
        if (!disc.Open(image.string())) {
            if (error) *error = "cannot open stock CHD range: " + image.string();
            return false;
        }
        psx_sha256_ctx hash;
        psx_sha256_init(&hash);
        std::array<uint8_t, 2352> sector{};
        size_t remaining = size;
        uint64_t at = location;
        const uint64_t sector_size =
            target == ModPatchTarget::DiscRaw ? 2352u : 2048u;
        while (remaining != 0) {
            const uint64_t lba64 = at / sector_size;
            if (lba64 >= disc.GetSectorCount()) {
                if (error) *error = "overlay expected range exceeds stock CHD";
                return false;
            }
            const size_t within = (size_t)(at % sector_size);
            const bool read_ok =
                target == ModPatchTarget::DiscRaw
                    ? disc.ReadRawSector((uint32_t)lba64, sector.data())
                    : disc.ReadSector((uint32_t)lba64, sector.data());
            if (!read_ok) {
                if (error) *error = "cannot decode stock CHD overlay range";
                return false;
            }
            const size_t chunk =
                std::min(remaining, (size_t)sector_size - within);
            psx_sha256_update(&hash, sector.data() + within, chunk);
            at += chunk;
            remaining -= chunk;
        }
        uint8_t digest[32];
        psx_sha256_final(&hash, digest);
        std::ostringstream text;
        for (uint8_t byte : digest)
            text << std::hex << std::setw(2) << std::setfill('0')
                 << (unsigned)byte;
        out = text.str();
        return true;
    }

    const std::filesystem::path source = raw_image_path(image, error);
    if (source.empty()) return false;
    std::ifstream file(source, std::ios::binary);
    if (!file) {
        if (error) *error = "cannot open stock image range: " + source.string();
        return false;
    }
    file.seekg(0, std::ios::end);
    const std::streamoff file_size = file.tellg();
    if (file_size < 0) {
        if (error) *error = "cannot size stock image: " + source.string();
        return false;
    }
    psx_sha256_ctx hash;
    psx_sha256_init(&hash);
    std::array<uint8_t, 2048> bytes{};
    size_t remaining = size;
    uint64_t at = location;
    const bool raw_source = file_size > 0 &&
        ((uint64_t)file_size % 2352u) == 0;
    while (remaining != 0) {
        uint64_t physical = at;
        size_t chunk = remaining;
        if (target == ModPatchTarget::DiscUser && raw_source) {
            const uint64_t lba = at / 2048u;
            const size_t within = (size_t)(at % 2048u);
            physical = lba * 2352u + 24u + within;
            chunk = std::min(chunk, 2048u - within);
        }
        chunk = std::min(chunk, bytes.size());
        if (physical > (uint64_t)file_size ||
            chunk > (uint64_t)file_size - physical) {
            if (error) *error = "overlay expected range exceeds stock image";
            return false;
        }
        file.clear();
        file.seekg((std::streamoff)physical);
        if (!file.read((char*)bytes.data(), (std::streamsize)chunk)) {
            if (error) *error = "cannot read stock image overlay range";
            return false;
        }
        psx_sha256_update(&hash, bytes.data(), chunk);
        at += chunk;
        remaining -= chunk;
    }
    uint8_t digest[32];
    psx_sha256_final(&hash, digest);
    std::ostringstream text;
    for (uint8_t byte : digest)
        text << std::hex << std::setw(2) << std::setfill('0') << (unsigned)byte;
    out = text.str();
    return true;
}

#if defined(_WIN32)
std::wstring quote_windows_argument(const std::wstring& value) {
    if (value.find_first_of(L" \t\n\v\"") == std::wstring::npos) return value;
    std::wstring out = L"\"";
    size_t slashes = 0;
    for (wchar_t c : value) {
        if (c == L'\\') {
            ++slashes;
        } else if (c == L'"') {
            out.append(slashes * 2 + 1, L'\\');
            out.push_back(L'"');
            slashes = 0;
        } else {
            out.append(slashes, L'\\');
            slashes = 0;
            out.push_back(c);
        }
    }
    out.append(slashes * 2, L'\\');
    out.push_back(L'"');
    return out;
}
#endif

bool run_xdelta_decode(const std::filesystem::path& executable,
                       const std::filesystem::path& source,
                       const std::filesystem::path& patch,
                       const std::filesystem::path& output,
                       std::string* error) {
#if defined(_WIN32)
    std::wstring command =
        quote_windows_argument(executable.wstring()) + L" -f -n -d -s " +
        quote_windows_argument(source.wstring()) + L" " +
        quote_windows_argument(patch.wstring()) + L" " +
        quote_windows_argument(output.wstring());
    std::vector<wchar_t> mutable_command(command.begin(), command.end());
    mutable_command.push_back(L'\0');
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(executable.wstring().c_str(), mutable_command.data(),
                        nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr,
                        &startup, &process)) {
        if (error) *error = "cannot start trusted xdelta3 decoder (Windows error " +
            std::to_string((unsigned long)GetLastError()) + ")";
        return false;
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exit_code = 1;
    GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    if (exit_code != 0) {
        if (error) *error =
            "trusted xdelta3 decoder failed with exit code " + std::to_string(exit_code);
        return false;
    }
    return true;
#else
    const pid_t child = fork();
    if (child == 0) {
        execl(executable.c_str(), executable.c_str(), "-f", "-n", "-d", "-s",
              source.c_str(), patch.c_str(), output.c_str(), (char*)nullptr);
        _exit(127);
    }
    if (child < 0) {
        if (error) *error = "cannot start trusted xdelta3 decoder";
        return false;
    }
    int status = 0;
    if (waitpid(child, &status, 0) < 0 || !WIFEXITED(status) ||
        WEXITSTATUS(status) != 0) {
        if (error) *error = "trusted xdelta3 decoder failed";
        return false;
    }
    return true;
#endif
}

bool valid_cached_disc(const std::filesystem::path& path,
                       const ModResolution::DerivedDisc& derived) {
    std::error_code ec;
    return std::filesystem::is_regular_file(path, ec) &&
           std::filesystem::file_size(path, ec) == derived.output_size && !ec;
}

bool materialize_derived_disc(RuntimeMods& s, const ModResolution& plan,
                              std::filesystem::path& out, std::string* error) {
    out.clear();
    if (plan.derived_discs.empty()) return true;
    const ModResolution::DerivedDisc& derived = plan.derived_discs.front();
    std::string digest;
    if (!sha256_file(derived.patch, digest, error) ||
        digest != derived.patch_sha256) {
        if (error && error->empty())
            *error = derived.package_id + ": derived-disc patch checksum failed";
        else if (error && digest != derived.patch_sha256)
            *error = derived.package_id + ": derived-disc patch checksum failed";
        return false;
    }
    const std::filesystem::path cache_root = s.manager.root() / "cache";
    const std::filesystem::path cached = cache_root / (plan.fingerprint + ".bin");
    if (valid_cached_disc(cached, derived)) {
        out = cached;
        return true;
    }
    std::error_code ec;
    std::filesystem::create_directories(cache_root, ec);
    if (ec) {
        if (error) *error = "cannot create derived-disc cache: " + ec.message();
        return false;
    }
    const char* override_tool = std::getenv("PSXRECOMP_XDELTA3");
    const std::filesystem::path decoder =
        override_tool && override_tool[0]
            ? std::filesystem::path(override_tool)
#if defined(_WIN32)
            : s.manager.root().parent_path() / "xdelta3.exe";
#else
            : s.manager.root().parent_path() / "xdelta3";
#endif
    if (!std::filesystem::is_regular_file(decoder, ec)) {
        if (error) *error =
            "this mod needs the trusted xdelta3 decoder, but it is missing: " +
            decoder.string();
        return false;
    }
    const std::filesystem::path source = raw_image_path(s.disc_path, error);
    if (source.empty()) return false;
#if defined(_WIN32)
    const unsigned long process_id = GetCurrentProcessId();
#else
    const unsigned long process_id = (unsigned long)getpid();
#endif
    const std::filesystem::path temporary =
        cache_root / (plan.fingerprint + ".tmp." + std::to_string(process_id));
    std::filesystem::remove(temporary, ec);
    std::fprintf(stdout, "psxrecomp: building derived disc for %s...\n",
                 derived.package_id.c_str());
    if (!run_xdelta_decode(decoder, source, derived.patch, temporary, error)) {
        std::filesystem::remove(temporary, ec);
        return false;
    }
    if (!valid_cached_disc(temporary, derived)) {
        std::filesystem::remove(temporary, ec);
        if (error) *error = derived.package_id +
            ": derived disc has the wrong output size";
        return false;
    }
    if (!sha256_file(temporary, digest, error) || digest != derived.output_sha256) {
        std::filesystem::remove(temporary, ec);
        if (error && digest != derived.output_sha256)
            *error = derived.package_id + ": derived disc checksum failed";
        return false;
    }
    std::filesystem::rename(temporary, cached, ec);
    if (ec) {
        std::filesystem::remove(cached, ec);
        ec.clear();
        std::filesystem::rename(temporary, cached, ec);
    }
    if (ec) {
        std::filesystem::remove(temporary, ec);
        if (error) *error = "cannot publish derived-disc cache: " + ec.message();
        return false;
    }
    std::fprintf(stdout, "psxrecomp: cached derived disc %s\n", cached.string().c_str());
    out = cached;
    return true;
}

#if defined(RECOMP_LAUNCHER)
void copy_text(char* out, size_t capacity, const std::string& value) {
    if (!out || capacity == 0) return;
    std::snprintf(out, capacity, "%s", value.c_str());
}

int provider_package_count(void*) {
    return (int)state().manager.packages().size();
}

int provider_package_get(void*, int index, RecompLauncherCModPackage* out) {
    if (!out || index < 0) return 0;
    const auto& packages = state().manager.packages();
    if ((size_t)index >= packages.size()) return 0;
    auto item = packages.begin();
    std::advance(item, index);
    const ModPackage* package = selected_package(item->first);
    if (!package) return 0;
    std::memset(out, 0, sizeof(*out));
    copy_text(out->id, sizeof(out->id), package->id);
    copy_text(out->version, sizeof(out->version), package->version);
    copy_text(out->name, sizeof(out->name), package->name);
    copy_text(out->author, sizeof(out->author), package->author);
    out->author_link_count = std::min(
        (int)package->author_links.size(), RECOMP_LAUNCHER_MOD_AUTHOR_LINK_MAX);
    for (int i = 0; i < out->author_link_count; ++i) {
        copy_text(out->author_links[i].name, sizeof(out->author_links[i].name),
                  package->author_links[(size_t)i].name);
        copy_text(out->author_links[i].url, sizeof(out->author_links[i].url),
                  package->author_links[(size_t)i].url);
    }
    copy_text(out->description, sizeof(out->description), package->description);
    copy_text(out->license, sizeof(out->license), package->license);
    copy_text(out->source_name, sizeof(out->source_name), package->source_name);
    copy_text(out->source_url, sizeof(out->source_url), package->source_url);
    out->enabled = package_has_enabled_feature(*package);
    out->option_count = (int)package->options.size();
    out->removable = !out->enabled;
    return 1;
}

int provider_option_get(void*, const char* package_id, int index,
                        RecompLauncherCModOption* out) {
    if (!package_id || !out || index < 0) return 0;
    const ModPackage* package = selected_package(package_id);
    if (!package || (size_t)index >= package->options.size()) return 0;
    const ModOption& option = package->options[(size_t)index];
    std::memset(out, 0, sizeof(*out));
    copy_text(out->id, sizeof(out->id), option.id);
    copy_text(out->label, sizeof(out->label), option.label);
    copy_text(out->description, sizeof(out->description), option.description);
    copy_text(out->group, sizeof(out->group), option.group);
    copy_text(out->value, sizeof(out->value), selected_value(*package, option));
    copy_text(out->default_value, sizeof(out->default_value), option.default_value);
    out->type = option.type == ModOptionType::Boolean ? RECOMP_MOD_OPTION_BOOLEAN :
                option.type == ModOptionType::Choice ? RECOMP_MOD_OPTION_CHOICE :
                                                       RECOMP_MOD_OPTION_INTEGER;
    out->min_value = option.min_value;
    out->max_value = option.max_value;
    out->step = option.step;
    out->choice_count = (int)option.choices.size();
    out->disabled = option_is_disabled(*package, option) ? 1 : 0;
    return 1;
}

int provider_choice_get(void*, const char* package_id, const char* option_id,
                        int index, RecompLauncherCModChoice* out) {
    if (!package_id || !option_id || !out || index < 0) return 0;
    const ModPackage* package = selected_package(package_id);
    if (!package) return 0;
    const auto option = std::find_if(package->options.begin(), package->options.end(),
        [&](const ModOption& value) { return value.id == option_id; });
    if (option == package->options.end() || (size_t)index >= option->choices.size()) return 0;
    std::memset(out, 0, sizeof(*out));
    copy_text(out->value, sizeof(out->value), option->choices[(size_t)index].value);
    copy_text(out->label, sizeof(out->label), option->choices[(size_t)index].label);
    return 1;
}

template <typename Callback>
int mutate(Callback callback);

bool provider_feature_at(int index, const ModPackage*& package,
                         const ModFeature*& feature) {
    if (index < 0) return false;
    for (const auto& [package_id, versions] : state().manager.packages()) {
        (void)versions;
        const ModPackage* selected = selected_package(package_id);
        if (!selected) continue;
        for (const ModFeature& candidate : selected->features) {
            if (index-- == 0) {
                package = selected;
                feature = &candidate;
                return true;
            }
        }
    }
    return false;
}

std::vector<const ModOption*> provider_feature_options(
    const ModPackage& package, const std::string& feature_id) {
    std::vector<const ModOption*> out;
    for (const ModOption& option : package.options)
        if (option.feature_id == feature_id) out.push_back(&option);
    return out;
}

bool diagnostic_matches(const ModResolution::Diagnostic& diagnostic,
                        const std::string& package_id,
                        const std::string& feature_id) {
    return (diagnostic.package_id == package_id &&
            diagnostic.feature_id == feature_id) ||
           (diagnostic.other_package_id == package_id &&
            diagnostic.other_feature_id == feature_id);
}

int provider_feature_count(void*) {
    int count = 0;
    for (const auto& [package_id, versions] : state().manager.packages()) {
        (void)versions;
        const ModPackage* package = selected_package(package_id);
        if (package) count += (int)package->features.size();
    }
    return count;
}

int provider_feature_get(void*, int index, RecompLauncherCModFeature* out) {
    if (!out) return 0;
    const ModPackage* package = nullptr;
    const ModFeature* feature = nullptr;
    if (!provider_feature_at(index, package, feature)) return 0;
    std::memset(out, 0, sizeof(*out));
    copy_text(out->id, sizeof(out->id), feature->id);
    copy_text(out->package_id, sizeof(out->package_id), package->id);
    copy_text(out->package_version, sizeof(out->package_version), package->version);
    copy_text(out->package_name, sizeof(out->package_name), package->name);
    copy_text(out->name, sizeof(out->name), feature->name);
    copy_text(out->author, sizeof(out->author),
              feature->author.empty() ? package->author : feature->author);
    out->author_link_count = std::min(
        (int)package->author_links.size(), RECOMP_LAUNCHER_MOD_AUTHOR_LINK_MAX);
    for (int i = 0; i < out->author_link_count; ++i) {
        copy_text(out->author_links[i].name, sizeof(out->author_links[i].name),
                  package->author_links[(size_t)i].name);
        copy_text(out->author_links[i].url, sizeof(out->author_links[i].url),
                  package->author_links[(size_t)i].url);
    }
    copy_text(out->description, sizeof(out->description), feature->description);
    copy_text(out->source_name, sizeof(out->source_name), package->source_name);
    copy_text(out->source_url, sizeof(out->source_url), package->source_url);
    copy_text(out->group, sizeof(out->group), feature->group);
    out->hidden = feature->hidden ? 1 : 0;
    out->locked_on = c880_locked(package->id, feature->id) ? 1 : 0;   /* driver_personal C880 */
    out->enabled =
        state().manager.feature_enabled(package->id, feature->id) ? 1 : 0;
    out->option_count =
        (int)provider_feature_options(*package, feature->id).size();
    for (const ModResolution::Diagnostic& diagnostic :
         state().validation.diagnostics) {
        if (!diagnostic_matches(diagnostic, package->id, feature->id)) continue;
        out->has_error = 1;
        copy_text(out->status, sizeof(out->status), diagnostic.message);
        break;
    }
    return 1;
}

int provider_feature_option_get(void*, const char* package_id,
                                const char* feature_id, int index,
                                RecompLauncherCModOption* out) {
    if (!package_id || !feature_id || !out || index < 0) return 0;
    const ModPackage* package = selected_package(package_id);
    if (!package) return 0;
    const auto options = provider_feature_options(*package, feature_id);
    if ((size_t)index >= options.size()) return 0;
    const ModOption& option = *options[(size_t)index];
    std::memset(out, 0, sizeof(*out));
    copy_text(out->id, sizeof(out->id), option.id);
    copy_text(out->label, sizeof(out->label), option.label);
    copy_text(out->description, sizeof(out->description), option.description);
    copy_text(out->group, sizeof(out->group), option.group);
    copy_text(out->value, sizeof(out->value),
              state().manager.feature_option_value(
                  package_id, feature_id, option.id));
    copy_text(out->default_value, sizeof(out->default_value),
              option.default_value);
    out->type = option.type == ModOptionType::Boolean
        ? RECOMP_MOD_OPTION_BOOLEAN
        : option.type == ModOptionType::Choice
            ? RECOMP_MOD_OPTION_CHOICE : RECOMP_MOD_OPTION_INTEGER;
    out->min_value = option.min_value;
    out->max_value = option.max_value;
    out->step = option.step;
    out->choice_count = (int)option.choices.size();
    out->disabled = option_is_disabled(*package, option) ? 1 : 0;
    return 1;
}

int provider_feature_choice_get(void*, const char* package_id,
                                const char* feature_id,
                                const char* option_id, int index,
                                RecompLauncherCModChoice* out) {
    if (!package_id || !feature_id || !option_id || !out || index < 0)
        return 0;
    const ModPackage* package = selected_package(package_id);
    if (!package) return 0;
    const auto option = std::find_if(
        package->options.begin(), package->options.end(),
        [&](const ModOption& value) {
            return value.feature_id == feature_id && value.id == option_id;
        });
    if (option == package->options.end() ||
        (size_t)index >= option->choices.size()) return 0;
    std::memset(out, 0, sizeof(*out));
    copy_text(out->value, sizeof(out->value),
              option->choices[(size_t)index].value);
    copy_text(out->label, sizeof(out->label),
              option->choices[(size_t)index].label);
    return 1;
}

int provider_feature_enable(void*, const char* package_id,
                            const char* feature_id, int enabled) {
    if (!package_id || !feature_id) return 0;
    return mutate([&](std::string& error) {
        if (!enabled && c880_locked(package_id, feature_id)) {   /* driver_personal C880 */
            error = "Driver 1 Pro is always on.";
            return false;
        }
        const ModFeature* feature =
            state().manager.selected_feature(package_id, feature_id);
        if (feature && feature->legacy)
            return state().manager.set_enabled(
                package_id, enabled != 0, &error);
        return state().manager.set_feature_enabled(
            package_id, feature_id, enabled != 0, &error);
    });
}

int provider_feature_set_option(void*, const char* package_id,
                                const char* feature_id,
                                const char* option_id,
                                const char* value) {
    if (!package_id || !feature_id || !option_id || !value) return 0;
    return mutate([&](std::string& error) {
        const ModFeature* feature =
            state().manager.selected_feature(package_id, feature_id);
        if (feature && feature->legacy)
            return state().manager.set_option(
                package_id, option_id, value, &error);
        return state().manager.set_feature_option(
            package_id, feature_id, option_id, value, &error);
    });
}

int provider_feature_resource_count(void*, const char* package_id,
                                    const char* feature_id) {
    if (!package_id || !feature_id) return 0;
    const ModPackage* package = selected_package(package_id);
    if (!package) return 0;
    return (int)std::count_if(
        package->resources.begin(), package->resources.end(),
        [&](const ModResource& resource) {
            return resource.feature_id == feature_id;
        });
}

int provider_feature_resource_get(void*, const char* package_id,
                                  const char* feature_id, int index,
                                  RecompLauncherCModResource* out) {
    if (!package_id || !feature_id || !out || index < 0) return 0;
    const ModPackage* package = selected_package(package_id);
    if (!package) return 0;
    for (const ModResource& resource : package->resources) {
        if (resource.feature_id != feature_id) continue;
        if (index-- != 0) continue;
        const std::filesystem::path path =
            state().manager.feature_resource_path(
                package_id, feature_id, resource.id);
        std::error_code ec;
        const bool directory =
            resource.format == "directory" || resource.format == "folder";
        const bool verified = !path.empty() &&
            (directory ? std::filesystem::is_directory(path, ec)
                       : std::filesystem::is_regular_file(path, ec));
        std::memset(out, 0, sizeof(*out));
        copy_text(out->id, sizeof(out->id), resource.id);
        copy_text(out->label, sizeof(out->label), resource.label);
        copy_text(out->description, sizeof(out->description),
                  resource.description);
        copy_text(out->path, sizeof(out->path), path.string());
        copy_text(out->status, sizeof(out->status),
                  path.empty() ? "Not selected" :
                      (verified ? "Selected" : "Selected path is missing"));
        copy_text(out->file_patterns, sizeof(out->file_patterns),
                  resource.file_patterns);
        copy_text(out->file_description, sizeof(out->file_description),
                  resource.file_description);
        out->required = resource.required ? 1 : 0;
        out->verified = verified ? 1 : 0;
        copy_text(out->format, sizeof(out->format), resource.format);
        return 1;
    }
    return 0;
}

int provider_feature_resource_set_path(void*, const char* package_id,
                                       const char* feature_id,
                                       const char* resource_id,
                                       const char* path) {
    if (!package_id || !feature_id || !resource_id || !path) return 0;
    return mutate([&](std::string& error) {
        return state().manager.set_feature_resource_path(
            package_id, feature_id, resource_id,
            std::filesystem::path(path), &error);
    });
}

int provider_diagnostic_count(void*, const char* package_id,
                              const char* feature_id) {
    if (!package_id || !feature_id) return 0;
    return (int)std::count_if(
        state().validation.diagnostics.begin(),
        state().validation.diagnostics.end(),
        [&](const ModResolution::Diagnostic& diagnostic) {
            return diagnostic_matches(diagnostic, package_id, feature_id);
        });
}

int provider_diagnostic_get(void*, const char* package_id,
                            const char* feature_id, int index,
                            RecompLauncherCModDiagnostic* out) {
    if (!package_id || !feature_id || !out || index < 0) return 0;
    for (const ModResolution::Diagnostic& diagnostic :
         state().validation.diagnostics) {
        if (!diagnostic_matches(diagnostic, package_id, feature_id)) continue;
        if (index-- != 0) continue;
        std::memset(out, 0, sizeof(*out));
        out->severity = 2;
        copy_text(out->resource, sizeof(out->resource), diagnostic.resource);
        copy_text(out->message, sizeof(out->message), diagnostic.message);
        const bool primary = diagnostic.package_id == package_id &&
                             diagnostic.feature_id == feature_id;
        copy_text(out->related_package_id, sizeof(out->related_package_id),
                  primary ? diagnostic.other_package_id :
                            diagnostic.package_id);
        copy_text(out->related_feature_id, sizeof(out->related_feature_id),
                  primary ? diagnostic.other_feature_id :
                            diagnostic.feature_id);
        return 1;
    }
    return 0;
}

int provider_version_count(void*, const char* package_id) {
    if (!package_id) return 0;
    const auto package = state().manager.packages().find(package_id);
    return package == state().manager.packages().end() ? 0 : (int)package->second.size();
}

int provider_version_get(void*, const char* package_id, int index,
                         RecompLauncherCModVersion* out) {
    if (!package_id || !out || index < 0) return 0;
    const auto package = state().manager.packages().find(package_id);
    if (package == state().manager.packages().end() ||
        (size_t)index >= package->second.size()) return 0;
    auto version = package->second.begin();
    std::advance(version, index);
    std::memset(out, 0, sizeof(*out));
    copy_text(out->version, sizeof(out->version), version->first);
    const ModPackage* selected = selected_package(package_id);
    out->selected = selected && selected->version == version->first;
    out->removable = !out->selected ||
                     !selected || !package_has_enabled_feature(*selected);
    return 1;
}

/* driver_personal C776 (Infrastructure #295, optimisation): RuntimeMods.validation is only read for its diagnostics,
 * but it was a full copy of the resolved plan, including every disc overlay's payload: for Driver 1 Pro that is every
 * converted city level (16 files of 10-17 MB), held a second time in RAM for the whole session (~300 MB), and in the
 * launcher after each Mods change. PSX_C776=1 (default OFF): the validation copy keeps everything but the overlay payloads
 * (the plan keeps its own for the disc reads; no reader of validation.overlays[].payload exists). Host-only. */
static bool c776_on() {
    static int v = -1;
    if (v < 0) {
        const char* e = std::getenv("PSX_C776");
        v = (e && e[0] == '1') ? 1 : 0;
    }
    return v == 1;
}
static void c776_drop_payloads(ModResolution& r) {
    if (!c776_on()) return;
    for (ModResolution::Overlay& o : r.overlays) std::vector<uint8_t>().swap(o.payload);
}
static void c776_set_validation(ModResolution& dst, ModResolution& plan) {
    if (!c776_on()) { dst = plan; return; }
    std::vector<std::vector<uint8_t>> keep;          /* move the payloads aside so the copy does not duplicate them */
    keep.reserve(plan.overlays.size());
    for (ModResolution::Overlay& o : plan.overlays) keep.push_back(std::move(o.payload));
    dst = plan;
    for (size_t i = 0; i < keep.size(); ++i) plan.overlays[i].payload = std::move(keep[i]);
    c776_drop_payloads(dst);
}

template <typename Callback>
int mutate(Callback callback) {
    std::string error;
    if (!callback(error)) {
        set_error(error);
        return 0;
    }
    c880_enforce();   /* driver_personal C880 */
    if (!state().disc_path.empty())
    {
        state().validation = state().manager.resolve(
            state().game_id, state().exe_sha256, state().disc_sha256);
        c776_drop_payloads(state().validation);   /* driver_personal C776 */
    }
    else
        state().validation = {};
    state().error.clear();
    return 1;
}

int provider_install(void*, const char* path) {
    if (!path) return 0;
    return mutate([&](std::string& error) {
        std::string id, version;
        if (!state().manager.install_archive(path, &id, &version, &error)) return false;
        if (!state().manager.scan(&error)) return false;
        return state().manager.select_version(id, version, &error);
    });
}

int provider_remove(void*, const char* id, const char* version) {
    if (!id || !version) return 0;
    return mutate([&](std::string& error) {
        return state().manager.remove_version(id, version, &error);
    });
}

int provider_enable(void*, const char* id, int enabled) {
    if (!id) return 0;
    return mutate([&](std::string& error) {
        return state().manager.set_enabled(id, enabled != 0, &error);
    });
}

int provider_select(void*, const char* id, const char* version) {
    if (!id || !version) return 0;
    return mutate([&](std::string& error) {
        return state().manager.select_version(id, version, &error);
    });
}

int provider_set_option(void*, const char* id, const char* option, const char* value) {
    if (!id || !option || !value) return 0;
    return mutate([&](std::string& error) {
        return state().manager.set_option(id, option, value, &error);
    });
}

int provider_commit(void*, const char* image_path) {
    std::string error;
    if (!mod_runtime_commit(image_path ? std::filesystem::path(image_path) :
                                      std::filesystem::path(), &error)) {
        set_error(error);
        return 0;
    }
    state().error.clear();
    return 1;
}

int provider_commit_netplay(void*, const char* image_path) {
    (void)image_path;
    std::string error;
    if (!mod_runtime_clear_for_netplay(&error)) {
        set_error(error);
        return 0;
    }
    state().error.clear();
    return 1;
}

const char* provider_error(void*) {
    return state().error.c_str();
}

RecompLauncherCModProvider provider = {
    nullptr,
    provider_package_count,
    provider_package_get,
    provider_option_get,
    provider_choice_get,
    provider_version_count,
    provider_version_get,
    provider_install,
    provider_remove,
    provider_enable,
    provider_select,
    provider_set_option,
    provider_commit,
    provider_error,
    provider_feature_count,
    provider_feature_get,
    provider_feature_option_get,
    provider_feature_choice_get,
    provider_feature_enable,
    provider_feature_set_option,
    provider_diagnostic_count,
    provider_diagnostic_get,
    nullptr, /* archive_extension — PSX defaults */
    nullptr, /* archive_description */
    provider_commit_netplay,
    provider_feature_resource_count,
    provider_feature_resource_get,
    provider_feature_resource_set_path,
};
#endif

} // namespace

bool mod_runtime_initialize(const std::filesystem::path& root,
                            const std::string& game_id,
                            uint32_t game_entry_pc,
                            const std::filesystem::path& exe_path,
                            std::string* error) {
    RuntimeMods& s = state();
    s.manager.set_root({});
    s.plan = {};
    s.validation = {};
    s.raw_disc_index.clear();
    s.user_disc_index.clear();
    s.raw_overlay_index.clear();
    s.user_overlay_index.clear();
    s.game_id.clear();
    s.error.clear();
    s.exe_sha256.clear();
    s.disc_sha256.clear();
    s.disc_path.clear();
    s.effective_disc_path.clear();
    s.entry_phys = 0;
    s.initialized = false;
    s.main_applied = false;
    s.disc_enabled = false;
    s.disc_guard_failed = false;
    s.manager.set_root(root);
    s.game_id = game_id;
    s.entry_phys = game_entry_pc & 0x1FFFFFFFu;
    if (!s.manager.scan(&s.error) ||
        (!s.manager.load_state(&s.error) && !c880_recover_state(root, &s.error))) {   /* driver_personal C880 */
        if (error) *error = s.error;
        return false;
    }
    c880_enforce();   /* driver_personal C880 */
    if (!sha256_file(exe_path, s.exe_sha256, &s.error)) {
        /* Release installs commonly do not carry a loose PS-X EXE; game-id and
         * expected-byte guards remain available in that case. */
        s.exe_sha256.clear();
        s.error.clear();
    }
    s.initialized = true;
    return true;
}

bool mod_runtime_clear_for_netplay(std::string* error) {
    RuntimeMods& s = state();
    if (!s.initialized) {
        if (error) error->clear();
        return true;
    }
    s.plan = {};
    s.validation = {};
    s.raw_disc_index.clear();
    s.user_disc_index.clear();
    s.raw_overlay_index.clear();
    s.user_overlay_index.clear();
    s.effective_disc_path.clear();
    s.main_applied = false;
    s.disc_enabled = false;
    s.disc_guard_failed = false;
    s.error.clear();
    if (error) error->clear();
    std::fprintf(stdout, "psxrecomp: mods cleared for netplay (vanilla session)\n");
    return true;
}

bool mod_runtime_commit(const std::filesystem::path& disc_path, std::string* error) {
    RuntimeMods& s = state();
    if (!s.initialized) return true;
    if (disc_path != s.disc_path) {
        std::string hash_error;
        std::string digest;
        if (!sha256_file(disc_path, digest, &hash_error)) digest.clear();
        s.disc_path = disc_path;
        s.disc_sha256 = std::move(digest);
    }
    c880_enforce();   /* driver_personal C880 */
    ModResolution plan =
        s.manager.resolve(s.game_id, s.exe_sha256, s.disc_sha256);
    c776_set_validation(s.validation, plan);   /* driver_personal C776: was s.validation = plan; */
    if (!plan.ok) {
        s.error.clear();
        for (const std::string& item : plan.errors) {
            if (!s.error.empty()) s.error += "\n";
            s.error += item;
        }
        if (error) *error = s.error;
        return false;
    }
    for (const ModResolution::Overlay& overlay : plan.overlays) {
        if (overlay.expected_sha256.empty()) continue;
        std::string actual;
        if (!sha256_disc_range(
                s.disc_path, overlay.target, overlay.location,
                overlay.payload.size(), actual, &s.error) ||
            actual != overlay.expected_sha256) {
            if (s.error.empty())
                s.error = overlay.package_id + "/" + overlay.feature_id +
                    ": stock overlay range checksum failed";
            if (error) *error = s.error;
            return false;
        }
    }
    std::filesystem::path effective_disc;
    if (!materialize_derived_disc(s, plan, effective_disc, &s.error)) {
        if (error) *error = s.error;
        return false;
    }
    if (!s_c880_keep_file && !s.manager.save_state(&s.error)) {
        /* C908: the selection is valid and in memory, only saving it failed: play on, the file keeps the last saved choice */
        std::fprintf(stderr, "driver_personal C908: Mods choice not saved: %s\n", s.error.c_str());
        s.error.clear();
    }
    s.plan = std::move(plan);
    build_disc_index(s);
    s.effective_disc_path = std::move(effective_disc);
    s.main_applied = false;
    s.error.clear();
    return true;
}

const std::string& mod_runtime_fingerprint() {
    return state().plan.fingerprint;
}

const std::filesystem::path& mod_runtime_effective_disc_path() {
    return state().effective_disc_path;
}

#if defined(RECOMP_LAUNCHER)
const RecompLauncherCModProvider* mod_runtime_launcher_provider() {
    return &provider;
}
#endif

} // namespace PSXRecompV4

extern "C" void mod_runtime_on_dispatch(uint32_t target) {
    using namespace PSXRecompV4;
    RuntimeMods& s = state();
    if (!s.initialized || s.main_applied ||
        (target & 0x1FFFFFFFu) != s.entry_phys) return;

    for (const ModResolution::Write& write : s.plan.writes) {
        if (write.target != ModPatchTarget::MainExe) continue;
        for (size_t i = 0; i < write.expected.size(); ++i) {
            if (psx_read_byte((uint32_t)write.location + (uint32_t)i) !=
                write.expected[i]) {
                std::fprintf(stderr,
                    "psxrecomp: mod plan %s rejected at 0x%08X "
                    "(expected-byte guard failed; booting unmodified)\n",
                    s.plan.fingerprint.c_str(),
                    (unsigned)((uint32_t)write.location + (uint32_t)i));
                s.main_applied = true;
                return;
            }
        }
    }
    for (const ModResolution::Write& write : s.plan.writes) {
        if (write.target != ModPatchTarget::MainExe) continue;
        apply_main_write(write);
    }
    s.main_applied = true;
    if (!s.plan.writes.empty())
        std::fprintf(stdout, "psxrecomp: applied mod plan %s\n",
                     s.plan.fingerprint.c_str());
}

/* driver_personal C862 (#371, user probe 77b 12.12.: 'look at the cars, they are inverted' after a rewind with MIRROR on): the
 * re-apply below wrote every plan word back over the restored RAM, also words a plugin had changed at run time on purpose
 * (C642 MIRROR's car-body cull words 0x8003E0E0 / 0x8003E378..84 sit inside C66's plan words -> half the cull group back to
 * the plan, C642 then left the mixed group alone: car bodies inside-out for the rest of the session). CHI_C862=1, REWIND loads
 * only (a ring state is always this session's, this plan's): a plan word (aligned 4-byte chunk of a write) is re-applied only
 * where the restored RAM still holds the exe's own expected bytes; already the plan's = nothing to do; anything else (a
 * plugin's code word) is kept = the snapshot as it was. Off / F-key state loads = the old full re-apply. */
extern "C" int psx_rewind_in_load(void);
extern "C" int psx_state_load_same_session(void);   /* C862 step 2: an F-key state this session wrote */
static int c862_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = std::getenv("CHI_C862"); v = (e && e[0] == '1') ? 1 : 0; }
    return v;
}
static void c862_apply_span(uint32_t at, const uint8_t* exp, const uint8_t* rep, size_t n, uint32_t* kept, uint32_t* wrote) {
    size_t i = 0;
    while (i < n) {
        size_t k = 4u - ((at + (uint32_t)i) & 3u);
        if (k > n - i) k = n - i;
        bool is_exp = true, is_rep = true;
        for (size_t j = 0; j < k; ++j) {
            const uint8_t b = psx_read_byte(at + (uint32_t)(i + j));
            if (b != exp[i + j]) is_exp = false;
            if (b != rep[i + j]) is_rep = false;
        }
        if (is_exp && !is_rep) {
            for (size_t j = 0; j < k; ++j) psx_write_byte(at + (uint32_t)(i + j), rep[i + j]);
            dirty_ram_mark_executable_range((at + (uint32_t)i) & 0x1FFFFFFFu, (uint32_t)k);
            ++*wrote;
        } else if (!is_exp && !is_rep) {
            ++*kept;
        }
        i += k;
    }
}
static bool c862_reapply(const PSXRecompV4::RuntimeMods& s) {
    uint32_t kept = 0, wrote = 0;
    {   /* C862 step 2: a state from before the exe load holds none of the plan -> the old full re-apply */
        bool any = false;
        for (const PSXRecompV4::ModResolution::Write& write : s.plan.writes) {
            if (write.target != PSXRecompV4::ModPatchTarget::MainExe || !write.fields.empty() || write.replacement.empty()) continue;
            bool same = true;
            for (size_t i = 0; i < write.replacement.size() && same; ++i)
                if (psx_read_byte((uint32_t)write.location + (uint32_t)i) != write.replacement[i]) same = false;
            if (same && write.replacement != write.expected) { any = true; break; }
        }
        if (!any) return false;
    }
    for (const PSXRecompV4::ModResolution::Write& write : s.plan.writes) {
        if (write.target != PSXRecompV4::ModPatchTarget::MainExe) continue;
        const uint32_t at = (uint32_t)write.location;
        if (write.fields.empty()) {
            if (write.expected.size() < write.replacement.size()) { PSXRecompV4::apply_main_write(write); continue; }
            c862_apply_span(at, write.expected.data(), write.replacement.data(), write.replacement.size(), &kept, &wrote);
        } else {
            for (const PSXRecompV4::ModResolution::Write::Field& field : write.fields) {
                if (field.offset + field.replacement.size() > write.expected.size()) {
                    PSXRecompV4::apply_main_write(write); break;
                }
                c862_apply_span(at + (uint32_t)field.offset, write.expected.data() + (size_t)field.offset,
                                field.replacement.data(), field.replacement.size(), &kept, &wrote);
            }
        }
    }
    static uint32_t s_logged;
    if (s_logged++ < 8u)
        std::fprintf(stdout, "psxrecomp: C862 rewind: plan words kept %u (changed at run time), re-applied %u\n",
                     (unsigned)kept, (unsigned)wrote);
    return true;
}

extern "C" void mod_runtime_on_savestate_loaded(void) {
    using namespace PSXRecompV4;
    RuntimeMods& s = state();
    if (!s.initialized || !s.plan.ok) return;

    if (!s.main_applied) {
        uint32_t failed_at = 0;
        if (!restored_main_matches_plan(s, failed_at)) {
            std::fprintf(stderr,
                "psxrecomp: mod plan %s rejected after savestate restore at "
                "0x%08X (expected-byte guard failed)\n",
                s.plan.fingerprint.c_str(), (unsigned)failed_at);
            return;
        }
    }

    bool applied = false;
    if (s.main_applied && c862_on() && (psx_rewind_in_load() || psx_state_load_same_session())) {   /* driver_personal C862 */
        if (c862_reapply(s)) return;
    }
    for (const ModResolution::Write& write : s.plan.writes) {
        if (write.target != ModPatchTarget::MainExe) continue;
        apply_main_write(write);
        applied = true;
    }
    s.main_applied = true;
    if (applied)
        std::fprintf(stdout,
            "psxrecomp: reapplied mod plan %s after savestate restore\n",
            s.plan.fingerprint.c_str());
}

extern "C" void mod_runtime_enable_disc_patches(void) {
    PSXRecompV4::state().disc_enabled = true;
}

extern "C" void mod_runtime_activate_plugins(void) {
    using namespace PSXRecompV4;
    RuntimeMods& s = state();
    if (!s.initialized || !s.plan.ok) return;
    for (const ModResolution::Plugin& plugin : s.plan.plugins) {
        s.current_plugin = &plugin;
        mod_invoke_activation_plugin(plugin.id);
        s.current_plugin = nullptr;
    }
}

/* C634 test aid (driver_personal Infrastructure #230, 26.11.; PSX_C634=1, default OFF, inert without it): every host input a
 * plugin gives the guest, per game frame, to diff a live run against its replay. Records (binary, c634_<pass>.bin in the cwd,
 * pass = frame-counter restarts): kind 0 = one function-entry plugin call (hook address, ra / a0 / sp before, number + hash
 * of its guest writes, hash of gpr / hi / lo after vs before); kind 1 = one vblank plugin call (writes); kind 2 = a snapshot
 * at the entry of a PSX_C634_SNAP function (before its plugins): main RAM hash per 1 KB block, mod memory (PSX_C634_MODKB)
 * per 1 KB, scratchpad raw, GTE data / control; kind 3 = a guest vblank edge (cycle count). PSX_C634_FC = the frame counter
 * word (default Driver 1's 0x800970D8), PSX_C634_LO / _HI = the frame window. */
#include "cpu_state.h"
extern "C" uint8_t *memory_get_ram_ptr(void);
extern "C" uint8_t *memory_get_scratchpad_ptr(void);
static int s_c634 = -1, s_c634_inv;
static uint32_t s_c634_fc_addr = 0x800970D8u, s_c634_lo, s_c634_hi = 0xFFFFFFFFu, s_c634_modkb = 512u, s_c634_pass,
                s_c634_lastfc = 0xFFFFFFFFu;
static uint32_t s_c634_snap[8], s_c634_nsnap, s_c634_wn;
static uint32_t s_c634_wl[1024], s_c634_wln, s_c634_wfn[8], s_c634_nwfn;   /* PSX_C634_WFN: full write lists of these hooks (kind 4) */
static uint32_t s_c634_full_lo = 1u, s_c634_full_hi;   /* PSX_C634_FULL=lo+hi: whole RAM + mod memory at the first SNAP */
static uint32_t s_c634_raw[16][2], s_c634_nraw;   /* PSX_C634_RAW=addr+len+addr+len..: raw words at every SNAP (kind 5) */
static uint64_t s_c634_wh;
static FILE* s_c634_f;
static int c634_on(void) {
    if (s_c634 < 0) {
        const char* e = std::getenv("PSX_C634"); s_c634 = e && *e == '1';
        if ((e = std::getenv("PSX_C634_FC")) && *e) s_c634_fc_addr = (uint32_t)std::strtoul(e, nullptr, 0);
        if ((e = std::getenv("PSX_C634_LO")) && *e) s_c634_lo = (uint32_t)std::strtoul(e, nullptr, 0);
        if ((e = std::getenv("PSX_C634_HI")) && *e) s_c634_hi = (uint32_t)std::strtoul(e, nullptr, 0);
        if ((e = std::getenv("PSX_C634_MODKB")) && *e) s_c634_modkb = (uint32_t)std::strtoul(e, nullptr, 0);
        if ((e = std::getenv("PSX_C634_FULL")) && *e) { char* t; s_c634_full_lo = (uint32_t)std::strtoul(e, &t, 0);
            s_c634_full_hi = *t == '+' ? (uint32_t)std::strtoul(t + 1, nullptr, 0) : s_c634_full_lo; }
        if ((e = std::getenv("PSX_C634_RAW")) && *e)
            for (const char* q = e; q && *q && s_c634_nraw < 16u; ) {
                char* t; uint32_t ad = (uint32_t)std::strtoul(q, &t, 0); if (*t != '+') break;
                uint32_t ln = (uint32_t)std::strtoul(t + 1, &t, 0);
                s_c634_raw[s_c634_nraw][0] = ad; s_c634_raw[s_c634_nraw][1] = ln > 4096u ? 4096u : ln; s_c634_nraw++;
                q = *t == '+' ? t + 1 : nullptr;
            }
        if ((e = std::getenv("PSX_C634_WFN")) && *e)
            for (const char* q = e; q && *q && s_c634_nwfn < 8u; q = std::strpbrk(q, ",+") ? std::strpbrk(q, ",+") + 1 : nullptr)
                s_c634_wfn[s_c634_nwfn++] = (uint32_t)std::strtoul(q, nullptr, 0);
        if ((e = std::getenv("PSX_C634_SNAP")) && *e)
            for (const char* q = e; q && *q && s_c634_nsnap < 8u; q = std::strpbrk(q, ",+") ? std::strpbrk(q, ",+") + 1 : nullptr)
                s_c634_snap[s_c634_nsnap++] = (uint32_t)std::strtoul(q, nullptr, 0);
    }
    return s_c634;
}
static inline uint64_t c634_mix(uint64_t h, uint64_t v) { h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2); return h * 0x100000001B3ull; }
/* the frame counter, with the pass / file switch; 0xFFFFFFFF = outside the window (nothing recorded) */
static uint32_t c634_frame(void) {
    if (!psx_mod_game_started()) return 0xFFFFFFFFu;
    uint32_t fc = psx_read_word(s_c634_fc_addr);
    if (s_c634_lastfc == 0xFFFFFFFFu || (fc < s_c634_lastfc && s_c634_lastfc - fc > 50u)) {   /* a restart */
        s_c634_pass++;
        if (s_c634_f) { std::fclose(s_c634_f); s_c634_f = nullptr; }
    }
    if (fc != s_c634_lastfc && s_c634_f) std::fflush(s_c634_f);
    s_c634_lastfc = fc;
    if (fc < s_c634_lo || fc > s_c634_hi) return 0xFFFFFFFFu;
    if (!s_c634_f) {
        char p[64]; std::snprintf(p, sizeof p, "c634_%u.bin", (unsigned)s_c634_pass);
        s_c634_f = std::fopen(p, "wb");
    }
    return s_c634_f ? fc : 0xFFFFFFFFu;
}
static void c634_rec(uint32_t kind, uint32_t fc, const uint32_t* w, uint32_t n) {
    uint32_t h[4] = { 0x34364343u, kind, fc, n };
    std::fwrite(h, 4, 4, s_c634_f);
    if (n) std::fwrite(w, 4, n, s_c634_f);
}
static uint64_t c634_regs(const CPUState* c) {
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < 32; i++) h = c634_mix(h, c->gpr[i]);
    return c634_mix(c634_mix(h, c->hi), c->lo);
}
static void c634_snapshot(const CPUState* cpu, uint32_t fc, uint32_t address) {
    static std::vector<uint32_t> w;
    uint32_t nmod = s_c634_modkb;
    w.assign(8u + 2048u + nmod + 256u + 64u, 0u);
    w[0] = address; w[1] = (uint32_t)psx_cycle_count; w[2] = (uint32_t)(psx_cycle_count >> 32); w[3] = nmod;
    const uint8_t* ram = memory_get_ram_ptr();
    for (uint32_t b = 0; b < 2048u; b++) {
        uint64_t h = 1469598103934665603ull;
        const uint32_t* q = (const uint32_t*)(ram + 1024u * b);
        for (uint32_t k = 0; k < 256u; k++) h = c634_mix(h, q[k]);
        w[8u + b] = (uint32_t)(h ^ (h >> 32));
    }
    for (uint32_t b = 0; b < nmod; b++) {
        uint64_t h = 1469598103934665603ull;
        for (uint32_t k = 0; k < 256u; k++) h = c634_mix(h, psx_read_word(0x9F000000u + 1024u * b + 4u * k));
        w[8u + 2048u + b] = (uint32_t)(h ^ (h >> 32));
    }
    std::memcpy(&w[8u + 2048u + nmod], memory_get_scratchpad_ptr(), 1024u);
    for (int i = 0; i < 32; i++) {
        w[8u + 2048u + nmod + 256u + (uint32_t)i] = cpu->gte_data[i];
        w[8u + 2048u + nmod + 256u + 32u + (uint32_t)i] = cpu->gte_ctrl[i];
    }
    c634_rec(2u, fc, w.data(), (uint32_t)w.size());
    if (s_c634_nsnap && address == s_c634_snap[0] && fc >= s_c634_full_lo && fc <= s_c634_full_hi) {
        char p[64]; std::snprintf(p, sizeof p, "c634full_%u_f%u.bin", (unsigned)s_c634_pass, (unsigned)fc);
        FILE* fo = std::fopen(p, "wb");
        if (fo) {
            std::fwrite(ram, 1, 0x200000u, fo);
            static std::vector<uint32_t> mm; mm.resize(256u * nmod);
            for (uint32_t k = 0; k < 256u * nmod; k++) mm[k] = psx_read_word(0x9F000000u + 4u * k);
            std::fwrite(mm.data(), 4, mm.size(), fo);
            std::fwrite(memory_get_scratchpad_ptr(), 1, 1024u, fo);
            std::fclose(fo);
        }
    }
    for (uint32_t r = 0; r < s_c634_nraw; r++) {
        static uint32_t rw[2 + 1024];
        uint32_t nw = s_c634_raw[r][1] / 4u; rw[0] = address; rw[1] = s_c634_raw[r][0];
        for (uint32_t k = 0; k < nw; k++) rw[2 + k] = psx_read_word(s_c634_raw[r][0] + 4u * k);
        c634_rec(5u, fc, rw, 2u + nw);
    }
}

static inline void c634_write(uint32_t address, uint32_t value, uint32_t len) {
    if (s_c634 == 1 && s_c634_inv) {
        s_c634_wn++; s_c634_wh = c634_mix(c634_mix(s_c634_wh, address | (uint64_t)len << 32), value);
        if (s_c634_wln < 1024u) { s_c634_wl[s_c634_wln++] = address | (len == 4u ? 0u : len); s_c634_wl[s_c634_wln++] = value; }
    }
}
static void c634_vblank_edge(void) {
    if (!c634_on()) return;
    uint32_t fc = c634_frame();
    if (fc == 0xFFFFFFFFu) return;
    uint32_t w[2] = { (uint32_t)psx_cycle_count, (uint32_t)(psx_cycle_count >> 32) };
    c634_rec(3u, fc, w, 2u);
}

extern "C" void mod_runtime_on_vblank(void) {
    using namespace PSXRecompV4;
    RuntimeMods& s = state();
    if (!s.initialized || !s.plan.ok) return;
    c634_vblank_edge();                                  /* C634 test aid (PSX_C634) */
    uint32_t c634fc = c634_on() ? c634_frame() : 0xFFFFFFFFu;
    for (const ModResolution::Plugin& plugin : s.plan.plugins) {
        s.current_plugin = &plugin;
        if (c634fc != 0xFFFFFFFFu) { s_c634_inv = 1; s_c634_wn = 0; s_c634_wh = 1469598103934665603ull; }
        mod_invoke_vblank_plugin(plugin.id);
        if (c634fc != 0xFFFFFFFFu) {
            s_c634_inv = 0;
            uint32_t w[3] = { s_c634_wn, (uint32_t)s_c634_wh, (uint32_t)(s_c634_wh >> 32) };
            c634_rec(1u, c634fc, w, 3u);
        }
        s.current_plugin = nullptr;
    }
}

extern "C" int psx_mod_game_started(void) {
    return fntrace_is_game_started();
}

extern "C" int psx_mod_option_value(const char* package_id,
                                    const char* feature_id,
                                    const char* option_id,
                                    char* out, uint32_t out_size) {
    using namespace PSXRecompV4;
    if (out && out_size) out[0] = '\0';
    if (!package_id || !feature_id || !option_id || !out || out_size == 0)
        return 0;
    RuntimeMods& s = state();
    /* Activation runs after the final plan commit, so a committed plan is the
     * precondition for a meaningful answer. Without one there is no selection
     * to read and the caller must fall back to its own default rather than
     * treat an empty string as a value. */
    if (!s.initialized || !s.plan.ok) return 0;
    const std::string value = s.manager.feature_option_value(
        package_id, feature_id, option_id);
    if (value.empty()) return 0;
    if (value.size() + 1 > (size_t)out_size) return 0;
    std::memcpy(out, value.c_str(), value.size() + 1);
    return 1;
}

/* driver_personal C778: has the player chosen this option (a value in the Mods state), or does the default apply? */
extern "C" int psx_mod_option_is_set(const char* package_id,
                                     const char* feature_id,
                                     const char* option_id) {
    using namespace PSXRecompV4;
    if (!package_id || !feature_id || !option_id) return 0;
    RuntimeMods& s = state();
    if (!s.initialized) return 0;
    const auto& sels = s.manager.selections();
    const auto pk = sels.find(package_id);
    if (pk == sels.end()) return 0;
    if (pk->second.values.count(option_id)) return 1;   /* v1 (legacy) package-level values */
    const auto ft = pk->second.features.find(feature_id);
    if (ft == pk->second.features.end()) return 0;
    return ft->second.values.count(option_id) ? 1 : 0;
}

extern "C" int psx_mod_current_resource_path(const char* resource_id,
                                             char* out, uint32_t out_size) {
    using namespace PSXRecompV4;
    if (out && out_size) out[0] = '\0';
    if (!resource_id || !resource_id[0] || !out || out_size == 0)
        return 0;
    RuntimeMods& s = state();
    if (!s.initialized || !s.plan.ok || !s.current_plugin) return 0;
    for (const ModResolution::Resource& resource : s.plan.resources) {
        if (resource.package_id != s.current_plugin->package_id ||
            resource.feature_id != s.current_plugin->feature_id ||
            resource.id != resource_id)
            continue;
        const std::string text = resource.path.string();
        if (text.empty() || text.size() + 1 > (size_t)out_size) return 0;
        std::memcpy(out, text.c_str(), text.size() + 1);
        return 1;
    }
    return 0;
}

extern "C" uint8_t psx_mod_read_byte(uint32_t address) {
    return psx_read_byte(address);
}

/* C94 (driver_personal, 25.10.): a plugin data write into the game's text image (e.g. the words in the exe's zero
 * block) is an intentional data patch: bless it into the reference image so the page is not taken for
 * self-modifying code (native functions in that page stay native). Code patches go through
 * psx_mod_write_code_word. */
extern "C" uint8_t *memory_get_ram_ptr(void);
extern "C" void dirty_ram_text_bless(uint32_t phys, const uint8_t *bytes, uint32_t len);
static void mod_bless(uint32_t address, uint32_t len) {
    uint32_t phys = address & 0x1FFFFFFFu;
    if (phys + len <= 0x200000u) dirty_ram_text_bless(phys, memory_get_ram_ptr() + phys, len);
}

/* C999 (PSX_C999=1, runtime, default OFF): the net under every plugin write into Extra draw's polygon memory (0x00F00000, the big buffers): such a write
 * is only good when it is drawing. Dropped and said in the log: an address that is not in the 0x00 / 0x80 / 0xA0 form or not on its own size's border (no pointer
 * of ours, 0x40F0EEEF: garbage), and any write while the game step's physics part runs (g_psx_c999_step, set by the game plugin). Cost: one compare a write */
extern "C" { int g_psx_c999_step = 0; }
static int c999_net(uint32_t address, uint32_t width, uint32_t value) {
    static int on = -1; static uint32_t n;
    if (on < 0) { const char* e = std::getenv("PSX_C999"); on = e && *e == '1'; }
    const uint32_t top = address >> 24;
    if (!on || (!(address & (width - 1u)) && (top == 0x00u || top == 0x80u || top == 0xA0u) && !g_psx_c999_step)) return 0;
    if (n++ < 40u || !(n & 1023u)) { std::fprintf(stdout, "psxrecomp: C999 a plugin write into the polygon memory dropped: %08X <- %08X (%u bytes, %s), %u so far\n", (unsigned)address, (unsigned)value, (unsigned)width, g_psx_c999_step ? "in the step" : "bad address", (unsigned)n); std::fflush(stdout); }
    return 1;
}
#define C999_NET(w) if ((address & 0x1FF00000u) == 0x00F00000u && c999_net(address, w, value)) return
extern "C" void psx_mod_write_byte(uint32_t address, uint8_t value) {
    C999_NET(1u);
    c634_write(address, value, 1u);   /* C634 test aid */
    psx_write_byte(address, value);
    mod_bless(address, 1u);
}

extern "C" uint16_t psx_mod_read_half(uint32_t address) {
    return psx_read_half(address);
}

extern "C" void psx_mod_write_half(uint32_t address, uint16_t value) {
    C999_NET(2u);
    c634_write(address, value, 2u);   /* C634 test aid */
    psx_write_half(address, value);
    mod_bless(address, 2u);
}

extern "C" uint32_t psx_mod_read_word(uint32_t address) {
    return psx_read_word(address);
}

extern "C" void psx_mod_write_word(uint32_t address, uint32_t value) {
    C999_NET(4u);
    c634_write(address, value, 4u);   /* C634 test aid */
    psx_write_word(address, value);
    mod_bless(address, 4u);
}

extern "C" void psx_mod_write_code_word(uint32_t address, uint32_t value) {
    psx_write_word(address, value);
    dirty_ram_mark_executable_range(address & 0x1FFFFFFFu, 4u);
}

extern "C" void psx_set_cpu_overclock_percent(uint32_t percent);
extern "C" void psx_mod_set_cpu_overclock(uint32_t percent) {
    psx_set_cpu_overclock_percent(percent);
}
extern "C" uint32_t psx_skip_to_next_vblank_if_overclocked(void);
extern "C" uint32_t psx_mod_skip_to_next_vblank(void) {
    return psx_skip_to_next_vblank_if_overclocked();
}

extern "C" uint32_t psx_mod_alloc_guest_memory(uint32_t size,
                                                uint32_t alignment) {
    return psx_mod_memory_alloc(size, alignment);
}

extern "C" uint32_t psx_mod_alloc_gpu_dma_memory(uint32_t size,
                                                  uint32_t alignment) {
    return psx_mod_gpu_dma_memory_alloc(size, alignment);
}

extern "C" int32_t psx_mod_widescreen_x_margin(void) {
    return (int32_t)psx_ws_x_margin();
}

/*
 * The presenter's own view of the scanned-out picture. Plugins that draw
 * overlay primitives need the real edge, and the visible width depends on the
 * GP1(06h) horizontal range, which GPUSTAT does not carry -- so a plugin
 * cannot derive this itself. Zero means "not established yet"; the header
 * tells callers to skip drawing rather than guess.
 */
extern "C" uint32_t psx_mod_display_width(void) {
    GpuDisplayInfo info;
    std::memset(&info, 0, sizeof(info));
    gpu_get_display_info(&info);
    return info.width;
}

extern "C" uint32_t psx_mod_display_height(void) {
    GpuDisplayInfo info;
    std::memset(&info, 0, sizeof(info));
    gpu_get_display_info(&info);
    return info.height;
}

extern "C" uint32_t g_mod_entry_duplicates = 0;   /* C270: rejected second callbacks (see below) */
extern "C" int psx_mod_register_function_entry_plugin(
    const char* id, uint32_t address, PSXModFunctionEntryCallback callback) {
    using namespace PSXRecompV4;
    if (!id || !*id || !address || !callback) return 0;
    auto& plugins = function_entry_plugins();
    const auto duplicate = std::find_if(
        plugins.begin(), plugins.end(), [&](const FunctionEntryPlugin& item) {
            return item.id == id && item.address == address;
        });
    if (duplicate != plugins.end()) {
        /* C270 (driver_personal, Infrastructure #76 08.11.): only the FIRST hook per (id, address) runs. A second, different
         * callback used to vanish silently (C268: a U2 hook at 0x8001BAC0 dropped c129_timestep_entry). The same callback
         * again (a re-init) stays silent; a different one is logged loudly and counted (the runner fails on the line). */
        if (duplicate->callback != callback) {
            ++g_mod_entry_duplicates;
            std::fprintf(stderr, "psxrecomp: C270 DUPLICATE ENTRY HOOK id=%s address=0x%08X dropped "
                         "(only the first callback per id + address runs; call it from the existing hook)\n",
                         id, address);
            std::fflush(stderr);
        }
        return 0;
    }
    plugins.push_back(FunctionEntryPlugin{id, address, callback});
    return 1;
}

/* C166 (driver_personal, Infrastructure #6 31.10.): the dirty-RAM interpreter fires the hooks only at a DISPATCH entry; a
 * jal / jalr whose callee is on a dirty page chains locally (no dispatch) and skipped them. The interpreter now calls
 * psx_mod_function_entry_local_call at such a chained call; if the same transfer is later surfaced to a dispatch (pump
 * boundary) or handed to the compiled function, that entry skips its one duplicate (g_mod_entry_skip_once; the interpreter
 * clears it when it keeps running the callee locally). */
extern "C" uint32_t g_mod_entry_skip_once = 0;
/* C895 (#392; PSX_C895_HOOKIDX=1, default OFF): ~100 hooks are registered and every hooked guest function entry walked the
 * whole list. An index address -> its callbacks (registration order kept), rebuilt when the list grew. Same callbacks, same order. */
extern "C" { int s_c895_hookidx = -1; }
struct C895Slot { uint32_t address, first, count; };
static C895Slot s_c895_slot[512];
static std::vector<PSXModFunctionEntryCallback> s_c895_cb;
static size_t s_c895_built = ~(size_t)0;
static void c895_build(void) {
    using namespace PSXRecompV4;
    auto& pl = function_entry_plugins();
    std::memset(s_c895_slot, 0, sizeof s_c895_slot); s_c895_cb.clear();
    for (const FunctionEntryPlugin& a : pl) {
        uint32_t h = (a.address >> 2) * 2654435761u >> 23;
        while (s_c895_slot[h].count && s_c895_slot[h].address != a.address) h = (h + 1u) & 511u;
        if (s_c895_slot[h].count) continue;                   /* this address is done */
        s_c895_slot[h].address = a.address; s_c895_slot[h].first = (uint32_t)s_c895_cb.size();
        for (const FunctionEntryPlugin& b : pl) if (b.address == a.address) s_c895_cb.push_back(b.callback);
        s_c895_slot[h].count = (uint32_t)s_c895_cb.size() - s_c895_slot[h].first;
    }
    s_c895_built = pl.size();
}
static void fire_function_entry_plugins(CPUState* cpu, uint32_t address) {
    using namespace PSXRecompV4;
    if (s_c895_hookidx < 0) { const char* e = std::getenv("PSX_C895_HOOKIDX"); s_c895_hookidx = e && *e == '1' && !c634_on() && function_entry_plugins().size() < 400u; }
    if (s_c895_hookidx) {
        if (s_c895_built != function_entry_plugins().size()) c895_build();
        uint32_t h = (address >> 2) * 2654435761u >> 23;
        while (s_c895_slot[h].count) {
            if (s_c895_slot[h].address == address) {
                for (uint32_t i = 0; i < s_c895_slot[h].count; i++) s_c895_cb[s_c895_slot[h].first + i](cpu, address);
                return;
            }
            h = (h + 1u) & 511u;
        }
        return;
    }
    uint32_t c634fc = 0xFFFFFFFFu;
    if (c634_on() && (c634fc = c634_frame()) != 0xFFFFFFFFu)     /* C634 test aid (PSX_C634) */
        for (uint32_t i = 0; i < s_c634_nsnap; i++) if (s_c634_snap[i] == address) c634_snapshot(cpu, c634fc, address);
    uint32_t c634ord = 0;
    for (const FunctionEntryPlugin& plugin : function_entry_plugins()) {
        if (plugin.address != address) continue;
        c634ord++;
        if (c634fc == 0xFFFFFFFFu) { plugin.callback(cpu, address); continue; }
        uint32_t ra = cpu->gpr[31], a0 = cpu->gpr[4], sp = cpu->gpr[29];
        uint64_t rb = c634_regs(cpu);
        uint32_t in4[4] = { 0, 0, 0, 0 };
        { uint32_t p = a0 & 0x1FFFFFFFu; if ((p >= 0x10000u && p < 0x1FFFF0u) || (p >= 0x1F800000u && p < 0x1F8003F0u)) for (int k = 0; k < 4; k++) in4[k] = psx_read_word(a0 + 4u * (uint32_t)k); }
        s_c634_inv = 1; s_c634_wn = 0; s_c634_wln = 0; s_c634_wh = 1469598103934665603ull;
        plugin.callback(cpu, address);
        s_c634_inv = 0;
        uint64_t rh = c634_regs(cpu);
        uint32_t w[10] = { address, ra, a0, sp, s_c634_wn | c634ord << 24, (uint32_t)s_c634_wh, (uint32_t)(s_c634_wh >> 32),
                           (uint32_t)(rh ^ rb), (uint32_t)((rh ^ rb) >> 32), (uint32_t)(rb ^ (rb >> 32)) };
        int full = 0; for (uint32_t i = 0; i < s_c634_nwfn; i++) if (s_c634_wfn[i] == address) full = 1;
        if (!full) { c634_rec(0u, c634fc, w, 10u); continue; }
        static uint32_t big[14 + 1024]; std::memcpy(big, w, sizeof w); std::memcpy(big + 10, in4, sizeof in4);
        std::memcpy(big + 14, s_c634_wl, 4u * s_c634_wln);
        c634_rec(4u, c634fc, big, 14u + s_c634_wln);
    }
}
extern "C" void psx_mod_function_entry(CPUState* cpu, uint32_t address) {
    if (!cpu) return;
    if (g_mod_entry_skip_once) {
        uint32_t skip = g_mod_entry_skip_once;
        g_mod_entry_skip_once = 0;
        if (skip == address) return;
    }
    fire_function_entry_plugins(cpu, address);
}
extern "C" void psx_mod_function_entry_local_call(CPUState* cpu, uint32_t address) {
    if (!cpu || PSXRecompV4::c166_off()) return;
    g_mod_entry_skip_once = 0;
    fire_function_entry_plugins(cpu, address);
    g_mod_entry_skip_once = address;
}

/* driver_personal #114 C355: package disc patches / overlays off while a plugin has another image mounted
 * (cdrom_mod_swap_disc; the claims are LBA-based on the boot image) */
static int g_c355_disc_patches_suspended;
extern "C" void mod_runtime_suspend_disc_patches(int on) { g_c355_disc_patches_suspended = on ? 1 : 0; }
extern "C" int cdrom_mod_swap_disc(const char* cue_path);
extern "C" int psx_mod_swap_disc(const char* cue_path) { return cdrom_mod_swap_disc(cue_path); }

extern "C" int mod_runtime_disc_overlay_covers(uint32_t lba) {
    using namespace PSXRecompV4;
    RuntimeMods& s = state();
    if (g_c355_disc_patches_suspended) return 0;
    if (!s.initialized || !s.disc_enabled || s.disc_guard_failed) return 0;
    return s.user_overlay_index.count(lba) || s.raw_overlay_index.count(lba);
}

extern "C" void mod_runtime_patch_disc_sector(uint32_t lba, int raw_sector,
                                               uint8_t* bytes, uint32_t size) {
    using namespace PSXRecompV4;
    RuntimeMods& s = state();
    if (g_c355_disc_patches_suspended) return;
    if (!s.initialized || !s.disc_enabled || s.disc_guard_failed ||
        !bytes || size == 0) return;
    /* Raw Mode2 Form1 reads are also the source of the 2048-byte logical
     * stream consumed by the emulated CD controller. Apply raw claims to the
     * complete sector, then user-data claims to its payload window. Form2/XA
     * and CDDA sectors deliberately do not receive disc_user overlays. */
    const bool has_mode2_form1_user_data =
        raw_sector && size >= 2072 && bytes[15] == 2 &&
        (bytes[18] & 0x20u) == 0;
    const ModPatchTarget target =
        raw_sector ? ModPatchTarget::DiscRaw : ModPatchTarget::DiscUser;
    const uint64_t base = (uint64_t)lba * size;
    const uint64_t end = base + size;
    const auto& index = raw_sector ? s.raw_disc_index : s.user_disc_index;
    const auto sector = index.find(lba);
    const auto& overlay_index =
        raw_sector ? s.raw_overlay_index : s.user_overlay_index;
    const auto overlay_sector = overlay_index.find(lba);
    if (sector == index.end() && overlay_sector == overlay_index.end()) {
        if (has_mode2_form1_user_data)
            mod_runtime_patch_disc_sector(lba, 0, bytes + 24, 2048);
        return;
    }
    if (sector != index.end()) {
        for (size_t write_index : sector->second) {
            const ModResolution::Write& write = s.plan.writes[write_index];
            if (write.target != target || write.location < base ||
                write.location + write.expected.size() > end) continue;
            const size_t offset = (size_t)(write.location - base);
            if (std::memcmp(bytes + offset, write.expected.data(),
                            write.expected.size()) != 0) {
                std::fprintf(stderr,
                    "psxrecomp: disc mod plan %s rejected at LBA %u+%zu "
                    "(expected-byte guard failed; disc overlay disabled)\n",
                    s.plan.fingerprint.c_str(), lba, offset);
                s.disc_guard_failed = true;
                return;
            }
        }
        for (size_t write_index : sector->second) {
            const ModResolution::Write& write = s.plan.writes[write_index];
            if (write.target != target || write.location < base ||
                write.location + write.expected.size() > end) continue;
            const size_t offset = (size_t)(write.location - base);
            if (write.fields.empty()) {
                std::memcpy(bytes + offset, write.replacement.data(),
                            write.replacement.size());
            } else {
                for (const ModResolution::Write::Field& field :
                     write.fields)
                    std::memcpy(
                        bytes + offset +
                            static_cast<size_t>(field.offset),
                        field.replacement.data(),
                        field.replacement.size());
            }
        }
    }
    if (overlay_sector != overlay_index.end()) {
        for (size_t overlay_index_value : overlay_sector->second) {
            const ModResolution::Overlay& overlay =
                s.plan.overlays[overlay_index_value];
            const uint64_t overlay_end =
                overlay.location + overlay.payload.size();
            const uint64_t copy_begin = std::max(base, overlay.location);
            const uint64_t copy_end = std::min(end, overlay_end);
            if (copy_begin >= copy_end) continue;
            const size_t destination = (size_t)(copy_begin - base);
            const size_t source = (size_t)(copy_begin - overlay.location);
            const size_t count = (size_t)(copy_end - copy_begin);
            std::memcpy(bytes + destination,
                        overlay.payload.data() + source, count);
        }
    }
    if (has_mode2_form1_user_data && !s.disc_guard_failed)
        mod_runtime_patch_disc_sector(lba, 0, bytes + 24, 2048);
}

/* C110 (driver_personal): a trusted plugin turns the developer tools on (debug server + recorders); call at activation. */
extern "C" int g_psx_dev_on;      /* C205 item 6: the developer-tools switch (debug_server.c) */
extern "C" void psx_dev_flags_update(void);
extern "C" void psx_mod_request_dev_tools(void) { g_psx_dev_on = 1; psx_dev_flags_update(); }

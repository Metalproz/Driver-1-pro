/* d1p_start.c - C762 (Infrastructure #293, user 02.12.): the ONE program at the top of the Driver 1 Pro download.
 *
 * Layout of the download (make_release.py --layout c762):
 *     Driver 1 Pro.exe            <- this program
 *     README.txt
 *     Driver 1 Pro files\         <- everything else: the launcher 'Driver 1 Pro.exe', its tools, the built game, saves
 *
 * It starts 'Driver 1 Pro files\Driver 1 Pro.exe' (same arguments, that folder as working folder) and ends. The launcher
 * itself is unchanged and finds everything next to itself, exactly as in the older one-folder layout.
 *  - Started from inside the zip (Windows copies only this file to a temporary folder): a plain message to unzip first.
 *  - Unzipped over an older one-folder install (driver1pro_install.txt here, the old launcher replaced by this file): it
 *    starts that install's built game the way the old launcher did (DRIVER_RECOMP_PROJECT_ROOT / _BUILD_DIR), so the
 *    player's install keeps working.
 *  - CHI_C762=1 (Infrastructure #294; read from the environment, else from 'Driver 1 Pro files\driver1pro_defaults.env';
 *    default OFF = the line above): unzipped over an older one-folder install, it UPDATES that install the way the
 *    one-folder (Quiver) asset does: every file of 'Driver 1 Pro files' moves up into this folder (the older release's
 *    files are overwritten; saves, settings, disc setup, tools and the built game are not in the download and stay),
 *    the launcher takes this program's place (this program moves aside into tools\state), the emptied folder goes, and
 *    the launcher starts: its C711 Prepare check rebuilds only what the update changed. Only when 'Driver 1 Pro files'
 *    was never used as an install of its own (no tools / game folder in it). A failed move stops with a message; the
 *    next start goes on where it stopped (files list + release stamp, then the launcher, then the switches file last).
 *    #296 (code review of 0.3.0): every step is resumable now. The files list, the release stamp and the switches file
 *    are COPIED up before the launcher swap and removed from 'Driver 1 Pro files' only after it (a stop before the swap
 *    finds them all again); a move counts as done only when its SOURCE is gone (a missing destination folder is created
 *    and the move tried again); the running program always moves aside, whatever its name or path form (8.3 short
 *    path, renamed copy), and comes back when the launcher cannot take its place.
 * Test aid: D1P_STUB_TEST_OUT=<file> writes the message there instead of showing a window.
 * Build: clang -O2 -municode -mwindows -static d1p_start.c -o "Driver 1 Pro.exe" (llvm-mingw of the pinned build tools).
 */
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <wchar.h>
#include <string.h>

#define SUBDIR L"Driver 1 Pro files"
#define INNER L"Driver 1 Pro.exe"
#define BIG (MAX_PATH * 8)

static int exists(const wchar_t* p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }

static void say(const wchar_t* text) {
    wchar_t out[BIG];
    DWORD n = GetEnvironmentVariableW(L"D1P_STUB_TEST_OUT", out, BIG);
    if (n > 0 && n < BIG) {
        HANDLE h = CreateFileW(out, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            char u[8192];
            int k = WideCharToMultiByte(CP_UTF8, 0, text, -1, u, sizeof(u), NULL, NULL);
            DWORD w = 0;
            if (k > 1) WriteFile(h, u, (DWORD)(k - 1), &w, NULL);
            CloseHandle(h);
        }
        return;
    }
    MessageBoxW(NULL, text, L"Driver 1 Pro", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
}

/* the arguments after the program name, as typed */
static const wchar_t* args_tail(void) {
    const wchar_t* c = GetCommandLineW();
    if (*c == L'"') {
        ++c;
        while (*c && *c != L'"') ++c;
        if (*c) ++c;
    } else {
        while (*c && *c != L' ' && *c != L'\t') ++c;
    }
    while (*c == L' ' || *c == L'\t') ++c;
    return c;
}

static int run(const wchar_t* exe, const wchar_t* cwd) {
    static wchar_t cmd[32768];
    const wchar_t* a = args_tail();
    _snwprintf(cmd, 32767, L"\"%ls\"%ls%ls", exe, *a ? L" " : L"", a);
    cmd[32767] = 0;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    ZeroMemory(&pi, sizeof(pi));
    GetStartupInfoW(&si);   /* the same window state this program was started with */
    si.cb = sizeof(si);
    si.lpReserved = NULL;
    si.lpTitle = NULL;
    si.lpDesktop = NULL;
    si.cbReserved2 = 0;
    si.lpReserved2 = NULL;
    si.dwFlags &= ~(DWORD)STARTF_USESTDHANDLES;
    if (!CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, cwd, &si, &pi)) return 0;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 1;
}

static int contains_ci(const wchar_t* s, const wchar_t* sub) {
    size_t n = wcslen(sub);
    for (; *s; ++s)
        if (_wcsnicmp(s, sub, n) == 0) return 1;
    return 0;
}

/* ---- CHI_C762 (#294): update an older one-folder install in place ---------------------------------------------- */
static int c762_on(const wchar_t* subdir) {
    wchar_t v[16];
    DWORD n = GetEnvironmentVariableW(L"CHI_C762", v, 16);
    if (n > 0 && n < 16) return v[0] == L'1';
    wchar_t p[BIG];
    _snwprintf(p, BIG - 1, L"%ls\\driver1pro_defaults.env", subdir);
    p[BIG - 1] = 0;
    HANDLE h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    static char buf[65536];
    DWORD got = 0;
    ReadFile(h, buf, sizeof(buf) - 1, &got, NULL);
    CloseHandle(h);
    buf[got] = 0;
    for (char* line = buf; line && *line;) {
        char* next = strchr(line, '\n');
        if (next) *next++ = 0;
        while (*line == ' ' || *line == '\t') ++line;
        if (strncmp(line, "CHI_C762", 8) == 0) {
            char* q = line + 8;
            while (*q == ' ' || *q == '\t') ++q;
            if (*q == '=') {
                ++q;
                while (*q == ' ' || *q == '\t') ++q;
                return *q == '1';
            }
        }
        line = next;
    }
    return 0;
}

/* ---- #336: default-OFF switches CHI_C821 / CHI_C822 (environment, else driver1pro_defaults.env) ------------------- */
static int d1p_switch(const wchar_t* subdir, const wchar_t* wname, const char* name) {
    wchar_t v[16];
    DWORD n = GetEnvironmentVariableW(wname, v, 16);
    if (n > 0 && n < 16) return v[0] == L'1';
    wchar_t p[BIG];
    _snwprintf(p, BIG - 1, L"%ls\\driver1pro_defaults.env", subdir);
    p[BIG - 1] = 0;
    HANDLE h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    static char buf[65536];
    DWORD got = 0;
    ReadFile(h, buf, sizeof(buf) - 1, &got, NULL);
    CloseHandle(h);
    buf[got] = 0;
    const size_t k = strlen(name);
    for (char* line = buf; line && *line;) {
        char* next = strchr(line, '\n');
        if (next) *next++ = 0;
        while (*line == ' ' || *line == '\t') ++line;
        if (strncmp(line, name, k) == 0) {
            char* q = line + k;
            while (*q == ' ' || *q == '\t') ++q;
            if (*q == '=') {
                ++q;
                while (*q == ' ' || *q == '\t') ++q;
                return *q == '1';
            }
        }
        line = next;
    }
    return 0;
}

static int c821_ascii(const wchar_t* s) {
    for (; *s; ++s)
        if (*s > 127) return 0;
    return 1;
}

static int c822_writable(const wchar_t* dir) {   /* only 'access denied' counts as not writable */
    wchar_t t[BIG];
    _snwprintf(t, BIG - 1, L"%ls\\d1p_write_check.tmp", dir);
    t[BIG - 1] = 0;
    HANDLE h = CreateFileW(t, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
    if (h == INVALID_HANDLE_VALUE) return GetLastError() != ERROR_ACCESS_DENIED;
    CloseHandle(h);
    return 1;
}

static void mkdirs_for(const wchar_t* file) {   /* create the parent folders of a path (no-op when they exist) */
    wchar_t d[BIG];
    wcsncpy(d, file, BIG - 1);
    d[BIG - 1] = 0;
    wchar_t* s = wcsrchr(d, L'\\');
    if (!s) return;
    *s = 0;
    for (wchar_t* c = d + 3; *c; ++c)
        if (*c == L'\\') {
            *c = 0;
            CreateDirectoryW(d, NULL);
            *c = L'\\';
        }
    CreateDirectoryW(d, NULL);
}

/* 1 = moved (now, or on an earlier start: only a missing SOURCE counts as that), 0 = failed. Antivirus / indexer hold a
 * file for a moment: 25 tries x 200 ms. A missing destination folder is created again before the next try (#296). */
static int move_retry(const wchar_t* from, const wchar_t* to) {
    for (int i = 0; i < 25; ++i) {
        if (MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) return 1;
        const DWORD e = GetLastError();
        if (!exists(from)) return 1;   /* moved on an earlier start */
        if (e == ERROR_PATH_NOT_FOUND) mkdirs_for(to);
        Sleep(200);
    }
    return 0;
}

/* #296: copy (the source stays for a later start); a source that is not there = nothing to copy */
static int copy_retry(const wchar_t* from, const wchar_t* to) {
    for (int i = 0; i < 25; ++i) {
        if (CopyFileW(from, to, FALSE)) return 1;
        const DWORD e = GetLastError();
        if (!exists(from)) return 1;
        if (e == ERROR_PATH_NOT_FOUND) mkdirs_for(to);
        Sleep(200);
    }
    return 0;
}

static void delete_retry(const wchar_t* p) {   /* best effort: a left-over copy does no harm */
    for (int i = 0; i < 10 && exists(p); ++i) {
        if (DeleteFileW(p)) return;
        Sleep(200);
    }
}

/* the 'Driver 1 Pro files\driver1pro_files.txt' paths ('<sha256>  <path>' lines), '\' separated, NUL-separated list */
static wchar_t* c762_list(const wchar_t* subdir, int* count) {
    wchar_t p[BIG];
    _snwprintf(p, BIG - 1, L"%ls\\driver1pro_files.txt", subdir);
    p[BIG - 1] = 0;
    HANDLE h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    DWORD size = GetFileSize(h, NULL), got = 0;
    if (size == INVALID_FILE_SIZE || size > (64u << 20)) { CloseHandle(h); return NULL; }
    char* raw = (char*)HeapAlloc(GetProcessHeap(), 0, size + 1);
    wchar_t* out = (wchar_t*)HeapAlloc(GetProcessHeap(), 0, (size + 2) * sizeof(wchar_t));
    if (!raw || !out) { CloseHandle(h); return NULL; }
    ReadFile(h, raw, size, &got, NULL);
    CloseHandle(h);
    raw[got] = 0;
    wchar_t* w = out;
    *count = 0;
    for (char* line = raw; line && *line;) {
        char* next = strchr(line, '\n');
        if (next) *next++ = 0;
        size_t n = strlen(line);
        while (n && (line[n - 1] == '\r' || line[n - 1] == ' ')) line[--n] = 0;
        if (n > 66 && line[64] == ' ' && line[65] == ' ') {
            const char* rel = line + 66;
            int bad = rel[0] == '/' || rel[0] == '\\' || strchr(rel, ':') || strstr(rel, "..");
            if (!bad) {
                int k = MultiByteToWideChar(CP_UTF8, 0, rel, -1, w, (int)(size + 1 - (w - out)));
                if (k > 0) {
                    for (wchar_t* c = w; *c; ++c)
                        if (*c == L'/') *c = L'\\';
                    w += k;
                    ++*count;
                }
            }
        }
        line = next;
    }
    *w = 0;
    HeapFree(GetProcessHeap(), 0, raw);
    return out;
}

/* returns 1 = updated (the launcher now sits at dir\Driver 1 Pro.exe), 0 = nothing done, -1 = failed (message shown) */
static int c762_update_in_place(const wchar_t* dir, const wchar_t* subdir) {
    wchar_t a[BIG], b[BIG];
    _snwprintf(a, BIG - 1, L"%ls\\tools", subdir);
    _snwprintf(b, BIG - 1, L"%ls\\game", subdir);
    a[BIG - 1] = b[BIG - 1] = 0;
    if (exists(a) || exists(b)) return 0;           /* the folder is an install of its own: leave both alone */
    _snwprintf(a, BIG - 1, L"%ls\\%ls", subdir, INNER);
    a[BIG - 1] = 0;
    if (!exists(a) || !c762_on(subdir)) return 0;
    int n = 0;
    wchar_t* list = c762_list(subdir, &n);
    if (!list || n == 0) return 0;
    int failed = 0;
    /* order (each step resumable by the next start: this program, the launcher and the three late files stay in
     * 'Driver 1 Pro files' until the swap): the release's files -> copies of the files list, release stamp and switches
     * file -> the launcher swap -> the originals of the three copied files -> the emptied folders */
    static const wchar_t* const kLate[] = {L"driver1pro_files.txt", L"driver1pro_release.txt", L"driver1pro_defaults.env"};
    for (wchar_t* rel = list; *rel && !failed; rel += wcslen(rel) + 1) {
        int late = _wcsicmp(rel, INNER) == 0;
        for (int i = 0; i < 3; ++i) late |= _wcsicmp(rel, kLate[i]) == 0;
        if (late) continue;
        _snwprintf(a, BIG - 1, L"%ls\\%ls", subdir, rel);
        _snwprintf(b, BIG - 1, L"%ls\\%ls", dir, rel);
        a[BIG - 1] = b[BIG - 1] = 0;
        if (!exists(a)) continue;
        mkdirs_for(b);
        if (!move_retry(a, b)) failed = 1;
    }
    /* #296: the files list, release stamp and switches file are COPIED up (their originals stay until the launcher has
     * taken this program's place), so a stop anywhere before that finds everything again at the next start */
    for (int i = 0; i < 3 && !failed; ++i) {   /* the files list is not listed in itself */
        _snwprintf(a, BIG - 1, L"%ls\\%ls", subdir, kLate[i]);
        _snwprintf(b, BIG - 1, L"%ls\\%ls", dir, kLate[i]);
        a[BIG - 1] = b[BIG - 1] = 0;
        if (!copy_retry(a, b)) failed = 1;
    }
    if (!failed) {   /* the launcher takes this program's place */
        wchar_t self[BIG], aside[BIG], top[BIG];
        DWORD k = GetModuleFileNameW(NULL, self, BIG);
        _snwprintf(top, BIG - 1, L"%ls\\%ls", dir, INNER);
        _snwprintf(aside, BIG - 1, L"%ls\\tools\\state\\c762_start_old.exe", dir);
        _snwprintf(a, BIG - 1, L"%ls\\%ls", subdir, INNER);
        top[BIG - 1] = aside[BIG - 1] = a[BIG - 1] = 0;
        /* #296: this program always moves aside (a running program cannot be replaced, but it can be renamed), whatever
         * its name or path form: a short 8.3 path or a renamed copy would otherwise block the swap for good */
        if (k == 0 || k >= BIG) failed = 1;
        if (!failed) {
            mkdirs_for(aside);
            if (!move_retry(self, aside)) failed = 1;
        }
        if (!failed && !move_retry(a, top)) {
            failed = 1;
            move_retry(aside, self);   /* back in place: the next start tries again */
        }
    }
    if (!failed)   /* the launcher is in place: the originals of the copied files go (a left-over copy does no harm) */
        for (int i = 0; i < 3; ++i) {
            _snwprintf(a, BIG - 1, L"%ls\\%ls", subdir, kLate[i]);
            a[BIG - 1] = 0;
            delete_retry(a);
        }
    if (failed) {
        HeapFree(GetProcessHeap(), 0, list);
        say(L"Driver 1 Pro could not finish its update: a file in its folder is in use.\n\n"
            L"Close Driver 1 Pro (and any program that has a file of its folder open), then start 'Driver 1 Pro.exe' "
            L"again: the update goes on where it stopped. Your saves and settings are not touched.");
        return -1;
    }
    /* the emptied folders of 'Driver 1 Pro files' (deepest first; a folder that still holds anything stays) */
    for (int round = 0; round < 16; ++round) {
        int removed = 0;
        for (wchar_t* rel = list; *rel; rel += wcslen(rel) + 1) {
            _snwprintf(a, BIG - 1, L"%ls\\%ls", subdir, rel);
            a[BIG - 1] = 0;
            for (wchar_t* s = wcsrchr(a, L'\\'); s && s > a + wcslen(subdir); s = wcsrchr(a, L'\\')) {
                *s = 0;
                if (RemoveDirectoryW(a)) removed = 1;
            }
        }
        if (!removed) break;
    }
    RemoveDirectoryW(subdir);
    HeapFree(GetProcessHeap(), 0, list);
    return 1;
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE hp, PWSTR cl, int show) {
    (void)hi; (void)hp; (void)cl; (void)show;
    wchar_t dir[BIG], inner[BIG], subdir[BIG], p[BIG];
    DWORD n = GetModuleFileNameW(NULL, dir, BIG);
    if (n == 0 || n >= BIG) return 1;
    wchar_t* slash = wcsrchr(dir, L'\\');
    if (!slash) return 1;
    *slash = 0;
    _snwprintf(subdir, BIG - 1, L"%ls\\%ls", dir, SUBDIR);
    _snwprintf(inner, BIG - 1, L"%ls\\%ls", subdir, INNER);
    subdir[BIG - 1] = inner[BIG - 1] = 0;
    /* an older one-folder install that this download was unzipped over: keep it working */
    _snwprintf(p, BIG - 1, L"%ls\\driver1pro_install.txt", dir);
    p[BIG - 1] = 0;
    if (exists(p)) {
        const int up = c762_update_in_place(dir, subdir);   /* CHI_C762 (#294); default OFF = 0 */
        if (up < 0) return 1;
        if (up > 0) {
            _snwprintf(p, BIG - 1, L"%ls\\%ls", dir, INNER);
            p[BIG - 1] = 0;
            if (run(p, dir)) return 0;
            say(L"Driver 1 Pro could not be started.\n\nIf Windows or your antivirus blocked it, allow 'Driver 1 Pro.exe' "
                L"and try again.");
            return 1;
        }
        wchar_t game[BIG], gdir[BIG];
        _snwprintf(gdir, BIG - 1, L"%ls\\game", dir);
        _snwprintf(game, BIG - 1, L"%ls\\Driver_Recompiled.exe", gdir);
        gdir[BIG - 1] = game[BIG - 1] = 0;
        if (exists(game)) {
            SetEnvironmentVariableW(L"DRIVER_RECOMP_PROJECT_ROOT", dir);
            SetEnvironmentVariableW(L"DRIVER_RECOMP_BUILD_DIR", gdir);
            if (run(game, dir)) return 0;
        }
    }
    if (exists(inner)) {
        if (!c821_ascii(subdir) && d1p_switch(subdir, L"CHI_C821", "CHI_C821")) {   /* #336; default OFF */
            say(L"The path of this folder has letters the build tools cannot handle (like \u00fc, \u00e9 or \u00f1).\n\n"
                L"Move the whole folder (with 'Driver 1 Pro.exe' and the folder 'Driver 1 Pro files') to a folder whose "
                L"path has only English letters, for example C:\\Games, and start it there.");
            return 1;
        }
        if (d1p_switch(subdir, L"CHI_C822", "CHI_C822") && !c822_writable(subdir)) {   /* #336; default OFF */
            say(L"Driver 1 Pro cannot save anything in this folder: Windows does not let it write here (for example "
                L"inside 'Program Files').\n\nMove the whole folder (with 'Driver 1 Pro.exe' and the folder 'Driver 1 Pro "
                L"files') to a folder of your own, for example Documents or C:\\Games, and start it there.");
            return 1;
        }
        if (run(inner, subdir)) return 0;
        say(L"Driver 1 Pro could not be started.\n\nIf Windows or your antivirus blocked it, allow 'Driver 1 Pro.exe' "
            L"in the folder 'Driver 1 Pro files' and try again.");
        return 1;
    }
    if (contains_ci(dir, L".zip\\") || contains_ci(dir, L"\\Temp1_") || contains_ci(dir, L"\\7z")) {
        say(L"Please unzip the download first.\n\n"
            L"Right-click the downloaded zip file, choose 'Extract All...', then open the new folder and start "
            L"'Driver 1 Pro.exe' there.");
        return 1;
    }
    say(L"The folder 'Driver 1 Pro files' is missing next to this program.\n\n"
        L"Keep 'Driver 1 Pro.exe' and the folder 'Driver 1 Pro files' together: unzip the whole download again.");
    return 1;
}

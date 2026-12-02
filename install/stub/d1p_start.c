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

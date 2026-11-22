/* C391 (Infrastructure #148, 15.11.): no cold file open on the emulation thread.
 *
 * Laptop S0 runs 1 / 2 (#124 / #147): the emulation thread sat 1.5-31 s inside NtCreateFile on the FIRST open of a file in
 * the game folder on the OneDrive Desktop (d2_surface.bin in d2sf_load, cars/index.bin, the C157 car-pack page, the C211
 * CD pump's level read): Files On-Demand download and / or the virus scan of a cold file. Size-independent, once per
 * file per session (the 4th Chicago load had none).
 *
 * CHI_C391_PREFETCH=1 (default OFF until tested; included from driver_personal.c, which has <windows.h>):
 *  - At process start (constructor, before the runtime boots) worker threads open and read every file of mods/packages
 *    (except the .lev disc overlays, which the runtime reads itself at boot), the runtime's assets/, the game folder's small files and the first MB of each disc image once: that is the
 *    cold cost (download, scan), paid off the emulation thread; afterwards an open is a normal warm open. The disc images
 *    named in game.toml are opened too and, when OneDrive still has them online-only (recall-on-access attribute), read
 *    through once at background I/O priority (not gated).
 *  - Until the gated set is warm, the CD drive holds DATA reads (runtime cdrom_c391_hold_set, = the C211 lock's
 *    stand-still; XA / CD-DA never held): the guest waits at its loading screen as on a slow drive, vblanks run, the
 *    window stays responsive, no watchdog. Released when warm (or after CHI_C391_GATE_MAX_S, default 180 s).
 *  - The in-memory copy is not kept: the warm OS file cache + a warmed open are what the hot paths need, and the plugin
 *    keeps its own loaded copies already (s_d2sf, s_cars, s_pack ...).
 *  CHI_C391_THREADS = workers (default 8, 1..16).
 *
 * Test aids (any of them installs the CreateFileW hook; all unset = nothing installed, nothing runs):
 *  - CHI_C391_SIMSLOW=<ms>: the FIRST open (read) of every file under the game folder or a disc-image folder after
 *    process start sleeps <ms> inside CreateFileW, in whatever thread opens it (a second opener waits for the first) =
 *    a cold OneDrive / AV file. Files the process itself creates or writes count as warm.
 *  - CHI_C391_LOG=1: every open on the emulation thread taking >= 20 ms is logged ('C391 game-thread open'), plus the
 *    prefetch summary. The summary line 'C391 game-thread cold opens N (max M ms)' is the proof counter.
 *
 * Host-only (M8: a PS1 reads its CD; there are no host files to warm). */
#if defined(_WIN32)

#define C391_MAX_ITEMS 4096u
#define C391_HASH_SLOTS 8192u
#define C391_GAME_SLOW_MS 20u

static int s_c391_pref = -1, s_c391_sim_ms, s_c391_log, s_c391_threads = 8, s_c391_gate_max_s = 180;
static DWORD s_c391_main_tid;
static volatile DWORD s_c391_game_tid;
static wchar_t s_c391_root[MAX_PATH];                   /* the game folder (cwd at start), lower case, '\' */
static size_t s_c391_root_n;
static wchar_t s_c391_disc_dir[4][MAX_PATH];            /* folders of the disc images (game.toml discs) */
static int s_c391_disc_dirs;

void cdrom_c391_hold_set(int on);                      /* runtime cdrom.c (C391) */

typedef HANDLE (WINAPI *c391_cfw_t)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static c391_cfw_t s_c391_real_cfw;

/* first-open table: path hash -> 1 = first open in progress, 2 = warm */
static uint64_t s_c391_key[C391_HASH_SLOTS];
static uint8_t s_c391_state[C391_HASH_SLOTS];
static SRWLOCK s_c391_lock = SRWLOCK_INIT;
static CONDITION_VARIABLE s_c391_cv = CONDITION_VARIABLE_INIT;

/* proof counters (emulation thread) */
static volatile LONG s_c391_game_cold, s_c391_game_slow;
static volatile LONG s_c391_game_cold_max_ms, s_c391_game_slow_max_ms;

/* prefetch list */
/* cls 0 = a disc image or .lev overlay: open + first MB, 1 = cars/index.bin, d2_surface.bin, the files right in a package's
 * assets/ and c206/ (boot / frontend / level start), the game folder's own small files, memory cards, BIOS, 2 = cars/, 3 = the rest of the package (0-3 gated), 4 = a disc image / .lev read through when OneDrive keeps it
 * online-only (not gated; the runtime reads the overlays whole at boot anyway) */
typedef struct { wchar_t* path; uint64_t size; int cls; } C391Item;
#define C391_DISC_FULL 4
static C391Item* s_c391_items;
static volatile LONG s_c391_n, s_c391_next, s_c391_gate_n, s_c391_gate_done, s_c391_done_all;
static volatile LONG64 s_c391_bytes;
static uint64_t s_c391_t0_ms, s_c391_gate_ms;
static volatile LONG s_c391_gate_logged;
static int s_c391_holding;
static uint32_t s_c391_hold_vb;

int c391_prefetch_on(void) { return s_c391_pref > 0; }

static uint64_t c391_ms(void) { return (uint64_t)GetTickCount64(); }

static int c391_env_int(const char* name, int def, int lo, int hi) {
    const char* e = getenv(name);
    if (!e || !*e) return def;
    int v = atoi(e);
    return v < lo ? lo : (v > hi ? hi : v);
}

/* full, lower-case, backslash path; 0 when it cannot be made */
static int c391_norm(LPCWSTR in, wchar_t* out, DWORD cap) {
    if (!in || !*in) return 0;
    DWORD n = GetFullPathNameW(in, cap, out, NULL);
    if (n == 0 || n >= cap) return 0;
    for (DWORD i = 0; i < n; i++) {
        wchar_t c = out[i];
        if (c == L'/') c = L'\\';
        else if (c >= L'A' && c <= L'Z') c = (wchar_t)(c + 32);
        out[i] = c;
    }
    return 1;
}

static uint64_t c391_hash(const wchar_t* s) {
    uint64_t h = 1469598103934665603ull;
    for (; *s; s++) { h ^= (uint64_t)(uint16_t)*s; h *= 1099511628211ull; }
    return h ? h : 1u;
}

static int c391_watched(const wchar_t* norm) {
    if (s_c391_root_n && !wcsncmp(norm, s_c391_root, s_c391_root_n) && norm[s_c391_root_n] == L'\\') return 1;
    for (int i = 0; i < s_c391_disc_dirs; i++) {
        size_t n = wcslen(s_c391_disc_dir[i]);
        if (n && !wcsncmp(norm, s_c391_disc_dir[i], n) && norm[n] == L'\\') return 1;
    }
    return 0;
}

/* slot for key (caller holds the lock exclusively); NULL when full */
static uint8_t* c391_slot(uint64_t key) {
    uint32_t i = (uint32_t)(key ^ (key >> 29)) & (C391_HASH_SLOTS - 1u);
    for (uint32_t k = 0; k < C391_HASH_SLOTS; k++, i = (i + 1u) & (C391_HASH_SLOTS - 1u)) {
        if (s_c391_key[i] == key) return &s_c391_state[i];
        if (s_c391_key[i] == 0) { s_c391_key[i] = key; s_c391_state[i] = 0; return &s_c391_state[i]; }
    }
    return NULL;
}

static void c391_max(volatile LONG* m, LONG v) {
    LONG o;
    while ((o = *m) < v && InterlockedCompareExchange(m, v, o) != o) {}
}

static HANDLE WINAPI c391_cfw(LPCWSTR name, DWORD acc, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags,
                              HANDLE tmpl) {
    const int game = GetCurrentThreadId() == s_c391_game_tid;
    const uint64_t t0 = c391_ms();
    wchar_t norm[MAX_PATH * 2];
    uint8_t* st = NULL;
    int first = 0, waited = 0;
    if ((s_c391_sim_ms > 0 || s_c391_log) && c391_norm(name, norm, MAX_PATH * 2) && c391_watched(norm)) {
        const int rd = disp == OPEN_EXISTING && !(acc & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA));
        const DWORD fa = GetFileAttributesW(name);       /* only an existing regular file can be cold */
        const int file = fa != INVALID_FILE_ATTRIBUTES && !(fa & FILE_ATTRIBUTE_DIRECTORY);
        uint64_t key = c391_hash(norm);
        AcquireSRWLockExclusive(&s_c391_lock);
        st = file || !rd ? c391_slot(key) : NULL;
        if (st) {
            if (!rd) *st = 2;                                  /* created / written by us = warm */
            else if (*st == 0) { *st = 1; first = 1; }
            else while (*st == 1) { waited = 1; SleepConditionVariableSRW(&s_c391_cv, &s_c391_lock, INFINITE, 0); }
        }
        ReleaseSRWLockExclusive(&s_c391_lock);
        if (first && s_c391_sim_ms > 0) {
            if (s_c391_log > 1) { fprintf(stdout, "driver.personal: C391 sim cold open on thread %lu%s: %ls\n",
                                          (unsigned long)GetCurrentThreadId(), game ? " (game)" : "", name); fflush(stdout); }
            Sleep((DWORD)s_c391_sim_ms);                       /* test aid: the cold file's cost */
        }
    }
    HANDLE h = s_c391_real_cfw(name, acc, share, sa, disp, flags, tmpl);
    if (first) {
        AcquireSRWLockExclusive(&s_c391_lock);
        *st = 2;
        ReleaseSRWLockExclusive(&s_c391_lock);
        WakeAllConditionVariable(&s_c391_cv);
    }
    if (game) {
        const LONG ms = (LONG)(c391_ms() - t0);
        if (first || waited) { InterlockedIncrement(&s_c391_game_cold); c391_max(&s_c391_game_cold_max_ms, ms); }
        if (ms >= (LONG)C391_GAME_SLOW_MS) {
            InterlockedIncrement(&s_c391_game_slow); c391_max(&s_c391_game_slow_max_ms, ms);
            if (s_c391_log) {
                fprintf(stdout, "driver.personal: C391 game-thread open %ld ms%s %ls\n", (long)ms,
                        first ? " (first open)" : (waited ? " (waited for the prefetch)" : ""), name);
                fflush(stdout);
            }
        }
    }
    return h;
}

/* point every import slot of `mod` that holds CreateFileW at the hook */
static int c391_patch_module(HMODULE mod, void* const* targets, int nt) {
    if (!mod) return 0;
    uint8_t* base = (uint8_t*)mod;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    IMAGE_NT_HEADERS* nt_h = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt_h->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return 0;
    int n = 0;
    for (IMAGE_IMPORT_DESCRIPTOR* d = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); d->Name; d++) {
        for (IMAGE_THUNK_DATA* t = (IMAGE_THUNK_DATA*)(base + d->FirstThunk); t->u1.Function; t++) {
            void* f = (void*)(uintptr_t)t->u1.Function;
            for (int k = 0; k < nt; k++) {
                if (!targets[k] || f != targets[k]) continue;
                DWORD old;
                if (VirtualProtect(&t->u1.Function, sizeof t->u1.Function, PAGE_READWRITE, &old)) {
                    t->u1.Function = (ULONG_PTR)(uintptr_t)&c391_cfw;
                    VirtualProtect(&t->u1.Function, sizeof t->u1.Function, old, &old);
                    n++;
                }
                break;
            }
        }
    }
    return n;
}

static void c391_hook_install(void) {
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll"), kb = GetModuleHandleW(L"kernelbase.dll");
    void* targets[2] = { k32 ? (void*)GetProcAddress(k32, "CreateFileW") : NULL, kb ? (void*)GetProcAddress(kb, "CreateFileW") : NULL };
    s_c391_real_cfw = (c391_cfw_t)(targets[1] ? targets[1] : targets[0]);
    if (!s_c391_real_cfw) return;
    static const wchar_t* mods[] = { L"ucrtbase.dll", L"msvcp140.dll", L"vcruntime140.dll", L"msvcrt.dll" };
    int n = c391_patch_module(GetModuleHandleW(NULL), targets, 2);
    for (size_t i = 0; i < sizeof mods / sizeof mods[0]; i++) n += c391_patch_module(GetModuleHandleW(mods[i]), targets, 2);
    fprintf(stdout, "driver.personal: C391 CreateFileW hook in %d import slot(s) (sim %d ms, log %d, prefetch %d)\n", n,
            s_c391_sim_ms, s_c391_log, s_c391_pref);
}

/* ---- prefetch ---------------------------------------------------------------------------------------------------- */
static int c391_ends(const wchar_t* s, const wchar_t* suf) {
    size_t a = wcslen(s), b = wcslen(suf);
    return a >= b && !_wcsicmp(s + a - b, suf);
}

static void c391_add(const wchar_t* path, uint64_t size, int cls) {
    if (!s_c391_items || (ULONG)s_c391_n >= C391_MAX_ITEMS) return;
    wchar_t* p = _wcsdup(path);
    if (!p) return;
    C391Item* it = &s_c391_items[s_c391_n++];
    it->path = p; it->size = size; it->cls = cls;
}

static void c391_walk(const wchar_t* dir, int depth) {
    wchar_t pat[MAX_PATH * 2];
    if (depth > 8 || _snwprintf(pat, MAX_PATH * 2, L"%ls\\*", dir) < 0) return;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileExW(pat, FindExInfoBasic, &fd, FindExSearchNameMatch, NULL, FIND_FIRST_EX_LARGE_FETCH);
    if (f == INVALID_HANDLE_VALUE) return;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        wchar_t p[MAX_PATH * 2];
        if (_snwprintf(p, MAX_PATH * 2, L"%ls\\%ls", dir, fd.cFileName) < 0) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth >= 0) c391_walk(p, depth + 1);
            else if (depth == -1 && (!_wcsicmp(fd.cFileName, L"saves") || !_wcsicmp(fd.cFileName, L"cards") ||
                                     !_wcsicmp(fd.cFileName, L"s0_saves") || !_wcsicmp(fd.cFileName, L"bios")))
                c391_walk(p, -2);                            /* memory cards, BIOS: their files only */
            continue;
        }
        uint64_t sz = ((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        if (c391_ends(fd.cFileName, L".lev")) {           /* disc overlays: the runtime reads them whole at boot */
            if (depth >= 0) { c391_add(p, sz, 0); c391_add(p, sz, C391_DISC_FULL); }
            continue;
        }
        int cls = 3;
        if (depth < 0) { if (sz > (8u << 20)) continue; cls = 1; }   /* the game folder itself: its small files */
        else if (c391_ends(p, L"\\cars\\index.bin") || c391_ends(p, L"d2_surface.bin") || wcsstr(p, L"\\c206\\")) cls = 1;
        else if (wcsstr(p, L"\\cars\\")) cls = 2;
        else {                                            /* a file right in a package's assets/: boot / frontend / level */
            const wchar_t* a = wcsstr(p, L"\\assets\\");
            if (a && !wcschr(a + 8, L'\\')) cls = 1;
        }
        c391_add(p, sz, cls);
    } while (FindNextFileW(f, &fd));
    FindClose(f);
}

static int c391_cmp(const void* a, const void* b) {
    const C391Item* x = (const C391Item*)a; const C391Item* y = (const C391Item*)b;
    if (x->cls != y->cls) return x->cls - y->cls;
    return x->size < y->size ? -1 : (x->size > y->size ? 1 : 0);
}

/* game.toml: discs = ["a.cue", ...] -> each cue + its FILE "x.bin" entries (class 3) */
static void c391_add_discs(void) {
    FILE* f = fopen("game.toml", "rb");
    if (!f) return;
    char line[4096];
    while (fgets(line, sizeof line, f)) {
        char* p = line; while (*p == ' ' || *p == '\t') p++;
        if (strncmp(p, "discs", 5) || !strchr(p, '[')) continue;
        for (char* q = strchr(p, '"'); q; ) {
            char* e = strchr(q + 1, '"'); if (!e) break;
            *e = 0;
            wchar_t cue[MAX_PATH]; char cue8[MAX_PATH];
            snprintf(cue8, sizeof cue8, "%s", q + 1);
            if (MultiByteToWideChar(CP_UTF8, 0, cue8, -1, cue, MAX_PATH) > 0) {
                WIN32_FILE_ATTRIBUTE_DATA a;
                if (GetFileAttributesExW(cue, GetFileExInfoStandard, &a)) {
                    c391_add(cue, a.nFileSizeLow, 0);
                    wchar_t full[MAX_PATH], *slash;
                    if (c391_norm(cue, full, MAX_PATH) && (slash = wcsrchr(full, L'\\')) != NULL) {
                        *slash = 0;
                        int dup = 0;
                        for (int i = 0; i < s_c391_disc_dirs; i++) dup |= !wcscmp(s_c391_disc_dir[i], full);
                        if (!dup && s_c391_disc_dirs < 4) wcscpy(s_c391_disc_dir[s_c391_disc_dirs++], full);
                        FILE* c = _wfopen(cue, L"rb");
                        char cl[1024];
                        while (c && fgets(cl, sizeof cl, c)) {
                            char* a1 = strstr(cl, "FILE \""); if (!a1) continue;
                            a1 += 6; char* a2 = strchr(a1, '"'); if (!a2) continue; *a2 = 0;
                            wchar_t bn[MAX_PATH], bin[MAX_PATH * 2];
                            if (MultiByteToWideChar(CP_UTF8, 0, a1, -1, bn, MAX_PATH) <= 0) continue;
                            if (bn[0] && bn[1] == L':') wcsncpy(bin, bn, MAX_PATH * 2 - 1), bin[MAX_PATH * 2 - 1] = 0;
                            else _snwprintf(bin, MAX_PATH * 2, L"%ls\\%ls", full, bn);
                            WIN32_FILE_ATTRIBUTE_DATA b;
                            if (GetFileAttributesExW(bin, GetFileExInfoStandard, &b)) {
                                const uint64_t bsz = ((uint64_t)b.nFileSizeHigh << 32) | b.nFileSizeLow;
                                c391_add(bin, bsz, 0);                  /* open + first MB (gated) */
                                c391_add(bin, bsz, C391_DISC_FULL);     /* read through if online-only */
                            }
                        }
                        if (c) fclose(c);
                    }
                }
            }
            q = strchr(e + 1, '"');
            if (strchr(e + 1, ']') && (!q || strchr(e + 1, ']') < q)) break;
        }
    }
    fclose(f);
}

static void c391_warm_one(const C391Item* it, uint8_t* buf, DWORD cap) {
    const int open_only = it->cls == 0, disc_full = it->cls == C391_DISC_FULL;
    DWORD attr = GetFileAttributesW(it->path);
    /* OneDrive placeholder still online-only: RECALL_ON_DATA_ACCESS 0x400000, RECALL_ON_OPEN 0x40000, OFFLINE 0x1000 */
    const int cold = attr != INVALID_FILE_ATTRIBUTES && (attr & (0x400000u | 0x40000u | FILE_ATTRIBUTE_OFFLINE));
    if (disc_full && !cold) return;                                 /* local already: the cls-0 open was the cost */
    HANDLE h = CreateFileW(it->path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    uint64_t left = open_only ? (uint64_t)cap : it->size;           /* a disc image: the open (scan) + first MB */
    DWORD got;
    while (left > 0 && ReadFile(h, buf, cap, &got, NULL) && got > 0) {
        InterlockedAdd64(&s_c391_bytes, got);
        left = got >= left ? 0 : left - got;
    }
    CloseHandle(h);
}

static DWORD WINAPI c391_worker(LPVOID arg) {
    const int disc_worker = (int)(intptr_t)arg;
    const DWORD cap = 1u << 20;
    uint8_t* buf = (uint8_t*)VirtualAlloc(NULL, cap, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!buf) return 0;
    if (disc_worker) SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);   /* low I/O priority */
    for (;;) {
        LONG i;
        if (disc_worker) {   /* the disc images, after the gated set */
            static volatile LONG s_disc_next;
            while (s_c391_gate_done < s_c391_gate_n) Sleep(50);
            i = s_c391_gate_n + InterlockedIncrement(&s_disc_next) - 1;
            if (i >= s_c391_n) break;
        } else {
            i = InterlockedIncrement(&s_c391_next) - 1;
            if (i >= s_c391_gate_n) break;
        }
        c391_warm_one(&s_c391_items[i], buf, cap);
        if (!disc_worker && InterlockedIncrement(&s_c391_gate_done) == s_c391_gate_n) s_c391_gate_ms = c391_ms() - s_c391_t0_ms;
        InterlockedIncrement(&s_c391_done_all);
    }
    VirtualFree(buf, 0, MEM_RELEASE);
    return 0;
}

/* the list (and the disc folders the hook watches); the workers start after the hook is in */
static void c391_prefetch_list(void) {
    s_c391_t0_ms = c391_ms();
    if (s_c391_pref <= 0) { c391_add_discs(); return; }
    c391_walk(L"mods\\packages", 0);
    c391_walk(L"assets", 0);
    c391_walk(L".", -1);                                /* the game folder's own small files (game.toml, ini, flags) */
    c391_add_discs();
    qsort(s_c391_items, (size_t)s_c391_n, sizeof(C391Item), c391_cmp);
    LONG gated = 0;
    while (gated < s_c391_n && s_c391_items[gated].cls != C391_DISC_FULL) gated++;
    s_c391_gate_n = gated;
    uint64_t gb = 0;
    for (LONG i = 0; i < gated; i++) gb += s_c391_items[i].size;
    fprintf(stdout, "driver.personal: C391 prefetch: %ld gated files (%.1f MB), %ld disc image file(s), %d workers\n",
            (long)gated, gb / 1048576.0, (long)(s_c391_n - gated), s_c391_threads);
}

static void c391_prefetch_start(void) {
    const LONG gated = s_c391_gate_n;
    for (int k = 0; k < s_c391_threads; k++) {
        HANDLE t = CreateThread(NULL, 0, c391_worker, (LPVOID)0, 0, NULL);
        if (t) CloseHandle(t);
    }
    if (s_c391_n > gated) {
        HANDLE t = CreateThread(NULL, 0, c391_worker, (LPVOID)1, 0, NULL);
        if (t) CloseHandle(t);
    }
}

static void c391_summary(const char* why) {
    fprintf(stdout, "driver.personal: C391 %s: gate %ld / %ld files warm%s (%llu ms), all %ld / %ld, %.1f MB read; "
            "game-thread cold opens %ld (max %ld ms), opens >= %u ms %ld (max %ld ms)\n", why,
            (long)s_c391_gate_done, (long)s_c391_gate_n, s_c391_gate_done >= s_c391_gate_n ? "" : " (NOT all)",
            (unsigned long long)(s_c391_gate_ms ? s_c391_gate_ms : c391_ms() - s_c391_t0_ms), (long)s_c391_done_all,
            (long)s_c391_n, s_c391_bytes / 1048576.0, (long)s_c391_game_cold, (long)s_c391_game_cold_max_ms,
            C391_GAME_SLOW_MS, (long)s_c391_game_slow, (long)s_c391_game_slow_max_ms);
    fflush(stdout);
}

static void c391_atexit(void) { if (s_c391_pref > 0 || s_c391_log) c391_summary("at exit"); }

/* emulation thread, every vblank (called from driver_chicago.c area_switch_guard_vblank) */
void c391_vblank(void) {
    if (s_c391_pref < 0) return;
    if (s_c391_game_tid != GetCurrentThreadId() && s_c391_log > 1)
        fprintf(stdout, "driver.personal: C391 vblank thread %lu (was %lu)\n", (unsigned long)GetCurrentThreadId(),
                (unsigned long)s_c391_game_tid);
    s_c391_game_tid = GetCurrentThreadId();
    if (s_c391_pref <= 0) return;
    const int pending = s_c391_gate_done < s_c391_gate_n;
    const int timed_out = pending && c391_ms() - s_c391_t0_ms > (uint64_t)s_c391_gate_max_s * 1000u;
    if (pending && !timed_out && psx_mod_game_started()) {
        if (!s_c391_holding) {
            s_c391_holding = 1; s_c391_hold_vb = 0;
            cdrom_c391_hold_set(1);
            fprintf(stdout, "driver.personal: C391 CD data hold on (prefetch %ld / %ld files warm)\n",
                    (long)s_c391_gate_done, (long)s_c391_gate_n); fflush(stdout);
        }
        s_c391_hold_vb++;
    } else if (s_c391_holding) {
        s_c391_holding = 0;
        cdrom_c391_hold_set(0);
        fprintf(stdout, "driver.personal: C391 CD data hold off after %u vblanks%s\n", s_c391_hold_vb,
                timed_out ? " (gate timeout: CHI_C391_GATE_MAX_S)" : ""); fflush(stdout);
    }
    if (!pending && !s_c391_gate_logged) { s_c391_gate_logged = 1; c391_summary("prefetch gate done"); }
}

PSX_MOD_CONSTRUCTOR(c391_register) {
    s_c391_main_tid = GetCurrentThreadId();
    s_c391_game_tid = s_c391_main_tid;                  /* the emulation runs on the main thread; vblank confirms it */
    s_c391_pref = c391_env_int("CHI_C391_PREFETCH", 0, 0, 1);
    s_c391_sim_ms = c391_env_int("CHI_C391_SIMSLOW", 0, 0, 60000);
    s_c391_log = c391_env_int("CHI_C391_LOG", 0, 0, 2);
    s_c391_threads = c391_env_int("CHI_C391_THREADS", 8, 1, 16);
    s_c391_gate_max_s = c391_env_int("CHI_C391_GATE_MAX_S", 180, 5, 3600);
    if (!s_c391_pref && !s_c391_sim_ms && !s_c391_log) { s_c391_pref = -1; return; }   /* all off: nothing installed */
    wchar_t cwd[MAX_PATH];
    if (GetCurrentDirectoryW(MAX_PATH, cwd) && c391_norm(cwd, s_c391_root, MAX_PATH)) {
        s_c391_root_n = wcslen(s_c391_root);
        while (s_c391_root_n && s_c391_root[s_c391_root_n - 1] == L'\\') s_c391_root[--s_c391_root_n] = 0;
    }
    s_c391_items = (C391Item*)calloc(C391_MAX_ITEMS, sizeof(C391Item));
    c391_prefetch_list();                               /* + the disc folders the hook watches */
    if (s_c391_sim_ms > 0 || s_c391_log) c391_hook_install();
    if (s_c391_pref > 0 && s_c391_items) c391_prefetch_start();
    atexit(c391_atexit);
}

#else
int c391_prefetch_on(void) { return 0; }
void c391_vblank(void) {}
#endif

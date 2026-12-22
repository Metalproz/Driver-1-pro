/* C872 (Infrastructure #360, 13.12., user probe 78: window sometimes 'Not Responding' while the game runs on).
 *
 * The emulation thread is the window thread: it pumps the Win32 queue once per guest vblank (sdl_vblank_present_body),
 * so any host call on it that blocks >= 5 s makes Windows mark the window hung. Repro (#373, devtest/infra373/c872):
 * a file in the game folder held the way a sync client holds it (read handle + oplock, slow to release on a break)
 * makes DeleteFile / MoveFile / a truncating open of that file wait inside the kernel until the holder lets go; CPU
 * contention alone (game pinned with busy processes) never stalled the pump (max 45 ms). On the OneDrive Desktop the
 * game folder is such a folder. The emulation thread rewrites oc_host_<hash>.txt there (C189 / C461: remove + rename,
 * every >= 30 s while the speed guard changes, and at every ceiling cut).
 *
 * CHI_C872=1 (default OFF until tested): these small rewrites are handed to one background writer thread (latest
 * content per path wins; written to <path>.tmp, then MoveFileExW REPLACE_EXISTING, retried for up to 30 s on a
 * sharing violation); the emulation thread only copies the bytes. Host-only (M8 list: a PS1 has no host files).
 * C881 (#360, 14.12., code review): exit waits for the writer (c872_drain, atexit, <= C872_EXIT_MS); a swap that never
 * got through leaves the newer text in <path>.tmp and c872_take_tmp swaps it in (or reads it) at the next start; failed
 * writes are logged; c872_remove_after: an old file goes once the new one is really written (C632's PC-named file).
 */
#if defined(_WIN32)

#define C872_SLOTS 4
#define C872_MAX (16u * 1024u)
#ifndef C872_RETRY_MS
#define C872_RETRY_MS 30000u                                        /* a locked file: give up (text kept in the .tmp) */
#endif
#ifndef C872_EXIT_MS
#define C872_EXIT_MS 3000u                                          /* longest wait for the writer at exit */
#endif

typedef struct { char path[260]; char data[C872_MAX]; size_t n; volatile LONG pending; char old[260]; } C872Slot;
static C872Slot s_c872[C872_SLOTS];
static int s_c872_busy;                                             /* a text taken from a slot is being written (lock) */
static CONDITION_VARIABLE s_c872_idle = CONDITION_VARIABLE_INIT;
static SRWLOCK s_c872_lock = SRWLOCK_INIT;
static HANDLE s_c872_ev, s_c872_thread;
static volatile LONG s_c872_done, s_c872_retries, s_c872_failed;
static volatile LONG64 s_c872_max_ms;

int c872_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C872"); v = e && e[0] == '1'; }
    return v;
}

/* C881: one log line per failed write (first 10) */
static void c872_fail(const char* path, const char* what, DWORD err) {
    const LONG k = InterlockedIncrement(&s_c872_failed);
    if (k <= 10)
        fprintf(stdout, "driver.personal: C872 %s not written: %s (Windows error %lu)\n", path, what, (unsigned long)err);
}

/* C881: the old file (and its .tmp) go now that the new one is in place; no name in the log (C632: it holds the PC name) */
static int c872_remove_old(const char* old) {
    char tmp[280];
    snprintf(tmp, sizeof(tmp), "%s.tmp", old);
    int ok = 1;
    for (int f = 0; f < 2; f++) {
        const char* p = f ? tmp : old;
        for (int k = 0; !DeleteFileA(p); k++) {
            const DWORD err = GetLastError();
            if (err == ERROR_FILE_NOT_FOUND) break;
            if ((err != ERROR_SHARING_VIOLATION && err != ERROR_ACCESS_DENIED) || k >= 10) { ok = 0; break; }
            Sleep(50);
        }
    }
    fprintf(stdout, "driver.personal: C632 old PC-named Uncap file %s\n", ok ? "removed (the new file is written)"
                                                                    : "could not be removed yet (next write tries again)");
    return ok;
}

/* 1 = path now holds data. newer: a later text for path is queued (C881: a stuck swap must not keep it out of the .tmp) */
static int c872_write_one(const char* path, const char* data, size_t n, volatile LONG* newer) {
    char tmp[280];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    const ULONGLONG t0 = GetTickCount64();
    FILE* f = fopen(tmp, "wb");
    if (!f) { c872_fail(path, "the .tmp cannot be created", GetLastError()); return 0; }
    const int bad = fwrite(data, 1, n, f) != n;
    if (fclose(f) != 0 || bad) { const DWORD err = GetLastError(); remove(tmp); c872_fail(path, "the .tmp write failed", err); return 0; }
    for (int k = 0; ; k++) {                                        /* a sync client may hold the old file a moment */
        if (MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING)) break;
        const DWORD err = GetLastError();
        if ((err != ERROR_SHARING_VIOLATION && err != ERROR_ACCESS_DENIED) || GetTickCount64() - t0 > C872_RETRY_MS) {
            c872_fail(path, "the old file is held; the new text stays in the .tmp, taken at the next start", err);
            return 0;                                               /* (c872_take_tmp, C881) */
        }
        InterlockedIncrement(&s_c872_retries);
        if (InterlockedCompareExchange(newer, 0, 0)) return 0;      /* (the worker writes that one next) */
        Sleep(k < 10 ? 50 : 500);
    }
    const LONG64 ms = (LONG64)(GetTickCount64() - t0);
    if (ms > s_c872_max_ms) s_c872_max_ms = ms;
    InterlockedIncrement(&s_c872_done);
    return 1;
}

static DWORD WINAPI c872_worker(LPVOID arg) {
    (void)arg;
    static char data[C872_MAX];
    char path[260], old[260];
    for (;;) {
        WaitForSingleObject(s_c872_ev, INFINITE);
        for (int again = 1; again; ) {
            again = 0;
            for (int i = 0; i < C872_SLOTS; i++) {
                size_t n = 0;
                AcquireSRWLockExclusive(&s_c872_lock);
                if (s_c872[i].pending) {
                    memcpy(path, s_c872[i].path, sizeof(path)); n = s_c872[i].n; memcpy(data, s_c872[i].data, n);
                    memcpy(old, s_c872[i].old, sizeof(old));
                    s_c872[i].pending = 0; again = 1; s_c872_busy = 1;
                }
                ReleaseSRWLockExclusive(&s_c872_lock);
                if (!n) continue;
                const int gone = c872_write_one(path, data, n, &s_c872[i].pending) && old[0] && c872_remove_old(old);
                AcquireSRWLockExclusive(&s_c872_lock);
                if (gone) s_c872[i].old[0] = 0;
                s_c872_busy = 0;
                ReleaseSRWLockExclusive(&s_c872_lock);
                WakeAllConditionVariable(&s_c872_idle);
            }
        }
    }
    return 0;
}

void c872_summary(void);

/* C881: wait until every queued text is written, at most wait_ms. 1 = all written. (A swap still retrying then has its
 * text in the .tmp already: c872_take_tmp at the next start.) */
int c872_drain(unsigned wait_ms) {
    if (!s_c872_thread) return 1;
    const ULONGLONG t0 = GetTickCount64();
    int left;
    AcquireSRWLockExclusive(&s_c872_lock);
    for (;;) {
        left = s_c872_busy;
        for (int i = 0; i < C872_SLOTS; i++) left += s_c872[i].pending != 0;
        const ULONGLONG el = GetTickCount64() - t0;
        if (!left || el >= wait_ms) break;
        SleepConditionVariableSRW(&s_c872_idle, &s_c872_lock, (DWORD)(wait_ms - el), 0);
    }
    ReleaseSRWLockExclusive(&s_c872_lock);
    if (left) fprintf(stdout, "driver.personal: C872 %d small file write(s) not finished after %u ms\n", left, wait_ms);
    return !left;
}
static void c872_atexit(void) { c872_drain(C872_EXIT_MS); c872_summary(); fflush(stdout); }

/* C881, at start: a valid <path>.tmp newer than <path> (or <path> missing) = the last text, its swap never got through.
 * It is swapped in; while the old file is held, tmp (out) is the file to read. 0 = read path, 1 = read tmp. */
int c872_take_tmp(const char* path, char* tmp, size_t tn, int (*valid)(const char* text)) {
    if (!c872_on() || !path || !path[0]) return 0;
    snprintf(tmp, tn, "%s.tmp", path);
    WIN32_FILE_ATTRIBUTE_DATA a, b;
    if (!GetFileAttributesExA(tmp, GetFileExInfoStandard, &a)) return 0;
    static char text[C872_MAX + 1];
    FILE* f = fopen(tmp, "rb");
    if (!f) return 0;
    const size_t n = fread(text, 1, C872_MAX, f);
    fclose(f);
    text[n] = 0;
    const int have = GetFileAttributesExA(path, GetFileExInfoStandard, &b) != 0;
    if (!n || strlen(text) != n || !valid(text) || (have && CompareFileTime(&a.ftLastWriteTime, &b.ftLastWriteTime) <= 0)) {
        if (have) DeleteFileA(tmp);                                 /* cut short or older: the main file counts */
        return 0;
    }
    const int in = MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING) != 0;
    fprintf(stdout, "driver.personal: C872 %s: newer text taken from its .tmp%s\n", path, in ? "" : " (the old file is held: read only)");
    return !in;
}

/* C881: when the next text queued for path is really written, remove old (and old.tmp). Call before that c872_write_async. */
int c872_remove_after(const char* path, const char* old) {
    if (!c872_on() || !path || !old || strlen(path) >= 260 || strlen(old) >= 260) return 0;
    int slot = -1;
    AcquireSRWLockExclusive(&s_c872_lock);
    for (int i = 0; i < C872_SLOTS && slot < 0; i++)
        if (s_c872[i].path[0] && strcmp(s_c872[i].path, path) == 0) slot = i;
    for (int i = 0; i < C872_SLOTS && slot < 0; i++)
        if (!s_c872[i].path[0]) slot = i;
    if (slot >= 0) {
        snprintf(s_c872[slot].path, sizeof(s_c872[slot].path), "%s", path);
        snprintf(s_c872[slot].old, sizeof(s_c872[slot].old), "%s", old);
    }
    ReleaseSRWLockExclusive(&s_c872_lock);
    return slot >= 0;
}

/* Queue a whole-file rewrite of path (relative to the game folder or absolute). 1 = queued, 0 = not (caller writes). */
int c872_write_async(const char* path, const char* data, size_t n) {
    if (!c872_on() || !path || !n || n > C872_MAX || strlen(path) >= 260) return 0;
    if (!s_c872_thread) {
        s_c872_ev = CreateEventA(NULL, FALSE, FALSE, NULL);
        s_c872_thread = s_c872_ev ? CreateThread(NULL, 0, c872_worker, NULL, 0, NULL) : NULL;
        if (!s_c872_thread) return 0;
        SetThreadPriority(s_c872_thread, THREAD_PRIORITY_BELOW_NORMAL);
        atexit(c872_atexit);                                        /* C881 */
    }
    int slot = -1;
    AcquireSRWLockExclusive(&s_c872_lock);
    for (int i = 0; i < C872_SLOTS && slot < 0; i++)
        if (s_c872[i].path[0] && strcmp(s_c872[i].path, path) == 0) slot = i;          /* latest content wins */
    for (int i = 0; i < C872_SLOTS && slot < 0; i++)
        if (!s_c872[i].path[0]) slot = i;
    if (slot >= 0) {
        snprintf(s_c872[slot].path, sizeof(s_c872[slot].path), "%s", path);
        memcpy(s_c872[slot].data, data, n); s_c872[slot].n = n; s_c872[slot].pending = 1;
    }
    ReleaseSRWLockExclusive(&s_c872_lock);
    if (slot < 0) return 0;
    SetEvent(s_c872_ev);
    return 1;
}

/* one summary line (log at exit / on demand) */
void c872_summary(void) {
    if (!c872_on() || !s_c872_thread) return;
    fprintf(stdout, "driver.personal: C872 background writes %ld (max %lld ms, %ld retries, %ld failed)\n",
            (long)s_c872_done, (long long)s_c872_max_ms, (long)s_c872_retries, (long)s_c872_failed);
}

#else
int c872_on(void) { return 0; }
int c872_write_async(const char* path, const char* data, size_t n) { (void)path; (void)data; (void)n; return 0; }
int c872_drain(unsigned wait_ms) { (void)wait_ms; return 1; }
int c872_take_tmp(const char* path, char* tmp, size_t tn, int (*valid)(const char* text)) {
    (void)path; (void)tmp; (void)tn; (void)valid; return 0;
}
int c872_remove_after(const char* path, const char* old) { (void)path; (void)old; return 0; }
void c872_summary(void) {}
#endif

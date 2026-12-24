/*
 * memcard.c -- PS1 memory card image I/O
 *
 * 128KB per card, organized as 1024 sectors of 128 bytes each.
 * Stored as raw .mcd files on disk.
 *
 * Pure hardware simulation. No BIOS state, no HLE, no stubs.
 *
 * Ported from v3 with audit:
 *   - Removed all fprintf (CLAUDE.md rule #3)
 *   - No BIOS manipulation found (clean)
 *   - No fake events found (clean)
 */

#include "memcard.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#endif

#define MAX_CARDS 2

typedef struct {
    uint8_t data[MEMCARD_SIZE];
    char filepath[512];
    int present;
    int dirty;
} MemCard;

static MemCard cards[MAX_CARDS];

/* driver_personal C872 (Infrastructure #360, 13.12.; runtime switch CHI_C872=1, default OFF = old behaviour): memcard_flush
 * rewrote the whole 128 KB card file on the emulation thread (= the window thread) after EVERY sector write (sio.c
 * MC_WRITE_CHK). In a folder a sync client holds (OneDrive Desktop) the truncating open waits until the client lets go:
 * 10 s holds hung the window ('Not Responding', #373 repro). With the switch: memcard_flush only copies the card image
 * (latest image per card wins = ordered and coalesced: an image is the whole card, a newer one supersedes an older one)
 * and one writer thread writes <card>.tmp (flushed) and swaps it in with MoveFileEx REPLACE_EXISTING | WRITE_THROUGH; a
 * failed swap keeps the image queued and retries (never dropped). memcard_flush_all (atexit + shutdown) and every path
 * re-bind / reload first drain the queue (30 s), then write what is left on the calling thread. At start a complete
 * <card>.tmp newer than <card> (a cut between write and swap) is taken. Host-only (M8 list). */
#ifdef _WIN32
#include <windows.h>
static int c872_card_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C872"); v = e && e[0] == '1'; }
    return v;
}
typedef struct { uint8_t data[MEMCARD_SIZE]; char path[512]; int pending; } C872Card;
static C872Card s_c872c[MAX_CARDS];
static CRITICAL_SECTION s_c872c_cs;
static CONDITION_VARIABLE s_c872c_work, s_c872c_idle;
static HANDLE s_c872c_thread;
static int s_c872c_busy;
static volatile LONG s_c872c_writes, s_c872c_retries, s_c872c_fails, s_c872c_max_ms;

/* 1 = written and swapped in */
static int c872c_write(const char* path, const uint8_t* data, DWORD wait_ms) {
    char tmp[540];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    const ULONGLONG t0 = GetTickCount64();
    HANDLE h = CreateFileA(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD put = 0;
    const BOOL ok = WriteFile(h, data, MEMCARD_SIZE, &put, NULL) && put == MEMCARD_SIZE && FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok) return 0;
    for (int k = 0; ; k++) {
        if (MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) break;
        const DWORD err = GetLastError();
        if ((err != ERROR_SHARING_VIOLATION && err != ERROR_ACCESS_DENIED && err != ERROR_LOCK_VIOLATION)
            || GetTickCount64() - t0 > wait_ms)
            return 0;                                           /* the complete .tmp stays (taken at the next start) */
        InterlockedIncrement(&s_c872c_retries);
        Sleep(k < 10 ? 50 : 250);
    }
    const LONG ms = (LONG)(GetTickCount64() - t0);
    if (ms > s_c872c_max_ms) s_c872c_max_ms = ms;
    InterlockedIncrement(&s_c872c_writes);
    return 1;
}

static DWORD WINAPI c872c_worker(LPVOID arg) {
    (void)arg;
    static uint8_t buf[MEMCARD_SIZE];
    char path[512];
    EnterCriticalSection(&s_c872c_cs);
    for (;;) {
        int i = -1;
        for (int c = 0; c < MAX_CARDS && i < 0; c++) if (s_c872c[c].pending) i = c;
        if (i < 0) {
            s_c872c_busy = 0;
            WakeAllConditionVariable(&s_c872c_idle);
            SleepConditionVariableCS(&s_c872c_work, &s_c872c_cs, INFINITE);
            continue;
        }
        memcpy(buf, s_c872c[i].data, MEMCARD_SIZE);
        memcpy(path, s_c872c[i].path, sizeof(path));
        s_c872c[i].pending = 0;
        s_c872c_busy = 1;
        LeaveCriticalSection(&s_c872c_cs);
        const int ok = c872c_write(path, buf, 5000);
        EnterCriticalSection(&s_c872c_cs);
        if (!ok) {
            InterlockedIncrement(&s_c872c_fails);
            if (!s_c872c[i].pending) {                          /* no newer image queued meanwhile: keep this one */
                memcpy(s_c872c[i].data, buf, MEMCARD_SIZE);
                memcpy(s_c872c[i].path, path, sizeof(path));
                s_c872c[i].pending = 1;
            }
            LeaveCriticalSection(&s_c872c_cs);
            Sleep(500);
            EnterCriticalSection(&s_c872c_cs);
        }
    }
}

static int c872c_start(void) {
    if (s_c872c_thread) return 1;
    InitializeCriticalSection(&s_c872c_cs);
    InitializeConditionVariable(&s_c872c_work);
    InitializeConditionVariable(&s_c872c_idle);
    s_c872c_thread = CreateThread(NULL, 0, c872c_worker, NULL, 0, NULL);
    return s_c872c_thread != NULL;
}

/* queue card's current image; 1 = queued */
static int c872c_queue(int card) {
    if (!c872_card_on() || !c872c_start()) return 0;
    EnterCriticalSection(&s_c872c_cs);
    memcpy(s_c872c[card].data, cards[card].data, MEMCARD_SIZE);
    snprintf(s_c872c[card].path, sizeof(s_c872c[card].path), "%s", cards[card].filepath);
    s_c872c[card].pending = 1;
    s_c872c_busy = 1;
    WakeConditionVariable(&s_c872c_work);
    LeaveCriticalSection(&s_c872c_cs);
    return 1;
}

/* wait until the writer is idle (max wait_ms); then write whatever is still queued on this thread */
static void c872c_drain(DWORD wait_ms) {
    if (!s_c872c_thread) return;
    const ULONGLONG t0 = GetTickCount64();
    EnterCriticalSection(&s_c872c_cs);
    while (s_c872c_busy || s_c872c[0].pending || s_c872c[1].pending) {
        const ULONGLONG el = GetTickCount64() - t0;
        if (el >= wait_ms) break;
        SleepConditionVariableCS(&s_c872c_idle, &s_c872c_cs, (DWORD)(wait_ms - el));
    }
    for (int c = 0; c < MAX_CARDS; c++) {
        if (!s_c872c[c].pending) continue;
        if (c872c_write(s_c872c[c].path, s_c872c[c].data, 5000)) s_c872c[c].pending = 0;
    }
    LeaveCriticalSection(&s_c872c_cs);
}

/* at load: a complete <path>.tmp newer than <path> (or <path> missing) = the last image, cut before its swap */
static void c872c_take_tmp(const char* path) {
    if (!c872_card_on() || !path || !path[0]) return;
    char tmp[540];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    WIN32_FILE_ATTRIBUTE_DATA a, b;
    if (!GetFileAttributesExA(tmp, GetFileExInfoStandard, &a) || a.nFileSizeHigh || a.nFileSizeLow != MEMCARD_SIZE) return;
    const int have = GetFileAttributesExA(path, GetFileExInfoStandard, &b);
    if (have && CompareFileTime(&a.ftLastWriteTime, &b.ftLastWriteTime) <= 0) { DeleteFileA(tmp); return; }
    if (MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        fprintf(stdout, "psxrecomp: C872 card %s taken from its .tmp (cut before the swap)\n", path);
}

void memcard_c872_summary(void) {
    if (!s_c872c_thread) return;
    fprintf(stdout, "psxrecomp: C872 card writer: %ld writes (max %ld ms), %ld retries, %ld failed attempts\n",
            (long)s_c872c_writes, (long)s_c872c_max_ms, (long)s_c872c_retries, (long)s_c872c_fails);
    fflush(stdout);
}
#else
static int c872c_queue(int card) { (void)card; return 0; }
static void c872c_drain(unsigned wait_ms) { (void)wait_ms; }
static void c872c_take_tmp(const char* path) { (void)path; }
void memcard_c872_summary(void) {}
#endif

static void memcard_startup_diag(const char* dir, int slot, const char* outcome,
                                 size_t bytes)
{
    char log_path[640];
    FILE* log;
    int occupied = 0;
    int i;
    const unsigned magic0 = cards[slot].data[0];
    const unsigned magic1 = cards[slot].data[1];
    if (cards[slot].present && magic0 == 'M' && magic1 == 'C') {
        for (i = 1; i <= 15; ++i)
            if ((cards[slot].data[i * 128] & 0xF0u) == 0x50u)
                ++occupied;
    }
    fprintf(stdout,
            "psxrecomp: card slot=%d path=\"%s\" bytes=%zu outcome=%s "
            "magic=%02X%02X occupied_blocks=%d\n",
            slot + 1, cards[slot].filepath, bytes, outcome,
            magic0, magic1, occupied);
    fflush(stdout);
    if (!dir || !dir[0]) return;
    snprintf(log_path, sizeof(log_path), "%s%s%s", dir,
             (dir[strlen(dir) - 1] == '/' || dir[strlen(dir) - 1] == '\\')
                 ? "" : "/",
             "writable-state.log");
    log = fopen(log_path, "ab");
    if (!log) return;
    fprintf(log,
            "epoch=%lld event=card_startup slot=%d path=\"%s\" bytes=%zu "
            "outcome=%s magic=%02X%02X occupied_blocks=%d\n",
            (long long)time(NULL), slot, cards[slot].filepath, bytes, outcome,
            magic0, magic1, occupied);
    fclose(log);
}

/* XOR checksum of bytes 0x00-0x7E, stored at 0x7F. */
static uint8_t frame_checksum(const uint8_t *frame) {
    uint8_t xor_val = 0;
    for (int i = 0; i < 127; i++)
        xor_val ^= frame[i];
    return xor_val;
}

/* Format a 128KB card image to match a real PS1 blank card.
 * Layout verified against DuckStation's MemoryCardImage::Format(). */
static void memcard_format(uint8_t *data) {
    memset(data, 0xFF, MEMCARD_SIZE);

    /* Frame 0: Header ("MC" magic) */
    memset(&data[0], 0x00, 128);
    data[0] = 'M';
    data[1] = 'C';
    data[0x7F] = frame_checksum(&data[0]);

    /* Frames 1-15: Directory entries (all free) */
    for (int s = 1; s <= 15; s++) {
        int off = s * 128;
        memset(&data[off], 0x00, 128);
        data[off + 0] = 0xA0;  /* status: free/available */
        data[off + 8] = 0xFF;  /* next block pointer = none */
        data[off + 9] = 0xFF;
        data[off + 0x7F] = frame_checksum(&data[off]);
    }

    /* Frames 16-35: Broken sector list (no broken sectors) */
    for (int s = 16; s <= 35; s++) {
        int off = s * 128;
        memset(&data[off], 0x00, 128);
        data[off + 0] = 0xFF;
        data[off + 1] = 0xFF;
        data[off + 2] = 0xFF;
        data[off + 3] = 0xFF;
        data[off + 8] = 0xFF;
        data[off + 9] = 0xFF;
        data[off + 0x7F] = frame_checksum(&data[off]);
    }

    /* Frames 36-62: Broken sector replacement data + unused */
    for (int s = 36; s <= 62; s++) {
        memset(&data[s * 128], 0x00, 128);
    }

    /* Frame 63: Write test frame (copy of frame 0) */
    memcpy(&data[63 * 128], &data[0], 128);
}

/* mkdir -p: create each path component (guest sandbox is <memcard>/netplay). */
static void memcard_ensure_dir(const char* dir) {
    char tmp[512];
    size_t len;
    size_t i;
    if (!dir || !dir[0]) return;
    strncpy(tmp, dir, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = '\0';
    len = strlen(tmp);
    while (len > 1 && (tmp[len - 1] == '/' || tmp[len - 1] == '\\')) {
        tmp[--len] = '\0';
    }
    for (i = 1; i < len; i++) {
        if (tmp[i] == '/' || tmp[i] == '\\') {
#ifdef _WIN32
            if (i == 2 && tmp[1] == ':')
                continue;
#endif
            tmp[i] = '\0';
#ifdef _WIN32
            (void)_mkdir(tmp);
#else
            (void)mkdir(tmp, 0755);
#endif
            tmp[i] = '/';
        }
    }
#ifdef _WIN32
    (void)_mkdir(tmp);
#else
    (void)mkdir(tmp, 0755);
#endif
}

void memcard_init_slots(const char* dir, const MemcardSlotConfig slots[2]) {
    memset(cards, 0, sizeof(cards));
    memcard_ensure_dir(dir);

    for (int i = 0; i < MAX_CARDS; i++) {
        const char* outcome = "disabled";
        size_t io_bytes = 0;
        cards[i].present = 0;
        cards[i].dirty = 0;

        const int enabled = slots ? slots[i].enabled : 1;
        const char* path  = slots ? slots[i].path : NULL;
        if (!enabled) {
            memcard_startup_diag(dir, i, outcome, 0);
            continue;  /* slot empty: no card inserted */
        }

        if (path && path[0]) {
            snprintf(cards[i].filepath, sizeof(cards[i].filepath), "%s", path);
        } else if (dir) {
            snprintf(cards[i].filepath, sizeof(cards[i].filepath),
                     "%s/card%d.mcd", dir, i + 1);
        } else {
            continue;  /* no path and no dir: cannot resolve a file */
        }

        c872c_take_tmp(cards[i].filepath);                      /* C872 (CHI_C872 only) */
        FILE* f = fopen(cards[i].filepath, "rb");
        if (f) {
            size_t n = fread(cards[i].data, 1, MEMCARD_SIZE, f);
            fclose(f);
            io_bytes = n;
            if (n == MEMCARD_SIZE) {
                cards[i].present = 1;
                outcome = "loaded_existing";
            } else {
                outcome = "rejected_invalid_size";
            }
        } else {
            memcard_format(cards[i].data);
            f = fopen(cards[i].filepath, "wb");
            if (f) {
                size_t n = fwrite(cards[i].data, 1, MEMCARD_SIZE, f);
                int flush_ok = (fflush(f) == 0);
                int close_ok = (fclose(f) == 0);
                if (n == MEMCARD_SIZE && flush_ok && close_ok) {
                    cards[i].present = 1;
                    io_bytes = n;
                    outcome = "created_blank";
                } else {
                    io_bytes = n;
                    outcome = "create_failed";
                }
            } else {
                outcome = "create_failed";
            }
        }
        memcard_startup_diag(dir, i, outcome, io_bytes);
    }
}

void memcard_init(const char* dir) {
    const MemcardSlotConfig both[2] = { { NULL, 1 }, { NULL, 1 } };
    memcard_init_slots(dir, both);
}

int memcard_format_file(const char* path) {
    if (!path || !path[0]) return -1;
    uint8_t* data = (uint8_t*)malloc(MEMCARD_SIZE);
    if (!data) return -1;
    memcard_format(data);
    FILE* f = fopen(path, "wb");
    int ok = 0;
    if (f) {
        size_t n = fwrite(data, 1, MEMCARD_SIZE, f);
        int flush_ok = (fflush(f) == 0);
        int close_ok = (fclose(f) == 0);
        ok = (n == MEMCARD_SIZE && flush_ok && close_ok);
    }
    free(data);
    return ok ? 0 : -1;
}

int memcard_summary_path(const char* path, MemcardSummary* out) {
    if (!out) return -1;
    memset(out, 0, sizeof(*out));
    out->total_blocks = 15;
    if (!path || !path[0]) return 0;

    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    out->exists = 1;

    uint8_t* data = (uint8_t*)malloc(MEMCARD_SIZE);
    if (!data) { fclose(f); return 0; }
    size_t n = fread(data, 1, MEMCARD_SIZE, f);
    fclose(f);
    out->size_bytes = (long long)n;

    if (n == MEMCARD_SIZE && data[0] == 'M' && data[1] == 'C') {
        out->valid = 1;
        /* Directory frames 1..15: byte 0 is the block-allocation status.
         * 0xA0 = free; 0x51/0x52/0x53 = occupied (first/middle/last). */
        for (int s = 1; s <= 15; s++) {
            const uint8_t status = data[s * 128];
            const int used = ((status & 0xF0) == 0x50);
            out->block_used[s - 1] = (uint8_t)(used ? 1 : 0);
            if (used) out->used_blocks++;
        }
    }
    free(data);

#ifdef _WIN32
    struct _stat64 st;
    if (_stat64(path, &st) == 0) out->mtime = (long long)st.st_mtime;
#else
    struct stat st;
    if (stat(path, &st) == 0) out->mtime = (long long)st.st_mtime;
#endif
    return 0;
}

int memcard_read_sector(int card, int sector, uint8_t* buf) {
    if (card < 0 || card >= MAX_CARDS) return -1;
    if (!cards[card].present) return -1;
    if (sector < 0 || sector >= MEMCARD_SECTORS) return -1;

    memcpy(buf, cards[card].data + sector * MEMCARD_SECTOR_SIZE, MEMCARD_SECTOR_SIZE);
    return 0;
}

int memcard_write_sector(int card, int sector, const uint8_t* buf) {
    if (card < 0 || card >= MAX_CARDS) return -1;
    if (!cards[card].present) return -1;
    if (sector < 0 || sector >= MEMCARD_SECTORS) return -1;

    memcpy(cards[card].data + sector * MEMCARD_SECTOR_SIZE, buf, MEMCARD_SECTOR_SIZE);
    cards[card].dirty = 1;
    return 0;
}

void memcard_flush(int card) {
    if (card < 0 || card >= MAX_CARDS) return;
    if (!cards[card].dirty) return;
    if (cards[card].filepath[0] == '\0') return;
    if (c872c_queue(card)) { cards[card].dirty = 0; return; }   /* C872: the writer thread writes it */

    FILE* f = fopen(cards[card].filepath, "wb");
    if (f) {
        size_t n = fwrite(cards[card].data, 1, MEMCARD_SIZE, f);
        int flush_ok = (fflush(f) == 0);
        int close_ok = (fclose(f) == 0);
        if (n == MEMCARD_SIZE && flush_ok && close_ok) {
            cards[card].dirty = 0;
        }
    }
}

void memcard_flush_all(void) {
    for (int i = 0; i < MAX_CARDS; i++) {
        memcard_flush(i);
    }
    c872c_drain(30000);                                         /* C872: exit / shutdown keeps every queued image */
    memcard_c872_summary();
}

int memcard_is_present(int card) {
    if (card < 0 || card >= MAX_CARDS) return 0;
    return cards[card].present;
}

int memcard_debug_info(int card, const char **path_out,
                       uint8_t magic_out[2], int *present_out,
                       int *dirty_out) {
    if (card < 0 || card >= MAX_CARDS) return -1;
    if (path_out)    *path_out    = cards[card].filepath;
    if (magic_out)   { magic_out[0] = cards[card].data[0];
                       magic_out[1] = cards[card].data[1]; }
    if (present_out) *present_out = cards[card].present;
    if (dirty_out)   *dirty_out   = cards[card].dirty;
    return 0;
}

int memcard_debug_read_buffer(int card, uint32_t offset, uint32_t len,
                              uint8_t *dst) {
    if (card < 0 || card >= MAX_CARDS) return 0;
    if (!cards[card].present) return 0;
    if (!dst || len == 0) return 0;
    if (offset >= MEMCARD_SIZE) return 0;
    uint32_t avail = (uint32_t)MEMCARD_SIZE - offset;
    if (len > avail) len = avail;
    memcpy(dst, cards[card].data + offset, len);
    return (int)len;
}

int memcard_export_raw(int card, uint8_t *dst) {
    if (card < 0 || card >= MAX_CARDS || !dst) return -1;
    if (!cards[card].present) return -1;
    memcpy(dst, cards[card].data, MEMCARD_SIZE);
    return 0;
}

int memcard_import_raw(int card, const uint8_t *src) {
    if (card < 0 || card >= MAX_CARDS || !src) return -1;
    if (cards[card].filepath[0] == '\0') return -1;
    memcpy(cards[card].data, src, MEMCARD_SIZE);
    cards[card].present = 1;
    cards[card].dirty = 1;
    memcard_flush(card);
    return 0;
}

int memcard_rebind_dir(const char *dir) {
    int i;
    if (!dir || !dir[0]) return -1;
    c872c_drain(30000);                                         /* C872: queued images go to the old paths first */
    memcard_ensure_dir(dir);
    for (i = 0; i < MAX_CARDS; i++) {
        if (!cards[i].present && cards[i].filepath[0] == '\0')
            continue;
        snprintf(cards[i].filepath, sizeof(cards[i].filepath),
                 "%s/card%d.mcd", dir, i + 1);
        /* Force a flush of current RAM into the sandbox path when dirty or
         * when establishing the guest mirror for the first time. */
        cards[i].dirty = 1;
        memcard_flush(i);
    }
    return 0;
}

int memcard_rebind_paths(const char *path0, const char *path1) {
    c872c_drain(30000);                                         /* C872: queued images go to the old paths first */
    if (path0 && path0[0]) {
        snprintf(cards[0].filepath, sizeof(cards[0].filepath), "%s", path0);
    }
    if (path1 && path1[0]) {
        snprintf(cards[1].filepath, sizeof(cards[1].filepath), "%s", path1);
    }
    return 0;
}

int memcard_reload_bound(void) {
    int i;
    c872c_drain(30000);                                         /* C872: queued images go to the old paths first */
    for (i = 0; i < MAX_CARDS; i++) {
        FILE *f;
        if (cards[i].filepath[0] == '\0') {
            cards[i].present = 0;
            cards[i].dirty = 0;
            continue;
        }
        f = fopen(cards[i].filepath, "rb");
        if (!f) {
            cards[i].present = 0;
            cards[i].dirty = 0;
            continue;
        }
        if (fread(cards[i].data, 1, MEMCARD_SIZE, f) == MEMCARD_SIZE) {
            cards[i].present = 1;
            cards[i].dirty = 0;
        } else {
            cards[i].present = 0;
            cards[i].dirty = 0;
        }
        fclose(f);
    }
    return 0;
}

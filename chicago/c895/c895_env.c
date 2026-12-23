/* C895: see c895_env.h. Included once, by driver_chicago.c, before its own #define of getenv. */
#include <string.h>
static unsigned long long c895_tid(void) {
#ifdef _WIN32
    unsigned long long t; __asm__ volatile("movq %%gs:0x48, %0" : "=r"(t)); return t;
#else
    return 0;                                            /* other systems: stays off */
#endif
}
int g_c895_env = -1;
static unsigned long long s_c895_tid;                    /* the emulation thread once live */
static struct { char name[44]; const char* val; } s_c895_env[1024];
static void c895_env_live(void) {                        /* every vblank, emulation thread */
    if (g_c895_env < 0) { const char* e = (getenv)("CHI_C895_ENV"); g_c895_env = e && *e == '1'; }
    s_c895_tid = g_c895_env ? c895_tid() : 0;
}
const char* chi_c895_getenv(const char* name) {
    if (!s_c895_tid || s_c895_tid != c895_tid()) return (getenv)(name);
    unsigned h = (unsigned)(((size_t)name >> 2) * 2654435761u) >> 22;
    if (!strcmp(s_c895_env[h].name, name)) return s_c895_env[h].val;
    const char* v = (getenv)(name);
    if (!strcmp(name, "PSX_HOST_SIG")) return v;           /* host_c201.c sets it again at a rematch (session_reboot): _putenv frees the old text */
    size_t l = strlen(name);
    if (l && l < sizeof s_c895_env[h].name) { memcpy(s_c895_env[h].name, name, l + 1u); s_c895_env[h].val = v; }
    return v;
}

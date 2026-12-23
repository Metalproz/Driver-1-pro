/* C895 (Infrastructure #392, 22.12.; CHI_C895_ENV=1, default OFF): the plugins' getenv through a small table.
 * Several switches are asked again on every call (c204_enabled: per car and per draw call; the function-local ones whose 'not set'
 * value is < 0), and Windows' getenv walks the whole environment (~400 variables with a probe's switches): ~5 % of the emulation
 * thread in a Rio chase (stack samples). The table answers from the first level vblank on (the launcher and the env file are done
 * by then; later only PSX_HOST_SIG is set, which is never kept) and only on the emulation thread. Names are compared as text, so built names work too.
 * Off, before the first vblank or on another thread = plain getenv. Include after <stdlib.h>. Host-only (M8: nothing to do). */
#ifndef C895_ENV_H
#define C895_ENV_H
#include <stdlib.h>
const char* chi_c895_getenv(const char* name);
#ifndef C895_ENV_IMPL
#define getenv(n) chi_c895_getenv(n)
#endif
#endif

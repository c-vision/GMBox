/* Keep the standalone native console and the desktop app on one code path. */
#define main gm_console_run
#include "../tools/hvf_view.c"

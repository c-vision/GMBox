/* Exercise the real cleanup and owner task implementations with fake handles. */
#define main hvf_production_main
#include "../tools/hvf_win.c"
#undef main
#include <assert.h>
extern void hvf_mock_setup(void);
extern int hvf_mock_kicks(void);
extern void hvf_mock_check(void);
int main(void)
{
    alarm(5);
    hvf_mock_setup();
    g_vm_created=1; g_vcpu_created=1; g_vcpu=42;
    assert(hvf_worker_start(&g_control_worker,100,control_tick,NULL)==0);
    while(!hvf_mock_kicks())usleep(100);
    g_pcsample=1;
    owner_tasks(); /* register reads must stay on the caller/owner */
    uint32_t magic=0;
    g_ram=&magic;
    g_watchdog_due=1;
    owner_tasks(); /* watchdog register reads also belong to this thread */
    assert(g_watchdog_fired && !g_watchdog_due);
    g_ram=NULL;
    vm_reboot();  /* must defer re-exec until after teardown */
    assert(g_reboot_requested && g_vm_created && g_vcpu_created);
    stop_signal(SIGTERM);
    assert(g_stop_signal==SIGTERM);
    vm_cleanup();
    assert(!g_cleanup_failed && !g_vm_created && !g_vcpu_created);
    int before=hvf_mock_kicks();
    usleep(1000);
    assert(hvf_mock_kicks()==before);
    vm_cleanup(); /* idempotent: no double destroy */
    hvf_mock_check();
    puts("PASS: actual owner tasks, deferred reset, signal and stop/join before vCPU/VM destroy (mocks only)");
    return 0;
}

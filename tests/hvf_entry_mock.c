/* Link substitutes only: actual Hypervisor.framework must NOT be linked. */
#include <Hypervisor/Hypervisor.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static pthread_t owner;
static int alive;
void hvf_mock_unexpected(void) { fputs("UNEXPECTED Hypervisor stub\n",stderr); _exit(99); }
hv_vm_config_t hv_vm_config_create(void)
{
    owner=pthread_self(); fputs("MOCK config\n",stderr);
    const char *s=getenv("GMBOX_MOCK_FAIL");
    return s && !strcmp(s,"config") ? NULL : (hv_vm_config_t)(uintptr_t)1;
}
hv_return_t hv_vm_create(hv_vm_config_t cfg)
{
    (void)cfg;
    if(!pthread_equal(owner,pthread_self()))hvf_mock_unexpected();
    fputs("MOCK create\n",stderr);
    const char *s=getenv("GMBOX_MOCK_FAIL");
    if(s && !strcmp(s,"create"))return HV_ERROR;
    alive=1; return HV_SUCCESS;
}
hv_gic_config_t hv_gic_config_create(void)
{
    if(!alive || !pthread_equal(owner,pthread_self()))hvf_mock_unexpected();
    fputs("MOCK gic setup failure\n",stderr); return (hv_gic_config_t)(uintptr_t)1;
}
hv_return_t hv_vm_destroy(void)
{
    if(!alive || !pthread_equal(owner,pthread_self()))hvf_mock_unexpected();
    alive=0; fputs("MOCK destroy\n",stderr); return HV_SUCCESS;
}

hv_return_t hv_gic_config_set_distributor_base(hv_gic_config_t cfg, hv_ipa_t base)
{
    (void)cfg; (void)base;
    if (!alive || !pthread_equal(owner,pthread_self())) hvf_mock_unexpected();
    return HV_ERROR;
}

static int cpu_live, kicks, destroyed;
void hvf_mock_setup(void)
{
    owner=pthread_self(); alive=1; cpu_live=1;
}
int hvf_mock_kicks(void) { return __atomic_load_n(&kicks,__ATOMIC_ACQUIRE); }
void hvf_mock_check(void)
{
    if(alive || cpu_live || destroyed!=1 || kicks<1)hvf_mock_unexpected();
}
hv_return_t hv_vcpus_exit(hv_vcpu_t *ids,uint32_t count)
{
    if(!alive || !cpu_live || count!=1 || *ids!=42)hvf_mock_unexpected();
    __atomic_add_fetch(&kicks,1,__ATOMIC_RELEASE);
    return HV_SUCCESS;
}
hv_return_t hv_vcpu_destroy(hv_vcpu_t id)
{
    if(!alive || !cpu_live || id!=42 || !pthread_equal(owner,pthread_self()))hvf_mock_unexpected();
    cpu_live=0;destroyed++;fputs("MOCK vcpu destroy\n",stderr);return HV_SUCCESS;
}
hv_return_t hv_vcpu_get_reg(hv_vcpu_t id,hv_reg_t reg,uint64_t *value)
{
    (void)reg;
    if(!cpu_live || id!=42 || !pthread_equal(owner,pthread_self()))hvf_mock_unexpected();
    *value=0;return HV_SUCCESS;
}
hv_return_t hv_vcpu_get_sys_reg(hv_vcpu_t id,hv_sys_reg_t reg,uint64_t *value)
{
    return hv_vcpu_get_reg(id,(hv_reg_t)reg,value);
}

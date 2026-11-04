/* Actual register implementation, linked exclusively to Hypervisor substitutes. */
#define main hvf_production_main
#include "../tools/hvf_win.c"
#undef main
#include <assert.h>
int main(void)
{
    const uint64_t addresses[]={0x40010000ULL,0x140010000ULL,0x23fffc000ULL,0x83fffc000ULL};
    for(unsigned i=0;i<sizeof addresses/sizeof addresses[0];i++){
        uint64_t a=addresses[i];
        nvme_write_i(0x28,(uint32_t)a,4);nvme_write_i(0x2c,a>>32,4);
        nvme_write_i(0x34,a>>32,4);nvme_write_i(0x30,(uint32_t)a,4);
        assert(nvme_asq==a && nvme_acq==a);
        assert(nvme_read_i(0x28,8)==a && nvme_read_i(0x30,8)==a);
        assert(nvme_read_i(0x28,4)==(uint32_t)a && nvme_read_i(0x2c,4)==a>>32);
        assert(nvme_read_i(0x30,4)==(uint32_t)a && nvme_read_i(0x34,4)==a>>32);
    }
    nvme_write_i(0x28,0x234567000ULL,8);nvme_write_i(0x30,0x245678000ULL,8);
    assert(nvme_read_i(0x28,8)==0x234567000ULL && nvme_read_i(0x30,8)==0x245678000ULL);
    nvme_write_i(0x2c,0,4);nvme_write_i(0x34,0,4);
    assert(nvme_asq==0x34567000ULL && nvme_acq==0x45678000ULL);
    puts("PASS: NVMe ASQ/ACQ split DWORD writes in either order, 64-bit access and addresses above 4 GiB");return 0;
}

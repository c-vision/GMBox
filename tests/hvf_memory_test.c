#include "../tools/hvf_memory.h"
#include <assert.h>
#include <stdio.h>
int main(int argc,char **argv)
{
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);uint8_t original[65536],buf[65536],eight[65536];size_t n=fread(original,1,sizeof original,f);fclose(f);assert(n>40);
    memcpy(buf,original,n);assert(hvf_dtb_memory(buf,n,8ULL<<30)==0);memcpy(eight,buf,n);assert(hvf_dtb_memory(buf,n,8ULL<<30)==0 && !memcmp(buf,eight,n));
    assert(hvf_dtb_memory(buf,n,4ULL<<30)==0);assert(memcmp(buf,original,n));
    assert(hvf_dtb_memory(buf,n,32ULL<<30)==0);assert(hvf_dtb_memory(buf,n,8ULL<<30)==0);assert(!memcmp(buf,eight,n));
    for(size_t len=0;len<n;len++){memcpy(buf,original,n);assert(hvf_dtb_memory(buf,len,4ULL<<30)<0);assert(!memcmp(buf,original,n));}
    memcpy(buf,original,n);buf[0]=0;assert(hvf_dtb_memory(buf,n,4ULL<<30)<0);
    memcpy(buf,original,n);memset(buf+8,255,4);assert(hvf_dtb_memory(buf,n,4ULL<<30)<0);
    memcpy(buf,original,n);assert(hvf_dtb_memory(buf,n,3ULL<<30)<0);assert(!memcmp(buf,original,n));
    puts("PASS: DTB RAM 4/8/32 GiB, idempotent patch, all truncations and invalid headers fail closed");return 0;
}

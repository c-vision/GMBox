#ifndef GMBOX_HVF_MEMORY_H
#define GMBOX_HVF_MEMORY_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
static inline uint32_t hvf_be32(const uint8_t *p)
{return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static inline void hvf_store64(uint8_t *p,uint64_t v)
{for(int i=7;i>=0;i--){p[i]=(uint8_t)v;v>>=8;}}
/* Patch only the existing 64-bit root memory range. Validate every token and
 * string before writing; fail closed for layouts this VMM does not support. */
static inline int hvf_dtb_memory(void *data,size_t capacity,uint64_t bytes)
{
    uint8_t *p=data;if(capacity<40 || hvf_be32(p)!=0xd00dfeed)return -1;
    uint32_t total=hvf_be32(p+4),off=hvf_be32(p+8),strings=hvf_be32(p+12),ss=hvf_be32(p+32),sz=hvf_be32(p+36);
    if(total>capacity || total<40 || off>total || sz>total-off || strings>total || ss>total-strings || hvf_be32(p+20)<17)return -1;
    size_t at=off,end=off+sz;int depth=0,memory=0,ac=0,sc=0,finished=0;uint8_t *range=NULL;
    while(at+4<=end){uint32_t token=hvf_be32(p+at);at+=4;
        if(token==1){uint8_t *nul=memchr(p+at,0,end-at);if(!nul)return -1;size_t len=(size_t)(nul-(p+at));depth++;if(depth==2)memory=len>=7 && !memcmp(p+at,"memory@",7);at=(at+len+1+3)&~(size_t)3;}
        else if(token==2){if(depth<=0)return -1;if(depth==2)memory=0;depth--;}
        else if(token==3){if(at+8>end || depth<=0)return -1;uint32_t len=hvf_be32(p+at),name=hvf_be32(p+at+4);at+=8;if(len>end-at || name>=ss || !memchr(p+strings+name,0,ss-name))return -1;const char *key=(const char*)p+strings+name;
            if(depth==1 && !strcmp(key,"#address-cells")){if(len!=4)return -1;ac=hvf_be32(p+at);}
            if(depth==1 && !strcmp(key,"#size-cells")){if(len!=4)return -1;sc=hvf_be32(p+at);}
            if(depth==2 && memory && !strcmp(key,"reg")){if(range || len!=16 || ac!=2 || sc!=2 || hvf_be32(p+at)!=0 || hvf_be32(p+at+4)!=0x40000000)return -1;range=p+at+8;}
            at=(at+len+3)&~(size_t)3;
        }else if(token==4)continue;
        else if(token==9){if(depth)return -1;finished=1;break;}
        else return -1;
        if(at>end)return -1;
    }
    if(!finished || !range || bytes<4096ULL*1048576 || bytes>32768ULL*1048576)return -1;
    hvf_store64(range,bytes);return 0;
}
#endif

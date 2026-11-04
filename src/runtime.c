#define _DARWIN_C_SOURCE
#include "runtime.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static int regular(const char *p,off_t min){struct stat s;return !stat(p,&s)&&S_ISREG(s.st_mode)&&s.st_size>=min;}
int gm_runtime_resolve(const char *self,gm_runtime *r,char *error,size_t n)
{
    memset(r,0,sizeof *r);if(!realpath(self,r->executable)){snprintf(error,n,"Application executable not found.");return -1;}
    char dir[PATH_MAX],contents[PATH_MAX];path_dirname(r->executable,dir,sizeof dir);path_dirname(dir,contents,sizeof contents);
    path_join(r->assets,sizeof r->assets,contents,"Resources/Native");path_join(r->native,sizeof r->native,dir,"hvf_win");
    if(is_directory(r->assets))path_join(r->firmware,sizeof r->firmware,r->assets,"edk2-aarch64-gmbox-pci2-boot-code.fd");
    else {
        char root[PATH_MAX];snprintf(root,sizeof root,"%s",dir);int found=0;
        for(int i=0;i<8;i++){char file[PATH_MAX];path_join(file,sizeof file,root,"tools/hvf_win.c");if(regular(file,1)){found=1;break;}char parent[PATH_MAX];path_dirname(root,parent,sizeof parent);if(!strcmp(parent,root))break;snprintf(root,sizeof root,"%s",parent);}
        if(!found){snprintf(error,n,"Native runtime missing. Reinstall the complete GMBox app.");return -1;}
        path_join(r->assets,sizeof r->assets,root,"tools");path_join(r->native,sizeof r->native,root,"build/hvf_win");path_join(r->firmware,sizeof r->firmware,r->assets,"firmware/edk2-aarch64-gmbox-pci2-boot-code.fd");
    }
    path_join(r->dtb,sizeof r->dtb,r->assets,"qemu-virt-nvme-gic3-flash.dtb");
    if(access(r->native,X_OK)||!regular(r->firmware,64*1024*1024)||!regular(r->dtb,40)){snprintf(error,n,"Native engine or firmware is missing. Reinstall the complete GMBox app.");return -1;}
    const char *files[]={"acpi_tables.bin","acpi_rsdp.bin","acpi_loader.bin"};for(int i=0;i<3;i++){char p[PATH_MAX];path_join(p,sizeof p,r->assets,files[i]);if(!regular(p,1)){snprintf(error,n,"Native firmware data is missing. Reinstall the complete GMBox app.");return -1;}}
    return 0;
}

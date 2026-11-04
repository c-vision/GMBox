#define _DARWIN_C_SOURCE
#include "../src/profile.h"
#include "../src/util.h"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
int main(int argc,char **argv)
{
    assert(argc==2);assert(setenv("HOME",argv[1],1)==0);char root[PATH_MAX],folder[PATH_MAX],disk[PATH_MAX],vars[PATH_MAX],vmx[PATH_MAX];vm_default_root(root,sizeof root);assert(mkdir_p(root,0700)==0);path_join(folder,sizeof folder,root,"Fixture.vmfc");assert(mkdir(folder,0700)==0);path_join(disk,sizeof disk,folder,"disk.raw");assert(write_text_file(disk,"mock disk, never bootable")==0);path_join(vars,sizeof vars,folder,"vars.fd");int fd=open(vars,O_CREAT|O_RDWR,0600);assert(fd>=0 && ftruncate(fd,64*1024*1024)==0);close(fd);
    path_join(vmx,sizeof vmx,folder,"config.vmx");const char *original="displayName = \"Fixture\"\nguestOS = \"arm-windows11-64\"\nmemsize = \"4096\"\nnumvcpus = \"6\"\ncustom.untouched = \"keep me\"\n";assert(write_text_file(vmx,original)==0);
    gm_profile p,loaded;char error[512];assert(gm_profile_load(folder,&p,error,sizeof error)==0);assert(p.vm.cpus==1 && p.vm.memory_mib==8192 && p.vars_readonly && !p.network);p.vm.memory_mib=6144;strcpy(p.vm.name,"Fixture modified");assert(gm_profile_save(&p,error,sizeof error)==0);assert(gm_profile_load(folder,&loaded,error,sizeof error)==0);assert(loaded.vm.memory_mib==6144 && !strcmp(loaded.vm.name,p.vm.name));char *text=read_text_file(vmx);assert(text && !strcmp(text,original));free(text);
    fd=open(disk,O_RDONLY);assert(fd>=0 && flock(fd,LOCK_EX|LOCK_NB)==0);pid_t child=fork();assert(child>=0);if(!child){assert(gm_profile_busy(&p));assert(gm_profile_save(&p,error,sizeof error)<0);_exit(0);}int status;assert(waitpid(child,&status,0)==child && status==0);close(fd);assert(!gm_profile_busy(&p));
    p.vm.cpus=2;assert(gm_profile_save(&p,error,sizeof error)<0);p.vm.cpus=1;p.network=1;assert(gm_profile_validate(&p,error,sizeof error)<0);p.network=0;p.vars_readonly=0;assert(gm_profile_validate(&p,error,sizeof error)<0);p.vars_readonly=1;p.vm.memory_mib=4097;assert(gm_profile_validate(&p,error,sizeof error)<0);
    char settings[PATH_MAX];path_join(settings,sizeof settings,folder,"gmbox.settings.plist");assert(write_text_file(settings,"<plist version=\"1.0\"><dict><key>memoryMiB</key><string>bad</string></dict></plist>")==0);assert(gm_profile_load(folder,&loaded,error,sizeof error)<0);
    puts("PASS: profile round trip, VMX preservation, disk lock exclusion, capability/type validation");return 0;
}

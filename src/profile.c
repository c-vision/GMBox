#define _DARWIN_C_SOURCE
#include "profile.h"
#include "i18n.h"
#include "objc_util.h"
#include "util.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <unistd.h>
static int problem(char *e,size_t n,const char *s){snprintf(e,n,"%s",gm_tr(s));return -1;}
int gm_profile_allowed(const char *folder)
{
    char root[PATH_MAX],a[PATH_MAX],b[PATH_MAX];vm_default_root(root,sizeof root);
    if(!realpath(root,a)||!realpath(folder,b))return 0;
    size_t n=strlen(a);return !strncmp(a,b,n) && b[n]=='/';
}
static void settings_path(const gm_profile *p,char *out,size_t n)
{path_join(out,n,p->vm.bundle,"gmbox.settings.plist");}
int gm_profile_busy(const gm_profile *p)
{
    char *pidtext=read_text_file(p->vm.pidfile);
    if(pidtext){long pid=strtol(pidtext,NULL,10);free(pidtext);if(pid>1 && (kill((pid_t)pid,0)==0 || errno==EPERM))return 1;}
    char lockpath[PATH_MAX];path_join(lockpath,sizeof lockpath,p->vm.bundle,".gmbox.console.lock");
    int console=open(lockpath,O_RDONLY|O_NOFOLLOW);
    if(console>=0){int busy=flock(console,LOCK_EX|LOCK_NB)<0;close(console);if(busy)return 1;}

    int fd=open(p->vm.disk,O_RDONLY|O_NOFOLLOW);if(fd<0)return 1;
    int busy=flock(fd,LOCK_EX|LOCK_NB)<0;close(fd);return busy;
}
int gm_profile_validate(const gm_profile *p,char *e,size_t n)
{
    if(!p->vm.name[0] || strlen(p->vm.name)>100 || strchr(p->vm.name,'\n'))return problem(e,n,"Nome non valido (1–100 caratteri).");
    int win=vm_guest_is_windows(&p->vm);
    if(p->vm.memory_mib<(win?4096:512) || p->vm.memory_mib>32768 || p->vm.memory_mib%256)return problem(e,n,"Memoria: multipli di 256 MiB, fino a 32768 MiB; Windows richiede almeno 4096 MiB.");
    uint64_t physical=0;size_t len=sizeof physical;
    if(sysctlbyname("hw.memsize",&physical,&len,NULL,0)==0 && p->vm.memory_mib*1048576>physical*3/4)return problem(e,n,"Lascia almeno un quarto della RAM al Mac e alle altre applicazioni.");
    if(p->vm.cpus<1 || p->vm.cpus>(win?1:16))return problem(e,n,win?"Il motore Windows attuale supporta una sola vCPU.":"CPU: da 1 a 16.");
    if(p->refresh_ms<16 || p->refresh_ms>1000)return problem(e,n,"Aggiornamento schermo: da 16 a 1000 millisecondi.");
    const char *files[]={p->vm.disk,p->usb_image,p->vm.iso,p->vm.drivers};
    for(unsigned i=0;i<4;i++)if(files[i][0]){struct stat st;if(stat(files[i],&st)||!S_ISREG(st.st_mode))return problem(e,n,"Un'immagine disco/USB/ISO non esiste o non è un file regolare.");}
    if(p->vm.shared_dir[0] && !is_directory(p->vm.shared_dir))return problem(e,n,"La cartella condivisa non esiste.");
    if(win && !p->vars_readonly)return problem(e,n,"La libreria mantiene la NVRAM Windows in sola lettura finché la persistenza non è affidabile.");
    if(win && (p->network || p->vm.iso[0] || p->vm.drivers[0] || p->vm.shared_dir[0]))return problem(e,n,"Rete, lettore ISO e cartelle condivise non sono ancora disponibili nel motore Windows. Usa l'immagine USB per collegare un disco.");
    if(!win && p->usb_image[0])return problem(e,n,"Per Linux collega le immagini tramite i campi ISO.");
    if(win){char vars[PATH_MAX];path_join(vars,sizeof vars,p->vm.bundle,"vars.fd");struct stat st;if(stat(vars,&st)||st.st_size!=64*1024*1024)return problem(e,n,"Windows richiede vars.fd da 64 MiB nella cartella della VM.");}
    return 0;
}
static int number(id d,const char *key,uint64_t *out)
{
    id v=o_msg1(d,"objectForKey:",o_str(key));if(!v)return 0;
    if(!((BOOL(*)(id,SEL,id))objc_msgSend)(v,o_sel("isKindOfClass:"),o_cls("NSNumber")))return -1;
    *out=((unsigned long long(*)(id,SEL))objc_msgSend)(v,o_sel("unsignedLongLongValue"));return 1;
}
static int text(id d,const char *key,char *out,size_t n)
{
    id v=o_msg1(d,"objectForKey:",o_str(key));if(!v)return 0;
    if(!((BOOL(*)(id,SEL,id))objc_msgSend)(v,o_sel("isKindOfClass:"),o_cls("NSString")))return -1;
    const char *s=o_cstr(v);if(strlen(s)>=n)return -1;snprintf(out,n,"%s",s);return 1;
}
int gm_profile_load(const char *folder,gm_profile *p,char *e,size_t n)
{
    memset(p,0,sizeof *p);
    char resolved[PATH_MAX];if(!realpath(folder,resolved))return problem(e,n,"Cartella VM non trovata.");
    char cfg[PATH_MAX];path_join(cfg,sizeof cfg,resolved,"config.vmx");
    if(path_exists(cfg)){if(vm_load(resolved,&p->vm))return problem(e,n,"Configurazione VM non leggibile.");}
    else {vm_config_init(&p->vm);snprintf(p->vm.bundle,sizeof p->vm.bundle,"%s",resolved);snprintf(p->vm.name,sizeof p->vm.name,"%.100s",path_basename(resolved));path_join(p->vm.disk,sizeof p->vm.disk,resolved,"disk.raw");path_join(p->vm.pidfile,sizeof p->vm.pidfile,resolved,"vmfc.pid");}
    if(vm_guest_is_windows(&p->vm)){p->vm.cpus=1;p->vm.memory_mib=8192;p->vm.iso[0]=p->vm.drivers[0]=p->vm.shared_dir[0]=0;}
    p->network=!vm_guest_is_windows(&p->vm) && p->vm.network_enabled;p->usb_readonly=1;p->vars_readonly=1;p->refresh_ms=33;
    char path[PATH_MAX];settings_path(p,path,sizeof path);if(!path_exists(path))return gm_profile_validate(p,e,n);
    void *pool=objc_autoreleasePoolPush();id d=o_msg1(o_cls("NSDictionary"),"dictionaryWithContentsOfFile:",o_str(path));
    if(!d){objc_autoreleasePoolPop(pool);return problem(e,n,"Il file gmbox.settings.plist non è valido.");}
    int bad=0,r;uint64_t value=0;
#define NUM(key,target,max) do{r=number(d,key,&value);if(r<0 || (r>0 && value>(max)))bad=1;else if(r>0)(target)=value;}while(0)
#define TXT(key,target) do{if(text(d,key,target,sizeof(target))<0)bad=1;}while(0)
    NUM("memoryMiB",p->vm.memory_mib,32768);NUM("cpus",p->vm.cpus,16);NUM("refreshMs",p->refresh_ms,1000);
    NUM("network",p->network,1);NUM("usbReadOnly",p->usb_readonly,1);NUM("varsReadOnly",p->vars_readonly,1);NUM("sharedReadOnly",p->vm.shared_readonly,1);
    TXT("name",p->vm.name);TXT("usbImage",p->usb_image);TXT("iso",p->vm.iso);TXT("drivers",p->vm.drivers);TXT("sharedFolder",p->vm.shared_dir);
#undef NUM
#undef TXT
    objc_autoreleasePoolPop(pool);
    if(bad)return problem(e,n,"Tipo o valore non valido nelle impostazioni salvate.");
    return gm_profile_validate(p,e,n);
}
int gm_profile_save(const gm_profile *p,char *e,size_t n)
{
    if(!gm_profile_allowed(p->vm.bundle))return problem(e,n,"Le VM devono risiedere in Documents/Virtual Machines.");
    if(gm_profile_validate(p,e,n))return -1;
    if(gm_profile_busy(p))return problem(e,n,"Spegni la VM prima di modificarne l'hardware.");
    char lockpath[PATH_MAX];path_join(lockpath,sizeof lockpath,p->vm.bundle,".gmbox.console.lock");
    int console=open(lockpath,O_RDWR|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0600);
    if(console<0 || flock(console,LOCK_EX|LOCK_NB)<0){if(console>=0)close(console);return problem(e,n,"Console o editor già in uso.");}
    int disk=open(p->vm.disk,O_RDONLY|O_NOFOLLOW);if(disk<0 || flock(disk,LOCK_EX|LOCK_NB)<0){if(disk>=0)close(disk);close(console);return problem(e,n,"Il disco è in uso.");}

    void *pool=objc_autoreleasePoolPush();id d=o_msg0(o_cls("NSMutableDictionary"),"dictionary");
#define PUT(k,v) o_vmsg2(d,"setObject:forKey:",v,o_str(k))
#define N(k,v) PUT(k,((id(*)(id,SEL,unsigned long long))objc_msgSend)(o_cls("NSNumber"),o_sel("numberWithUnsignedLongLong:"),(unsigned long long)(v)))
    PUT("name",o_str(p->vm.name));PUT("usbImage",o_str(p->usb_image));PUT("iso",o_str(p->vm.iso));PUT("drivers",o_str(p->vm.drivers));PUT("sharedFolder",o_str(p->vm.shared_dir));
    N("memoryMiB",p->vm.memory_mib);N("cpus",p->vm.cpus);N("refreshMs",p->refresh_ms);N("network",p->network);N("usbReadOnly",p->usb_readonly);N("varsReadOnly",p->vars_readonly);N("sharedReadOnly",p->vm.shared_readonly);
#undef N
#undef PUT
    char path[PATH_MAX];settings_path(p,path,sizeof path);
    BOOL ok=((BOOL(*)(id,SEL,id,BOOL))objc_msgSend)(d,o_sel("writeToFile:atomically:"),o_str(path),YES);
    objc_autoreleasePoolPop(pool);close(disk);close(console);return ok?0:problem(e,n,"Impossibile salvare le impostazioni.");
}

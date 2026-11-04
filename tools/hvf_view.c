/* Native AppKit console for hvf_win's atomic framebuffer and USB FIFO.
 * C99 + Objective-C runtime, no Hypervisor API calls in this process.
 * Closing the console requests SIGTERM only for its own VMM child. */
#define _DARWIN_C_SOURCE
#include "../src/objc_util.h"
#include "hvf_pointer.h"
#include <errno.h>
#include <libproc.h>
#include <limits.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile sig_atomic_t stopping;
static void stop_requested(int sig) { (void)sig; stopping = 1; }
static void send_cmd(int fd, const char *cmd)
{
    size_t n = strlen(cmd);
    /* Short nonblocking writes remain atomic; never block the UI on the FIFO. */
    if (write(fd, cmd, n) < 0 && errno != EAGAIN && errno != EINTR)
        perror("USB input");
}
static void keyboard(int fd, id event)
{
    unsigned short code = ((unsigned short(*)(id,SEL))objc_msgSend)(event,o_sel("keyCode"));
    unsigned long flags = o_ulong(event,"modifierFlags");
    const char *name = NULL;
    switch (code) {
    case 36: case 76: name="enter"; break; case 48:name="tab";break;
    case 49:name="space";break; case 51:name="bksp";break;
    case 53:name="esc";break; case 117:name="del";break;
    case 123:name="left";break; case 124:name="right";break;
    case 125:name="down";break; case 126:name="up";break;
    case 115:name="home";break; case 119:name="end";break;
    case 116:name="pgup";break; case 121:name="pgdn";break;
    }
    char cmd[128];
    if (name) {
        snprintf(cmd,sizeof cmd,"key %s%s%s%s%s\n",
                 flags&(1UL<<18)?"ctrl+":"",flags&(1UL<<19)?"alt+":"",
                 flags&(1UL<<20)?"win+":"",flags&(1UL<<17)?"shift+":"",name);
        send_cmd(fd,cmd); return;
    }
    const char *s=o_cstr(o_msg0(event,"characters"));
    if (!s[0]) return;
    if (flags&((1UL<<18)|(1UL<<19)|(1UL<<20))) {
        s=o_cstr(o_msg0(event,"charactersIgnoringModifiers"));
        if (s[0]>=32 && s[0]<127 && !s[1]) {
            snprintf(cmd,sizeof cmd,"key %s%s%s%s%c\n",
                     flags&(1UL<<18)?"ctrl+":"",flags&(1UL<<19)?"alt+":"",
                     flags&(1UL<<20)?"win+":"",flags&(1UL<<17)?"shift+":"",s[0]);
            send_cmd(fd,cmd);
        }
    } else if (s[0]>=32 && s[0]<127 && !s[1]) {
        snprintf(cmd,sizeof cmd,"type %c\n",s[0]); send_cmd(fd,cmd);
    }
}
static int same_process(pid_t pid,const struct proc_bsdinfo *expected)
{
    struct proc_bsdinfo now;
    return proc_pidinfo(pid,PROC_PIDTBSDINFO,0,&now,sizeof now)==sizeof now &&
           now.pbi_start_tvsec==expected->pbi_start_tvsec &&
           now.pbi_start_tvusec==expected->pbi_start_tvusec;
}
static long console_should_terminate(id self,SEL cmd,id application)
{
    (void)self;(void)cmd;(void)application;stopping=1;
    return 0; /* let the owner loop stop/join its VMM before exiting */
}
static int cursor_hidden;
static void host_cursor(int hide)
{
    if(hide==cursor_hidden)return;
    o_vmsg0(o_cls("NSCursor"),hide?"hide":"unhide");
    cursor_hidden=hide;
    if(getenv("GMBOX_CONSOLE_DEBUG"))fprintf(stderr,"cursor=%s\n",hide?"guest-only":"host-visible");
}
static void sync_cursor(id app,id window,id view)
{
    vmfc_size wp=((vmfc_size(*)(id,SEL))objc_msgSend)(window,o_sel("mouseLocationOutsideOfEventStream"));
    vmfc_size pt=((vmfc_size(*)(id,SEL,vmfc_size,id))objc_msgSend)(view,o_sel("convertPoint:fromView:"),wp,NULL);
    vmfc_rect b=((vmfc_rect(*)(id,SEL))objc_msgSend)(view,o_sel("bounds"));
    int inside=pt.w>=b.x && pt.w<b.x+b.w && pt.h>=b.y && pt.h<b.y+b.h;
    host_cursor(hvf_pointer_capture(inside,o_bool(window,"isKeyWindow"),o_bool(app,"isActive")));
}
int main(int argc,char **argv)
{
    int attach=argc==5 && !strcmp(argv[3],"--attach");
    if ((argc!=3 && !attach) || argv[1][0]!='/' || argv[2][0]!='/') {
        fprintf(stderr,"Usage: hvf_view /absolute/hvf_win /absolute/session-directory [--attach existing-vmm-pid]\n");return 2;
    }
    if (!attach && (!getenv("GMBOX_ALLOW_VM_START") || strcmp(getenv("GMBOX_ALLOW_VM_START"),"1"))) {
        fprintf(stderr,"Explicit VM start authorization required\n");return 2;
    }
    char fifo[4096],bmp[4096],log[4096],disk[4096],vars[4096];
    if (strlen(argv[2])>3900) return 2;
    snprintf(fifo,sizeof fifo,"%s/input.fifo",argv[2]);
    snprintf(bmp,sizeof bmp,"%s/screen.bmp",argv[2]);
    snprintf(log,sizeof log,"%s/boot.log",argv[2]);
    snprintf(disk,sizeof disk,"%s/disk.raw",argv[2]);
    snprintf(vars,sizeof vars,"%s/vars.fd",argv[2]);
    int console_lock=-1;
    if(!attach) {
        char lockpath[4096];snprintf(lockpath,sizeof lockpath,"%s/.gmbox.console.lock",argv[2]);
        console_lock=open(lockpath,O_RDWR|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0600);
        if(console_lock<0 || flock(console_lock,LOCK_EX|LOCK_NB)<0){perror("console already active");return 1;}
        struct stat st;
        if(lstat(fifo,&st)==0){if(!S_ISFIFO(st.st_mode)){fprintf(stderr,"Input path is not a FIFO\n");return 1;}if(unlink(fifo))return 1;}
        if(mkfifo(fifo,0600)<0){perror("mkfifo");return 1;}
    }
    int fd=open(fifo,O_RDWR|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);
    int lf=attach?-1:open(log,O_WRONLY|O_CREAT|O_APPEND|O_CLOEXEC|O_NOFOLLOW,0600);
    if(fd<0 || (!attach && lf<0)){perror("open session");return 1;}
    if(!attach){unlink(bmp);dprintf(lf,"\n--- GMBox console start pid=%ld ---\n",(long)getpid());}
    setenv("GMBOX_INPUT",fifo,1);setenv("GMBOX_FB_DUMP",bmp,1);
    if(!getenv("GMBOX_FB_INTERVAL_MS"))setenv("GMBOX_FB_INTERVAL_MS","33",1);setenv("GMBOX_DISK",disk,1);setenv("GMBOX_VARS",vars,1);
    /* Launch before initializing AppKit: fork never inherits its runtime threads. */
    pid_t old_owner=0,child;
    struct proc_bsdinfo identity={0},owner_identity={0};
    if(attach) {
        char *end;long n=strtol(argv[4],&end,10);
        if(*end || n<=1 || n>INT_MAX)return 2;
        child=(pid_t)n;
        char path[PROC_PIDPATHINFO_MAXSIZE],owner_path[PROC_PIDPATHINFO_MAXSIZE];
        if(proc_pidpath(child,path,sizeof path)<=0 || strcmp(path,argv[1]) ||
           proc_pidinfo(child,PROC_PIDTBSDINFO,0,&identity,sizeof identity)!=sizeof identity ||
           identity.pbi_uid!=getuid() || identity.pbi_ppid<=1)return 2;
        old_owner=(pid_t)identity.pbi_ppid;
        if(proc_pidpath(old_owner,owner_path,sizeof owner_path)<=0 || strcmp(owner_path,argv[0]) || proc_pidinfo(old_owner,PROC_PIDTBSDINFO,0,&owner_identity,sizeof owner_identity)!=sizeof owner_identity)return 2;
    } else child=fork();

    if (child<0) { perror("fork");return 1; }
    if (!child) {
        dup2(lf,STDOUT_FILENO);dup2(lf,STDERR_FILENO);
        int nullfd=open("/dev/null",O_RDONLY);if(nullfd>=0)dup2(nullfd,STDIN_FILENO);
        execl(argv[1],argv[1],(char*)NULL);_exit(127);
    }
    if(lf>=0)close(lf);
    signal(SIGINT,stop_requested);signal(SIGTERM,stop_requested);signal(SIGPIPE,SIG_IGN);
    void *pool=objc_autoreleasePoolPush();
    id app=o_msg0(o_cls("NSApplication"),"sharedApplication");
    o_set_long(app,"setActivationPolicy:",0);
    Class delegate_cls=objc_allocateClassPair((Class)o_cls("NSObject"),"GMBoxConsoleDelegate",0);
    class_addMethod(delegate_cls,o_sel("applicationShouldTerminate:"),(IMP)console_should_terminate,"q@:@");
    objc_registerClassPair(delegate_cls);
    id delegate=o_init("GMBoxConsoleDelegate");o_vmsg1(app,"setDelegate:",delegate);

    id window=((id(*)(id,SEL,vmfc_rect,unsigned long,unsigned long,BOOL))objc_msgSend)(
        o_alloc("NSWindow"),o_sel("initWithContentRect:styleMask:backing:defer:"),
        (vmfc_rect){0,0,800,600},7UL,2UL,NO);
    o_set_bool(window,"setReleasedWhenClosed:",NO);
    o_set_bool(window,"setAcceptsMouseMovedEvents:",YES);
    char title[320];snprintf(title,sizeof title,"%s — GMBox HVF · %s",getenv("GMBOX_VM_NAME")?getenv("GMBOX_VM_NAME"):"Windows 11",getenv("GMBOX_LANGUAGE") && !strcmp(getenv("GMBOX_LANGUAGE"),"it")?"chiudi per arrestare la VM":"close to stop the VM");
    o_vmsg1(window,"setTitle:",o_str(title));

    id view=((id(*)(id,SEL,vmfc_rect))objc_msgSend)(o_alloc("NSImageView"),o_sel("initWithFrame:"),(vmfc_rect){0,0,800,600});
    o_set_long(view,"setImageScaling:",1); /* scale axes independently; fixed console size */
    o_vmsg1(window,"setContentView:",view);o_vmsg0(window,"center");
    o_vmsg1(window,"makeKeyAndOrderFront:",NULL);o_vmsg0(app,"finishLaunching");
    o_set_bool(app,"activateIgnoringOtherApps:",YES);
    if(attach) {
        /* Replace only the old UI. SIGKILL intentionally skips its shutdown
         * handler, preserving the exact VMM process and all guest state. */
        if(!same_process(child,&identity) || !same_process(old_owner,&owner_identity) || kill(old_owner,SIGKILL)<0)return 1;
        fprintf(stderr,"console attached to unchanged VMM pid=%d\n",child);
    }
    char pidpath[4096];snprintf(pidpath,sizeof pidpath,"%s/.gmbox.console.pid",argv[2]);
    int pf=open(pidpath,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW|O_CLOEXEC,0600);
    if(pf>=0){dprintf(pf,"%ld\n",(long)getpid());close(pf);}
    time_t last=0;long lastns=0;int status=0;int reaped=0;
    while (!stopping && o_bool(window,"isVisible")) {
        void *p=objc_autoreleasePoolPush();
        sync_cursor(app,window,view);
        if ((!attach && waitpid(child,&status,WNOHANG)==child) || (attach && !same_process(child,&identity))) { reaped=1;objc_autoreleasePoolPop(p);break; }
        struct stat st;
        if (!stat(bmp,&st) && (st.st_mtimespec.tv_sec!=last || st.st_mtimespec.tv_nsec!=lastns)) {
            id data=o_msg1(o_cls("NSData"),"dataWithContentsOfFile:",o_str(bmp));
            id image=o_msg1(o_alloc("NSImage"),"initWithData:",data);
            if(image) {o_vmsg1(view,"setImage:",image);o_vmsg0(image,"release");last=st.st_mtimespec.tv_sec;lastns=st.st_mtimespec.tv_nsec;}
        }
        id until=((id(*)(id,SEL,double))objc_msgSend)(o_cls("NSDate"),o_sel("dateWithTimeIntervalSinceNow:"),0.016);
        id event=((id(*)(id,SEL,unsigned long,id,id,BOOL))objc_msgSend)(app,o_sel("nextEventMatchingMask:untilDate:inMode:dequeue:"),~0UL,until,o_str("kCFRunLoopDefaultMode"),YES);
        if (event) {
            unsigned long type=o_ulong(event,"type");
            if (o_msg0(event,"window")==window && o_bool(window,"isKeyWindow") && type==10) keyboard(fd,event);
            else if (o_msg0(event,"window")==window && type!=10 &&
                     (type==1 || type==2 || type==3 || type==4 || type==5 || type==6 || type==7 || type==22)) {
                vmfc_size wp=((vmfc_size(*)(id,SEL))objc_msgSend)(event,o_sel("locationInWindow"));
                vmfc_size pt=((vmfc_size(*)(id,SEL,vmfc_size,id))objc_msgSend)(view,o_sel("convertPoint:fromView:"),wp,NULL);
                vmfc_rect bounds=((vmfc_rect(*)(id,SEL))objc_msgSend)(view,o_sel("bounds"));
                double x=pt.w-bounds.x, y=pt.h-bounds.y;
                int inside=x>=0 && x<bounds.w && y>=0 && y<bounds.h;
                int release=type==2 || type==4;
                int dragging=type==6 || type==7;
                char cmd[128];
                if ((inside && o_bool(window,"isKeyWindow")) || release || dragging) {
                    uint16_t ax,ay;
                    hvf_pointer_map(x,y,bounds.w,bounds.h,&ax,&ay);
                    int n=snprintf(cmd,sizeof cmd,"point %u %u\n",ax,ay);
                    if(type==22) {
                        double dy=((double(*)(id,SEL))objc_msgSend)(event,o_sel("scrollingDeltaY"));
                        if(dy)snprintf(cmd+n,sizeof cmd-(size_t)n,"wheel %d\n",dy>0?1:-1);
                    } else if(type==1 || type==2 || type==3 || type==4) {
                        snprintf(cmd+n,sizeof cmd-(size_t)n,"%s %c\n",type==1 || type==3?"down":"up",type==3 || type==4?'r':'l');
                    }
                    send_cmd(fd,cmd);
                }
                if (!inside && !release && !dragging)
                    ((void(*)(id,SEL,id))objc_msgSend)(app,o_sel("sendEvent:"),event);

            } else ((void(*)(id,SEL,id))objc_msgSend)(app,o_sel("sendEvent:"),event);
        }
        o_vmsg0(app,"updateWindows");objc_autoreleasePoolPop(p);
    }
    host_cursor(0); /* restore before shutdown waits, on every normal exit */
    if (!reaped && (!attach || same_process(child,&identity))) {
        kill(child,SIGTERM);
        for(int i=0;i<100;i++) {if((!attach && waitpid(child,&status,WNOHANG)==child) || (attach && !same_process(child,&identity))){reaped=1;break;}usleep(100000);}
    }
    fprintf(stderr,"VMM child %d %s, status=%d\n",child,reaped?"stopped":"still stopping; no forced kill",status);
    unlink(pidpath);close(fd);if(reaped)unlink(fifo);if(console_lock>=0)close(console_lock);
    o_vmsg1(window,"orderOut:",NULL); /* window is about to be released by process exit */
    objc_autoreleasePoolPop(pool);
    return reaped?0:1;
}

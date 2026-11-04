#define _DARWIN_C_SOURCE
#include "library.h"
#include "profile.h"
#include "runtime.h"
#include "i18n.h"
#include "objc_util.h"
#include "util.h"
#include "vz.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MAX_VMS 256
struct library_row {char path[PATH_MAX],name[128];int windows;};
static struct library_row rows[MAX_VMS];
static size_t count;
static char library_root[PATH_MAX],executable[PATH_MAX];
static gm_runtime runtime;
static id app,window,controller,table,summary,title,status_label;
static id name_field,memory_field,cpu_field,refresh_field,usb_field,iso_field,drivers_field,share_field;
static id net_check,usb_check,share_check,vars_check,save_button,start_button,stop_button;
static id browse_buttons[4];
static gm_profile selected;
static int have_selected;
static struct {pid_t pid;char bundle[PATH_MAX];} children[MAX_VMS];
static void select_vm(void);
static void update_state(void);
static id language_items[2];
static struct {id object;const char *selector;char *source;} bindings[256];
static size_t binding_count;
static void bind_text(id object,const char *selector,const char *source)
{
    size_t i;for(i=0;i<binding_count;i++)if(bindings[i].object==object && !strcmp(bindings[i].selector,selector))break;
    if(i==binding_count){if(binding_count==256)return;binding_count++;bindings[i].object=object;bindings[i].selector=selector;bindings[i].source=NULL;}
    free(bindings[i].source);bindings[i].source=strdup(source);
    o_vmsg1(object,selector,o_str(gm_tr(source)));
}

static void reload_library(void);
static long index_selected(void){return ((long(*)(id,SEL))objc_msgSend)(table,o_sel("selectedRow"));}
static void message(const char *text)
{ id a=o_init("NSAlert");o_vmsg1(a,"setMessageText:",o_str("GMBox"));o_vmsg1(a,"setInformativeText:",o_str(gm_tr(text)));o_vmsg1(a,"addButtonWithTitle:",o_str("OK"));((long(*)(id,SEL))objc_msgSend)(a,o_sel("runModal"));o_vmsg0(a,"release");}
static int confirm(const char *text,const char *action)
{ id a=o_init("NSAlert");o_vmsg1(a,"setMessageText:",o_str(gm_tr(text)));o_vmsg1(a,"addButtonWithTitle:",o_str(gm_tr(action)));o_vmsg1(a,"addButtonWithTitle:",o_str(gm_tr("Annulla")));long r=((long(*)(id,SEL))objc_msgSend)(a,o_sel("runModal"));o_vmsg0(a,"release");return r==1000;}
static id make_view(vmfc_rect r){return ((id(*)(id,SEL,vmfc_rect))objc_msgSend)(o_alloc("NSView"),o_sel("initWithFrame:"),r);}
static void add(id parent,id child){o_vmsg1(parent,"addSubview:",child);}
static id label(id parent,const char *text,vmfc_rect r)
{
    id f=((id(*)(id,SEL,vmfc_rect))objc_msgSend)(o_alloc("NSTextField"),o_sel("initWithFrame:"),r);
    o_set_bool(f,"setEditable:",NO);o_set_bool(f,"setSelectable:",YES);o_set_bool(f,"setBordered:",NO);o_set_bool(f,"setDrawsBackground:",NO);bind_text(f,"setStringValue:",text);add(parent,f);return f;
}
static id field(id parent,const char *caption,vmfc_rect r)
{
    label(parent,caption,(vmfc_rect){r.x,r.y+30,r.w,22});
    id f=((id(*)(id,SEL,vmfc_rect))objc_msgSend)(o_alloc("NSTextField"),o_sel("initWithFrame:"),r);
    bind_text(f,"setAccessibilityLabel:",caption);add(parent,f);return f;
}
static id button(id parent,const char *text,const char *action,vmfc_rect r)
{
    id b=((id(*)(id,SEL,vmfc_rect))objc_msgSend)(o_alloc("NSButton"),o_sel("initWithFrame:"),r);
    bind_text(b,"setTitle:",text);o_set_ulong(b,"setBezelStyle:",1);o_vmsg1(b,"setTarget:",controller);
    ((void(*)(id,SEL,SEL))objc_msgSend)(b,o_sel("setAction:"),o_sel(action));add(parent,b);return b;
}
static id check(id parent,const char *text,vmfc_rect r)
{
    id b=button(parent,text,"noop:",r);o_set_ulong(b,"setButtonType:",3);return b;
}
static int on(id b){return ((long(*)(id,SEL))objc_msgSend)(b,o_sel("state"))==1;}
static void set_text(id f,const char *s){o_vmsg1(f,"setStringValue:",o_str(s));}
static void set_status(const char *s){set_text(status_label,gm_tr(s));}
static const char *get_text(id f){return o_cstr(o_msg0(f,"stringValue"));}
static id preferences(void){return o_msg0(o_cls("NSUserDefaults"),"standardUserDefaults");}
static int hidden(const char *path)
{
    id a=o_msg1(preferences(),"arrayForKey:",o_str("GMBoxHiddenVMs"));return a && ((BOOL(*)(id,SEL,id))objc_msgSend)(a,o_sel("containsObject:"),o_str(path));
}
static int add_path(const char *path)
{
    char canonical[PATH_MAX];if(!realpath(path,canonical) || !gm_profile_allowed(canonical) || hidden(canonical))return -1;
    for(size_t i=0;i<count;i++)if(!strcmp(rows[i].path,canonical))return 0;
    if(count==MAX_VMS)return -1;
    gm_profile p;char e[512];if(gm_profile_load(canonical,&p,e,sizeof e))return -1;
    snprintf(rows[count].path,sizeof rows[count].path,"%s",canonical);snprintf(rows[count].name,sizeof rows[count].name,"%s",p.vm.name);rows[count].windows=vm_guest_is_windows(&p.vm);count++;return 0;
}
static void scan(const char *folder,unsigned depth)
{
    if(depth>16 || count==MAX_VMS)return;
    char disk[PATH_MAX],cfg[PATH_MAX];path_join(disk,sizeof disk,folder,"disk.raw");path_join(cfg,sizeof cfg,folder,"config.vmx");
    if(path_exists(disk) && (path_exists(cfg) || (path_join(cfg,sizeof cfg,folder,"vars.fd"),path_exists(cfg)))){add_path(folder);return;}
    DIR *d=opendir(folder);if(!d)return;struct dirent *entry;
    while((entry=readdir(d))){if(entry->d_name[0]=='.')continue;char path[PATH_MAX];path_join(path,sizeof path,folder,entry->d_name);struct stat st;if(!lstat(path,&st) && S_ISDIR(st.st_mode) && !S_ISLNK(st.st_mode))scan(path,depth+1);}
    closedir(d);
}
static int compare_rows(const void *a,const void *b){return strcasecmp(((const struct library_row*)a)->name,((const struct library_row*)b)->name);}
static void reload_library(void)
{
    char before[PATH_MAX]="";long idx=index_selected();if(idx>=0 && (size_t)idx<count)snprintf(before,sizeof before,"%s",rows[idx].path);
    count=0;scan(library_root,0);
    id paths=o_msg1(preferences(),"arrayForKey:",o_str("GMBoxRegisteredVMs"));
    for(unsigned long i=0;i<o_ulong(paths,"count");i++)add_path(o_cstr(((id(*)(id,SEL,unsigned long))objc_msgSend)(paths,o_sel("objectAtIndex:"),i)));
    qsort(rows,count,sizeof rows[0],compare_rows);o_vmsg0(table,"reloadData");
    long row=count?0:-1;for(size_t i=0;i<count;i++)if(!strcmp(before,rows[i].path))row=(long)i;
    if(row>=0){id index=((id(*)(id,SEL,unsigned long))objc_msgSend)(o_cls("NSIndexSet"),o_sel("indexSetWithIndex:"),(unsigned long)row);((void(*)(id,SEL,id,BOOL))objc_msgSend)(table,o_sel("selectRowIndexes:byExtendingSelection:"),index,NO);}
    select_vm();
}
static void controls_enabled(int enabled)
{
    id fs[]={name_field,memory_field,cpu_field,refresh_field,usb_field,iso_field,drivers_field,share_field,net_check,usb_check,share_check,vars_check,save_button};
    for(size_t i=0;i<sizeof fs/sizeof fs[0];i++)o_set_bool(fs[i],"setEnabled:",enabled?YES:NO);
    for(int i=0;i<4;i++)o_set_bool(browse_buttons[i],"setEnabled:",enabled?YES:NO);
    if(have_selected && enabled){int w=vm_guest_is_windows(&selected.vm);o_set_bool(cpu_field,"setEnabled:",w?NO:YES);o_set_bool(net_check,"setEnabled:",w?NO:YES);o_set_bool(usb_field,"setEnabled:",w?YES:NO);o_set_bool(usb_check,"setEnabled:",w?YES:NO);o_set_bool(browse_buttons[0],"setEnabled:",w?YES:NO);
        id linux_fields[]={iso_field,drivers_field,share_field,share_check};for(int i=0;i<4;i++)o_set_bool(linux_fields[i],"setEnabled:",w?NO:YES);for(int i=1;i<4;i++)o_set_bool(browse_buttons[i],"setEnabled:",w?NO:YES);o_set_bool(vars_check,"setEnabled:",NO);}
}
static int pending_selected(void)
{
    if(!have_selected)return 0;
    for(size_t i=0;i<MAX_VMS;i++)if(children[i].pid && !strcmp(children[i].bundle,selected.vm.bundle))return 1;
    return 0;
}
static void update_state(void)
{
    int busy=have_selected && (pending_selected() || gm_profile_busy(&selected));
    set_status(have_selected?(busy?"In esecuzione · hardware bloccato fino allo spegnimento":"Spenta · impostazioni modificabili"):"Carica una VM oppure scegli una cartella della libreria.");
    controls_enabled(have_selected && !busy);o_set_bool(start_button,"setEnabled:",have_selected?YES:NO);o_set_bool(stop_button,"setEnabled:",have_selected&&busy?YES:NO);
    bind_text(start_button,"setTitle:",busy?"Mostra console":"Avvia");
}
static void select_vm(void)
{
    long row=index_selected();char error[512];have_selected=row>=0 && (size_t)row<count && !gm_profile_load(rows[row].path,&selected,error,sizeof error);
    if(!have_selected){set_text(title,gm_tr("Le tue macchine virtuali"));set_text(summary,gm_tr("Nessuna VM selezionata. Carica una cartella .vmfc oppure una cartella con disk.raw e vars.fd."));update_state();return;}
    int w=vm_guest_is_windows(&selected.vm);char text[8192],num[64];set_text(title,selected.vm.name);set_text(name_field,selected.vm.name);
    snprintf(num,sizeof num,"%llu",(unsigned long long)selected.vm.memory_mib);set_text(memory_field,num);snprintf(num,sizeof num,"%u",selected.vm.cpus);set_text(cpu_field,num);snprintf(num,sizeof num,"%u",selected.refresh_ms);set_text(refresh_field,num);
    set_text(usb_field,selected.usb_image);set_text(iso_field,selected.vm.iso);set_text(drivers_field,selected.vm.drivers);set_text(share_field,selected.vm.shared_dir);
    o_set_long(net_check,"setState:",selected.network);o_set_long(usb_check,"setState:",selected.usb_readonly);o_set_long(share_check,"setState:",selected.vm.shared_readonly);o_set_long(vars_check,"setState:",selected.vars_readonly);
    snprintf(text,sizeof text,gm_tr("%s\n\nMotore: %s\n\nDisco NVMe: %s\n\nCartella: %s\n\nTastiera e puntatore USB assoluto: attivi\n\n%s"),w?"Windows ARM64":"Linux ARM64",gm_tr(w?"HVF nativo":"Virtualization.framework"),selected.vm.disk,selected.vm.bundle,gm_tr(w?"Rete, lettore ISO, audio e cartelle condivise: non ancora disponibili in HVF. Puoi collegare un'immagine USB. Una sola VM Windows attiva alla volta.":"Rete NAT, immagini ISO e cartella condivisa configurabili. Audio non ancora disponibile."));set_text(summary,text);update_state();
}
static long row_count(id self,SEL cmd,id t){(void)self;(void)cmd;(void)t;return (long)count;}
static id row_value(id self,SEL cmd,id t,id column,long row)
{
    (void)self;(void)cmd;(void)t;if(row<0 || (size_t)row>=count)return o_str("");const char *key=o_cstr(o_msg0(column,"identifier"));
    if(!strcmp(key,"state")){gm_profile p;char e[256];return o_str(gm_tr(gm_profile_load(rows[row].path,&p,e,sizeof e)?"Errore":gm_profile_busy(&p)?"Attiva":"Spenta"));}
    return o_str(rows[row].name);
}
static void changed(id s,SEL c,id n){(void)s;(void)c;(void)n;select_vm();}
static void noop(id s,SEL c,id n){(void)s;(void)c;(void)n;}
static id choose(const char *title_text,int directories)
{
    id p=o_msg0(o_cls("NSOpenPanel"),"openPanel");o_vmsg1(p,"setMessage:",o_str(gm_tr(title_text)));o_vmsg1(p,"setPrompt:",o_str(gm_tr("Scegli")));o_set_bool(p,"setCanChooseDirectories:",directories?YES:NO);o_set_bool(p,"setCanChooseFiles:",directories?NO:YES);o_set_bool(p,"setAllowsMultipleSelection:",NO);o_set_bool(p,"setTreatsFilePackagesAsDirectories:",YES);
    return ((long(*)(id,SEL))objc_msgSend)(p,o_sel("runModal"))==1?o_msg0(o_msg0(p,"URL"),"path"):NULL;
}
static void browse(id s,SEL c,id sender)
{
    (void)s;(void)c;long tag=((long(*)(id,SEL))objc_msgSend)(sender,o_sel("tag"));id p=choose(tag==4?"Scegli la cartella condivisa":"Scegli un'immagine disco o ISO",tag==4);if(!p)return;
    id fields[]={usb_field,iso_field,drivers_field,share_field};if(tag>=1 && tag<=4)o_vmsg1(fields[tag-1],"setStringValue:",p);
}
static void save(id s,SEL c,id sender)
{
    (void)s;(void)c;(void)sender;if(!have_selected)return;if(pending_selected()){message("Spegni la VM prima di modificarne l'hardware.");return;}gm_profile p=selected;char e[512];uint32_t memory,cpus,refresh;
    if(parse_u32(get_text(memory_field),&memory) || parse_u32(get_text(cpu_field),&cpus) || parse_u32(get_text(refresh_field),&refresh)){message("Memoria, CPU e intervallo schermo devono essere numeri interi.");return;}
    p.vm.memory_mib=memory;p.vm.cpus=cpus;p.refresh_ms=refresh;snprintf(p.vm.name,sizeof p.vm.name,"%s",get_text(name_field));snprintf(p.usb_image,sizeof p.usb_image,"%s",get_text(usb_field));snprintf(p.vm.iso,sizeof p.vm.iso,"%s",get_text(iso_field));snprintf(p.vm.drivers,sizeof p.vm.drivers,"%s",get_text(drivers_field));snprintf(p.vm.shared_dir,sizeof p.vm.shared_dir,"%s",get_text(share_field));p.network=on(net_check);p.usb_readonly=on(usb_check);p.vm.shared_readonly=on(share_check);p.vars_readonly=on(vars_check);
    if(gm_profile_save(&p,e,sizeof e)){message(e);return;}selected=p;reload_library();set_status("Impostazioni salvate. Saranno applicate al prossimo avvio.");
}
static void show_console(int windows)
{
    char pidpath[PATH_MAX];path_join(pidpath,sizeof pidpath,selected.vm.bundle,".gmbox.console.pid");
    char *text=read_text_file(pidpath);
    if(text){long pid=strtol(text,NULL,10);free(text);if(pid>1){id a=((id(*)(id,SEL,int))objc_msgSend)(o_cls("NSRunningApplication"),o_sel("runningApplicationWithProcessIdentifier:"),(int)pid);if(a){((BOOL(*)(id,SEL,unsigned long))objc_msgSend)(a,o_sel("activateWithOptions:"),2UL);return;}}}

    id apps=o_msg1(o_cls("NSRunningApplication"),"runningApplicationsWithBundleIdentifier:",o_str(windows?"com.gmbox.hvfconsole":"com.gmbox.vmfc"));
    for(unsigned long i=0;i<o_ulong(apps,"count");i++){id a=((id(*)(id,SEL,unsigned long))objc_msgSend)(apps,o_sel("objectAtIndex:"),i);((BOOL(*)(id,SEL,unsigned long))objc_msgSend)(a,o_sel("activateWithOptions:"),2UL);}
}
static void start(id s,SEL c,id sender)
{
    (void)s;(void)c;(void)sender;if(!have_selected)return;int w=vm_guest_is_windows(&selected.vm);if(pending_selected() || gm_profile_busy(&selected)){show_console(w);return;}
    char e[512];if(gm_profile_validate(&selected,e,sizeof e)){message(e);return;}
    if(!confirm("Avviare la VM con le impostazioni salvate?","Avvia"))return;
    const char *native=runtime.native;
    char mem[80],cpus[64],refresh[64],usb[PATH_MAX+32],home[PATH_MAX+8];
    snprintf(mem,sizeof mem,"GMBOX_MEMORY_MIB=%llu",(unsigned long long)selected.vm.memory_mib);snprintf(cpus,sizeof cpus,"GMBOX_CPUS=%u",selected.vm.cpus);snprintf(refresh,sizeof refresh,"GMBOX_FB_INTERVAL_MS=%u",selected.refresh_ms);snprintf(usb,sizeof usb,"GMBOX_USB_DISK=%s",selected.usb_image);snprintf(home,sizeof home,"HOME=%s",getenv("HOME")?getenv("HOME"):"");
    char vmname[180];snprintf(vmname,sizeof vmname,"GMBOX_VM_NAME=%s",selected.vm.name);
    char lang[32];snprintf(lang,sizeof lang,"GMBOX_LANGUAGE=%s",gm_language());
        char assets[PATH_MAX+32],firmware[PATH_MAX+32],dtb[PATH_MAX+32];
    snprintf(assets,sizeof assets,"GMBOX_ASSET_DIR=%s",runtime.assets);snprintf(firmware,sizeof firmware,"GMBOX_FW=%s",runtime.firmware);snprintf(dtb,sizeof dtb,"GMBOX_DTB=%s",runtime.dtb);
    char *env[20];int ei=0;env[ei++]=assets;env[ei++]=firmware;env[ei++]=dtb;
env[ei++]=lang;env[ei++]="PATH=/usr/bin:/bin";env[ei++]=home;env[ei++]="GMBOX_ALLOW_VM_START=1";env[ei++]=mem;env[ei++]=cpus;env[ei++]=refresh;env[ei++]=vmname;
    if(selected.usb_image[0])env[ei++]=usb;
    if(selected.usb_readonly)env[ei++]="GMBOX_USB_RO=1";
    if(selected.vars_readonly)env[ei++]="GMBOX_VARS_RO=1";
    env[ei]=NULL;
    char *hvf_args[]={executable,"console",(char*)native,selected.vm.bundle,NULL};
    char *vz_args[]={executable,"run-bundle",selected.vm.bundle,NULL};pid_t pid;
    int rc=posix_spawn(&pid,executable,NULL,NULL,w?hvf_args:vz_args,env);
    if(rc){snprintf(e,sizeof e,gm_tr("Avvio fallito: %s"),strerror(rc));message(e);return;}
    for(size_t i=0;i<MAX_VMS;i++)if(!children[i].pid){children[i].pid=pid;snprintf(children[i].bundle,sizeof children[i].bundle,"%s",selected.vm.bundle);break;}
    set_status("Avvio richiesto. Le modifiche hardware richiedono lo spegnimento.");
}
static void stop_vm(id s,SEL c,id sender)
{
    (void)s;(void)c;(void)sender;if(!have_selected || !gm_profile_busy(&selected))return;
    if(!confirm("Richiedere lo spegnimento? Salva prima il lavoro nella VM.","Spegni"))return;
    if(vm_guest_is_windows(&selected.vm)){
        show_console(1);
        message("Per uno spegnimento sicuro usa Start → Arresta il sistema nella console Windows. La libreria non invia comandi di testo a una schermata che potrebbe essere bloccata.");
        }else {
        for(size_t i=0;i<MAX_VMS;i++)if(children[i].pid && !strcmp(children[i].bundle,selected.vm.bundle)) {
            int status;
            if(waitpid(children[i].pid,&status,WNOHANG)==0)kill(children[i].pid,SIGTERM);
            else children[i].pid=0;
            return;
        }
        show_console(0);message("Spegni la VM dalla sua console: questa sessione non è stata avviata da questa libreria.");
    }

}
static void reveal(id s,SEL c,id sender)
{(void)s;(void)c;(void)sender;if(have_selected)o_vmsg1(o_msg0(o_cls("NSWorkspace"),"sharedWorkspace"),"activateFileViewerSelectingURLs:",o_array((id[]){o_url(selected.vm.bundle)},1));}
static void open_vm(id s,SEL c,id sender)
{
    (void)s;(void)c;(void)sender;id path=choose("Carica una VM esistente in Documents/Virtual Machines",1);if(!path)return;const char *p=o_cstr(path);gm_profile profile;char e[512];
    if(!gm_profile_allowed(p)){message("Scegli una VM dentro Documents/Virtual Machines.");return;}
    if(gm_profile_load(p,&profile,e,sizeof e)){message(e);return;}
    id old=o_msg1(preferences(),"arrayForKey:",o_str("GMBoxRegisteredVMs"));id list=old?o_msg0(old,"mutableCopy"):o_init("NSMutableArray");if(!((BOOL(*)(id,SEL,id))objc_msgSend)(list,o_sel("containsObject:"),path))o_vmsg1(list,"addObject:",path);o_vmsg2(preferences(),"setObject:forKey:",list,o_str("GMBoxRegisteredVMs"));o_vmsg0(list,"release");reload_library();
    for(size_t i=0;i<count;i++)if(!strcmp(rows[i].path,p)){id index=((id(*)(id,SEL,unsigned long))objc_msgSend)(o_cls("NSIndexSet"),o_sel("indexSetWithIndex:"),(unsigned long)i);((void(*)(id,SEL,id,BOOL))objc_msgSend)(table,o_sel("selectRowIndexes:byExtendingSelection:"),index,NO);break;}select_vm();
}
static void root_folder(id s,SEL c,id sender)
{(void)s;(void)c;(void)sender;id path=choose("Scegli una cartella dentro Documents/Virtual Machines",1);if(!path)return;char root[PATH_MAX],canonical[PATH_MAX];vm_default_root(root,sizeof root);if(!realpath(o_cstr(path),canonical) || (!gm_profile_allowed(canonical) && strcmp(canonical,root))){message("La libreria deve stare in Documents/Virtual Machines.");return;}snprintf(library_root,sizeof library_root,"%s",canonical);reload_library();}
static void refresh(id s,SEL c,id sender){(void)s;(void)c;(void)sender;reload_library();}
static void quit(id s,SEL c,id sender){(void)s;(void)c;(void)sender;o_vmsg0(window,"close");}
static void language_changed(id self,SEL cmd,id sender)
{
    (void)self;(void)cmd;long tag=((long(*)(id,SEL))objc_msgSend)(sender,o_sel("tag"));
    id fields[]={name_field,memory_field,cpu_field,refresh_field,usb_field,iso_field,drivers_field,share_field};id values[8];
    for(int i=0;i<8;i++)values[i]=o_msg0(o_msg0(fields[i],"stringValue"),"copy");
    int checks[]={on(net_check),on(usb_check),on(share_check),on(vars_check)};
    gm_language_set(tag?"it":"en",1);
    for(size_t i=0;i<binding_count;i++)o_vmsg1(bindings[i].object,bindings[i].selector,o_str(gm_tr(bindings[i].source)));
    o_vmsg0(table,"reloadData");select_vm();
    for(int i=0;i<8;i++){o_vmsg1(fields[i],"setStringValue:",values[i]);o_vmsg0(values[i],"release");}
    id buttons[]={net_check,usb_check,share_check,vars_check};for(int i=0;i<4;i++)o_set_long(buttons[i],"setState:",checks[i]);
    o_set_long(language_items[0],"setState:",tag?0:1);o_set_long(language_items[1],"setState:",tag?1:0);
    update_state();
}
static void menu_item(id menu,const char *title_text,const char *selector,const char *key)
{ id item=((id(*)(id,SEL,id,SEL,id))objc_msgSend)(o_alloc("NSMenuItem"),o_sel("initWithTitle:action:keyEquivalent:"),o_str(gm_tr(title_text)),o_sel(selector),o_str(key));bind_text(item,"setTitle:",title_text);o_vmsg1(item,"setTarget:",controller);o_vmsg1(menu,"addItem:",item);}
static id tab(id tabs,const char *text)
{ id item=o_msg1(o_alloc("NSTabViewItem"),"initWithIdentifier:",o_str(text));bind_text(item,"setLabel:",text);id view=make_view((vmfc_rect){0,0,710,450});o_vmsg1(item,"setView:",view);o_vmsg1(tabs,"addTabViewItem:",item);return view;}
int gm_library_run(const char *root,const char *self)
{
    signal(SIGPIPE,SIG_IGN);snprintf(library_root,sizeof library_root,"%s",root);if(!realpath(self,executable))return 1;
    char runtime_error[512];if(gm_runtime_resolve(executable,&runtime,runtime_error,sizeof runtime_error)){fprintf(stderr,"GMBox: %s\n",runtime_error);return 1;}
    void *pool=objc_autoreleasePoolPush();gm_language_load();app=o_msg0(o_cls("NSApplication"),"sharedApplication");o_set_long(app,"setActivationPolicy:",0);
    Class cls=objc_allocateClassPair((Class)o_cls("NSObject"),"GMBoxLibraryController",0);
#define METHOD(sel,fn,types) class_addMethod(cls,o_sel(sel),(IMP)fn,types)
    METHOD("numberOfRowsInTableView:",row_count,"q@:@");METHOD("tableView:objectValueForTableColumn:row:",row_value,"@@:@@q");METHOD("tableViewSelectionDidChange:",changed,"v@:@");
    METHOD("language:",language_changed,"v@:@");METHOD("noop:",noop,"v@:@");METHOD("browse:",browse,"v@:@");METHOD("save:",save,"v@:@");METHOD("start:",start,"v@:@");METHOD("stopVM:",stop_vm,"v@:@");METHOD("reveal:",reveal,"v@:@");METHOD("openVM:",open_vm,"v@:@");METHOD("rootFolder:",root_folder,"v@:@");METHOD("refresh:",refresh,"v@:@");METHOD("quit:",quit,"v@:@");
#undef METHOD
    objc_registerClassPair(cls);controller=o_init("GMBoxLibraryController");
    window=((id(*)(id,SEL,vmfc_rect,unsigned long,unsigned long,BOOL))objc_msgSend)(o_alloc("NSWindow"),o_sel("initWithContentRect:styleMask:backing:defer:"),(vmfc_rect){0,0,1120,760},7UL,2UL,NO);o_set_bool(window,"setReleasedWhenClosed:",NO);bind_text(window,"setTitle:","GMBox — Libreria macchine virtuali");
    id content=make_view((vmfc_rect){0,0,1120,760});o_vmsg1(window,"setContentView:",content);
    id heading=label(content,"Libreria",(vmfc_rect){20,695,300,40});o_vmsg1(heading,"setFont:",((id(*)(id,SEL,double))objc_msgSend)(o_cls("NSFont"),o_sel("boldSystemFontOfSize:"),24.0));
    button(content,"Carica VM…","openVM:",(vmfc_rect){18,653,145,32});button(content,"Aggiorna","refresh:",(vmfc_rect){170,653,145,32});
    id scroll=((id(*)(id,SEL,vmfc_rect))objc_msgSend)(o_alloc("NSScrollView"),o_sel("initWithFrame:"),(vmfc_rect){20,90,300,550});o_set_bool(scroll,"setHasVerticalScroller:",YES);
    table=((id(*)(id,SEL,vmfc_rect))objc_msgSend)(o_alloc("NSTableView"),o_sel("initWithFrame:"),(vmfc_rect){0,0,300,550});
    const char *ids[]={"name","state"},*names[]={"Macchina virtuale","Stato"};for(int i=0;i<2;i++){id col=o_msg1(o_alloc("NSTableColumn"),"initWithIdentifier:",o_str(ids[i]));bind_text(o_msg0(col,"headerCell"),"setStringValue:",names[i]);((void(*)(id,SEL,double))objc_msgSend)(col,o_sel("setWidth:"),i?65.0:215.0);o_vmsg1(table,"addTableColumn:",col);}
    o_vmsg1(table,"setDataSource:",controller);o_vmsg1(table,"setDelegate:",controller);o_vmsg1(scroll,"setDocumentView:",table);add(content,scroll);
    title=label(content,"Le tue macchine virtuali",(vmfc_rect){350,695,740,40});o_vmsg1(title,"setFont:",((id(*)(id,SEL,double))objc_msgSend)(o_cls("NSFont"),o_sel("boldSystemFontOfSize:"),23.0));
    id tabs=((id(*)(id,SEL,vmfc_rect))objc_msgSend)(o_alloc("NSTabView"),o_sel("initWithFrame:"),(vmfc_rect){345,130,750,540});add(content,tabs);
    id overview=tab(tabs,"Panoramica");summary=label(overview,"",(vmfc_rect){24,25,670,405});
    id resources=tab(tabs,"Risorse");name_field=field(resources,"Nome visualizzato",(vmfc_rect){24,368,660,28});memory_field=field(resources,"Memoria (MiB)",(vmfc_rect){24,278,210,28});cpu_field=field(resources,"Processori virtuali",(vmfc_rect){300,278,210,28});refresh_field=field(resources,"Intervallo schermo (ms; 33 ≈ 30 fps)",(vmfc_rect){24,188,420,28});
    label(resources,"Windows: una vCPU. Memoria 4–32 GB; valori diversi da 8 GB ancora da verificare con il guest. Linux: CPU e RAM configurabili. Le risorse si modificano a VM spenta.",(vmfc_rect){24,55,660,94});
    id devices=tab(tabs,"Periferiche");net_check=check(devices,"Rete NAT",(vmfc_rect){20,408,300,24});
    const char *captions[]={"Immagine USB (Windows)","Immagine ISO (Linux)","ISO driver (Linux)","Cartella condivisa (Linux)"};id fields[4];double ys[]={330,242,154,66};for(int i=0;i<4;i++){fields[i]=field(devices,captions[i],(vmfc_rect){24,ys[i],550,26});browse_buttons[i]=button(devices,"Scegli…","browse:",(vmfc_rect){582,ys[i]-2,100,30});o_set_long(browse_buttons[i],"setTag:",i+1);}
    usb_field=fields[0];iso_field=fields[1];drivers_field=fields[2];share_field=fields[3];usb_check=check(devices,"USB in sola lettura",(vmfc_rect){24,298,400,22});share_check=check(devices,"Cartella condivisa in sola lettura",(vmfc_rect){24,34,500,22});
    id firmware=tab(tabs,"Firmware");label(firmware,"Avvio UEFI · disco NVMe · tastiera e puntatore USB\n\nWindows usa vars.fd e il firmware nativo del progetto. La persistenza NVRAM resta disabilitata nella libreria, in attesa della correzione del problema di riavvio del firmware.\n\nAudio, accelerazione 3D e snapshot non sono ancora implementati.",(vmfc_rect){24,115,660,290});vars_check=check(firmware,"NVRAM in sola lettura (Windows)",(vmfc_rect){24,68,600,26});
    start_button=button(content,"Avvia","start:",(vmfc_rect){350,80,140,34});stop_button=button(content,"Spegni","stopVM:",(vmfc_rect){500,80,140,34});button(content,"Mostra nel Finder","reveal:",(vmfc_rect){650,80,190,34});save_button=button(content,"Salva impostazioni","save:",(vmfc_rect){850,80,245,34});status_label=label(content,"",(vmfc_rect){350,25,740,42});
    id menu=o_init("NSMenu");o_vmsg1(app,"setMainMenu:",menu);const char *top[]={"GMBox","File","Macchina virtuale"};id sub[3];for(int i=0;i<3;i++){id item=o_init("NSMenuItem");bind_text(item,"setTitle:",top[i]);sub[i]=o_init("NSMenu");o_vmsg1(item,"setSubmenu:",sub[i]);o_vmsg1(menu,"addItem:",item);}
    menu_item(sub[0],"Chiudi libreria","quit:","q");menu_item(sub[1],"Carica macchina virtuale…","openVM:","o");menu_item(sub[1],"Scegli cartella della libreria…","rootFolder:","");menu_item(sub[1],"Aggiorna libreria","refresh:","r");menu_item(sub[2],"Avvia / mostra console","start:","");menu_item(sub[2],"Spegni…","stopVM:","");menu_item(sub[2],"Salva impostazioni","save:","s");menu_item(sub[2],"Mostra nel Finder","reveal:","");
    id language_top=o_init("NSMenuItem"),language_menu=o_init("NSMenu");bind_text(language_top,"setTitle:","Lingua");o_vmsg1(language_top,"setSubmenu:",language_menu);o_vmsg1(menu,"addItem:",language_top);
    for(int i=0;i<2;i++){language_items[i]=o_init("NSMenuItem");o_vmsg1(language_items[i],"setTitle:",o_str(i?"Italiano":"English"));o_vmsg1(language_items[i],"setTarget:",controller);((void(*)(id,SEL,SEL))objc_msgSend)(language_items[i],o_sel("setAction:"),o_sel("language:"));o_set_long(language_items[i],"setTag:",i);o_set_long(language_items[i],"setState:",(!strcmp(gm_language(),"it"))==i);o_vmsg1(language_menu,"addItem:",language_items[i]);}
    reload_library();o_vmsg0(window,"center");o_vmsg1(window,"makeKeyAndOrderFront:",NULL);o_vmsg0(app,"finishLaunching");o_set_bool(app,"activateIgnoringOtherApps:",YES);
    time_t previous=0;while(o_bool(window,"isVisible")){void *p=objc_autoreleasePoolPush();time_t now=time(NULL);if(now!=previous){previous=now;update_state();o_vmsg0(table,"reloadData");for(size_t i=0;i<MAX_VMS;i++)if(children[i].pid){int status;if(waitpid(children[i].pid,&status,WNOHANG)==children[i].pid){children[i].pid=0;if(status)message("La VM non è partita oppure è terminata con un errore. Controlla i log nella sua cartella.");}}}
        id until=((id(*)(id,SEL,double))objc_msgSend)(o_cls("NSDate"),o_sel("dateWithTimeIntervalSinceNow:"),0.1);id event=((id(*)(id,SEL,unsigned long,id,id,BOOL))objc_msgSend)(app,o_sel("nextEventMatchingMask:untilDate:inMode:dequeue:"),~0UL,until,o_str("kCFRunLoopDefaultMode"),YES);if(event)o_vmsg1(app,"sendEvent:",event);o_vmsg0(app,"updateWindows");objc_autoreleasePoolPop(p);}
    objc_autoreleasePoolPop(pool);return 0;
}
int gm_run_bundle(const char *folder)
{
    gm_language_load();
    gm_profile p;char error[512];if(gm_profile_load(folder,&p,error,sizeof error) || gm_profile_validate(&p,error,sizeof error)){fprintf(stderr,"GMBox: %s\n",error);return 1;}
    if(vm_guest_is_windows(&p.vm)){fprintf(stderr,"Usa la console HVF per Windows\n");return 1;}
    int fd=open(p.vm.disk,O_RDONLY|O_NOFOLLOW);if(fd<0 || flock(fd,LOCK_EX|LOCK_NB)<0){if(fd>=0)close(fd);return 1;}
    p.vm.network_enabled=p.network;int rc=vz_run(&p.vm,0,0);close(fd);return rc;
}

#include "i18n.h"
#include "objc_util.h"
#include <stdlib.h>
#include <string.h>
static int italian;
static const struct {const char *it,*en;} strings[] = {
    {"Informazioni su GMBox","About GMBox"},
    {"Esci da GMBox","Quit GMBox"},
    {"Pausa","Pause"},
    {"Riprendi","Resume"},
    {"Spegni (chiedi al guest)","Request Shutdown"},
    {"Spegni forzatamente","Force Stop"},
    {"Scegli immagine ISO...","Choose ISO Image…"},
    {"Finestra","Window"},
    {"Schermo intero","Full Screen"},
    {"Riduci a icona","Minimize"},
    {"VM arrestata - GMBox","VM stopped — GMBox"},
    {"Macchina virtuale arrestata","Virtual machine stopped"},
    {"Errore della macchina virtuale","Virtual machine error"},
    {"Avvio non riuscito","Could not start the VM"},
    {"VM in esecuzione","VM is running"},
    {"Immagine ISO impostata","ISO image selected"},
    {"Impossibile avviare la macchina virtuale","Could not start the virtual machine"},
    {"Spegni la macchina virtuale prima di cambiare l'immagine ISO.","Shut down the VM before changing its ISO image."},
    {"Riavvia la macchina virtuale per avviare l'installer.","Restart the VM to launch the installer."},
    {"Nessun sistema operativo avviabile. Scegli un'immagine ISO dal menu Macchina virtuale, poi avvia di nuovo la VM.","No bootable operating system was found. Choose an ISO image from the Virtual Machine menu and start the VM again."},
    {"Spegni la VM dalla sua console: questa sessione non è stata avviata da questa libreria.","Shut down the VM from its console: this session was not started by this library."},

    {"Libreria","Library"},
    {"Carica VM…","Load VM…"},
    {"Aggiorna","Refresh"},
    {"Macchina virtuale","Virtual Machine"},
    {"Stato","State"},
    {"Panoramica","Overview"},
    {"Risorse","Resources"},
    {"Periferiche","Devices"},
    {"Nome visualizzato","Display name"},
    {"Memoria (MiB)","Memory (MiB)"},
    {"Processori virtuali","Virtual processors"},
    {"Intervallo schermo (ms; 33 ≈ 30 fps)","Display refresh interval (ms; 33 ≈ 30 fps)"},
    {"Windows: una vCPU. Memoria 4–32 GB; valori diversi da 8 GB ancora da verificare con il guest. Linux: CPU e RAM configurabili. Le risorse si modificano a VM spenta.","Windows: one vCPU. Memory: 4–32 GB; configurable memory still requires guest boot validation. Linux: configurable CPU and RAM. Shut down the VM before changing hardware."},
    {"Rete NAT","NAT network"},
    {"Immagine USB (Windows)","USB image (Windows)"},
    {"Immagine ISO (Linux)","ISO image (Linux)"},
    {"ISO driver (Linux)","Driver ISO (Linux)"},
    {"Cartella condivisa (Linux)","Shared folder (Linux)"},
    {"Scegli…","Choose…"},
    {"USB in sola lettura","Read-only USB image"},
    {"Cartella condivisa in sola lettura","Read-only shared folder"},
    {"NVRAM in sola lettura (Windows)","Read-only NVRAM (Windows)"},
    {"Avvio UEFI · disco NVMe · tastiera e puntatore USB\n\nWindows usa vars.fd e il firmware nativo del progetto. La persistenza NVRAM resta disabilitata nella libreria, in attesa della correzione del problema di riavvio del firmware.\n\nAudio, accelerazione 3D e snapshot non sono ancora implementati.","UEFI boot · NVMe storage · USB keyboard and absolute pointer\n\nWindows uses vars.fd and the project's native firmware. NVRAM persistence is disabled in the library until its firmware restart issue is resolved.\n\nAudio, 3D acceleration and snapshots are not implemented yet."},
    {"Avvia","Start"},
    {"Spegni","Shut Down"},
    {"Mostra nel Finder","Show in Finder"},
    {"Salva impostazioni","Save Settings"},
    {"Chiudi libreria","Close Library"},
    {"Carica macchina virtuale…","Load Virtual Machine…"},
    {"Scegli cartella della libreria…","Choose Library Folder…"},
    {"Aggiorna libreria","Refresh Library"},
    {"Avvia / mostra console","Start / Show Console"},
    {"Spegni…","Shut Down…"},
    {"Lingua","Language"},
    {"GMBox — Libreria macchine virtuali","GMBox — Virtual Machine Library"},
    {"Le tue macchine virtuali","Your virtual machines"},
    {"Annulla","Cancel"},
    {"Scegli","Choose"},
    {"In esecuzione · hardware bloccato fino allo spegnimento","Running · shut down to edit hardware"},
    {"Spenta · impostazioni modificabili","Stopped · settings can be edited"},
    {"Carica una VM oppure scegli una cartella della libreria.","Load a VM or choose a library folder."},
    {"Mostra console","Show Console"},
    {"Nessuna VM selezionata. Carica una cartella .vmfc oppure una cartella con disk.raw e vars.fd.","No VM selected. Load a .vmfc folder or a folder containing disk.raw and vars.fd."},
    {"%s\n\nMotore: %s\n\nDisco NVMe: %s\n\nCartella: %s\n\nTastiera e puntatore USB assoluto: attivi\n\n%s","%s\n\nEngine: %s\n\nNVMe disk: %s\n\nFolder: %s\n\nUSB keyboard and absolute pointer: enabled\n\n%s"},
    {"HVF nativo","Native HVF"},
    {"Rete, lettore ISO, audio e cartelle condivise: non ancora disponibili in HVF. Puoi collegare un'immagine USB. Una sola VM Windows attiva alla volta.","Networking, optical drives, audio and shared folders are not yet available in HVF. You can attach a USB image. Only one Windows VM can run at a time."},
    {"Rete NAT, immagini ISO e cartella condivisa configurabili. Audio non ancora disponibile.","Configurable NAT networking, ISO images and shared folder. Audio is not available yet."},
    {"Errore","Error"},
    {"Attiva","Running"},
    {"Spenta","Stopped"},
    {"Scegli la cartella condivisa","Choose a shared folder"},
    {"Scegli un'immagine disco o ISO","Choose a disk or ISO image"},
    {"Memoria, CPU e intervallo schermo devono essere numeri interi.","Memory, CPU count and refresh interval must be whole numbers."},
    {"Impostazioni salvate. Saranno applicate al prossimo avvio.","Settings saved. They will apply at the next start."},
    {"Avviare la VM con le impostazioni salvate?","Start the VM with the saved settings?"},
    {"Avvio fallito: %s","Could not start the VM: %s"},
    {"Avvio richiesto. Le modifiche hardware richiedono lo spegnimento.","Start requested. Hardware changes require a shutdown."},
    {"Richiedere lo spegnimento? Salva prima il lavoro nella VM.","Request a shutdown? Save your work in the VM first."},
    {"Per uno spegnimento sicuro usa Start → Arresta il sistema nella console Windows. La libreria non invia comandi di testo a una schermata che potrebbe essere bloccata.","For a safe shutdown, use Start → Shut down in the Windows console. The library does not type commands into a screen that might be locked."},
    {"Carica una VM esistente in Documents/Virtual Machines","Load an existing VM from Documents/Virtual Machines"},
    {"Scegli una VM dentro Documents/Virtual Machines.","Choose a VM inside Documents/Virtual Machines."},
    {"Scegli una cartella dentro Documents/Virtual Machines","Choose a folder inside Documents/Virtual Machines"},
    {"La libreria deve stare in Documents/Virtual Machines.","The library must be inside Documents/Virtual Machines."},
    {"La VM non è partita oppure è terminata con un errore. Controlla i log nella sua cartella.","The VM could not start or exited with an error. Check the logs in its folder."},
    {"Nome non valido (1–100 caratteri).","Invalid name (1–100 characters)."},
    {"Memoria: multipli di 256 MiB, fino a 32768 MiB; Windows richiede almeno 4096 MiB.","Memory must be a multiple of 256 MiB, up to 32768 MiB. Windows requires at least 4096 MiB."},
    {"Lascia almeno un quarto della RAM al Mac e alle altre applicazioni.","Leave at least a quarter of the RAM for macOS and other applications."},
    {"Il motore Windows attuale supporta una sola vCPU.","The current Windows engine supports one vCPU."},
    {"CPU: da 1 a 16.","CPU count: 1 to 16."},
    {"Aggiornamento schermo: da 16 a 1000 millisecondi.","Display refresh interval: 16 to 1000 milliseconds."},
    {"Un'immagine disco/USB/ISO non esiste o non è un file regolare.","A disk, USB or ISO image is missing or is not a regular file."},
    {"La cartella condivisa non esiste.","The shared folder does not exist."},
    {"La libreria mantiene la NVRAM Windows in sola lettura finché la persistenza non è affidabile.","The library keeps Windows NVRAM read-only until persistence is reliable."},
    {"Rete, lettore ISO e cartelle condivise non sono ancora disponibili nel motore Windows. Usa l'immagine USB per collegare un disco.","Networking, optical drives and shared folders are not available in the Windows engine yet. Use a USB image to attach a disk."},
    {"Per Linux collega le immagini tramite i campi ISO.","For Linux, attach images using the ISO fields."},
    {"Windows richiede vars.fd da 64 MiB nella cartella della VM.","Windows requires a 64 MiB vars.fd in the VM folder."},
    {"Cartella VM non trovata.","VM folder not found."},
    {"Configurazione VM non leggibile.","Could not read the VM configuration."},
    {"Il file gmbox.settings.plist non è valido.","The gmbox.settings.plist file is invalid."},
    {"Tipo o valore non valido nelle impostazioni salvate.","Invalid type or value in the saved settings."},
    {"Le VM devono risiedere in Documents/Virtual Machines.","VMs must be stored in Documents/Virtual Machines."},
    {"Spegni la VM prima di modificarne l'hardware.","Shut down the VM before changing its hardware."},
    {"Console o editor già in uso.","The console or settings editor is already in use."},
    {"Il disco è in uso.","The disk is in use."},
    {"Impossibile salvare le impostazioni.","Could not save the settings."},
};
const char *gm_language(void){return italian?"it":"en";}
const char *gm_tr(const char *source)
{
    if(!source)return "";
    if(italian)return source;
    for(size_t i=0;i<sizeof strings/sizeof strings[0];i++)if(!strcmp(source,strings[i].it))return strings[i].en;
    return source;
}
int gm_language_set(const char *language,int persist)
{
    if(strcmp(language,"en") && strcmp(language,"it"))return -1;
    italian=!strcmp(language,"it");
    if(persist)o_vmsg2(o_msg0(o_cls("NSUserDefaults"),"standardUserDefaults"),"setObject:forKey:",o_str(language),o_str("GMBoxLanguage"));
    return 0;
}
void gm_language_load(void)
{
    const char *override=getenv("GMBOX_LANGUAGE");
    if(override && gm_language_set(override,0)==0)return;
    id language=o_msg1(o_msg0(o_cls("NSUserDefaults"),"standardUserDefaults"),"stringForKey:",o_str("GMBoxLanguage"));
    italian=language && !strcmp(o_cstr(language),"it");
}

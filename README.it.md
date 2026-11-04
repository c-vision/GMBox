# GMBox

Macchine virtuali per Mac Apple silicon, con un'interfaccia desktop nativa.
Windows 11 ARM64 usa il motore di GMBox; Linux usa Virtualization di Apple.

[Read in English](README.md)

![Desktop Windows 11 ARM64 in esecuzione su GMBox](docs/windows11-desktop.png)

*Windows 11 Pro ARM64 in esecuzione con il motore nativo di GMBox.*

## Aprire GMBox

Scarica l'app per Mac Apple silicon dalla pagina [Releases](https://github.com/c-vision/GMBox/releases/latest).
Estrai l'archivio, sposta **GMBox.app** in Applicazioni e aprila.
Serve macOS 15 o successivo. Questa versione sperimentale non è notarizzata da Apple.

Si apre la **libreria delle macchine virtuali**. Nessuna VM parte automaticamente.
È una prima versione: conserva un backup e salva il lavoro sul Mac prima di avviare una VM.

## Caricare e avviare una VM

1. Conserva le VM in **Documenti → Virtual Machines**.
2. Premi **Load VM…** e scegli la cartella di una VM GMBox esistente.
3. Selezionala nell'elenco e premi **Start**.

Puoi scegliere una cartella `.vmfc` compatibile oppure una cartella Windows nativa
con `disk.raw` e `vars.fd`. Le VM VMware vanno prima convertite.
Questa versione non installa Windows al posto tuo.

## Cambiare le impostazioni

Spegni la VM e chiudi la sua console, poi selezionala nella libreria:

- **Overview:** posizione della VM, disco e funzioni disponibili.
- **Resources:** nome visualizzato, memoria e frequenza di aggiornamento dello schermo.
  Per Linux puoi cambiare anche il numero di CPU.
- **Devices:** immagine di un disco USB per Windows; ISO, rete NAT e cartella condivisa per Linux.
- **Firmware:** informazioni sulle opzioni di avvio e NVRAM.

Premi **Save Settings**, poi avvia la VM. L’editor conserva il file VMX originale.
Da **Language → Italiano** puoi tradurre l'interfaccia; la scelta viene ricordata.

## Durante l'uso

La libreria mostra lo stato delle VM. **Show Console** riporta la finestra in primo piano.
Dentro Windows il puntatore del Mac scompare e ricompare quando esci dall'area della VM.
Per spegnere Windows usa **Start → Arresta il sistema** dentro Windows.
Chiudere la libreria lascia aperte le VM; chiudere una console arresta la relativa VM.

## Limiti attuali

Windows supporta una VM attiva alla volta e una sola CPU virtuale. La configurazione
da 8 GB è verificata; le altre quantità di memoria richiedono ancora prove nel guest.
Per Windows non sono ancora disponibili rete, cartelle condivise, audio, accelerazione 3D e snapshot.
Linux supporta CPU, memoria, rete NAT, immagini ISO e cartella condivisa configurabili.

## Compilare dai sorgenti

Installa Xcode Command Line Tools e prepara il [firmware](tools/firmware/README.md),
poi esegui `make` e `open build/GMBox.app`. Per i comandi da terminale: `build/vmfc help`.


## Licenza

[Apache-2.0](LICENSE). Altri riconoscimenti in [NOTICE](NOTICE).

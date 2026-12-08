# Stato del progetto

**INCOMPLETO.** Non esiste un motore ScummVM avviabile in questo repository. Il primo ciclo consegna un lettore diagnostico dei dati originali e individua dati di navigazione e condizioni incorporate in `Legacy.exe`.

- Verificata in sola lettura l'installazione GOG inglese 1207659009. Contiene 942 file per 4.157.994.167 byte.
- Letti e convalidati 25 indici ARC, con 873 membri JPEG e 377 membri BMP. Un controllo separato ha decodificato tutte le immagini in memoria con Pillow 11.3.0.
- Rilevate 801 risorse AIFF e 95 file MOV. FFprobe ha aperto 94 MOV e 801 AIFF. `data/TD/TDwalk.mov` ha il solo atomo visibile `mdat` e FFprobe segnala l'assenza di `moov`.
- Verificata la struttura di 25 flussi di nodo direttamente in `Legacy.exe`. Letti 626 record di nodo e 4.832 intestazioni di azione. Gli effetti delle azioni restano da implementare.
- Superati 14 test sintetici. Il confronto con la routine x86 originale ha verificato 1.241.517 casi per le condizioni ordinarie e 4.608 per le sei variabili calcolate. L'adattatore attende ancora il collegamento allo stato e agli input ScummVM.
- I confronti binari di CD-ROM, DVD e altre lingue restano da eseguire su esemplari disponibili.
- Zero percorsi di gioco verificati. Launcher, rendering panoramico, gameplay, salvataggi e build ScummVM non sono ancora implementati.

L'ultimo checkpoint verificato si identifica con `git log -1 --oneline` nel checkout pulito. La corrispondenza col remoto si verifica con `git rev-parse HEAD` e `git ls-remote origin refs/heads/main`.

# Stato del progetto

**INCOMPLETO.** Il modulo ScummVM riconosce l’edizione GOG, apre il menu principale con il suo audio e interpreta il primo pulsante. Nuova partita esegue i due filmati narrativi e raggiunge il primo nodo panoramico 2/1/1. Il motore mostra il panorama originale con quattro sovrapposizioni e quattro punti luce. Il motore mostra anche i pannelli base dell’interfaccia ed esegue tutte le azioni d’ingresso del nodo. L’azione 89 riproduce le prime animazioni nell’inquadratura panoramica. Lo script decide quando avviarle usando le condizioni e il timer originali.

- Verificata in sola lettura l'installazione GOG inglese 1207659009. Contiene 942 file per 4.157.994.167 byte.
- Letti e convalidati 25 indici ARC, con 873 membri JPEG e 377 membri BMP. Un controllo separato ha decodificato tutte le immagini in memoria con Pillow 11.3.0.
- Rilevate 801 risorse AIFF e 95 file MOV. FFprobe ha aperto 94 MOV e 801 AIFF. `data/TD/TDwalk.mov` ha il solo atomo visibile `mdat` e FFprobe segnala l'assenza di `moov`.
- Verificata la struttura di 25 flussi di nodo direttamente in `Legacy.exe`. Letti 626 record di nodo e 4.832 intestazioni di azione. Gli effetti delle azioni restano da implementare.
- Superati 14 test sintetici. Il confronto con la routine x86 originale ha verificato 1.241.517 casi per le condizioni ordinarie e 4.608 per le sei variabili calcolate. L'adattatore attende ancora il collegamento allo stato e agli input ScummVM.
- I confronti binari di CD-ROM, DVD e altre lingue restano da eseguire su esemplari disponibili.
- Build ScummVM Windows x64 Debug e Release verificate. In entrambe ScummVM rileva e aggiunge il gioco alla configurazione del launcher, avvia il target di collaudo, legge i 25 flussi e decodifica 1.250 immagini direttamente dall’installazione GOG. Il test copre anche 22 opcode di modifica delle variabili e controllo di flusso su dati sintetici.
- Il decoder BMP condiviso non gestisce i 37 membri a 1 bit per pixel. Il modulo li decodifica con un lettore locale. Il collaudo usa i decoder comuni per le altre 340 BMP e per tutte le 873 JPEG.
- ScummVM ha decodificato integralmente 801 AIFF, per 190.662.481 campioni PCM, e prodotto il primo fotogramma dei 93 MOV con traccia video. Un MOV analizzabile contiene solo audio. `TDwalk.mov` resta privo di intestazione nel fork dati esaminato.
- Corretto il disallineamento Cinepak causato da una firma di coda di 10 byte. Il test copre fotogrammi sintetici normali, con coda QuickTime e con intestazione Sega.
- Il runtime legge le chiavi delle stanze e degli asset JPEG, le coordinate di composizione e le regole originali di ingresso. Le build Debug e Release raggiungono il nodo del menu 2/1/50 dopo quattro ingressi, caricano lo sfondo 50 e registrano dieci sovrapposizioni.
- Nei test delle azioni QuickTime originali 160 e 161, entrambe le build hanno presentato tutti i 281 fotogrammi di RedOrb.mov e i 240 di Presto.mov con il clock multimediale. Il collaudo utilizza un backend video e audio simulato e non certifica la sincronizzazione percepibile.
- Il collaudo del menu carica 775 riferimenti sonori e 286 voci di ambiente, avvia la traccia 1081, verifica il passaggio del mouse sul primo pulsante e ne esegue le azioni originali fino alla scena 2/1/51, dove comincia la sequenza narrativa. Le altre opzioni del menu richiedono ulteriori opcode.
- Il collaudo accelerato Debug presenta 1.797 + 5.099 fotogrammi dei filmati narrativi originali, programma 109 + 139 fotogrammi di sovrapposizione e poi riprende lo script originale. In questo controllo il tempo deriva dai fotogrammi e l’audio non viene inviato al mixer.
- In Release, il percorso narrativo a velocità normale ha presentato gli stessi 6.896 fotogrammi e 248 fotogrammi con sovrapposizioni, con il mixer attivo sul backend simulato.
- La proiezione inversa è stata confrontata con 7.560 punti della routine x86 originale. Il collaudo ScummVM verifica anche che la rotazione cambi il pixel centrale della vista.
- Il collaudo con i dati GOG verifica le due fasce dell’interfaccia leggendo i pixel dallo schermo, il flag del menu di salvataggio e il riconoscimento del primo hotspot dopo la trasformazione da coordinate della vista a coordinate del panorama.
- Letti 1.332 record di spezzoni QuickTime nelle tabelle delle stanze. Il collaudo esegue il primo spezzone (179 fotogrammi) e quello del promemoria (78), con ricerca nel MOV e verifica degli indici decodificati.
- Zero percorsi di gioco completi verificati. Gli stati dinamici dei pannelli, la navigazione panoramica da input, gran parte degli opcode, la progressione e i salvataggi restano da implementare.

L'ultimo checkpoint verificato si identifica con `git log -1 --oneline` nel checkout pulito. La corrispondenza col remoto si verifica con `git rev-parse HEAD` e `git ls-remote origin refs/heads/main`.

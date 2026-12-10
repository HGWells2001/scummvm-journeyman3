# Evidenze di compatibilità

## Campione

GOG 1207659009, inglese. I metadati del launcher identificano `Legacy.exe` come eseguibile principale. La verifica PE riscontra un'immagine x86 PE32, 443.904 byte, con 25 risorse PE. `QuickTime.qts` è presente e l'eseguibile contiene riferimenti al relativo dispatcher. Nomi e SHA-256 di riferimento sono in `tools/archive_audit.py`.

## Archivi

- `graph.arc` inizia con un contatore unsigned little-endian a 32 bit e un offset assoluto unsigned a 32 bit per membro. Il primo offset segue la tabella. Il membro termina al successivo offset o alla fine del file. Tutti i 377 membri contengono una singola bitmap con lunghezza dichiarata corrispondente al suo intervallo.
- I 24 `*nodes.arc` iniziano con un contatore unsigned little-endian a 32 bit. Ogni voce occupa 20 byte. I primi due campi unsigned a 32 bit sono offset assoluto e lunghezza. Seguono identificatore, posizione X e posizione Y a 16 bit. Gli ultimi sei byte restano opachi. I 873 intervalli nel campione sono contigui, dalla fine dell'indice alla fine dell'archivio, e ciascuno contiene un JPEG.
- La presenza di JPEG nei file dei nodi non stabilisce proiezione, ordine visivo o semantica dei campi restanti. In particolare `graph.arc` contiene bitmap e il nome non costituisce evidenza di un grafo di navigazione.

## Dati incorporati

Nell'immagine con base preferita `0x400000`, la routine a VA `0x40c280` cerca fra nove record da 36 byte. In questo esemplare la tabella a VA `0x44c4a0` mappa su dati inizializzati a offset file `0x4aea0`. La routine `0x40c300` usa il contatore a +4 e il puntatore a +8 per consultare liste di puntatori. Tutte le nove liste ricadono in `.data` e totalizzano 25 puntatori. La routine `0x40c470` segue il puntatore a +4 del record selezionato e cerca un identificatore di nodo in un flusso di parole da 16 bit. Due chiamanti, a `0x40c500` e `0x40cd60`, valutano una condizione sul flusso e invocano un dispatcher sugli operandi quando la condizione è soddisfatta. Questo rende concreta la possibilità di interpretare dati originali incorporati. La copertura delle regole di gioco e la semantica degli operatori restano da verificare.

Evidenze REA riproducibili sul digest dell'eseguibile: risorse PE `ev_df70e3a488cd6b585d4bd1b31ef904953ccaf1c39f0742236edadab1a674712a`, lookup della tabella `ev_a3a2f4f1d6d577c19dac68160e993460ea92d99a5e8cc3591191ef5faa5cd078`, ricerca del nodo `ev_d0e38189996b13018036c9552f7dfd820e5b5d465202a157b4e644fa59d18ed6`, chiamante condizionale `ev_8b60e8494d8c1f6e305a13c452695046ac642161b3e601591c6a8fdc10bcc073`. Gli indirizzi provengono da analisi statica di un solo build.

### Controllo strutturale dei flussi di nodo

Il parser apre direttamente `Legacy.exe`, accetta soltanto il digest GOG verificato e traduce gli indirizzi virtuali della sezione PE `.data` in intervalli inizializzati. Non esporta bytecode o contenuti commerciali. Sul campione risolve 25 puntatori ad altrettanti flussi distinti e disgiunti, con 626 record di nodo, 868 voci di condizioni, 1.713 voci di interazione e 4.832 intestazioni di azione. I byte bassi delle intestazioni assumono 125 valori distinti. Si tratta di contatori strutturali. L'effetto di ogni istruzione, l'interpretazione spaziale e l'ordine degli eventi restano da verificare.

Il passo avanti delle istruzioni dipende dai bit 8–11 dell'intestazione a 16 bit. Un valore zero termina una lista di azioni. La routine di ricerca del nodo prevede chiavi raggruppate e indicate da un conteggio negativo fra -30 e -1. Questa variante è coperta da una fixture sintetica e non compare nei 25 flussi controllati. Le routine di scansione distinguono due liste per nodo. Nella seconda lista il percorso per il valore -1 evita il blocco di parole di forma spaziale. Gli scorrimenti seguiti sono verificabili in `0x40c3d0`, `0x40c560`, `0x40c5b0`, `0x40c5f0` e `0x40c620`. Evidenze REA per la lunghezza delle azioni `ev_1538854b4cb5f0dd074716046858258539196413b36bd4e33f5cc54bc4d5a528` e per la seconda lista `ev_e19bd1d2678e8e84e26f8a2f77b39d73d8cfc4e763e76ab5325a2ccab47de1db`.

### Condizioni e dispatch

`0x409190` interpreta una parola firmata non nulla. Gli 11 bit bassi del valore assoluto selezionano una variabile a 8 bit firmata. Il campo alto seleziona un test di non zero oppure un confronto per uguaglianza con il campo meno uno. Il segno negativo inverte l'esito. Il caso limite -32768 ricade nel test di non zero prima dell'inversione. L'interfaccia del valutatore richiede al chiamante il valore della variabile. I sei identificatori 17–21 e 27 vengono aggiornati dall'originale tramite le routine `0x411c00`, `0x411c20`, `0x411c40`, `0x411c60`, `0x413f70` e `0x416990`. Le prime cinque routine leggono rispettivamente Ctrl, Alt, Maiusc, pulsante sinistro del mouse ed E. Usano il bit alto del risultato di `GetAsyncKeyState`. La sesta combina il byte a VA `0x4e307d` e la parola a VA `0x4e31ec` con OR. Il valutatore usa il byte basso firmato. Resta da determinare quando vengono aggiornati i due campi. Evidenza REA `ev_0d1648a251ff8b9bb7da0930763f9eeee319785ffe8bf65589bae1dc88c3852a`.

L'ingresso del dispatcher a `0x40a630` calcola un indice dal byte basso dell'intestazione meno uno e usa una tabella di salti a `0x40bcd4` per gli indici 0–173. La forma osservata permette di distinguere l'identificatore dell'azione dalla lunghezza degli operandi. L'associazione fra i singoli comandi e i loro effetti resta da verificare. Evidenza REA `ev_e939421ec9cfb2fb6771b2e37abba7e3065e4519e0a611520bae9b535cd1ca15`.

Le immagini JPEG comprendono 442 file membro da 1536 × 768 e 281 risoluzioni distinte in totale. Il rapporto 2:1, da solo, non identifica la proiezione.

Il modulo C++ esegue le azioni 20–31, 34 e 45–53. Le prime modificano byte di stato con scritture, operazioni bit a bit e conteggio. Le seconde possono terminare la lista corrente senza interrompere le regole successive del nodo. L'originale copia gli intervalli del comando 31 in avanti nell'ordine degli indirizzi, quindi le copie sovrapposte possono propagare il valore appena scritto. I campi di interazione spaziali sono conservati come parole opache e il dispatcher segnala le azioni sconosciute. Riferimenti a VA `0x40a931`–`0x40ab2e`, `0x40ab88`, `0x40acf5`–`0x40ae36` e `0x409af0` nell'eseguibile verificato.

`graph.arc` contiene 340 BMP a 24 bit e 37 BMP a 1 bit, tutte con DIB da 40 byte e compressione zero. Le monocromatiche misurano 460 × 460. La variante usa una palette di due voci BGR0 e righe di bit più significativo per primo con allineamento a 4 byte. Il lettore locale conserva i due indici cromatici sulla superficie CLUT8.

## Media

FFprobe 9.0.2 identifica Cinepak `cvid` come codec video osservato e `raw `, `twos` e `ima4` come tag audio dei MOV analizzabili. Tutti gli AIFF contengono PCM firmato a 8 o 16 bit. L'analisi di `data/TD/TDwalk.mov` trova un atomo `mdat` fino a EOF. La provenienza dei metadati di riproduzione resta da stabilire. Nel campione la routine a VA `0x40f8e0` sceglie il suffisso `walk.mov` per gli identificatori minori di 1000 e `anim.mov` altrimenti. Le azioni 160 e 161 conducono rispettivamente ai lettori di `RedOrb.mov` e `Presto.mov`. Le istruzioni compaiono nelle regole del gruppo 2, stanza 1, nodo 99. Gli effetti delle azioni che le precedono e la selezione iniziale del nodo da parte dell’applicazione restano da verificare.

Nei primi pacchetti video di 12 dei 93 MOV con video, la lunghezza dichiarata Cinepak coincide con la fine delle strip. Il campione QuickTime aggiunge 10 byte con la firma ASCII `AqNcQsfTup` dopo tale limite. Il decoder comune interpretava la differenza di lunghezza come possibile intestazione Sega e avanzava di due byte prima della prima strip. La patch disattiva quell'avanzamento soltanto in presenza della coda esatta. Il test confronta pixel sintetici con e senza coda e verifica anche la variante con intestazione Sega. Nel collaudo del primo fotogramma sull'intera raccolta scompaiono gli avvisi di chunk sconosciuto. La comparazione pixel per pixel dei filmati originali completi resta da fare.

### Avvio, identificatori degli asset e azioni rapide

Il valore a +2 del record di stanza in `Legacy.exe` è il tag ASCII di due lettere. Il lookup originale a VA `0x404a30` cerca l’identificatore JPEG a +8 in ogni record ARC da 20 byte. I campi a +10 e +12 contengono le coordinate lette dall’azione di registrazione delle sovrapposizioni a VA `0x411f60`. L’archivio della stanza TD nell’edizione GOG si trova in `J3data`. La stanza XX non carica un archivio di immagini perché l’originale ne esclude il tag in `0x408e70`. Gli altri archivi associati ai tag del campione si trovano sotto `data`.

La routine `0x408ca0` azzera lo stato e imposta la variabile 1 a uno e la variabile 44 a -1. Il percorso da `0x41ac20` riparte da 1/1/1 tramite `0x408e70`. ScummVM segue le istruzioni originali attraverso 2/1/99 e 2/1/49 fino a 2/1/50. L’azione 4 carica lo sfondo fisso del menu. L’azione 10 registra dieci immagini associate alle condizioni originali e alle posizioni dell’archivio. L’azione 42 aggiunge un identificatore all’inventario e aggiorna la variabile associata. L’azione 33 usa la ricorrenza originale a VA `0x408e40`. ScummVM usa il proprio orologio monotono come base temporale. Le impostazioni del sistema operativo e le diramazioni dei dialoghi nativi restano da verificare.

Le azioni 160 e 161 aprono i rispettivi MOV direttamente dal disco e visualizzano i fotogrammi al centro della schermata in rapporto nativo. Il rettangolo originale a VA `0x453c00` misura 640 × 480 e `0x410050` centra il rettangolo del filmato. Il tasto Esc è controllato da `0x411c80`. La routine `0x40fc10` imposta la variabile 24 quando il filmato viene saltato. Il collaudo dei due opcode li esegue separatamente dalle condizioni che decidono la loro presenza durante la partita.

### Musica del menu e selezione delle aree

Il puntatore a +8 del record di stanza indirizza un flusso di selezione sonora. `0x40a030` seleziona la chiave del nodo corrente e fa eseguire le regole del blocco. `0x409dc0` riprova con la chiave -999 quando il primo passaggio non determina una traccia. La tabella a `0x44c5f8` contiene 775 record composti da identificatore a 16 bit e nome ASCII di otto byte. Per il nodo 2/1/50, la regola originale usa l’azione 115 con risorsa 1081 e volume 50. Il nome proviene dalla tabella e il file GOG corrispondente è `J3data/td_menu.aif`. Il runtime usa il mixer ScummVM. La selezione di file ambientali fuori da `J3data` e le transizioni originali a canali sovrapposti restano da implementare.

L’originale usa `0x40c6a0` per le aree rettangolari. La voce con selettore -1 aggiorna le coordinate e può eseguire l’azione 86. Nel menu tale azione porta alle regole di puntamento del nodo 1050 senza modificare il nodo corrente. L’azione 60 controlla il rettangolo con bordi inclusivi e aggiorna, tramite le azioni successive, i flag usati dalle sovrapposizioni. I rettangoli di clic leggono i bordi inferiore e destro come esclusivi. Il primo pulsante attiva il nodo 51. Il collaudo usa il centro del rettangolo ricavato dallo script.

### Filmati narrativi

L’azione 158 passa l’identificatore a `0x40e590`. Il nome viene formato dal tag di stanza e dalla stringa `NIS_xx` in `Legacy.exe`. La callback `0x40e3e0` cerca sette record da 12 byte a `0x44e520`. Ogni record contiene l’identificatore del filmato, la bitmap e le durate per comparsa, permanenza e scomparsa alla frequenza di riferimento di 15 Hz calcolata in `0x40f920`. La routine `0x414bd0` usa gli indici `307 + bitmap` in `graph.arc`. I riferimenti verificati puntano a immagini da 396 × 28. Il compositor nativo copia il video da Y=64 e le sovrapposizioni da X=0, Y=344. Il motore apre i MOV e le bitmap originali in sola lettura, calcola l’intensità con le durate nel record e riprende lo script dopo la fine del filmato. Esc imposta la variabile 24, che governa la riproduzione del secondo filmato. La corrispondenza pixel per pixel della luminosità con DirectDraw resta da misurare.

## Proiezione panoramica

L’azione 2 chiama `0x414af0`, che passa a `0x41da40` la configurazione `(-90 − secondo operando, primo operando, 0, 90, 360)`. La routine applica una rotazione alla sfera dopo quella della camera. Nelle coordinate del motore gli angoli corrispondono a inclinazione pari all’opposto del primo operando e azimut pari al secondo operando più 90°. Il motore applica l’inversa per passare dalle coordinate degli hotspot a quelle dello schermo. I nodi 21/2/10 e 21/2/20 usano rispettivamente `2(20,-90)` e `2(-5,-90)`.

L’ingresso nativo `0x411ed0` chiama anch’esso `0x414af0` con le parole a +10 e +12 del record immagine. Il motore costruisce la rotazione iniziale con questi campi ad ogni caricamento del panorama. L’azione 2 la sostituisce. La corrispondenza visiva con il rendering DirectDraw resta da misurare.

La routine x86 a `0x41ddb0` converte le coordinate della vista in coordinate della texture equirettangolare. La vista usa il centro (320, 140), la rotazione orizzontale riferita a 90° e il rettangolo 640 × 280 a X=0 e Y=64. Il confronto con la routine emulata copre 7.560 punti sintetici con una tolleranza di 0,002 pixel di origine. Resta da confrontare l’uscita video con DirectDraw.

L’azione 1 apre il JPEG originale. L’azione 5 usa i campi ai byte 14 e 16 dell’indice ARC per leggere il numero di fotogrammi affiancati e la frequenza. Gli ultimi due byte della voce restano da identificare. L’azione 13 registra le coordinate e l’intensità dei punti luce e l’azione 32 imposta inclinazione e rotazione. Il primo nodo combina sfondo, quattro sovrapposizioni e quattro punti luce prima di richiedere i pannelli con l’azione 146.

## Controlli del panorama e raccolta

Il ramo `WM_LBUTTONDOWN` a `0x41c9a1` prova le interazioni spaziali e attiva la panoramica nello spazio libero. `WM_LBUTTONUP` a `0x41cac6` interrompe il movimento. Il caso ordinario di `0x41aead` divide per 64 lo scarto del puntatore dal centro della vista (320, 204). Il risultato si somma alla rotazione e all’inclinazione, con avvolgimento a 360° e limiti verticali -80° / 60°. Il motore elabora il movimento a 30 Hz tra pressione e rilascio.

L’azione 43 aggiunge l’oggetto attraverso `0x409c80`, imposta il flag a indice oggetto +97, individua il suono 1053 nella tabella e presenta tre sfumature nella finestra X=248, Y=364. `0x413070` riferisce i membri `60 + oggetto` e `39 + oggetto` di `graph.arc` per le due varianti del riquadro di 176 × 108. Il motore compone le immagini lette dall’archivio usando gli incrementi 5, 10 e 25 della routine originale. La quantizzazione DirectDraw resta da confrontare.

## Camminata e cambi di nodo

L’azione 68 seleziona il record iniziale con `0x40c380` e passa un conteggio di record a `0x40c800`. Il lettore riproduce l’intervallo dal primo al termine dell’ultimo record. Le parole a +8/+10 indicano stanza e nodo di arrivo. Con un valore zero, `0x40c910` consulta la stanza o la lista fornite dalle azioni 62 e 63. Il campo a +20 contiene le cifre decimali dell’orientamento quando il valore intero porta il marcatore 1000. `0x40d220` allinea la vista prima della riproduzione, con durata proporzionale alla distanza angolare e accelerazione per i movimenti più lunghi.

L’azione 64 riproduce un singolo spezzone e sceglie, dal segno della rotazione finale, se entrare nel nodo prima o dopo la riproduzione. Nel percorso iniziale, l’interazione del nodo 11/1/9 esegue i record 9 e 10, fino a 11/1/7. La regola automatica del nodo riproduce il record 1006 e porta a 11/1/207. Gli arresti condizionali di `0x4095b0` durante le sequenze più lunghe restano da integrare.

## Prima conversazione e Arthur

L’azione 3 seleziona la modalità di immagine piana nel riquadro a Y=64. Nella scena 11/1/107 il JPEG originale misura 640 × 280. L’azione 129 seleziona una voce nella tabella delle risorse e imposta il relativo flag. La routine `0x409390` ricava la sottocartella audio dal campo +2 del record dell’epoca e dalla tabella a `0x44c5e4`. `0x416990` combina il byte di attività della voce con la parola a `0x4e31ec`. Il runtime collega l’attività del mixer alla condizione 27 e l’azione 85 attende che la condizione diventi falsa. Il secondo operando nativo resta da integrare.

L’azione 162 apre il filmato `ArtN.mov` in `data/QT` e lo colloca a (494, 360), come `0x40f4e0`. L’indice zero abilita il flag 47. Nel dialogo iniziale questo passaggio segue la voce 1115 e precede le voci 1116, 1117 e 1118. L’azione 90 mantiene l’ultimo fotogramma nella vista piana mentre lo script attende la fine della battuta. Restano da integrare le indicazioni dinamiche di Arthur fuori da questa sequenza.

## Acquisizione del primo travestimento

Nel nodo 11/1/7, l’interazione 47 avvia i record 11–16 di `ASwalk.mov` e conduce a 11/1/1. Le azioni 130 e 131 consultano entrambe il flag associato alla voce. La 130 verifica anche che il canale della voce sia libero. L’azione 88 usa due angoli per allineare la vista. Le regole di arrivo richiamano 1119 (`ASS04L1.aif`), 1120 (`ASS04L2.aif`) e il segmento 1010 di `ASanim.mov`.

L’azione 109, a `0x40b604`, disattiva il flag dell’hotspot e chiama la routine di trascinamento a `0x412c70`. La routine determina l’esito ordinario tramite lo stato impostato da `0x4191a0`. L’area utile comprende X da 32 a 172 e Y da 364 a 460, estremi inclusi. Un rilascio esterno ripristina il flag dell’hotspot e termina la lista di azioni. Il rilascio nell’area accoda l’identità, attiva il flag `52 + id` e assegna il flag 44. Il pannello usa il membro BMP `162 + id` di `graph.arc`. Il percorso con identificatore a partire da 1000 usa un bersaglio nello scenario e richiede un’implementazione separata.

La routine `0x410330` usa il membro `252 + id` per l’immagine di trascinamento di 96 × 96. La griglia delle identità usa i membri `117 + id` per le miniature di 64 × 48. A `0x4117e0` il conteggio delle miniature determina l’origine verticale della griglia, a Y=293 per una riga, 243 per due e 193 per tre. Il calcolo della cella a `0x410b30` usa sette colonne da 66 pixel a partire da X=98 e righe da 50 pixel. Il timer nativo che apre la griglia quando si tiene premuto il pannello è avviato a `0x41862b` con una durata di 400 ms.

L’unica interazione GOG con identificatore a partire da 1000 usa `109(1001, 212)` nella scena 21/3/3. Durante il trascinamento `0x412c70` imposta temporaneamente il flag 53. Il nodo contiene un bersaglio con condizione 53 e il campo finale `-201`. La routine `0x409770` distingue la ricerca del bersaglio dalla sua attivazione. La scena fornisce un caso di collaudo per l’estensione futura dell’azione 109.

## Camminata a tappe e uso delle identità

L’azione 68 chiama `0x40c800` e passa un intervallo inclusivo di record di camminata al lettore `0x40ebc0`. A ogni confine il lettore controlla `0x4095b0` e il pulsante sinistro tramite `0x41ce80`. Tenendo premuto il pulsante si possono attraversare più nodi. Al rilascio o quando scatta una regola di sosta, il motore completa il record in corso. Il runtime conserva il conteggio effettivo dei fotogrammi e usa l’arrivo del record completato.

Il campo a offset 16 del record della stanza di arrivo punta a descrittori da 28 byte. Il campo a offset 24 di ciascun descrittore può puntare a una regola di sosta. La regola contiene una condizione, una lista di nodi terminata da zero e una lista di oggetti terminata da zero. Con la condizione vera e il nodo presente, il valore 0 del flag 45 fa scattare la sosta al confine del record. Un altro valore deve essere presente nella lista degli oggetti. La prova isolata di `0x4095b0` ha confrontato tutte le 15 regole trovate nel campione GOG.

Le azioni 16 e 17 impostano e azzerano il flag 46. L’azione 6 con due parole registra una sovrapposizione animata e la condizione di visibilità. Nella stanza 22/4 lo script usa queste azioni nelle scene 32 e 33, destinazioni delle due prove del lettore.

La griglia usa il membro BMP 28 e le miniature originali. Selezionare una miniatura invoca `0x4092b0` con indice 44 a `0x411348`. Nel caso di trascinamento, `0x4108c0` proietta il puntatore tenendo conto dell’offset del cursore. `0x409770` riserva i campi finali da `-200` a `-299` ai bersagli per le identità. Per un’identità specifica il valore è `-200 - id`. Il valore `-299` usa una lista impostata dall’azione 100. Il caso GOG si trova in 21/4/2 e coinvolge le identità 10, 11, 13, 17 e 16. Il motore attuale esegue i bersagli per un’identità specifica.

Il bersaglio della scena 11/1/10 ha valore `-200`. Lo script passa per il record 21, chiama l’azione 39 e riproduce il segmento 1005 fino a 11/1/14. L’azione 39 chiama `0x409b20`, rimuove l’identità dalla lista e azzera il flag `52 + id`. Se l’identità rimossa era attiva, seleziona l’ultima rimasta oppure scrive `-1` nel flag 44.

## Camminata circolare e orientamento di arrivo

L’azione 71 chiama `0x40c950` con primo record, ultimo record e indice iniziale relativo. Mantenere premuto il pulsante dopo l’ultimo record riporta la riproduzione al primo. Nella scena 11/1/18 il percorso inverso parte dal record 38 perché lo script passa `(35, 38, 3)`. `ASwalk.mov` contiene 1.359 campioni video indicizzati da 0 a 1358. Il valore finale 1359 nel record 38 è il limite del filmato. Il runtime raggiunge l’ultimo campione disponibile e poi si ferma o torna all’inizio della sequenza, in base al pulsante.

L’azione 67 chiama `0x40ca00`. Quando il record consente di entrare nella destinazione prima del filmato e l’ultimo argomento è non negativo, la routine richiama `0x40d130` con i due angoli finali dell’azione. Il record 22 torna da 11/1/11 a 11/1/10 e lo script imposta 0° e 51°. Le azioni 69 e 70 impostano la scena prima della riproduzione usando rispettivamente il primo o l’ultimo record. Se il record completato indica un altro nodo, lo raggiungono dopo il filmato. Il percorso corrente verifica 67 e 71. L’azione 69 ricorre in altri ambienti. La 70 non compare nei flussi GOG esaminati.

## Rientro successivo al primo viaggio

L’hotspot in 11/1/22 riproduce il segmento 1011 di `ASanim.mov`, da 1322 a 1907 sulla scala originale di 15 Hz. Il MOV contiene 1882 campioni video e conserva l’audio fino a 127,150 s. Il motore presenta 560 fotogrammi e lascia l’ultimo sullo schermo per la coda audio, coerente con il limite dello script entro un intervallo di campionamento. Lo script incrementa il flag 118 e richiama 2/1/100. I due gruppi usano la directory `D_sounds`. La voce 1125 corrisponde a `ASS14L2.aif`. Il nodo 2/1/100 usa il flag 118 per selezionare le voci 1091–1095 e i filmati di Arthur richiesti dall’azione 162. Il ramo del terzo rientro avvia il filmato narrativo 7 e prepara il panorama 2/1/101.

L’azione 81 a `0x40b24b` richiama `0x415ee0`, che avvia l’effetto sonoro 1055 (`FXFlyIn`). Con un panorama in modalità 1, `0x40d150` avvia `0x40d220` dal campo visivo di 179° e dall’inclinazione di 90°, per poi raggiungere l’orientamento della scena e il campo visivo di 90° in 40 impulsi a 30 Hz. L’intensità del bianco scende da 100 a zero nel primo 30% della transizione. In modalità 2 la superficie piana passa attraverso `0x415bd0`. `0x403230` miscela i pixel del riquadro di gioco con il bianco. L’azione 112 passa a `0x409d60` la percentuale del volume ambiente e la durata della variazione. Il mixer aggiorna il volume per `max(0, 2 × durata − 1)` impulsi. `0x40b995` azzera i due riferimenti alle voci usati nelle routine di Arthur e riallinea l’identità nel pannello tramite `0x413aa0`.

L’emulazione di `0x403230` in RGB565 ha verificato il calcolo su tutti i 65.536 valori pixel a nove percentuali. Per ciascun canale la routine somma il valore del canale scalato per `100 - percentuale` alla differenza tra il massimo del canale e lo stesso massimo scalato. Entrambi i prodotti vengono troncati separatamente. La chiamata di partenza `0x415bd0(0, 100, 10)` presenta i livelli 0, 10 e successivi fino a 90. La chiamata di arrivo `0x415bd0(90, 0, -5)` presenta 90 e 0. La sequenza è stata verificata con un orologio sintetico.

## Prima destinazione temporale

L’azione 156 blocca la visualizzazione del pannello superiore. La routine `0x418c50` seleziona il riquadro a partire dall’epoca. Nell’epoca 2 o 3 il riquadro proviene dal membro 110 di `graph.arc` e viene copiato a (128, 40). La routine `0x418700` imposta il flag 37 quando il puntatore lascia il pannello dopo averlo premuto. Lo script usa quel flag per completare la partenza. L’azione 44 rimuove l’oggetto dall’inventario. Il flag di acquisizione resta disponibile per gli script.

L’azione 79 legge la destinazione dal flag `31 + slot`. `0x408fe0` salva la posizione corrente dell’epoca e recupera quella della destinazione. Le posizioni iniziali provengono dai 16 byte a +16 dei record della tabella a `0x44c4a0`. Ogni posizione include stanza, nodo, inclinazione, rotazione e oggetto selezionato. Il primo salto usa il gruppo 11, stanza 1, nodo 9 e orientamento (0°, 270°). L’effetto di transizione del lettore originale resta da implementare.

La selezione tramite il puntatore passa da `0x418700` per la fascia superiore. Il selettore usa la bitmap 315 e applica la 355 agli slot con valore `-1`. `0x40e880` divide la coordinata verticale relativa a Y=64 per 41 e usa il flag 35 per la dimensione dell’area. Il rilascio del primo gruppo in 11/1/22 scrive `-1` nel flag 31. Il flag 32, inizializzato dallo script di avvio, conserva il gruppo 12. Il runtime riproduce il percorso interattivo da 2/1/100 con il fondale originale, la deselezione delle righe indisponibili e l’ingresso in 12/1/28. Restano da integrare le animazioni aggiuntive delle righe previste fuori dal gruppo 2.

## Leva, secondo travestimento e ambiente intermittente

L’azione 126 avvia la voce e lascia proseguire lo script. La 125 attende che termini. L’hotspot della leva in 12/1/28 usa `126(1162)` per `ED_LEVER.aif` e ha due rettangoli. Il segmento 1001 rende disponibile il passaggio con il flag 142. I segmenti 1002 e 1003 portano a 12/1/30, dove l’azione 109 consente di acquisire l’identità 24 usando il flag 143.

L’azione 122 configura un suono intermittente. `0x40b760` chiama `0x40c090` per configurarlo e `0x416b40` lo avvia al termine dell’attesa. La tabella a `0x44e448` contiene la chiave, la durata minima e massima dell’attesa e le durate delle varianti consecutive nella stessa traccia, sulla scala a 15 Hz. Per il suono 1044 l’attesa è di 45–60 fotogrammi e le varianti durano 40, 50, 50 e 50 fotogrammi. Il runtime esclude la variante appena riprodotta e aggiorna la posizione stereo in funzione dell’orientamento della vista. La curva di bilanciamento stereo resta da confrontare con l’originale.

Lo script di 12/1/12 permette di acquisire l’identità 25 mentre il flag 146 è attivo. Il bersaglio −224 in 12/1/26 rimuove l’identità 24 e attiva il flag 144. Segue il segmento 1004 verso 12/1/126, dove il bersaglio −225 rimuove l’identità 25 e avvia il segmento 1005. Lo script di rientro in 12/1/326 usa i segmenti 1009 e 1010. Il segmento 1010 richiede 511 fotogrammi video e una coda audio. Il rientro disabilita lo slot con il flag 32, incrementa il flag 118 a 2 e sblocca il secondo resoconto in 2/1/100 dopo la voce 1096.

## Arrivo a Shangri-La

Il terzo slot punta al nodo 13/1/2, con inclinazione 0° e rotazione 310°. L’azione 15 chiama `0x4150f0` con gli intervalli di attesa in secondi, intensità in percentuale e durata su un clock a 30 Hz. `0x4042c9` aggiorna il lampo. Per intensità inferiori a 100, `0x403230` schiarisce il riquadro verso il bianco. Da 100 in poi, `0x4034c0` e `0x403730` attenuano la metà scura di ciascun canale e amplificano quella chiara. Lo script di arrivo usa `15(8,15,101,112,5,10)`. Nell’ambience, l’azione 119 imposta il suono 1060 con gli stessi dati per varianti dell’azione 122 e azimut fisso a zero. Il sottoscript 1002 legge i flag 149 e 150 per scegliere la camminata verso il nodo 1. I due hotspot in quel panorama acquisiscono le identità 29 e 30.

Il bersaglio −229 del nodo 5 scrive il flag 151 e rimuove l’identità 29. Il segmento 1001 scrive 152 per aprire il percorso verso il nodo 8. L’azione 9 usa `0x411f60` per caricare le sovrapposizioni animate dai membri JPEG. Il bersaglio −230 del nodo 11 usa il segmento 1005 e imposta il flag 153.

L’azione 139 prepara la prima traccia disabilitata del MOV successivo. Il dispatcher a `0x40b954` usa il flag della risorsa per impedire la ripetizione. La routine `0x40fd80` cerca nelle tracce disabilitate secondo l’ordine originale. Il decoder conserva il bit di abilitazione di `tkhd` e lo applica all’audio. La traccia opzionale di `SAanim.mov` ha indice audio 2, con inizio sul clock MOV a 70,467 secondi. Il segmento 1009 mantiene l’ultimo fotogramma fino alla fine della coda audio.

L’azione 80 chiama `0x415cb0(1)`. In una scena panoramica, i 30 impulsi a 30 Hz portano l’inclinazione a 90° e il campo visivo da 90° a 179°. Il riquadro sfuma verso il nero nell’ultimo 30% della transizione. Dopo `TDNIS_07.mov` il nodo 2/1/101 imposta i flag 31–33 ai gruppi 21, 22 e 23.

Il primo salto e la selezione dal pannello convergono su `0x414e90`. Questa routine invoca `0x415cb0(0)`, salva i parametri della scena uscente, carica la destinazione e invoca `0x415ee0`. La partenza usa il bianco con la configurazione originale predefinita. Il runtime ripristina gli angoli memorizzati dopo il caricamento e li raggiunge con la transizione di arrivo.

## Ritorno ad Atlantide

L’azione 59 di 21/3/8 passa due punti panoramici a `0x411d60`. La funzione proietta e arrotonda entrambi, aggiunge quattro pixel alla coordinata verticale e richiede che rientrino nel riquadro. Solo allora lo script scrive il flag 209. Il bersaglio −201 in 21/3/3 usa e rimuove l’identità 1, scrive il flag 213 e apre 21/3/103.

Le azioni 117–118 configurano un loop ambientale con angolo e intensità del posizionamento stereo. Le 120–121 applicano gli stessi parametri ai suoni intermittenti. `0x417840` calcola la differenza di azimut rispetto alla vista e interpola le percentuali sinistra e destra della tabella a `0x456e28`. Il runtime carica i cinque record e usa i due fader del mixer. In 21/3/7 la traccia 1010 usa `117(1010,30,83)`, con intensità implicita 85 e arrivo orientato a 90°.

## Selezione dall’inventario

`0x419a70` legge gli intervalli di disponibilità a `0x45cdf8` e `0x45ce00`. Il gruppo seleziona un intervallo di flag a partire da 98. I gruppi 2 e 3 usano il quarto intervallo. L’oggetto 0 è la scelta iniziale. `0x419c20` dispone le icone `81 + oggetto` sulla bitmap 102. Le celle misurano 66 × 50, su cinque colonne. La griglia apre una seconda riga sopra la prima quando gli oggetti sono più di cinque. `0x419980` passa l’oggetto scelto a `0x419ec0`, che aggiorna il flag 45. Il runtime usa l’anteprima `39 + oggetto` e il suono 1054. Le animazioni di anteprima al passaggio del puntatore restano da integrare.

## Conversazioni condizionate dagli oggetti

I record da 28 byte puntati da `stanza + 16` descrivono anche 25 interlocutori. I campi a +12, +16 e +20 puntano ai segmenti del filmato, alle etichette delle risposte e agli script del dialogo. Il campo a +24 rimanda alle soste condizionali già interpretate. L’azione 96 allinea la vista e chiama `0x40d810`. Il byte basso dell’intestazione e le eventuali parole immediatamente successive indicano gli oggetti ammessi. Il valore 99 vale per ogni oggetto. L’azione lascia attivo il flag 14 per la durata del dialogo, poi ripristina il volume ambiente.

La tabella dei segmenti contiene anche record con chiave negativa. Dopo aver scelto uno spezzone, `0x40dc00` esamina il record successivo, oltre gli eventuali record −1. Per un record −2, `0x40dc90` legge l’identità dalla terza parola e la concede senza equipaggiarla, chiamando `0x409a60` con l’identificatore aumentato di 1000 se il flag di disponibilità è spento. La seconda parola indica il fotogramma usato dal richiamo grafico in `0x40dd60`. A El Dorado la risposta 846 degli interlocutori 10 e 110 è seguita da `(-2,1849,27)`. Il record 846 termina a 1878, sul limite temporale del MOV che contiene i fotogrammi da 0 a 1877. ScummVM completa i 159 fotogrammi disponibili e concede l’identità prima della scelta successiva. Il rilascio dell’identità 27 sul bersaglio −227 nella scena 22/2/501 imposta 244 e richiama lo script 1501, che porta 246 da 3 a 0 e rende disponibile la combinazione della porta.

Alcune etichette del menu di dialogo puntano a record binari. `0x408b28` riconosce il tipo 3 e conserva il puntatore. `0x41324d` verifica il rettangolo formato dalle quattro parole successive ai primi due byte e `0x41961c` verifica il rilascio nell’area dell’inventario, da (248, 364) a (424, 472). Dopo il rilascio, `0x413281` passa il secondo byte del record a `0x409c80` per aggiungere l’oggetto e riproduce il suono 1054. A El Dorado il record 974 dell’interlocutore 13 inizia con `(3,14)` e contiene il rettangolo `(341,347,438,572)` nelle coordinate del panorama. L’opzione 1000 dello stesso interlocutore imposta separatamente il flag 235. Questi sono due prerequisiti del dialogo di prova che concede l’identità 27.

Le scelte hanno condizione, chiave dell’etichetta, risposta, sottomenu e azioni. La chiave dell’etichetta viene memorizzata tra i flag e abilita le opzioni collegate. La conversazione 106 in 21/7/15 con oggetto 7 usa `AWDW2.mov` per le risposte audio e `AWDW.aif` per le domande. I due contenitori usano gli intervalli originali a 15 Hz. Le conversazioni con marcatori speciali e la resa del menu nativo richiedono ulteriori prove.

L’azione 87 esegue un sottoscript dal gruppo 1, stanza 1. Nel sottoscript 1000 del traghettatore, 54 e 55 condizionano le azioni successive all’oggetto selezionato. L’azione 98 specifica le battute iniziale e ripetuta, 99 chiude il dialogo, 97 cambia il menu attivo. Le azioni 101 e 102 indicano i segmenti di partenza e arrivo e il nodo di destinazione. Le azioni 103–106 configurano le voci e il ciclo delle battute di arrivo. L’azione 107 chiama `0x40e1f0`, che passa a `0x40ee80` tre record di filmato consecutivi per ogni tratta. Il record centrale si ripete durante la voce. Lo script originale decide sia la destinazione sia la voce associata al tragitto.

Il sottoscript 1000 copia il flag 183 nel flag 4. In 21/7/1 la scelta 453 verifica il flag 4 e imposta la destinazione 21/1/1 con `102(1,1,1001)`. La scelta 458 avvia il viaggio. In 21/1/8 il filmato 1002 precede `22(166,167)`, che rende disponibile l’hotspot dell’identità 5 quando 166 è attivo. Il flag 166 viene impostato dai bersagli per le identità 6 e 7 durante la conversazione 4 in 21/4/2. L’azione 100 conserva a `0x4ddbe8` il puntatore alla lista usata da `0x4097fa` quando l’identificatore del bersaglio è 99.

Il marcatore `-299` corrisponde al bersaglio 99 e usa l’intera lista dell’azione 100. In 21/4/2 la lista contiene le identità 10, 11, 13, 17 e 16. Le identità 6 e 7 hanno bersagli propri sullo stesso interlocutore. Il motore permette di aprire il pannello delle identità durante la scelta delle risposte. Anche l’opzione 467 della conversazione può impostare 166.

Il segmento 1023 in `APanim.mov` esce dal nodo piano 120 e raggiunge 21/1/20. Il nodo blocca il pannello degli oggetti con l’azione 16. Il tragitto 52 raggiunge 21/1/19, da cui lo spezzone 51 torna a 20. L’interlocutore 2 con l’oggetto 1 riproduce 378 alla prima visita, poi scambia 189 e 190. L’opzione 389 riproduce 398 e lascia aperto il menu. L’opzione 390 riproduce 399, ripristina i due flag ed esce dal menu. In 21/1/9 l’interlocutore 1 con l’oggetto 2 usa `nextMenu=2` dopo la scelta 359. La scelta 369 azzera 187 e 185 e usa l’azione 17 per sbloccare l’inventario. La condizione `-185` rende disponibile il percorso attraverso gli spezzoni 13–14.

I valori da 1000 dell’azione 109 permettono anche il rilascio diretto su un bersaglio. `0x412c70` rende temporaneamente disponibile l’identità per verificare le condizioni del bersaglio. `0x412f84` esegue il relativo script, mentre `0x4191a0` verifica separatamente il rilascio sul ritratto. Il ritorno `0x40bcb3` ripristina il flag di guardia se il ritratto non è stato usato. In 21/3/3 il bersaglio dell’identità 1 la rimuove, imposta 213 e apre il nodo 103. La routine nativa applica anche lo scorrimento ai bordi durante il trascinamento. Il motore applica le soglie e i passi angolari osservati su un clock a 30 Hz.

Un valore negativo del volume nelle azioni ambientali usa il modulo del valore. `0x40bfb0` imposta un bit per la traccia e `0x4166b0` avvia quella nuova al volume richiesto, saltando la rampa iniziale.

A El Dorado l’interazione automatica in 22/1/1 chiama l’azione 56 dopo il dialogo, quando il flag 233 è attivo. `0x40ae75` usa l’azimut troncato e verifica l’intervallo inclusivo da 70° a 210°. L’azione 110 a `0x40b64c` prepara la selezione ambiente dalla stanza e dal nodo indicati. L’azione 114 a `0x40b677` applica la selezione preparata con la durata richiesta. L’azione 61 a `0x40afa2` aggiorna il numero di stanza senza caricare un nuovo panorama. In 22/3/28 imposta la stanza 4 prima dei segmenti 66–73 o 74–88, che appartengono alla tabella di movimento della stanza di arrivo. Lo stesso schema compare nei passaggi fra le stanze di Shangri-La.

In 22/4/16 i bersagli −231 e −232 avviano rispettivamente i segmenti 1011 e 1012 dopo aver impostato 257. Le identità corrispondenti provengono da Shangri-La. La 31 è disponibile tramite `109(31,289)` in 23/3/17 e la 32 tramite `109(32,295)` in 23/8/30.

L’azione 38 chiama `0x409a60` per aggiungere un’identità. Un valore a partire da 1000 usa il resto dopo la sottrazione di 1000 e lascia equipaggiata l’identità corrente. L’azione 40 chiama `0x409be0` per sostituire l’identità nello stesso posto del pannello, aggiornare i flag di disponibilità ed equipaggiare la nuova. In 21/6/108 il bersaglio −211 usa `40(11,17)` dopo il segmento 1013.

L’azione 14 imposta un’oscillazione sinusoidale della visuale a partire dai tre operandi. `0x404275` calcola la fase sul doppio dei tick di gioco e `0x411ad0` applica la fase, l’ampiezza e l’azimut a inclinazione e rollio. La proiezione con rollio è stata confrontata con la routine x86 su 22.680 combinazioni di coordinate e angoli, con tolleranza 0,002 pixel di origine.

## Spezzoni QuickTime e timer panoramico

L’azione 95 chiama `0x40cc60`. Il primo operando indica lo spezzone da usare per l’allineamento iniziale e zero salta l’allineamento. Il secondo indica lo spezzone riprodotto da `0x40eb00`. Il flag 23 viene azzerato durante la riproduzione e riportato a uno dopo. Il nodo e l’orientamento di fine spezzone restano gestiti dalle istruzioni successive. In 21/1/111 lo script usa `95(26,1007)` prima di `64(26)`. In 22/2/1500 usa `95(0,1046)` dopo aver verificato le quattro variabili del meccanismo del tempio.

L’azione 7 a `0x40a723` registra una sovrapposizione animata tramite `0x411f60`, con il parametro a +0x1a del record impostato a uno. Quando il fotogramma avanza oltre l’ultimo, `0x404833` azzera la variabile di attivazione tramite `0x4092b0`. Le immagini `EPnodes.arc` 1504–6504 della scena 504 hanno 18 fotogrammi a 15 Hz. Gli hotspot delle ruote attivano una di queste animazioni e attendono l’azzeramento della variabile mediante l’azione 85. A `0x40bc9e` Esc interrompe l’attesa e ferma la voce quando l’operando è 27.

L’azione 128 a `0x40b839` risolve il suono con `0x40a3d0` e chiama `0x4169a0` sul canale 6 a volume pieno. L’azione 127 a `0x40b80a` usa anche volume, angolo e intensità del bilanciamento stereo. `0x4169a0` ignora un riferimento mancante. Gli hotspot delle ruote di El Dorado riproducono il suono 1531 con l’azione 128. Lo script che apre la porta usa `127(1530,100,235,100)`.

La routine `0x40c380` legge il puntatore a +12 nel record della stanza e scorre record da 24 byte fino allo zero nella prima parola. La chiave a +22 seleziona lo spezzone. `0x40f8e0` sceglie il suffisso `walk.mov` per chiavi sotto 1000 e `anim.mov` da 1000. Le parole a +16 e +18 descrivono il primo e l’ultimo fotogramma incluso sul clock a 15 Hz. La riproduzione nativa applica un piccolo scarto d’inizio di 10 unità QuickTime. Il runtime usa gli indici di fotogramma del decoder condiviso ScummVM. Le parole a +4/+6 e +12/+14 forniscono gli angoli prima e dopo lo spezzone. La routine `0x40d6e0` interpreta anche valori angolari codificati. Quella variante e le transizioni in `TDwalk.mov` restano da verificare.

Il ciclo principale originale richiama `0x4090d0` durante l’esplorazione. A un nuovo secondo decrementa il flag 13, se positivo. La scansione di `0x409400` abilita i comandi automatici preceduti dal valore -1. Nel nodo 2/1/1 i comandi usano il flag 13 per avviare gli spezzoni 1001 e 1004. L’azione 19 con indice 43 rilascia anche lo stato d’interazione usato dall’interfaccia originale.

## Pannelli e coordinate delle interazioni

Il comando Salva 40008 raggiunge `0x41c344` e verifica il flag 30 prima di aprire il dialogo nativo. `0x41a730` scrive un blocco di 2.440 byte a partire da `0x4e3220` fra due operazioni di metadati. I campi a +16, +20 e +22 contengono gruppo, stanza e nodo. I due valori float a +24 e +28 sono inclinazione e azimut. L’intervallo da +392 fino a fine blocco contiene i 2.048 flag. `0x41a830` controlla la parola iniziale e ricarica il blocco. Il ciclo a `0x41a95d` ricostruisce le identità dai flag 52–96 con valore uno. Il ciclo a `0x41aa1a` ricostruisce l’elenco degli oggetti a partire dallo zero, selezionando tramite le tabelle dell’epoca i flag di acquisizione con valore uno. Dopo la preparazione del pannello, `0x41aa86` chiama la normale routine d’ingresso `0x408e70` con il gruppo, la stanza e il nodo salvati. Il collaudo in memoria verifica queste operazioni, gli angoli prima dell’ingresso e il rifiuto di un identificatore incompatibile. La persistenza ScummVM e il confronto con un salvataggio prodotto da una partita reale restano da realizzare.

La routine `0x419790` carica nell’atlante dell’interfaccia i membri 30 e 31 di `graph.arc` a (0, 0) e (0, 64). L’azione 146 copia i rettangoli di schermo Y=0–63 e Y=344–479 dalla superficie di composizione. Il motore disegna le due immagini base originali negli stessi rettangoli. Le sovrascritture dinamiche della superficie restano da implementare. L’azione 18 con indice 30 imposta il flag e chiama `EnableMenuItem` per l’identificatore 40008, che la risorsa MENU 101 associa al salvataggio.

La routine `0x411ca0` converte il puntatore in coordinate intere della texture tramite la proiezione inversa. La routine `0x40c6a0` verifica i rettangoli con il limite destro e inferiore escluso e gestisce quelli che attraversano la giunzione orizzontale. Il lettore ScummVM applica questa trasformazione nel rettangolo panoramico.

## Confronto ScummVM

Upstream ispezionato alla revisione `93e4d4f1c214a08fc50dc4847b918e7e63d531c1`. I moduli `pegasus` e `buried` sono dedicati ai giochi precedenti. `myst3` è un riferimento per panorama, gestione dei renderer e JPEG. Le classi comuni JPEG/BMP, QuickTime, Cinepak e AIFF sono candidate al riuso. La presenza dei decoder upstream non dimostra l'integrazione con i file GOG.

- [Compatibilità upstream](https://www.scummvm.org/compatibility/)
- [Revisione del codice upstream](https://github.com/scummvm/scummvm/tree/93e4d4f1c214a08fc50dc4847b918e7e63d531c1)

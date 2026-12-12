# Verifica

L’audit sul commit `60885a6` ha ripetuto con esito positivo la modalità 48 in Debug e Release, dai loghi originali fino a 2/1/310 dopo i titoli. Le 38 prove mirate dell’audit e i controlli aggiunti per le alternative di Shangri-La sono riepilogati in [AUDIT_PUZZLE.md](AUDIT_PUZZLE.md).

I parametri `--boot-param=58`–`63` verificano i sei ordini di consegna a partire dagli ultimi tratti già accessibili. Ogni esecuzione richiede tre messaggi `delivery order check` con l’epoca e la posizione attese e il ritorno a 2/1/310 dopo i titoli. I parametri 64–68 dividono il catalogo dei dialoghi in cinque gruppi. Le righe `dialogue catalogue audit` devono totalizzare 143 menu, 376 opzioni testuali e 31 comandi speciali. La modalità 69 verifica tre conversazioni facoltative con gli hotspot originali e controlla i flag delle risposte.

`--boot-param=70` verifica gli stati locali dei dialoghi del campione GOG inglese. La riga `dialogue state audit` deve riportare 25 interlocutori, 143 menu, 407 opzioni, 1.597 stati dei menu e 1.554 combinazioni di condizioni e oggetto in mano. La riga `dialogue opening audit` deve riportare 1.530 casi, con 622 prime visite, 868 ripetizioni e 40 risposte al cambio di oggetto. In modalità 69, la verifica aggiuntiva di El Dorado richiede anche il passaggio da tre oggetti affini, l’inversione delle prime due domande dell’oggetto 10 e l’indizio 235 dell’oggetto 14, conservato alla riapertura del dialogo.

`--boot-param=71` usa gli hotspot degli interlocutori 10 e 110 di El Dorado in 22/1/1 con gli oggetti 12, 13, 11, 9 e 14. Il log deve contenere cinque righe `El Dorado close-up dialogue`, una per ogni coppia di battute iniziali e ripetute. Il test verifica anche che l’inventario si blocchi in primo piano e si sblocchi quando si torna alla vista larga.

Le modalità 72 e 73 partono dal menu originale, selezionano Nuova partita e percorrono le tre epoche nella stessa sessione. Le scelte dei dialoghi passano attraverso gli hotspot, il menu delle risposte e i comandi d’inventario del motore. `tests/test_continuous_dialogues.ps1` avvia ogni modalità con un profilo temporaneo, associa le risposte attese al percorso e richiede tutti i 6.388 fotogrammi dei titoli, tre consegne e il rientro a 2/1/310. Accetta `-ScummVM`, `-GameData`, `-Mode 72` oppure `-Mode 73` e, facoltativamente, `-DllDirectory` e `-OutputDirectory`. Il video e l’audio usano SDL simulato, con sincronizzazione verticale disattivata.

Il 12 dicembre 2026 la modalità 48 sul commit `531d1d5` è terminata con esito positivo in Debug e Release. In ciascuna esecuzione il test è partito da Nuova partita, ha consegnato tutti e tre gli artefatti, ha risolto l’enigma finale e ha raggiunto la scena 2/1/310 dopo i titoli. I backend video e audio erano simulati. I log e gli slot 96 e 97 sono conservati localmente in `work/playthrough-2026-12-12`.

La build Release `f3e93c0` ha completato la stessa prova includendo entrambi i loghi e tutti i 3.133 fotogrammi dell’introduzione. Ha riprodotto tutti i 6.388 fotogrammi dei titoli senza salti o annullamenti. Il controllo dei punti di passaggio è terminato con codice zero. Il log e i due salvataggi sono nella sottocartella locale `release-opening`. La prova dell’installazione incompleta è passata in Debug e Release, sia con il primo archivio delle scene assente sia con il suo indice troncato.

`tests/test_incomplete_installation.ps1` usa gli stessi parametri di `tests/test_scummvm.ps1`. Avvia normalmente ScummVM su una copia temporanea che contiene l’eseguibile di riferimento e la grafica. Verifica prima il messaggio per `J3data/TDnodes.arc` mancante, poi quello per l’indice troncato di un archivio sintetico.

La modalità 56 controlla i pixel dell’etichetta dell’epoca e dell’elenco nel centro temporale 2/1/101. Aprendo il menu e rilasciando sopra una destinazione completata, l’elenco si chiude senza effettuare un salto. I collaudi dei viaggi usano il rilascio su una destinazione disponibile e mantengono una prova della selezione con due clic su una riga disabilitata. Nel panorama di rientro 2/1/100 la modalità 56 verifica il trascinamento sull’area priva di azioni e la rotazione orizzontale e verticale tramite le frecce della tastiera. Con dieci etichette sintetiche lunghe, controlla il rendering del pannello di dialogo e seleziona l’ultima opzione scorrendo con la tastiera.

La modalità 56 verifica anche l’apertura con T, il mantenimento del menu durante la ripetizione del tasto, la cornice originale della riga selezionata e la chiusura con Esc. Cattura la visuale in 21/2/9 e verifica che la miniatura compaia nel centro temporale. La modalità 53 seleziona la destinazione alterata con il mouse e quella intatta con T, freccia giù e Invio. Il percorso da tastiera salta la riga completata.

La modalità 18 confronta tutti i pixel di una miniatura temporale dopo il salvataggio e il caricamento. Carica anche una fixture della versione 2 priva di miniature e verifica il salto verso la destinazione ripristinata.

La modalità 55 esegue il ramo originale d’avvio, legge RedOrb.mov, Presto.mov e TDNIS_01.mov dalla cartella GOG e verifica che al menu sia visibile la mano caricata da `graph.arc`. Anche la modalità 50 verifica il puntatore. I loghi sono riprodotti a velocità normale e il collaudo accelera la decodifica dell’introduzione. Nel normale avvio tutti e tre i filmati usano il clock multimediale.

La modalità 56 verifica le 28 bitmap, il percorso bloccato e poi disponibile in 22/4/34, le due varianti della mano in base all’oggetto selezionato, il puntatore di panoramica e il ripristino al rilascio. Nel puzzle 3/1/10 sposta il mouse sugli hotspot originali delle cinque rotazioni e controlla la forma mostrata.

In 21/2/9 la modalità 56 verifica che il passaggio del puntatore mostri l’oggetto 7 senza equipaggiarlo, che il rilascio lo selezioni, che un secondo clic possa liberare la mano e che il rilascio sulla griglia equipaggi il travestimento 2. La modalità 54 confronta una riga di pixel del pulsante illuminato di Arthur con la bitmap decodificata e verifica l’avvio del suggerimento dopo il clic. Entrambe le modalità sono state provate in Debug e Release con i backend SDL simulati.

La modalità 2 controlla anche gli intervalli dei filmati nei record di stanza e nelle conversazioni. Per il campione GOG sono attesi 1.798 intervalli video e 16 di solo audio. In 29 intervalli il fotogramma finale coincide con il limite del file o lo supera. Il controllo verifica che l’inizio di ogni intervallo ricada nel file e ammette per le camminate lo scarto di un fotogramma previsto dal lettore.

Su un target GOG aggiunto a ScummVM, aggiungere `--boot-param=51 -d1` al comando di avvio per decodificare per intero le tracce video e audio dei MOV. Debug e Release hanno decodificato 167.348 fotogrammi nei 93 MOV con video e 432.249.092 campioni PCM in 108 tracce audio, comprese quelle che il gioco seleziona in alternativa. Il conteggio di fotogrammi, file e tracce coincide con le intestazioni lette tramite FFprobe. La prova verifica la decodifica integrale. La sincronizzazione percepibile di tutte le tracce audio resta da verificare.

La modalità 50 avvia il menu originale, verifica il comando selezionato dai tre hotspot per caricare, configurare e uscire, e conclude attraverso la richiesta di uscita di ScummVM. Dalla schermata informativa 2/1/310, la prova salva e ricarica lo stato in memoria, esegue il comando originale dello script 9304 e invia i tasti di annullamento e conferma alle finestre di ScummVM. La prova è passata in Debug e Release. Il caricamento di una partita panoramica è verificato separatamente dalla modalità 18.

La modalità 52 prepara la consegna di Shangri-La con il loto già in inventario. Lo stesso punto della scena passa dalla raccolta al dialogo quando il flag 113 è attivo. La prova usa il dialogo originale, verifica la selezione del loto e della mano vuota e consegna l’artefatto. Debug e Release hanno superato la prova.

La modalità 53 usa il pannello temporale con l’opzione dei filmati attiva. In Debug e Release decodifica 151 fotogrammi di `ED_flyby.mov` prima di arrivare a 12/1/28 e 151 fotogrammi di `EI_flyby.mov` prima di arrivare a 22/1/4. I due filmati sono riprodotti in tempo reale con il backend SDL di test.

La modalità 54 apre le opzioni e verifica i tre comportamenti di Arthur in una scena originale di Atlantide. Normal riproduce la notifica, Chatty avvia il commento, Quiet rimanda il suggerimento alla selezione manuale. La prova salva il suggerimento in attesa, lo ricarica e lo attiva dal pannello. Debug e Release hanno superato le modalità 54 e 18. La Release ha anche ripreso dal salvataggio effettivo della seconda consegna scritto nel formato precedente.

La modalità 47 parte dal centro temporale con due consegne e la destinazione 23/3/17 predisposte. Il test esegue le interazioni originali per ottenere 38, 35, 40 e 36, risolvere i tunnel, arrivare alle ruote, aprire tutte e sei le porte e ottenere la 41. Prosegue con la consegna di Shangri-La, l’enigma conclusivo e il ritorno alla schermata informativa dopo i titoli. Debug e Release hanno superato la prova. Il test accelera i segmenti video nelle camminate e nei dialoghi. La verifica della sincronizzazione usa prove a velocità normale.

La modalità 22 verifica i quattro bersagli di sblocco della ruota bloccata di Shangri-La nella scena 23/6/23. Esegue i tre rami alternativi usando la griglia del JumpSuit e il trascinamento sull’hotspot. Controlla che il blocco sia rimosso e che il puzzle resti da risolvere. Dopo il quarto sblocco completa la sequenza e controlla la ricompensa.

La modalità 57 raccoglie e seleziona gli oggetti 9, 11, 12 e 17 partendo dalle scene GOG. Per l’oggetto 9 verifica anche il blocco dell’inventario e percorre l’uscita originale prima di selezionarlo. Le modalità 22 e 57 sono passate in Debug e Release. La matrice dei puzzle è in [AUDIT_PUZZLE.md](AUDIT_PUZZLE.md).

Per la partita da Nuova partita, usare `tests/test_scummvm.ps1 -FullPlaythrough` con i consueti parametri della build e della cartella GOG. Il test avvia la modalità 48 da un profilo temporaneo e richiede entrambi i loghi e l’introduzione, le tre consegne in ordine, i titoli e il ritorno a 2/1/310 nella stessa esecuzione. Registra due salvataggi ScummVM dopo le prime consegne. Per proseguire da uno di essi, usare lo stesso profilo e percorso dei salvataggi con `--boot-param=49 --save-slot=96` dopo El Dorado oppure `--boot-param=49 --save-slot=97` dopo Atlantide.

In Release il percorso da Nuova partita ha scritto i due salvataggi dopo le consegne. Il collaudo separato ha ricaricato lo slot 97 del percorso, mantenuto identità, oggetti e variabili narrative, consegnato il terzo artefatto e raggiunto i titoli. Entrambe le prove usano input riproducibili attraverso i normali gestori degli hotspot e dei pannelli.

La modalità 40 parte da 23/5/2. Usa gli hotspot che impostano gli indizi 1667, 1671 e 276, raccoglie e seleziona il loto prima della scena con inventario bloccato, apre il passaggio del villaggio e ottiene la 36 tramite uno scambio dopo la visita al palazzo. La modalità 43 parte dal prigioniero con la liberazione della guardia già registrata e usa i traghetti originali per ottenerne l’identità 19 e raggiungere la guida. Entrambe le prove sono passate in Release.

Le modalità 36 e 38 verificano in Debug e Release le acquisizioni di 36 e 40. La modalità 36 raccoglie l’oggetto 18, usa il dialogo del palazzo con gli indizi già ottenuti e scambia la 35 con la 36. La modalità 38 acquisisce la 19 a 21/2/11 con la liberazione della guardia già registrata, viaggia con il pannello a 23/2/5 e la scambia con la 40. Il filmato finisce al fotogramma 222 e lo script prosegue fino all’acquisizione.

La modalità 37 parte da 23/8/33 con l’identità 17 disponibile. La usa nel tunnel, percorre gli hotspot fino alla cattura della 37 a 23/3/17 e torna a 23/3/11 per scambiarla con la 38. Debug e Release hanno completato il percorso.

La modalità 42 parte da 21/6/106 con le identità 12 e 13 disponibili e con il rientro a Shangri-La già registrato come 23/3/17. Legge il bersaglio originale a 21/6/108 e trasforma la 12 in 18, conservando la 13. Usa il pannello del tempo e cammina dal nodo salvato al tunnel in 23/8/33. Lo scambio della 18 restituisce la 12 e permette di acquisire la 37, poi la 38 nella stessa sessione. Debug e Release hanno superato la prova.

La modalità 32 parte da 21/1/10 con l’uso della 6 e gli accessi temporali già registrati. Il giocatore ottiene la 26 in El Dorado e la scambia con la 8 ad Atlantide. Acquisisce la 11 e la 12, trasforma la 11 in 13 e sceglie Shangri-La con il pannello mentre El Dorado è disponibile. Cattura la 31 a Shangri-La e torna alla posizione 22/3/12 registrata durante il primo passaggio. La prova risolve il percorso di El Dorado e consegna l’artefatto. Debug e Release hanno superato la prova.

La modalità 39 parte da 21/1/18 con gli oggetti necessari e le identità 2 e 4 disponibili. Prende i traghetti originali, apre il passaggio tra le rocce attraverso i colloqui con il prigioniero, la guardia e Arthur, svuota i canali con la 2 e raggiunge la consegna da 21/6/206. Debug e Release hanno completato il percorso. La modalità 34 esegue la stessa prova partendo dalla fermata del traghetto sull’isola.

La modalità 46 parte da 23/7/4 con il cancello risolto, l’identità 39 già ottenuta e le orientazioni lasciate dalla modalità 26. Verifica il tragitto di ritorno, le rotazioni di accesso al balcone, lo scambio richiesto dalle ruote e l’apertura delle prime due porte. Il log Release ha registrato l’arrivo a 23/6/14 e la chiusura regolare del motore. Il primo verificatore locale cercava un testo diverso da quello emesso dal motore. La suite usa ora il testo verificato.

La modalità 35 parte da 22/1/14 con accesso al tempio di El Dorado e prepara due destinazioni temporali, 21/7/9 e 23/6/14. Dalla prima scena raccoglie tre artefatti e li consegna nell’ordine El Dorado, Atlantide, Shangri-La. Usa il pannello temporale per i due ritorni e verifica le tre consegne nello stesso stato di gioco. La terza consegna apre direttamente 3/1/9. La prova ruota le tre forme, attiva il comando di collocamento e raggiunge 2/1/310 dopo i titoli di coda. Debug e Release hanno superato la prova.

Da PowerShell, nella directory del repository, con Python 3.11 o successivo:

```powershell
py -3 -m unittest discover -s tests -v
py -3 tools/archive_audit.py 'C:\Program Files (x86)\GOG Galaxy\Games\Journeyman Project 3'
py -3 -m tools.script_audit 'C:\Program Files (x86)\GOG Galaxy\Games\Journeyman Project 3\Legacy.exe'
```

I sei test sintetici verificano gli indici BMP e JPEG, il rifiuto di range fuori file o sovrapposti, nonché marcatori alterati, code, indici troncati e installazioni incomplete. Il comando produce JSON. Il codice di uscita 0 indica che i due file da identificare erano leggibili e i 25 archivi attesi erano strutturalmente conformi. Il campo `matches_reference` attesta separatamente ciascuna corrispondenza SHA-256 e dimensione. Il codice 1 segnala errori di lettura o validazione. Il codice 2 segnala una directory non valida o un errore a livello di scansione.

Sul campione GOG sono stati letti 25 archivi e convalidati 1.250 intervalli. Tutte le immagini sono state caricate in memoria con Pillow 11.3.0 e `tools.archive_audit.iter_members`. Nessun file è stato estratto. FFprobe 9.0.2 ha identificato i flussi di 895 dei 896 file audio/video. Questo è un controllo del contenitore e dei codec identificati, non una verifica di riproduzione o sincronizzazione.

Tre test aggiuntivi coprono chiavi di nodo raggruppate, azioni di lunghezza variabile, flussi troncati ed eseguibili con digest diverso. Il controllo GOG dei flussi produce 25 stream, 626 record di nodo, 868 condizioni, 1.713 voci di interazione e 4.832 intestazioni di azione. Il codice di uscita 2 del controllo indica un errore di lettura, di formato o di identificazione.

### Confronto con il codice x86

Precondizione facoltativa per il confronto: Python con `pefile==2024.8.26` e `unicorn==2.1.4`, disponibili ad esempio in un ambiente virtuale. Comando dalla radice del progetto:

```powershell
py -3 -c "import sys, runpy; sys.argv[0]='tests/compare_native_conditions.py'; runpy.run_path(sys.argv[0],run_name='__main__')" 'C:\Program Files (x86)\GOG Galaxy\Games\Journeyman Project 3\Legacy.exe'
```

L'emulatore legge il campione GOG, carica la routine di confronto, la tabella di salti e le sei piccole routine delle variabili calcolate. Sono stati superati 1.241.517 confronti ordinari e 4.608 calcolati. I test calcolati usano una tabella sintetica al posto della risposta Windows e due campi di stato sintetici. La suite standard include cinque test aggiuntivi per il valutatore, per un totale di 14.

Con le stesse dipendenze si può verificare anche la dissolvenza bianca utilizzata dall’originale.

```powershell
py -3 -c "import sys, runpy; sys.argv[0]='tests/compare_native_white_fade.py'; runpy.run_path(sys.argv[0],run_name='__main__')" 'C:\Program Files (x86)\GOG Galaxy\Games\Journeyman Project 3\Legacy.exe'
```

La prova confronta 589.824 combinazioni di pixel RGB565 e percentuale e controlla i livelli resi dalle due chiamate originali alla routine. Sostituisce DirectDraw e l’orologio con fixture sintetiche. Lo stesso calcolo RGB565 è usato nel rientro panoramico in ScummVM.

```powershell
py -3 -c "import sys, runpy; sys.argv[0]='tests/compare_native_walk_stops.py'; runpy.run_path(sys.argv[0],run_name='__main__')" 'C:\Program Files (x86)\GOG Galaxy\Games\Journeyman Project 3\Legacy.exe'
```

La prova isolata delle soste condizionali confronta 228 casi della routine originale in 12 stanze con 15 regole. Sostituisce la selezione della stanza e propone combinazioni sintetiche di stato, oggetto selezionato e nodo di arrivo. Il collaudo ScummVM controlla separatamente che vengano caricate tutte le 15 regole.

```powershell
py -3 -c "import sys, runpy; sys.argv[0]='tests/compare_native_panorama.py'; runpy.run_path(sys.argv[0],run_name='__main__')" 'C:\Program Files (x86)\GOG Galaxy\Games\Journeyman Project 3\Legacy.exe'
```

La prova panoramica confronta 113.400 punti con `0x41ddb0`, costruendo cinque rotazioni della sfera con `0x41da40`. La tolleranza è di 0,002 pixel di origine lungo il parallelo e il meridiano. Il controllo C++ in modalità 1 verifica anche la trasformazione inversa e il puntamento di un hotspot dopo la rotazione.

```powershell
py -3 -c "import sys, runpy; sys.argv[0]='tests/compare_native_save_layout.py'; runpy.run_path(sys.argv[0],run_name='__main__')" 'C:\Program Files (x86)\GOG Galaxy\Games\Journeyman Project 3\Legacy.exe'
```

Il controllo del salvataggio nativo esegue `0x41a730` e `0x41a830` con dati sintetici e intercetta `WriteFile` e `ReadFile` in memoria. Verifica la scrittura e il ripristino del blocco di 2.440 byte con 2.048 flag, posizione e angoli. Verifica la ricostruzione delle identità e dell’inventario, gli argomenti passati all’ingresso della scena, il riuso delle coordinate e dell’oggetto selezionato al salto successivo e il rifiuto di un identificatore incompatibile. I metadati esterni al blocco restano fuori dalla prova.

La prova ScummVM `--boot-param=18` scrive nello slot 98 della cartella temporanea. Usa una scena GOG in 23/3/15 e verifica posizione, angoli, identità, inventario e flag dopo un cambio di scena. Verifica inoltre il rifiuto di un file troncato e il salto effettivo alla destinazione salvata 22/3/12. Una prova separata con `--save-slot=98` verifica il ripristino diretto all’avvio.

### Build ScummVM su Windows

Checkout ScummVM `93e4d4f1c214a08fc50dc4847b918e7e63d531c1`. Copiare `engines/journeyman3` nella directory `engines` del checkout di prova e applicare `patches/scummvm-cinepak-trailer.patch` e `patches/scummvm-quicktime-track-enabled.patch` dalla radice del checkout ScummVM con `git apply` e i percorsi assoluti. Da MSYS2 in modalità MINGW64, in una directory di build accanto a `scummvm`:

```bash
CXX=g++ ../scummvm/configure --host=x86_64-w64-mingw32 --disable-all-engines \
  --enable-engine=journeyman3 --disable-detection-full --with-jpeg-prefix="$JPEG_PREFIX" --enable-debug
make -j 8 AR="ar cr" RANLIB=ranlib STRIP=strip WINDRES=windres
```

Per Release, configurare una seconda directory con `--disable-debug --enable-release-mode` al posto di `--enable-debug`. `JPEG_PREFIX` indica una directory con `include/jpeglib.h` e `lib/libjpeg.a` per MinGW64. Il collaudo ha usato GCC 16.2, SDL2 2.32.10 e libjpeg-turbo 3.2.0.

Test in PowerShell 7.7:

```powershell
./tests/test_scummvm.ps1 -ScummVM 'work/build-debug/scummvm.exe' -GameData 'C:\Program Files (x86)\GOG Galaxy\Games\Journeyman Project 3' -DllDirectory 'C:\msys64\mingw64\bin'
./tests/test_scummvm.ps1 -ScummVM 'work/build-release/scummvm.exe' -GameData 'C:\Program Files (x86)\GOG Galaxy\Games\Journeyman Project 3' -DllDirectory 'C:\msys64\mingw64\bin'
```

Dopo l’attivazione di Arthur, `--boot-param=4` usa il puntatore per trovare l’hotspot di cammino. Il test richiede 325 fotogrammi di `ASwalk.mov` (477–801), le due voci originali e 176 fotogrammi di `ASanim.mov` (1146–1321). Tre tentativi esercitano l’acquisizione dell’identità 0. Un clic con rilascio sul personaggio e un rilascio fuori dal pannello devono ripristinare il flag 138. Il rilascio nel pannello deve lasciare spento il flag 138, attivare il flag 52, equipaggiare l’identità 0 e caricare il ritratto originale.

Lo stesso test percorre per intero i record 1–2 di `ASwalk.mov`, poi rilascia il pulsante in tre camminate verso i nodi 4, 5 e 6 e verifica rispettivamente 91, 58 e 18 fotogrammi. Il record 17 porta al bersaglio 11/1/10. Un clic sul bersaglio, un clic sulla miniatura e un rilascio fuori dal bersaglio devono lasciare disponibile l’identità. Trascinando la miniatura sul bersaglio si avviano il record 21 e il segmento 1005. Il collaudo verifica tutti i 218 fotogrammi del segmento, il nodo 11/1/14 e la rimozione dell’identità.

Il test controlla inoltre che l’azione 67 orienti la vista a 0° e 51° in 11/1/10. Da 11/1/14 percorre 94 fotogrammi di `ASwalk.mov` (1016–1109) e 104 di `ASanim.mov` (0–103). Nel percorso circolare, un rilascio sulla sequenza 31–34 riproduce i primi 12 fotogrammi fino a 11/1/18. Nella direzione inversa il test avvia il quarto record dell’intervallo 35–38. Il rilascio si ferma al primo nodo disponibile, dopo i 10 fotogrammi effettivi del record 38. Il segmento 1002 riproduce 140 fotogrammi e porta a 11/1/22. Un collaudo mirato in Release ha mantenuto il pulsante oltre il record 38 e ha riprodotto 28 fotogrammi totali, compresi i 18 del record 35 dopo il ritorno all’inizio del percorso.

Il percorso continua con il primo rientro in 2/1/100. Il controllo richiede i 560 fotogrammi disponibili del segmento 1011 e almeno 38.500 ms di riproduzione, la transizione con l’effetto 1055, le voci 1125, 1091 e 1092 e tutti i 230 fotogrammi di `Art2.mov`. Alla fine il contatore dei rientri deve valere 1 e lo script deve aver liberato l’input.

La verifica della seconda destinazione usa il gestore normale del mouse. Apre il pannello, verifica che il primo slot sia inerte, riapre il pannello e sceglie il secondo slot. L’arrivo deve avere coordinate 12/1/28, inclinazione 0° e rotazione 0°. Il nodo deve avviare e completare la voce 1158 (`EDS01.aif`).

La verifica della seconda identità preme la leva in 12/1/28, attende la voce 1162 e riproduce rispettivamente 25, 143 e 55 fotogrammi dei segmenti 1001–1003 di `EDanim.mov`. In 12/1/30 il test trascina l’identità 24 nel pannello e controlla la disponibilità, l’identità attiva, il ritratto e il flag 143. Controlla inoltre che il mixer abbia avviato il suono intermittente 1044.

La prova acquisisce poi l’identità 25 a 12/1/12 mentre la 24 resta disponibile. Trascina la 24 e poi la 25 sui rispettivi bersagli. Dopo il primo trascinamento rimane equipaggiata la 25. Dopo il secondo il pannello si svuota. Il secondo rientro riproduce i segmenti 1006, 1009 e 1010 di `EDanim.mov`, quindi le voci 1096, 1093 e 1094 e i 194 fotogrammi di `Art3.mov`. Lo slot 1 deve risultare disabilitato e il contatore dei rientri deve valere 2.

Il collaudo di Shangri-La verifica che i primi due slot risultino disabilitati. Seleziona il terzo, osserva un lampo con l’intensità prescritta in 13/1/2, richiede tutti i 25 fotogrammi del percorso scelto dai flag e acquisisce le identità 29 e 30 in 13/1/1.

Il percorso usa i due travestimenti sui bersagli in 13/1/5 e 13/1/11 e prosegue fino al nodo 15. Il terzo rientro verifica i 111 e i 534 fotogrammi disponibili dei segmenti 1008–1009 di `SAanim.mov`, la coda audio, l’attivazione della traccia opzionale e il resoconto di Arthur con la voce 1095 e i 352 fotogrammi di `Art4.mov`. La partenza panoramica porta al filmato 7. Il collaudo accelera la decodifica dei suoi 7.399 fotogrammi e verifica che lo script abiliti le tre destinazioni successive in 2/1/101.

Il primo slot della nuova fase conduce a 21/3/7. La traccia 1010 deve essere attiva con i livelli stereo di prova 255 e 237 all’orientamento di arrivo. In 21/3/8 il flag 209 resta spento fuori dall’inquadratura e si accende quando entrambi i punti dello script diventano visibili. Il test usa l’identità 1 e prosegue a 21/3/103. Con l’azione 69, il rilascio del mouse riproduce 23 fotogrammi fino a 21/3/102 e la pressione mantenuta presenta i successivi 45 fino a 21/3/105.

Il collaudo richiede quattro dissolvenze bianche di partenza. Una viene avviata direttamente dallo script. Le altre accompagnano le selezioni valide nel pannello.

Dopo aver raccolto l’oggetto 20 nel primo panorama, il test apre l’inventario, lo seleziona con il puntatore, verifica il flag 45 e l’anteprima originale, quindi seleziona nuovamente l’oggetto 0. Una prova mirata Debug ha popolato due righe con dati di prova e ha selezionato l’oggetto 7 dalla prima riga visibile.

La modalità 1 carica 25 interlocutori, 143 menu e 407 opzioni originali. Una prova mirata Release in 21/7/15 rende disponibile l’oggetto 7 e lo seleziona nel pannello. Il clic nella scena avvia l’interlocutore 106. Tre clic riproducono l’apertura 520 e le risposte 529, 545 e 530, compresa l’azione che scrive il flag 183.

Una prova mirata Release avvia la conversazione 3 in 21/7/1 con l’oggetto 7 selezionato dall’inventario. Le opzioni 450 e 458 richiamano i segmenti originali da 2001 in `AWanim.mov` e da 1001 in `ADanim.mov`. Il test attende le voci 1402 e 1407, verifica il nodo 21/2/19 e controlla che il flag di dialogo sia azzerato. Questa prova prepara lo stato iniziale per isolare il traghettatore.

Il controllo `--boot-param=7` parte dal molo 21/2/9. Raccoglie l’oggetto 7 e si ferma in 21/2/8 per catturare l’identità 2. Recupera l’oggetto 8 in 21/2/12, lo seleziona e torna al molo, dove ottiene l’identità 4 dalla risposta 565 all’opzione 556. Seleziona poi l’oggetto 7 in 21/2/7. Raccoglie l’oggetto 3 in 21/2/18 e verifica le rotazioni a 21/2/10 e 21/2/20. Durante il dialogo con il traghettatore seleziona l’opzione testuale 452 e trascina l’identità 4 sul bersaglio, attivando la risposta 457. Verifica le voci 1402 e 1407, l’arrivo a 21/7/1 e la disponibilità dell’identità 2 per il seguito.

La modalità 7 è passata in Debug e Release. La modalità 4 richiama lo stesso percorso alla fine del viaggio dal menu fino al molo, conservando inventario, identità e flag. Debug e Release hanno completato la suite al commit `906b462`, quando il percorso continuo si fermava al molo. La modalità 21 prepara l’arrivo del primo traghetto con l’oggetto 7 selezionabile e la voce 1402 già riprodotta. Segue il dialogo con la guida in 21/4/2 e le tratte che abilitano l’arrivo in città. In 21/1/8 la prova raccoglie l’oggetto 1 e cattura l’identità 5. I flag 164, 171 e 185 provengono dalle impostazioni di Nuova partita presenti nel PE. Con lo stesso stato il collaudo raggiunge 21/1/120, usa la 5 per ottenere la 6, completa i dialoghi con gli oggetti 1 e 2 e torna a 21/1/10 dopo aver usato la 6 sul bersaglio in 21/1/112. Con gli slot temporali di Atlantide ed El Dorado abilitati, il collaudo prosegue con il viaggio a El Dorado e il ritorno ad Atlantide fino all’identità 8. Una prova Release distinta ha proseguito a 21/7/15 senza ricaricare la scena. Dopo le opzioni 525, 538 e 526, gli script hanno impostato 183 e azzerato il flag di dialogo 14.

Due prove mirate Release isolano la diramazione successiva. La prima prepara il flag 183 in 21/7/15, torna al traghettatore e sceglie 453 e 458. Verifica l’arrivo in 21/1/1 dopo lo spezzone 1001 e i due successivi di `APanim.mov`, fino al fotogramma 280. La seconda parte da 21/1/1 e raggiunge 21/1/8 con i segmenti 1–2, 3–6 e il ramo 19 dell’azione 66. Verifica il flag 182 e la raccolta dell’oggetto 1 con l’hotspot originale.

In una prova Release in 21/4/2 il bersaglio 99 accetta l’identità 10 e respinge la 12. Il rilascio dell’identità 6 durante la conversazione 4 la consuma e imposta 166. Un’altra prova Release parte da 21/7/1, usa le opzioni del traghettatore 451 e 458, raccoglie l’oggetto 4 in 21/4/2 e usa la risposta 467 per impostare 166. La stessa prova prepara l’ingresso in 21/1/8 con lo stato ottenuto, riproduce il segmento 1002 e cattura l’identità 5.

La prova mirata del trascinamento in 21/3/3 controlla un rilascio a vuoto e un rilascio valido senza aver acquisito prima l’identità 1. Il secondo esegue lo script del bersaglio, arriva a 21/3/103, imposta il flag 213 e lascia l’identità 1 consumata. Un’altra prova verifica la distinzione tra il bersaglio e il passaggio pedonale che condividono il segmento 21 di `ASwalk.mov`.

La modalità 8 è passata in Debug e Release. Parte da 21/1/8 con il flag 166 preparato, cattura l’identità 5 e segue gli spostamenti fino al nodo piano 21/1/120. Il rilascio sul bersaglio originale riproduce il segmento 1028, imposta 1788 e sostituisce l’identità 5 con la 6 nel pannello.

La stessa prova raccoglie l’oggetto 1 in 21/1/8 e, dopo l’uscita 1023 dal nodo piano, raccoglie l’oggetto 2 in 21/1/20. Passa per 21/1/19 per selezionare l’oggetto 1 e ritorna al dialogo 2, dove verifica i segmenti 378, 398 e 399 di `APDO.mov`, il ripristino dei flag 189 e 190 e l’identità 6 ancora equipaggiata. La prova estesa è passata in Debug e Release.

La prova continua selezionando l’oggetto 2 in 21/1/19 e raggiungendo 21/1/9 dal segmento 11 di `APwalk.mov`. Con il flag iniziale 185 attivo, l’opzione 359 mostra il sottomenu. La risposta 369 libera l’inventario e azzera 185 e 187. Entrambe le build hanno riprodotto i segmenti 353, 364 e 373 di `APDP.mov` e confermato il nuovo stato della scena.

La modalità 8 raggiunge poi il bersaglio in 21/1/112 attraverso i sottoscript 9011 e 11111. Il rilascio usa l’identità 6, azzera 171 e imposta 173. In Debug e Release il rientro ha riprodotto i 30 fotogrammi del segmento 1007 di `APanim.mov` con l’azione 95 e i 36 fotogrammi del segmento 26 di `APwalk.mov`, fino a 21/1/10.

La modalità 15 parte da 21/1/10 con il flag 173 preparato come al termine della modalità 8. Il pannello temporale porta alla destinazione originale 22/1/4 e memorizza il punto di partenza. Il collaudo percorre le stanze fino a 22/3/12, usa la vista piana per catturare l’identità 26 e torna ad Atlantide dal pannello temporale. Il rilascio del travestimento in 21/1/112 e i sottoscript 10111, 9000 e 9112 consentono di acquisire l’identità 8. In 21/1/111 il sottoscript 10011 permette di catturare la 11 e assegna anche la 12. Il test raggiunge 21/1/18, trasforma la 11 in 13 e verifica che la 12 resti disponibile. La prova è passata in Debug e Release.

La modalità 14 parte da 23/5/2, la posizione di arrivo di Shangri-La indicata dalla tabella originale, con gli slot temporali e i flag iniziali preparati. Attraversa 23/5/19 e 23/3/4 e raggiunge il panorama 15 attraverso le camminate circolari. Da lì segue i controlli della modalità 13, poi prosegue con il dialogo della modalità 11. Da 22/4/31 torna a 22/1/1 con i passaggi originali, conserva l’oggetto 14 e il flag 235 e usa il percorso della modalità 10 fino all’identità 16. Seleziona la mano vuota dal pannello e segue il percorso della modalità 17 fino alla consegna dell’artefatto. Il collaudo esegue tutto il tragitto nella stessa sessione e ha superato la prova in Debug e Release.

La modalità 13 parte da 23/3/15 con gli slot temporali e i flag di cattura preparati. Raggiunge il panorama 17, cattura l’identità 31 e usa il pannello per viaggiare a 22/1/4. Raccoglie e seleziona l’oggetto 10. Seguendo i passaggi tra le stanze raggiunge 22/4/16, rilascia l’identità 31 sul bersaglio originale e usa lo spezzone 1011 di `EAanim.mov`. Il viaggio prosegue fino al nodo 22/4/32 con l’oggetto 10 ancora selezionato. Il percorso è passato in Debug e Release.

La modalità 11 parte da 22/4/32 con l’oggetto 10 selezionato. Raccoglie l’oggetto 13 dall’hotspot che copre l’interlocutore 13 e apre il dialogo. Il test usa il rettangolo del record originale 974 per trascinare l’oggetto 14 nell’inventario, quindi percorre le risposte fino all’opzione 1000, che imposta 235. Al nodo 22/4/31 seleziona l’oggetto 14 dal pannello.

La modalità 10 parte da 22/1/1 con l’oggetto 14 selezionato e il flag 235 preparato. Raccoglie l’oggetto 10 dall’hotspot che copre l’interlocutore, quindi sceglie 853, 856 e 854 nel dialogo. La risposta 846 concede l’identità 27 senza equipaggiarla. Il collaudo attraversa le tre stanze con i passaggi originali, usa l’identità sul bersaglio in 22/2/501 e raggiunge 22/2/4 con il meccanismo pronto. La suite prosegue con la prova delle ruote e segue lo stesso stato fino all’identità 16. Questo percorso continuo è passato in Debug e Release. Il tragitto da 22/4/31 a 22/1/1 resta da inserire fra le due prove.

La modalità 9 parte da 22/2/4 con il meccanismo pronto. Attraversa la sala e aziona tutte e quattro le ruote tramite gli hotspot originali. Ogni clic avvia il suono 1531 e attende la fine dell’animazione. La combinazione (4, 4, 3, 3) attiva il sottoscript 1500, riproduce i 54 fotogrammi dello spezzone 1046 di `EPanim.mov` e imposta i flag 236 e 237. La combinazione (1, 5, 3, 5) avvia il suono direzionale 1530 e apre la porta verso 22/2/108. Il test raggiunge poi 22/1/14 attraverso i passaggi tra le stanze e cattura l’identità 16 con il trascinamento previsto dal gioco. Il percorso e la cattura sono stati verificati in Debug e Release.

Una prova mirata con stato preparato a Shangri-La ha verificato che l’azione 128 prosegue se manca il suono opzionale 1216. Nell’installazione GOG provata il file `sr_chort.aif` non è disponibile.

La modalità 16 carica i sei effetti reversibili e le tre strisce indicizzate direttamente dai comandi originali di 3/1/10. Verifica entrambi i versi, la cancellazione del flag al termine e la selezione del fotogramma indicizzato. La modalità parte dalla consegna 2/1/110 con il contatore degli artefatti preparato a tre. Esegue gli script di arrivo in 3/1/9 e 3/1/10, riproduce gli spezzoni 1001 e 1002, verifica tutte le 1.728 combinazioni con l’azione 169 e trova sei corrispondenze. Ripristina la configurazione iniziale 4, 7 e 10, ruota tutte e tre le forme usando i comandi originali e colloca l’ultima tramite il suo hotspot. Debug e Release hanno superato la prova. Lo script cattura l’anteprima, riproduce lo spezzone 1003 e passa a 3/1/20. Verifica 2.907 fotogrammi di `TXNIS_12.mov` e 6.388 di `TXNIS_13.mov` e il ritorno alla scena 2/1/310. I filmati narrativi sono accelerati. Gli spezzoni TXanim usano il normale clock audio.

La modalità 17 parte da 22/1/14 con la porta già aperta. Cattura l’identità 16 e torna al tempio. Il flag 246 vale uno e abilita gli spezzoni 36–39 da 22/3/23 verso 22/2/101. Da lì il test torna a 22/2/501, riprende l’identità 27 e raggiunge 22/2/201, poi segue gli spezzoni originali fino alla vista dell’artefatto 22/2/519. Il trascinamento sull’area del JumpSuit raccoglie l’artefatto, incrementa il contatore a uno e richiama la consegna in 2/1/110. La consegna consuma la relativa identità, torna a 2/1/101 e conserva la destinazione 22/2/219 con azimut 270° per la prossima visita.

La modalità 19 parte da 23/6/20 con il flag 342 impostato dallo script di avvio originale. Acquisisce l’identità 41 in 23/6/21 e usa gli hotspot per tornare attraverso le stanze 6, 4 e 1 a 23/5/5. Raccoglie il loto e apre il dialogo con l’interlocutore 16. Il test seleziona il loto dalla griglia, verifica la risposta 626 alla scelta 620 e torna alla mano vuota dalla stessa griglia. Quindi seleziona 621 e verifica l’assegnazione dell’artefatto durante la risposta 625. Lo script incrementa il contatore a uno, registra 23/5/5 come destinazione di ritorno e consegna l’artefatto in 2/1/110 prima di tornare a 2/1/101.

La modalità 22 prepara l’identità 13 in 23/6/23. Il collaudo la trascina sul bersaglio originale, ruota sei ruote con il mouse e cattura l’identità 33. Debug e Release riproducono tutti i 73 fotogrammi per ogni rotazione e selezionano le piste audio 7, 2, 1, 4, 5 e 3 nell’ordine previsto.

La modalità 23 parte da 23/5/2, usa le orientazioni iniziali dei tunnel dallo script di avvio e prepara l’identità 13 ottenuta ad Atlantide. Attraversa i tunnel da 23/8/33 a 23/8/32, raggiunge 23/6/23 e prosegue con la prova delle ruote fino alla cattura della 33. La modalità è passata in Debug e Release.

La modalità 25 ripete il percorso della modalità 14 dalla posizione di ritorno 22/3/12, salvata durante la prima visita per ottenere l’identità 26. Da lì il test torna al mercato per l’oggetto 10 e prosegue nella stessa sessione fino alla consegna e al salvataggio di 22/2/219. La modalità è passata in Debug e Release.

La modalità 27 parte da 23/5/2 con la 13 disponibile e lo stato iniziale dei tunnel. Durante la deviazione raggiunge il balcone e cattura la 32, la scambia con la 34, poi riprende il percorso delle ruote fino alla 33. Usa i due travestimenti sulle prime porte e verifica i flag 336 e 337 e i consumi delle identità. Debug e Release arrivano entrambi a 23/6/14.

La modalità 24 parte da 23/8/815 con le orientazioni 312 e 315 attive. Il clic sul comando ruota il tunnel, ricarica il panorama tramite l’azione 72 e attiva 302 e 272 nel sottoscript 9100. Il collaudo attraversa i tunnel con l’orientazione ottenuta, raggiunge 23/7/4 e cattura l’identità 39. La modalità è passata in Debug e Release.

La modalità 26 usa le orientazioni di Nuova partita e percorre Shangri-La da 23/5/2. Cinque rotazioni, effettuate attraverso i comandi dei tunnel, portano lo script ad aprire il cancello. Il collaudo prosegue fino alla cattura dell’identità 39 senza reinizializzare la scena o impostare i flag di soluzione. La modalità è passata in Debug e Release.

La modalità 20 parte da 21/5/1 con l’identità 2 disponibile. Attraversa la stanza 6 e usa l’identità sul bersaglio in 21/6/106. L’azione 94 riproduce lo spezzone 1007 e avvia la dissolvenza ambiente al fotogramma assoluto 676. Il trascinamento raccoglie l’artefatto in 21/6/206. Alla consegna lo script consuma l’identità dell’artefatto, torna a 2/1/101 e conserva 21/6/106 con azimut 128°.

La modalità 28 parte da 21/7/9 con il percorso tra le rocce già aperto, i canali asciutti, l’oggetto 8 e l’identità 2 disponibili. Verifica prima il rilascio della corda fuori dal bersaglio, poi ruota la vista trascinando e la aggancia. Attraversa la passerella, apre il tempio con l’oggetto 8, ottiene e usa l’identità 21 e prosegue con il percorso della modalità 20 fino alla consegna. Debug e Release hanno superato la prova. La modalità 12 verifica anche gli alias di ingresso originali che portano a 23/1/2 e 23/3/4.

La modalità 29 parte da 21/2/12 con Arthur attivo e il flag 195 già impostato come dopo i due colloqui precedenti. Raccoglie gli oggetti 8 e 7 nel mondo, parla all’interlocutore 7 e verifica lo spezzone 567. Il successivo aggiornamento panoramico interpreta la regola di Arthur, riproduce la voce 1234 e attiva il flag 196. Dopo l’ascolto il controllo ripete l’aggiornamento e verifica che la voce non ricominci. Debug e Release hanno superato la prova.

La modalità 30 prepara la visita alla guida in 21/4/1 con le rocce già aperte e i canali pieni. Parte con gli oggetti 2, 7 e 8 e l’identità 2. Usa l’oggetto 2 con la guida, seleziona 468 e prende il traghetto che termina in 21/6/2. Usa l’identità 2 per svuotare i canali in 21/6/6, torna all’isola in traghetto e raggiunge la consegna attraverso il percorso della modalità 28. Debug e Release hanno superato la prova.

La modalità 31 estende la modalità 29. Fa assegnare l’identità 4 dall’interlocutore 7, ottiene il flag 197 dalla guardia e usa l’identità 4 nel dialogo del traghetto. In 21/7/9 le opzioni 511, 525 e 526 fanno aprire il passaggio. La prova verifica che il flag 214 sia spento e 226 resti attivo. Debug e Release hanno superato la prova.

La modalità 33 estende il tratto della modalità 19. Parte da 23/6/14 con le prime due porte aperte e le quattro identità successive disponibili. Le trascina sui bersagli delle porte, verifica i flag 338–341 e percorre il passaggio da 23/6/119 a 23/6/20. Raggiunge l’identità 41 e consegna l’artefatto nella stessa sessione. Debug e Release hanno superato la prova.

Il percorso verso il porto attiva i cinque segmenti originali da 21/3/105 a 21/3/205, prende il passaggio da 21/3/204 verso 21/3/10, attraversa 21/3/12 e arriva in 21/2/1. Il percorso al porto riproduce i 77 fotogrammi dei record 5–6 di `ADwalk.mov` e raccoglie l’oggetto 7. Una prova Debug distinta verifica che l’azione 38 possa concedere l’identità 11 senza equipaggiarla, poi trascina l’identità su un bersaglio in 21/6/108 e verifica la sostituzione con la 17 dopo 81 fotogrammi del segmento 1013.

Il controllo mirato `--boot-param=6` parte dalla scena originale 22/4/35 e invia un clic che resta premuto per la sequenza 54–56. In Debug e Release, senza oggetto selezionato, la regola ferma la camminata a 22/4/33 dopo 39 dei 57 fotogrammi. Impostando l’oggetto 1 come dato di prova, l’interazione presenta tutti i 57 fotogrammi e raggiunge 22/4/32.

La modalità 12 verifica i passaggi in cui lo script seleziona la tabella di movimento della stanza di arrivo. Parte da 22/3/28 e usa lo stesso hotspot con il flag 257 spento e acceso. Riproduce 233 e 449 fotogrammi di `EAwalk.mov` e raggiunge rispettivamente 22/4/25 e 22/4/32. A Shangri-La percorre lo spezzone 1014 di `SSanim.mov` da 23/3/7 a 23/8/33. Infine verifica che in 22/1/1 il flag di dialogo 233 resti attivo a 270° e che a 90° lo script lo azzeri e ripristini le tracce 1047 e 1046.

Entrambe le configurazioni superano la rilevazione, la creazione del target launcher, l'avvio del target attraverso la configurazione generata e il collaudo dei decoder e dell'interprete. Il rapporto atteso comprende 25 stanze, 626 nodi, 868 regole, 1.713 interazioni, 4.832 azioni, 377 BMP e 873 JPEG. `--boot-param=2` controlla la variante Cinepak con coda e la compatibilità con l’intestazione Sega su fixture sintetiche, decodifica tutti gli 801 AIFF e legge il primo fotogramma dei 93 MOV con video. Il controllo segnala un MOV senza video e `TDwalk.mov` senza intestazione. `--boot-param=3` esegue le due azioni dei loghi lette dalle regole originali del nodo 99. Attesi 281 e 240 fotogrammi senza salto o annullamento, rispettivamente. `--boot-param=4` esegue il percorso di avvio dal nodo 1/1/1 e verifica quattro ingressi, lo sfondo 50, dieci sovrapposizioni, la traccia 1081 attiva nel mixer, il passaggio sul primo pulsante e l’arrivo a 2/1/1 dopo entrambi i filmati narrativi. Il test accelera la decodifica NIS senza avviare il mixer. Attesi 1.797 e 5.099 fotogrammi e 109 e 139 fotogrammi con sovrapposizioni. `--boot-param=5` ripete il percorso alla velocità normale e usa il mixer. In Release entrambi i filmati sono stati verificati a velocità normale al commit `d7a02ec`. Il percorso attuale mostra il panorama 1536 × 768 sul rettangolo 640 × 280 con quattro sovrapposizioni e quattro punti luce, e completa le azioni d’ingresso del primo nodo. Il test confronta due righe dei pannelli con le immagini originali decodificate, verifica il flag di disponibilità del comando Salva e individua un hotspot in coordinate panoramiche. Il tempo dei loghi può variare con il clock audio simulato. Il test richiede tutti i fotogrammi e l’assenza di salti o annullamenti. Le prove usano i backend SDL simulati. La sincronizzazione percepibile delle tracce MOV resta da verificare. Dopo la verifica grafica, il test verifica gli spezzoni 1001 (fotogrammi inclusivi 0–178) e 1004 (717–794) di `TDanim.mov`. Entrambe le build riproducono questi due spezzoni a velocità normale con il mixer sul backend simulato. Il timer dello script riceve dieci impulsi sintetici per arrivare al promemoria. Il lettore verifica l’indice di ciascun fotogramma decodificato. Il test invia gli eventi del mouse al gestore usato dal gioco. Verifica una rotazione oltre 360°, il limite verticale, la fine del movimento al rilascio e l’acquisizione dell’oggetto 20 tramite l’hotspot proiettato. Gli script riproducono inoltre gli spezzoni 1002 (192–600) e 1003 (625–716) e raggiungono il nodo 11/1/9 dopo l’input sul pannello. Il test verifica la posizione di arrivo, l’oscillazione, il primo hotspot e la selezione della traccia ambientale 1024. Il clic sull’hotspot percorre i record 9–10 di `ASwalk.mov` (400–476) e lo script riproduce quindi il record 1006 di `ASanim.mov` (711–785). Il controllo finale richiede la scena 11/1/207 e gli angoli 2,4° e 107,8°. La configurazione e i log vengono scritti esclusivamente nella directory temporanea. Il test continua verso 11/1/107 con il record 1007. Riproduce a velocità normale le quattro voci e i filmati Art0 (232 fotogrammi) e Art1 (876 fotogrammi), verifica gli spezzoni 1012 e 1013 e attende la conclusione della battuta 1118 nella scena 11/1/7. Per il collaudo della partita completa si usa la modalità 48.

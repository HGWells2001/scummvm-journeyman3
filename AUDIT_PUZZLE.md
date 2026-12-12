# Audit dei puzzle di Journeyman 3

L’audit usa l’edizione GOG inglese per Windows, i dati installati e il backend SDL di test. Le guide pubbliche sono servite a individuare famiglie di enigmi da confrontare con gli script del campione. [Guida di MetroidMoo](https://gamefaqs.gamespot.com/pc/56222-the-journeyman-project-3-legacy-of-time/faqs/13263) · [Guida GameBoomers](https://gameboomers.com/wtcheats/pcJj/JPlegacyoftime.htm)

## Controllo degli script e delle risorse

| Controllo | Esito |
|---|---|
| Integrità del campione | Firme di `Legacy.exe` e `graph.arc` conformi. Lettura di 25 archivi, 377 bitmap e 873 JPEG senza errori strutturali. |
| Copertura dell’interprete | 25 stanze, 626 nodi, 868 regole, 1.713 interazioni e 4.832 record d’azione nelle scene. Tutti i 125 codici distinti hanno un ramo nel dispatcher o nell’interprete delle variabili. |
| Test sintetici | Passati 14 controlli su archivi, lettura degli script e condizioni. |
| Confronti con le routine Windows isolate | Passati 1.241.517 confronti di condizioni memorizzate, 4.608 calcolate, 113.400 passaggi di proiezione panoramica e 228 confronti sulle fermate. Verificati anche il blocco di salvataggio nativo e la dissolvenza RGB565. |

La presenza di un ramo indica che il motore riconosce il codice. Il comportamento si verifica separatamente con gli hotspot, gli oggetti e gli stati di gioco che lo attivano.

## Matrice dei percorsi

| Area | Enigmi e interazioni ricontrollati | Prove |
|---|---|---|
| Atlantide distrutta | Raccolta iniziale, primo salto guidato, Arthur, acquisizione e uso della risorsa per raggiungere il codice temporale | 48 |
| El Dorado distrutto | Meccanismo del pozzo, travestimenti e passaggi fino al codice temporale | 48 |
| Shangri-La distrutta | Meccanismo del ponte, accesso al monastero e codice temporale | 48 |
| Atlantide, città e porto | Argano e accesso al porto, traghetti, richieste condizionate dagli oggetti e scambi di identità tra le epoche | 48, 42 |
| Atlantide, isola | Indizi della guardia e di Arthur, apertura delle rocce e dialoghi al molo | 31, 34, 39, 48 |
| Atlantide, canali e tempio | Controllo dei canali, trascinamento della corda nel panorama, accesso al tempio e consegna | 30, 34, 39, 48 |
| El Dorado, mercato e tempio | Rientro da Shangri-La, raccolta durante il dialogo, scambi e apertura dell’accesso al tempio | 10, 11, 48 |
| El Dorado, ruote | Combinazione secondaria, apertura della porta, ricompensa e uscita | 9, 10, 48 |
| Shangri-La, villaggio e palazzo | Indizi, scelta durante il dialogo al cancello, percorso del palazzo e acquisizioni dei travestimenti | 40, 44, 47, 48 |
| Shangri-La, tunnel e balcone | Deviazione dei percorsi, rotazioni, apertura del cancello, ritorno tra i pozzi e accesso al balcone | 24, 26, 27, 42, 46, 47, 48 |
| Shangri-La, ruote e sei porte | Quattro interazioni di sblocco della ruota, sequenza delle ruote, porte, ritorno al pellegrino e uso del loto | 22, 27, 46, 47, 48, 52 |
| Finale | Combinazione delle maschere, rotazioni, collocamento dell’ultima forma e ritorno al centro temporale dopo i titoli | 16, 47, 48 |
| Trasversali | Cammino condizionato dall’oggetto in mano, salvataggio e ripresa, puntatori contestuali, raccolte fuori dal percorso continuo | 6, 18, 56, 57 |

Le modalità mirate possono partire con una scena, un oggetto o un prerequisito già impostato. La modalità 48 usa un profilo temporaneo e conserva lo stesso stato da Nuova partita fino al finale.

## Esito delle prove mirate

| Build | Prove riuscite | Modalità |
|---|---:|---|
| Debug | 15 | 2, 6, 9, 16, 18, 22, 26, 30, 31, 40, 44, 47, 52, 56, 57 |
| Release | 23 | 2, 6, 9, 10, 11, 16, 18, 22, 24, 26, 27, 30, 31, 34, 39, 40, 42, 44, 46, 47, 52, 56, 57 |

Le 38 esecuzioni sono terminate con uscita regolare e log chiuso. I log locali sono conservati in `work/audit-puzzle-60885a6`. Le modalità 22 e 57 includono le verifiche di regressione aggiunte durante l’audit.

## Partita continua

Il 12 dicembre 2026 la modalità 48 sul commit `60885a6` è riuscita in Debug e Release. Ogni sessione ha riprodotto i loghi e l’introduzione, ha consegnato tutti e tre gli artefatti dallo stesso stato di gioco, ha risolto l’enigma finale e ha riprodotto i 6.388 fotogrammi dei titoli fino al ritorno a 2/1/310. Entrambi i collaudi sono usciti con codice zero. I log e i salvataggi dei due punti di controllo sono conservati nelle sottocartelle locali `partita-debug` e `partita-release`.

## Rami aggiunti al collaudo

- **Ruota bloccata di Shangri-La.** La modalità 22 ora esercita i quattro bersagli dello script nella stessa scena. Usa la griglia del JumpSuit e il trascinamento originale, controlla il blocco e verifica la ricompensa solo dopo aver completato il puzzle.
- **Raccolte fuori dal percorso continuo.** La modalità 57 avvia le scene originali dei quattro oggetti assenti dal log storico della modalità 48 (9, 11, 12 e 17). Per ciascuno controlla il clic, l’aggiunta all’inventario, la selezione sul pannello e il ritorno alla mano libera.
- **Tempo di collaudo del finale.** La modalità 16 ha completato il finale in 224 secondi in entrambe le configurazioni. Il limite della suite è salito da 180 a 360 secondi.

## Ordini di consegna

Le modalità 58–63 preparano gli accessi agli ultimi tratti delle tre epoche. Ciascuna prova mantiene un’unica partita, usa il pannello temporale fra le consegne e verifica il contatore, il finale e il ritorno dopo i titoli. Le camminate e i filmati supportano la modalità di riproduzione accelerata del collaudo.

| Modalità | Prima consegna | Seconda consegna | Terza consegna |
|---:|---|---|---|
| 58 | Atlantide | El Dorado | Shangri-La |
| 59 | Atlantide | Shangri-La | El Dorado |
| 60 | El Dorado | Atlantide | Shangri-La |
| 61 | El Dorado | Shangri-La | Atlantide |
| 62 | Shangri-La | Atlantide | El Dorado |
| 63 | Shangri-La | El Dorado | Atlantide |

Tutti e sei gli ordini sono passati in Debug e Release. In ciascuna delle 12 sessioni il log conferma l’ordine delle tre consegne, la soluzione finale, 6.388 fotogrammi dei titoli e il ritorno alla scena 2/1/310.

## Dialoghi facoltativi

Le modalità 64–68 sono passate in Debug e Release. Controllano il catalogo originale di 25 interlocutori, 143 menu e 407 opzioni. Selezionano tutte le 376 voci testuali e riproducono le battute associate nel contesto isolato. Per i 31 comandi speciali controllano i riferimenti e riproducono le eventuali risposte associate. Le azioni che cambiano lo stato narrativo sono escluse dal replay isolato. Il confronto dei collegamenti negli script ha trovato una profondità massima di cinque menu.

La modalità 69 è passata in Debug e Release. Riapre tre conversazioni dai punti interattivi reali con lo stato necessario preparato. Verifica le risposte alternative del molo di Atlantide, due sottomenu nella stessa conversazione a Shangri-La e, a El Dorado, la riapertura, il cambio di oggetto, l’inversione delle domande e lo sblocco dell’indizio 235.

Sono passate anche la raccolta durante il dialogo di El Dorado e la selezione del loto e della mano libera durante quello di Shangri-La, rispettivamente nelle modalità 11 e 52 in Release. I log di questa verifica sono conservati localmente in `work/audit-ordini-9436177` e `work/audit-dialoghi-9436177`.

## Combinazioni di stato dei dialoghi

La modalità 70 confronta l’elenco ordinato di opzioni del motore con le condizioni dello script, comprese le dipendenze fra menu e sottomenu. Per ogni menu combina i valori dei flag che possono cambiare almeno una condizione. Valori con gli stessi esiti nelle condizioni contano una volta sola. Per ciascun interlocutore combina inoltre le condizioni delle regole con tutti i 21 stati ammessi per la mano, compresa la mano libera. Verifica le battute di apertura, ripetizione e cambio di oggetto e il flag che memorizza l’oggetto della prima visita.

| Controllo | Casi per build |
|---|---:|
| Visibilità e ordine delle 407 opzioni nei 143 menu | 1.597 |
| Condizioni e oggetto in mano per 25 interlocutori | 1.554 |
| Aperture, ripetizioni e risposte al cambio di oggetto | 1.530 |

L’enumerazione della modalità 70 copre gli stati che cambiano le decisioni locali dei dialoghi, compresi stati di prova preparati. Le modalità 69 e 71 eseguono le azioni narrative nei percorsi mirati delle scene.

La modalità 71 verifica cinque coppie di aperture a El Dorado, nella scena 22/1/1. Le cinque battute iniziali appartengono alla vista larga. Passando al primo piano, lo script blocca l’inventario e ripete la conversazione con lo stesso oggetto. Cambiando inquadratura lo script esce dal primo piano, riabilita l’inventario e consente di avviare un nuovo dialogo con un altro oggetto.

## Sequenze di dialogo in una partita completa

| Modalità | Atlantide | El Dorado | Shangri-La |
|---|---|---|---|
| 72 | Domanda nel sottomenu dell’oggetto 2 prima di sbloccare la scena | Raccoglie l’oggetto 14 all’inizio della conversazione, poi percorre due domande aggiuntive | Domanda al cancello dopo l’apertura e primo ramo facoltativo del palazzo |
| 73 | Domanda facoltativa al prigioniero prima dell’apertura del passaggio | Completa le domande, sceglie la risposta alternativa e raccoglie l’oggetto 14 alla fine della conversazione | Domanda prima di aprire il cancello, risposta diversa dopo l’apertura e secondo ramo facoltativo del palazzo |

Entrambe le sequenze percorrono da Nuova partita le consegne di El Dorado, Atlantide e Shangri-La. Il collaudo controlla le risposte di ogni percorso, la raccolta degli oggetti, il rompicapo finale e il ritorno alla scena informativa 2/1/310. Gli slot di controllo scritti durante la prova documentano le consegne e la sessione prosegue con lo stato in memoria.

Le modalità 72 e 73 sono passate in Debug e Release. Tutte e quattro le partite hanno consegnato tre artefatti, riprodotto i 6.388 fotogrammi dei titoli e raggiunto 2/1/310. Il percorso 72 ha impiegato 2.247 secondi in Debug e 2.260 in Release. Il percorso 73 ha impiegato 2.250 secondi in Debug e 2.249 in Release. I log locali sono conservati in `work/dialogue-journeys-76e219d-v3-{debug,release}-72` e `work/dialogue-journeys-76e219d-v2-{debug,release}-73`.

## Limiti

- L’audit riguarda il campione GOG inglese. CD, DVD e altre localizzazioni restano fuori da questa verifica.
- Le partite continue da Nuova partita esercitano l’ordine El Dorado, Atlantide, Shangri-La. Le sei permutazioni si verificano partendo dagli accessi preparati. Le prove continue coprono le sequenze documentate qui, mentre le combinazioni dei menu sono enumerate separatamente dalla modalità 70.
- I test verificano avanzamento, esiti e checkpoint su SDL simulato. Il confronto visivo e audio con DirectDraw e l’esecuzione manuale restano aperti.

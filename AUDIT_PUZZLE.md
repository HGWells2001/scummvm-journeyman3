# Audit dei puzzle di Journeyman 3

L’audit usa l’edizione GOG inglese per Windows, i dati installati e il backend SDL di test. Le guide pubbliche sono servite a individuare famiglie di enigmi da confrontare con gli script del campione. [Guida di MetroidMoo](https://gamefaqs.gamespot.com/pc/56222-the-journeyman-project-3-legacy-of-time/faqs/13263) · [Guida GameBoomers](https://gameboomers.com/wtcheats/pcJj/JPlegacyoftime.htm)

## Controllo degli script e delle risorse

| Controllo | Esito |
|---|---|
| Integrità del campione | Firme di `Legacy.exe` e `graph.arc` conformi. Lettura di 25 archivi, 377 bitmap e 873 JPEG senza errori strutturali. |
| Copertura dell’interprete | 25 stanze, 626 nodi, 868 regole, 1.713 interazioni e 4.832 record d’azione nelle scene. Tutti i 125 codici distinti hanno un ramo nel dispatcher o nell’interprete delle variabili. |
| Test sintetici | Passati 14 controlli su archivi, lettura degli script e condizioni. |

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

## Rami aggiunti al collaudo

- **Ruota bloccata di Shangri-La.** La modalità 22 ora esercita i quattro bersagli dello script nella stessa scena. Usa la griglia del JumpSuit e il trascinamento originale, controlla il blocco e verifica la ricompensa solo dopo aver completato il puzzle.
- **Raccolte fuori dal percorso continuo.** La modalità 57 avvia le scene originali dei quattro oggetti assenti dal log storico della modalità 48 (9, 11, 12 e 17). Per ciascuno controlla il clic, l’aggiunta all’inventario, la selezione sul pannello e il ritorno alla mano libera.
- **Tempo di collaudo del finale.** La modalità 16 ha completato il finale in 224 secondi in entrambe le configurazioni. Il limite della suite è salito da 180 a 360 secondi.

## Limiti

- L’audit riguarda il campione GOG inglese. CD, DVD e altre localizzazioni restano fuori da questa verifica.
- La partita continua esercita un ordine delle tre consegne. Le altre permutazioni, tutte le battute facoltative e ogni possibile combinazione di stato richiedono prove distinte.
- I test verificano avanzamento, esiti e checkpoint su SDL simulato. Il confronto visivo e audio con DirectDraw e l’esecuzione manuale restano aperti.

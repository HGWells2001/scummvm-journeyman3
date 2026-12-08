# Verifica

Da PowerShell, nella directory del repository, con Python 3.11 o successivo:

```powershell
py -3 -m unittest discover -s tests -v
py -3 tools/archive_audit.py 'C:\Program Files (x86)\GOG Galaxy\Games\Journeyman Project 3'
py -3 -m tools.script_audit 'C:\Program Files (x86)\GOG Galaxy\Games\Journeyman Project 3\Legacy.exe'
```

I sei test sintetici verificano gli indici BMP e JPEG, il rifiuto di range fuori file o sovrapposti, nonché marcatori alterati, code, indici troncati e installazioni incomplete. Il comando produce JSON. Il codice di uscita 0 indica che i due file da identificare erano leggibili e i 25 archivi attesi erano strutturalmente conformi. Il campo `matches_reference` attesta separatamente ciascuna corrispondenza SHA-256 e dimensione. Il codice 1 segnala errori di lettura o validazione. Il codice 2 segnala una directory non valida o un errore a livello di scansione.

Sul campione GOG sono stati letti 25 archivi e convalidati 1.250 intervalli. Tutte le immagini sono state caricate in memoria con Pillow 11.3.0 e `tools.archive_audit.iter_members`. Nessun file è stato estratto. FFprobe 9.0.2 ha identificato i flussi di 895 dei 896 file audio/video. Questo è un controllo del contenitore e dei codec identificati, non una verifica di riproduzione o sincronizzazione.

Tre test aggiuntivi coprono chiavi di nodo raggruppate, azioni di lunghezza variabile, flussi troncati ed eseguibili con digest diverso. Il controllo GOG dei flussi produce 25 stream, 626 record di nodo, 868 condizioni, 1.713 voci di interazione e 4.832 intestazioni di azione. Il codice di uscita 2 del controllo indica un errore di lettura, di formato o di identificazione.

Nessun percorso di gameplay e nessuna build ScummVM verificati.

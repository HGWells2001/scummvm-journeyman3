# Ripresa

1. Aprire `D:\scummvm-journeyman3`. Verificare `git status --short --branch`, `git log -1 --oneline` e `git ls-remote origin refs/heads/main`.
2. Rieseguire i tre comandi in `TESTING.md`. Attesi 873 JPEG, 377 BMP, due firme di riferimento corrispondenti, 25 flussi di nodo e 4.832 intestazioni di azione.
3. Riprendere l'analisi statica dagli ingressi `0x409190` per le condizioni e `0x40a630` per il dispatcher. Verificare la funzione di ciascun comando e la provenienza delle variabili calcolate a runtime.
4. Leggere `TODO.md` per il percorso verso l'integrazione ScummVM. Conservare il checkpoint e mantenere lo stato **INCOMPLETO**.

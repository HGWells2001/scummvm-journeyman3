# Ripresa

1. Aprire `D:\scummvm-journeyman3`. Verificare `git status --short --branch`, `git log -1 --oneline` e `git ls-remote origin refs/heads/main`.
2. Rieseguire i due comandi in `TESTING.md`. Attese 873 immagini JPEG, 377 BMP e due firme di riferimento corrispondenti.
3. Riprendere l'analisi statica all'indirizzo `0x40c470` di `Legacy.exe` con il digest specificato nel lettore. Le routine `0x40c3d0`, `0x40c560`, `0x40c5f0` sono i punti di ingresso per comprendere i record. Verificare indirizzi, terminatori e struttura su file prima di implementare l'esecuzione delle istruzioni.
4. Leggere `TODO.md` per il percorso verso l'integrazione ScummVM. Conservare il checkpoint e mantenere lo stato **INCOMPLETO**.

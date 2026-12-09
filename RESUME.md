# Ripresa

1. Aprire `D:\scummvm-journeyman3`. Verificare `git status --short --branch`, `git log -1 --oneline` e `git ls-remote origin refs/heads/main`.
2. Rieseguire i tre comandi in `TESTING.md`. Attesi 873 JPEG, 377 BMP, due firme di riferimento corrispondenti, 25 flussi di nodo e 4.832 intestazioni di azione.
3. Riprendere da `verifyAtlantisRevisit` in `runtime.cpp`. Il controllo termina in 21/3/105. I segmenti 1105, 1705, 1605, 1505 e 1405 passano per i nodi 705, 605, 505, 405 e 205. I segmenti 24 e 1204 raggiungono 21/3/10, da cui si passa per 21/3/12 e si entra in 21/2/1 con 1012. L’oggetto 7 si raccoglie in 21/2/9. Una prova mirata ha già verificato la conversazione 106 in 21/7/15 con l’oggetto 7 selezionato.
4. Applicare le patch Cinepak e QuickTime documentate, ricompilare il modulo e rieseguire le due verifiche ScummVM di `TESTING.md`. Il gruppo di azioni già disponibile è in `engines/journeyman3/script.cpp`. Per ciascun nuovo servizio di runtime, seguire l’indirizzo originale dalla tabella a `0x40bcd4` e confrontare il comportamento prima di collegarlo all’avvio. Mantenere lo stato **INCOMPLETO**.

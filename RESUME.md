# Ripresa

1. Aprire `D:\scummvm-journeyman3`. Verificare `git status --short --branch`, `git log -1 --oneline` e `git ls-remote origin refs/heads/main`.
2. Rieseguire i tre comandi in `TESTING.md`. Attesi 873 JPEG, 377 BMP, due firme di riferimento corrispondenti, 25 flussi di nodo e 4.832 intestazioni di azione.
3. Riprendere da `verifyFirstReturn` in `runtime.cpp`. Il percorso verificato raggiunge il primo resoconto in 2/1/100 con il flag 118 a 1. I rami dello stesso nodo usano 1093–1094 e `Art3.mov` al secondo rientro, e 1095, `Art4.mov` e il filmato narrativo 7 al terzo. Per raggiungerli dalla partita, seguire la selezione delle destinazioni dal pannello temporale. L’azione 81 implementa la transizione panoramica di arrivo. La partenza `80()` richiama `0x415cb0` e resta da integrare.
4. Applicare la patch Cinepak documentata, ricompilare il modulo e rieseguire le due verifiche ScummVM di `TESTING.md`. Il gruppo di azioni già disponibile è in `engines/journeyman3/script.cpp`. Per ciascun nuovo servizio di runtime, seguire l’indirizzo originale dalla tabella a `0x40bcd4` e confrontare il comportamento prima di collegarlo all’avvio. Mantenere lo stato **INCOMPLETO**.

# Ripresa

1. Aprire `D:\scummvm-journeyman3`. Verificare `git status --short --branch`, `git log -1 --oneline` e `git ls-remote origin refs/heads/main`.
2. Rieseguire i tre comandi in `TESTING.md`. Attesi 873 JPEG, 377 BMP, due firme di riferimento corrispondenti, 25 flussi di nodo e 4.832 intestazioni di azione.
3. Riprendere da `verifyThirdReturn` in `runtime.cpp`. Il terzo rientro termina in 2/1/101 e abilita tre nuove destinazioni. Il primo slot porta a 21/3/7. Il record 2 conduce a 21/3/8, con la condizione panoramica 59 per il flag 209. Il record 6 conduce a 21/3/6. Da lì il record 7 porta all’identità 1 in 21/3/2.
4. Applicare le patch Cinepak e QuickTime documentate, ricompilare il modulo e rieseguire le due verifiche ScummVM di `TESTING.md`. Il gruppo di azioni già disponibile è in `engines/journeyman3/script.cpp`. Per ciascun nuovo servizio di runtime, seguire l’indirizzo originale dalla tabella a `0x40bcd4` e confrontare il comportamento prima di collegarlo all’avvio. Mantenere lo stato **INCOMPLETO**.

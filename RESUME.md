# Ripresa

1. Aprire `D:\scummvm-journeyman3`. Verificare `git status --short --branch`, `git log -1 --oneline` e `git ls-remote origin refs/heads/main`.
2. Rieseguire i tre comandi in `TESTING.md`. Attesi 873 JPEG, 377 BMP, due firme di riferimento corrispondenti, 25 flussi di nodo e 4.832 intestazioni di azione.
3. Riprendere da `verifyAtlantisRevisit` in `runtime.cpp`. Il controllo termina in 21/3/105. Il bersaglio con `18(210)` e segmento 1105 conduce a 21/3/705. Nel nodo 21/3/101 e nei nodi equivalenti del percorso, il segmento 56 conduce a 21/7/15. La prima interazione in 21/7/15 usa `96(106,-60,106,40)`, che allinea la vista, regola l’ambiente e richiama `0x40d810`.
4. Applicare le patch Cinepak e QuickTime documentate, ricompilare il modulo e rieseguire le due verifiche ScummVM di `TESTING.md`. Il gruppo di azioni già disponibile è in `engines/journeyman3/script.cpp`. Per ciascun nuovo servizio di runtime, seguire l’indirizzo originale dalla tabella a `0x40bcd4` e confrontare il comportamento prima di collegarlo all’avvio. Mantenere lo stato **INCOMPLETO**.

# Ripresa

1. Aprire `D:\scummvm-journeyman3`. Verificare `git status --short --branch`, `git log -1 --oneline` e `git ls-remote origin refs/heads/main`.
2. Rieseguire i tre comandi in `TESTING.md`. Attesi 873 JPEG, 377 BMP, due firme di riferimento corrispondenti, 25 flussi di nodo e 4.832 intestazioni di azione.
3. Riprendere il percorso d’avvio in `runtime.cpp`. Il menu 2/1/50 carica lo sfondo, le sovrapposizioni e la traccia 1081. Lo script del primo pulsante riproduce le sequenze NIS e arriva al nodo 2/1/1. Il renderer mostra lo sfondo e le sovrapposizioni. Riprendere dall’azione 146, che chiama `0x413da0` per comporre i pannelli superiori e inferiori. Il rettangolo panoramico nativo è X=0, Y=64, W=640, H=280.
4. Applicare la patch Cinepak documentata, ricompilare il modulo e rieseguire le due verifiche ScummVM di `TESTING.md`. Il gruppo di azioni già disponibile è in `engines/journeyman3/script.cpp`. Per ciascun nuovo servizio di runtime, seguire l’indirizzo originale dalla tabella a `0x40bcd4` e confrontare il comportamento prima di collegarlo all’avvio. Mantenere lo stato **INCOMPLETO**.

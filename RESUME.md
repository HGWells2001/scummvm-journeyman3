# Ripresa

1. Aprire `D:\scummvm-journeyman3`. Verificare `git status --short --branch`, `git log -1 --oneline` e `git ls-remote origin refs/heads/main`.
2. Rieseguire i tre comandi in `TESTING.md`. Attesi 873 JPEG, 377 BMP, due firme di riferimento corrispondenti, 25 flussi di nodo e 4.832 intestazioni di azione.
3. Riprendere il percorso d’avvio in `runtime.cpp`. Il gruppo 2, stanza 1, nodo 50 ha già caricato lo sfondo e registrato le sovrapposizioni quando l’azione 141 interrompe il rientro dalla regola del nodo 49. La routine originale di costruzione della richiesta sonora è a VA `0x409dc0` e la tabella delle clip inizia a VA `0x44c5f8`. I rettangoli di interazione sono gestiti a VA `0x40c6a0`.
4. Applicare la patch Cinepak documentata, ricompilare il modulo e rieseguire le due verifiche ScummVM di `TESTING.md`. Il gruppo di azioni già disponibile è in `engines/journeyman3/script.cpp`. Per ciascun nuovo servizio di runtime, seguire l’indirizzo originale dalla tabella a `0x40bcd4` e confrontare il comportamento prima di collegarlo all’avvio. Mantenere lo stato **INCOMPLETO**.

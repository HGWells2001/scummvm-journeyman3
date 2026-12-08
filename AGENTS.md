# Istruzioni di sviluppo

- Aprire gli originali GOG in sola lettura. Usare una directory separata per eventuali copie di prova, build, catture o artefatti temporanei.
- Eseguire i dati e gli script originali attraverso un interprete compatibile. Attenersi a strutture verificate. Lasciare campi incerti opachi e documentare le inferenze.
- Versionare soltanto codice nuovo, documentazione tecnica e fixture sintetiche. Tenere fuori dal repository risorse commerciali, dump, eseguibili, credenziali e risultati che riproducono contenuti originali.
- A ogni ciclo eseguire i test pertinenti, aggiornare i documenti e verificare lo stato Git. Fare commit descrittivi e verificare ciascun push con `git ls-remote`. Vietato il force push.
- Usare **INCOMPLETO** finché una partita effettiva e i test di regressione non soddisfano i criteri del progetto.

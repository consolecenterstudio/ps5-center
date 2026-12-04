# Sviluppatori e progetto

Come è fatto PS5 Center, la sua licenza e come contribuire.

## Dove trovarlo

GitHub: il repository di PS5 Center, i suoi file README, CONTRIBUTING e SECURITY.

## Passaggi

1. Il motore gira sulla console come payload in background. Serve l'API HTTP e le pagine web sulla porta 52372; l'app TV è un client, come il tuo browser.
2. Il motore è condiviso con PS5 Backup Center. L'app TV (PPSA99951) è un'app nativa in C++20; l'interfaccia web è in JavaScript, HTML e CSS semplici, senza framework né fase di build.
3. PS5 Center è software libero sotto AGPL-3.0-or-later, perché il gioco nella pagina e l'associazione Remote Play si basano su chiaki-ng.
4. Segnalazioni di bug, traduzioni e configurazioni provate sono i contributi più utili. Leggi CONTRIBUTING, poi apri una issue.
5. Problemi di sicurezza: segui SECURITY e non aprire una issue pubblica.

## Sicurezza e attenzione

Non mettere mai un indirizzo IP, un codice di associazione o il vero nome di una console o di un giocatore in una issue o in una schermata.

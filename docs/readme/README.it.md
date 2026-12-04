<p align="center">
  <img src="../assets/banner-ps5-center.svg" alt="PS5 Center — ogni PS5 di casa tua" width="100%">
</p>

[English](../../README.md) · [Français](README.fr.md) · [Français (Canada)](README.fr-CA.md) · [Español](README.es.md) · [Español (Latinoamérica)](README.es-419.md) · [Português (Brasil)](README.pt-BR.md) · [Português (Portugal)](README.pt-PT.md) · [Deutsch](README.de.md) · Italiano · [Nederlands](README.nl.md) · [Polski](README.pl.md) · [Türkçe](README.tr.md) · [Русский](README.ru.md) · [简体中文](README.zh-Hans.md) · [繁體中文](README.zh-Hant.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Tiếng Việt](README.vi.md) · [العربية](README.ar.md)

<p align="center">
  <a href="../../CHANGELOG.md"><img alt="Versione" src="https://img.shields.io/badge/versione-1.0.0-7cc4ff?style=flat-square&labelColor=0a1729"></a>
  <a href="../../LICENSE"><img alt="Licenza: AGPL-3.0-or-later" src="https://img.shields.io/badge/licenza-AGPL--3.0--or--later-3d8bff?style=flat-square&labelColor=0a1729"></a>
  <img alt="Piattaforma: PS5" src="https://img.shields.io/badge/piattaforma-PS5%20(homebrew)-e8f1fb?style=flat-square&labelColor=0a1729">
  <img alt="19 lingue" src="https://img.shields.io/badge/lingue-19-f0b867?style=flat-square&labelColor=0a1729">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-7cc4ff?style=flat-square&labelColor=0a1729">
</p>

<p align="center">
  <b>Ogni PS5 di casa tua, da una qualsiasi di esse: gioco a distanza, controllo parentale, installazioni su più console, giochi, giocatori e salute.</b><br>
  Un motore sulla console, un'app TV per il controller, la stessa interfaccia in qualsiasi browser. Nessun PC, nessuno strumento in più.
</p>

<p align="center">
  <a href="#in-evidenza">In evidenza</a> ·
  <a href="#installazione">Installazione</a> ·
  <a href="#funzionalità">Funzionalità</a> ·
  <a href="#come-funziona">Come funziona</a> ·
  <a href="#compatibilità">Compatibilità</a> ·
  <a href="#tabella-di-marcia">Tabella di marcia</a> ·
  <a href="#domande-frequenti">Domande frequenti</a> ·
  <a href="../guides/README.md">Guide</a>
</p>

---

## Le tue console. I tuoi giocatori. Un solo posto.

PS5 Center riunisce tutte le tue console PS5: a cosa si sta giocando su ciascuna, tutti i giochi che possiedi su di esse, installazioni su più console in una volta, giocatori e controllo parentale, uno store, una galleria e la salute delle console — dalla TV o dal browser. Software libero, senza abbonamento.

## In evidenza

- **Gioco a distanza** — invita un amico a giocare sulla tua PS5 con un link, un codice QR o un codice breve: chiede di entrare, tu
  accetti, la stanza si chiude e nessun indirizzo viene mai mostrato. E gioca a una PS5 nel browser, con un touchpad sotto il dito
  sul telefono (*Disponibile, da attivare in Risoluzione dei problemi*).
- **Un controllo parentale che regge** — per giocatore: tempo al giorno, fasce orarie, giochi bloccati, codice genitori. Un gioco bloccato viene
  chiuso anche se avviato dal menu della PS5. Il tempo extra si chiede sulla TV e si concede da un telefono.
- **Installa su più PS5 in una volta** — un gioco o un `.pkg`, spunta le console, segui ogni installazione; una console spenta
  lo riceve quando torna.
- **Tutta la casa su un solo schermo** — a cosa gioca ogni PS5, chi, da quando, e l'archiviazione e la salute di ciascuna.
- **Il riepilogo di casa** — il mese o l'anno di tutte le tue PS5: tempo di gioco, giocatori, trofei, momenti salienti.
- **La galleria** — ritaglia una cattura, accorcia una clip, senza mai toccare l'originale.

## Perché

Una casa con due o tre PS5 diventa presto un rompicapo. Quale console ha quale gioco? Chi ha giocato a cosa questa settimana? C'è spazio per la prossima installazione, e su quale unità? L'altra console è almeno accesa? Le risposte sono sparse nei menu di ogni console.

PS5 Center risponde da una qualsiasi di esse. Vede le altre console sulla tua rete, elenca giochi, dischi e giocatori, installa un gioco o un `.pkg` su più console in una volta e tiene d'occhio il tempo di gioco e le regole parentali — senza toccare un gioco in corso.

È un'app sorella di **[PS5 Backup Center](https://github.com/consolecenterstudio/ps5-backup-center)**, parte di una piccola famiglia di strumenti liberi e open source costruiti sullo stesso motore (vedi il [profilo dell'organizzazione](https://github.com/consolecenterstudio)). Le due sono app distinte: ciascuna può installare l'altra in un solo passaggio, e sotto condividono il motore.

> [!NOTE]
> **Stato: prima versione pubblica.** L'app è usata ogni giorno sulle console dello sviluppatore. Tutto ciò che è elencato sotto come *Disponibile* funziona oggi; le voci segnate *Disponibile, da attivare in Risoluzione dei problemi* funzionano anch'esse, una volta attivate; le voci segnate *Prova* sono spente di serie e si attivano in **Risoluzione dei problemi**; le voci segnate *Previsto* non sono ancora nell'app.

## Funzionalità

<table>
<tr>
<td width="50%" valign="top">

### Le tue console PS5
- **Ogni console su un solo schermo** — ogni scheda mostra a cosa si gioca, chi gioca, l'archiviazione (interna, USB, estesa, M.2) con spazio libero e totale, e un pulsante *Dettagli*.
- **Versioni a colpo d'occhio** — le versioni di PS5 Backup Center e PS5 Center installate su ogni altra console.
- **Salute, per ogni PS5** — temperature, ventola, carico e memoria con *Leggi i sensori* e *Leggi la ventola* — *Disponibile, da attivare in Risoluzione dei problemi* (altrimenti un semplice «sensori spenti»), con le loro curve su 1 h, 24 h o 7 giorni; tempo di accensione, dischi con una barra dello spazio.
- **Ventole** — la soglia delle ventole (da 60 a 80 °C), impostata da PS5 Center stesso (*Prova*); spegnerla ripristina l'impostazione di fabbrica.
- **Archiviazione e cartelle** — ogni unità di una console con il suo spazio, e le sue cartelle da sfogliare, in sola lettura.
- **In gioco** — durante una partita: il gioco, da quanto è in corso, calore, ventola e i fotogrammi al secondo misurati da PS5 Center (*Prova*); un banner sulla TV su richiesta, con l'ora e la data, e avvisi discreti, spenti di serie.
- **Registro del motore** — le ultime righe del motore di una console, le più recenti in alto, con ricerca; in sola lettura.

</td>
<td width="50%" valign="top">

### Giochi
- **Tutti i tuoi giochi insieme** — i giochi di ogni PS5, con tempo di gioco e ultimo backup; cerca, ordina o una sola console.
- **Griglia di copertine** — grandi copertine con le console che hanno ciascun gioco; l'elenco c'è ancora.
- **Viste sempre visibili** — Libreria, Da salvare, Organizza, Serata di gioco, come pillole accanto al titolo; □ passa alla successiva.
- **Sposta un gioco su un'altra unità** — prima si controlla lo spazio, a scelta prima si salva la partita; l'originale viene rimosso solo dopo una copia verificata.

</td>
</tr>
<tr>
<td valign="top">

### Installa ovunque
- **Installa su più PS5** — scegli un gioco, spunta le tue console, segui ogni installazione su un solo schermo; una console spenta riceve il gioco quando torna. Ferma, riavvia, resoconto salvato.
- **Installa un `.pkg` su un'altra PS5** — i pacchetti di questa console, dal più grande, con lo spazio libero laggiù; la copia viene verificata, poi l'altra console lo installa. Mai durante una partita laggiù.
- **Store** — il catalogo, con *Installa qui* in grigio e il motivo quando un titolo arriva da altrove; *Gestisci questo titolo* lo affida allo Store con una semplice ricevuta, nulla cambia nell'app.
- **Schede Orbit e BlackBox** — i giochi che hanno scaricato, con copertine e filtri: salva, sposta, comprimi, libera spazio. Nulla cambia dalla loro parte.

</td>
<td valign="top">

### Giocatori e famiglia
- **Giocatori** — sessioni di gioco per giorno con orari, durata e account; totali su 7 e 30 giorni; *Giocato questa settimana* nella Home con grandi copertine.
- **Controllo parentale** — per giocatore: tempo al giorno, fasce orarie, giochi bloccati, un promemoria sullo schermo e un codice genitori chiesto a ogni modifica. Un gioco bloccato viene chiuso anche se avviato dal menu della PS5, dopo un avviso di 60 secondi. Cambiare l'orologio della console non inganna il contatore.
- **Salva prima di giocare** — per giocatore, spento di serie: il salvataggio viene copiato nel posto di Backup Center prima che il gioco parta; al massimo una copia ogni 30 minuti e 5 per gioco e giocatore.
- **Riprendi, su ogni PS5** — l'ultimo gioco di ciascun giocatore, la PS5 su cui ha giocato e lo stato del suo salvataggio; *Riprendi…* lo avvia qui o laggiù. Solo giochi, mai un'app.
- **Serata di gioco** — scegli un gioco e le tue console, vedi cosa manca, avvia ovunque, poi un riepilogo. Avviare un gioco è una *Prova*.
- **Riepilogo di casa** — il mese o l'anno di tutte le tue PS5: tempo di gioco, sessioni, giochi, ogni giocatore e il suo gioco preferito, la serata record, trofei e platini; in cima, l'ultima sessione (gioco, durata, trofei ottenuti in quella sessione).
- **Momenti salienti** — una cronologia di prime volte, platini e grandi traguardi di tempo di gioco, tutte le PS5 insieme.
- **Tempo extra** — un giocatore lo chiede dalla TV, un genitore lo concede o lo rifiuta dal telefono.

</td>
</tr>
<tr>
<td valign="top">

### Giocare insieme
- **Invita a giocare** — un link, un codice QR o un codice breve; ogni ospite chiede di entrare, tu accetti, rifiuti, rimuovi o blocchi; la stanza si può chiudere e nessun indirizzo viene mai mostrato.
- **Gioca nella pagina** — *Disponibile, da attivare in Risoluzione dei problemi*: la PS5 nel tuo browser: *Qualità* (540p, 720p o 1080p, 30 o 60 fps, bitrate), *Numeri* (ritardo, fps, bitrate, fotogrammi persi) e un touchpad sotto il dito sul telefono.
- **Qualità della connessione** — Eccellente, Buona, Giocabile o Debole per ogni console, e una domanda prima di interrompere la partita dei tuoi amici.
- **Guarda la partita di un'altra PS5** — *Prova*: il giocatore accetta o rifiuta e il suo controller non gli viene mai tolto; al massimo 4 spettatori; con una connessione debole, *Guarda in 540p*. Sul web la pagina del gioco mostra il gioco; sulla TV l'immagine arriverà con il decoder della PS5.

</td>
<td valign="top">

### Home, galleria, interfaccia
- **Una pagina Home** — a cosa si gioca ora, cosa resta da fare, le ultime notifiche; il touchpad ti riporta qui da ovunque. Ogni riquadro si può nascondere finché non cambia.
- **Notifiche** — finestre a comparsa, un contatore di non lette nella barra L3, una scheda *Da fare* quando un avviso grave è in attesa; ciascuna si può segnare come vista o cancellare, una per una. Backup Center viene proposto una volta se manca.
- **Novità** — dopo ogni aggiornamento, una finestra mostra una volta cosa ha portato; una versione più recente viene annunciata nella Home e con una notifica.
- **Galleria sulla TV** — miniature di catture e clip, immagini a grandezza piena con ← →, HDR riportato a SDR; le clip mostrano la loro durata e si riproducono sul web.
- **Galleria › Modifica** — ritaglia una cattura in una nuova immagine (1:1, 4:3, 9:16, 16:9, zoom), accorcia una clip in un nuovo video (mentre si riproduce sul web, su una linea del tempo con il controller sulla TV) e rinomina le tue copie; l'originale non viene mai modificato.
- **Inizia e Impostazioni** — una prima schermata condivisa dalle due app alla prima installazione, una pagina *Inizia* che indica il passo successivo; Impostazioni › Generale nell'ordine naturale (Lingua, Tema, Suoni, Notifiche), temi come miniature.
- **Gli stessi comandi di Backup Center** — L1 / R1 cambiano scheda, L3 apre tutta la barra, □ vista successiva, R3 Impostazioni; *Annulla* per primo in ogni conferma.
- **TV e web alla pari** — telefono o computer, da destra a sinistra per l'arabo; **19 lingue**, 8 temi, suoni.

</td>
</tr>
</table>

## Il tuo centro notifiche, direttamente nella Home

La Home mostra a cosa gioca ogni console, cosa resta da fare, le ultime notifiche e i giochi giocati questa settimana. Apri una scheda per vedere la console o il gioco interessato; nascondi un riquadro finché qualcosa non cambia.

## Orientarsi

- **Home** — A cosa si gioca, schede da fare e notifiche.
- **Casa** — Solo le tue console PS5: archiviazione, versioni, salute, dettagli.
- **Giochi** — Ogni gioco su ogni console; libreria, da salvare, organizza, serata di gioco.
- **Giocatori** — Tempo di gioco, sessioni e controllo parentale.
- **Store** — Catalogo, Orbit e BlackBox.
- **Aggiornamenti** — Aggiornamenti dei tuoi titoli.
- **Amici** — Inviti e giocare insieme.
- **Impostazioni** (R3) — Generale, suoni, visualizzazione, comportamento, aggiornamenti, rete, risoluzione dei problemi e informazioni.

## Schermate

| Home | Casa | Giochi |
|---|---|---|
| ![Home sulla TV](../assets/screenshots/it/tv-home.png) | ![Casa sulla TV](../assets/screenshots/it/tv-house.png) | ![Giochi sulla TV](../assets/screenshots/it/tv-games.png) |
| **Gioco a distanza** | **Controllo parentale** | **Installa su più PS5** |
| ![Invita con un link](../assets/screenshots/it/web-remote-play-invite.png) | ![Le regole di un giocatore](../assets/screenshots/it/web-parental-controls.png) | ![Installa un gioco](../assets/screenshots/it/web-install-several-step2.png) |
| **Giocatori** | **Nel browser** | **Su un telefono** |
| ![Giocatori sulla TV](../assets/screenshots/it/tv-players.png) | ![Home nel browser](../assets/screenshots/it/web-home.png) | ![Home su un telefono](../assets/screenshots/it/web-phone-home.png) |

Altro in [Media](../media.md) e nelle [guide](../guides/README.md).

## Come funziona

```
             ┌──────────────────────────── PS5 ───────────────────────────────┐
  TV app ───►│  Engine (payload, keeps running when the app is closed)        │◄─── Browser
 (PPSA99951) │   ├─ Consoles: discovery, cards, versions, health, disks       │     phone / PC
             │   ├─ Games and players: library, sessions, parental rules      │     port 52372
             │   ├─ Installs: multi-console jobs, .pkg, moves (verified)      │
             │   ├─ Store, gallery, notifications                             │
             │   └─ Same engine as PS5 Backup Center                          │
             └───────────────────┬────────────────────────┬────────────────────┘
                                 ▼                        ▼
                         Other PS5 consoles         USB · extended storage
```

- **Il motore è il server.** Serve sia l'API sia le pagine web su un'unica porta fissa (52372). L'app TV è solo un client, come il tuo browser: chiuderla non ferma né l'interfaccia web né un'installazione in corso.
- **Lo stesso motore di PS5 Backup Center.** Entrambe le app ci girano sopra; ciascuna può installare l'altra, e i salvataggi fatti prima di giocare vanno nel posto di Backup Center.
- **Gli store installati vengono rilevati.** Orbit e BlackBox vengono riconosciuti se presenti; nulla cambia dalla loro parte.
- **Non tocca mai un gioco in corso.** Installazioni, spostamenti e copie aspettano, o chiedono prima.

## Installazione

> [!IMPORTANT]
> PS5 Center è homebrew. Serve una PS5 che sappia già eseguire app homebrew e payload. Questo progetto non fornisce, non documenta e non supporta alcun modo per arrivarci.

### Da ProsperoStore — *previsto*
Una volta etichettata la prima versione pubblica, PS5 Center (`PPSA99951`) sarà proposto al catalogo comunitario [ps5-homebrew-catalog](https://github.com/darkxex/ps5-homebrew-catalog) usato da ProsperoStore. Gli aggiornamenti seguiranno poi ogni versione su GitHub.

### Installazione manuale — *con la prima versione pubblica*
1. Scarica `PPSA99951.zip` dall'[ultima versione](https://github.com/consolecenterstudio/ps5-center/releases/latest) e controlla il suo SHA-256 (pubblicato insieme alla versione).
2. Copia la cartella `PPSA99951` nella cartella homebrew della tua console e registrala con il tuo solito installer homebrew.
3. Avvia **PS5 Center** dalla schermata iniziale. L'app avvia da sola il suo motore.
4. Su un telefono o un computer sulla stessa rete, apri `http://<your-ps5-ip>:52372` e inserisci il codice di associazione a 6 cifre mostrato sulla TV.

### Aggiornamenti
**Impostazioni › Aggiornamenti** cerca una nuova versione e la installa. Il canale pubblico degli aggiornamenti si apre con la prima versione su GitHub.

## Compatibilità

| Ambito | Stato | Note |
|---|---|---|
| **PS5** | ✅ Disponibile | Richiede un ambiente homebrew nativo compatibile. L'app non modifica mai il sistema. |
| Altre console PS5 sulla rete | ✅ Disponibile | Schede, giochi, dischi, giocatori, installazioni; una console spenta viene servita quando torna. |
| Installazione di giochi e `.pkg` | ✅ Disponibile | Più console in una volta; spostamenti tra unità con copia verificata. |
| Orbit · BlackBox | ✅ Disponibile | In sola lettura dalla loro parte; salva, sposta, comprimi da PS5 Center. |
| Controllo parentale | ✅ Disponibile | Tempo al giorno, fasce orarie, giochi bloccati, codice genitori. |
| Salute, cronologia, archiviazione e cartelle | ✅ Disponibile | Curve su 1 h, 24 h o 7 giorni; cartelle in sola lettura. |
| Sensori e ventola (Salute) | ✅ Disponibile, da attivare in Risoluzione dei problemi | Spenti di serie: *Leggi i sensori*, *Leggi la ventola*. |
| Soglia delle ventole | 🧪 Prova | Spenta di serie; impostata da PS5 Center stesso; spegnerla ripristina l'impostazione di fabbrica. |
| Fotogrammi al secondo in gioco | 🧪 Prova | Spenti di serie; misurati da PS5 Center stesso. |
| Gioca nella pagina | ✅ Disponibile, da attivare in Risoluzione dei problemi | Spento di serie; qualità, numeri della connessione, touchpad. |
| Avviare un gioco · Guardare un'altra PS5 | 🧪 Prova | Spenti di serie, si attivano in Risoluzione dei problemi. |
| Switch | ✅ Configurazione mostrata | La sua configurazione e un link diretto per regolarla. |

### Funziona insieme a

| Strumento | Cosa ci fa PS5 Center |
|---|---|
| PS5 Backup Center | Proposto se manca, installato in un solo passaggio; stesso motore; salva le partite prima di giocare |
| Orbit · BlackBox | Schede dello Store che mostrano cosa hanno scaricato |

## Tecnologie

| Livello | Tecnologia |
|---|---|
| Motore | C++20, PS5 Payload SDK, LLVM/Clang. Gira come payload in background; API HTTP e web statico sulla porta 52372. Condiviso con PS5 Backup Center. |
| App TV | App nativa PS5 in C++20 (`PPSA99951`), basata su ps5-native-app-boilerplate; renderer proprio, carattere Inter. |
| Interfaccia web | JavaScript, HTML e CSS puri — nessun framework, nessuna fase di build, serviti dal motore. |
| Rete | BearSSL (HTTPS), stack Remote Play di chiaki-ng. |
| Immagini | libwebp, stb_image, zlib. |

## Tabella di marcia

**Novità della 1.0**: tutto ciò che c'era nelle versioni 0.x — console, giochi, installazioni su più PS5, giocatori e controllo parentale, store, galleria, notifiche, giocare insieme.

**In arrivo**: il canale pubblico degli aggiornamenti; l'immagine di *Guarda* sulla TV, con il decoder della PS5, una volta provata; altro di ciò che oggi è in *Prova*.

**Famiglia di prodotti**: PS5 Center e PS5 Backup Center sono due app distinte con repository e versioni propri, costruite sullo stesso motore.

Le 19 lingue, gli otto temi e i suoni fanno già parte di PS5 Center.

## Riconoscimenti e licenze

PS5 Center è software libero sotto **AGPL-3.0-or-later**, perché il gioco nella pagina e l'associazione Remote Play si basano su chiaki-ng (AGPL-3.0); la sua app sorella PS5 Backup Center resta sotto GPL-3.0-or-later. Si regge sul lavoro di questi progetti — grazie. Lo stesso elenco è nell'app in **Impostazioni › Informazioni**.

| Progetto | Licenza | Usato per |
|---|---|---|
| [ps5-native-app-boilerplate](https://github.com/blackbearreloaded/ps5-native-app-boilerplate) | GPL-3.0-or-later | Base dell'app TV |
| [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) | GPL-3.0 | Librerie, header e toolchain |
| [SharpProspero](https://github.com/SvenGDK/SharpProspero) | GPL-3.0 | Conversione ELF e firma dell'app |
| [garlic-worker](https://github.com/earthonion/garlic-worker) | GPL-3.0 | Gestione dei salvataggi (motore condiviso) |
| [PS5 Game Compressor](https://github.com/juma-sayeh/PS5-Game-Compressor) | GPL-3.0 | Compressione e spostamento dei giochi (motore condiviso) |
| [chiaki-ng](https://github.com/streetpea/chiaki-ng) | AGPL-3.0 | Associazione Remote Play e gioco nella pagina |
| [PS5-Suite](https://github.com/manos555555/PS5-Suite) | GPL-3.0 | L'idea per il LED della console (/dev/icc_indicator); nessun codice riutilizzato |
| [BearSSL](https://bearssl.org) | MIT | HTTPS |
| [libwebp](https://chromium.googlesource.com/webm/libwebp) | BSD-3-Clause | Copertine WebP |
| [zlib](https://zlib.net) | zlib | Compressione delle miniature |
| [stb_image](https://github.com/nothings/stb) | MIT / pubblico dominio | Decodifica delle copertine |
| [Inter](https://rsms.me/inter) | SIL OFL 1.1 | Carattere dell'interfaccia |
| [LLVM / Clang](https://llvm.org) | Apache-2.0 con eccezioni LLVM | Compilatore |
| [PlayStation-Titles](https://github.com/andshrew/PlayStation-Titles) | MIT | Nomi dei giochi PS4 / PS5 |
| [Prospero Patches](https://prosperopatches.com) | Servizio pubblico | Icone ufficiali |

**Grazie anche a** Orbit e BlackBox (ergonomia dello store) e alla comunità homebrew PS5.

## Contribuire

Segnalazioni di bug, traduzioni e configurazioni provate (quante console, quali unità) sono i contributi più utili in questo momento. Leggi [CONTRIBUTING.md](../../CONTRIBUTING.md), poi apri una [segnalazione](https://github.com/consolecenterstudio/ps5-center/issues/new/choose). Problemi di sicurezza: vedi [SECURITY.md](../../SECURITY.md) — per favore non aprire una segnalazione pubblica.

## Domande frequenti

<details><summary><b>Può danneggiare un gioco in corso?</b></summary>

No. Installazioni, spostamenti e copie non agiscono mai su una partita in corso; un `.pkg` non viene mai installato su una console mentre ci si gioca. Gli spostamenti rimuovono l'originale solo dopo che la copia è stata verificata.
</details>

<details><summary><b>Mi serve anche PS5 Backup Center?</b></summary>

No, PS5 Center funziona da solo. Se Backup Center manca, PS5 Center lo propone una volta e lo installa in un solo passaggio; serve solo per *Salva prima di giocare*.
</details>

<details><summary><b>Un bambino può aggirare il controllo parentale?</b></summary>

Il codice genitori viene chiesto a ogni modifica, Risoluzione dei problemi compresa; *Codice dimenticato* funziona solo sulla TV e cancella il codice 24 ore dopo; cambiare l'orologio della console non azzera il contatore; un gioco bloccato viene chiuso anche se avviato dal menu della PS5.
</details>

<details><summary><b>Mostra il mio indirizzo agli amici che invito?</b></summary>

No. Gli inviti usano un link, un codice QR o un codice breve, e nessun indirizzo viene mai mostrato. Accetti, rifiuti, rimuovi o blocchi ogni ospite.
</details>

<details><summary><b>È davvero gratis?</b></summary>

Sì, e open source (AGPL-3.0-or-later). Niente è bloccato dietro un pagamento.
</details>

## Registro delle modifiche

Ogni versione e cosa ha portato: [CHANGELOG.md](../../CHANGELOG.md) — la stessa cronologia di **Impostazioni › Novità** nell'app.

## Sostieni

PS5 Center è gratuito e lo resterà: niente è bloccato, tutti hanno le stesse funzioni e gli stessi aggiornamenti. È fatto da un solo sviluppatore indipendente, nel tempo libero e sulle proprie console. Se aiuta la tua casa, puoi aiutare a coprire console di prova, dischi e strumenti. Grazie! Nell'app: il ♥ in alto a destra, oppure Impostazioni › Sostieni il progetto.

### Cripto

| Coin | Network | Address |
|---|---|---|
| BTC | Bitcoin | `16J2KqxzzAwqrbdtsBAXLcfXySH3WEqvas` |
| ETH | Ethereum (ERC20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| BNB | BNB Smart Chain (BEP20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| SOL | Solana | `EyiGLmxw1b1AZxhVmpfP4cXYGTDuYJaWXonvKww2hDaD` |

Invia solo sulla rete indicata per ogni indirizzo, altrimenti il trasferimento va perso. Ko-fi e Patreon arriveranno presto.

### Regali

Preferisci regalare altro? Carte regalo (PlayStation Store, Amazon, Steam), un abbonamento regalato (strumenti di IA, crediti API, servizi) o hardware di prova sono benvenuti. Invia codici regalo, abbonamenti regalati o il link a una lista dei desideri allo studio: **consolecenterstudio@gmail.com**. Non condividere mai un account: spesso è contro le regole del servizio ed è rischioso per te.

### Progetti da finanziare

I prossimi progetti, **PS5 Connector** (connettori per NAS, condivisioni e cloud) e altro di ciò che oggi è in *Prova*, avranno il proprio obiettivo e il proprio indicatore di avanzamento, qui e nell'app (Impostazioni › Progetti da finanziare).

### Segnala un problema

Bug e idee: [Issues](https://github.com/consolecenterstudio/ps5-center/issues/new/choose) · domande e ringraziamenti: [Discussions](https://github.com/consolecenterstudio/ps5-center/discussions). Anche una ⭐ sul repository aiuta.

---

<p align="center">
  <sub>PS5 Center è un progetto comunitario indipendente di Console Center Studio, non affiliato né approvato da Sony Interactive Entertainment o Nintendo.<br>
  «PlayStation», «PS5», «PS4» e «Nintendo Switch» sono marchi dei rispettivi proprietari.</sub>
</p>

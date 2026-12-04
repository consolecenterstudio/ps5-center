<p align="center">
  <img src="../assets/banner-ps5-center.svg" alt="PS5 Center — elke PS5 in je huis" width="100%">
</p>

[English](../../README.md) · [Français](README.fr.md) · [Français (Canada)](README.fr-CA.md) · [Español](README.es.md) · [Español (Latinoamérica)](README.es-419.md) · [Português (Brasil)](README.pt-BR.md) · [Português (Portugal)](README.pt-PT.md) · [Deutsch](README.de.md) · [Italiano](README.it.md) · Nederlands · [Polski](README.pl.md) · [Türkçe](README.tr.md) · [Русский](README.ru.md) · [简体中文](README.zh-Hans.md) · [繁體中文](README.zh-Hant.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Tiếng Việt](README.vi.md) · [العربية](README.ar.md)

<p align="center">
  <a href="../../CHANGELOG.md"><img alt="Versie" src="https://img.shields.io/badge/versie-1.0.0-7cc4ff?style=flat-square&labelColor=0a1729"></a>
  <a href="../../LICENSE"><img alt="Licentie: AGPL-3.0-or-later" src="https://img.shields.io/badge/licentie-AGPL--3.0--or--later-3d8bff?style=flat-square&labelColor=0a1729"></a>
  <img alt="Platform: PS5" src="https://img.shields.io/badge/platform-PS5%20(homebrew)-e8f1fb?style=flat-square&labelColor=0a1729">
  <img alt="19 talen" src="https://img.shields.io/badge/talen-19-f0b867?style=flat-square&labelColor=0a1729">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-7cc4ff?style=flat-square&labelColor=0a1729">
</p>

<p align="center">
  <b>Elke PS5 in je huis, vanaf elk van hen: spelen op afstand, ouderlijk toezicht, installaties op meerdere consoles, games, spelers en gezondheid.</b><br>
  Eén engine op de console, een tv-app voor de controller, dezelfde interface in elke browser. Geen pc, geen extra tool.
</p>

<p align="center">
  <a href="#hoogtepunten">Hoogtepunten</a> ·
  <a href="#installeren">Installeren</a> ·
  <a href="#functies">Functies</a> ·
  <a href="#hoe-het-werkt">Hoe het werkt</a> ·
  <a href="#compatibiliteit">Compatibiliteit</a> ·
  <a href="#routekaart">Routekaart</a> ·
  <a href="#veelgestelde-vragen">Veelgestelde vragen</a> ·
  <a href="../guides/README.md">Handleidingen</a>
</p>

---

## Je consoles. Je spelers. Eén plek.

PS5 Center brengt al je PS5-consoles samen: wat er op elke console gespeeld wordt, elke game die je op ze bezit, installaties op meerdere consoles tegelijk, spelers en ouderlijk toezicht, een winkel, een galerij en de gezondheid van de consoles — vanaf je tv of in je browser. Vrije software, zonder abonnement.

## Hoogtepunten

- **Spelen op afstand** — nodig een vriend uit om op je PS5 te spelen met een link, een QR-code of een korte code: hij vraagt om binnen te komen, jij
  accepteert, de kamer gaat op slot en er wordt nooit een adres getoond. En speel een PS5 in je browser, met een touchpad onder je vinger
  op de telefoon (*Beschikbaar, aanzetten in Probleemoplossing*).
- **Ouderlijk toezicht dat standhoudt** — per speler: tijd per dag, tijdvakken, geblokkeerde games, oudercode. Een geblokkeerde game wordt
  gesloten, ook als hij vanuit het PS5-menu is gestart. Extra tijd wordt op de tv gevraagd en vanaf een telefoon toegekend.
- **Op meerdere PS5's tegelijk installeren** — een game of een `.pkg`, vink de consoles aan, volg elke installatie; een console die uit
  staat, krijgt hem zodra hij terug is.
- **Het hele huis op één scherm** — wat er op elke PS5 gespeeld wordt, door wie, sinds wanneer, en de opslag en gezondheid van elke console.
- **Het overzicht van thuis** — de maand of het jaar van al je PS5's: speeltijd, spelers, trofeeën, hoogtepunten.
- **De galerij** — een opname bijsnijden, een clip inkorten, zonder ooit het origineel aan te raken.

## Waarom

Een huis met twee of drie PS5's wordt al snel een puzzel. Op welke console staat welke game? Wie speelde wat deze week? Is er ruimte voor de volgende installatie, en op welke schijf? Staat de andere console eigenlijk wel aan? De antwoorden zitten verspreid over menu's op elke console.

PS5 Center beantwoordt ze vanaf elk van hen. Het ziet de andere consoles op je netwerk, toont hun games, schijven en spelers, installeert een game of een `.pkg` op meerdere tegelijk en houdt speeltijd en regels voor ouderlijk toezicht in de gaten — zonder een lopende game aan te raken.

Het is een zusterapp van **[PS5 Backup Center](https://github.com/consolecenterstudio/ps5-backup-center)**, onderdeel van een kleine familie vrije opensourcetools op dezelfde engine (zie het [profiel van de organisatie](https://github.com/consolecenterstudio)). De twee zijn aparte apps: elk kan de andere in één stap installeren, en onderliggend delen ze de engine.

> [!NOTE]
> **Status: eerste openbare versie.** De app wordt elke dag gebruikt op de consoles van de ontwikkelaar. Alles wat hieronder als *Beschikbaar* staat, werkt vandaag; onderdelen met *Beschikbaar, aanzetten in Probleemoplossing* werken ook, zodra ze aanstaan; onderdelen met *Test* staan standaard uit en worden aangezet in **Probleemoplossing**; onderdelen met *Gepland* zitten nog niet in de app.

## Functies

<table>
<tr>
<td width="50%" valign="top">

### Je PS5-consoles
- **Elke console op één scherm** — elke kaart toont wat er gespeeld wordt, door wie, de opslag (intern, USB, uitgebreid, M.2) met vrije en totale ruimte, en een knop *Details*.
- **Versies in één oogopslag** — de versies van PS5 Backup Center en PS5 Center die op elke andere console geïnstalleerd zijn.
- **Gezondheid, voor elke PS5** — temperaturen, ventilator, belasting en geheugen met *Sensoren lezen* en *Ventilator lezen* — *Beschikbaar, aanzetten in Probleemoplossing* (anders gewoon „sensoren uit”), met hun curves over 1 u, 24 u of 7 dagen; tijd ingeschakeld, schijven met een ruimtebalk.
- **Ventilatoren** — de ventilatordrempel (60 tot 80 °C), ingesteld door PS5 Center zelf (*Test*); uitschakelen zet de fabrieksinstelling terug.
- **Opslag en mappen** — elke schijf van een console met zijn ruimte, en zijn mappen om door te bladeren, alleen-lezen.
- **In game** — tijdens een game: de game, hoe lang hij al loopt, warmte, ventilator en de beelden per seconde gemeten door PS5 Center (*Test*); op verzoek een banner op de tv, met de tijd en de datum, en voorzichtige waarschuwingen, standaard uit.
- **Engine-logboek** — de laatste regels van de engine van een console, nieuwste eerst, met zoeken; alleen-lezen.

</td>
<td width="50%" valign="top">

### Games
- **Al je games bij elkaar** — de games van elke PS5, met speeltijd en laatste back-up; zoeken, sorteren of maar één console.
- **Rooster met covers** — grote covers met de consoles waarop elke game staat; de lijst is er nog steeds.
- **Weergaven altijd zichtbaar** — Bibliotheek, Te back-uppen, Ordenen, Spelavond, als pillen naast de titel; □ gaat naar de volgende.
- **Een game naar een andere schijf verplaatsen** — eerst wordt de ruimte gecontroleerd, desgewenst eerst een back-up van de save; het origineel wordt pas na een gecontroleerde kopie verwijderd.

</td>
</tr>
<tr>
<td valign="top">

### Overal installeren
- **Op meerdere PS5's installeren** — kies een game, vink je consoles aan, volg elke installatie op één scherm; een console die uit staat, krijgt de game zodra hij terug is. Stoppen, opnieuw starten, opgeslagen verslag.
- **Een `.pkg` op een andere PS5 installeren** — pakketten van deze console, grootste eerst, met de vrije ruimte aan de andere kant; de kopie wordt gecontroleerd, daarna installeert de andere console hem. Nooit tijdens een game daar.
- **Winkel** — de catalogus, met *Hier installeren* grijs en de reden erbij als een titel van elders komt; *Deze titel beheren* geeft hem met een eenvoudig bewijs door aan de Winkel, er verandert niets in de app.
- **Tabbladen Orbit en BlackBox** — de games die zij hebben gedownload, met covers en filters: back-uppen, verplaatsen, comprimeren, ruimte vrijmaken. Aan hun kant verandert niets.

</td>
<td valign="top">

### Spelers en gezin
- **Spelers** — speelsessies per dag met tijden, duur en account; totalen over 7 en 30 dagen; *Deze week gespeeld* op Start met grote covers.
- **Ouderlijk toezicht** — per speler: tijd per dag, tijdvakken, geblokkeerde games, een herinnering op het scherm en een oudercode die bij elke wijziging gevraagd wordt. Een geblokkeerde game wordt na een waarschuwing van 60 seconden gesloten, ook als hij vanuit het PS5-menu is gestart. De klok van de console verzetten houdt de teller niet voor de gek.
- **Opslaan voor het spelen** — per speler, standaard uit: de save wordt naar de plek van Backup Center gekopieerd voordat de game start; hoogstens één kopie per 30 minuten en 5 per game en speler.
- **Hervatten, op elke PS5** — de laatste game van elke speler, de PS5 waarop hij speelde en de staat van zijn save; *Hervatten…* start hem hier of daar. Alleen games, nooit een app.
- **Spelavond** — kies een game en je consoles, zie wat er ontbreekt, start overal, daarna een overzicht. Een game starten is een *Test*.
- **Overzicht van thuis** — de maand of het jaar van al je PS5's: speeltijd, sessies, games, elke speler en zijn favoriete game, de recordavond, trofeeën en platina; bovenaan de laatste sessie (game, duur, trofeeën die daarin behaald zijn).
- **Hoogtepunten** — een tijdlijn van eerste keren, platina en grote mijlpalen in speeltijd, alle PS5's samen.
- **Extra tijd** — een speler vraagt erom op de tv, een ouder kent het toe of weigert het vanaf de telefoon.

</td>
</tr>
<tr>
<td valign="top">

### Samen spelen
- **Uitnodigen om te spelen** — een link, een QR-code of een korte code; elke gast vraagt om binnen te komen, jij accepteert, weigert, verwijdert of blokkeert; de kamer kan op slot en er wordt nooit een adres getoond.
- **Spelen in de pagina** — *Beschikbaar, aanzetten in Probleemoplossing*: de PS5 in je browser: *Kwaliteit* (540p, 720p of 1080p, 30 of 60 fps, bitrate), *Cijfers* (vertraging, fps, bitrate, verloren beelden) en een touchpad onder je vinger op een telefoon.
- **Verbindingskwaliteit** — Uitstekend, Goed, Speelbaar of Zwak voor elke console, en een vraag voordat je het spel van je vrienden stopt.
- **De game van een andere PS5 bekijken** — *Test*: de speler accepteert of weigert en zijn controller wordt hem nooit afgenomen; hoogstens 4 kijkers; bij een zwakke verbinding *Bekijken in 540p*. Op het web toont de gamepagina de game; op de tv komt het beeld met de decoder van de PS5.

</td>
<td valign="top">

### Start, galerij, interface
- **Een startpagina** — wat er nu gespeeld wordt, wat er nog te doen is, de nieuwste meldingen; het touchpad brengt je overal vandaan terug. Elke tegel kan verborgen worden tot hij verandert.
- **Meldingen** — pop-ups, een teller van ongelezen meldingen in de L3-balk, een kaart *Te doen* als er een ernstige waarschuwing wacht; elke melding kan één voor één als gezien gemarkeerd of gewist worden. Backup Center wordt één keer voorgesteld als het ontbreekt.
- **Nieuw** — na elke update toont een venster één keer wat die bracht; een nieuwere versie wordt aangekondigd op Start en met een melding.
- **Galerij op de tv** — miniaturen van opnamen en clips, afbeeldingen op volle grootte met ← →, HDR teruggebracht naar SDR; clips tonen hun lengte en spelen af op het web.
- **Galerij › Bewerken** — een opname bijsnijden tot een nieuwe afbeelding (1:1, 4:3, 9:16, 16:9, zoom), een clip inkorten tot een nieuwe video (tijdens het afspelen op het web, op een tijdlijn met de controller op de tv) en je kopieën hernoemen; het origineel wordt nooit gewijzigd.
- **Beginnen en Instellingen** — een eerste scherm dat beide apps bij de eerste installatie delen, een pagina *Beginnen* die de volgende stap noemt; Instellingen › Algemeen in de natuurlijke volgorde (Taal, Thema, Geluiden, Meldingen), thema's als miniaturen.
- **Dezelfde bediening als Backup Center** — L1 / R1 wisselen van tabblad, L3 opent de hele balk, □ volgende weergave, R3 Instellingen; *Annuleren* eerst in elke bevestiging.
- **Tv en web gelijkwaardig** — telefoon of computer, van rechts naar links voor Arabisch; **19 talen**, 8 thema's, geluiden.

</td>
</tr>
</table>

## Je meldingencentrum, meteen op Start

Start toont wat er op elke console gespeeld wordt, wat er nog te doen is, de nieuwste meldingen en de games die deze week gespeeld zijn. Open een kaart om de betreffende console of game te zien; verberg een tegel tot er iets verandert.

## Je weg vinden

- **Start** — Wat er gespeeld wordt, takenkaarten en meldingen.
- **Thuis** — Alleen je PS5-consoles: opslag, versies, gezondheid, details.
- **Games** — Elke game op elke console; bibliotheek, te back-uppen, ordenen, spelavond.
- **Spelers** — Speeltijd, sessies en ouderlijk toezicht.
- **Winkel** — Catalogus, Orbit en BlackBox.
- **Updates** — Updates van je titels.
- **Vrienden** — Uitnodigingen en samen spelen.
- **Instellingen** (R3) — Algemeen, geluiden, weergave, gedrag, updates, netwerk, probleemoplossing en over.

## Schermafbeeldingen

| Start | Thuis | Games |
|---|---|---|
| ![Start op de tv](../assets/screenshots/nl/tv-home.png) | ![Thuis op de tv](../assets/screenshots/nl/tv-house.png) | ![Games op de tv](../assets/screenshots/nl/tv-games.png) |
| **Spelen op afstand** | **Ouderlijk toezicht** | **Op meerdere PS5's installeren** |
| ![Uitnodigen via een link](../assets/screenshots/nl/web-remote-play-invite.png) | ![De regels van een speler](../assets/screenshots/nl/web-parental-controls.png) | ![Een game installeren](../assets/screenshots/nl/web-install-several-step2.png) |
| **Spelers** | **In de browser** | **Op een telefoon** |
| ![Spelers op de tv](../assets/screenshots/nl/tv-players.png) | ![Start in de browser](../assets/screenshots/nl/web-home.png) | ![Start op een telefoon](../assets/screenshots/nl/web-phone-home.png) |

Meer in [Media](../media.md) en in de [handleidingen](../guides/README.md).

## Hoe het werkt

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

- **De engine is de server.** Hij levert zowel de API als de webpagina's op één vaste poort (52372). De tv-app is gewoon een client, net als je browser: hem sluiten stopt de webinterface niet en ook geen lopende installatie.
- **Dezelfde engine als PS5 Backup Center.** Beide apps draaien erop; elk kan de andere installeren, en back-ups van vóór het spelen gaan naar de plek van Backup Center.
- **Geïnstalleerde winkels worden herkend.** Orbit en BlackBox worden herkend als ze aanwezig zijn; aan hun kant verandert niets.
- **Raakt nooit een lopende game aan.** Installaties, verplaatsingen en kopieën wachten, of vragen het eerst.

## Installeren

> [!IMPORTANT]
> PS5 Center is homebrew. Het heeft een PS5 nodig die al homebrew-apps en payloads kan uitvoeren. Dit project biedt, documenteert of ondersteunt geen enkele manier om zover te komen.

### Via ProsperoStore — *gepland*
Zodra de eerste openbare versie getagd is, wordt PS5 Center (`PPSA99951`) ingediend bij de gemeenschappelijke [ps5-homebrew-catalog](https://github.com/darkxex/ps5-homebrew-catalog) die ProsperoStore gebruikt. Updates volgen dan elke versie op GitHub.

### Handmatig installeren — *met de eerste openbare versie*
1. Download `PPSA99951.zip` van de [nieuwste versie](https://github.com/consolecenterstudio/ps5-center/releases/latest) en controleer de SHA-256 (gepubliceerd bij de versie).
2. Kopieer de map `PPSA99951` naar de homebrew-map van je console en registreer hem met je gebruikelijke homebrew-installer.
3. Start **PS5 Center** vanaf het startscherm. De app start zelf zijn engine.
4. Open op een telefoon of computer in hetzelfde netwerk `http://<your-ps5-ip>:52372` en voer de koppelcode van 6 cijfers in die op de tv staat.

### Updates
**Instellingen › Updates** zoekt naar een nieuwe versie en installeert hem. Het openbare updatekanaal gaat open met de eerste versie op GitHub.

## Compatibiliteit

| Onderdeel | Status | Opmerkingen |
|---|---|---|
| **PS5** | ✅ Beschikbaar | Vereist een compatibele native homebrew-omgeving. De app past het systeem nooit aan. |
| Andere PS5-consoles op het netwerk | ✅ Beschikbaar | Kaarten, games, schijven, spelers, installaties; een console die uit staat, wordt bediend zodra hij terug is. |
| Installatie van games en `.pkg` | ✅ Beschikbaar | Meerdere consoles tegelijk; verplaatsen tussen schijven met een gecontroleerde kopie. |
| Orbit · BlackBox | ✅ Beschikbaar | Aan hun kant alleen-lezen; back-uppen, verplaatsen, comprimeren vanuit PS5 Center. |
| Ouderlijk toezicht | ✅ Beschikbaar | Tijd per dag, tijdvakken, geblokkeerde games, oudercode. |
| Gezondheid, geschiedenis, opslag en mappen | ✅ Beschikbaar | Curves over 1 u, 24 u of 7 dagen; mappen alleen-lezen. |
| Sensoren en ventilator (Gezondheid) | ✅ Beschikbaar, aanzetten in Probleemoplossing | Standaard uit: *Sensoren lezen*, *Ventilator lezen*. |
| Ventilatordrempel | 🧪 Test | Standaard uit; ingesteld door PS5 Center zelf; uitschakelen zet de fabrieksinstelling terug. |
| Beelden per seconde in de game | 🧪 Test | Standaard uit; gemeten door PS5 Center zelf. |
| Spelen in de pagina | ✅ Beschikbaar, aanzetten in Probleemoplossing | Standaard uit; kwaliteit, verbindingscijfers, touchpad. |
| Een game starten · Een andere PS5 bekijken | 🧪 Test | Standaard uit, aan te zetten in Probleemoplossing. |
| Switch | ✅ Configuratie getoond | Zijn instellingen en een directe link om ze aan te passen. |

### Werkt samen met

| Tool | Wat PS5 Center ermee doet |
|---|---|
| PS5 Backup Center | Voorgesteld als het ontbreekt, in één stap geïnstalleerd; dezelfde engine; maakt back-ups van saves vóór het spelen |
| Orbit · BlackBox | Winkeltabbladen die tonen wat zij hebben gedownload |

## Techniek

| Laag | Technologie |
|---|---|
| Engine | C++20, PS5 Payload SDK, LLVM/Clang. Draait als payload op de achtergrond; HTTP-API en statisch web op poort 52372. Gedeeld met PS5 Backup Center. |
| Tv-app | Native PS5-app in C++20 (`PPSA99951`), gebaseerd op ps5-native-app-boilerplate; eigen renderer, lettertype Inter. |
| Webinterface | Pure JavaScript, HTML en CSS — geen framework, geen buildstap, geleverd door de engine. |
| Netwerk | BearSSL (HTTPS), Remote Play-stack uit chiaki-ng. |
| Afbeeldingen | libwebp, stb_image, zlib. |

## Routekaart

**Nieuw in 1.0**: alles uit de versies 0.x — consoles, games, installaties op meerdere PS5's, spelers en ouderlijk toezicht, winkel, galerij, meldingen, samen spelen.

**Hierna**: het openbare updatekanaal; het beeld van *Kijken* op de tv, met de decoder van de PS5, zodra het getest is; meer van wat vandaag in *Test* zit.

**Productfamilie**: PS5 Center en PS5 Backup Center zijn twee aparte apps met hun eigen repository's en versies, gebouwd op dezelfde engine.

De 19 talen, acht thema's en geluiden maken al deel uit van PS5 Center.

## Dankbetuigingen en licenties

PS5 Center is vrije software onder **AGPL-3.0-or-later**, omdat spelen in de pagina en het koppelen voor Remote Play voortbouwen op chiaki-ng (AGPL-3.0); zijn zusterapp PS5 Backup Center blijft onder GPL-3.0-or-later. Het steunt op het werk van deze projecten — dank je wel. Dezelfde lijst staat in de app onder **Instellingen › Over**.

| Project | Licentie | Gebruikt voor |
|---|---|---|
| [ps5-native-app-boilerplate](https://github.com/blackbearreloaded/ps5-native-app-boilerplate) | GPL-3.0-or-later | Basis van de tv-app |
| [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) | GPL-3.0 | Bibliotheken, headers en toolchain |
| [SharpProspero](https://github.com/SvenGDK/SharpProspero) | GPL-3.0 | ELF-conversie en ondertekenen van de app |
| [garlic-worker](https://github.com/earthonion/garlic-worker) | GPL-3.0 | Omgaan met saves (gedeelde engine) |
| [PS5 Game Compressor](https://github.com/juma-sayeh/PS5-Game-Compressor) | GPL-3.0 | Comprimeren en verplaatsen van games (gedeelde engine) |
| [chiaki-ng](https://github.com/streetpea/chiaki-ng) | AGPL-3.0 | Koppelen voor Remote Play en spelen in de pagina |
| [PS5-Suite](https://github.com/manos555555/PS5-Suite) | GPL-3.0 | Het idee voor de led van de console (/dev/icc_indicator); geen code hergebruikt |
| [BearSSL](https://bearssl.org) | MIT | HTTPS |
| [libwebp](https://chromium.googlesource.com/webm/libwebp) | BSD-3-Clause | WebP-covers |
| [zlib](https://zlib.net) | zlib | Compressie van miniaturen |
| [stb_image](https://github.com/nothings/stb) | MIT / publiek domein | Decoderen van covers |
| [Inter](https://rsms.me/inter) | SIL OFL 1.1 | Lettertype van de interface |
| [LLVM / Clang](https://llvm.org) | Apache-2.0 met LLVM-uitzonderingen | Compiler |
| [PlayStation-Titles](https://github.com/andshrew/PlayStation-Titles) | MIT | Namen van PS4- en PS5-games |
| [Prospero Patches](https://prosperopatches.com) | Openbare dienst | Officiële pictogrammen |

**Ook dank aan** Orbit en BlackBox (ergonomie van de winkel) en de PS5-homebrewgemeenschap.

## Bijdragen

Foutmeldingen, vertalingen en geteste opstellingen (hoeveel consoles, welke schijven) zijn op dit moment de nuttigste bijdragen. Lees [CONTRIBUTING.md](../../CONTRIBUTING.md) en open daarna een [issue](https://github.com/consolecenterstudio/ps5-center/issues/new/choose). Beveiligingsproblemen: zie [SECURITY.md](../../SECURITY.md) — open daarvoor alsjeblieft geen openbaar issue.

## Veelgestelde vragen

<details><summary><b>Kan het een game beschadigen die gespeeld wordt?</b></summary>

Nee. Installaties, verplaatsingen en kopieën lopen nooit tegen een lopende game in; een `.pkg` wordt nooit op een console geïnstalleerd terwijl erop gespeeld wordt. Bij verplaatsen wordt het origineel pas verwijderd nadat de kopie gecontroleerd is.
</details>

<details><summary><b>Heb ik ook PS5 Backup Center nodig?</b></summary>

Nee, PS5 Center werkt op zichzelf. Als Backup Center ontbreekt, stelt PS5 Center het één keer voor en installeert het in één stap; het is alleen nodig voor *Opslaan voor het spelen*.
</details>

<details><summary><b>Kan een kind om het ouderlijk toezicht heen?</b></summary>

De oudercode wordt bij elke wijziging gevraagd, ook in Probleemoplossing; *Code vergeten* werkt alleen op de tv en wist de code 24 uur later; de klok van de console verzetten zet de teller niet terug; een geblokkeerde game wordt gesloten, ook als hij vanuit het PS5-menu is gestart.
</details>

<details><summary><b>Ziet een vriend die ik uitnodig mijn adres?</b></summary>

Nee. Uitnodigingen gebruiken een link, een QR-code of een korte code, en er wordt nooit een adres getoond. Jij accepteert, weigert, verwijdert of blokkeert elke gast.
</details>

<details><summary><b>Is het echt gratis?</b></summary>

Ja, en opensource (AGPL-3.0-or-later). Niets zit achter een betaling.
</details>

## Wijzigingslogboek

Elke versie en wat die bracht: [CHANGELOG.md](../../CHANGELOG.md) — dezelfde geschiedenis als **Instellingen › Nieuw** in de app.

## Steunen

PS5 Center is gratis en blijft gratis: niets is vergrendeld, iedereen krijgt dezelfde functies en updates. Het wordt gemaakt door één onafhankelijke ontwikkelaar, in de vrije tijd en op eigen consoles. Helpt het je huishouden, dan kun je helpen testconsoles, schijven en tools te betalen. Bedankt! In de app: het ♥ rechtsboven, of Instellingen › Het project steunen.

### Crypto

| Coin | Network | Address |
|---|---|---|
| BTC | Bitcoin | `16J2KqxzzAwqrbdtsBAXLcfXySH3WEqvas` |
| ETH | Ethereum (ERC20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| BNB | BNB Smart Chain (BEP20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| SOL | Solana | `EyiGLmxw1b1AZxhVmpfP4cXYGTDuYJaWXonvKww2hDaD` |

Stuur alleen via het netwerk dat bij elk adres staat, anders gaat de overboeking verloren. Ko-fi en Patreon komen binnenkort.

### Cadeaus

Geef je liever iets anders? Cadeaukaarten (PlayStation Store, Amazon, Steam), een cadeau-abonnement (AI-tools, API-tegoed, diensten) of testhardware zijn welkom. Stuur cadeaucodes, cadeau-abonnementen of een link naar een verlanglijst naar de studio: **consolecenterstudio@gmail.com**. Deel nooit een account: dat is vaak tegen de regels van de dienst en riskant voor jou.

### Projecten om te financieren

De volgende projecten, **PS5 Connector** (verbindingen met NAS, gedeelde mappen en cloud) en meer van wat vandaag in *Test* staat, krijgen hun eigen doel en voortgangsmeter, hier en in de app (Instellingen › Projecten om te financieren).

### Een probleem melden

Bugs en ideeën: [Issues](https://github.com/consolecenterstudio/ps5-center/issues/new/choose) · vragen en bedankjes: [Discussions](https://github.com/consolecenterstudio/ps5-center/discussions). Een ⭐ op de repository helpt ook.

---

<p align="center">
  <sub>PS5 Center is een onafhankelijk gemeenschapsproject van Console Center Studio, niet verbonden aan of goedgekeurd door Sony Interactive Entertainment of Nintendo.<br>
  „PlayStation”, „PS5”, „PS4” en „Nintendo Switch” zijn handelsmerken van hun respectieve eigenaars.</sub>
</p>

<p align="center">
  <img src="../assets/banner-ps5-center.svg" alt="PS5 Center — jede PS5 in Ihrem Zuhause" width="100%">
</p>

[English](../../README.md) · [Français](README.fr.md) · [Français (Canada)](README.fr-CA.md) · [Español](README.es.md) · [Español (Latinoamérica)](README.es-419.md) · [Português (Brasil)](README.pt-BR.md) · [Português (Portugal)](README.pt-PT.md) · Deutsch · [Italiano](README.it.md) · [Nederlands](README.nl.md) · [Polski](README.pl.md) · [Türkçe](README.tr.md) · [Русский](README.ru.md) · [简体中文](README.zh-Hans.md) · [繁體中文](README.zh-Hant.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Tiếng Việt](README.vi.md) · [العربية](README.ar.md)

<p align="center">
  <a href="../../CHANGELOG.md"><img alt="Version" src="https://img.shields.io/badge/Version-1.0.0-7cc4ff?style=flat-square&labelColor=0a1729"></a>
  <a href="../../LICENSE"><img alt="Lizenz: AGPL-3.0-or-later" src="https://img.shields.io/badge/Lizenz-AGPL--3.0--or--later-3d8bff?style=flat-square&labelColor=0a1729"></a>
  <img alt="Plattform: PS5" src="https://img.shields.io/badge/Plattform-PS5%20(Homebrew)-e8f1fb?style=flat-square&labelColor=0a1729">
  <img alt="19 Sprachen" src="https://img.shields.io/badge/Sprachen-19-f0b867?style=flat-square&labelColor=0a1729">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-7cc4ff?style=flat-square&labelColor=0a1729">
</p>

<p align="center">
  <b>Jede PS5 in Ihrem Zuhause, von jeder einzelnen aus: Remote Play, Kindersicherung, Installationen auf mehreren Konsolen, Spiele, Spieler und Zustand.</b><br>
  Eine Engine auf der Konsole, eine TV-App für den Controller, dieselbe Oberfläche in jedem Browser. Kein PC, kein zusätzliches Werkzeug.
</p>

<p align="center">
  <a href="#auf-einen-blick">Auf einen Blick</a> ·
  <a href="#installation">Installation</a> ·
  <a href="#funktionen">Funktionen</a> ·
  <a href="#so-funktioniert-es">So funktioniert es</a> ·
  <a href="#kompatibilität">Kompatibilität</a> ·
  <a href="#fahrplan">Fahrplan</a> ·
  <a href="#häufige-fragen">Häufige Fragen</a> ·
  <a href="../guides/README.md">Anleitungen</a>
</p>

---

## Ihre Konsolen. Ihre Spieler. Ein Ort.

PS5 Center bringt alle Ihre PS5-Konsolen zusammen: was auf jeder gerade gespielt wird, alle Spiele, die Sie auf ihnen besitzen, Installationen auf mehreren Konsolen gleichzeitig, Spieler und Kindersicherung, einen Store, eine Galerie und den Zustand jeder Konsole — vom Fernseher oder aus dem Browser. Freie Software, ohne Abo.

## Auf einen Blick

- **Remote Play** — laden Sie einen Freund per Link, QR-Code oder Kurzcode ein, auf Ihrer PS5 zu spielen: Er bittet um Einlass, Sie
  nehmen an, der Raum wird gesperrt, und keine Adresse wird je angezeigt. Und spielen Sie eine PS5 im Browser, mit einem Touchpad unter dem Finger
  auf dem Handy (*Verfügbar, in der Fehlerbehebung einschalten*).
- **Eine Kindersicherung, die hält** — pro Spieler: Zeit pro Tag, Zeitfenster, gesperrte Spiele, Eltern-Code. Ein gesperrtes Spiel wird
  geschlossen, auch wenn es aus dem PS5-Menü gestartet wurde. Mehr Zeit wird am Fernseher erbeten und vom Handy aus gewährt.
- **Auf mehreren PS5 gleichzeitig installieren** — ein Spiel oder ein `.pkg`, Konsolen ankreuzen, jede Installation verfolgen; eine ausgeschaltete
  Konsole bekommt es, sobald sie wieder da ist.
- **Das ganze Zuhause auf einem Bildschirm** — was auf jeder PS5 gespielt wird, von wem, seit wann, dazu Speicher und Zustand jeder Konsole.
- **Der Rückblick fürs Zuhause** — Monat oder Jahr aller Ihrer PS5: Spielzeit, Spieler, Trophäen, Highlights.
- **Die Galerie** — eine Aufnahme zuschneiden, einen Clip kürzen, ohne je das Original anzurühren.

## Warum

Ein Zuhause mit zwei oder drei PS5 wird schnell zum Rätsel. Welche Konsole hat welches Spiel? Wer hat diese Woche was gespielt? Ist Platz für die nächste Installation, und auf welchem Laufwerk? Ist die andere Konsole überhaupt an? Die Antworten verteilen sich auf Menüs jeder einzelnen Konsole.

PS5 Center beantwortet sie von jeder Konsole aus. Es sieht die anderen Konsolen in Ihrem Netzwerk, listet ihre Spiele, Laufwerke und Spieler auf, installiert ein Spiel oder ein `.pkg` auf mehreren gleichzeitig und behält Spielzeit und Regeln der Kindersicherung im Blick — ohne ein laufendes Spiel anzurühren.

Es ist eine Schwester-App von **[PS5 Backup Center](https://github.com/consolecenterstudio/ps5-backup-center)** und gehört zu einer kleinen Familie freier Open-Source-Werkzeuge auf derselben Engine (siehe [Profil der Organisation](https://github.com/consolecenterstudio)). Beide sind eigenständige Apps: Jede kann die andere in einem Schritt installieren, und darunter teilen sie sich die Engine.

> [!NOTE]
> **Stand: erste öffentliche Version.** Die App wird jeden Tag auf den Konsolen ihres Entwicklers benutzt. Alles, was unten als *Verfügbar* aufgeführt ist, funktioniert heute; Punkte mit *Verfügbar, in der Fehlerbehebung einschalten* funktionieren ebenfalls, sobald sie eingeschaltet sind; Punkte mit *Test* sind standardmäßig aus und werden in der **Fehlerbehebung** eingeschaltet; Punkte mit *Geplant* sind noch nicht in der App.

## Funktionen

<table>
<tr>
<td width="50%" valign="top">

### Ihre PS5-Konsolen
- **Jede Konsole auf einem Bildschirm** — jede Karte zeigt, was gespielt wird, von wem, ihren Speicher (intern, USB, erweitert, M.2) mit freiem und gesamtem Platz und eine Schaltfläche *Details*.
- **Versionen auf einen Blick** — die auf jeder anderen Konsole installierten Versionen von PS5 Backup Center und PS5 Center.
- **Zustand, für jede PS5** — Temperaturen, Lüfter, Last und Arbeitsspeicher mit *Sensoren auslesen* und *Lüfter lesen* — *Verfügbar, in der Fehlerbehebung einschalten* (sonst schlicht „Sensoren aus“), mit ihren Kurven über 1 h, 24 h oder 7 Tage; Einschaltzeit, Laufwerke mit Platzbalken.
- **Lüfter** — die Lüfterschwelle (60 bis 80 °C), von PS5 Center selbst gesetzt (*Test*); das Ausschalten stellt die Werkseinstellung wieder her.
- **Speicher und Ordner** — jedes Laufwerk einer Konsole mit seinem Platz und seinen Ordnern zum Durchsehen, nur lesend.
- **Im Spiel** — während eines Spiels: das Spiel, seine Laufzeit, Wärme, Lüfter und die von PS5 Center gemessenen Bilder pro Sekunde (*Test*); auf Wunsch ein Banner am Fernseher mit Uhrzeit und Datum, und behutsame Warnungen, standardmäßig aus.
- **Engine-Protokoll** — die letzten Zeilen der Engine einer Konsole, neueste zuerst, mit Suche; nur lesend.

</td>
<td width="50%" valign="top">

### Spiele
- **Alle Ihre Spiele zusammen** — die Spiele jeder PS5, mit Spielzeit und letzter Sicherung; suchen, sortieren oder nur eine Konsole.
- **Cover-Raster** — große Cover mit den Konsolen, auf denen jedes Spiel liegt; die Liste gibt es weiterhin.
- **Ansichten immer sichtbar** — Bibliothek, Zu sichern, Ordnen, Spieleabend, als Pillen neben dem Titel; □ wechselt zur nächsten.
- **Ein Spiel auf ein anderes Laufwerk verschieben** — zuerst wird der Platz geprüft, auf Wunsch zuerst der Spielstand gesichert; das Original wird erst nach einer geprüften Kopie entfernt.

</td>
</tr>
<tr>
<td valign="top">

### Überall installieren
- **Auf mehreren PS5 installieren** — ein Spiel wählen, Konsolen ankreuzen, jede Installation auf einem Bildschirm verfolgen; eine ausgeschaltete Konsole bekommt das Spiel, sobald sie wieder da ist. Anhalten, neu starten, gespeicherter Bericht.
- **Ein `.pkg` auf einer anderen PS5 installieren** — Pakete dieser Konsole, größte zuerst, mit dem freien Platz drüben; die Kopie wird geprüft, dann installiert die andere Konsole sie. Nie während eines Spiels dort.
- **Store** — der Katalog, mit ausgegrautem *Hier installieren* samt Grund, wenn ein Titel von woanders stammt; *Diesen Titel verwalten* übergibt ihn mit einer einfachen Quittung an den Store, in der App ändert sich nichts.
- **Tabs Orbit und BlackBox** — die Spiele, die sie heruntergeladen haben, mit Covern und Filtern: sichern, verschieben, komprimieren, Platz freigeben. Auf ihrer Seite ändert sich nichts.

</td>
<td valign="top">

### Spieler und Familie
- **Spieler** — Spielsitzungen nach Tag mit Uhrzeiten, Dauer und Konto; Summen über 7 und 30 Tage; *Diese Woche gespielt* auf Start mit großen Covern.
- **Kindersicherung** — pro Spieler: Zeit pro Tag, Zeitfenster, gesperrte Spiele, eine Erinnerung auf dem Bildschirm und ein Eltern-Code, der bei jeder Änderung abgefragt wird. Ein gesperrtes Spiel wird nach einer Warnung von 60 Sekunden geschlossen, auch wenn es aus dem PS5-Menü gestartet wurde. Das Umstellen der Konsolenuhr täuscht den Zähler nicht.
- **Vor dem Spielen sichern** — pro Spieler, standardmäßig aus: Der Spielstand wird vor Spielbeginn an den Ort von Backup Center kopiert; höchstens eine Kopie pro 30 Minuten und 5 pro Spiel und Spieler.
- **Fortsetzen, auf jeder PS5** — das letzte Spiel jedes Spielers, die PS5, auf der er gespielt hat, und der Zustand seines Spielstands; *Fortsetzen…* startet es hier oder drüben. Nur Spiele, nie eine App.
- **Spieleabend** — ein Spiel und Ihre Konsolen wählen, sehen, was fehlt, überall starten, danach eine Übersicht. Ein Spiel zu starten ist ein *Test*.
- **Rückblick fürs Zuhause** — Monat oder Jahr aller Ihrer PS5: Spielzeit, Sitzungen, Spiele, jeder Spieler und sein Lieblingsspiel, der Rekordabend, Trophäen und Platin; ganz oben die letzte Sitzung (Spiel, Dauer, dabei errungene Trophäen).
- **Highlights** — eine Zeitleiste erster Male, Platin-Trophäen und großer Spielzeit-Meilensteine, alle PS5 zusammen.
- **Mehr Zeit** — ein Spieler bittet am Fernseher darum, ein Elternteil gewährt oder verweigert sie vom Handy aus.

</td>
</tr>
<tr>
<td valign="top">

### Zusammen spielen
- **Zum Spielen einladen** — ein Link, ein QR-Code oder ein Kurzcode; jeder Gast bittet um Einlass, Sie nehmen an, lehnen ab, entfernen oder sperren; der Raum lässt sich sperren, und keine Adresse wird je angezeigt.
- **Auf der Seite spielen** — *Verfügbar, in der Fehlerbehebung einschalten*: die PS5 in Ihrem Browser: *Qualität* (540p, 720p oder 1080p, 30 oder 60 fps, Bitrate), *Werte* (Verzögerung, fps, Bitrate, verlorene Bilder) und ein Touchpad unter dem Finger auf dem Handy.
- **Verbindungsqualität** — Ausgezeichnet, Gut, Spielbar oder Schwach für jede Konsole, und eine Rückfrage, bevor Sie das Spiel Ihrer Freunde beenden.
- **Das Spiel einer anderen PS5 ansehen** — *Test*: Der Spieler nimmt an oder lehnt ab, und sein Controller wird ihm nie weggenommen; höchstens 4 Zuschauer; bei schwacher Verbindung *In 540p ansehen*. Im Web zeigt die Spielseite das Spiel; am Fernseher kommt das Bild mit dem Decoder der PS5.

</td>
<td valign="top">

### Start, Galerie, Oberfläche
- **Eine Startseite** — was gerade gespielt wird, was noch zu tun ist, die neuesten Benachrichtigungen; das Touchpad bringt Sie von überall zurück. Jede Kachel lässt sich ausblenden, bis sie sich ändert.
- **Benachrichtigungen** — Einblendungen, ein Zähler ungelesener Meldungen in der L3-Leiste, eine Karte *Zu tun*, wenn eine ernste Warnung wartet; jede lässt sich einzeln als gesehen markieren oder löschen. Backup Center wird einmal vorgeschlagen, wenn es fehlt.
- **Neuigkeiten** — nach jedem Update zeigt ein Fenster einmal, was es gebracht hat; eine neuere Version wird auf Start und per Benachrichtigung angekündigt.
- **Galerie am Fernseher** — Miniaturen von Aufnahmen und Clips, Bilder in voller Größe mit ← →, HDR auf SDR heruntergerechnet; Clips zeigen ihre Länge und laufen im Web.
- **Galerie › Bearbeiten** — eine Aufnahme zu einem neuen Bild zuschneiden (1:1, 4:3, 9:16, 16:9, Zoom), einen Clip zu einem neuen Video kürzen (im Web während der Wiedergabe, am Fernseher auf einer Zeitleiste mit dem Controller) und Ihre Kopien umbenennen; das Original wird nie verändert.
- **Los geht's und Einstellungen** — ein erster Bildschirm, den beide Apps bei der ersten Installation teilen, eine Seite *Los geht's*, die den nächsten Schritt nennt; Einstellungen › Allgemein in natürlicher Reihenfolge (Sprache, Theme, Töne, Benachrichtigungen), Themes als Miniaturen.
- **Dieselbe Steuerung wie Backup Center** — L1 / R1 wechseln den Tab, L3 öffnet die ganze Leiste, □ nächste Ansicht, R3 Einstellungen; *Abbrechen* steht in jeder Bestätigung zuerst.
- **Fernseher und Web gleichwertig** — Handy oder Computer, von rechts nach links für Arabisch; **19 Sprachen**, 8 Themes, Töne.

</td>
</tr>
</table>

## Ihre Benachrichtigungszentrale, direkt auf Start

Start zeigt, was auf jeder Konsole gespielt wird, was noch zu tun ist, die neuesten Benachrichtigungen und die diese Woche gespielten Spiele. Öffnen Sie eine Karte, um die betreffende Konsole oder das betreffende Spiel zu sehen; blenden Sie eine Kachel aus, bis sich etwas ändert.

## Zurechtfinden

- **Start** — Was gespielt wird, Karten mit Aufgaben und Benachrichtigungen.
- **Zuhause** — Nur Ihre PS5-Konsolen: Speicher, Versionen, Zustand, Details.
- **Spiele** — Jedes Spiel auf jeder Konsole; Bibliothek, zu sichern, ordnen, Spieleabend.
- **Spieler** — Spielzeit, Sitzungen und Kindersicherung.
- **Store** — Katalog, Orbit und BlackBox.
- **Updates** — Updates Ihrer Titel.
- **Freunde** — Einladungen und gemeinsames Spielen.
- **Einstellungen** (R3) — Allgemein, Töne, Anzeige, Verhalten, Updates, Netzwerk, Fehlerbehebung und Info.

## Bildschirmfotos

| Start | Zuhause | Spiele |
|---|---|---|
| ![Start am Fernseher](../assets/screenshots/de/tv-home.png) | ![Zuhause am Fernseher](../assets/screenshots/de/tv-house.png) | ![Spiele am Fernseher](../assets/screenshots/de/tv-games.png) |
| **Remote Play** | **Kindersicherung** | **Auf mehreren PS5 installieren** |
| ![Per Link einladen](../assets/screenshots/de/web-remote-play-invite.png) | ![Regeln eines Spielers](../assets/screenshots/de/web-parental-controls.png) | ![Ein Spiel installieren](../assets/screenshots/de/web-install-several-step2.png) |
| **Spieler** | **Im Browser** | **Auf dem Handy** |
| ![Spieler am Fernseher](../assets/screenshots/de/tv-players.png) | ![Start im Browser](../assets/screenshots/de/web-home.png) | ![Start auf dem Handy](../assets/screenshots/de/web-phone-home.png) |

Mehr unter [Medien](../media.md) und in den [Anleitungen](../guides/README.md).

## So funktioniert es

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

- **Die Engine ist der Server.** Sie liefert sowohl die API als auch die Webseiten auf einem festen Port (52372). Die TV-App ist nur ein Client, wie Ihr Browser: Wird sie geschlossen, stoppt das weder die Weboberfläche noch eine laufende Installation.
- **Dieselbe Engine wie PS5 Backup Center.** Beide Apps laufen darauf; jede kann die andere installieren, und Sicherungen vor dem Spielen landen am Ort von Backup Center.
- **Installierte Stores werden erkannt.** Orbit und BlackBox werden erkannt, wenn sie vorhanden sind; auf ihrer Seite ändert sich nichts.
- **Rührt nie ein laufendes Spiel an.** Installationen, Verschiebungen und Kopien warten oder fragen vorher.

## Installation

> [!IMPORTANT]
> PS5 Center ist Homebrew. Es braucht eine PS5, die bereits Homebrew-Apps und Payloads ausführen kann. Dieses Projekt stellt keinen Weg dorthin bereit, dokumentiert ihn nicht und unterstützt ihn nicht.

### Über ProsperoStore — *geplant*
Sobald die erste öffentliche Version getaggt ist, wird PS5 Center (`PPSA99951`) beim gemeinschaftlichen [ps5-homebrew-catalog](https://github.com/darkxex/ps5-homebrew-catalog) eingereicht, den ProsperoStore nutzt. Updates folgen dann jeder GitHub-Version.

### Manuelle Installation — *mit der ersten öffentlichen Version*
1. Laden Sie `PPSA99951.zip` von der [neuesten Version](https://github.com/consolecenterstudio/ps5-center/releases/latest) herunter und prüfen Sie seine SHA-256-Prüfsumme (sie wird mit der Version veröffentlicht).
2. Kopieren Sie den Ordner `PPSA99951` in den Homebrew-Ordner Ihrer Konsole und registrieren Sie ihn mit Ihrem gewohnten Homebrew-Installer.
3. Starten Sie **PS5 Center** vom Startbildschirm. Die App startet ihre Engine von selbst.
4. Öffnen Sie auf einem Handy oder Computer im selben Netzwerk `http://<your-ps5-ip>:52372` und geben Sie den sechsstelligen Kopplungscode ein, der am Fernseher angezeigt wird.

### Updates
**Einstellungen › Updates** sucht nach einer neuen Version und installiert sie. Der öffentliche Update-Kanal öffnet mit der ersten GitHub-Version.

## Kompatibilität

| Bereich | Stand | Hinweise |
|---|---|---|
| **PS5** | ✅ Verfügbar | Erfordert eine kompatible native Homebrew-Umgebung. Die App verändert nie das System. |
| Andere PS5-Konsolen im Netzwerk | ✅ Verfügbar | Karten, Spiele, Laufwerke, Spieler, Installationen; eine ausgeschaltete Konsole wird bedient, sobald sie zurück ist. |
| Installation von Spielen und `.pkg` | ✅ Verfügbar | Mehrere Konsolen gleichzeitig; Verschieben zwischen Laufwerken mit geprüfter Kopie. |
| Orbit · BlackBox | ✅ Verfügbar | Auf ihrer Seite nur lesend; sichern, verschieben, komprimieren aus PS5 Center. |
| Kindersicherung | ✅ Verfügbar | Zeit pro Tag, Zeitfenster, gesperrte Spiele, Eltern-Code. |
| Zustand, Verlauf, Speicher und Ordner | ✅ Verfügbar | Kurven über 1 h, 24 h oder 7 Tage; Ordner nur lesend. |
| Sensoren und Lüfter (Zustand) | ✅ Verfügbar, in der Fehlerbehebung einschalten | Standardmäßig aus: *Sensoren auslesen*, *Lüfter lesen*. |
| Lüfterschwelle | 🧪 Test | Standardmäßig aus; von PS5 Center selbst gesetzt; das Ausschalten stellt die Werkseinstellung wieder her. |
| Bilder pro Sekunde im Spiel | 🧪 Test | Standardmäßig aus; von PS5 Center selbst gemessen. |
| Auf der Seite spielen | ✅ Verfügbar, in der Fehlerbehebung einschalten | Standardmäßig aus; Qualität, Verbindungswerte, Touchpad. |
| Ein Spiel starten · Einer anderen PS5 zuschauen | 🧪 Test | Standardmäßig aus, in der Fehlerbehebung eingeschaltet. |
| Switch | ✅ Konfiguration angezeigt | Ihre Einrichtung und ein direkter Link, um sie anzupassen. |

### Arbeitet zusammen mit

| Werkzeug | Was PS5 Center damit macht |
|---|---|
| PS5 Backup Center | Vorgeschlagen, wenn es fehlt, in einem Schritt installiert; dieselbe Engine; sichert Spielstände vor dem Spielen |
| Orbit · BlackBox | Store-Tabs, die zeigen, was sie heruntergeladen haben |

## Technik

| Ebene | Technologie |
|---|---|
| Engine | C++20, PS5 Payload SDK, LLVM/Clang. Läuft als Hintergrund-Payload; HTTP-API und statisches Web auf Port 52372. Geteilt mit PS5 Backup Center. |
| TV-App | Native PS5-App in C++20 (`PPSA99951`), basierend auf ps5-native-app-boilerplate; eigener Renderer, Schrift Inter. |
| Weboberfläche | Reines JavaScript, HTML und CSS — kein Framework, kein Build-Schritt, von der Engine ausgeliefert. |
| Netzwerk | BearSSL (HTTPS), Remote-Play-Stack aus chiaki-ng. |
| Bilder | libwebp, stb_image, zlib. |

## Fahrplan

**Neu in 1.0**: alles aus den Versionen 0.x — Konsolen, Spiele, Installationen auf mehreren PS5, Spieler und Kindersicherung, Store, Galerie, Benachrichtigungen, gemeinsames Spielen.

**Als Nächstes**: der öffentliche Update-Kanal; das Bild von *Zuschauen* am Fernseher, mit dem Decoder der PS5, sobald es getestet ist; mehr von dem, was heute im *Test* ist.

**Produktfamilie**: PS5 Center und PS5 Backup Center sind zwei eigenständige Apps mit eigenen Repositorys und Versionen, gebaut auf derselben Engine.

Die 19 Sprachen, acht Themes und Töne gehören bereits zu PS5 Center.

## Danksagungen und Lizenzen

PS5 Center ist freie Software unter **AGPL-3.0-or-later**, weil das Spielen auf der Seite und die Remote-Play-Kopplung auf chiaki-ng (AGPL-3.0) aufbauen; seine Schwester-App PS5 Backup Center bleibt unter GPL-3.0-or-later. Es baut auf der Arbeit dieser Projekte auf — danke. Dieselbe Liste steht in der App unter **Einstellungen › Info**.

| Projekt | Lizenz | Verwendet für |
|---|---|---|
| [ps5-native-app-boilerplate](https://github.com/blackbearreloaded/ps5-native-app-boilerplate) | GPL-3.0-or-later | Grundlage der TV-App |
| [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) | GPL-3.0 | Bibliotheken, Header und Toolchain |
| [SharpProspero](https://github.com/SvenGDK/SharpProspero) | GPL-3.0 | ELF-Umwandlung und App-Signierung |
| [garlic-worker](https://github.com/earthonion/garlic-worker) | GPL-3.0 | Umgang mit Spielständen (gemeinsame Engine) |
| [PS5 Game Compressor](https://github.com/juma-sayeh/PS5-Game-Compressor) | GPL-3.0 | Komprimieren und Verschieben von Spielen (gemeinsame Engine) |
| [chiaki-ng](https://github.com/streetpea/chiaki-ng) | AGPL-3.0 | Remote-Play-Kopplung und Spielen auf der Seite |
| [PS5-Suite](https://github.com/manos555555/PS5-Suite) | GPL-3.0 | Die Idee für die Konsolen-LED (/dev/icc_indicator); kein Code übernommen |
| [BearSSL](https://bearssl.org) | MIT | HTTPS |
| [libwebp](https://chromium.googlesource.com/webm/libwebp) | BSD-3-Clause | WebP-Cover |
| [zlib](https://zlib.net) | zlib | Komprimierung von Miniaturen |
| [stb_image](https://github.com/nothings/stb) | MIT / gemeinfrei | Decodieren von Covern |
| [Inter](https://rsms.me/inter) | SIL OFL 1.1 | Schrift der Oberfläche |
| [LLVM / Clang](https://llvm.org) | Apache-2.0 mit LLVM-Ausnahmen | Compiler |
| [PlayStation-Titles](https://github.com/andshrew/PlayStation-Titles) | MIT | Namen von PS4- und PS5-Spielen |
| [Prospero Patches](https://prosperopatches.com) | Öffentlicher Dienst | Offizielle Symbole |

**Dank auch an** Orbit und BlackBox (Ergonomie im Store) sowie an die PS5-Homebrew-Gemeinschaft.

## Mitmachen

Fehlerberichte, Übersetzungen und getestete Konfigurationen (wie viele Konsolen, welche Laufwerke) sind derzeit die nützlichsten Beiträge. Lesen Sie [CONTRIBUTING.md](../../CONTRIBUTING.md) und eröffnen Sie dann ein [Issue](https://github.com/consolecenterstudio/ps5-center/issues/new/choose). Sicherheitsprobleme: siehe [SECURITY.md](../../SECURITY.md) — bitte eröffnen Sie dafür kein öffentliches Issue.

## Häufige Fragen

<details><summary><b>Kann es ein laufendes Spiel beschädigen?</b></summary>

Nein. Installationen, Verschiebungen und Kopien laufen nie gegen ein laufendes Spiel; ein `.pkg` wird nie auf einer Konsole installiert, während auf ihr gespielt wird. Beim Verschieben wird das Original erst entfernt, nachdem die Kopie geprüft wurde.
</details>

<details><summary><b>Brauche ich zusätzlich PS5 Backup Center?</b></summary>

Nein, PS5 Center funktioniert allein. Fehlt Backup Center, schlägt PS5 Center es einmal vor und installiert es in einem Schritt; nötig ist es nur für *Vor dem Spielen sichern*.
</details>

<details><summary><b>Kann ein Kind die Kindersicherung umgehen?</b></summary>

Der Eltern-Code wird bei jeder Änderung abgefragt, auch in der Fehlerbehebung; *Code vergessen* funktioniert nur am Fernseher und löscht den Code 24 Stunden später; das Umstellen der Konsolenuhr setzt den Zähler nicht zurück; ein gesperrtes Spiel wird geschlossen, auch wenn es aus dem PS5-Menü gestartet wurde.
</details>

<details><summary><b>Sehen eingeladene Freunde meine Adresse?</b></summary>

Nein. Einladungen nutzen einen Link, einen QR-Code oder einen Kurzcode, und keine Adresse wird je angezeigt. Sie nehmen jeden Gast an, lehnen ihn ab, entfernen oder sperren ihn.
</details>

<details><summary><b>Ist es wirklich kostenlos?</b></summary>

Ja, und quelloffen (AGPL-3.0-or-later). Nichts ist hinter einer Zahlung versperrt.
</details>

## Versionsverlauf

Jede Version und was sie gebracht hat: [CHANGELOG.md](../../CHANGELOG.md) — derselbe Verlauf wie unter **Einstellungen › Neuigkeiten** in der App.

## Unterstützen

PS5 Center ist kostenlos und bleibt es: Nichts ist gesperrt, alle bekommen dieselben Funktionen und Updates. Es wird von einem einzelnen unabhängigen Entwickler gemacht, in seiner Freizeit und auf eigenen Konsolen. Wenn es Ihrem Zuhause hilft, können Sie helfen, Testkonsolen, Laufwerke und Werkzeuge zu finanzieren. Danke! In der App: das ♥ oben rechts oder Einstellungen › Projekt unterstützen.

### Krypto

| Coin | Network | Address |
|---|---|---|
| BTC | Bitcoin | `16J2KqxzzAwqrbdtsBAXLcfXySH3WEqvas` |
| ETH | Ethereum (ERC20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| BNB | BNB Smart Chain (BEP20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| SOL | Solana | `EyiGLmxw1b1AZxhVmpfP4cXYGTDuYJaWXonvKww2hDaD` |

Senden Sie nur über das für jede Adresse angegebene Netzwerk, sonst geht die Überweisung verloren. Ko-fi und Patreon folgen bald.

### Geschenke

Möchten Sie lieber etwas anderes schenken? Geschenkkarten (PlayStation Store, Amazon, Steam), ein geschenktes Abo (KI-Tools, API-Guthaben, Dienste) oder Testhardware sind willkommen. Senden Sie Geschenkcodes, geschenkte Abos oder einen Wunschlisten-Link an das Studio: **consolecenterstudio@gmail.com**. Teilen Sie bitte nie ein Konto: Das verstößt oft gegen die Regeln des Dienstes und ist riskant für Sie.

### Projekte zum Finanzieren

Die nächsten Projekte, **PS5 Connector** (Verbindungen zu NAS, Freigaben und Cloud) und mehr von dem, was heute im *Test* ist, bekommen eigene Ziele und einen Fortschrittsbalken, hier und in der App (Einstellungen › Projekte zum Finanzieren).

### Problem melden

Fehler und Ideen: [Issues](https://github.com/consolecenterstudio/ps5-center/issues/new/choose) · Fragen und Dank: [Discussions](https://github.com/consolecenterstudio/ps5-center/discussions). Ein ⭐ für das Repository hilft auch.

---

<p align="center">
  <sub>PS5 Center ist ein unabhängiges Gemeinschaftsprojekt von Console Center Studio, weder mit Sony Interactive Entertainment noch mit Nintendo verbunden oder von ihnen unterstützt.<br>
  „PlayStation“, „PS5“, „PS4“ und „Nintendo Switch“ sind Marken ihrer jeweiligen Inhaber.</sub>
</p>

<p align="center">
  <img src="../assets/banner-ps5-center.svg" alt="PS5 Center — każda PS5 w Twoim domu" width="100%">
</p>

[English](../../README.md) · [Français](README.fr.md) · [Français (Canada)](README.fr-CA.md) · [Español](README.es.md) · [Español (Latinoamérica)](README.es-419.md) · [Português (Brasil)](README.pt-BR.md) · [Português (Portugal)](README.pt-PT.md) · [Deutsch](README.de.md) · [Italiano](README.it.md) · [Nederlands](README.nl.md) · Polski · [Türkçe](README.tr.md) · [Русский](README.ru.md) · [简体中文](README.zh-Hans.md) · [繁體中文](README.zh-Hant.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Tiếng Việt](README.vi.md) · [العربية](README.ar.md)

<p align="center">
  <a href="../../CHANGELOG.md"><img alt="Wersja" src="https://img.shields.io/badge/version-1.0.0-7cc4ff?style=flat-square&labelColor=0a1729"></a>
  <a href="../../LICENSE"><img alt="Licencja: AGPL-3.0-or-later" src="https://img.shields.io/badge/license-AGPL--3.0--or--later-3d8bff?style=flat-square&labelColor=0a1729"></a>
  <img alt="Platforma: PS5" src="https://img.shields.io/badge/platform-PS5%20(homebrew)-e8f1fb?style=flat-square&labelColor=0a1729">
  <img alt="19 języków" src="https://img.shields.io/badge/languages-19-f0b867?style=flat-square&labelColor=0a1729">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-7cc4ff?style=flat-square&labelColor=0a1729">
</p>

<p align="center">
  <b>Każda PS5 w Twoim domu z poziomu dowolnej z nich: gra zdalna, kontrola rodzicielska, instalacja na kilku konsolach, gry, gracze i stan.</b><br>
  Jeden silnik na konsoli, aplikacja na telewizor do obsługi padem, ten sam interfejs w każdej przeglądarce. Bez komputera, bez dodatkowych narzędzi.
</p>

<p align="center">
  <a href="#najważniejsze">Najważniejsze</a> ·
  <a href="#instalacja">Instalacja</a> ·
  <a href="#funkcje">Funkcje</a> ·
  <a href="#jak-to-działa">Jak to działa</a> ·
  <a href="#zgodność">Zgodność</a> ·
  <a href="#plan-rozwoju">Plan rozwoju</a> ·
  <a href="#najczęstsze-pytania">Najczęstsze pytania</a> ·
  <a href="../guides/README.md">Poradniki</a>
</p>

---

## Twoje konsole. Twoi gracze. Jedno miejsce.

PS5 Center łączy wszystkie Twoje konsole PS5: w co gra każda z nich, wszystkie gry, które masz na nich wszystkich, instalację na kilku konsolach naraz, graczy i kontrolę rodzicielską, sklep, galerię i stan konsol — z telewizora lub przeglądarki. Wolne oprogramowanie, bez subskrypcji.

## Najważniejsze

- **Gra zdalna** — zaproś znajomego do gry na Twojej PS5 linkiem, kodem QR albo krótkim kodem: prosi o dołączenie, Ty
  akceptujesz, pokój się zamyka, a żaden adres nigdy nie jest pokazywany. Graj też na PS5 w przeglądarce, z panelem dotykowym pod palcem
  na telefonie (*Dostępne, włącz w sekcji Rozwiązywanie problemów*).
- **Kontrola rodzicielska, która działa** — dla każdego gracza: czas dziennie, przedziały godzinowe, zablokowane gry, kod rodzica. Zablokowana gra jest
  zamykana nawet po uruchomieniu z menu PS5. Dodatkowy czas prosi się na telewizorze, a przyznaje z telefonu.
- **Instalacja na kilku PS5 naraz** — gra albo plik `.pkg`, zaznacz konsole, śledź każdą instalację; wyłączona konsola
  dostanie ją, gdy wróci.
- **Cały dom na jednym ekranie** — w co gra każda PS5, kto gra, od kiedy, a także pamięć i stan każdej z nich.
- **Podsumowanie domu** — miesiąc lub rok wszystkich Twoich PS5: czas gry, gracze, trofea, najważniejsze chwile.
- **Galeria** — przytnij zrzut ekranu, skróć klip, nie ruszając oryginału.

## Dlaczego

Dom z dwiema lub trzema PS5 szybko zamienia się w łamigłówkę. Która konsola ma którą grę? Kto w co grał w tym tygodniu? Czy jest miejsce na kolejną instalację, i na którym dysku? Czy druga konsola w ogóle jest włączona? Odpowiedzi są rozrzucone po menu na każdej konsoli.

PS5 Center odpowiada na nie z dowolnej z nich. Widzi inne konsole w Twojej sieci, wyświetla ich gry, dyski i graczy, instaluje grę albo plik `.pkg` na kilku naraz i pilnuje czasu gry oraz zasad rodzicielskich — nie dotykając uruchomionej gry.

To siostrzana aplikacja **[PS5 Backup Center](https://github.com/consolecenterstudio/ps5-backup-center)**, część małej rodziny darmowych narzędzi o otwartym kodzie, zbudowanych na tym samym silniku (zobacz [profil organizacji](https://github.com/consolecenterstudio)). To dwie odrębne aplikacje: każda może zainstalować drugą w jednym kroku, a pod spodem dzielą silnik.

> [!NOTE]
> **Status: pierwsze publiczne wydanie.** Aplikacja jest używana codziennie na konsolach autora. Wszystko, co poniżej oznaczono jako *Dostępne*, działa już dziś; pozycje oznaczone *Dostępne, włącz w sekcji Rozwiązywanie problemów* także działają po włączeniu; pozycje oznaczone *Próba* są domyślnie wyłączone i włącza się je w sekcji **Rozwiązywanie problemów**; pozycji oznaczonych *Planowane* nie ma jeszcze w aplikacji.

## Funkcje

<table>
<tr>
<td width="50%" valign="top">

### Twoje konsole PS5
- **Wszystkie konsole na jednym ekranie** — każda karta pokazuje, w co się gra, kto gra, pamięć (wewnętrzna, USB, rozszerzona, M.2) z wolnym i całkowitym miejscem oraz przycisk *Szczegóły*.
- **Wersje w skrócie** — wersje PS5 Backup Center i PS5 Center zainstalowane na każdej innej konsoli.
- **Stan każdej PS5** — temperatury, wentylator, obciążenie i pamięć z opcjami *Odczytaj czujniki* i *Odczyt wentylatora* — *Dostępne, włącz w sekcji Rozwiązywanie problemów* (w przeciwnym razie zwykłe „czujniki wyłączone”), z wykresami z 1 h, 24 h lub 7 dni; czas pracy, dyski z paskiem zajętości.
- **Wentylatory** — próg wentylatora (od 60 do 80 °C), ustawiany przez samo PS5 Center (*Próba*); wyłączenie przywraca ustawienie fabryczne.
- **Pamięć i foldery** — każdy dysk konsoli z jego miejscem i folderami do przeglądania, tylko do odczytu.
- **W grze** — podczas gry: gra, jak długo trwa, temperatura, wentylator i liczba klatek na sekundę mierzona przez PS5 Center (*Próba*); baner na telewizorze na życzenie, z godziną i datą, oraz ostrożne alerty, domyślnie wyłączone.
- **Dziennik silnika** — ostatnie wiersze silnika konsoli, najnowsze na górze, z wyszukiwaniem; tylko do odczytu.

</td>
<td width="50%" valign="top">

### Gry
- **Wszystkie gry razem** — gry z każdej PS5, z czasem gry i ostatnią kopią zapasową; wyszukiwanie, sortowanie lub tylko jedna konsola.
- **Siatka okładek** — duże okładki z konsolami, na których jest każda gra; lista nadal jest dostępna.
- **Widoki zawsze na widoku** — Biblioteka, Do skopiowania, Uporządkuj, Wieczór z grą, jako pigułki obok tytułu; □ przechodzi do następnego.
- **Przenieś grę na inny dysk** — najpierw sprawdzane jest miejsce, opcjonalnie najpierw kopia zapisów; oryginał jest usuwany dopiero po sprawdzonej kopii.

</td>
</tr>
<tr>
<td valign="top">

### Instalacja gdziekolwiek
- **Instalacja na kilku PS5** — wybierz grę, zaznacz konsole, śledź każdą instalację na jednym ekranie; wyłączona konsola dostanie grę, gdy wróci. Zatrzymanie, ponowienie, zapisany raport.
- **Instalacja pliku `.pkg` na innej PS5** — pakiety z tej konsoli, od największych, z wolnym miejscem po drugiej stronie; kopia jest sprawdzana, potem druga konsola ją instaluje. Nigdy podczas gry na tamtej konsoli.
- **Sklep** — katalog, z wyszarzonym przyciskiem *Zainstaluj tutaj* i powodem, gdy tytuł pochodzi z innego źródła; *Zarządzaj tym tytułem* przekazuje go do Sklepu z prostym potwierdzeniem, bez zmian w aplikacji.
- **Karty Orbit i BlackBox** — pobrane przez nie gry, z okładkami i filtrami: kopia zapasowa, przenoszenie, kompresja, zwalnianie miejsca. Nic nie zmienia się po ich stronie.

</td>
<td valign="top">

### Gracze i rodzina
- **Gracze** — sesje gry według dni z godzinami, długością i kontem; sumy z 7 i 30 dni; *Grane w tym tygodniu* na stronie Start z dużymi okładkami.
- **Kontrola rodzicielska** — dla każdego gracza: czas dziennie, przedziały godzinowe, zablokowane gry, przypomnienie na ekranie i kod rodzica wymagany przy każdej zmianie. Zablokowana gra jest zamykana nawet po uruchomieniu z menu PS5, po 60-sekundowym ostrzeżeniu. Zmiana zegara konsoli nie oszuka licznika.
- **Zapisz przed grą** — dla każdego gracza, domyślnie wyłączone: zapis jest kopiowany do miejsca Backup Center przed uruchomieniem gry; najwyżej jedna kopia na 30 minut i 5 na grę i gracza.
- **Wznów, na każdej PS5** — ostatnia gra każdego gracza, PS5, na której grał, i stan jego zapisu; *Wznów…* uruchamia ją tutaj lub na tamtej konsoli. Tylko gry, nigdy aplikacje.
- **Wieczór z grą** — wybierz grę i konsole, zobacz, czego brakuje, uruchom wszędzie, a potem podsumowanie. Uruchamianie gry to *Próba*.
- **Podsumowanie domu** — miesiąc lub rok wszystkich Twoich PS5: czas gry, sesje, gry, każdy gracz i jego ulubiona gra, rekordowy wieczór, trofea i platyny; na górze ostatnia sesja (gra, długość, trofea zdobyte w jej trakcie).
- **Najważniejsze chwile** — oś czasu pierwszych razów, platyn i dużych progów czasu gry, wszystkie PS5 razem.
- **Dodatkowy czas** — gracz prosi o niego z telewizora, rodzic przyznaje go lub odmawia z telefonu.

</td>
</tr>
<tr>
<td valign="top">

### Grajmy razem
- **Zaproś do gry** — link, kod QR albo krótki kod; każdy gość prosi o wejście, a Ty akceptujesz, odmawiasz, usuwasz lub blokujesz; pokój można zamknąć, a żaden adres nigdy nie jest pokazywany.
- **Graj na stronie** — *Dostępne, włącz w sekcji Rozwiązywanie problemów*: PS5 w przeglądarce: *Jakość* (540p, 720p lub 1080p, 30 lub 60 fps, przepływność), *Liczby* (opóźnienie, fps, przepływność, utracone klatki) i panel dotykowy pod palcem na telefonie.
- **Jakość połączenia** — Doskonałe, Dobre, Grywalne lub Słabe dla każdej konsoli, oraz pytanie przed zakończeniem gry znajomych.
- **Oglądaj grę na innej PS5** — *Próba*: gracz akceptuje lub odmawia, a jego pad nigdy nie jest przejmowany; najwyżej 4 widzów; przy słabym połączeniu *Oglądaj w 540p*. W przeglądarce strona gry pokazuje grę; na telewizorze obraz pojawi się wraz z dekoderem PS5.

</td>
<td valign="top">

### Start, galeria, interfejs
- **Strona Start** — w co się teraz gra, co zostało do zrobienia, najnowsze powiadomienia; panel dotykowy przenosi tu z każdego miejsca. Każdy kafelek można ukryć, dopóki się nie zmieni.
- **Powiadomienia** — okienka, licznik nieprzeczytanych na pasku L3, karta *Do zrobienia*, gdy czeka poważny alert; każde można oznaczyć jako widziane lub usunąć, jedno po drugim. Backup Center jest proponowane jeden raz, jeśli go brakuje.
- **Nowości** — po każdej aktualizacji okno raz pokazuje, co przyniosła; nowsza wersja jest ogłaszana na stronie Start i powiadomieniem.
- **Galeria na telewizorze** — miniatury zrzutów i klipów, obrazy w pełnym rozmiarze z ← →, HDR sprowadzony do SDR; klipy pokazują swoją długość i odtwarzają się w przeglądarce.
- **Galeria › Edytuj** — przytnij zrzut do nowego obrazu (1:1, 4:3, 9:16, 16:9, powiększenie), skróć klip do nowego wideo (podczas odtwarzania w przeglądarce, na osi czasu z padem na telewizorze) i zmień nazwy kopii; oryginał nigdy się nie zmienia.
- **Zaczynamy i Ustawienia** — pierwszy ekran wspólny dla obu aplikacji przy pierwszej instalacji, strona *Zaczynamy*, która podpowiada następny krok; Ustawienia › Ogólne w naturalnej kolejności (Język, Motyw, Dźwięki, Powiadomienia), motywy jako miniatury.
- **Te same przyciski co w Backup Center** — L1 / R1 zmieniają kartę, L3 otwiera cały pasek, □ następny widok, R3 Ustawienia; *Anuluj* na pierwszym miejscu w każdym potwierdzeniu.
- **Telewizor i przeglądarka na równi** — telefon lub komputer, układ od prawej do lewej dla arabskiego; **19 języków**, 8 motywów, dźwięki.

</td>
</tr>
</table>

## Centrum powiadomień, od razu na stronie Start

Strona Start pokazuje, w co gra każda konsola, co zostało do zrobienia, najnowsze powiadomienia i gry z tego tygodnia. Otwórz kartę, aby zobaczyć daną konsolę lub grę; ukryj kafelek, dopóki coś się nie zmieni.

## Jak się poruszać

- **Start** — W co się gra, karty do zrobienia i powiadomienia.
- **Dom** — Tylko Twoje konsole PS5: pamięć, wersje, stan, szczegóły.
- **Gry** — Każda gra na każdej konsoli; biblioteka, do skopiowania, porządkowanie, wieczór z grą.
- **Gracze** — Czas gry, sesje i kontrola rodzicielska.
- **Sklep** — Katalog, Orbit i BlackBox.
- **Aktualizacje** — Aktualizacje Twoich tytułów.
- **Znajomi** — Zaproszenia i wspólna gra.
- **Ustawienia** (R3) — Ogólne, dźwięki, wygląd, zachowanie, aktualizacje, sieć, rozwiązywanie problemów i informacje.

## Zrzuty ekranu

| Start | Dom | Gry |
|---|---|---|
| ![Start na telewizorze](../assets/screenshots/pl/tv-home.png) | ![Dom na telewizorze](../assets/screenshots/pl/tv-house.png) | ![Gry na telewizorze](../assets/screenshots/pl/tv-games.png) |
| **Gra zdalna** | **Kontrola rodzicielska** | **Instalacja na kilku PS5** |
| ![Zaproszenie przez link](../assets/screenshots/pl/web-remote-play-invite.png) | ![Zasady gracza](../assets/screenshots/pl/web-parental-controls.png) | ![Instalacja gry](../assets/screenshots/pl/web-install-several-step2.png) |
| **Gracze** | **W przeglądarce** | **Na telefonie** |
| ![Gracze na telewizorze](../assets/screenshots/pl/tv-players.png) | ![Start w przeglądarce](../assets/screenshots/pl/web-home.png) | ![Start na telefonie](../assets/screenshots/pl/web-phone-home.png) |

Więcej w [Multimediach](../media.md) i w [poradnikach](../guides/README.md).

## Jak to działa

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

- **Silnik jest serwerem.** Udostępnia zarówno API, jak i strony internetowe na jednym stałym porcie (52372). Aplikacja na telewizor to tylko klient, jak Twoja przeglądarka: jej zamknięcie nie zatrzymuje ani interfejsu w przeglądarce, ani trwającej instalacji.
- **Ten sam silnik co PS5 Backup Center.** Obie aplikacje na nim działają; każda może zainstalować drugą, a kopie robione przed grą trafiają do miejsca Backup Center.
- **Zainstalowane sklepy są wykrywane.** Orbit i BlackBox są rozpoznawane, gdy są obecne; nic nie zmienia się po ich stronie.
- **Nigdy nie dotyka uruchomionej gry.** Instalacje, przenoszenie i kopiowanie czekają albo najpierw pytają.

## Instalacja

> [!IMPORTANT]
> PS5 Center to homebrew. Wymaga PS5, która już potrafi uruchamiać aplikacje homebrew i payloady. Ten projekt nie dostarcza, nie opisuje ani nie wspiera żadnego sposobu, by to osiągnąć.

### Z ProsperoStore — *planowane*
Gdy pierwsze publiczne wydanie zostanie oznaczone, PS5 Center (`PPSA99951`) zostanie zgłoszone do społecznościowego katalogu [ps5-homebrew-catalog](https://github.com/darkxex/ps5-homebrew-catalog), z którego korzysta ProsperoStore. Aktualizacje będą wtedy pojawiać się po każdym wydaniu na GitHubie.

### Instalacja ręczna — *wraz z pierwszym publicznym wydaniem*
1. Pobierz `PPSA99951.zip` z [najnowszego wydania](https://github.com/consolecenterstudio/ps5-center/releases/latest) i sprawdź jego SHA-256 (publikowany razem z wydaniem).
2. Skopiuj folder `PPSA99951` do folderu homebrew na konsoli i zarejestruj go swoim zwykłym instalatorem homebrew.
3. Uruchom **PS5 Center** z ekranu głównego. Aplikacja sama uruchamia swój silnik.
4. Na telefonie lub komputerze w tej samej sieci otwórz `http://<your-ps5-ip>:52372` i wpisz 6-cyfrowy kod parowania widoczny na telewizorze.

### Aktualizacje
**Ustawienia › Aktualizacje** sprawdza, czy jest nowa wersja, i ją instaluje. Publiczny kanał aktualizacji ruszy wraz z pierwszym wydaniem na GitHubie.

## Zgodność

| Obszar | Status | Uwagi |
|---|---|---|
| **PS5** | ✅ Dostępne | Wymaga zgodnego środowiska natywnego homebrew. Aplikacja nigdy nie modyfikuje systemu. |
| Inne konsole PS5 w sieci | ✅ Dostępne | Karty, gry, dyski, gracze, instalacje; wyłączona konsola jest obsłużona, gdy wróci. |
| Instalacja gier i plików `.pkg` | ✅ Dostępne | Kilka konsol naraz; przenoszenie między dyskami ze sprawdzoną kopią. |
| Orbit · BlackBox | ✅ Dostępne | Po ich stronie tylko odczyt; kopia zapasowa, przenoszenie, kompresja z PS5 Center. |
| Kontrola rodzicielska | ✅ Dostępne | Czas dziennie, przedziały godzinowe, zablokowane gry, kod rodzica. |
| Stan, historia, pamięć i foldery | ✅ Dostępne | Wykresy z 1 h, 24 h lub 7 dni; foldery tylko do odczytu. |
| Czujniki i wentylator (Stan) | ✅ Dostępne, włącz w sekcji Rozwiązywanie problemów | Domyślnie wyłączone: *Odczytaj czujniki*, *Odczyt wentylatora*. |
| Próg wentylatora | 🧪 Próba | Domyślnie wyłączone; ustawiany przez samo PS5 Center; wyłączenie przywraca ustawienie fabryczne. |
| Klatki na sekundę w grze | 🧪 Próba | Domyślnie wyłączone; mierzone przez samo PS5 Center. |
| Graj na stronie | ✅ Dostępne, włącz w sekcji Rozwiązywanie problemów | Domyślnie wyłączone; jakość, parametry połączenia, panel dotykowy. |
| Uruchamianie gry · Oglądanie innej PS5 | 🧪 Próba | Domyślnie wyłączone, włączane w sekcji Rozwiązywanie problemów. |
| Switch | ✅ Konfiguracja wyświetlana | Jego ustawienia i bezpośredni link do ich zmiany. |

### Działa razem z

| Narzędzie | Co robi z nim PS5 Center |
|---|---|
| PS5 Backup Center | Proponowane, gdy go brakuje, instalowane w jednym kroku; ten sam silnik; kopiuje zapisy przed grą |
| Orbit · BlackBox | Karty Sklepu pokazujące, co pobrały |

## Technologie

| Warstwa | Technologia |
|---|---|
| Silnik | C++20, PS5 Payload SDK, LLVM/Clang. Działa jako payload w tle; API HTTP i statyczne strony na porcie 52372. Wspólny z PS5 Backup Center. |
| Aplikacja na telewizor | Natywna aplikacja PS5 w C++20 (`PPSA99951`), oparta na ps5-native-app-boilerplate; własny silnik renderujący, czcionka Inter. |
| Interfejs w przeglądarce | Czysty JavaScript, HTML i CSS — bez frameworka, bez etapu budowania, serwowany przez silnik. |
| Sieć | BearSSL (HTTPS), stos Remote Play z chiaki-ng. |
| Obrazy | libwebp, stb_image, zlib. |

## Plan rozwoju

**Nowość w 1.0**: wszystko z wersji 0.x — konsole, gry, instalacja na kilku PS5, gracze i kontrola rodzicielska, sklep, galeria, powiadomienia, wspólna gra.

**Wkrótce**: publiczny kanał aktualizacji; obraz funkcji *Oglądaj* na telewizorze, z dekoderem PS5, po przetestowaniu; więcej z tego, co dziś jest w fazie *Próba*.

**Rodzina produktów**: PS5 Center i PS5 Backup Center to dwie odrębne aplikacje z własnymi repozytoriami i wersjami, zbudowane na tym samym silniku.

19 języków, osiem motywów i dźwięki są już częścią PS5 Center.

## Podziękowania i licencje

PS5 Center to wolne oprogramowanie na licencji **AGPL-3.0-or-later**, ponieważ gra na stronie i parowanie Remote Play opierają się na chiaki-ng (AGPL-3.0); siostrzana aplikacja PS5 Backup Center pozostaje na GPL-3.0-or-later. Opiera się na pracy tych projektów — dziękujemy. Ta sama lista jest w aplikacji w **Ustawienia › Informacje**.

| Projekt | Licencja | Zastosowanie |
|---|---|---|
| [ps5-native-app-boilerplate](https://github.com/blackbearreloaded/ps5-native-app-boilerplate) | GPL-3.0-or-later | Podstawa aplikacji na telewizor |
| [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) | GPL-3.0 | Biblioteki, nagłówki i narzędzia kompilacji |
| [SharpProspero](https://github.com/SvenGDK/SharpProspero) | GPL-3.0 | Konwersja ELF i podpisywanie aplikacji |
| [garlic-worker](https://github.com/earthonion/garlic-worker) | GPL-3.0 | Obsługa zapisów (wspólny silnik) |
| [PS5 Game Compressor](https://github.com/juma-sayeh/PS5-Game-Compressor) | GPL-3.0 | Kompresja i przenoszenie gier (wspólny silnik) |
| [chiaki-ng](https://github.com/streetpea/chiaki-ng) | AGPL-3.0 | Parowanie Remote Play i gra na stronie |
| [PS5-Suite](https://github.com/manos555555/PS5-Suite) | GPL-3.0 | Pomysł na diodę konsoli (/dev/icc_indicator); bez ponownego użycia kodu |
| [BearSSL](https://bearssl.org) | MIT | HTTPS |
| [libwebp](https://chromium.googlesource.com/webm/libwebp) | BSD-3-Clause | Okładki WebP |
| [zlib](https://zlib.net) | zlib | Kompresja miniatur |
| [stb_image](https://github.com/nothings/stb) | MIT / domena publiczna | Dekodowanie okładek |
| [Inter](https://rsms.me/inter) | SIL OFL 1.1 | Czcionka interfejsu |
| [LLVM / Clang](https://llvm.org) | Apache-2.0 z wyjątkami LLVM | Kompilator |
| [PlayStation-Titles](https://github.com/andshrew/PlayStation-Titles) | MIT | Nazwy gier PS4 / PS5 |
| [Prospero Patches](https://prosperopatches.com) | Usługa publiczna | Oficjalne ikony |

**Dziękujemy także** Orbit i BlackBox (ergonomia sklepu) oraz społeczności homebrew PS5.

## Współtworzenie

Najbardziej przydatne są teraz zgłoszenia błędów, tłumaczenia i przetestowane konfiguracje (ile konsol, jakie dyski). Przeczytaj [CONTRIBUTING.md](../../CONTRIBUTING.md), a potem otwórz [zgłoszenie](https://github.com/consolecenterstudio/ps5-center/issues/new/choose). Problemy z bezpieczeństwem: zobacz [SECURITY.md](../../SECURITY.md) — prosimy nie otwierać publicznego zgłoszenia.

## Najczęstsze pytania

<details><summary><b>Czy może uszkodzić grę, w którą ktoś właśnie gra?</b></summary>

Nie. Instalacje, przenoszenie i kopiowanie nigdy nie działają na grze w toku; plik `.pkg` nigdy nie jest instalowany na konsoli, na której trwa gra. Przenoszenie usuwa oryginał dopiero po sprawdzeniu kopii.
</details>

<details><summary><b>Czy potrzebuję też PS5 Backup Center?</b></summary>

Nie, PS5 Center działa samodzielnie. Jeśli brakuje Backup Center, PS5 Center proponuje je jeden raz i instaluje w jednym kroku; jest potrzebne tylko do funkcji *Zapisz przed grą*.
</details>

<details><summary><b>Czy dziecko może obejść kontrolę rodzicielską?</b></summary>

Kod rodzica jest wymagany przy każdej zmianie, także w sekcji Rozwiązywanie problemów; *Zapomniany kod* działa tylko na telewizorze i usuwa kod po 24 godzinach; zmiana zegara konsoli nie zeruje licznika; zablokowana gra jest zamykana nawet po uruchomieniu z menu PS5.
</details>

<details><summary><b>Czy pokazuje mój adres zaproszonym znajomym?</b></summary>

Nie. Zaproszenia używają linku, kodu QR albo krótkiego kodu, a żaden adres nigdy nie jest pokazywany. Każdego gościa akceptujesz, odrzucasz, usuwasz lub blokujesz.
</details>

<details><summary><b>Czy to naprawdę za darmo?</b></summary>

Tak, i z otwartym kodem (AGPL-3.0-or-later). Nic nie jest ukryte za opłatą.
</details>

## Historia zmian

Każda wersja i to, co przyniosła: [CHANGELOG.md](../../CHANGELOG.md) — ta sama historia co w **Ustawienia › Nowości** w aplikacji.

## Wesprzyj

PS5 Center jest darmowy i taki zostanie: nic nie jest zablokowane, wszyscy dostają te same funkcje i aktualizacje. Tworzy go jeden niezależny programista, w wolnym czasie i na własnych konsolach. Jeśli pomaga w twoim domu, możesz pomóc pokryć koszty konsol testowych, dysków i narzędzi. Dziękuję! W aplikacji: ♥ w prawym górnym rogu lub Ustawienia › Wesprzyj projekt.

### Krypto

| Coin | Network | Address |
|---|---|---|
| BTC | Bitcoin | `16J2KqxzzAwqrbdtsBAXLcfXySH3WEqvas` |
| ETH | Ethereum (ERC20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| BNB | BNB Smart Chain (BEP20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| SOL | Solana | `EyiGLmxw1b1AZxhVmpfP4cXYGTDuYJaWXonvKww2hDaD` |

Wysyłaj tylko w sieci podanej przy każdym adresie, w przeciwnym razie przelew przepadnie. Ko-fi i Patreon pojawią się wkrótce.

### Prezenty

Wolisz podarować coś innego? Mile widziane są karty podarunkowe (PlayStation Store, Amazon, Steam), podarowana subskrypcja (narzędzia AI, kredyty API, usługi) lub sprzęt testowy. Kody podarunkowe, podarowane subskrypcje lub link do listy życzeń wyślij do studia: **consolecenterstudio@gmail.com**. Nigdy nie udostępniaj konta: często jest to sprzeczne z zasadami usługi i ryzykowne dla ciebie.

### Projekty do sfinansowania

Kolejne projekty, **PS5 Connector** (złącza dla NAS, zasobów współdzielonych i chmury) oraz więcej z tego, co dziś jest w fazie *Próba*, dostaną własne cele i wskaźnik postępu, widoczne tutaj i w aplikacji (Ustawienia › Projekty do sfinansowania).

### Zgłoś problem

Błędy i pomysły: [Issues](https://github.com/consolecenterstudio/ps5-center/issues/new/choose) · pytania i podziękowania: [Discussions](https://github.com/consolecenterstudio/ps5-center/discussions). ⭐ dla repozytorium też pomaga.

---

<p align="center">
  <sub>PS5 Center to niezależny projekt społecznościowy Console Center Studio, niepowiązany z Sony Interactive Entertainment ani Nintendo i przez nie niepopierany.<br>
  „PlayStation”, „PS5”, „PS4” i „Nintendo Switch” są znakami towarowymi ich właścicieli.</sub>
</p>

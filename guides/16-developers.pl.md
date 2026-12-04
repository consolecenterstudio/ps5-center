# Deweloperzy i projekt

Jak zbudowane jest PS5 Center, jego licencja i jak współtworzyć.

## Gdzie to znaleźć

GitHub: repozytorium PS5 Center, jego pliki README, CONTRIBUTING i SECURITY.

## Kroki

1. Silnik działa na konsoli jako payload w tle. Udostępnia API HTTP i strony web na porcie 52372; aplikacja na telewizor jest klientem, jak Twoja przeglądarka.
2. Silnik jest wspólny z PS5 Backup Center. Aplikacja na telewizor (PPSA99951) to natywna aplikacja w C++20; interfejs web to czysty JavaScript, HTML i CSS, bez frameworka i bez kroku budowania.
3. PS5 Center to wolne oprogramowanie na licencji AGPL-3.0-or-later, ponieważ gra na stronie i parowanie Remote Play opierają się na chiaki-ng.
4. Najbardziej przydatne są zgłoszenia błędów, tłumaczenia i przetestowane konfiguracje. Przeczytaj CONTRIBUTING, a potem otwórz zgłoszenie.
5. Problemy z bezpieczeństwem: postępuj według SECURITY i nie otwieraj publicznego zgłoszenia.

## Bezpieczeństwo i uwagi

Nigdy nie umieszczaj adresu IP, kodu parowania ani prawdziwej nazwy konsoli czy gracza w zgłoszeniu lub na zrzucie ekranu.

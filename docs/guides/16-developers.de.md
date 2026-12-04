# Entwickler und Projekt

Wie PS5 Center gebaut ist, seine Lizenz und wie Sie beitragen können.

## Wo Sie es finden

GitHub: das Repository von PS5 Center, seine Dateien README, CONTRIBUTING und SECURITY.

## Schritte

1. Die Engine läuft auf der Konsole als Payload im Hintergrund. Sie liefert die HTTP-API und die Webseiten auf Port 52372; die TV-App ist ein Client wie Ihr Browser.
2. Die Engine wird mit PS5 Backup Center geteilt. Die TV-App (PPSA99951) ist eine native C++20-App; die Weboberfläche ist reines JavaScript, HTML und CSS, ohne Framework und ohne Build-Schritt.
3. PS5 Center ist freie Software unter AGPL-3.0-or-later, weil das Spielen in der Seite und die Remote-Play-Kopplung auf chiaki-ng aufbauen.
4. Fehlermeldungen, Übersetzungen und getestete Setups sind die nützlichsten Beiträge. Lesen Sie CONTRIBUTING und eröffnen Sie dann ein Issue.
5. Sicherheitsprobleme: Folgen Sie SECURITY und eröffnen Sie kein öffentliches Issue.

## Sicherheit und Vorsicht

Setzen Sie nie eine IP-Adresse, einen Kopplungscode oder den echten Namen einer Konsole oder eines Spielers in ein Issue oder einen Screenshot.

# Ontwikkelaars en project

Hoe PS5 Center is gebouwd, de licentie, en hoe je kunt bijdragen.

## Waar je het vindt

GitHub: de repository van PS5 Center, met de bestanden README, CONTRIBUTING en SECURITY.

## Stappen

1. De engine draait op de console als payload op de achtergrond. Hij levert de HTTP-API en de webpagina's op poort 52372; de tv-app is een client, net als je browser.
2. De engine wordt gedeeld met PS5 Backup Center. De tv-app (PPSA99951) is een native C++20-app; de webinterface is gewoon JavaScript, HTML en CSS, zonder framework of buildstap.
3. PS5 Center is vrije software onder AGPL-3.0-or-later, omdat spelen in de pagina en het koppelen voor Remote Play voortbouwen op chiaki-ng.
4. Bugmeldingen, vertalingen en geteste opstellingen zijn de nuttigste bijdragen. Lees CONTRIBUTING en open dan een issue.
5. Beveiligingsproblemen: volg SECURITY en open geen openbare issue.

## Veiligheid en aandacht

Zet nooit een IP-adres, een koppelcode of de echte naam van een console of speler in een issue of een schermafbeelding.

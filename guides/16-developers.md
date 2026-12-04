# Developers and project

How PS5 Center is built, its licence, and how to contribute.

## Where to find it

GitHub: the PS5 Center repository, its README, CONTRIBUTING and SECURITY files.

## Steps

1. The engine runs on the console as a background payload. It serves the HTTP API and the web pages on port 52372; the TV app is a client, like your browser.
2. The engine is shared with PS5 Backup Center. The TV app (PPSA99951) is a native C++20 app; the web interface is plain JavaScript, HTML and CSS, without a framework or a build step.
3. PS5 Center is free software under AGPL-3.0-or-later, because in-page play and Remote Play pairing build on chiaki-ng.
4. Bug reports, translations and tested setups are the most useful contributions. Read CONTRIBUTING, then open an issue.
5. Security problems: follow SECURITY and do not open a public issue.

## Safety and attention

Never put an IP address, a pairing code or a real console or player name in an issue or a screenshot.

# Desenvolvedores e projeto

Como o PS5 Center é feito, sua licença e como contribuir.

## Onde encontrar

GitHub: o repositório do PS5 Center, seus arquivos README, CONTRIBUTING e SECURITY.

## Passos

1. O motor roda no console como um payload em segundo plano. Ele serve a API HTTP e as páginas web na porta 52372; o app da TV é um cliente, como o seu navegador.
2. O motor é compartilhado com o PS5 Backup Center. O app da TV (PPSA99951) é um app nativo em C++20; a interface web é JavaScript, HTML e CSS puros, sem framework nem etapa de build.
3. O PS5 Center é software livre sob AGPL-3.0-or-later, porque o jogo na página e o pareamento Remote Play se baseiam no chiaki-ng.
4. Relatos de bugs, traduções e configurações testadas são as contribuições mais úteis. Leia o CONTRIBUTING e depois abra uma issue.
5. Problemas de segurança: siga o SECURITY e não abra uma issue pública.

## Segurança e atenção

Nunca coloque um endereço IP, um código de pareamento ou o nome real de um console ou de um jogador em uma issue ou captura de tela.

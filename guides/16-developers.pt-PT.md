# Programadores e projeto

Como o PS5 Center é feito, a sua licença e como contribuir.

## Onde encontrar

GitHub: o repositório do PS5 Center, os ficheiros README, CONTRIBUTING e SECURITY.

## Passos

1. O motor corre na consola como um payload em segundo plano. Serve a API HTTP e as páginas web na porta 52372; a app da TV é um cliente, como o seu navegador.
2. O motor é partilhado com o PS5 Backup Center. A app da TV (PPSA99951) é uma app nativa em C++20; a interface web é JavaScript, HTML e CSS simples, sem framework nem passo de compilação.
3. O PS5 Center é software livre sob AGPL-3.0-or-later, porque o jogo na página e a associação Remote Play assentam no chiaki-ng.
4. Relatórios de erros, traduções e configurações testadas são as contribuições mais úteis. Leia o CONTRIBUTING e depois abra uma issue.
5. Problemas de segurança: siga o SECURITY e não abra uma issue pública.

## Segurança e atenção

Nunca coloque um endereço IP, um código de associação ou o nome real de uma consola ou de um jogador numa issue ou numa captura de ecrã.

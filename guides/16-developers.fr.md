# Développeurs et projet

Comment PS5 Center est construit, sa licence, et comment contribuer.

## Où le trouver

GitHub : le dépôt de PS5 Center, ses fichiers README, CONTRIBUTING et SECURITY.

## Étapes

1. Le moteur tourne sur la console comme payload en arrière-plan. Il sert l'API HTTP et les pages web sur le port 52372 ; l'appli télé est un client, comme votre navigateur.
2. Le moteur est partagé avec PS5 Backup Center. L'appli télé (PPSA99951) est une appli native en C++20 ; l'interface web est en JavaScript, HTML et CSS simples, sans framework ni étape de compilation.
3. PS5 Center est un logiciel libre sous AGPL-3.0-or-later, car le jeu dans la page et l'appairage Remote Play s'appuient sur chiaki-ng.
4. Les signalements de bogues, les traductions et les configurations testées sont les contributions les plus utiles. Lisez CONTRIBUTING, puis ouvrez un signalement.
5. Problèmes de sécurité : suivez SECURITY et n'ouvrez pas de signalement public.

## Sécurité et points d'attention

Ne mettez jamais d'adresse IP, de code d'appairage ni de vrai nom de console ou de joueur dans un signalement ou une capture d'écran.

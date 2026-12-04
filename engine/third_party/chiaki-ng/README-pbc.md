# chiaki-ng dans PS5 Center

chiaki-ng (https://github.com/streetpea/chiaki-ng), client libre de Lecture à distance, sous licence
**AGPL-3.0 avec exception OpenSSL** (`LICENSE`, texte de chiaki-ng). Acceptée par le propriétaire le 26/11 pour PS5 Center 0.4.

Rien n'est copié tel quel ici : le code est **porté** en C++ dans le moteur, avec les tables et constantes de chiaki-ng.

| Notre fichier | Porté de (chiaki-ng, branche main, lu le 27/11) |
|---|---|
| `engine/src/rp/rp.cpp`, `rp.hpp` | `lib/src/regist.c` (association par PIN, PS5), `lib/src/rpcrypt.c` (tables PS5, AES-CFB, vecteur HMAC) |

Valeurs d'essai reprises de `test/rpcrypt.c` (vecteur et clé de l'association PS5) dans `engine/tests/test_main.cpp`.
Crédit montré dans l'appli (`engine/web/credits.json`, Paramètres › À propos et crédits, télé et web).

<p align="center">
  <img src="../assets/banner-ps5-center.svg" alt="PS5 Center — toutes les PS5 de la maison" width="100%">
</p>

[English](../../README.md) · [Français](README.fr.md) · Français (Canada) · [Español](README.es.md) · [Español (Latinoamérica)](README.es-419.md) · [Português (Brasil)](README.pt-BR.md) · [Português (Portugal)](README.pt-PT.md) · [Deutsch](README.de.md) · [Italiano](README.it.md) · [Nederlands](README.nl.md) · [Polski](README.pl.md) · [Türkçe](README.tr.md) · [Русский](README.ru.md) · [简体中文](README.zh-Hans.md) · [繁體中文](README.zh-Hant.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Tiếng Việt](README.vi.md) · [العربية](README.ar.md)

<p align="center">
  <a href="../../CHANGELOG.md"><img alt="Version" src="https://img.shields.io/badge/version-1.0.0-7cc4ff?style=flat-square&labelColor=0a1729"></a>
  <a href="../../LICENSE"><img alt="Licence : AGPL-3.0-or-later" src="https://img.shields.io/badge/licence-AGPL--3.0--or--later-3d8bff?style=flat-square&labelColor=0a1729"></a>
  <img alt="Plateforme : PS5" src="https://img.shields.io/badge/plateforme-PS5%20(homebrew)-e8f1fb?style=flat-square&labelColor=0a1729">
  <img alt="19 langues" src="https://img.shields.io/badge/langues-19-f0b867?style=flat-square&labelColor=0a1729">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-7cc4ff?style=flat-square&labelColor=0a1729">
</p>

<p align="center">
  <b>Toutes les PS5 de la maison depuis une seule : jouer à distance, contrôle parental, installations sur plusieurs consoles, jeux, joueurs et santé.</b><br>
  Un moteur sur la console, une appli télé à la manette, la même interface dans n'importe quel navigateur. Sans PC, sans autre outil.
</p>

<p align="center">
  <a href="#les-points-forts">Points forts</a> ·
  <a href="#installer">Installer</a> ·
  <a href="#fonctions">Fonctions</a> ·
  <a href="#comment-ça-marche">Comment ça marche</a> ·
  <a href="#compatibilité">Compatibilité</a> ·
  <a href="#feuille-de-route">Feuille de route</a> ·
  <a href="#questions-fréquentes">FAQ</a> ·
  <a href="../guides/README.md">Guides</a>
</p>

---

## Vos consoles. Vos joueurs. Au même endroit.

PS5 Center rassemble toutes vos PS5 : ce que joue chacune, tous vos jeux d'une console à l'autre, des installations sur plusieurs consoles à la fois, les joueurs et le contrôle parental, une boutique, une galerie et la santé des consoles — depuis la télé ou le navigateur. Un logiciel libre, sans abonnement.

## Les points forts

- **Jouer à distance** — invitez un ami à jouer sur votre PS5 par un lien, un QR code ou un code court : il demande à
  entrer, vous acceptez, la salle se verrouille, et aucune adresse n'est jamais affichée. Et jouez à une PS5 dans le
  navigateur, avec un pavé tactile sous le doigt sur le cellulaire (*Disponible, à activer dans Dépannage*).
- **Un contrôle parental qui tient** — par joueur : durée par jour, plages horaires, jeux bloqués, code parent. Un jeu
  bloqué est fermé même lancé depuis le menu de la PS5. Du temps en plus se demande à la télé et s'accorde depuis un cellulaire.
- **Installer sur plusieurs PS5 à la fois** — un jeu ou un `.pkg`, cochez les consoles, suivez chaque installation ;
  une console éteinte le reçoit à son retour.
- **Toute la maison sur un écran** — ce que joue chaque PS5, par qui, depuis quand, le stockage et la santé de chacune.
- **Le bilan de la maison** — le mois ou l'année de toutes vos PS5 : temps de jeu, joueurs, trophées, moments forts.
- **La galerie** — recadrer une capture, couper un clip, sans jamais toucher à l'original.

## Pourquoi

Avec deux ou trois PS5 à la maison, on s'y perd vite. Quelle console a quel jeu ? Qui a joué à quoi cette semaine ? Y a-t-il la place pour la prochaine installation, et sur quel disque ? L'autre console est-elle seulement allumée ? Les réponses sont éparpillées dans les menus de chaque console.

PS5 Center y répond depuis n'importe laquelle. Il voit les autres consoles du réseau, liste leurs jeux, leurs disques et leurs joueurs, installe un jeu ou un `.pkg` sur plusieurs à la fois et suit le temps de jeu et les règles parentales — sans jamais toucher à un jeu en cours.

C'est l'appli sœur de **[PS5 Backup Center](https://github.com/consolecenterstudio/ps5-backup-center)**, dans une petite famille d'outils libres et gratuits construits sur le même moteur (voir le [profil de l'organisation](https://github.com/consolecenterstudio)). Ce sont deux applis distinctes : chacune peut installer l'autre en un geste, et elles partagent le même moteur.

> [!NOTE]
> **État : première version publique.** L'appli sert tous les jours sur les consoles du développeur. Tout ce qui est marqué *Disponible* ci-dessous fonctionne aujourd'hui ; ce qui est marqué *Disponible, à activer dans Dépannage* fonctionne aussi, une fois activé ; ce qui est marqué *En essai* est coupé par défaut et s'active dans **Dépannage** ; ce qui est marqué *Prévu* n'est pas encore dans l'appli.

## Fonctions

<table>
<tr>
<td width="50%" valign="top">

### Vos PS5
- **Toutes les consoles sur un écran** — chaque carte montre ce qui se joue, par qui, le stockage (interne, USB, étendu, M.2) avec la place libre et totale, et un bouton *Détails*.
- **Les versions d'un coup d'œil** — les versions de PS5 Backup Center et de PS5 Center installées sur chaque autre console.
- **Santé, pour chaque PS5** — températures, ventilateur, charge et mémoire avec *Lire les capteurs* et *Lire le ventilateur* — *Disponible, à activer dans Dépannage* (un simple « capteurs coupés » sinon), avec leurs courbes sur 1 h, 24 h ou 7 jours ; durée allumée, disques avec une barre de place.
- **Ventilateurs** — le seuil des ventilateurs (60 à 80 °C), réglé par PS5 Center lui-même (*En essai*) ; le couper remet le réglage d'usine.
- **Stockage et dossiers** — chaque disque d'une console avec sa place, et ses dossiers à parcourir, en lecture seule.
- **En jeu** — pendant une partie : le jeu, depuis combien de temps il tourne, la chaleur, le ventilateur et les images par seconde mesurées par PS5 Center (*En essai*) ; un bandeau sur la télé à la demande, avec l'heure et la date, et des alertes prudentes, coupées par défaut.
- **Journal du moteur** — les dernières lignes du moteur d'une console, les plus récentes en haut, avec recherche ; en lecture seule.

</td>
<td width="50%" valign="top">

### Jeux
- **Tous vos jeux ensemble** — les jeux de chaque PS5, avec temps de jeu et dernière sauvegarde ; recherche, tri, ou une seule console.
- **Grille de jaquettes** — de grandes jaquettes avec les consoles qui ont chaque jeu ; la liste reste là.
- **Des vues toujours visibles** — Bibliothèque, À sauvegarder, Organiser, Soirée jeu, en pastilles à côté du titre ; □ passe à la suivante.
- **Déplacer un jeu vers un autre disque** — place vérifiée d'abord, sauvegarde de la partie d'abord si on veut ; l'original n'est retiré qu'après une copie vérifiée.

</td>
</tr>
<tr>
<td valign="top">

### Installer partout
- **Installer sur plusieurs PS5** — choisissez un jeu, cochez vos consoles, suivez chaque installation sur un écran ; une console éteinte reçoit le jeu à son retour. Arrêter, relancer, rapport gardé.
- **Installer un `.pkg` sur une autre PS5** — les paquets de cette console, les plus gros d'abord, avec la place libre là-bas ; la copie est vérifiée, puis l'autre console l'installe. Jamais pendant une partie là-bas.
- **Boutique** — le catalogue, avec *Installer ici* grisé et la raison quand un titre vient d'ailleurs ; *Gérer ce titre* le confie à la Boutique par un simple reçu, rien n'est changé dans l'appli.
- **Onglets Orbit et BlackBox** — les jeux qu'ils ont téléchargés, avec jaquettes et filtres : sauvegarder, déplacer, compresser, libérer de la place. Rien n'est changé de leur côté.

</td>
<td valign="top">

### Joueurs et famille
- **Joueurs** — les sessions de jeu par jour avec horaires, durée et compte ; totaux sur 7 et 30 jours ; *Joué cette semaine* dans l'Accueil avec de grandes jaquettes.
- **Contrôle parental** — par joueur : durée par jour, plages horaires, jeux bloqués, rappel à l'écran, et un code parent demandé à chaque changement. Un jeu bloqué est fermé même lancé depuis le menu de la PS5, après 60 secondes d'avertissement. Changer l'heure de la console ne trompe pas le compteur.
- **Sauvegarder avant de jouer** — par joueur, coupé par défaut : la partie est copiée à la place de Backup Center avant que le jeu démarre ; au plus une copie par 30 minutes et 5 par jeu et par joueur.
- **Reprendre, sur toutes les PS5** — le dernier jeu de chaque joueur, la PS5 où il jouait et l'état de sa partie ; *Reprendre…* le lance ici ou là-bas. Des jeux seulement, jamais une appli.
- **Soirée jeu** — choisissez un jeu et vos consoles, voyez ce qui manque, lancez partout, puis un résumé. Le lancement d'un jeu est *En essai*.
- **Bilan de la maison** — le mois ou l'année de toutes vos PS5 : temps de jeu, sessions, jeux, chaque joueur et son jeu préféré, la soirée record, les trophées et les platines ; en tête, la dernière session (jeu, durée, trophées gagnés pendant).
- **Moments forts** — une frise des premières fois, des platines et des grands caps de temps de jeu, sur toutes les PS5.
- **Du temps en plus** — un joueur le demande depuis la télé, un parent l'accorde ou le refuse depuis son cellulaire.

</td>
</tr>
<tr>
<td valign="top">

### Jouer ensemble
- **Inviter à jouer** — un lien, un QR code ou un code court ; chaque invité demande à entrer, vous acceptez, refusez, retirez ou bloquez ; la salle peut être verrouillée et aucune adresse n'est jamais affichée.
- **Jouer dans la page** — *Disponible, à activer dans Dépannage* : la PS5 dans le navigateur : *Qualité* (540p, 720p ou 1080p, 30 ou 60 images/s, débit), *Chiffres* (délai, images/s, débit, images perdues) et un pavé tactile sous le doigt sur un cellulaire.
- **Qualité de la liaison** — Excellent, Bon, Jouable ou Faible pour chaque console, et une question avant de couper la partie des amis.
- **Regarder la partie d'une autre PS5** — *En essai* : le joueur accepte ou refuse et sa manette n'est jamais prise ; 4 spectateurs au plus ; sur une liaison faible, *Regarder en 540p*. Sur le web, la page de jeu montre la partie ; à la télé, l'image viendra avec le décodeur de la PS5.

</td>
<td valign="top">

### Accueil, galerie, interface
- **Une page Accueil** — ce qui se joue maintenant, ce qui reste à faire, les dernières notifications ; le pavé tactile y ramène de partout. Chaque tuile peut être masquée jusqu'à ce qu'elle change.
- **Notifications** — des fenêtres surgissantes, le nombre de non lues dans la barre L3, une carte *À faire* quand une alerte sérieuse attend ; chacune se marque vue ou s'efface, une par une. Backup Center est proposé une fois s'il manque.
- **Quoi de neuf** — après chaque mise à jour, une fenêtre montre ses nouveautés, une seule fois ; une version plus récente est annoncée dans l'Accueil et par une notification.
- **Galerie sur la télé** — vignettes des captures et des clips, images en grand avec ← →, HDR ramené en SDR ; les clips montrent leur durée et se regardent sur le web.
- **Galerie › Éditer** — recadrer une capture en nouvelle image (1:1, 4:3, 9:16, 16:9, zoom), couper un clip en nouvelle vidéo (pendant la lecture sur le web, sur une barre de temps à la manette sur la télé) et renommer vos copies ; l'original n'est jamais modifié.
- **Commencer et Paramètres** — un premier écran commun aux deux applis à la première installation, une page *Commencer* qui dit la prochaine étape ; Paramètres › Général dans l'ordre naturel (Langue, Thème, Sons, Notifications), thèmes en vignettes.
- **Les mêmes commandes que Backup Center** — L1 / R1 changent d'onglet, L3 ouvre toute la barre, □ vue suivante, R3 Paramètres ; *Annuler* d'abord dans chaque confirmation.
- **Télé et web à parité** — cellulaire ou ordinateur, de droite à gauche en arabe ; **19 langues**, 8 thèmes, des sons.

</td>
</tr>
</table>

## Votre centre de notifications, directement dans l'Accueil

L'Accueil montre ce que joue chaque console, ce qui reste à faire, les dernières notifications et les jeux joués cette semaine. Ouvrez une carte pour voir la console ou le jeu concerné ; masquez une tuile jusqu'à ce que quelque chose change.

## S'y retrouver

- **Accueil** — Ce qui se joue, les cartes À faire et les notifications.
- **Maison** — Vos PS5 seulement : stockage, versions, santé, détails.
- **Jeux** — Tous les jeux de toutes les consoles ; bibliothèque, à sauvegarder, organiser, soirée jeu.
- **Joueurs** — Temps de jeu, sessions et contrôle parental.
- **Boutique** — Catalogue, Orbit et BlackBox.
- **Mises à jour** — Les mises à jour de vos titres.
- **Amis** — Invitations et jeu à plusieurs.
- **Paramètres** (R3) — Général, sons, affichage, comportement, mises à jour, réseau, dépannage et à propos.

## Captures d'écran

| Accueil | Maison | Jeux |
|---|---|---|
| ![L'Accueil sur la télé](../assets/screenshots/fr-CA/tv-home.png) | ![La Maison sur la télé](../assets/screenshots/fr-CA/tv-house.png) | ![Les Jeux sur la télé](../assets/screenshots/fr-CA/tv-games.png) |
| **Jouer à distance** | **Contrôle parental** | **Installer sur plusieurs PS5** |
| ![Inviter par un lien](../assets/screenshots/fr-CA/web-remote-play-invite.png) | ![Les règles d'un joueur](../assets/screenshots/fr-CA/web-parental-controls.png) | ![Installer un jeu](../assets/screenshots/fr-CA/web-install-several-step2.png) |
| **Joueurs** | **Dans le navigateur** | **Sur un cellulaire** |
| ![Les Joueurs sur la télé](../assets/screenshots/fr-CA/tv-players.png) | ![L'Accueil dans le navigateur](../assets/screenshots/fr-CA/web-home.png) | ![L'Accueil sur un cellulaire](../assets/screenshots/fr-CA/web-phone-home.png) |

Davantage dans [Médias](../media.md) et dans les [guides](../guides/README.md).

## Comment ça marche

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

- **Le moteur est le serveur.** Il sert l'API et les pages web sur un seul port fixe (52372). L'appli télé n'est qu'un client, comme votre navigateur : la fermer n'arrête ni l'interface web ni une installation en cours.
- **Le même moteur que PS5 Backup Center.** Les deux applis tournent dessus ; chacune peut installer l'autre, et les sauvegardes faites avant de jouer vont à la place de Backup Center.
- **Les boutiques installées sont détectées.** Orbit et BlackBox sont reconnus quand ils sont là ; rien n'est changé de leur côté.
- **Jamais un jeu en cours.** Installations, déplacements et copies attendent, ou demandent d'abord.

## Installer

> [!IMPORTANT]
> PS5 Center est un homebrew. Il faut une PS5 qui fait déjà tourner des applis homebrew et des payloads. Ce projet ne fournit, ne documente et n'accompagne aucun moyen d'y arriver.

### Par ProsperoStore — *prévu*
Dès que la première version publique sera publiée, PS5 Center (`PPSA99951`) sera proposé au catalogue communautaire [ps5-homebrew-catalog](https://github.com/darkxex/ps5-homebrew-catalog) utilisé par ProsperoStore. Les mises à jour suivront ensuite chaque version GitHub.

### Installation manuelle — *avec la première version publique*
1. Téléchargez `PPSA99951.zip` depuis la [dernière version](https://github.com/consolecenterstudio/ps5-center/releases/latest) et vérifiez son SHA-256 (publié avec la version).
2. Copiez le dossier `PPSA99951` dans le dossier homebrew de la console et inscrivez-le avec votre installeur homebrew habituel.
3. Lancez **PS5 Center** depuis l'écran d'accueil. L'appli démarre son moteur toute seule.
4. Sur un cellulaire ou un ordinateur du même réseau, ouvrez `http://<ip-de-votre-ps5>:52372` et saisissez le code d'appairage à 6 chiffres affiché sur la télé.

### Mises à jour
**Paramètres › Mises à jour** cherche une nouvelle version et l'installe. Le canal public de mises à jour ouvre avec la première version GitHub.

## Compatibilité

| Domaine | État | Remarques |
|---|---|---|
| **PS5** | ✅ Disponible | Demande un environnement homebrew natif compatible. L'appli ne modifie jamais le système. |
| Autres PS5 du réseau | ✅ Disponible | Cartes, jeux, disques, joueurs, installations ; une console éteinte est servie à son retour. |
| Installations de jeux et de `.pkg` | ✅ Disponible | Plusieurs consoles à la fois ; déplacements entre disques avec copie vérifiée. |
| Orbit · BlackBox | ✅ Disponible | Lecture seule de leur côté ; sauvegarder, déplacer, compresser depuis PS5 Center. |
| Contrôle parental | ✅ Disponible | Durée par jour, plages horaires, jeux bloqués, code parent. |
| Santé, historique, stockage et dossiers | ✅ Disponible | Courbes sur 1 h, 24 h ou 7 jours ; dossiers en lecture seule. |
| Capteurs et ventilateur (Santé) | ✅ Disponible, à activer dans Dépannage | Coupés par défaut : *Lire les capteurs*, *Lire le ventilateur*. |
| Seuil des ventilateurs | 🧪 En essai | Coupé par défaut ; réglé par PS5 Center lui-même ; le couper remet le réglage d'usine. |
| Images par seconde en jeu | 🧪 En essai | Coupé par défaut ; mesurées par PS5 Center lui-même. |
| Jouer dans la page | ✅ Disponible, à activer dans Dépannage | Coupé par défaut ; qualité, chiffres de la liaison, pavé tactile. |
| Lancer un jeu · Regarder une autre PS5 | 🧪 En essai | Coupé par défaut, s'active dans Dépannage. |
| Switch | ✅ Configuration affichée | Ses réglages et un accès direct pour les ajuster. |

### Fonctionne avec

| Outil | Ce qu'en fait PS5 Center |
|---|---|
| PS5 Backup Center | Proposé s'il manque, installé en un geste ; même moteur ; sauvegarde les parties avant de jouer |
| Orbit · BlackBox | Onglets de la Boutique avec ce qu'ils ont téléchargé |

## Technique

| Couche | Technologie |
|---|---|
| Moteur | C++20, PS5 Payload SDK, LLVM/Clang. Tourne en payload de fond ; API HTTP et web statique sur le port 52372. Partagé avec PS5 Backup Center. |
| Appli télé | Appli PS5 native en C++20 (`PPSA99951`), basée sur ps5-native-app-boilerplate ; rendu maison, police Inter. |
| Interface web | JavaScript, HTML et CSS simples — sans framework ni étape de compilation, servis par le moteur. |
| Réseau | BearSSL (HTTPS), pile Remote Play issue de chiaki-ng. |
| Images | libwebp, stb_image, zlib. |

## Feuille de route

**Nouveau en 1.0** : tout ce qu'ont apporté les versions 0.x — consoles, jeux, installations sur plusieurs PS5, joueurs et contrôle parental, boutique, galerie, notifications, jeu à plusieurs.

**Ensuite** : le canal public de mises à jour ; l'image de *Regarder* à la télé, avec le décodeur de la PS5, une fois essayée ; davantage de ce qui est *En essai* aujourd'hui.

**La famille** : PS5 Center et PS5 Backup Center sont deux applis distinctes, avec leur propre dépôt et leurs propres versions, construites sur le même moteur.

Les 19 langues, les huit thèmes et les sons font déjà partie de PS5 Center.

## Remerciements et licences

PS5 Center est un logiciel libre sous **AGPL-3.0-or-later**, parce que le jeu dans la page et l'association Remote Play reposent sur chiaki-ng (AGPL-3.0) ; son appli sœur PS5 Backup Center reste sous GPL-3.0-or-later. Il repose sur le travail de ces projets — merci. La même liste est dans l'appli, sous **Paramètres › À propos**.

| Projet | Licence | Sert à |
|---|---|---|
| [ps5-native-app-boilerplate](https://github.com/blackbearreloaded/ps5-native-app-boilerplate) | GPL-3.0-or-later | Base de l'appli télé |
| [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) | GPL-3.0 | Bibliothèques, en-têtes et chaîne de compilation |
| [SharpProspero](https://github.com/SvenGDK/SharpProspero) | GPL-3.0 | Conversion ELF et signature de l'appli |
| [garlic-worker](https://github.com/earthonion/garlic-worker) | GPL-3.0 | Gestion des sauvegardes (moteur partagé) |
| [PS5 Game Compressor](https://github.com/juma-sayeh/PS5-Game-Compressor) | GPL-3.0 | Compression et déplacement des jeux (moteur partagé) |
| [chiaki-ng](https://github.com/streetpea/chiaki-ng) | AGPL-3.0 | Association Remote Play et jeu dans la page |
| [PS5-Suite](https://github.com/manos555555/PS5-Suite) | GPL-3.0 | L'idée de la LED de la console (/dev/icc_indicator) ; aucun code repris |
| [BearSSL](https://bearssl.org) | MIT | HTTPS |
| [libwebp](https://chromium.googlesource.com/webm/libwebp) | BSD-3-Clause | Jaquettes WebP |
| [zlib](https://zlib.net) | zlib | Compression des vignettes |
| [stb_image](https://github.com/nothings/stb) | MIT / domaine public | Décodage des jaquettes |
| [Inter](https://rsms.me/inter) | SIL OFL 1.1 | Police de l'interface |
| [LLVM / Clang](https://llvm.org) | Apache-2.0 avec exceptions LLVM | Compilateur |
| [PlayStation-Titles](https://github.com/andshrew/PlayStation-Titles) | MIT | Noms des jeux PS4 / PS5 |
| [Prospero Patches](https://prosperopatches.com) | Service public | Icônes officielles |

**Merci aussi à** Orbit et BlackBox (ergonomie de la boutique) et à la communauté homebrew PS5.

## Contribuer

Les signalements de bogues, les traductions et les configurations essayées (combien de consoles, quels disques) sont les contributions les plus utiles pour l'instant. Lisez [CONTRIBUTING.md](../../CONTRIBUTING.md), puis ouvrez un [billet](https://github.com/consolecenterstudio/ps5-center/issues/new/choose). Problèmes de sécurité : voir [SECURITY.md](../../SECURITY.md) — merci de ne pas ouvrir de billet public.

## Questions fréquentes

<details><summary><b>Peut-il abîmer un jeu en cours de partie ?</b></summary>

Non. Installations, déplacements et copies ne touchent jamais un jeu en cours ; un `.pkg` n'est jamais installé sur une console pendant qu'on y joue. Un déplacement ne retire l'original qu'après vérification de la copie.
</details>

<details><summary><b>Faut-il aussi PS5 Backup Center ?</b></summary>

Non, PS5 Center fonctionne seul. Si Backup Center manque, PS5 Center le propose une fois et l'installe en un geste ; il ne sert que pour *Sauvegarder avant de jouer*.
</details>

<details><summary><b>Un enfant peut-il contourner le contrôle parental ?</b></summary>

Le code parent est demandé à chaque changement, Dépannage compris ; *Code oublié* ne fonctionne que sur la télé et n'efface le code que 24 heures plus tard ; changer l'heure de la console ne remet pas le compteur à zéro ; un jeu bloqué est fermé même lancé depuis le menu de la PS5.
</details>

<details><summary><b>Mon adresse est-elle montrée aux amis que j'invite ?</b></summary>

Non. Les invitations passent par un lien, un QR code ou un code court, et aucune adresse n'est jamais affichée. Vous acceptez, refusez, retirez ou bloquez chaque invité.
</details>

<details><summary><b>C'est vraiment gratuit ?</b></summary>

Oui, et libre (AGPL-3.0-or-later). Rien n'est réservé à un paiement.
</details>

## Historique des versions

Chaque version et ce qu'elle a apporté : [CHANGELOG.md](../../CHANGELOG.md) — le même historique que **Paramètres › Quoi de neuf** dans l'appli.

## Soutenir le projet

PS5 Center est gratuit et le restera : rien n'est bloqué, tout le monde a les mêmes fonctions et les mêmes mises à jour. Il est fait par un développeur indépendant, sur son temps libre et ses propres consoles. S'il rend service à votre maison, vous pouvez aider à payer les consoles de test, les disques et les outils. Merci ! Dans l'appli : le ♥ en haut à droite, ou Paramètres › Soutenir le projet.

### Crypto

| Coin | Network | Address |
|---|---|---|
| BTC | Bitcoin | `16J2KqxzzAwqrbdtsBAXLcfXySH3WEqvas` |
| ETH | Ethereum (ERC20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| BNB | BNB Smart Chain (BEP20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| SOL | Solana | `EyiGLmxw1b1AZxhVmpfP4cXYGTDuYJaWXonvKww2hDaD` |

Envoyez uniquement sur le réseau indiqué pour chaque adresse, sinon l'envoi est perdu. Ko-fi et Patreon arrivent bientôt.

### Cadeaux

Vous préférez offrir autre chose ? Cartes cadeaux (PlayStation Store, Amazon, Steam), abonnement offert (outils d'IA, crédits d'API, services) ou matériel de test sont les bienvenus. Envoyez codes cadeaux, abonnements offerts ou un lien de liste d'envies au studio : **consolecenterstudio@gmail.com**. Ne partagez jamais un compte : c'est souvent interdit par le service et risqué pour vous.

### Projets à financer

Les prochains projets, **PS5 Connector** (connecteurs pour NAS, partages et cloud) et d'autres fonctions aujourd'hui *En essai*, auront leur objectif et leur jauge, ici et dans l'appli (Paramètres › Projets à financer).

### Signaler un problème

Bugs et idées : [Issues](https://github.com/consolecenterstudio/ps5-center/issues/new/choose) · questions et remerciements : [Discussions](https://github.com/consolecenterstudio/ps5-center/discussions). Une ⭐ sur le dépôt aide aussi.

---

<p align="center">
  <sub>PS5 Center est un projet communautaire indépendant de Console Center Studio, sans lien avec Sony Interactive Entertainment ni Nintendo, ni approuvé par eux.<br>
  « PlayStation », « PS5 », « PS4 » et « Nintendo Switch » sont des marques de leurs propriétaires respectifs.</sub>
</p>

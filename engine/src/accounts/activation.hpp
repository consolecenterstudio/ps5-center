// Réactiver l'identifiant de compte d'un profil (activation hors ligne), comme OffAct de ps5-payload-dev
// (GPL-3.0-or-later, https://github.com/ps5-payload-dev/offact) : mêmes trois clés du registre, écrites
// par l'API de la console (jamais les fichiers du registre). En plus, d'après docs/ETUDE-identifiants-activation.md :
//   - seulement un identifiant connu (celui que ce profil avait dans une sauvegarde complète) ;
//   - refus si un autre profil a déjà cet identifiant, si l'emplacement du profil est introuvable ou ambigu ;
//   - copie de l'état du profil d'abord (fichier daté, jamais écrasé) ;
//   - relecture après écriture et retour à l'état d'avant si elle diffère ;
//   - ni connexion simulée, ni fichiers NP : type « np » + drapeaux 0x1002, comme OffAct. Redémarrage conseillé.
#pragma once
#include <cstdint>
#include <string>

#include "core/json.hpp"

namespace pbc::activation {

// Écrit l'identifiant `account_id` (valeur numérique) sur l'emplacement du profil `user_id` (dossier
// /user/home/<id>). `snapshot_dir` : dossier console des copies d'avant. Faux + `error` si refusé ou raté
// (l'état d'avant est alors remis) ; `report` : emplacement, avant, après, fichier de la copie.
bool apply(const std::string& user_id, std::uint64_t account_id, const std::string& snapshot_dir, Json& report, std::string& error);

// « example » ou « 14B0846B28D42491 » → valeur ; 0 si illisible.
std::uint64_t parse_id(const std::string& hex);

}  // namespace pbc::activation

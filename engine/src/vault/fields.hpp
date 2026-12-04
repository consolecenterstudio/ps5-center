// Ce qui entre dans le coffre : des listes blanches de champs. Un champ inconnu n'y va JAMAIS ; il est signalé
// (`unclassified`, des noms seulement) et un essai échoue tant qu'il n'est pas classé ici.
#pragma once
#include <set>
#include <string>
#include <vector>

#include "core/json.hpp"

namespace pbc::vault {

enum class Kind { remote, remote_config, plan, peer, device, settings, family, features, notices, lib, rphost };

// Ne garde que les champs permis ; note les champs inconnus (« remote.xyz »). Les champs connus mais exclus sont tus.
Json keep(Kind k, const Json& in, std::set<std::string>& unclassified);
bool classified(Kind k, const std::string& field);  // permis ou exclu : les deux comptent

// Réglages propres à un profil ou à cette installation : remis seulement sur la même console.
bool same_console_setting(const std::string& key);

// Groupe d'un appareil : « devices » (NAS, Switch, S3, liens reçus), « clouds » (Google Drive, Dropbox, OneDrive) ou « mega ».
std::string remote_group(const std::string& type);
// Même appareil (même service, même adresse, même compte et même dossier), quel que soit son nom.
bool same_remote(const Json& a, const Json& b);
// Remplace les identifiants d'appareils (valeurs et clés exactement égales) : {ancien: nouveau}.
Json remap(const Json& in, const std::vector<std::pair<std::string, std::string>>& ids);

}  // namespace pbc::vault

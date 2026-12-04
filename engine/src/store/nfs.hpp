// SPDX-License-Identifier: GPL-3.0-or-later
// Connecteur NFS (NAS Synology, QNAP, TrueNAS, Linux) : NFS v3 par libnfs (LGPL-2.1, third_party/libnfs).
// Réglages : FtpConfig (hôte, dossier de départ = chemin complet sur le NAS, ex. « /volume1/Jeux »). Le partage (export)
// est trouvé tout seul : le plus long des partages annoncés par le NAS qui contient le dossier de départ.
// Pas de mot de passe en NFS : le NAS autorise par adresse (règle à ajouter sur le NAS pour l'adresse de la PS5).
#pragma once
#include <memory>
#include <string>

#include "store/ftp.hpp"

namespace pbc::store {

std::unique_ptr<Store> nfs(const FtpConfig& cfg, std::string& err);

}  // namespace pbc::store

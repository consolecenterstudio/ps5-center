// SPDX-License-Identifier: GPL-3.0-or-later
// Connecteur SFTP (NAS Synology, QNAP, TrueNAS, Linux…) : SSH par libssh2 (BSD-3) sur mbedTLS (Apache-2.0).
// Réglages : FtpConfig (hôte, port 22, compte, mot de passe ou clé privée PEM collée dans le mot de passe, dossier de départ).
// L'empreinte SHA-256 de la clé du NAS est retenue au premier ajout (cfg.pin) et vérifiée à chaque connexion.
#pragma once
#include <memory>
#include <string>

#include "store/ftp.hpp"

namespace pbc::store {

std::unique_ptr<Store> sftp(const FtpConfig& cfg, std::string& err);

// Premier ajout ou réglage : se connecte, retient l'empreinte de la clé présentée par le NAS dans cfg.pin.
bool sftp_trust(FtpConfig& cfg, std::string& err);

}  // namespace pbc::store

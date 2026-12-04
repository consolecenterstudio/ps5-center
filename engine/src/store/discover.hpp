// SPDX-License-Identifier: GPL-3.0-or-later
// Ajout guidé d'un appareil : trouver les NAS et ordinateurs du réseau local et ce qu'ils proposent (SMB, SFTP, NFS,
// WebDAV, FTP), sans rien régler. mDNS (« Bonjour », 224.0.0.251:5353 : Synology, QNAP, TrueNAS, Mac, Linux avec Avahi)
// et SSDP (239.255.255.250:1900 : la marque et le modèle d'un NAS). À la demande seulement, quelques secondes.
#pragma once
#include "core/json.hpp"

namespace pbc::store {

// [{"host": "192.168.1.20", "name": "NAS du salon", "model": "Synology DS220+", "services": [{"type": "smb", "port": 445}, …]}]
// trié par nom ; `wait_ms` : durée d'écoute des réponses (2500 par défaut).
Json discover_devices(int wait_ms = 2500);

}  // namespace pbc::store

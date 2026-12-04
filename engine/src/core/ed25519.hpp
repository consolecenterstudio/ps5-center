// Vérification d'une signature Ed25519 (RFC 8032), seulement vérifier : jamais de clé privée ici.
#pragma once
#include <cstddef>
#include <string>

namespace pbc::ed25519 {
// `sig` : 64 octets, `key` : 32 octets (clé publique). Vrai seulement si la signature est celle de ces octets exacts.
bool verify(const std::string& sig, const std::string& message, const std::string& key);
}

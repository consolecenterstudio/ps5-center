// SPDX-License-Identifier: AGPL-3.0-or-later
// Connexion de PS5 Center au moteur (celui de Backup Center), sur LE SERVICE DE PS5 CENTER : port 52372 (Backup Center
// garde 52370 ; même moteur, même API, même jeton).
// Une requête HTTP courte par appel, qui se présente « X-PBC-Client: center/<version> » (le moteur sait qui lui parle :
// journal, compte des clients).
#pragma once
#include <cstdint>
#include <string>

namespace center {

inline constexpr int kCenterPort = 52372;  // service HTTP de PS5 Center (décision du propriétaire, 23/11)
struct Endpoint { std::string host = "127.0.0.1"; int port = kCenterPort; std::string token; };

// Code HTTP, 0 si le moteur est injoignable. `out` reçoit le corps de la réponse.
int http(const Endpoint& ep, const std::string& method, const std::string& path, const std::string& body, std::string& out, int timeout_ms = 3000);
// Nombre d'appels faits au moteur depuis le démarrage (mesure de charge, aperçu Mac).
unsigned http_calls();

}  // namespace center

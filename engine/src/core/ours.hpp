#pragma once
// Nos applis (la suite) : Backup Center et PS5 Center partagent un seul moteur (celui de Backup Center).
// Au premier plan, l'une ou l'autre n'est jamais « un jeu en cours » ; elles ne comptent pas dans les jeux de la console.
#include <string>

namespace pbc {
inline constexpr const char* kBackupCenterTid = "PPSA99950";
inline constexpr const char* kPs5CenterTid = "PPSA99951";
inline bool is_ours(const std::string& tid) { return tid == kBackupCenterTid || tid == kPs5CenterTid; }
}  // namespace pbc

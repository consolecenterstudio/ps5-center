#pragma once
#include <string>

#include "core/json.hpp"

namespace pbc {
class Engine;
// « /api/v2/vault » (action vide) et « /api/v2/vault/<action> ». Faux : action inconnue.
bool vault_route(Engine& e, const std::string& method, const std::string& action, const Json& body, bool local, int& status, Json& out);
}  // namespace pbc

// Coffre : routes de l'API. Un mot de passe ou un code de secours n'est accepté que de la console elle-même (boucle locale :
// l'appli télé), jamais par le réseau (HTTP simple) ni par la liaison. Aucune de ces routes n'est ouverte à un ami.
#include "http/vault_routes.hpp"

#include "core/bounded.hpp"
#include "engine.hpp"
#include "vault/vault.hpp"

namespace pbc {

namespace {
Json err(const std::string& m) { Json j = Json::object(); j.set("error", m); return j; }
}

bool vault_route(Engine& e, const std::string& method, const std::string& action, const Json& body, bool local, int& status, Json& out) {
    status = 200;
    out = Json::object();
    std::string error, id;
    if (method == "GET" && action.empty()) { out = e.vault_status(); out.set("local", local); return true; }
    if (method != "POST") return false;
    if (action == "find" || action == "refresh") {
        if (!e.vault_post(action, body, id, error)) { status = 409; out = err(error); return true; }
        status = 202;
        out.set("job", id);
        return true;
    }
    if (action == "options") {
        if (!e.vault_options(body, error)) { status = 409; out = err(error); }
        return true;
    }
    if (action == "seen") { if (!e.vault_start_seen()) { status = 409; out = err("écriture impossible"); } return true; }
    const bool secret = action == "create" || action == "change" || action == "open" || action == "apply" || action == "confirm" || action == "new-code";
    if (!secret && action != "phrase" && action != "recovery" && action != "forget" && action != "close" && action != "cancel") return false;
    if (!local) { status = 403; out = err("à faire à la télé : le mot de passe ne passe jamais par le réseau"); return true; }
    if (action == "phrase") {
        const std::string p = vault::propose_phrase();
        if (p.empty()) { status = 503; out = err("hasard indisponible : réessayez"); } else out.set("phrase", p);
        return true;
    }
    if (action == "recovery") {
        std::string c = e.vault_pending_code();  // tant qu'il n'est pas confirmé ; jamais après
        if (c.empty()) { status = 404; out = err("ce code a déjà été confirmé"); } else out.set("code", c);
        vault::wipe(c);
        return true;
    }
    if (action == "cancel") { e.vault_drop_pending(); return true; }
    if (action == "close") { e.vault_close(); return true; }
    if (action == "forget") {
        if (!body["confirm"].as_bool()) { status = 400; out = err("confirmation manquante"); }
        else if (!e.vault_forget()) { status = 409; out = err("écriture impossible"); }
        return true;
    }
    if (!e.vault_post(action, body, id, error)) { status = 409; out = err(error); return true; }
    status = 202;
    out.set("job", id);
    return true;
}

}  // namespace pbc

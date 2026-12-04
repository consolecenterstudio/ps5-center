// PS5 Center : « Associer un téléphone » (PXPlay, chiaki-ng Android, PS Remote Play de Sony). Le téléphone fait l'association
// lui-même ; PS5 Center lui donne ce qu'il demande : l'adresse de cette PS5, l'identifiant du compte (Base64 de 8 octets
// petit-boutistes, calculé de nos comptes) et le code PIN, demandé à Elf-Arsenal (arsenal.hpp) quand il est là — sinon on
// renvoie au menu de la PS5. Cette PS5 seulement (l'identifiant d'un compte ne se montre que sur sa PS5). Sur demande
// seulement : rien au démarrage ni sur un tic ; le suivi s'arrête de lui-même (association faite, échec, code expiré, 10 min).
// Le code PIN n'est jamais journalisé ni gardé sur le disque.
#include "engine.hpp"

#include <chrono>
#include <thread>

#include "accounts/accounts.hpp"
#include "arsenal.hpp"
#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "link/link.hpp"
#include "rp/rp.hpp"

namespace pbc {

namespace {
Gate phone_gate{"phone-accounts"};
}

Json Engine::phone_pair_state() {
    Json j = Json::object();
    std::lock_guard<std::mutex> l(phone_s_->mu);
    const PhoneS& s = *phone_s_;
    j.set("state", s.state);  // idle, starting, waiting, paired, failed, timeout, no_arsenal
    j.set("user", s.user);
    j.set("account_id", s.account);  // l'identifiant que les applis demandent (Base64) ; le même que « Montrer l'identifiant »
    j.set("address", s.address);
    j.set("console", s.console);
    if (s.state == "waiting") {
        j.set("pin", s.pin);
        j.set("seconds_left", static_cast<std::int64_t>(std::max<std::int64_t>(0, s.until - now_unix())));
    }
    return j;
}

void Engine::phone_pair_stop() {
    std::lock_guard<std::mutex> l(phone_s_->mu);
    ++phone_s_->serial;  // le suivi en cours s'arrête à sa prochaine lecture
    phone_s_->state = "idle";
    phone_s_->pin.clear();
}

// {user_id} : un compte activé de cette PS5. Répond tout de suite ; l'état se lit à part (GET /phone/pair).
bool Engine::phone_pair_start(const Json& b, std::string& error) {
    if (!center_feature("remoteplay")) { error = "jouer à distance est coupé (Dépannage)"; return false; }
    const std::string uid = b["user_id"].as_string();
    auto box = std::make_shared<std::vector<accounts::Account>>();
    auto addr = std::make_shared<std::string>();
    if (!run_bounded(phone_gate, 5000, [box, addr] { *box = accounts::list(); *addr = link::local_ipv4(); })) { error = "la console n'a pas répondu à temps : réessayez plus tard"; return false; }
    std::string id64, user;
    for (const auto& a : *box) {
        std::uint8_t x[8];
        if (a.user_id == uid && rp::account_bytes(a.account_id, x)) { id64 = rp::b64(x, 8); user = a.name; }
    }
    if (user.empty()) { error = "ce compte n'est pas activé : activez-le d'abord (PSN ou hors ligne)"; return false; }
    std::string address = *addr;
#if !defined(PBCK_PS5)
    std::string t;  // Mac (essais) : l'adresse de la fausse PS5
    if (fs::read(fs::host("/data/pbc-test-switch-ps5-ip"), t, 64)) address = t.substr(0, t.find('\n'));
#endif
    const auto s = phone_s_;
    std::uint64_t serial;
    {
        std::lock_guard<std::mutex> l(s->mu);
        if (s->state == "starting") { error = "une association est déjà en cours"; return false; }
        serial = ++s->serial;
        s->state = "starting"; s->pin.clear(); s->user = user; s->account = id64; s->address = address; s->console = console_name(); s->at = now_unix(); s->until = 0;
    }
    log("téléphone : association demandée (compte %s)", user.c_str());
    std::thread([s, serial] {
        auto set = [&](const char* state, const std::string& pin, std::int64_t until) {
            std::lock_guard<std::mutex> l(s->mu);
            if (s->serial != serial) return false;  // arrêté, ou une autre demande a pris la place
            s->state = state; s->pin = pin;
            if (until) s->until = until;
            return true;
        };
        const int o = arsenal::open("127.0.0.1");
        if (o == 0) { set("no_arsenal", "", 0); return; }
        if (o < 0) { set("failed", "", 0); return; }
        const auto end = std::chrono::steady_clock::now() + std::chrono::minutes(10);
        bool shown = false;
        while (std::chrono::steady_clock::now() < end) {
            std::this_thread::sleep_for(std::chrono::seconds(shown ? 2 : 1));
            arsenal::Status st;
            if (!arsenal::status("127.0.0.1", st)) continue;
            if (!st.pin.empty()) {
                if (!set("waiting", st.pin, now_unix() + std::max(10, st.seconds_left))) return;
                shown = true;
                continue;
            }
            if (st.state == "paired") { set("paired", "", 0); log("téléphone : association faite"); return; }
            if (st.state == "failed" || st.state == "timeout") { set(st.state == "failed" ? "failed" : "timeout", "", 0); return; }
            std::lock_guard<std::mutex> l(s->mu);
            if (s->serial != serial) return;
        }
        set("timeout", "", 0);
    }).detach();
    return true;
}

}  // namespace pbc

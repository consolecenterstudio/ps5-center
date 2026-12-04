// Historique « allumée quand » (PS5 Center) : les périodes où cette PS5 a tourné, d'après notre moteur seulement (aucun appel
// système neuf). Une période commence au démarrage du moteur ; sa fin est le dernier repère gardé (écrit toutes les 10 min).
// Fichier <état>/power-history.json, 60 périodes ou 30 jours au plus. Rien n'est lu au démarrage : la boucle s'en charge.
#include "engine.hpp"

#include <algorithm>

#include "core/bounded.hpp"

namespace pbc {

namespace {
Gate uptime_gate{"uptime-file"};
constexpr std::size_t kKeep = 60;
constexpr std::int64_t kWrite = 600, kDays = 30 * 86400;
}  // namespace

// Toutes les minutes, dans la boucle du moteur : de la mémoire, et une écriture toutes les 10 min (écrivain du moteur).
void Engine::uptime_tick(std::int64_t now) {
    {
        std::lock_guard<std::mutex> l(uptime_s_->mu);
        if (!uptime_s_->loaded) { const auto s = uptime_s_; (void)bounded::start(uptime_gate, [s] { small_read(*s); }); return; }
    }
    std::lock_guard<std::mutex> l(uptime_s_->mu);
    Json& d = uptime_s_->data;
    Json list = d["periods"].is_array() ? d["periods"] : Json::array(), out = Json::array();
    if (!uptime_open_) {  // premier passage : la période d'avant se ferme à son dernier repère, la nouvelle commence
        for (auto p : list.items()) { if (p["open"].as_bool()) p.set("open", false); out.push(p); }
        Json p = Json::object();
        p.set("from", started_at_ ? started_at_ : now); p.set("to", now); p.set("open", true);
        out.push(p);
        uptime_open_ = true;
        uptime_written_ = 0;
    } else {
        for (auto p : list.items()) { if (p["open"].as_bool()) p.set("to", now); out.push(p); }
    }
    Json kept = Json::array();  // les plus récentes, 30 jours au plus
    const std::size_t n = out.size();
    for (std::size_t i = n > kKeep ? n - kKeep : 0; i < n; ++i) if (now - out[i]["to"].as_int() <= kDays) kept.push(out[i]);
    d.set("periods", kept);
    if (now - uptime_written_ >= kWrite) { uptime_written_ = now; (void)writer_->put(uptime_s_->path, d.dump()); }
}

Json Engine::uptime_json() {
    Json o = Json::object();
    if (!small_ready(uptime_s_, uptime_gate, 3000)) return Json();
    std::lock_guard<std::mutex> l(uptime_s_->mu);
    o.set("periods", uptime_s_->data["periods"].is_array() ? uptime_s_->data["periods"] : Json::array());
    o.set("precision_s", kWrite);
    return o;
}

}  // namespace pbc

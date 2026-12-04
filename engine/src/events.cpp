// Automatisations sur événement (PS5 Center, docs/CONCEPTION-automatisations-evenement.md) : « quand… alors… » sur cette PS5.
// La boucle du moteur compare de la mémoire toutes les 30 s (jeu au premier plan, disques, PS5 jumelées, tâches) ; une action
// part dans un fil à part (un plan dans la file des tâches, ou une notification). Fichier : <état>/event-rules.json.
#include "engine.hpp"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <set>
#include <thread>

#include "core/bounded.hpp"
#include "core/notify.hpp"
#include "core/ours.hpp"
#include "link/link.hpp"
#include "tasks/tasks.hpp"

namespace pbc {

namespace {
Gate events_gate{"events-file"}, events_alert{"events-alert"};
constexpr const char* kEvents[] = {"game_closed", "usb_in", "peer_back", "disk_low", "task_failed", "long_game", "peer_absent"};
constexpr const char* kActions[] = {"run_plan", "notify"};
constexpr std::size_t kMaxRules = 12, kJournal = 30;

template <std::size_t N> bool in(const std::string& v, const char* const (&list)[N]) { for (const char* x : list) if (v == x) return true; return false; }

// « Une partie dure depuis N heures », « une de mes PS5 n'a pas été vue depuis N jours » : l'unité de N, en secondes.
std::int64_t unit_of(const std::string& event) {
#if !defined(PBCK_PS5)
    if (const char* u = std::getenv("PBC_TEST_EVENT_UNIT")) return std::max(1, std::atoi(u));  // essais sur le Mac : des secondes
#endif
    return event == "long_game" ? 3600 : 86400;
}

}  // namespace

Json Engine::event_rules() {
    if (!small_ready(events_s_, events_gate, 3000)) return Json();
    Json plans = Json::array();
    const Json all = plans_json();  // gardé : jamais de boucle sur un temporaire
    for (const auto& p : all.items()) if (p["kind"].as_string() != "maintenance") { Json x = Json::object(); x.set("id", p["id"]); x.set("name", p["name"]); x.set("rule", p["rule"]); x.set("parts", p["parts"]); plans.push(x); }  // 3.2.62 : rule et parts (règles toutes faites)
    std::lock_guard<std::mutex> l(events_s_->mu);
    Json out = Json::object(), ev = Json::array(), ac = Json::array();
    for (const char* x : kEvents) ev.push(x);
    for (const char* x : kActions) ac.push(x);
    out.set("rules", events_s_->data["rules"].is_array() ? events_s_->data["rules"] : Json::array());
    out.set("journal", events_s_->data["journal"].is_array() ? events_s_->data["journal"] : Json::array());
    out.set("events", ev); out.set("actions", ac); out.set("plans", plans);
    return out;
}

// {id?, event, action, plan?, cooldown_h, enabled} : ajoute ou remplace. Valeurs vérifiées.
bool Engine::event_rule_set(const Json& b, std::string& error) {
    const std::string event = b["event"].as_string(), action = b["action"].as_string(), plan = b["plan"].as_string();
    const double hours = b["cooldown_h"].as_number(6);
    if (!in(event, kEvents)) { error = "événement inconnu"; return false; }
    if (!in(action, kActions)) { error = "action inconnue"; return false; }
    if (!(hours >= 0.5 && hours <= 168)) { error = "délai invalide (30 minutes à 7 jours)"; return false; }
    if (b.has("enabled") && b["enabled"].as_bool(true) != b["enabled"].as_bool(false)) { error = "réglage invalide"; return false; }
    const std::int64_t value = b["value"].as_int(0);
    if (event == "long_game" && (value < 1 || value > 12)) { error = "durée invalide (1 à 12 heures)"; return false; }
    if (event == "peer_absent" && (value < 1 || value > 30)) { error = "durée invalide (1 à 30 jours)"; return false; }
    if (action == "run_plan") {
        bool found = false;
        const Json all = plans_json();
        for (const auto& p : all.items()) found = found || (p["id"].as_string() == plan && p["kind"].as_string() != "maintenance");
        if (!found) { error = "plan inconnu"; return false; }
    }
    if (!small_ready(events_s_, events_gate, 3000)) { error = "le disque n'a pas répondu"; return false; }
    std::lock_guard<std::mutex> l(events_s_->mu);
    Json rules = events_s_->data["rules"].is_array() ? events_s_->data["rules"] : Json::array(), out = Json::array();
    std::string id = b["id"].as_string();
    bool replaced = false;
    Json r = Json::object();
    if (id.empty()) {
        if (rules.size() >= kMaxRules) { error = "12 règles au plus"; return false; }
        id = "ev-" + std::to_string(std::time(nullptr)) + "-" + std::to_string(rules.size());
    }
    r.set("id", id); r.set("event", event); r.set("action", action); r.set("plan", action == "run_plan" ? plan : std::string());
    r.set("cooldown_h", hours); r.set("enabled", b["enabled"].as_bool(true));
    if (event == "long_game" || event == "peer_absent") r.set("value", value);
    for (const auto& x : rules.items()) {
        if (x["id"].as_string() != id) { out.push(x); continue; }
        r.set("last", x["last"]);
        out.push(r); replaced = true;
    }
    if (!replaced) { if (!b["id"].as_string().empty()) { error = "règle inconnue"; return false; } out.push(r); }
    events_s_->data.set("rules", out);
    (void)writer_->put(events_s_->path, events_s_->data.dump());  // sous le verrou : jamais deux écritures dans le désordre
    ++revision_;
    return true;
}

bool Engine::event_rule_delete(const std::string& id, std::string& error) {
    if (!small_ready(events_s_, events_gate, 3000)) { error = "le disque n'a pas répondu"; return false; }
    std::lock_guard<std::mutex> l(events_s_->mu);
    Json out = Json::array();
    bool found = false;
    for (const auto& x : events_s_->data["rules"].items()) { if (x["id"].as_string() == id) found = true; else out.push(x); }
    if (!found) { error = "règle inconnue"; return false; }
    events_s_->data.set("rules", out);
    (void)writer_->put(events_s_->path, events_s_->data.dump());
    ++revision_;
    return true;
}

// Toutes les 30 s, dans la boucle du moteur : de la mémoire seulement. `run` : le jeu au premier plan.
void Engine::events_tick(const std::string& run, std::int64_t now) {
    Json rules;
    {
        std::lock_guard<std::mutex> l(events_s_->mu);
        if (events_s_->loaded) rules = events_s_->data["rules"];
        else rules = Json::object();  // pas encore lu
    }
    if (rules.is_object()) { const auto s = events_s_; (void)bounded::start(events_gate, [s] { small_read(*s); }); return; }
    const bool game = !run.empty() && run != "?" && !pbc::is_ours(run);
    auto event_text = [this](const std::string& e) -> std::string {
        return e == "game_closed" ? ui_text("un jeu vient de se fermer") : e == "usb_in" ? ui_text("une clé USB est branchée") : e == "peer_back" ? ui_text("une autre de vos PS5 revient")
             : e == "disk_low" ? ui_text("le disque interne est presque plein") : e == "long_game" ? ui_text("une partie dure depuis longtemps")
             : e == "peer_absent" ? ui_text("une de vos PS5 n'a pas été vue depuis longtemps") : ui_text("une tâche a échoué");
    };
    // Ce qui s'est passé depuis le dernier passage. Le premier passage ne fait que noter l'état.
    std::vector<std::pair<std::string, std::string>> seen;  // événement, détail
    if (!ev_prev_game_.empty() && ev_prev_game_ != run) seen.push_back({"game_closed", ev_prev_game_});
    if (game && ev_prev_game_ != run) ev_game_since_ = now;  // une partie commence (ou un autre jeu)
    if (!game) ev_game_since_ = 0;
    ev_prev_game_ = game ? run : std::string();
    std::vector<std::pair<std::string, std::string>> absent;  // PS5 jumelée hors ligne : instance, nom (vue pour la dernière fois : « seen »)
    Json seen_at;
    { std::lock_guard<std::mutex> l(events_s_->mu); seen_at = events_s_->data["seen"].is_object() ? events_s_->data["seen"] : Json::object(); }
    bool seen_moved = false;
    std::int64_t grave_free = -1;  // sous 5 % : Go libres du disque interne (alerte préparée hors du verrou)
    {
        MuGuard l(mu_, __FILE__, __LINE__);
        std::set<std::string> usb;
        for (const auto& p : places_) {
            if (p.type == Place::Type::usb) { usb.insert(p.id); if (ev_primed_ && !ev_usb_.count(p.id)) seen.push_back({"usb_in", p.label}); }
            if (p.type == Place::Type::internal && p.total && p.free * 10 < p.total) seen.push_back({"disk_low", p.label});
            if (p.type == Place::Type::internal && p.total && p.free * 20 < p.total && now - ev_grave_disk_ >= 86400) {  // sous 5 % : alerte grave, une fois par jour
                ev_grave_disk_ = now;
                grave_free = static_cast<std::int64_t>(p.free / 1000000000ull);
            }
        }
        ev_usb_ = std::move(usb);
    }
    // Jamais sous mu_ : ui_text() relit les réglages, qui prennent mu_ (blocage du moteur entier sinon).
    if (grave_free >= 0) {
        const std::string t = ui_text("Disque interne presque plein"), d = ui_text("%s Go libres : faites de la place (PS5 Center › Jeux)", std::to_string(grave_free));
        (void)bounded::start(events_alert, [t, d] { notify::send_urgent(t, d); });
    }
    if (link_) {
        const Json peers = link_->peers();  // gardé : jamais de boucle sur un temporaire
        for (const auto& p : peers.items()) {
            if (!p["paired"].as_bool() || p["scope"].as_string() == "friend") continue;  // nos PS5 seulement, jamais un ami
            const std::string id = p["instance"].as_string();
            const bool on = p["online"].as_bool();
            if (on && now - seen_at[id].as_int(0) >= 3600) { seen_at.set(id, now); seen_moved = true; }  // noté au plus une fois par heure
            if (!on && seen_at[id].as_int(0) > 0) absent.push_back({id, p["name"].as_string()});
            auto& st = ev_peers_[id];  // {en ligne, depuis quand hors ligne}
            if (on && !st.first && ev_primed_ && st.second && now - st.second >= 600) seen.push_back({"peer_back", p["name"].as_string()});
            if (!on && st.first) st.second = now;
            if (!on && !st.second) st.second = now;
            if (on) st.second = 0;
            st.first = on;
        }
    }
    if (const std::uint64_t rev = queue_->revision() - queue_->progress(); rev != ev_tasks_rev_) {
        ev_tasks_rev_ = rev;
        for (const auto& t : queue_->list())
            if (t.state == tasks::State::failed && t.finished > ev_tasks_at_) {
                // 4/12 : aussi avant le premier passage, une tâche finie après le démarrage de ce moteur (started_at_) ;
                // celles rechargées du disque (finies avant) restent muettes.
                if (ev_primed_ || t.finished >= started_at_) {
                    seen.push_back({"task_failed", t.title});
                    const std::string title = ui_text("Tâche échouée"), d = t.title + (t.error.empty() ? std::string() : " : " + t.error);  // alerte grave
                    // (c) 4/12 : les échecs d'un même plan (3 h) : une seule notification, qui compte les suivants.
                    const std::string origin = t.request["origin"].as_string();
                    bool grouped = false;
                    if (origin.rfind("plan:", 0) == 0) {
                        auto& pf = ev_plan_fail_[origin];
                        if (pf.first && now - pf.first < 3 * 3600) {
                            ++pf.second;
                            grouped = notices_group_bump(origin, msgf("Plan « %s » : %d tâches échouées", origin.substr(5), pf.second));
                        }
                        if (!grouped) pf = {now, 1};
                    }
                    if (!grouped) (void)bounded::start(events_alert, [this, title, d, origin] { notices_tag_group(origin.rfind("plan:", 0) == 0 ? origin : std::string()); notify::send_urgent(title, d); notices_tag_group(""); });
                }
                ev_tasks_at_ = std::max(ev_tasks_at_, t.finished);
            } else if (t.state == tasks::State::done && t.finished > ev_tasks_at_ && t.report["warning"].is_string()) {
                // 4/12 : terminée avec un avertissement (fichiers illisibles laissés de côté) : une notification simple.
                // Aussi avant le premier passage : une tâche finie après le démarrage de ce moteur est nouvelle (sinon une
                // sauvegarde courte, finie dans les premières secondes, n'était jamais annoncée).
                if (ev_primed_ || t.finished >= started_at_) {
                    const std::string title = ui_text("Sauvegarde terminée, avec un avertissement"), d = t.title + " : " + t.report["warning"].as_string();
                    (void)bounded::start(events_alert, [title, d] { notify::send(title, d); });
                }
                ev_tasks_at_ = std::max(ev_tasks_at_, t.finished);
            }
    }
    ev_primed_ = true;
    if (seen_moved) {  // le moment où chaque PS5 a été vue, gardé d'un démarrage à l'autre
        std::lock_guard<std::mutex> l(events_s_->mu);
        events_s_->data.set("seen", seen_at);
        (void)writer_->put(events_s_->path, events_s_->data.dump());
    }
    {   // « À faire » : les règles qui n'ont pas pu agir ces dernières 24 h (lu dans /status, sans verrou)
        std::lock_guard<std::mutex> l(events_s_->mu);
        int n = 0;
        for (const auto& x : events_s_->data["journal"].items()) if (now - x["at"].as_int() < 86400 && x["result"].as_string().rfind("refused:", 0) == 0) ++n;
        ev_refused_ = n;
    }
    // Les règles touchées (et celles qui attendent la fin d'une partie).
    for (const auto& r : rules.items()) {
        if (!r["enabled"].as_bool(true)) continue;
        const std::string id = r["id"].as_string(), event = r["event"].as_string();
        std::string detail;
        bool hit = false;
        for (const auto& [e, d] : seen) if (e == event) { hit = true; detail = d; }
        const std::int64_t span = r["value"].as_int(1) * unit_of(event);
        if (event == "long_game" && game && ev_game_since_ && now - ev_game_since_ >= span && ev_fired_[id] != ev_game_since_) {
            hit = true; detail = run; ev_fired_[id] = ev_game_since_;  // une fois par partie
        }
        if (event == "peer_absent")
            for (const auto& [inst, name] : absent) {
                const std::int64_t at = seen_at[inst].as_int(0);
                if (now - at < span || ev_fired_[id + "|" + inst] == at) continue;
                hit = true; detail = name; ev_fired_[id + "|" + inst] = at;  // une fois par absence
            }
        const auto wait = ev_waiting_.find(id);
        if (!hit && wait == ev_waiting_.end()) continue;
        if (!hit) detail = wait->second;
        const std::int64_t cool = event == "disk_low" ? std::max<std::int64_t>(86400, static_cast<std::int64_t>(r["cooldown_h"].as_number(6) * 3600)) : static_cast<std::int64_t>(r["cooldown_h"].as_number(6) * 3600);
        std::int64_t last = 0;
        { std::lock_guard<std::mutex> l(events_s_->mu); for (const auto& x : events_s_->data["rules"].items()) if (x["id"].as_string() == id) last = x["last"].as_int(0); }
        if (last && now - last < cool) { ev_waiting_.erase(id); continue; }
        const std::string action = r["action"].as_string(), plan = r["plan"].as_string();
        if (action == "run_plan" && game) { ev_waiting_[id] = detail; continue; }  // jamais pendant une partie : après
        ev_waiting_.erase(id);
        // Noté tout de suite (le délai court dès maintenant), le résultat suit dans le journal.
        auto note = [this, id, event, detail, now](const std::string& result) {
            std::lock_guard<std::mutex> l(events_s_->mu);
            Json rules2 = Json::array(), journal = Json::array(), x = Json::object();
            for (auto y : events_s_->data["rules"].items()) { if (y["id"].as_string() == id) y.set("last", now); rules2.push(y); }
            x.set("at", now); x.set("rule", id); x.set("event", event); x.set("detail", detail); x.set("result", result);
            journal.push(x);
            for (const auto& y : events_s_->data["journal"].items()) if (journal.size() < kJournal) journal.push(y);
            events_s_->data.set("rules", rules2); events_s_->data.set("journal", journal);
            (void)writer_->put(events_s_->path, events_s_->data.dump());
            ++revision_;
        };
        if (action == "notify") {
            const std::string title = ui_text("PS5 Center : %s", event_text(event)), sub = detail;
            (void)bounded::start(events_alert, [title, sub] { notify::send(title, sub); });
            note("sent");
        } else {
            std::thread([this, plan, note] { std::string err; const int n = run_plan(plan, err); note(n ? "queued" : err.empty() ? "nothing" : "refused:" + err); }).detach();
        }
        log("règles : %s → %s", event.c_str(), action.c_str());
    }
}

}  // namespace pbc

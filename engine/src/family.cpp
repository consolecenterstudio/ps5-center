// Accueil par joueur (PS5 Center) : temps de jeu par joueur (aujourd'hui, 7 et 30 jours), jeux récents, dernière sauvegarde,
// et alertes douces réglables. Tout vient de nos sessions (saves/progress) et de la base des sauvegardes, en lecture seule ;
// seul fichier écrit : <état>/family.json (les réglages des alertes). Une alerte prévient à l'écran, elle ne bloque rien.
// Aucune lecture de la console ni écriture dans la boucle du moteur : fils à part, bornés (core/bounded.hpp, async_write.hpp).
#include "engine.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <map>
#include <set>

#include "accounts/accounts.hpp"
#include "core/ours.hpp"
#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "core/notify.hpp"
#include "core/ours.hpp"
#include "core/util.hpp"
#include "family_rules.hpp"
#include "images/images.hpp"
#include "saves/progress.hpp"
#include "store/remotes.hpp"
#include "tasks/tasks.hpp"

namespace pbc {

namespace {
constexpr std::int64_t day_s = 86400;
Gate family_gate{"family-file"}, accounts_gate{"accounts"}, saves_gate{"savedata"}, alert_gate{"alert"}, close_gate{"family-close"}, copies_gate{"save-before-copies"};

bool hex_user(const std::string& u) { return u.size() == 8 && u.find_first_not_of("0123456789abcdef") == std::string::npos; }
bool title_id_ok(const std::string& t) {
    if (t.size() != 9) return false;
    for (std::size_t i = 0; i < 9; ++i) if (i < 4 ? !(t[i] >= 'A' && t[i] <= 'Z') : !(t[i] >= '0' && t[i] <= '9')) return false;
    return true;
}
// C21 : des plages valides : {"0".."6" (dimanche = 0) : [[de, à], …]} en minutes du jour (0 … 1440), 4 par jour au plus.
bool slots_ok(const Json& s) {
    if (!s.is_object() || s.members().size() > 7) return false;
    for (const auto& [k, v] : s.members()) {
        if (k.size() != 1 || k[0] < '0' || k[0] > '6' || !v.is_array() || v.size() > 4) return false;
        for (const auto& r : v.items()) {
            if (!r.is_array() || r.size() != 2) return false;
            const std::int64_t a = r[std::size_t{0}].as_int(-1), b = r[std::size_t{1}].as_int(-1);
            if (a < 0 || b > 1440 || a >= b) return false;
        }
    }
    return true;
}
std::string pin_hash(const std::string& salt, const std::string& pin) { return sha256_hex(salt + ":" + pin); }
bool pin_digits(const std::string& p) { return p.size() >= 4 && p.size() <= 8 && p.find_first_not_of("0123456789") == std::string::npos; }
// P4 : « Code oublié » demandé il y a 24 h : le code est effacé maintenant (sous le verrou).
bool reset_if_due_locked(Json& d, std::int64_t now) {
    if (!family_rules::reset_due(d["pin_reset_at"].as_int(0), now)) return false;
    d.set("pin", Json()); d.set("pin_fail", 0); d.set("pin_until", 0); d.set("pin_reset_at", 0);
    return true;
}
// Sous le verrou : le code donné est-il le bon ? (sans code réglé : toujours oui). 5 essais faux : 15 min d'attente.
// Le bon code annule un « Code oublié » en attente (P4 : le parent a vu la notification).
bool pin_ok_locked(Json& d, const std::string& pin, std::int64_t now, std::string& error) {
    reset_if_due_locked(d, now);
    const Json p = d["pin"];
    if (!p.is_object()) return true;
    if (d["pin_until"].as_int(0) > now) { error = "trop d'essais : réessayez dans 15 minutes"; return false; }
    if (pin.empty()) { error = "code parent demandé"; return false; }  // P1 : sans code tapé, rien ne compte comme un essai faux
    if (pin_hash(p["salt"].as_string(), pin) == p["hash"].as_string()) { d.set("pin_fail", 0); d.set("pin_reset_at", 0); return true; }
    const std::int64_t fails = d["pin_fail"].as_int(0) + 1;
    if (fails >= 5) { d.set("pin_fail", 0); d.set("pin_until", now + 15 * 60); } else d.set("pin_fail", fails);
    error = "code parent faux";
    return false;
}
// L'heure murale (Mac : décalée par /data/pbc-test-clock, pour essayer un changement d'heure de la console).
std::int64_t raw_now() {
    std::int64_t t = static_cast<std::int64_t>(std::time(nullptr));
#if !defined(PBCK_PS5)
    std::string o;
    if (fs::read(fs::host("/data/pbc-test-clock"), o, 32)) t += std::atoll(o.c_str());
#endif
    return t;
}
// C21 : la fermeture douce, 60 s après « pensez à sauvegarder ». Mac (essais) seulement : PBC_TEST_FAMILY_GRACE secondes.
std::int64_t close_grace_s() {
#if !defined(PBCK_PS5)
    static const std::int64_t g = [] { const char* e = std::getenv("PBC_TEST_FAMILY_GRACE"); return e && std::atoi(e) > 0 ? std::atoi(e) : 60; }();
    return g;
#else
    return 60;
#endif
}
std::int64_t steady_s() { return static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count()) + 1; }
// Secondes d'une session qui tombent après `from`.
std::int64_t part(const Json& s, std::int64_t from) {
    const std::int64_t a = std::max(s["start"].as_int(), from), b = s["end"].as_int();
    return b > a ? b - a : 0;
}
}  // namespace

// ---- Un petit fichier de réglages, lu une fois ----
void Engine::small_read(Small& s) {
    std::string t, path;
    Json j;
    { std::lock_guard<std::mutex> l(s.mu); if (s.loaded) return; path = s.path; }
    const bool ok = fs::read(path, t, 1u << 20) && Json::parse(t, j) && j.is_object();
    std::lock_guard<std::mutex> l(s.mu);
    if (s.loaded) return;
    if (ok) for (const auto& [k, v] : j.members()) if (!s.data.has(k)) s.data.set(k, v);
    s.loaded = true;
}
bool Engine::small_ready(const std::shared_ptr<Small>& s, Gate& g, int ms) {
    { std::lock_guard<std::mutex> l(s->mu); if (s->loaded) return true; }
    if (!run_bounded(g, ms, [s] { small_read(*s); })) return false;
    std::lock_guard<std::mutex> l(s->mu);
    return s->loaded;
}

// Les comptes de la console : {identifiant local, nom} ; `ids` : leurs identifiants de compte (à masquer).
bool Engine::accounts_bounded(std::vector<std::pair<std::string, std::string>>& out, std::vector<std::string>* ids) {
    auto box = std::make_shared<std::vector<accounts::Account>>();
    if (!run_bounded(accounts_gate, 3000, [box] { *box = accounts::list(); })) { log("comptes : pas de réponse"); return false; }
    for (const auto& a : *box) { out.push_back({a.user_id, a.name}); if (ids && !a.account_id.empty()) ids->push_back(a.account_id); }
    return true;
}

// P5 : l'heure du contrôle parental = l'heure de la console corrigée des sauts relevés par le moteur (clock_fix).
std::int64_t Engine::family_now() {
    const std::int64_t t = raw_now();
    std::lock_guard<std::mutex> l(family_s_->mu);
    return t + (family_s_->loaded ? family_s_->data["clock_fix"].as_int(0) : 0);
}

// P1 : le code parent pour tout ce qui touche au contrôle parental hors des règles (Dépannage…). Sans code réglé : oui.
bool Engine::family_pin_check(const std::string& pin, std::string& error) {
    if (!small_ready(family_s_, family_gate, 3000)) { error = "le disque n'a pas répondu"; return false; }
    const std::int64_t now = family_now();
    std::lock_guard<std::mutex> l(family_s_->mu);
    const std::int64_t fails = family_s_->data["pin_fail"].as_int(0);
    const bool ok = pin_ok_locked(family_s_->data, pin, now, error);
    if (!ok || fails) (void)writer_->put(family_s_->path, family_s_->data.dump());  // les essais faux comptent aussi
    return ok;
}

// P14 : un jeu bloqué par la règle d'un des joueurs ne se lance pas depuis PS5 Center (ici ou par la Soirée jeu).
bool Engine::family_blocks(const std::string& tid, std::string& error) {
    if (!small_ready(family_s_, family_gate, 3000)) { error = "le disque n'a pas répondu"; return true; }
    std::lock_guard<std::mutex> l(family_s_->mu);
    for (const auto& [user, rule] : family_s_->data["rules"].members())
        for (const auto& b : rule["blocked"].items())
            if (b.as_string() == tid) { error = "ce jeu est bloqué par le contrôle parental"; return true; }
    return false;
}

// C29g : « sauvegarder avant de jouer », un réglage du joueur (désactivé par défaut). Pas une règle du contrôle parental :
// une copie ne retire rien, donc sans code parent. {user, on}.
bool Engine::family_save_before(const Json& b, std::string& error) {
    const std::string user = b["user"].as_string();
    if (!hex_user(user)) { error = "compte inconnu"; return false; }
    if (b["on"].as_bool(false) != b["on"].as_bool(true)) { error = "réglage invalide"; return false; }  // ni vrai ni faux
    if (!small_ready(family_s_, family_gate, 3000)) { error = "le disque n'a pas répondu"; return false; }
    {
        std::lock_guard<std::mutex> l(family_s_->mu);
        Json sb = family_s_->data["save_before"].is_object() ? family_s_->data["save_before"] : Json::object();
        sb.set(user, b["on"].as_bool());
        family_s_->data.set("save_before", sb);
        (void)writer_->put(family_s_->path, family_s_->data.dump());
    }
    ++revision_;
    return true;
}

bool Engine::family_wants_save(const std::string& user) {
    if (!hex_user(user) || !small_ready(family_s_, family_gate, 3000)) return false;
    std::lock_guard<std::mutex> l(family_s_->mu);
    return family_s_->data["save_before"][user].as_bool();
}

// C29g G6 : les copies « avant de jouer » de ce joueur pour ce jeu, notées dans family.json (save_before_log) : l'heure, le
// dossier de la copie et l'appareil réseau (vide = disque de cette PS5).
int Engine::save_before_check(const std::string& user, const std::string& tid, const std::string& game) {
    if (!small_ready(family_s_, family_gate, 3000)) return 0;
    const std::int64_t now = family_now();
    Json notes;
    {
        std::lock_guard<std::mutex> l(family_s_->mu);
        notes = family_s_->data["save_before_log"][user][tid];
    }
    std::int64_t last = 0;
    for (const auto& x : notes.items()) last = std::max(last, x["at"].as_int(0));
    int c = family_rules::save_before_choice(now, last, static_cast<std::int64_t>(notes.size()));
    if (c == 2) {  // 5 notées : celles que le parent a retirées dans Backup Center ne comptent plus
        auto box = std::make_shared<Json>(Json::array());
        const Json in = notes;
        if (run_bounded(copies_gate, 5000, [this, in, box] {
                for (const auto& x : in.items()) {
                    const std::string b = x["bundle"].as_string(), r = x["remote"].as_string();
                    fs::Entry e;
                    bool here = true;  // dans le doute (autre PS5, appareil injoignable) : gardée
                    if (b.empty()) here = false;
                    else if (r.empty()) here = fs::stat(fs::host(b), e);
                    else if (r.rfind("peer:", 0) != 0) {
                        std::string err;
                        if (auto st = remotes_->open(r, err)) here = st->stat(b, e);
                    }
                    if (here) box->push(x);
                }
            })) {
            if (box->size() < notes.size()) {
                std::lock_guard<std::mutex> l(family_s_->mu);
                Json all = family_s_->data["save_before_log"].is_object() ? family_s_->data["save_before_log"] : Json::object();
                Json mine = all[user].is_object() ? all[user] : Json::object();
                mine.set(tid, *box);
                all.set(user, mine);
                family_s_->data.set("save_before_log", all);
                (void)writer_->put(family_s_->path, family_s_->data.dump());
                c = family_rules::save_before_choice(now, last, static_cast<std::int64_t>(box->size()));
            }
        }
    }
    bool say = false;
    {
        std::lock_guard<std::mutex> l(family_s_->mu);
        Json full = family_s_->data["save_before_full"].is_object() ? family_s_->data["save_before_full"] : Json::object();
        Json mine = full[user].is_object() ? full[user] : Json::object();
        const bool was = mine[tid].as_bool();
        if (c == 2 && !was) { mine.set(tid, true); say = true; }
        else if (c == 0 && was) mine.set(tid, false);  // de la place faite : la notification reviendra la prochaine fois
        if (say || (c == 0 && was)) {
            full.set(user, mine);
            family_s_->data.set("save_before_full", full);
            (void)writer_->put(family_s_->path, family_s_->data.dump());
        }
    }
    if (say) {  // une seule fois, jusqu'à ce que de la place soit faite
        const std::string msg = ui_text("%s : déjà 5 copies « avant de jouer », plus de nouvelle copie. Faites de la place dans Backup Center.", game);
        const std::string sub = ui_text("Sauvegarder avant de jouer (PS5 Center)");
        (void)bounded::start(alert_gate, [msg, sub] { notify::send(msg, sub); });
    }
    if (c) log("lancer : %s, pas de copie d'avant (%s)", tid.c_str(), c == 1 ? "la dernière a moins de 30 min" : "déjà 5 copies");
    return c;
}

void Engine::save_before_note(const std::string& user, const std::string& tid, const std::string& bundle, const std::string& remote) {
    if (!hex_user(user) || tid.empty()) return;
    const std::int64_t now = family_now();
    std::lock_guard<std::mutex> l(family_s_->mu);
    if (!family_s_->loaded) return;
    Json all = family_s_->data["save_before_log"].is_object() ? family_s_->data["save_before_log"] : Json::object();
    Json mine = all[user].is_object() ? all[user] : Json::object();
    Json list = mine[tid].is_array() ? mine[tid] : Json::array();
    Json x = Json::object();
    x.set("at", now); x.set("bundle", bundle);
    if (!remote.empty()) x.set("remote", remote);
    list.push(x);
    Json keep = Json::array();  // jamais plus de 20 lignes (les plus récentes)
    for (std::size_t i = list.size() > 20 ? list.size() - 20 : 0; i < list.size(); ++i) keep.push(list[i]);
    mine.set(tid, keep);
    all.set(user, mine);
    family_s_->data.set("save_before_log", all);
    (void)writer_->put(family_s_->path, family_s_->data.dump());
}

std::set<std::string> Engine::app_titles() {
    std::set<std::string> apps{kBackupCenterTid, kPs5CenterTid}, games;
    MuGuard l(mu_, __FILE__, __LINE__);
    for (const auto& it : items_) {
        if (it.title_id.empty() || it.key.rfind("system:", 0) == 0) continue;
        if (it.kind == Kind::app) apps.insert(it.title_id);
        else if (it.kind == Kind::game_ps5 || it.kind == Kind::game_ps4) games.insert(it.title_id);
    }
    for (const auto& g : games) if (!is_ours(g)) apps.erase(g);  // un jeu reste un jeu, même avec une appli du même numéro
    return apps;
}

Json Engine::family() {
    if (!small_ready(family_s_, family_gate, 3000)) return Json();
    const std::int64_t now = family_now(), off = utc_offset();
    const std::int64_t today = (now + off) / day_s * day_s - off, week = today - 6 * day_s, month = today - 29 * day_s;
    std::vector<std::pair<std::string, std::string>> accs;
    if (!accounts_bounded(accs)) return Json();
    // La dernière partie écrite par chaque joueur (base des sauvegardes de la console, en lecture seule).
    struct Last { std::string tid; std::int64_t at = 0; };
    auto last = std::make_shared<std::map<std::string, Last>>();
    if (!run_bounded(saves_gate, 5000, [last, accs] {
            for (const auto& a : accs)
                for (const bool ps4 : {false, true})
                    for (const auto& [t, saves] : progress::console(a.first, ps4))
                        for (const auto& s : saves) { Last& x = (*last)[a.first]; if (s.mtime > x.at) x = {t, s.mtime}; }
        })) { log("joueurs : la base des sauvegardes n'a pas répondu"); return Json(); }
    Json list;
    std::int64_t since = 0;
    {
        std::lock_guard<std::mutex> l(playtime_mu_);
        list = playtime_->sessions("", 3000);
        since = playtime_->sessions_since();
    }
    std::map<std::string, std::string> games;
    {
        MuGuard l(mu_, __FILE__, __LINE__);
        for (const auto& it : items_) if (!it.title_id.empty() && !it.title.empty()) games.emplace(it.title_id, it.title);
    }
    auto name_of = [&](const std::string& tid) { const auto g = games.find(tid); return g == games.end() ? tid : g->second; };
    const std::set<std::string> apps = app_titles();  // 1/12 (C17) : « Reprendre », « joue à… » : des jeux seulement
    Json rules, asks, bonus, events, clock, save_before;
    bool has_pin = false;
    std::int64_t reset_at = 0;
    {
        std::lock_guard<std::mutex> l(family_s_->mu);
        if (reset_if_due_locked(family_s_->data, now)) (void)writer_->put(family_s_->path, family_s_->data.dump());  // P4 : 24 h passées
        rules = family_s_->data["rules"]; asks = family_s_->data["asks"]; bonus = family_s_->data["bonus"]; events = family_s_->data["events"];
        clock = family_s_->data["clock_events"];
        save_before = family_s_->data["save_before"];
        has_pin = family_s_->data["pin"].is_object();
        reset_at = family_s_->data["pin_reset_at"].as_int(0);
    }
    const std::int64_t today_n = today / day_s;

    struct Game { std::int64_t seconds = 0, last = 0; };
    struct Player { std::string user, name; std::int64_t today = 0, week = 0, month = 0; std::map<std::string, Game> games; Json open; std::int64_t days[7] = {}; };
    std::vector<Player> players;
    for (const auto& a : accs) players.push_back({a.first, a.second, 0, 0, 0, {}, Json(), {}});
    std::int64_t unknown_week = 0, unknown_month = 0;
    for (const auto& s : list.items()) {
        if (s["end"].as_int() <= month) continue;
        Player* p = nullptr;
        for (auto& x : players) if (x.user == s["user"].as_string()) p = &x;
        if (!p) { unknown_week += part(s, week); unknown_month += part(s, month); continue; }  // ancien relevé sans joueur, ou compte supprimé
        p->today += part(s, today); p->week += part(s, week); p->month += part(s, month);
        for (int d = 0; d < 7; ++d) {  // un jour = de minuit à minuit, du plus ancien à aujourd'hui
            const std::int64_t from = week + d * day_s;
            p->days[d] += part(s, from) - part(s, from + day_s);
        }
        Game& g = p->games[s["title"].as_string()];
        g.seconds += part(s, month);
        g.last = std::max(g.last, s["end"].as_int());
        if (s["open"].as_bool() && !apps.count(s["title"].as_string())) { Json o = Json::object(); o.set("title_id", s["title"]); o.set("name", name_of(s["title"].as_string())); o.set("start", s["start"]); p->open = o; }
    }
    Json arr = Json::array();
    for (const auto& p : players) {
        Json j = Json::object();
        j.set("user", p.user); j.set("name", p.name); j.set("today", p.today); j.set("week", p.week); j.set("month", p.month);
        Json days = Json::array();
        for (const std::int64_t d : p.days) days.push(d);
        j.set("days", days); j.set("first_day", week);
        if (p.open.is_object()) j.set("open", p.open);
        std::vector<std::pair<std::string, Game>> gs(p.games.begin(), p.games.end());
        std::sort(gs.begin(), gs.end(), [](const auto& a, const auto& b) { return a.second.last > b.second.last; });
        Json recent = Json::array();
        for (std::size_t i = 0, n = 0; i < gs.size() && n < 8; ++i) {
            if (apps.count(gs[i].first)) continue;  // 1/12 (C17) : une appli ou un homebrew joués ne sont pas des « derniers jeux »
            ++n;
            Json g = Json::object();
            g.set("title_id", gs[i].first); g.set("name", name_of(gs[i].first)); g.set("seconds", gs[i].second.seconds); g.set("last", gs[i].second.last);
            recent.push(g);
        }
        j.set("recent", recent);
        if (const auto l = last->find(p.user); l != last->end() && l->second.at) { Json s = Json::object(); s.set("title_id", l->second.tid); s.set("name", name_of(l->second.tid)); s.set("at", l->second.at); j.set("last_save", s); }
        j.set("daily_minutes", rules[p.user]["daily_minutes"].as_int(0));
        j.set("mode", rules[p.user]["mode"].as_string() == "close" ? "close" : "remind");  // C21
        j.set("slots", rules[p.user]["slots"].is_object() ? rules[p.user]["slots"] : Json::object());
        j.set("blocked", rules[p.user]["blocked"].is_array() ? rules[p.user]["blocked"] : Json::array());
        j.set("save_before", save_before[p.user].as_bool());  // C29g
        j.set("bonus_today", bonus[p.user]["day"].as_int(-1) == today_n ? bonus[p.user]["minutes"].as_int(0) : 0);  // temps en plus accordé aujourd'hui
        for (const auto& a : asks.items())  // la dernière demande du jour : en attente, accordée ou refusée
            if (a["user"].as_string() == p.user && a["at"].as_int(0) >= today) { Json x = Json::object(); x.set("minutes", a["minutes"]); x.set("state", a["state"]); x.set("at", a["at"]); j.set("ask", x); }
        arr.push(j);
    }
    Json out = Json::object();
    out.set("now", now); out.set("since", since); out.set("players", arr);
    out.set("unknown_week", unknown_week); out.set("unknown_month", unknown_month);
    Json pending = Json::array();  // les demandes de temps en plus qui attendent un parent
    for (const auto& a : asks.items()) {
        if (a["state"].as_string() != "pending" || a["at"].as_int(0) < today) continue;
        Json x = a;
        for (const auto& pa : accs) if (pa.first == a["user"].as_string()) x.set("name", pa.second);
        pending.push(x);
    }
    out.set("asks", pending);
    // C21 : le rapport aux parents : les fermetures douces et les demandes des 7 derniers jours ; le code réglé ou non.
    Json closes = Json::array(), asks_week = Json::array();
    for (const auto& x : events.items()) if (x["at"].as_int(0) >= week) { Json y = x; y.set("name", name_of(x["title_id"].as_string())); closes.push(y); }
    for (const auto& a : asks.items()) if (a["at"].as_int(0) >= week) asks_week.push(a);
    out.set("closes", closes);
    out.set("asks_week", asks_week);
    out.set("pin", has_pin);
    if (has_pin && reset_at) out.set("pin_reset_at", reset_at);  // P4 : « Code oublié » demandé, effacé à cette heure
    Json clock_week = Json::array();  // P5 : les changements de l'heure de la console relevés (rapport aux parents)
    for (const auto& x : clock.items()) if (x["at"].as_int(0) >= week) clock_week.push(x);
    out.set("clock", clock_week);
    out.set("close_on", center_feature_now("parental_close"));  // sans attendre le fichier des fonctions  // C21 : la fermeture douce allumée (Dépannage)
    return out;
}

// 0.6 : demander du temps en plus. {user, minutes : 15 ou 30} : une demande en attente par joueur, 4 par jour au plus.
// Rien n'est accordé tout seul ; aucune notification sur la console (le parent répond depuis PS5 Center).
bool Engine::family_ask(const Json& b, Json& out, std::string& error) {
    const std::string user = b["user"].as_string();
    const std::int64_t minutes = b["minutes"].as_int(0);
    if (!hex_user(user)) { error = "compte inconnu"; return false; }
    if (minutes != 15 && minutes != 30) { error = "demandez 15 ou 30 minutes"; return false; }
    std::vector<std::pair<std::string, std::string>> accs;
    if (!accounts_bounded(accs)) { error = "le disque n'a pas répondu"; return false; }
    bool known = false;
    for (const auto& a : accs) known = known || a.first == user;
    if (!known) { error = "compte inconnu"; return false; }
    if (!small_ready(family_s_, family_gate, 3000)) { error = "le disque n'a pas répondu"; return false; }
    const std::int64_t now = family_now(), off = utc_offset(), today = (now + off) / day_s * day_s - off;
    std::lock_guard<std::mutex> l(family_s_->mu);
    Json asks = family_s_->data["asks"].is_array() ? family_s_->data["asks"] : Json::array(), keep = Json::array();
    int today_count = 0;
    for (const auto& a : asks.items()) {
        if (a["at"].as_int(0) < today - 7 * day_s) continue;  // une semaine d'historique, pas plus
        if (a["user"].as_string() == user && a["at"].as_int(0) >= today) {
            ++today_count;
            if (a["state"].as_string() == "pending") { error = "une demande attend déjà un parent"; return false; }
        }
        keep.push(a);
    }
    if (today_count >= 4) { error = "4 demandes par jour au plus"; return false; }
    unsigned char r[6];
    arc4random_buf(r, sizeof r);
    char id[16];
    std::snprintf(id, sizeof id, "%02x%02x%02x%02x%02x%02x", r[0], r[1], r[2], r[3], r[4], r[5]);
    Json a = Json::object();
    a.set("id", std::string(id)); a.set("user", user); a.set("minutes", minutes); a.set("at", now); a.set("state", "pending");
    keep.push(a);
    family_s_->data.set("asks", keep);
    (void)writer_->put(family_s_->path, family_s_->data.dump());
    ++revision_;
    out = a;
    log("famille : demande de temps en plus (%lld min)", static_cast<long long>(minutes));
    return true;
}

// {id, yes} : le parent décide. Oui : les minutes s'ajoutent à la durée du jour, les rappels repartent de là.
bool Engine::family_answer(const Json& b, std::string& error) {
    const std::string id = b["id"].as_string();
    const bool yes = b["yes"].as_bool(false);
    if (!small_ready(family_s_, family_gate, 3000)) { error = "le disque n'a pas répondu"; return false; }
    const std::int64_t now = family_now(), off = utc_offset(), today_n = (now + off) / day_s;
    std::lock_guard<std::mutex> l(family_s_->mu);
    if (!pin_ok_locked(family_s_->data, b["pin"].as_string(), now, error)) { (void)writer_->put(family_s_->path, family_s_->data.dump()); return false; }  // P3
    Json asks = family_s_->data["asks"].is_array() ? family_s_->data["asks"] : Json::array(), out = Json::array();
    bool found = false;
    std::string user;
    std::int64_t minutes = 0;
    for (auto a : asks.items()) {
        if (a["id"].as_string() == id && a["state"].as_string() == "pending") {
            found = true; user = a["user"].as_string(); minutes = a["minutes"].as_int(0);
            a.set("state", yes ? "yes" : "no"); a.set("answered_at", now);
        }
        out.push(a);
    }
    if (!found) { error = "demande inconnue ou déjà répondue"; return false; }
    family_s_->data.set("asks", out);
    if (yes) {
        Json bonus = family_s_->data["bonus"].is_object() ? family_s_->data["bonus"] : Json::object();
        const std::int64_t had = bonus[user]["day"].as_int(-1) == today_n ? bonus[user]["minutes"].as_int(0) : 0;
        Json x = Json::object();
        x.set("day", today_n); x.set("minutes", std::min<std::int64_t>(240, had + minutes));
        bonus.set(user, x);
        family_s_->data.set("bonus", bonus);
        Json sent = family_s_->data["sent"].is_object() ? family_s_->data["sent"] : Json::object();
        sent.set(user, "");  // les rappels repartent de la nouvelle durée
        family_s_->data.set("sent", sent);
    }
    (void)writer_->put(family_s_->path, family_s_->data.dump());
    ++revision_;
    log("famille : demande %s", yes ? "accordée" : "refusée");
    return true;
}

// {user, daily_minutes?, mode?, slots?, blocked?, pin?} : daily_minutes 0 = pas de durée, sinon 15 min à 12 h ; mode
// « remind » (rappel seul, par défaut) ou « close » (fermeture douce, C21) ; slots : plages par jour ; blocked : jeux bloqués.
// Les champs absents gardent leur valeur. Avec un code parent réglé, il est demandé.
bool Engine::family_set_rule(const Json& b, std::string& error) {
    const std::string user = b["user"].as_string();
    if (!hex_user(user)) { error = "compte inconnu"; return false; }
    if (b.has("daily_minutes")) { const std::int64_t m = b["daily_minutes"].as_int(-1); if (m != 0 && (m < 15 || m > 720)) { error = "durée invalide (15 minutes à 12 heures)"; return false; } }
    if (b.has("mode") && b["mode"].as_string() != "remind" && b["mode"].as_string() != "close") { error = "mode inconnu"; return false; }
    if (b["mode"].as_string() == "close" && !center_feature("parental_close")) { error = "la fermeture douce est coupée (Dépannage)"; return false; }  // C21 : essai sur console seulement avec l'accord du propriétaire
    if (b.has("slots") && !slots_ok(b["slots"])) { error = "plages invalides"; return false; }
    if (b.has("blocked")) {
        if (!b["blocked"].is_array() || b["blocked"].size() > 200) { error = "liste de jeux invalide"; return false; }
        for (const auto& t : b["blocked"].items()) if (!title_id_ok(t.as_string())) { error = "liste de jeux invalide"; return false; }
    }
    if (!small_ready(family_s_, family_gate, 3000)) { error = "le disque n'a pas répondu"; return false; }
    const std::int64_t now = family_now();
    {
        std::lock_guard<std::mutex> l(family_s_->mu);
        if (b["mode"].as_string() == "close" && (reset_if_due_locked(family_s_->data, now), !family_s_->data["pin"].is_object())) { error = "réglez d'abord un code parent"; return false; }  // P12
        if (!pin_ok_locked(family_s_->data, b["pin"].as_string(), now, error)) { (void)writer_->put(family_s_->path, family_s_->data.dump()); return false; }
        Json rules = family_s_->data["rules"].is_object() ? family_s_->data["rules"] : Json::object();
        Json x = rules[user].is_object() ? rules[user] : Json::object();
        for (const char* k : {"daily_minutes", "mode", "slots", "blocked"}) if (b.has(k)) x.set(k, b[k]);
        rules.set(user, x);
        family_s_->data.set("rules", rules);
        (void)writer_->put(family_s_->path, family_s_->data.dump());  // sous le verrou : jamais deux écritures dans le désordre
    }
    ++revision_;
    return true;
}

// C21 : le code parent. set {pin, old?} ; clear {pin} ; check {pin} ; reset {confirm: "OUBLIE"} (code oublié : depuis un
// appareil déjà associé, après confirmation). Jamais gardé en clair : sel + SHA-256.
bool Engine::family_pin(const Json& b, std::string& error, bool local) {
    const std::string action = b["action"].as_string();
    if (!small_ready(family_s_, family_gate, 3000)) { error = "le disque n'a pas répondu"; return false; }
    const std::int64_t now = family_now();
    std::lock_guard<std::mutex> l(family_s_->mu);
    Json& d = family_s_->data;
    bool ok = true;
    reset_if_due_locked(d, now);
    if (action == "reset") {  // P4 : à la télé seulement ; le code est effacé 24 h plus tard, et une notification le dit tout de suite
        if (!local) { error = "« Code oublié » se fait à la télé de la PS5"; return false; }
        if (b["confirm"].as_string() != "OUBLIE") { error = "confirmation manquante"; return false; }
        if (!d["pin"].is_object()) { error = "aucun code parent"; return false; }
        if (!d["pin_reset_at"].as_int(0)) {
            d.set("pin_reset_at", now + day_s);
            const std::string msg = ui_text("Code parent : « Code oublié » demandé à la télé. Il sera effacé dans 24 heures ; tapez le bon code d'ici là pour l'annuler.");
            const std::string sub = ui_text("Contrôle parental (PS5 Center › Joueurs)");
            (void)bounded::start(alert_gate, [msg, sub] { notify::send(msg, sub); });
        }
    } else if (action == "check") {
        ok = pin_ok_locked(d, b["pin"].as_string(), now, error);
    } else if (action == "clear") {
        ok = pin_ok_locked(d, b["pin"].as_string(), now, error);
        if (ok) d.set("pin", Json());
    } else if (action == "set") {
        if (!pin_digits(b["pin"].as_string())) { error = "le code parent a 4 à 8 chiffres"; return false; }
        ok = pin_ok_locked(d, b["old"].as_string(), now, error);
        if (ok) {
            unsigned char r[12];
            arc4random_buf(r, sizeof r);
            std::string salt;
            for (unsigned char c : r) { char h[3]; std::snprintf(h, sizeof h, "%02x", c); salt += h; }
            Json p = Json::object();
            p.set("salt", salt); p.set("hash", pin_hash(salt, b["pin"].as_string()));
            d.set("pin", p);
        }
    } else { error = "action inconnue"; return false; }
    (void)writer_->put(family_s_->path, d.dump());  // les essais faux comptent aussi
    if (ok) { ++revision_; log("famille : code parent (%s)", action.c_str()); }
    return ok;
}

// Toutes les 30 s, pendant une partie seulement, dans la boucle du moteur : de la mémoire et des lancements, rien d'autre.
// 15 min avant la durée choisie, puis quand elle est atteinte ; une fois par jour chacune.
// C21 : la fermeture douce, toutes les 30 s pendant une partie, dans la boucle du moteur : de la mémoire et des lancements
// bornés, rien d'autre. L'heure limite : la fin de la plage en cours, la fin du temps du jour, ou tout de suite (hors plage,
// jeu bloqué). 5 min avant : un avertissement ; à l'heure : « pensez à sauvegarder », puis 60 s ; jamais pendant une copie
// ni une installation de la Boutique (on attend leur fin).
// 29/11 : un jeu bloqué au premier plan alors que la fermeture douce est coupée : une notification, une fois par jeu, par
// joueur et par jour (mémoire seule, rien d'écrit) ; le parent l'allume sur place dans PS5 Center (Joueurs › contrôle parental).
void Engine::family_blocked_off(const std::string& user, const std::string& tid, std::int64_t now) {
    const std::string mark = user + "|" + tid + "|" + std::to_string((now + utc_offset()) / day_s);
    if (fam_blocked_said_ == mark) return;
    fam_blocked_said_ = mark;
    const std::string msg = ui_text("%s est bloqué par le contrôle parental, mais la fermeture douce est coupée : allumez-la dans PS5 Center (Joueurs, contrôle parental).", "\x02");
    const std::string sub = ui_text("Contrôle parental (PS5 Center › Joueurs)");
    (void)bounded::start(alert_gate, [this, tid, msg, sub] {
        std::string m = msg, game = tid;
        { MuGuard l(mu_, __FILE__, __LINE__); for (const auto& it : items_) if (it.title_id == tid && !it.title.empty()) { game = it.title; break; } }
        if (const auto p = m.find('\x02'); p != std::string::npos) m.replace(p, 1, game);
        notify::send(m, sub);
    });
    log("contrôle parental : %s bloqué, fermeture douce coupée", tid.c_str());
}

void Engine::family_close_tick(std::int64_t now, const std::string& user, const std::string& tid, const Json& rule, std::int64_t limit, std::int64_t played, bool only_blocked) {
    if (tid.empty()) { family_close_ = FamilyClose(); return; }
    const std::int64_t off = utc_offset(), local = now + off, minute = local % day_s / 60, wday = (local / day_s + 4) % 7;  // 1er janvier 1970 : un jeudi
    std::int64_t deadline = 0;
    std::string why;
    for (const auto& b : rule["blocked"].items()) if (b.as_string() == tid) { deadline = now; why = "blocked"; }
    const Json& day = rule["slots"][std::to_string(wday)];
    if (!deadline && day.is_array() && !only_blocked) {  // 29/11 : en « rappel seul », seul un jeu bloqué se ferme  // une plage réglée pour ce jour : dedans, sa fin ; dehors, tout de suite
        std::int64_t end = -1;
        for (const auto& r : day.items()) if (minute >= r[std::size_t{0}].as_int() && minute < r[std::size_t{1}].as_int()) end = r[std::size_t{1}].as_int();
        if (end < 0) { deadline = now; why = "slot"; }
        else { deadline = now + (end - minute) * 60; why = "slot"; }
    }
    if (limit > 0) {
        const std::int64_t at = now + std::max<std::int64_t>(0, limit * 60 - played);
        if (!deadline || at < deadline) { deadline = at; why = "time"; }
    }
    if (!deadline) { family_close_ = FamilyClose(); return; }
    FamilyClose& c = family_close_;
    if (c.user != user || c.tid != tid) c = FamilyClose{user, tid, why, deadline, 0, false, false};
    c.deadline = deadline; c.why = why;
    if (now < deadline && (c.warned0 || c.close_at)) { c.warned0 = false; c.close_at = 0; }  // temps en plus accordé : plus de fermeture
    if (deadline - now > 5 * 60) c.warned5 = false;                                         // et l'avertissement des 5 min revient
    auto say = [this, user, tid](const std::string& msg) {  // le nom du joueur, du jeu, et l'envoi : dans un fil à part, sans l'attendre
        const std::string sub = ui_text("Contrôle parental (PS5 Center › Joueurs)");
        (void)bounded::start(alert_gate, [this, user, tid, msg, sub] {
            std::string name = "?", game = tid, m = msg;
            for (const auto& a : accounts::list()) if (a.user_id == user) name = a.name;
            { MuGuard l(mu_, __FILE__, __LINE__); for (const auto& it : items_) if (it.title_id == tid && !it.title.empty()) { game = it.title; break; } }
            if (const auto p = m.find('\x01'); p != std::string::npos) m.replace(p, 1, name);
            if (const auto p = m.find('\x02'); p != std::string::npos) m.replace(p, 1, game);
            notify::send(m, sub);
        });
    };
    if (!c.warned5 && deadline - now <= 5 * 60 && deadline > now) {
        c.warned5 = true;
        say(ui_text("%s : il reste 5 minutes de jeu, pensez à sauvegarder", "\x01"));
    }
    if (now >= deadline && !c.warned0) {
        c.warned0 = true;
        std::int64_t closed_day = -1;
        { std::lock_guard<std::mutex> l(family_s_->mu); closed_day = family_s_->data["closed"][user].as_int(-1); }
        const bool again = family_rules::close_without_delay(now, deadline, closed_day, (now + off) / day_s);  // P8 : relancé après une fermeture
        c.close_at = again ? now : now + close_grace_s();
        if (again) say(why == "blocked" ? ui_text("%s : ce jeu est bloqué, il se ferme", "\x01") : ui_text("%s : le temps de jeu est déjà fini, le jeu se ferme", "\x01"));
        else say(why == "blocked" ? ui_text("%s est bloqué par le contrôle parental : fermeture dans 60 s", "\x02") : ui_text("%s : le temps de jeu est fini, pensez à sauvegarder : le jeu se ferme dans 1 minute", "\x01"));
        if (!again) return;
    }
    if (!c.close_at || now < c.close_at) return;
    {   // une copie de Backup Center ou une installation de la Boutique en cours : on attend leur fin, 15 min au plus (P7)
        std::string id, ttl;
        bool busy = queue_->running(id, ttl);
        { std::lock_guard<std::mutex> l(shop_job_mu_); busy = busy || (shop_job_.is_object() && !shop_job_["finished"].as_int()); }
        if (busy) {
            if (!c.wait_since) c.wait_since = now;
            if (!family_rules::close_wait_over(now, c.wait_since)) return;
            log("contrôle parental : 15 min d'attente passées, le jeu se ferme pendant la copie");
        }
    }
    c.wait_since = 0;
    c.close_at = 0;
    c.warned0 = false;  // relancé : de nouveau le message, puis 60 s
    family_note_close(now, user, tid, why);
    // 29/11 : son propre fil : sur celui des messages, il prenait la place de « … a été fermé » (message perdu)
    (void)bounded::start(close_gate, [this, tid] { std::string e; if (!close_foreground(tid, e)) log("contrôle parental : fermeture refusée (%s)", e.c_str()); });
    if (why == "blocked") say(ui_text("%s a été fermé : jeu bloqué par le contrôle parental", "\x02"));  // 29/11 : le parent le voit dans les notifications
    log("contrôle parental : fermeture douce (%s)", why.c_str());
}

// Pour le rapport : l'heure, le joueur (vide : inconnu), le jeu, la raison (8 jours gardés) ; P8 : fermé aujourd'hui.
void Engine::family_note_close(std::int64_t now, const std::string& user, const std::string& tid, const std::string& why) {
    std::lock_guard<std::mutex> l(family_s_->mu);
    Json ev = family_s_->data["events"].is_array() ? family_s_->data["events"] : Json::array(), keep = Json::array();
    for (const auto& x : ev.items()) if (x["at"].as_int() > now - 8 * day_s && keep.size() < 300) keep.push(x);
    Json x = Json::object();
    x.set("at", now); x.set("user", user); x.set("title_id", tid); x.set("why", why);
    keep.push(x);
    family_s_->data.set("events", keep);
    if (!user.empty()) {
        Json closed = family_s_->data["closed"].is_object() ? family_s_->data["closed"] : Json::object();
        closed.set(user, (now + utc_offset()) / day_s);
        family_s_->data.set("closed", closed);
    }
    (void)writer_->put(family_s_->path, family_s_->data.dump());
}

// 29/11 (cap du propriétaire : « notre démon peut surveiller ») : toutes les 2 s, dans la boucle du moteur, seulement s'il existe
// au moins un jeu bloqué et que la fermeture douce est allumée (sinon rien, et le relevé des 30 s le dit) : le jeu au premier
// plan (sonde bornée, réponse gardée 0,5 s), le joueur du dernier relevé (aucun appel au système ici). Bloqué pour ce joueur,
// ou pour un des profils si on ne sait pas qui joue : fermé tout de suite (sans les 60 s), une notification qui dit pourquoi
// (le parent la voit dans PS5 Center), une ligne au journal, noté pour le rapport. Relancé : refermé ; la notification, une
// fois par lancement (le jeu quitte le premier plan, elle pourra revenir).
void Engine::family_block_watch(std::int64_t now) {
    std::map<std::string, std::set<std::string>> by;  // joueur → jeux bloqués
    bool loaded = false;
    {
        std::lock_guard<std::mutex> l(family_s_->mu);
        loaded = family_s_->loaded;
        if (loaded) for (const auto& [u, r] : family_s_->data["rules"].members())
            for (const auto& b : r["blocked"].items()) if (!b.as_string().empty()) by[u].insert(b.as_string());
    }
    if (!loaded) return;  // pas encore lu : le relevé des 30 s le lit (dès le premier tour si un jeu tourne) ; rien au démarrage ici
    if (by.empty()) { fam_block_tid_.clear(); fam_seen_tid_.clear(); return; }
    if (!center_feature_now("parental_close")) return;  // coupée : le relevé des 30 s le dit (une fois par jeu et par jour)
    const std::string run = images::running_title_soon();
    if (run == "?") return;  // la console ne dit pas ce qui est ouvert : on réessaie au relevé suivant
    if (run.empty() || pbc::is_ours(run)) { fam_block_tid_.clear(); fam_seen_tid_.clear(); return; }
    std::string user = fam_play_user_;
#if !defined(PBCK_PS5)
    user.clear();
    fs::read(fs::host("/data/pbc-test-user"), user, 64);  // Mac (tests) : qui joue (absent : inconnu)
#endif
    bool blocked = false;
    for (const auto& [u, s] : by) if ((user.empty() || u == user) && s.count(run)) blocked = true;
    if (run != fam_seen_tid_) {  // une ligne par jeu vu, jamais toutes les 2 s
        fam_seen_tid_ = run;
        log("famille : %s au premier plan, joueur %s : %s", run.c_str(), user.empty() ? "?" : user.c_str(), blocked ? "bloqué → fermeture" : "autorisé");
    }
    if (!blocked) { fam_block_tid_.clear(); return; }
    const bool again = fam_block_tid_ == run;
    if (again && now - fam_block_at_ < 10) return;  // la fermeture prend quelques secondes : on n'insiste qu'après 10 s
    fam_block_at_ = now;
    (void)bounded::start(close_gate, [this, run] { std::string e; if (!close_foreground(run, e)) log("famille : fermeture de %s refusée (%s)", run.c_str(), e.c_str()); });
    if (again) return;  // toujours là : refermé, sans redire
    fam_block_tid_ = run;
    family_note_close(now, user, run, "blocked");
    const std::string msg = ui_text("%s a été fermé : jeu bloqué par le contrôle parental", "\x02"), sub = ui_text("Contrôle parental (PS5 Center › Joueurs)");
    (void)bounded::start(alert_gate, [this, run, msg, sub] {
        std::string m = msg, game = run;
        { MuGuard l(mu_, __FILE__, __LINE__); for (const auto& it : items_) if (it.title_id == run && !it.title.empty()) { game = it.title; break; } }
        if (const auto p = m.find('\x02'); p != std::string::npos) m.replace(p, 1, game);
        notify::send(m, sub);
    });
}

void Engine::family_tick(std::int64_t, const std::string& run) {
    Json rules;
    {
        std::lock_guard<std::mutex> l(family_s_->mu);
        if (family_s_->loaded) rules = family_s_->data["rules"];
        else rules = Json::array();  // pas encore lu
    }
    if (rules.is_array()) { const auto s = family_s_; (void)bounded::start(family_gate, [s] { small_read(*s); }); return; }
    if (!rules.is_object() || rules.members().empty()) return;
    // P5 : l'heure de la console comparée à une horloge qui ne recule pas ; un saut est corrigé (clock_fix) et noté pour le
    // rapport ; le temps joué est mesuré par le moteur, jamais par l'heure seule.
    const std::int64_t raw = raw_now(), st = steady_s();
    std::int64_t now = raw;
    {
        std::lock_guard<std::mutex> l(family_s_->mu);
        Json& d = family_s_->data;
        std::int64_t fix = d["clock_fix"].as_int(0), jump = family_rules::clock_jump(fam_wall_, fam_steady_, raw, st);
        if (!fam_steady_) jump = -family_rules::clock_back_at_start(d["clock_last"].as_int(0), raw + fix);  // reculée pendant l'arrêt
        fam_wall_ = raw; fam_steady_ = st;
        if (jump) {
            fix -= jump;
            Json ev = d["clock_events"].is_array() ? d["clock_events"] : Json::array(), keep = Json::array();
            for (const auto& x : ev.items()) if (x["at"].as_int(0) > raw + fix - 8 * day_s && keep.size() < 100) keep.push(x);
            Json x = Json::object();
            x.set("at", raw + fix); x.set("jump", jump);
            keep.push(x);
            d.set("clock_events", keep);
            log("contrôle parental : l'heure de la console a changé (%lld s), corrigée", static_cast<long long>(jump));
        }
        now = raw + fix;
        if (jump || now - fam_saved_ >= 300) {  // l'heure sûre et le temps joué : écrits toutes les 5 min, ou tout de suite après un saut
            d.set("clock_fix", fix); d.set("clock_last", now);
            (void)writer_->put(family_s_->path, d.dump());
            fam_saved_ = now;
        }
    }
    const std::int64_t off = utc_offset(), today = (now + off) / day_s * day_s - off;
    Json list;
    { std::lock_guard<std::mutex> l(playtime_mu_); list = playtime_->sessions("", 200); }
    std::string user;
    for (const auto& s : list.items()) if (s["open"].as_bool()) user = s["user"].as_string();
#if !defined(PBCK_PS5)
    if (user.empty()) fs::read(fs::host("/data/pbc-test-user"), user, 64);  // Mac (tests) : qui joue
#endif
    Json bonus;
    { std::lock_guard<std::mutex> l(family_s_->mu); bonus = family_s_->data["bonus"]; }
    const std::int64_t base = user.empty() ? 0 : rules[user]["daily_minutes"].as_int(0);
    const std::int64_t limit = base > 0 && bonus[user]["day"].as_int(-1) == today / day_s ? base + bonus[user]["minutes"].as_int(0) : base;  // + le temps en plus accordé aujourd'hui
    std::int64_t played = 0;
    for (const auto& s : list.items()) if (s["user"].as_string() == user) played += part(s, today);
    if (!user.empty()) {  // P5 : le temps joué aujourd'hui, mesuré par le moteur (relevés toutes les 30 s) : le seul qui compte
        std::lock_guard<std::mutex> l(family_s_->mu);
        Json& d = family_s_->data;
        const std::int64_t day = today / day_s;
        const Json pl = d["played"][user];
        std::int64_t acc = pl["day"].as_int(-1) == day ? pl["s"].as_int(0) : -1;
        if (acc < 0) acc = played;                                             // premier relevé du jour : les parties notées
        else if (fam_play_user_ == user) acc += family_rules::played_step(fam_play_steady_, st);
        else if (!fam_play_steady_) acc = std::max(acc, played);               // moteur relancé dans la journée
        Json all = d["played"].is_object() ? d["played"] : Json::object(), x = Json::object();
        x.set("day", day); x.set("s", acc);
        all.set(user, x);
        d.set("played", all);
        played = acc;
    }
    fam_play_user_ = user; fam_play_steady_ = st;
    std::string tid;
    for (const auto& s : list.items()) if (s["open"].as_bool()) tid = s["title"].as_string();  // le jeu au premier plan (sa session ouverte)
    if (tid.empty()) tid = run;  // 29/11 : sans session (joueur inconnu sur la PS5), le jeu relevé au premier plan
    // 29/11 : un jeu bloqué est fermé quel que soit le chemin (lancé depuis le menu de la PS5 aussi : le jeu au premier plan, déjà
    // relevé) et quel que soit le mode ; en « rappel seul », seulement lui (ni plage ni durée).
    bool blocked = false;  // 29/11 : joueur inconnu : bloqué si un des profils le bloque
    if (!tid.empty()) for (const auto& [u, r] : rules.members()) if (user.empty() || u == user) for (const auto& b : r["blocked"].items()) blocked = blocked || b.as_string() == tid;
    const bool close_mode = !user.empty() && rules[user]["mode"].as_string() == "close";
    const bool close_on = center_feature_now("parental_close");  // boucle du moteur : jamais d'attente
    const bool closing = close_mode && close_on && !blocked;  // 29/11 : un jeu bloqué, lui, est fermé tout de suite (family_block_watch)
    if (closing) family_close_tick(now, user, tid, rules[user], limit, played, false);
    else family_close_ = FamilyClose();
    if (blocked && !close_on) family_blocked_off(user, tid, now);  // la fermeture douce coupée : on le dit (une fois par jeu et par jour)
    if (limit <= 0) return;
    const int stage = played >= limit * 60 ? 2 : played >= (limit - 15) * 60 && limit > 15 ? 1 : 0;
    if (!stage || closing) return;  // fermeture douce : ses propres messages (5 min, puis 1 min), jamais « Rien n'est coupé »
    const std::string mark = std::to_string(today / day_s) + ":" + std::to_string(stage);
    {
        std::lock_guard<std::mutex> l(family_s_->mu);
        Json sent = family_s_->data["sent"].is_object() ? family_s_->data["sent"] : Json::object();
        const std::string had = sent[user].as_string();
        if (had == mark || (had.size() == mark.size() && had.compare(0, had.size() - 1, mark, 0, mark.size() - 1) == 0 && had.back() > mark.back())) return;
        sent.set(user, mark);
        family_s_->data.set("sent", sent);
        (void)writer_->put(family_s_->path, family_s_->data.dump());
    }
    // Le nom du joueur et l'envoi : dans un fil à part, sans l'attendre.
    const std::string msg = stage == 2 ? ui_text("%s : le temps de jeu choisi pour aujourd'hui est atteint", "\x01") : ui_text("%s : encore 15 minutes de jeu aujourd'hui", "\x01");
    const std::string sub = ui_text("Rappel réglé dans PS5 Center › Joueurs. Rien n'est coupé.");
    (void)bounded::start(alert_gate, [user, msg, sub] {
        std::string name = "?", m = msg;
        for (const auto& a : accounts::list()) if (a.user_id == user) name = a.name;
        if (const auto p = m.find('\x01'); p != std::string::npos) m.replace(p, 1, name);
        notify::send(m, sub);
    });
    log("famille : rappel %d", stage);
}

}  // namespace pbc

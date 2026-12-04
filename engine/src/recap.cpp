// PS5 Center 0.6 « Souvenirs » : le bilan de la maison, du mois ou de l'année, façon Wrap-Up. Lecture seule : nos sessions
// de jeu (progress::Tracker), les trophées déjà lus (trophies()), la galerie locale (quelques captures, montrées par leur
// identifiant, jamais envoyées ailleurs). Calculé à la demande, gardé 10 min (6 h pour une période finie) ; rien sur un
// tic ni au démarrage.
#include "engine.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <map>

#include "accounts/accounts.hpp"

namespace pbc {

namespace {
// Début et fin (exclue) d'un mois « AAAA-MM » ou d'une année « AAAA », heure locale de la console.
bool range_of(const std::string& period, const std::string& at, std::int64_t& from, std::int64_t& to, std::string& key) {
    std::tm t{};
    const std::time_t now = std::time(nullptr);
    ::localtime_r(&now, &t);
    int y = t.tm_year + 1900, m = t.tm_mon + 1;
    if (period == "year") {
        if (!at.empty()) { if (at.size() != 4 || at.find_first_not_of("0123456789") != std::string::npos) return false; y = std::atoi(at.c_str()); }
        if (y < 2020 || y > 2100) return false;
        std::tm a{}; a.tm_year = y - 1900; a.tm_mon = 0; a.tm_mday = 1; a.tm_isdst = -1;
        std::tm b{}; b.tm_year = y + 1 - 1900; b.tm_mon = 0; b.tm_mday = 1; b.tm_isdst = -1;
        from = static_cast<std::int64_t>(std::mktime(&a)); to = static_cast<std::int64_t>(std::mktime(&b));
        key = std::to_string(y);
        return true;
    }
    if (period != "month") return false;
    if (!at.empty()) {
        if (at.size() != 7 || at[4] != '-' || at.substr(0, 4).find_first_not_of("0123456789") != std::string::npos || at.substr(5).find_first_not_of("0123456789") != std::string::npos) return false;
        y = std::atoi(at.substr(0, 4).c_str()); m = std::atoi(at.substr(5).c_str());
    }
    if (y < 2020 || y > 2100 || m < 1 || m > 12) return false;
    std::tm a{}; a.tm_year = y - 1900; a.tm_mon = m - 1; a.tm_mday = 1; a.tm_isdst = -1;
    std::tm b{}; b.tm_year = (m == 12 ? y + 1 : y) - 1900; b.tm_mon = m == 12 ? 0 : m; b.tm_mday = 1; b.tm_isdst = -1;
    from = static_cast<std::int64_t>(std::mktime(&a)); to = static_cast<std::int64_t>(std::mktime(&b));
    char k[16];
    std::snprintf(k, sizeof k, "%04d-%02d", y, m);
    key = k;
    return true;
}

std::string day_of(std::int64_t t) {
    const std::time_t x = static_cast<std::time_t>(t);
    std::tm d{};
    ::localtime_r(&x, &d);
    char b[16];
    std::snprintf(b, sizeof b, "%04d-%02d-%02d", d.tm_year + 1900, d.tm_mon + 1, d.tm_mday);
    return b;
}
}  // namespace

// ?period=month|year&at=AAAA-MM|AAAA (vide : la période en cours).
Json Engine::recap(const std::string& period, const std::string& at, std::string& error) {
    std::int64_t from = 0, to = 0;
    std::string key;
    if (!range_of(period, at, from, to, key)) { error = "période inconnue"; return Json(); }
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    {
        std::lock_guard<std::mutex> l(recap_mu_);
        const auto it = recap_cache_.find(period + key);
        if (it != recap_cache_.end() && now - it->second.first < (to <= now ? 6 * 3600 : 600)) return it->second.second;
    }
    // 1. Les sessions de la période (coupées aux bords) : par joueur, par jeu, par jour.
    Json list;
    std::int64_t since = 0;
    {
        std::lock_guard<std::mutex> l(playtime_mu_);
        list = playtime_->sessions("", 3000);
        since = playtime_->sessions_since();
    }
    std::map<std::string, std::string> names, games;
    for (const auto& a : accounts::list()) names[a.user_id] = a.name;
    {
        MuGuard l(mu_, __FILE__, __LINE__);
        for (const auto& it : items_) if (!it.title_id.empty() && !it.title.empty()) games.emplace(it.title_id, it.title);
    }
    struct Player { std::int64_t seconds = 0, sessions = 0, longest = 0; std::map<std::string, std::int64_t> per_game; };
    std::map<std::string, Player> players;
    std::map<std::string, std::int64_t> per_game, per_day;
    std::int64_t total = 0, count = 0;
    for (const auto& s : list.items()) {
        const std::int64_t a = std::max(from, s["start"].as_int(0)), b = std::min(to, s["end"].as_int(0));
        if (b <= a) continue;
        const std::int64_t sec = b - a;
        const std::string tid = s["title"].as_string(), user = s["user"].as_string();
        Player& p = players[user];
        p.seconds += sec; ++p.sessions; p.longest = std::max(p.longest, sec); p.per_game[tid] += sec;
        per_game[tid] += sec;
        per_day[day_of(a)] += sec;
        total += sec; ++count;
    }
    auto game_json = [&](const std::string& tid, std::int64_t sec) {
        Json g = Json::object();
        g.set("title_id", tid);
        const auto n = games.find(tid);
        g.set("name", n != games.end() ? n->second : std::string());
        g.set("minutes", (sec + 30) / 60);
        return g;
    };
    std::vector<std::pair<std::string, std::int64_t>> top(per_game.begin(), per_game.end());
    std::sort(top.begin(), top.end(), [](const auto& x, const auto& y) { return x.second > y.second; });
    Json top_games = Json::array();
    for (std::size_t i = 0; i < top.size() && i < 5; ++i) top_games.push(game_json(top[i].first, top[i].second));
    Json ps = Json::array();
    std::vector<std::pair<std::string, const Player*>> order;
    for (const auto& [u, p] : players) order.push_back({u, &p});
    std::sort(order.begin(), order.end(), [](const auto& x, const auto& y) { return x.second->seconds > y.second->seconds; });
    for (const auto& [u, p] : order) {
        Json x = Json::object();
        x.set("user", u);
        const auto n = names.find(u);
        x.set("name", n != names.end() ? n->second : std::string());
        x.set("minutes", (p->seconds + 30) / 60);
        x.set("sessions", p->sessions);
        x.set("longest_minutes", (p->longest + 30) / 60);
        const auto best = std::max_element(p->per_game.begin(), p->per_game.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
        if (best != p->per_game.end()) x.set("top", game_json(best->first, best->second));
        ps.push(x);
    }
    Json record = Json::object();
    if (!per_day.empty()) {
        const auto best = std::max_element(per_day.begin(), per_day.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
        record.set("day", best->first);
        record.set("minutes", (best->second + 30) / 60);
    }
    // 2. Les trophées gagnés dans la période (ceux que la lecture des trophées connaît), platines à part.
    Json tro = Json::object(), plats = Json::array();
    std::int64_t earned = 0;
    Json t = center_feature("trophies") ? trophies_known() : Json();  // 3.2.62 : déjà lus : sans relire
    if (t.is_null()) t = trophies();
    std::map<std::string, std::string> set_titles;
    for (const auto& x : t["sets"].items()) set_titles[x["id"].as_string()] = x["title"].as_string();
    Json by = Json::array();
    for (const auto& p : t["players"].items()) {
        std::int64_t n = 0;
        for (const auto& r : p["recent"].items()) {
            const std::int64_t when = r["at"].as_int(0);
            if (when < from || when >= to) continue;
            ++n;
            if (r["grade"].as_string() == "P") {
                Json pl = Json::object();
                pl.set("player", p["name"]);
                pl.set("game", set_titles[r["set"].as_string()]);
                pl.set("at", when);
                plats.push(pl);
            }
        }
        if (n) { Json b = Json::object(); b.set("name", p["name"]); b.set("count", n); by.push(b); }
        earned += n;
    }
    tro.set("count", earned);
    tro.set("platinum", plats);
    tro.set("by_player", by);
    // 3. Quelques captures de la période (galerie locale) : l'identifiant suffit, l'image se lit par /gallery/thumb.
    Json shots = Json::array();
    const Json g = gallery("photo", "", 0, 400);
    std::vector<Json> in;
    for (const auto& x : g["items"].items()) if (x["at"].as_int(0) >= from && x["at"].as_int(0) < to) in.push_back(x);
    for (std::size_t i = 0; i < 4 && i < in.size(); ++i) {
        const Json& x = in[in.size() <= 4 ? i : i * (in.size() - 1) / 3];  // réparties sur la période
        Json y = Json::object();
        y.set("id", x["id"]); y.set("at", x["at"]); y.set("game", x["game"]);
        shots.push(y);
    }
    Json out = Json::object();
    out.set("period", period);
    out.set("key", key);
    out.set("from", from);
    out.set("to", to);
    out.set("minutes", (total + 30) / 60);
    out.set("sessions", count);
    out.set("games_count", static_cast<std::int64_t>(per_game.size()));
    out.set("games", top_games);
    out.set("players", ps);
    out.set("record", record);
    out.set("trophies", tro);
    out.set("shots", shots);
    out.set("complete", since <= from);  // nos sessions remontent assez loin pour toute la période
    std::lock_guard<std::mutex> l(recap_mu_);
    if (recap_cache_.size() > 24) recap_cache_.clear();
    recap_cache_[period + key] = {now, out};
    return out;
}

// La frise des moments forts, la plus récente d'abord : un nouveau jeu pour un joueur, 10, 50 ou 100 heures sur un jeu, un
// platine, et la fin de chaque partie d'au moins 10 minutes (durée, trophées gagnés pendant). Lecture seule, gardée 5 min.
Json Engine::moments(std::size_t limit) {
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    {
        std::lock_guard<std::mutex> l(recap_mu_);
        const auto it = recap_cache_.find("moments");
        if (it != recap_cache_.end() && now - it->second.first < 300) {
            Json out = Json::array();
            for (const auto& x : it->second.second.items()) { if (out.size() >= limit) break; out.push(x); }
            return out;
        }
    }
    Json list;
    std::int64_t since = 0;
    {
        std::lock_guard<std::mutex> l(playtime_mu_);
        list = playtime_->sessions("", 3000);
        since = playtime_->sessions_since();
    }
    std::map<std::string, std::string> names, games;
    for (const auto& a : accounts::list()) names[a.user_id] = a.name;
    {
        MuGuard l(mu_, __FILE__, __LINE__);
        for (const auto& it : items_) if (!it.title_id.empty() && !it.title.empty()) games.emplace(it.title_id, it.title);
    }
    auto game_name = [&](const std::string& tid) { const auto g = games.find(tid); return g != games.end() ? g->second : std::string(); };
    // Trophées gagnés (ceux que la lecture connaît) : par nom de joueur, avec l'heure et le grade.
    struct Won { std::int64_t at; std::string grade, set_title; };
    std::map<std::string, std::vector<Won>> won;
    Json t = center_feature("trophies") ? trophies_known() : Json();  // 3.2.62 : déjà lus : sans relire
    if (t.is_null()) t = trophies();
    std::map<std::string, std::string> set_titles;
    for (const auto& x : t["sets"].items()) set_titles[x["id"].as_string()] = x["title"].as_string();
    for (const auto& p : t["players"].items())
        for (const auto& r : p["recent"].items()) won[p["name"].as_string()].push_back({r["at"].as_int(0), r["grade"].as_string(), set_titles[r["set"].as_string()]});
    std::vector<Json> ev;
    auto add = [&](std::int64_t at, const char* kind, const std::string& user, const std::string& tid, std::int64_t value) {
        Json e = Json::object();
        e.set("at", at); e.set("kind", std::string(kind)); e.set("user", user);
        const auto n = names.find(user);
        e.set("name", n != names.end() ? n->second : std::string());
        e.set("title_id", tid); e.set("game", game_name(tid)); e.set("value", value);
        ev.push_back(std::move(e));
    };
    // Les sessions du plus ancien au plus récent : cumul par joueur et par jeu.
    std::vector<Json> ss;
    for (const auto& s : list.items()) if (!s["open"].as_bool()) ss.push_back(s);
    std::sort(ss.begin(), ss.end(), [](const Json& a, const Json& b) { return a["start"].as_int(0) < b["start"].as_int(0); });
    std::map<std::string, std::int64_t> total;  // joueur|jeu → secondes
    for (const auto& s : ss) {
        const std::string user = s["user"].as_string(), tid = s["title"].as_string(), k = user + "|" + tid;
        const std::int64_t a = s["start"].as_int(0), b = s["end"].as_int(0), before = total[k];
        if (!before && a > since + 86400) add(a, "new_game", user, tid, 0);  // le premier jour du suivi ne compte pas : tout y serait « nouveau »
        total[k] = before + (b - a);
        for (const std::int64_t h : {10, 50, 100})
            if (before < h * 3600 && total[k] >= h * 3600) add(b, "hours", user, tid, h);
        if (b - a >= 600) {  // le bilan d'une partie : sa durée, et les trophées gagnés pendant
            std::int64_t n = 0;
            const auto nm = names.find(user);
            if (nm != names.end()) for (const auto& w : won[nm->second]) n += w.at >= a && w.at <= b ? 1 : 0;
            add(b, "session", user, tid, (b - a + 30) / 60);
            ev.back().set("trophies", n);
        }
    }
    for (const auto& [who, list_w] : won)
        for (const auto& w : list_w)
            if (w.grade == "P") {
                Json e = Json::object();
                e.set("at", w.at); e.set("kind", std::string("platinum")); e.set("name", who); e.set("game", w.set_title); e.set("value", 0);
                ev.push_back(std::move(e));
            }
    std::sort(ev.begin(), ev.end(), [](const Json& a, const Json& b) { return a["at"].as_int(0) > b["at"].as_int(0); });
    Json all = Json::array();
    for (std::size_t i = 0; i < ev.size() && i < 200; ++i) all.push(ev[i]);
    {
        std::lock_guard<std::mutex> l(recap_mu_);
        recap_cache_["moments"] = {now, all};
    }
    Json out = Json::array();
    for (const auto& x : all.items()) { if (out.size() >= limit) break; out.push(x); }
    return out;
}

// 0.6.12 (vision 24/11, « bilan de fin de session ») : la dernière session de jeu finie, ici. Le jeu, le joueur, la durée, le
// temps total sur ce jeu, et les trophées gagnés pendant (la dernière lecture des trophées, jamais relue pour ça). Lecture
// seule, rien de lourd : les sessions et les trophées sont déjà en mémoire.
Json Engine::session_recap() {
    Json out = Json::object();
    const Json all = playtime_sessions("", 20);
    const Json* last = nullptr;
    for (const auto& s : all["sessions"].items())
        if (!s["open"].as_bool() && !s["app"].as_bool() && s["end"].as_int(0) > s["start"].as_int(0)) { last = &s; break; }
    if (!last) { out.set("none", true); return out; }
    const Json& s = *last;
    const std::string tid = s["title"].as_string(), account = s["account"].as_string();
    const std::int64_t start = s["start"].as_int(0), end = s["end"].as_int(0);
    out.set("title_id", tid);
    out.set("game", s["name"].as_string().empty() ? tid : s["name"].as_string());
    out.set("account", account);
    out.set("start", start);
    out.set("end", end);
    out.set("minutes", (end - start + 30) / 60);
    {
        std::lock_guard<std::mutex> l(playtime_mu_);
        out.set("total_minutes", (playtime_->seconds(tid) + 30) / 60);
    }
    Json won = Json::array();
    std::int64_t n = 0;
    bool platinum = false;
    const Json t = center_feature_now("trophies") ? trophies_known() : Json();
    for (const auto& p : t["players"].items()) {
        if (!account.empty() && !p["name"].as_string().empty() && p["name"].as_string() != account) continue;
        for (const auto& r : p["recent"].items()) {
            const std::int64_t at = r["at"].as_int(0);
            if (at < start - 60 || at > end + 300) continue;  // gagné pendant la session (la console note l'heure à la minute près)
            ++n;
            platinum = platinum || r["grade"].as_string() == "P";
            if (won.size() < 5) { Json x = Json::object(); x.set("name", r["name"]); x.set("grade", r["grade"]); won.push(x); }
        }
    }
    out.set("trophies", won);
    out.set("trophies_count", n);
    if (platinum) out.set("platinum", true);
    return out;
}

}  // namespace pbc

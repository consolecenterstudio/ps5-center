// C18 : la Soirée jeu (PS5 Center). Un jeu, des PS5 ; préparer (installé ? mise à jour dans la bibliothèque ? place libre ?
// occupée ?), lancer partout en un geste (le lancement qui existe, PS5 par PS5, avec ses garde-fous), puis le récap (temps
// joué par PS5 et par joueur, d'après les parties relevées par chaque PS5). Seul fichier écrit : <état>/night.json.
// Rien au démarrage ni dans la boucle du moteur : tout se fait à la demande (page ouverte, geste), lectures bornées.
// Le réveil d'une PS5 en repos n'est pas codé : essai encadré d'abord, avec l'accord du propriétaire.
#include "engine.hpp"

#include <algorithm>
#include <ctime>
#include <map>
#include <thread>

#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "core/ours.hpp"
#include "images/images.hpp"
#include "link/link.hpp"
#include "tasks/tasks.hpp"

namespace pbc {

namespace {
Gate night_gate{"night-file"}, night_read_gate{"night-read"};
constexpr std::size_t kPast = 5;

bool tid_ok(const std::string& t) {
    if (t.size() != 9) return false;
    for (std::size_t i = 0; i < 9; ++i) if (i < 4 ? !(t[i] >= 'A' && t[i] <= 'Z') : !(t[i] >= '0' && t[i] <= '9')) return false;
    return true;
}
// « 01.004.000 », « 1.04 » : les nombres, pour comparer deux versions.
std::vector<int> ver_parts(const std::string& v) {
    std::vector<int> out;
    int n = -1;
    for (char c : v) {
        if (c >= '0' && c <= '9') n = (n < 0 ? 0 : n) * 10 + (c - '0');
        else if (n >= 0) { out.push_back(n); n = -1; }
    }
    if (n >= 0) out.push_back(n);
    while (!out.empty() && out.back() == 0) out.pop_back();
    return out;
}
// Secondes d'une partie comprises entre `from` et `to`.
std::int64_t overlap(const Json& s, std::int64_t from, std::int64_t to) {
    const std::int64_t a = std::max(s["start"].as_int(0), from), b = std::min(s["end"].as_int(0), to);
    return b > a ? b - a : 0;
}
}  // namespace

// Cette PS5 pour ce jeu : installé (taille, version), mise à jour plus récente dans la bibliothèque, place libre, occupée.
Json Engine::night_ready(const std::string& tid) {
    Json j = Json::object();
    if (!tid_ok(tid)) { j.set("error", "jeu inconnu"); return j; }
    bool installed = false;
    std::int64_t size = 0;
    std::string name;
    {
        MuGuard l(mu_, __FILE__, __LINE__);
        for (const auto& it : items_) {
            if (it.title_id != tid || it.key.rfind("save:", 0) == 0 || (it.kind != Kind::game_ps5 && it.kind != Kind::game_ps4)) continue;
            installed = true;
            if (name.empty()) name = it.title;
            for (const auto& c : it.components) if (c.part != Part::save) size += static_cast<std::int64_t>(c.bytes);  // sans les parties
        }
    }
    j.set("installed", installed);
    j.set("size", size);
    if (!name.empty()) j.set("game", name);
    // Version installée (param.json, lu dans un fil borné) et mise à jour la plus récente de la bibliothèque de jeux.
    auto ver = std::make_shared<std::string>();
    if (installed) (void)run_bounded(night_read_gate, 2000, [ver, tid] {
        std::string t;
        Json p;
        if (fs::read(fs::host("/user/app/" + tid + "/sce_sys/param.json"), t, 1u << 20) && Json::parse(t, p)) *ver = p["contentVersion"].as_string();
    });
    if (!ver->empty()) j.set("version", *ver);
    std::string newest;
    const Json lib = gamelib_games();
    for (const auto& g : lib["games"].items()) {
        if (g["title_id"].as_string() != tid) continue;
        for (const auto& u : g["updates"].items()) {
            const std::string v = u["version"].as_string();
            if (!v.empty() && (newest.empty() || ver_parts(v) > ver_parts(newest))) newest = v;
        }
    }
    if (!newest.empty()) {
        j.set("lib_update", newest);
        j.set("update_newer", !ver->empty() && ver_parts(newest) > ver_parts(*ver));  // version inconnue : rien d'affirmé
    }
    std::int64_t free = -1;
    const Json disks = storage_json();
    for (const auto& d : disks.items()) if (d["kind"].as_string() == "internal") { free = d["free"].as_int(-1); break; }
    j.set("free", free);
    const std::string run = images::running_title_soon();
    j.set("running", run == "?" || pbc::is_ours(run) ? std::string() : run);  // PS5 Center ouvert à la télé : pas « un jeu »
    // 29/11 : seule une tâche qui touche CE jeu retient le lancement (comme launch_app) ; ce qu'elle fait est dit.
    std::string busy, what;
    const bool b = game_busy(tid, busy, what);
    j.set("copying", b);
    if (b) j.set("busy_what", what);
    j.set("launch_on", center_feature_now("launch"));  // affichage seulement ; launch_app revérifie
    return j;
}

// L'hôte : cette PS5 puis chaque PS5 jumelée (lecture bornée chez elle) ; la taille la plus grande vue sert aux PS5 sans le jeu.
Json Engine::night_prepare(const std::string& tid) {
    Json out = Json::object();
    Json list = Json::array();
    Json here = night_ready(tid);
    here.set("instance", "");
    here.set("name", console_name());
    here.set("online", true);
    list.push(here);
    if (link()) {
        std::vector<Json> mine;
        const Json peers = link()->peers();
        for (const auto& p : peers.items()) if (p["paired"].as_bool()) mine.push_back(p);
        // Une lecture par PS5, en même temps : chacune bornée à 8 s par la liaison (jamais 8 s × le nombre de PS5).
        std::vector<Json> got(mine.size(), Json::object());
        std::vector<std::thread> th;
        for (std::size_t i = 0; i < mine.size(); ++i) {
            if (!mine[i]["online"].as_bool()) continue;
            th.emplace_back([this, &mine, &got, i, tid] {
                std::string err;
                Json g;
                if (link()->call(mine[i]["instance"].as_string(), "GET", "/api/v2/night/ready?title_id=" + tid, Json::object(), g, err, 8) && g.is_object()) { got[i] = g; return; }
                if (err.empty() || err.find("404") != std::string::npos) err = "PS5 Center à mettre à jour là-bas";
                got[i].set("error", err);
            });
        }
        for (auto& t : th) t.join();
        for (std::size_t i = 0; i < mine.size(); ++i) {
            Json r = got[i];
            r.set("instance", mine[i]["instance"]);
            r.set("name", mine[i]["name"]);
            r.set("online", mine[i]["online"].as_bool());
            list.push(r);
        }
    }
    std::int64_t size = 0;
    std::string name;
    for (const auto& c : list.items()) {
        size = std::max(size, c["size"].as_int(0));
        if (name.empty() && c["installed"].as_bool()) name = c["game"].as_string();
    }
    out.set("title_id", tid);
    out.set("size", size);
    out.set("game", name);
    out.set("consoles", list);
    return out;
}

bool Engine::night_start(const Json& b, Json& out, std::string& error) {
    const std::string tid = b["title_id"].as_string();
    if (!tid_ok(tid)) { error = "jeu inconnu"; return false; }
    if (!b["consoles"].is_array() || b["consoles"].size() == 0 || b["consoles"].size() > 16) { error = "choisissez au moins une PS5"; return false; }
    if (!small_ready(night_s_, night_gate, 3000)) { error = "le disque n'a pas répondu"; return false; }
    {
        std::lock_guard<std::mutex> l(night_s_->mu);
        if (night_s_->data["active"].is_object()) { error = "une soirée est déjà en cours : terminez-la d'abord"; return false; }
    }
    std::map<std::string, std::string> names;
    const Json peers = link() ? link()->peers() : Json::array();
    for (const auto& p : peers.items()) if (p["paired"].as_bool()) names[p["instance"].as_string()] = p["name"].as_string();
    Json res = Json::array();
    int ok_n = 0;
    for (const auto& c : b["consoles"].items()) {
        const std::string inst = c.as_string();
        Json r = Json::object();
        r.set("instance", inst);
        std::string err;
        bool ok = false;
        if (inst.empty()) {
            r.set("name", console_name());
            ok = launch_app(tid, err);
        } else if (names.count(inst)) {
            r.set("name", names[inst]);
            Json body = Json::object(), got;
            body.set("title_id", tid);
            if (b["cut_play"].as_bool(false)) body.set("cut_play", true);
            ok = link() && link()->call(inst, "POST", "/api/v2/launch-app", body, got, err, 12);
            if (!ok && err.empty()) err = "autre PS5 injoignable";
        } else err = "PS5 inconnue";
        r.set("ok", ok);
        if (!ok) r.set("error", err);
        ok_n += ok ? 1 : 0;
        res.push(r);
    }
    out = Json::object();
    out.set("consoles", res);
    if (!ok_n) {
        if (res.size() == 1) error = res[std::size_t{0}]["error"].as_string();
        else error = "aucune PS5 n'a lancé le jeu";
        return false;
    }
    Json n = Json::object();
    n.set("at", static_cast<std::int64_t>(std::time(nullptr)));
    n.set("title_id", tid);
    n.set("name", b["name"].as_string().substr(0, 120));
    Json launched = Json::array();
    for (const auto& r : res.items()) if (r["ok"].as_bool()) launched.push(r);
    n.set("consoles", launched);
    std::lock_guard<std::mutex> l(night_s_->mu);
    night_s_->data.set("active", n);
    (void)writer_->put(night_s_->path, night_s_->data.dump());
    out.set("active", n);
    return true;
}

// Le récap d'une soirée : chaque PS5 lancée donne ses parties de ce jeu (lecture bornée), comptées entre le lancement et `to`.
Json Engine::night_recap(const Json& n, std::int64_t to) {
    const std::string tid = n["title_id"].as_string();
    const std::int64_t at = n["at"].as_int(0);
    Json per_console = Json::array();
    std::map<std::string, std::int64_t> per_player;
    std::int64_t total = 0;
    for (const auto& c : n["consoles"].items()) {
        const std::string inst = c["instance"].as_string();
        Json s;
        std::string err;
        bool read = true;
        if (inst.empty()) s = playtime_sessions(tid, 50);
        else read = link() && link()->call(inst, "GET", "/api/v2/playtime/sessions?title=" + tid + "&limit=50", Json::object(), s, err, 8);
        std::int64_t secs = 0;
        for (const auto& x : s["sessions"].items()) {
            const std::int64_t o = overlap(x, at, to);
            if (!o) continue;
            secs += o;
            const std::string who = x["account"].as_string().empty() ? x["user"].as_string() : x["account"].as_string();
            per_player[who] += o;
        }
        total += secs;
        Json y = Json::object();
        y.set("instance", inst); y.set("name", c["name"]); y.set("seconds", secs);
        if (!read) y.set("unread", true);
        per_console.push(y);
    }
    Json players = Json::array();
    std::vector<std::pair<std::string, std::int64_t>> v(per_player.begin(), per_player.end());
    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    for (const auto& [who, secs] : v) { Json p = Json::object(); p.set("name", who); p.set("seconds", secs); players.push(p); }
    Json r = n;
    r.set("to", to);
    r.set("seconds", total);
    r.set("per_console", per_console);
    r.set("per_player", players);
    return r;
}

Json Engine::night(bool recap) {
    Json out = Json::object();
    if (!small_ready(night_s_, night_gate, 3000)) return Json();
    Json active, past;
    {
        std::lock_guard<std::mutex> l(night_s_->mu);
        active = night_s_->data["active"];
        past = night_s_->data["past"].is_array() ? night_s_->data["past"] : Json::array();
    }
    if (active.is_object() && recap) active = night_recap(active, static_cast<std::int64_t>(std::time(nullptr)));
    out.set("active", active.is_object() ? active : Json());
    out.set("past", past);
    return out;
}

bool Engine::night_end(Json& out, std::string& error) {
    if (!small_ready(night_s_, night_gate, 3000)) { error = "le disque n'a pas répondu"; return false; }
    Json active;
    { std::lock_guard<std::mutex> l(night_s_->mu); active = night_s_->data["active"]; }
    if (!active.is_object()) { error = "aucune soirée en cours"; return false; }
    out = night_recap(active, static_cast<std::int64_t>(std::time(nullptr)));
    std::lock_guard<std::mutex> l(night_s_->mu);
    Json past = Json::array();
    past.push(out);
    for (const auto& x : night_s_->data["past"].items()) if (past.size() < kPast) past.push(x);
    night_s_->data.set("past", past);
    night_s_->data.set("active", Json());
    (void)writer_->put(night_s_->path, night_s_->data.dump());
    return true;
}

}  // namespace pbc

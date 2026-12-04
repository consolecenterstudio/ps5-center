// SPDX-License-Identifier: AGPL-3.0-or-later
#include "center_model.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <map>
#include <set>

#include "core/ours.hpp"
#include "i18n.hpp"

namespace center {

using pbc::Json;
using clock_t_ = std::chrono::steady_clock;

// 1/12 (lenteur vue par le propriétaire) : les demandes de l'écran ne passent plus derrière le relevé périodique (consoles,
// liaison…) dans le même fil. Les écritures gardent leur ordre (un fil) ; les lectures en ont trois : la lecture d'une PS5
// lente (par la liaison) n'en bloque pas une autre, et l'écran se complète au fil des réponses.
void Model::start() {
    quit_ = false;
    thread_ = std::thread([this] { loop(); });
    workers_.emplace_back([this] { work(true); });
    for (int i = 0; i < 3; ++i) workers_.emplace_back([this] { work(false); });
}

void Model::stop() {
    quit_ = true;
    cv_.notify_all();
    cmd_cv_.notify_all();
    if (thread_.joinable()) thread_.join();
    for (auto& w : workers_) if (w.joinable()) w.join();
    workers_.clear();
}

void Model::request(std::string method, std::string path, std::string body, std::function<void(const std::string&, const Json&)> done) {
    { std::lock_guard<std::mutex> l(mu_); (method == "GET" ? reads_ : cmds_).push_back({method, std::move(path), std::move(body), nullptr, std::move(done)}); }
    cmd_cv_.notify_all();
}

void Model::command(std::string method, std::string path, std::string body, std::function<void(const std::string&)> done) {
    { std::lock_guard<std::mutex> l(mu_); (method == "GET" ? reads_ : cmds_).push_back({method, std::move(path), std::move(body), std::move(done), nullptr}); }
    cmd_cv_.notify_all();
}

namespace center_detail {
// Message du moteur, traduit : « error_key » (texte fixe à %s / %d, msgf du moteur) rempli avec « error_args » (chacun
// traduit s'il est lui-même un message) ; sans error_key, « error » (texte fixe ou ancien moteur), traduit s'il l'est.
std::string engine_error(const Json& j, const char* field) {
    std::string key = j[std::string(field) + "_key"].as_string();
    const std::string plain = j[field].as_string();
    Json raw_args = Json::array();
    if (key.empty() && plain.find('\x1f') != std::string::npos) {  // msgf brut (une réponse qui ne passe pas par error()) : « texte \x1f clé \x1e param… »
        std::string rest = plain.substr(plain.find('\x1f') + 1);
        std::size_t p = rest.find('\x1e');
        key = rest.substr(0, p);
        while (p != std::string::npos) { const std::size_t q = rest.find('\x1e', p + 1); raw_args.push(rest.substr(p + 1, q == std::string::npos ? std::string::npos : q - p - 1)); p = q; }
    }
    if (key.empty()) return plain.empty() ? plain : std::string(app::tr(plain.c_str()));
    const std::string t = app::tr(key.c_str());
    const Json& args = raw_args.size() ? raw_args : j[std::string(field) + "_args"];
    std::string out;
    std::size_t a = 0;
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (t[i] == '%' && i + 1 < t.size() && (t[i + 1] == 's' || t[i + 1] == 'd')) {
            const Json& v = args[a++];
            out += v.is_string() ? std::string(app::tr(v.as_string().c_str())) : v.is_number() ? std::to_string(v.as_int()) : std::string();
            ++i;
        } else if (t[i] == '%' && i + 1 < t.size() && t[i + 1] == '%') { out += '%'; ++i; }
        else out += t[i];
    }
    return out;
}
}  // namespace center_detail
using center_detail::engine_error;

bool Model::get(const std::string& path, Json& out, int timeout_ms) {
    std::string body;
    if (http(ep_, "GET", path, "", body, timeout_ms) != 200) return false;
    return Json::parse(body, out);
}

void Model::publish(const Snapshot& s) {
    auto p = std::make_shared<Snapshot>(s);
    { std::lock_guard<std::mutex> l(mu_); snap_ = std::move(p); }
    ++serial_;
}

namespace {
// Applis de la suite installées (/status « suite », moteur récent) : PS5 Center, et sa version.
void suite(const Json& st, Console& c) {
    c.full_at = st["full_at"].as_int(0);  // aussi dans la réponse « busy » : la carte ne disparaît pas si le moteur est occupé
    const Json& su = st["suite"];
    if (!su.is_object()) return;
    c.rules_refused = static_cast<int>(st["rules_refused"].as_int(0));
    c.started = st["started_at"].as_int(0);
    c.suite_known = true;
    c.pc_version = su[pbc::kPs5CenterTid].as_string();
    c.bc_app = su[pbc::kBackupCenterTid].as_string();
}
// Stockage interne d'une liste d'endroits (/places).
void internal_space(const Json& places, Console& c) {
    for (const auto& p : places.items())
        if (p["type"].as_string() == "internal") { c.free = static_cast<std::uint64_t>(p["free"].as_number()); c.total = static_cast<std::uint64_t>(p["total"].as_number()); return; }
}
// Tous les disques d'une PS5 (/storage) : interne, USB, stockage étendu, M.2.
void storage_of(const Json& st, Console& c) {
    c.disks.clear();
    for (const auto& d : st.items())
        c.disks.push_back({d["kind"].as_string(), d["label"].as_string(), static_cast<std::uint64_t>(d["free"].as_number()), static_cast<std::uint64_t>(d["total"].as_number())});
}
void foreground_unknown(Console& c) { c.fg_known = false; c.fg_tid.clear(); c.fg_title.clear(); c.fg_game = false; }
void foreground(const Json& fg, Console& c) {
    c.fg_known = true;
    c.fg_at = static_cast<std::int64_t>(std::time(nullptr));
    c.fg_tid = fg["open"].as_bool() ? fg["title_id"].as_string() : std::string();
    c.fg_title = c.fg_tid.empty() ? std::string() : fg["title"].as_string();
    c.fg_game = !c.fg_tid.empty() && fg["game"].as_bool();
}
}  // namespace

// 0.3 « Maison » : le joueur et le début de la partie, d'après la session ouverte du jeu au premier plan (un seul appel,
// seulement quand un jeu est ouvert). Pas de jeu : gardés tels quels (la carte d'une console éteinte dit sa dernière partie).
template <class Get> void player_of(Console& c, Get get) {
    if (!c.fg_game || c.fg_tid.empty() || c.fg_tid.size() > 16) return;
    Json ss;
    if (!get("title=" + c.fg_tid + "&limit=1", ss)) return;
    c.player.clear();
    c.play_since = 0;
    for (const auto& x : ss["sessions"].items())
        if (x["open"].as_bool()) { c.player = x["account"].as_string(); c.play_since = x["start"].as_int(); break; }
}

// 0.3 « Maison » : la santé de chaque PS5 allumée (/health : capteurs, déjà bornés à 2 s par le moteur ; /status : mémoire).
// 2/12 (performance) : ce que l'écran montre d'une console. Les relectures à intervalle fixe ne publient (donc ne font
// redessiner) que si cela a changé. Laissés de côté : l'heure de la dernière lecture (fg_at) sauf pendant une partie
// (« en jeu » n'est montré que si elle est fraîche : playing_now), la vue d'une console en ligne (last_seen, affichée
// seulement quand elle est éteinte), le temps de réponse brut quand le niveau de liaison est connu (la médiane est
// affichée) et les mesures gardées pour ce niveau.
namespace {
Console shown_of(Console c) {
    if (!(c.online && c.fg_game)) c.fg_at = 0;
    if (c.online) c.last_seen = 0;
    if (c.link.level >= 0) c.rtt_ms = -1;
    LinkQuality q;
    q.level = c.link.level; q.median = c.link.median; q.lo = c.link.lo; q.hi = c.link.hi;
    c.link = q;
    return c;
}
bool same_shown(const std::vector<Console>& a, const std::vector<Console>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) if (!(shown_of(a[i]) == shown_of(b[i]))) return false;
    return true;
}
}  // namespace

void Model::load_vitals(Snapshot& s) {
    for (auto& c : s.consoles) {
        if (!c.online) continue;
        Json h, st;
        const std::string q = "/api/v2/link/peer?instance=" + c.id + "&what=";
        const bool okh = c.here ? get("/api/v2/health", h, 3000) : get(q + "health", h, 4000);
        if (okh) {
            c.sensors = h["sensors"].as_bool();
            c.cpu_temp = static_cast<int>(h["cpu_temp"].as_int(0));
            c.soc_temp = static_cast<int>(h["soc_temp"].as_int(0));
            c.mhz = static_cast<int>(h["cpu_mhz"].as_int(0));
            c.vitals = true;
        }
        // 2/12 : la mémoire libre bouge sans cesse ; gardée telle quelle à moins de 64 Mo près (pas de redessin pour rien).
        auto mem = [&c](std::int64_t v) { if ((v < 0) != (c.mem_free_mb < 0) || std::abs(v - c.mem_free_mb) >= 64) c.mem_free_mb = v; };
        if (c.here) mem(s.free_memory_mb);
        else if (c.sensors && get(q + "status", st, 4000)) mem(st["memory"]["flexible_free_mb"].as_int(-1));
    }
}

void Model::load_consoles(Snapshot& s, bool full, const Json& st) {
    // Ce qu'on savait déjà (espace, système, versions) est gardé entre deux relevés complets.
    std::map<std::string, Console> before;
    for (const auto& c : s.consoles) before[c.here ? std::string() : c.id] = c;
    if (!s.consoles_loaded) full = true;
    std::vector<Console> list;
    Console me = before.count("") ? before[""] : Console();
    me.here = true;
    me.online = s.connected;
    me.paired = true;
    me.bc_version = s.version;
    Json places, fg;
    if (st.is_object()) { me.firmware = st["firmware"].as_string(); me.name = st["name"].as_string(); me.key = st["link_id"].as_string(); suite(st, me); }  // /status déjà lu par la boucle
    if (full && get("/api/v2/places", places)) { internal_space(places, me); me.details = true; }
    if (Json sto; full && get("/api/v2/storage", sto) && sto.is_array()) storage_of(sto, me);
    if (get("/api/v2/app/foreground", fg)) foreground(fg, me); else foreground_unknown(me);
    player_of(me, [&](const std::string& q, Json& o) { return get("/api/v2/playtime/sessions?" + q, o, 3000); });
    list.push_back(me);
    Json peers;
    if (get("/api/v2/link/peers", peers)) {
        for (const auto& p : peers.items()) {
            if (!p["paired"].as_bool()) continue;  // seulement les PS5 jumelées (les autres ne répondent pas à nos questions)
            if (p["scope"].as_string() == "friend") continue;  // la PS5 d'un ami chez qui je suis invité n'est pas une de mes consoles (Amis)
            const std::string pid = p["instance"].as_string();
            Console c = before.count(pid) ? before[pid] : Console();
            c.id = pid;
            c.key = pid;
            c.name = p["name"].as_string();
            c.online = p["online"].as_bool();
            c.paired = true;
            c.remote = p["remote"].as_bool();
            c.rtt_ms = static_cast<int>(p["rtt_ms"].as_int(-1));
            if (c.online) c.link.add(c.rtt_ms); else c.link = LinkQuality();  // C29c : une lecture de plus
            c.last_seen = p["last_seen"].as_int();
            if (c.bc_version.empty()) c.bc_version = p["installed"].as_string().empty() ? p["version"].as_string() : p["installed"].as_string();
            if (c.online) {  // lectures relayées, délai court : ce qui tourne à chaque relevé ; le reste une fois par minute
                const std::string q = "/api/v2/link/peer?instance=" + c.id + "&what=";
                Json pst, ppl, pfg;
                if (full && get(q + "status", pst, 6000)) { c.firmware = pst["firmware"].as_string(); if (!pst["version"].as_string().empty()) c.bc_version = pst["version"].as_string(); suite(pst, c); }
                if (full && get(q + "places", ppl, 6000)) { internal_space(ppl, c); c.details = true; }
                if (Json sto; full && get(q + "storage", sto, 6000) && sto.is_array()) storage_of(sto, c);
                if (get(q + "foreground", pfg, 6000)) foreground(pfg, c); else foreground_unknown(c);
                player_of(c, [&](const std::string& qq, Json& o) { return get(q + "sessions&" + qq, o, 4000); });
            }
            list.push_back(std::move(c));
        }
    }
    s.consoles = std::move(list);
    s.consoles_loaded = true;
}

void Model::load_procs(Snapshot& s) {
    std::string id;
    { std::lock_guard<std::mutex> l(mu_); id = procs_id_; }
    Json t;
    if (!(id.empty() ? get("/api/v2/tools", t) : get("/api/v2/link/peer?instance=" + id + "&what=tools", t, 6000))) { s.procs.clear(); s.procs_of = id; s.procs_loaded = true; s.procs_failed = true; return; }
    s.procs_failed = false;
    std::vector<Proc> out;
    for (const auto& p : t["processes"].items()) {
        Proc x;
        x.pid = static_cast<int>(p["pid"].as_int());
        x.name = p["name"].as_string();
        x.memory_mb = static_cast<int>(p["memory_mb"].as_int());
        x.self = p["self"].as_bool();
        x.prot = p["protected"].as_bool();
        out.push_back(std::move(x));
    }
    std::vector<Payload> pl;
    for (const auto& p : t["payloads"].items()) {
        Payload x;
        x.key = p["key"].as_string(); x.name = p["name"].as_string(); x.file = p["file"].as_string(); x.proc = p["proc"].as_string();
        x.origin = p["origin"].as_string(); x.version = p["version"].as_string(); x.sha256 = p["sha256"].as_string();
        for (const auto& v : p["versions"].items()) x.versions.push_back({v["sha256"].as_string(), v["version"].as_string()});
        x.pid = static_cast<int>(p["pid"].as_int()); x.autoload = p["autoload"].as_bool(); x.prot = p["protected"].as_bool();
        pl.push_back(std::move(x));
    }
    s.payloads = std::move(pl);
    s.procs = std::move(out);
    s.procs_of = id;
    s.procs_loaded = true;
}

void Model::load_games(Snapshot& s) {
    if (!s.consoles_loaded) load_consoles(s, true, Json());
    std::map<std::string, Game> by;
    s.games_missing.clear();
    s.has_title.clear();
    for (int i = 0; i < static_cast<int>(s.consoles.size()); ++i) {
        const Console& c = s.consoles[static_cast<std::size_t>(i)];
        if (!c.online) continue;
        Json items;
        const bool ok = c.here ? get("/api/v2/items", items, 8000) : get("/api/v2/link/peer?instance=" + c.id + "&what=items", items, 10000);
        if (!ok) { s.games_missing.push_back(c.name); continue; }
        for (const auto& it : items.items()) {
            if (!it["title_id"].as_string().empty() && it["key"].as_string().rfind("save:", 0) != 0) s.has_title.insert(std::to_string(i) + "|" + it["title_id"].as_string());  // jeux et applis
            const bool app = it["kind"].as_string() == "app";  // lot 81 : les applis aussi (vue « Applications »)
            if (!app && it["kind"].as_string().rfind("game", 0) != 0) continue;
            const std::string tid = it["title_id"].as_string(), key = (app ? "app:" : "") + (tid.empty() ? it["title"].as_string() : tid);
            if (key.empty()) continue;
            std::uint64_t bytes = 0, save = 0;
            for (const auto& cp : it["components"].items()) (cp["part"].as_string() != "save" ? bytes : save) += static_cast<std::uint64_t>(cp["bytes"].as_number());
            Game& g = by[key];
            if (g.title.empty()) { g.title = it["title"].as_string(); g.tid = tid; g.app = app; }
            bool seen = false;
            const std::string store = it["storage"].as_string();
            for (auto& w : g.where) if (w.console == i) { w.bytes = std::max(w.bytes, bytes); w.save = std::max(w.save, save); if (save && w.item.empty()) w.item = it["key"].as_string(); if (w.store.empty() && bytes) w.store = store; seen = true; }
            if (!seen) g.where.push_back({i, bytes, c.here ? it["key"].as_string() : std::string(), save, std::string(), -1, it["key"].as_string(), bytes ? store : std::string()});
        }
        // Version et DLC de chaque jeu sur cette PS5 (/dlc/list) : lus avec les jeux, jamais en boucle. Plus ancienne : rien.
        Json dl;
        if (!(c.here ? get("/api/v2/dlc/list", dl, 8000) : get("/api/v2/link/peer?instance=" + c.id + "&what=dlc", dl, 10000)) || !dl.is_object()) continue;
        std::map<std::string, int> count;
        for (const auto& x : dl["games"].items()) for (const auto& p : x["parts"].items()) if (p["part"].as_string() == "dlc") ++count[x["title_id"].as_string()];
        for (auto& [k, g] : by)
            for (auto& w : g.where)
                if (w.console == i) { w.ver = dl["versions"][g.tid].as_string(); const auto n = count.find(g.tid); w.dlc = n == count.end() ? 0 : n->second; }
    }
    // Lot 81 : temps de jeu (additionné, un appel par PS5 allumée) et dernière copie de partie (vue d'ici). Lus avec les
    // jeux, donc à l'ouverture de l'onglet ou sur demande, jamais en boucle.
    for (const auto& c : s.consoles) {
        if (!c.online) continue;
        Json pt;
        if (!(c.here ? get("/api/v2/playtime", pt, 6000) : get("/api/v2/link/peer?instance=" + c.id + "&what=playtime", pt, 6000)) || !pt.is_object()) continue;
        for (const auto& [tid, v] : pt.members()) if (const auto g = by.find(tid); g != by.end()) g->second.played += v.as_int();
    }
    // Bloc 4 : la dernière copie de chaque jeu, toutes PS5 réunies (date, endroit). Lue dans la vue des parties de chaque
    // PS5 allumée (index déjà gardés par son moteur : le NAS n'est pas parcouru), avec les jeux, jamais en boucle.
    std::set<std::string> here_places;  // les endroits vus d'ici (un NAS commun) : sans le nom de la PS5
    for (int pass = 0; pass < 2; ++pass)
        for (const auto& c : s.consoles) {
            if (!c.online || c.here != (pass == 0)) continue;
            Json ov;
            if (!(c.here ? get("/api/v2/saves/overview", ov, 8000) : get("/api/v2/link/peer?instance=" + c.id + "&what=overview", ov, 10000)) || !ov.is_object()) continue;
            for (const auto& x : ov["entries"].items()) {
                const auto g = by.find(x["title_id"].as_string());
                if (g != by.end() && x.has("to_save")) g->second.to_save = std::max(g->second.to_save, x["to_save"].as_bool() ? 1 : 0);  // 3.2.64
                for (const auto& b : x["backups"].items()) {
                    const std::string place = b["place"].as_string();
                    if (c.here) here_places.insert(place);
                    if (g == by.end() || b["created_unix"].as_int() <= g->second.saved) continue;
                    g->second.saved = b["created_unix"].as_int();
                    const std::string label = b["place_label"].as_string().empty() ? place : b["place_label"].as_string();
                    g->second.saved_at = c.here || here_places.count(place) ? label : label + " (" + c.name + ")";
                }
            }
        }
    Json places;  // les disques des PS5 jumelées, vus d'ici (pour « Mettre aussi sur… »)
    s.peer_places.clear();
    if (get("/api/v2/places", places))
        for (const auto& p : places.items())
            if (p["type"].as_string() == "peer") {
                const std::string id = p["id"].as_string();
                const auto a = id.find(':'), b = id.find(':', a == std::string::npos ? 0 : a + 1);
                Snapshot::PeerPlace x{id, a == std::string::npos ? std::string() : id.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1),
                                      p["label"].as_string(), static_cast<std::uint64_t>(p["free"].as_number())};
                s.peer_places.push_back(std::move(x));
            }
    std::vector<Game> out, apps;
    out.reserve(by.size());
    for (auto& [k, g] : by) (g.app ? apps : out).push_back(std::move(g));
    std::sort(out.begin(), out.end(), [](const Game& a, const Game& b) { return a.title < b.title; });
    std::sort(apps.begin(), apps.end(), [](const Game& a, const Game& b) { return a.title < b.title; });
    s.games = std::move(out);
    s.apps = std::move(apps);
    s.games_loaded = true;
}

void Model::load_library(Snapshot& s, const std::string& id) {
    s.lib_of = id;
    s.lib.clear();
    s.lib_error.clear();
    Json j;
    if (!get("/api/v2/link/peer-library?instance=" + id + "&fresh=1", j, 20000)) { s.lib_error = app::tr("lecture impossible"); s.lib_loaded = true; return; }
    if (!j["error"].as_string().empty()) s.lib_error = engine_error(j, "error");
    else if (!j["read_error"].as_string().empty()) s.lib_error = j["read_error"].as_string();
    for (const auto& it : j["items"].items()) {
        if (pbc::is_ours(it["title_id"].as_string())) continue;  // nos applis ne comptent pas parmi ses jeux
        LibItem x;
        x.title = it["title"].as_string();
        x.tid = it["title_id"].as_string();
        x.kind = it["kind"].as_string();
        x.here = it["here"].as_string();
        x.key = it["key"].as_string();
        x.image_type = it["image_type"].as_string();
        x.save = it["save"].as_string();
        x.save_only = x.key.rfind("save:", 0) == 0 || x.here == "save_only";
        x.has_save = x.save_only;
        for (const auto& cp : it["components"].items()) {
            if (cp["part"].as_string() != "save") { x.bytes += static_cast<std::uint64_t>(cp["bytes"].as_number()); x.has_content = !x.save_only; }
            else x.has_save = true;
        }
        s.lib.push_back(std::move(x));
    }
    std::sort(s.lib.begin(), s.lib.end(), [](const LibItem& a, const LibItem& b) { return a.title < b.title; });
    s.lib_loaded = true;
}

void Model::load_friends(Snapshot& s) {
    Json j;
    if (!get("/api/v2/devices", j)) return;  // garder la dernière liste connue
    s.friends.clear();
    s.phones = 0;
    for (const auto& d : j.items()) {
        if (d["scope"].as_string() != "friend") { ++s.phones; continue; }  // E12 : un téléphone (ou un ordinateur) de la famille
        Snapshot::Friend f;
        f.id = d["id"].as_string();
        f.name = d["name"].as_string();
        for (const auto& r : d["rights"].items()) f.rights.push_back(r.as_string());
        f.expires = d["expires"].as_int();
        f.created = d["created"].as_int();
        s.friends.push_back(std::move(f));
    }
    s.friends_loaded = true;
}

namespace {
Snapshot::Offer offer_of(const Json& o) {
    Snapshot::Offer x;
    x.id = o["id"].as_string();
    x.peer = o["device"].as_string().empty() ? o["instance"].as_string() : o["device"].as_string();
    x.peer_name = o["from"].as_string().empty() ? o["to"].as_string() : o["from"].as_string();
    x.title = o["title"].as_string(); x.tid = o["title_id"].as_string(); x.kind = o["kind"].as_string();
    x.state = o["state"].as_string().empty() ? std::string("waiting") : o["state"].as_string();
    x.user = o["user_id"].as_string();
    x.bytes = static_cast<std::uint64_t>(o["size"].as_int());
    x.created = o["created"].as_int(); x.expires = o["expires"].as_int();
    return x;
}
}  // namespace

// Propositions entre amis : reçues et envoyées en un appel (/link/friend-offers) ; « invitée chez » sur l'onglet Amis.
void Model::load_offers(Snapshot& s, bool all) {
    Json j, hosts;
    const bool ok = get("/api/v2/link/friend-offers", j, 8000) && j.is_object();  // l'état de mes propositions est relu chez l'ami
    s.offers_wait = !ok;  // route absente : le moteur ne fait pas encore les envois entre amis
    s.offers_loaded = true;
    if (!ok) { s.offers_in.clear(); s.offers_out.clear(); s.hosts.clear(); return; }
    s.offers_in.clear();
    for (const auto& o : j["in"].items()) s.offers_in.push_back(offer_of(o));
    std::reverse(s.offers_in.begin(), s.offers_in.end());  // la plus récente d'abord
    s.offers_out.clear();
    for (const auto& o : j["out"].items()) s.offers_out.push_back(offer_of(o));
    std::reverse(s.offers_out.begin(), s.offers_out.end());
    if (all && get("/api/v2/link/guest-of", hosts)) {
        std::map<std::string, std::int64_t> free;  // place libre déjà lue
        for (const auto& h : s.hosts) free[h.id] = h.free;
        s.hosts.clear();
        for (const auto& h : hosts.items()) {
            Snapshot::Host x;
            x.id = h["instance"].as_string(); x.name = h["name"].as_string();
            for (const auto& r : h["rights"].items()) x.rights.push_back(r.as_string());
            x.expires = h["expires"].as_int(); x.online = h["online"].as_bool(); x.can_send = h["can_send"].as_bool();
            const auto f = free.find(x.id);
            if (f != free.end()) x.free = f->second;
            s.hosts.push_back(std::move(x));
        }
    }
    if (s.offers_waiting() && s.accounts.empty()) {  // une partie reçue : sur quel compte ?
        Json a;
        if (get("/api/v2/accounts", a)) for (const auto& u : a.items()) s.accounts.push_back({u["user_id"].as_string(), u["name"].as_string()});
    }
}

void Model::load_sendables(Snapshot& s, const std::string& host) {
    s.sendables.clear();
    Json items;
    if (get("/api/v2/items", items, 8000)) {
        for (const auto& it : items.items()) {
            const std::string k = it["kind"].as_string(), key = it["key"].as_string();
            if (k != "game_ps5" && k != "game_ps4") continue;
            Snapshot::Sendable x;
            const bool save = key.rfind("save:", 0) == 0;  // le moteur : « save: » = une partie, sinon le jeu (taille de tout)
            x.kind = save ? "save" : "game"; x.title = it["title"].as_string(); x.tid = it["title_id"].as_string(); x.key = key;
            for (const auto& c : it["components"].items()) if (!save || c["part"].as_string() == "save") x.bytes += static_cast<std::uint64_t>(c["bytes"].as_int());
            if (!save) {  // la partie seule d'un jeu installé (kind « save »)
                Snapshot::Sendable p = x;
                p.kind = "save"; p.bytes = 0;
                for (const auto& c : it["components"].items()) if (c["part"].as_string() == "save") p.bytes += static_cast<std::uint64_t>(c["bytes"].as_int());
                if (p.bytes) s.sendables.push_back(std::move(p));
            }
            if (x.bytes) s.sendables.push_back(std::move(x));
        }
    }
    std::stable_sort(s.sendables.begin(), s.sendables.end(), [](const Snapshot::Sendable& a, const Snapshot::Sendable& b) {
        return a.kind != b.kind ? a.kind == "game" : a.title < b.title;
    });
    for (auto& h : s.hosts) {  // sa place libre, s'il m'a donné « voir la console »
        if (h.id != host || std::find(h.rights.begin(), h.rights.end(), "see") == h.rights.end() || !h.online) continue;
        Json pl;
        if (get("/api/v2/link/peer?instance=" + host + "&what=places", pl, 8000))
            for (const auto& p : pl.items()) if (p["type"].as_string() == "internal") h.free = static_cast<std::int64_t>(p["free"].as_number());
    }
    s.sendables_loaded = true;
}

void Model::load_autos(Snapshot& s) {
    // Les trois automatisations, désactivées par défaut (conception : rien n'est « activé » sans qu'on le choisisse).
    s.autos.clear();
    for (const auto& [action, minute] : {std::pair<const char*, int>{"reboot", 4 * 60}, {"update_self", 3 * 60 + 30}, {"update_peers", 3 * 60 + 45}}) {
        Snapshot::Auto a;
        a.action = action;
        a.minute = minute;
        s.autos.push_back(a);
    }
    Json plans;
    if (!s.maint_ok || !get("/api/v2/plans", plans)) { s.autos_loaded = true; return; }  // rien n'est envoyé à un moteur qui ne les fait pas
    // La première fois : les trois plans, désactivés (le moteur n'en crée aucun de lui-même).
    bool created = false;
    for (const auto& a : s.autos) {
        bool have = false;
        for (const auto& p : plans.items()) if (p["kind"].as_string() == "maintenance" && p["action"].as_string() == a.action) have = true;
        if (have) continue;
        Json b = Json::object();
        b.set("name", std::string(a.action == "reboot" ? app::tr("Redémarrer chaque nuit") : a.action == "update_self" ? app::tr("Mettre à jour la nuit") : app::tr("Mettre à jour les autres PS5")));
        b.set("kind", "maintenance"); b.set("action", a.action); b.set("enabled", false); b.set("timing", "daily");
        b.set("minute_of_day", static_cast<std::int64_t>(a.minute)); b.set("weekdays", static_cast<std::int64_t>(127));
        std::string out;
        if (http(ep_, "POST", "/api/v2/plans", b.dump(), out, 6000) != 200) break;
        created = true;
    }
    if (created && !get("/api/v2/plans", plans)) { s.autos_loaded = true; return; }
    if (s.maint_ok)
        for (const auto& p : plans.items()) {
            if (p["kind"].as_string() != "maintenance") continue;
            for (auto& a : s.autos)
                if (a.action == p["action"].as_string()) {
                    a.id = p["id"].as_string();
                    a.enabled = p["enabled"].as_bool();
                    a.timing = p["timing"].as_string().empty() ? std::string("daily") : p["timing"].as_string();
                    a.minute = static_cast<int>(p["minute_of_day"].as_int(a.minute));
                    a.weekdays = static_cast<unsigned>(p["weekdays"].as_int(127)) & 127u;
                    a.last_run = p["last_run"].as_int();
                    a.next_run = p["next_run"].as_int();
                    a.last_result = p["last_result"].as_string();
                }
        }
    s.autos_loaded = true;
}

void Model::load_history(Snapshot& s, const std::string& id) {
    s.hist.clear();
    const bool here = id == "here";
    const std::int64_t since = static_cast<std::int64_t>(std::time(nullptr)) - 30 * 86400;  // un mois
    auto state_of = [](const std::string& st) {
        return st == "done" ? std::string("done") : st == "failed" ? std::string("failed") : st == "cancelled" ? std::string("cancelled") : std::string("running");
    };
    Json places;
    std::map<std::string, std::string> label;  // destination → son nom (disque, NAS, autre PS5)
    if (get("/api/v2/places", places)) for (const auto& p : places.items()) label[p["id"].as_string()] = p["label"].as_string();
    Json tasks;
    if (get("/api/v2/tasks", tasks, 6000))
        for (const auto& t : (tasks.is_object() ? tasks["tasks"] : tasks).items()) {  // { revision, tasks: […] }
            const std::string place = t["place"].as_string();
            const bool to_peer = place.rfind("peer:" + id + ":", 0) == 0;
            if (!here && !to_peer) continue;  // une autre PS5 : seulement ce que cette PS5 a fait vers elle
            Snapshot::Event e;
            e.t = t["finished"].as_int() ? t["finished"].as_int() : t["created"].as_int();
            if (e.t < since) continue;
            e.kind = t["type"].as_string();
            e.title = t["title"].as_string();
            e.state = state_of(t["state"].as_string());
            e.detail = engine_error(t, "error");
            if (const auto l = label.find(place); l != label.end()) e.where = l->second;
            s.hist.push_back(std::move(e));
        }
    // Une autre PS5 : aussi ses propres tâches, si son moteur les relaie (what=tasks ; plus ancien : 400, on garde le reste).
    Json ptasks, pplaces;
    if (!here && get("/api/v2/link/peer?instance=" + id + "&what=tasks", ptasks, 8000)) {
        std::map<std::string, std::string> plabel;  // ses destinations, avec leurs noms chez elle
        if (get("/api/v2/link/peer?instance=" + id + "&what=places", pplaces, 6000)) for (const auto& p : pplaces.items()) plabel[p["id"].as_string()] = p["label"].as_string();
        for (const auto& t : (ptasks.is_object() ? ptasks["tasks"] : ptasks).items()) {
            Snapshot::Event e;
            e.t = t["finished"].as_int() ? t["finished"].as_int() : t["created"].as_int();
            if (e.t < since) continue;
            e.kind = t["type"].as_string();
            e.title = t["title"].as_string();
            e.state = state_of(t["state"].as_string());
            e.detail = engine_error(t, "error");
            if (const auto l = plabel.find(t["place"].as_string()); l != plabel.end()) e.where = l->second;
            s.hist.push_back(std::move(e));
        }
    }
    Json sends;
    if (!here && get("/api/v2/link/sends", sends))
        for (const auto& [sid, v] : sends.members()) {
            if (v["instance"].as_string() != id) continue;
            Snapshot::Event e;
            e.t = v["finished"].as_int() ? v["finished"].as_int() : v["started"].as_int();
            e.kind = "link_send";
            e.title = v["game"].as_string();
            e.state = state_of(v["state"].as_string() == "running" ? "running" : v["state"].as_string());
            e.detail = engine_error(v, "error");
            if (e.t >= since) s.hist.push_back(std::move(e));
        }
    // Allumée quand : les périodes relevées par son moteur (à 10 min près). Plus ancien : rien.
    Json up;
    if (here ? get("/api/v2/power/history", up, 6000) : get("/api/v2/link/peer?instance=" + id + "&what=uptime", up, 8000))
        for (const auto& p : up["periods"].items()) {
            Snapshot::Event e;
            e.t = p["from"].as_int();
            e.kind = "power_on";
            e.state = p["open"].as_bool() ? "running" : "done";
            e.detail = std::to_string(p["to"].as_int());
            if (p["to"].as_int() >= since) s.hist.push_back(std::move(e));
        }
    Json push;
    if (get("/api/v2/update/push", push) && !push["state"].as_string().empty() && (here || push["peer"].as_string() == id)) {
        Snapshot::Event e;
        e.t = push["finished"].as_int() ? push["finished"].as_int() : push["started"].as_int();
        e.kind = "push";
        e.title = push["name"].as_string();
        e.state = push["finished"].as_int() ? (push["state"].as_string() == "failed" ? "failed" : "done") : "running";
        e.detail = push["message"].as_string();
        if (e.t >= since) s.hist.push_back(std::move(e));
    }
    Json plans;
    if (here && s.maint_ok && get("/api/v2/plans", plans))
        for (const auto& p : plans.items()) {
            if (p["kind"].as_string() != "maintenance" || !p["last_run"].as_int() || p["last_run"].as_int() < since) continue;
            const std::string r = p["last_result"].as_string();
            Snapshot::Event e;
            e.t = p["last_run"].as_int();
            e.kind = "auto:" + p["action"].as_string();
            e.state = r.empty() || r.rfind("ok", 0) == 0 ? "done" : r.rfind("pas_faite", 0) == 0 || r.rfind("erreur", 0) == 0 ? "failed" : r == "annulee" ? "cancelled" : "running";
            e.detail = r;
            s.hist.push_back(std::move(e));
        }
    std::sort(s.hist.begin(), s.hist.end(), [](const Snapshot::Event& a, const Snapshot::Event& b) { return a.t > b.t; });
    if (s.hist.size() > 200) s.hist.resize(200);
    s.hist_loaded = true;
}

void Model::load_journal(Snapshot& s, const std::string& device) {
    Json j;
    s.journal.clear();
    if (get("/api/v2/link/journal?device=" + device, j, 6000))
        for (const auto& e : j.items()) {
            Snapshot::Entry x;
            x.t = e["t"].as_int();
            x.what = e["what"].as_string();
            x.why = e["why"].as_string();
            x.ok = e["ok"].as_bool();
            s.journal.push_back(std::move(x));
        }
    s.journal_loaded = true;
}

void Model::set_console_style(const std::string& key, const std::string& name, const std::string& color) {
    Json all;
    { std::lock_guard<std::mutex> l(mu_); all = snap_->names; }
    if (!all.is_object()) all = Json::object();
    Json one = Json::object();
    if (!name.empty()) one.set("name", name);
    if (!color.empty()) one.set("color", color);
    Json next = Json::object();
    for (const auto& [k, v] : all.members()) if (k != key) next.set(k, v);
    if (one.size()) next.set(key, one);
    Json body = Json::object();
    body.set("center_console_names", next);
    // Le moteur garde ce réglage (« center_console_names ») ; relu juste après l'enregistrement.
    command("POST", "/api/v2/settings", body.dump(), [this](const std::string&) { { std::lock_guard<std::mutex> l(mu_); names_read_ = false; force_ = true; } cv_.notify_all(); });
}

void Model::set_console_groups(const Json& groups) {
    Json body = Json::object();
    body.set("center_console_groups", groups);
    command("POST", "/api/v2/settings", body.dump(), [this](const std::string&) { { std::lock_guard<std::mutex> l(mu_); names_read_ = false; force_ = true; } cv_.notify_all(); });
}

void Model::set_seen_version(const std::string& v) {
    { std::lock_guard<std::mutex> l(mu_); seen_local_ = v; }
    pbc::Json b = pbc::Json::object();
    b.set("center_seen_version", v);
    command("POST", "/api/v2/settings", b.dump());
}

void Model::set_welcome_seen() {
    { std::lock_guard<std::mutex> l(mu_); welcome_local_ = true; }
    command("POST", "/api/v2/settings", "{\"center_welcome_seen\":true}");
}

void Model::run_cmd(Cmd& c) {
    std::string out;
    int code = http(ep_, c.method, c.path, c.body, out, 20000);
    // 3.2.62 (PS5-02) : la liste des jeux répond en 4 s au plus ; pendant une lecture plus longue, « busy » sans liste :
    // on redemande toutes les 1,5 s, 45 s au plus (ce fil de lecture seulement ; les deux autres continuent).
    if (c.method == "GET" && c.path.rfind("/api/v2/images", 0) == 0)
        for (int i = 0; i < 30 && code == 200 && !quit_; ++i) {
            Json j;
            if (!Json::parse(out, j) || !j["busy"].as_bool() || j["images"].size()) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1500));
            out.clear();
            code = http(ep_, c.method, c.path, c.body, out, 20000);
        }
    std::string err;
    if (code == 0) err = app::tr("moteur injoignable");
    else if (code == 404) err = app::tr("Mettez à jour Backup Center (moteur trop ancien)");  // route absente de ce moteur
    else if (code >= 300) { Json j; err = Json::parse(out, j) ? engine_error(j, "error") : std::string(); if (err.empty()) err = app::trf("refusé (%d)", code); }  // message du moteur (error_key + error_args, sinon error), traduit
    if (c.done) c.done(err);
    if (c.reply) { Json j; (void)Json::parse(out, j); c.reply(err, j); }
    if (c.method != "GET") { push_soon_ = true; cv_.notify_all(); }  // une écriture change souvent l'état affiché : relire vite
}

void Model::work(bool writes) {
    while (!quit_) {
        Cmd c;
        {
            std::unique_lock<std::mutex> l(mu_);
            std::deque<Cmd>& q = writes ? cmds_ : reads_;
            cmd_cv_.wait(l, [&] { return quit_.load() || !q.empty(); });
            if (quit_) return;
            c = std::move(q.front());
            q.pop_front();
        }
        run_cmd(c);
    }
}

void Model::loop() {
    // Les rythmes de relecture, en « secondes » de la boucle : une seconde vraie, sauf dans le test (time_unit_ms).
    const auto sec = [u = unit_ms_.load()](long n) { return std::chrono::milliseconds(static_cast<long long>(n) * u); };
    Snapshot s;
    s.api_ignored = ignore_api_;
    auto last_games = clock_t_::time_point{};
    auto last_friends = clock_t_::time_point{};
    auto last_vitals = clock_t_::time_point{};
    auto last_offers = clock_t_::time_point{};
    auto last_full = clock_t_::time_point{};
    Json own;  // dernier /status de cette PS5 (réutilisé par le relevé des consoles)
    auto last_tasks = clock_t_::time_point{};  // lot 77 : fin d'une tâche
    auto last_consoles = clock_t_::time_point{}, last_procs = clock_t_::time_point{}, last_push = clock_t_::time_point{}, last_status = clock_t_::time_point{};
    while (!quit_) {
        // 1/12 : les commandes passent par leurs propres fils (work) ; une écriture faite : relire vite.
        if (push_soon_.exchange(false)) last_push = {};
        const auto now = clock_t_::now();
        bool force;
        { std::lock_guard<std::mutex> l(mu_); force = force_; force_ = false; }
        bool changed = false;
        if (force || now - last_status > sec(5)) {  // le moteur répond-il ? (léger : /status)
            last_status = now;
            Json st;
            const bool ok = get("/api/v2/status", st, 3000);
            if (ok) own = st;
            if (ok && (!s.connected || s.pair_code.empty())) {
                Json pc;
                if (get("/api/v2/pair-code", pc, 3000) && pc["code"].as_string() != s.pair_code) { s.pair_code = pc["code"].as_string(); changed = true; }
            }
            if (ok != s.connected || (ok && st["version"].as_string() != s.version)) changed = true;
            s.connected = ok;
            if (ok) {
                s.ever_connected = true;
                s.version = st["version"].as_string();
                {   // 2/12 : la mémoire libre bouge sans cesse ; publiée quand elle a bougé de 64 Mo au moins (ou qu'elle apparaît)
                    const std::int64_t m = st["memory"]["flexible_free_mb"].as_int(-1);
                    if ((m < 0) != (s.free_memory_mb < 0) || std::abs(m - s.free_memory_mb) >= 64) changed = true;
                    s.free_memory_mb = m;
                }
                if (static_cast<int>(st["api"].as_int(0)) != s.api) changed = true;
                s.api = static_cast<int>(st["api"].as_int(0));
                if (st["maintenance"].as_bool() != s.maint_ok) changed = true;
                s.maint_ok = st["maintenance"].as_bool();
                if (st["address"].as_string() != s.welcome_address) { s.welcome_address = st["address"].as_string(); changed = true; }  // /status « address » (relue par le moteur toutes les 30 s)  // le moteur fait les automatisations ; sinon l'écran attend le moteur
            }
        }
        const bool usable = s.connected && !s.too_old();  // moteur trop ancien : rien d'autre que /status
        // Lot 77 : Paramètres › Comportement, « Message à la fin d'une tâche ». /tasks n'est relu que si l'état du moteur
        // a changé (révision de /status), au plus toutes les 15 s, et seulement si l'option est à Oui.
        if (usable && s.settings_loaded && s.task_toast && own.is_object() && own["revision"].as_int(-1) != tasks_rev_ && now - last_tasks > sec(15)) {
            last_tasks = now;
            tasks_rev_ = own["revision"].as_int(-1);
            Json tj;
            if (get("/api/v2/tasks", tj, 6000)) {
                for (const auto& t : (tj.is_object() ? tj["tasks"] : tj).items()) {
                    const std::string st = t["state"].as_string(), id = t["id"].as_string();
                    if ((st != "done" && st != "failed") || id.empty() || !tasks_seen_.insert(id).second || !tasks_primed_) continue;
                    s.task_note = app::trf(st == "done" ? "Terminé : %s" : "Échec : %s", t["title"].as_string().c_str());
                    ++s.task_note_id;
                    changed = true;
                }
                tasks_primed_ = true;
            }
        }
        {   // noms et couleurs choisis : lus une fois, puis après chaque changement
            bool reread;
            { std::lock_guard<std::mutex> l(mu_); reread = !names_read_ || force; names_read_ = true; }
            Json st;
            if (usable && reread && get("/api/v2/settings", st, 4000)) {
                const Json next = st["center_console_names"].is_object() ? st["center_console_names"] : Json::object();
                if (next.dump() != s.names.dump()) { s.names = next; changed = true; }
                if (!s.settings_loaded || st["center_welcome_seen"].as_bool() != s.welcome_seen) changed = true;
                s.settings_loaded = true;
                {
                    const bool su = st["sound_ui"].as_bool(true), mu = st["music"].as_bool(false);
                    const int vo = static_cast<int>(st["volume"].as_int(70));
                    if (su != s.sound_ui || mu != s.music || vo != s.volume) changed = true;
                    s.sound_ui = su; s.music = mu; s.volume = vo;
                    const std::string lg = st["language"].as_string().empty() ? std::string("auto") : st["language"].as_string();
                    if (lg != s.language) { s.language = lg; changed = true; }
                    // Lot 77 : Paramètres › Affichage, Comportement, Mises à jour.
                    const std::string tab = st["center_start_tab"].as_string() == "games" ? "games" : "consoles";
                    const bool so = st["center_show_offline"].as_bool(true), cv = st["center_covers"].as_bool(true), cp = st["center_compact"].as_bool(false), gl = st["center_games_list"].as_bool(false);
                    const bool tt = st["center_task_toast"].as_bool(true), ac = st["update_auto_check"].as_bool(true), ai = st["update_auto_install"].as_bool(false);
                    const int rf = st["center_refresh"].as_int(15) == 60 ? 60 : 15;
                    const int sc0 = static_cast<int>(st["center_showcase"].as_int(3)), sc = sc0 == 0 || sc0 == 10 ? sc0 : 3;
                    if (sc != s.showcase_min) { s.showcase_min = sc; changed = true; }
                    const int pq0 = static_cast<int>(st["center_play_q"].as_int(720)), pq = pq0 == 1080 || pq0 == 540 ? pq0 : 720;  // C29c
                    if (pq != s.play_q) { s.play_q = pq; changed = true; }
                    if (const bool so = st["suite_suggest_off"].as_bool(false); so != s.suite_suggest_off) { s.suite_suggest_off = so; changed = true; }  // C24
                    {   // 29/11 : les tuiles masquées de l'Accueil (signature par tuile)
                        std::vector<std::string> hh;
                        for (const auto& k : st["home_ack"]["pc_home"].items()) hh.push_back(k.as_string());
                        if (hh != s.home_hidden) { s.home_hidden = std::move(hh); changed = true; }
                    }
                    if (const bool sf = st["center_start_off"].as_bool(false); sf != s.start_off) { s.start_off = sf; changed = true; }  // E12
                    const std::string th = st["theme"].as_string().empty() ? std::string("nuit") : st["theme"].as_string();
                    if (th != s.theme) { s.theme = th; changed = true; }
                    if (tab != s.start_tab || so != s.show_offline || cv != s.covers || cp != s.compact || gl != s.games_list || tt != s.task_toast || ac != s.update_auto_check
                        || ai != s.update_auto_install || rf != s.refresh_s) changed = true;
                    s.start_tab = tab; s.show_offline = so; s.covers = cv; s.compact = cp; s.games_list = gl; s.task_toast = tt;
                    s.update_auto_check = ac; s.update_auto_install = ai; s.refresh_s = rf;
                }
                s.welcome_seen = s.welcome_seen || st["center_welcome_seen"].as_bool();  // vu ici (session) ou gardé par le moteur
                if (st["center_seen_version"].as_string() != s.seen_version) { s.seen_version = st["center_seen_version"].as_string(); changed = true; }
                const Json g = st["center_console_groups"].is_object() ? st["center_console_groups"] : preview_groups_.is_object() ? preview_groups_ : Json::object();
                if (g.dump() != s.groups.dump()) { s.groups = g; changed = true; }
            }
        }
        // Vitrine : relue aussi depuis un autre onglet, toutes les 15 s au plus (« qui joue » ne reste pas figé).
        if (usable && (watch_ == static_cast<int>(Watch::consoles) || showcase_) && (force || now - last_consoles > sec(consoles_refresh_s(s.refresh_s, showcase_)))) {  // lot 77 : 15 ou 60 s (Paramètres › Comportement)
            last_consoles = now;
            const bool full = force || now - last_full > sec(60);
            if (full) last_full = now;
            const std::vector<Console> was = s.consoles;  // 2/12 : publier seulement si ce qui est montré a changé
            const auto friends_was = s.friends;
            const bool loaded_was = s.consoles_loaded, floaded_was = s.friends_loaded;
            const int phones_was = s.phones;
            const std::string suite_was = s.apps_suite.dump();
            load_consoles(s, full, own);
            if (full) load_friends(s);  // « À faire » : l'accès d'un ami qui se termine (un appel léger par minute)
            if (full) { Json su; if (get("/api/v2/apps/suite", su)) s.apps_suite = su; }  // nos applis : une version plus récente trouvée ?
            if (force || loaded_was != s.consoles_loaded || !same_shown(was, s.consoles) || floaded_was != s.friends_loaded || !(friends_was == s.friends)
                || phones_was != s.phones || suite_was != s.apps_suite.dump()) changed = true;
        }
        if (usable && watch_ == static_cast<int>(Watch::consoles) && home_live_ && s.consoles_loaded && now - last_vitals > sec(5)) {  // 0.3 : Maison à l'écran
            last_vitals = now;
            const std::vector<Console> was = s.consoles;  // 2/12 : températures, fréquence, mémoire : publiées si elles ont bougé
            load_vitals(s);
            if (!same_shown(was, s.consoles)) changed = true;
        }
        if (usable && watch_ == static_cast<int>(Watch::friends) && (force || last_friends == clock_t_::time_point{})) {  // à l'ouverture, puis sur demande
            last_friends = now;
            load_friends(s);
            load_offers(s, true);
            last_offers = now;
            changed = true;
        }
        // La file « À accepter », d'où qu'on soit (une proposition ouvre une fenêtre) : toutes les 15 s ; moteur sans la
        // route : une fois toutes les 5 minutes seulement.
        if (usable && now - last_offers > sec(s.offers_wait ? 300 : 15)) {
            last_offers = now;
            const auto in_was = s.offers_in, out_was = s.offers_out;  // 2/12 : publier seulement si la file a changé
            const auto hosts_was = s.hosts;
            const auto accounts_was = s.accounts;
            const bool loaded_was = s.offers_loaded, wait_was = s.offers_wait;
            load_offers(s, false);
            if (loaded_was != s.offers_loaded || wait_was != s.offers_wait || !(in_was == s.offers_in) || !(out_was == s.offers_out) || !(hosts_was == s.hosts)
                || !(accounts_was == s.accounts)) changed = true;
        }
        {
            bool sf;
            std::string sh;
            { std::lock_guard<std::mutex> l(mu_); sf = send_force_; send_force_ = false; sh = send_host_; }
            if (usable && sf) { s.sendables_loaded = false; publish(s); load_sendables(s, sh); changed = true; }
        }
        {
            std::string hid;
            bool hf;
            { std::lock_guard<std::mutex> l(mu_); hid = hist_id_; hf = hist_force_; hist_force_ = false; }
            if (usable && hf && !hid.empty()) { s.hist_loaded = false; s.hist_of = hid; publish(s); load_history(s, hid); changed = true; }
        }
        { std::lock_guard<std::mutex> l(mu_); if (welcome_local_) s.welcome_seen = true; if (!seen_local_.empty()) s.seen_version = seen_local_; }
        {   // Paramètres › À propos : les crédits (/credits.json, servi par le moteur), une fois
            bool f;
            { std::lock_guard<std::mutex> l(mu_); f = credits_force_; credits_force_ = false; }
            Json c;
            if (usable && f && get("/credits.json", c, 6000)) { s.credits = c; changed = true; }
        }
        {   // Paramètres › Mises à jour : les Nouveautés de PS5 Center (/center/nouveautes.json, servi par le moteur), une fois
            bool f;
            { std::lock_guard<std::mutex> l(mu_); f = news_force_; news_force_ = false; }
            Json n;
            if (usable && f && !s.news.is_object() && get("/center/nouveautes.json", n, 6000)) { s.news = n; changed = true; }
        }
        {
            bool af;
            { std::lock_guard<std::mutex> l(mu_); af = autos_force_; autos_force_ = false; }
            if (usable && af) { s.autos_loaded = false; publish(s); load_autos(s); changed = true; }
        }
        {
            std::string jid;
            bool jf;
            { std::lock_guard<std::mutex> l(mu_); jid = journal_id_; jf = journal_force_; journal_force_ = false; }
            if (usable && !jid.empty() && (jf || s.journal_of != jid)) { s.journal_loaded = false; s.journal_of = jid; publish(s); load_journal(s, jid); changed = true; }
        }
        if (usable && watch_ == static_cast<int>(Watch::procs) && (force || last_procs == clock_t_::time_point{})) {  // à l'ouverture, puis sur demande
            last_procs = now;
            load_procs(s);
            changed = true;
        }
        if (usable && watch_ == static_cast<int>(Watch::games) && (force || last_games == clock_t_::time_point{})) {  // à l'ouverture, puis sur demande
            last_games = now;
            load_games(s);
            load_offers(s, true);  // « Envoyer sa partie à un ami… » : les amis chez qui je suis invité
            changed = true;
        }
        {
            std::string lib;
            bool lf;
            { std::lock_guard<std::mutex> l(mu_); lib = lib_id_; lf = lib_force_; lib_force_ = false; }
            if (usable && !lib.empty() && (lf || s.lib_of != lib)) { s.lib_loaded = false; s.lib_of = lib; publish(s); load_library(s, lib); changed = true; }
        }
        {   // temps de jeu : une lecture par demande (titres pris dans la liste des jeux de la même console)
            std::string pid;
            { std::lock_guard<std::mutex> l(mu_); pid = play_id_; play_id_.clear(); }
            if (usable && !pid.empty()) {
                s.play_of = pid; s.play_loaded = false; s.play_wait = false; s.played.clear(); publish(s);
                const bool here = pid == "here";
                Json pt, items;
                const bool ok = here ? get("/api/v2/playtime", pt, 8000) : get("/api/v2/link/peer?instance=" + pid + "&what=playtime", pt, 8000);
                if (!ok || !pt.is_object()) s.play_wait = !here;
                else {
                    (void)(here ? get("/api/v2/items", items, 8000) : get("/api/v2/link/peer?instance=" + pid + "&what=items", items, 10000));
                    std::map<std::string, std::string> titles;
                    for (const auto& it : items.items()) if (!it["title_id"].as_string().empty()) titles[it["title_id"].as_string()] = it["title"].as_string();
                    for (const auto& [tid, v] : pt.members()) {
                        Snapshot::Played x;
                        x.tid = tid;
                        x.seconds = v.as_int();
                        const auto t = titles.find(tid);
                        x.title = t != titles.end() && !t->second.empty() ? t->second : tid;
                        if (x.seconds > 0) s.played.push_back(std::move(x));
                    }
                    std::sort(s.played.begin(), s.played.end(), [](const Snapshot::Played& a, const Snapshot::Played& b) { return a.seconds > b.seconds; });
                }
                s.play_loaded = true;
                changed = true;
            }
        }
        {   // « Joué cette semaine » (lot 68) : une lecture par ouverture de l'accueil, quand les consoles sont connues
            bool go = false;
            { std::lock_guard<std::mutex> l(mu_); go = week_force_ && s.consoles_loaded; if (go) week_force_ = false; }
            if (usable && go) {
                const std::int64_t since = static_cast<std::int64_t>(std::time(nullptr)) - 7 * 86400;
                std::map<std::string, Snapshot::WeekGame> games;
                std::map<std::string, std::map<std::pair<std::string, int>, std::int64_t>> who;  // C34 : jeu → (joueur, PS5) → minutes
                std::int64_t total = 0;
                int ok = 0, old = 0;
                for (int ci = 0; ci < static_cast<int>(s.consoles.size()); ++ci) {
                    const auto& c = s.consoles[static_cast<std::size_t>(ci)];
                    if (!c.here && (!c.online || c.id.empty())) continue;
                    std::string body;
                    const int st = http(ep_, "GET", c.here ? std::string("/api/v2/playtime/sessions?limit=200") : "/api/v2/link/peer?instance=" + c.id + "&what=sessions&limit=200", "", body, 8000);
                    Json r;
                    if (st != 200 || !Json::parse(body, r) || !r["sessions"].is_array()) { if (st == 400 || st == 404) ++old; continue; }
                    ++ok;
                    for (const auto& x : r["sessions"].items()) {
                        if (x["start"].as_int() < since || x["app"].as_bool()) continue;  // 1/12 (C17) : des jeux seulement
                        const std::int64_t m = x["minutes"].as_int();
                        total += m;
                        auto& g = games[x["title"].as_string()];
                        g.tid = x["title"].as_string();
                        if (g.name.empty()) g.name = x["name"].as_string();  // inconnu : vide, l'écran dit « Jeu <numéro> »
                        g.minutes += m;
                        who[g.tid][{x["account"].as_string(), ci}] += m;
                    }
                }
                s.week_top.clear();
                for (auto& [tid, g] : games) {
                    if (g.minutes <= 0) continue;
                    std::int64_t best = -1;
                    for (const auto& [k, m] : who[tid]) if (m > best) { best = m; g.player = k.first; g.console = k.second; }
                    s.week_top.push_back(g);
                }
                std::sort(s.week_top.begin(), s.week_top.end(), [](const Snapshot::WeekGame& a, const Snapshot::WeekGame& b) { return a.minutes > b.minutes; });
                if (s.week_top.size() > 5) s.week_top.resize(5);  // C34 : une rangée de 5 jaquettes
                s.week_minutes = total; s.week_ps5 = ok; s.week_old = old; s.week_loaded = true;
                changed = true;
            }
        }
        {   // sessions de jeu (lot 62) : une lecture par demande
            std::string d, tid;
            bool go = false;
            { std::lock_guard<std::mutex> l(mu_); go = sess_force_; sess_force_ = false; d = sess_id_; tid = sess_tid_; }
            if (usable && go && !d.empty()) {
                s.sess_of = d; s.sess_title = tid; s.sess_loaded = false; s.sessions.clear(); s.sess_state = 0; publish(s);
                const std::string q = "limit=200" + (tid.empty() ? std::string() : "&title=" + tid);
                std::string body;
                const int st = http(ep_, "GET", d == "here" ? "/api/v2/playtime/sessions?" + q : "/api/v2/link/peer?instance=" + d + "&what=sessions&" + q, "", body, 8000);
                Json r;
                if (st == 200 && Json::parse(body, r) && r["sessions"].is_array()) {
                    for (const auto& x : r["sessions"].items()) {
                        Snapshot::Session v;
                        v.title = x["title"].as_string(); v.name = x["name"].as_string(); v.account = x["account"].as_string();
                        v.start = x["start"].as_int(); v.end = x["end"].as_int(); v.minutes = x["minutes"].as_int(); v.open = x["open"].as_bool();
                        if (v.start > 0) s.sessions.push_back(std::move(v));
                    }
                    std::sort(s.sessions.begin(), s.sessions.end(), [](const Snapshot::Session& a, const Snapshot::Session& b) { return a.start > b.start; });
                } else s.sess_state = st == 400 || st == 404 ? 1 : 2;
                s.sess_loaded = true;
                changed = true;
            }
        }
        {   // journal du moteur (lot 59) : une lecture par demande ; seules les lignes du moteur (PBC2, PBCK…)
            std::string d;
            { std::lock_guard<std::mutex> l(mu_); d = log_id_; log_id_.clear(); }
            if (usable && !d.empty()) {
                s.log_of = d; s.log_loaded = false; s.log_lines.clear(); s.log_state = 0; publish(s);
                std::string body;
                const int st = http(ep_, "GET", d == "here" ? std::string("/api/v2/logs/tail") : "/api/v2/link/peer?instance=" + d + "&what=logs", "", body, 8000);
                Json r;
                if (st == 200 && Json::parse(body, r)) {
                    for (const auto& x : r["lines"].items()) {
                        const std::string line = x.as_string();
                        if (line.find("PBC") != std::string::npos) s.log_lines.push_back(line);
                    }
                    std::reverse(s.log_lines.begin(), s.log_lines.end());  // le plus récent d'abord
                    if (s.log_lines.size() > 400) s.log_lines.resize(400);
                } else s.log_state = st == 400 || st == 404 ? 1 : 2;
                s.log_loaded = true;
                changed = true;
            }
        }
        {   // diagnostic : une lecture par demande
            std::string d;
            { std::lock_guard<std::mutex> l(mu_); d = diag_id_; diag_id_.clear(); }
            if (usable && !d.empty()) {
                s.diag_of = d; s.diag_loaded = false; s.diag = Json(); publish(s);
                Json r;
                std::string body;
                if (d == "here") { if (get("/api/v2/network/test", r, 15000)) s.diag = r; }
                else {
                    Json b = Json::object(); b.set("instance", d);
                    if (http(ep_, "POST", "/api/v2/wan/test", b.dump(), body, 30000) == 200 && Json::parse(body, r)) s.diag = r;
                }
                s.diag_loaded = true;
                changed = true;
            }
        }
        const std::string ps = s.push["state"].as_string();
        const bool pushing = !ps.empty() && !s.push["finished"].as_int();
        if (usable && (force || last_push == clock_t_::time_point{} || (pushing && now - last_push > sec(2)))) {
            last_push = now;
            Json p;
            if (get("/api/v2/update/push", p, 3000)) { s.push = p; changed = true; }
        }
        if (changed) publish(s);
        std::unique_lock<std::mutex> l(mu_);
        cv_.wait_for(l, std::chrono::milliseconds(500), [this] { return quit_.load() || force_ || push_soon_.load(); });
    }
}

}  // namespace center

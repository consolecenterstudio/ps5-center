// Notifications (PS5 Center) : le journal de ce que nos applis ont dit à l'écran, et des règles simples (silencieux, heures
// calmes, pas pendant une partie). Tout passe par notify::send, déjà là ; aucun appel système de plus. Ce qui est tu reste dans
// le journal. Fichier : <état>/notices.json (200 lignes), lu dans un fil à part et écrit par AsyncWriter : le fil qui notifie
// (parfois la boucle du moteur) n'attend jamais le disque. Tant que le fichier n'est pas lu, les règles d'usine s'appliquent
// (tout est montré), après une attente de 150 ms au plus.
#include "engine.hpp"

#include <atomic>
#include <cstdlib>
#include <ctime>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "core/bounded.hpp"
#include "core/ours.hpp"
#include "core/util.hpp"
#include "core/fs.hpp"
#include "core/notify.hpp"
#include "images/images.hpp"

namespace pbc {

namespace {
constexpr std::size_t kKeep = 200;
Gate notices_gate{"notices-file"};

Json rules_of(const Json& d) {
    Json r = Json::object();
    r.set("silent", false); r.set("quiet", false); r.set("from", 22); r.set("to", 8); r.set("in_game", true); r.set("grave", true);  // alertes graves : passent toujours
    for (const auto& [k, v] : d["rules"].members()) r.set(k, v);
    return r;
}

// 2/12 (propriétaire : « aucun intérêt d'avoir toutes ces infos juste de mises à jour passées dans notification ») : une
// notification « mise à jour X disponible » porte son appli et sa version (posées par le fil qui l'envoie, juste avant).
thread_local std::string t_app, t_ver;
thread_local std::string t_group;  // (c) 4/12 : « plan:<nom> »

bool looks_version(const std::string& v) {
    if (v.empty() || v.size() > 24) return false;
    for (char c : v) if (!(c == '.' || (c >= '0' && c <= '9'))) return false;
    return v.front() != '.' && v.back() != '.';
}

struct UpdPattern { std::string tid, pre, suf; };

// L'appli et la version d'une notification de mise à jour : portées par elle, sinon lues dans son titre (celles d'avant
// le 2/12, dans la langue d'alors ou en français).
bool update_of(const Json& x, const std::vector<UpdPattern>& pats, std::string& app, std::string& ver) {
    app = x["app"].as_string();
    ver = x["ver"].as_string();
    if (!app.empty()) return looks_version(ver);
    const std::string t = x["title"].as_string();
    for (const auto& p : pats) {
        if (t.size() <= p.pre.size() + p.suf.size() || t.compare(0, p.pre.size(), p.pre) != 0 || t.compare(t.size() - p.suf.size(), p.suf.size(), p.suf) != 0) continue;
        app = p.tid;
        ver = t.substr(p.pre.size(), t.size() - p.pre.size() - p.suf.size());
        if (looks_version(ver)) return true;
    }
    app.clear();
    return false;
}

// Les notifications de mise à jour non vues : vue d'elle-même celle dont la version est installée (ou dépassée) ; par appli,
// une seule reste non vue, la plus récente pas encore installée. Rien n'est effacé. Vrai si quelque chose a changé.
bool settle_updates(Json& d, const std::map<std::string, std::string>& installed, const std::vector<UpdPattern>& pats) {
    const Json items = d["items"];
    std::map<std::string, std::string> newest;
    std::string app, ver;
    auto done = [&](const std::string& a, const std::string& v) { const auto it = installed.find(a); return it != installed.end() && !it->second.empty() && compare_versions(v, it->second) <= 0; };
    for (const auto& x : items.items()) {
        if (x["read"].as_bool() || !update_of(x, pats, app, ver) || done(app, ver)) continue;
        if (newest[app].empty() || compare_versions(ver, newest[app]) > 0) newest[app] = ver;
    }
    std::set<std::string> kept;
    bool changed = false;
    Json a = Json::array();
    for (auto x : items.items()) {
        const bool upd = update_of(x, pats, app, ver);
        // 3.2.57 : celles d'avant (reconnues par leur titre) portent désormais leur appli et leur version, vues ou non : l'Accueil
        // des deux applis ne montre plus une mise à jour déjà vue (le journal la garde).
        if (upd && x["app"].as_string().empty()) { x.set("app", app); x.set("ver", ver); changed = true; }
        if (upd && !x["read"].as_bool()) {
            const bool keep = !done(app, ver) && ver == newest[app] && kept.insert(app).second;  // la plus récente (en tête de liste)
            if (!keep) { x.set("read", true); x.set("auto_read", true); changed = true; }
        }
        a.push(x);
    }
    if (changed) d.set("items", a);
    return changed;
}
}  // namespace

void Engine::notices_tag_update(const std::string& tid, const std::string& version) { t_app = tid; t_ver = version; }
void Engine::notices_tag_group(const std::string& group) { t_group = group; }

bool Engine::notices_group_bump(const std::string& group, const std::string& detail) {
    const auto s = notices_s_;
    std::lock_guard<std::mutex> l(s->mu);
    if (!s->loaded || group.empty()) return false;
    Json out = Json::array();
    bool found = false;
    for (auto x : s->data["items"].items()) {
        if (!found && x["group"].as_string() == group) {
            found = true;
            x.set("detail", msg_text(detail).substr(0, 600));
            if (const auto k = detail.find('\x1f'); k != std::string::npos) {
                const std::string tail = detail.substr(k + 1);
                Json args = Json::array();
                std::size_t p = tail.find('\x1e');
                const std::string key = tail.substr(0, p);
                while (p != std::string::npos) { const std::size_t q = tail.find('\x1e', p + 1); args.push(tail.substr(p + 1, q == std::string::npos ? std::string::npos : q - p - 1)); p = q; }
                x.set("detail_key", key.substr(0, 300)); x.set("detail_args", args);
            }
            x.set("read", false);
            x.set("at", static_cast<std::int64_t>(std::time(nullptr)));
        }
        out.push(x);
    }
    if (!found) return false;
    s->data.set("items", out);
    (void)writer_->put(s->path, s->data.dump());
    return true;
}

// Une notification va partir : notée, puis montrée ou tue selon les règles.
bool Engine::notices_filter(Small& s, AsyncWriter& w, bool in_game, std::int64_t off, const std::string& title, const std::string& detail) {
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    const int h = static_cast<int>((((now + off) % 86400) + 86400) % 86400 / 3600);
    bool shown = true;
    {
        std::lock_guard<std::mutex> l(s.mu);
        const Json r = rules_of(s.data);
        const int from = static_cast<int>(r["from"].as_int(22)), to = static_cast<int>(r["to"].as_int(8));
        const bool night = r["quiet"].as_bool() && from != to && (from < to ? h >= from && h < to : h >= from || h < to);
        const bool grave = notify::urgent();  // disque plein, tâche échouée, chaleur
        const char* why = grave && r["grave"].as_bool(true) ? "" : r["silent"].as_bool() ? "silent" : night ? "quiet" : !r["in_game"].as_bool(true) && in_game ? "game" : "";
        shown = !*why;
        const std::int64_t last = s.data["last"].as_int(0), id = last >= now * 1000 ? last + 1 : now * 1000;
        s.data.set("last", id);
        Json x = Json::object();
        x.set("id", id); x.set("at", now); x.set("title", msg_text(title).substr(0, 300)); x.set("detail", msg_text(detail).substr(0, 600)); x.set("shown", shown); x.set("why", why); x.set("read", false);
        {   // 4/12 : le français d'origine, pour la traduire dans la langue affichée (au service, notices())
            std::string fr, arg;
            if (ui_source(title, fr, arg)) { x.set("title_fr", fr); if (!arg.empty()) x.set("title_arg", arg); }
            if (const auto k = detail.find('\x1f'); k != std::string::npos) {  // un message du moteur (msgf) : son texte fixe et ses paramètres
                std::string tail = detail.substr(k + 1);
                Json args = Json::array();
                std::size_t p = tail.find('\x1e');
                const std::string key = tail.substr(0, p);
                while (p != std::string::npos) { const std::size_t q = tail.find('\x1e', p + 1); args.push(tail.substr(p + 1, q == std::string::npos ? std::string::npos : q - p - 1)); p = q; }
                x.set("detail_key", key.substr(0, 300)); x.set("detail_args", args);
            }
        }
        if (grave) x.set("grave", true);
        const std::string app = t_app, ver = t_ver;
        t_app.clear(); t_ver.clear();
        if (!app.empty()) { x.set("app", app); x.set("ver", ver); }
        if (!t_group.empty()) { x.set("group", t_group); t_group.clear(); }
        Json a = Json::array();
        a.push(x);
        const Json old = s.data[s.loaded ? "items" : "early"];
        for (auto y : old.items()) {
            if (a.size() >= kKeep) break;
            // 2/12 : une mise à jour plus récente de la même appli : la précédente, dépassée, passe en vue (rien n'est effacé)
            if (!app.empty() && !y["read"].as_bool() && y["app"].as_string() == app && looks_version(y["ver"].as_string()) && compare_versions(y["ver"].as_string(), ver) <= 0) { y.set("read", true); y.set("auto_read", true); }
            a.push(y);
        }
        s.data.set(s.loaded ? "items" : "early", a);  // pas encore lu : gardée à part, réunie à la lecture
        if (s.loaded) (void)w.put(s.path, s.data.dump());  // sous le verrou : l'ordre sur le disque est celui des changements
    }
    return shown;
}

namespace {
// Une fois le fichier lu, les notifications d'avant rejoignent la liste.
void merge_early(Json& d) {
    if (!d["early"].is_array() || d["early"].size() == 0) return;
    Json a = Json::array();
    const Json early = d["early"], items = d["items"];
    for (const auto& x : early.items()) if (a.size() < kKeep) a.push(x);
    for (const auto& x : items.items()) if (a.size() < kKeep) a.push(x);
    d.set("items", a);
    d.set("early", Json::array());
}
}  // namespace

void Engine::notices_start() {
    family_s_->path = fs::host(fs::join(dir_, "family.json"));
    night_s_->path = fs::host(fs::join(dir_, "night.json"));  // C18
    features_s_->path = fs::host(fs::join(dir_, "center-features.json"));
    notices_s_->path = fs::host(fs::join(dir_, "notices.json"));
    events_s_->path = fs::host(fs::join(dir_, "event-rules.json"));
    uptime_s_->path = fs::host(fs::join(dir_, "power-history.json"));
    for (const auto& s : {night_s_, family_s_, features_s_, notices_s_, events_s_, uptime_s_}) s->data = Json::object();
    const auto s = notices_s_;
    const auto w = writer_;
    const auto game = in_game_;
#if !defined(PBCK_PS5)
    // Mac (tests) : le jeu ouvert, si ce fichier est là au démarrage.
    if (const std::string f = fs::host("/data/pbc-test-running"); fs::exists(f)) images::set_running_title_probe([f] { std::string t; fs::read(f, t, 64); return t; });
#endif
    // Le filtre ne garde rien du moteur : il peut être appelé pendant son arrêt.
    notify::set_filter([s, w, game](const std::string& t, const std::string& d) {
        // Le premier envoi attend la lecture 150 ms au plus. Le drapeau « en retard » de ce fil n'est pas pour lui.
        const bool was = bounded::missed();
        (void)small_ready(s, notices_gate, 150);
        bounded::missed() = was;
        { std::lock_guard<std::mutex> l(s->mu); if (s->loaded) merge_early(s->data); }
        const std::time_t now = std::time(nullptr);
        std::tm local{}, utc{};
        localtime_r(&now, &local);
        gmtime_r(&now, &utc);
        return notices_filter(*s, *w, game->load(), static_cast<std::int64_t>(timegm(&local) - timegm(&utc)), t, d);
    });
}

Json Engine::notices() {
    const auto s = notices_s_;
    if (!small_ready(s, notices_gate, 3000)) return Json();
    // 2/12 : au plus toutes les 30 s, les versions installées de nos deux applis (le même fichier version.json que lit déjà
    // l'état des mises à jour) et les titres des notifications de mise à jour (langue choisie et français), hors du verrou.
    static std::atomic<std::int64_t> last_settle{0};
    const std::int64_t t0 = static_cast<std::int64_t>(std::time(nullptr));
    std::map<std::string, std::string> installed;
    std::vector<UpdPattern> pats;
#if !defined(PBCK_PS5)
    static const std::int64_t every = [] { const char* e = std::getenv("PBC_TEST_NOTICE_SETTLE"); return e && std::atoi(e) > 0 ? std::atoi(e) : 30; }();  // labo seulement
#else
    constexpr std::int64_t every = 30;
#endif
    if (t0 - last_settle.load() >= every) {
        last_settle = t0;
        installed[kBackupCenterTid] = updater_->installed_version();
        installed[kPs5CenterTid] = center_updater_->installed_version();
        // Les titres traduits ne sont refaits qu'au changement de langue (ui_text relit le catalogue).
        static std::mutex pm;
        static std::string pcode;
        static std::vector<UpdPattern> pcache;
        const Settings st = settings();
        const std::string code = st.language == "auto" ? st.system_language : st.language;
        std::lock_guard<std::mutex> g(pm);
        if (pcache.empty() || code != pcode) {
            pcache.clear();
            pcode = code;
            for (const auto& [tid, fr] : {std::pair<const char*, const char*>{kBackupCenterTid, "Backup Center : mise à jour %s disponible"}, {kPs5CenterTid, "PS5 Center : mise à jour %s disponible"}}) {
                std::string raw = fr;
                raw.replace(raw.find("%s"), 2, "\x01");
                for (const std::string& f : {ui_text(fr, "\x01"), raw}) {
                    const auto at = f.find('\x01');
                    if (at != std::string::npos) pcache.push_back({tid, f.substr(0, at), f.substr(at + 1)});
                }
            }
        }
        pats = pcache;
    }
    Json items, rules;
    std::int64_t unread = 0;
    {
        std::lock_guard<std::mutex> l(s->mu);
        merge_early(s->data);
        if (!installed.empty() && settle_updates(s->data, installed, pats)) (void)writer_->put(s->path, s->data.dump());
        for (const auto& x : s->data["items"].items()) if (!x["read"].as_bool()) ++unread;
        items = s->data["items"].is_array() ? s->data["items"] : Json::array();
        rules = rules_of(s->data);
    }
    // 4/12 : dans la langue affichée, hors du verrou. Le titre : son français d'origine (title_fr), sinon le titre lui-même
    // (celles d'avant, enregistrées en français) ; le détail : le message du moteur (detail_key), sinon morceau par morceau.
    const Json* cat = ui_catalog(ui_code());
    auto T = [cat](const std::string& k) { return cat && (*cat)[k].is_string() && !(*cat)[k].as_string().empty() ? (*cat)[k].as_string() : k; };
    auto fill = [](std::string f, const std::vector<std::string>& args) {
        std::size_t from = 0;
        for (const auto& a : args) {
            std::size_t p = f.find('%', from);
            while (p != std::string::npos && p + 1 < f.size() && f[p + 1] != 's' && f[p + 1] != 'd') p = f.find('%', p + 1);
            if (p == std::string::npos || p + 1 >= f.size()) break;
            f.replace(p, 2, a); from = p + a.size();
        }
        return f;
    };
    Json shown = Json::array();
    for (auto x : items.items()) {
        const std::string tfr = x["title_fr"].as_string();
        x.set("title", tfr.empty() ? T(x["title"].as_string()) : fill(T(tfr), {x["title_arg"].as_string()}));
        const std::string key = x["detail_key"].as_string(), d = x["detail"].as_string();
        if (!key.empty()) {
            std::vector<std::string> args, targs;
            for (const auto& a : x["detail_args"].items()) { args.push_back(a.as_string()); targs.push_back(T(a.as_string())); }
            const std::string filled = fill(key, args);
            std::string pre = d.size() >= filled.size() && d.compare(d.size() - filled.size(), filled.size(), filled) == 0 ? d.substr(0, d.size() - filled.size()) : std::string();
            const std::string msg = fill(T(key), targs);
            if (pre.size() >= 3 && pre.compare(pre.size() - 3, 3, " : ") == 0) x.set("detail", fill(T("%s : %s"), {notice_text(pre.substr(0, pre.size() - 3)), msg}));
            else x.set("detail", pre + msg);
        } else if (!d.empty()) x.set("detail", notice_text(d));
        shown.push(x);
    }
    Json out = Json::object();
    out.set("items", shown); out.set("rules", rules); out.set("unread", unread);
    return out;
}

// 4/12 : un texte de notification en français (« RetroArch : app/x : dossier impossible à créer (connexion perdue) »),
// morceau par morceau dans la langue affichée : un morceau connu du catalogue, ou un texte fixe à un %s (« … (%s) »), dont
// le paramètre est lui aussi traduit s'il est connu ; le reste (noms, chemins) tel quel. Les motifs à un %s : relevés une
// fois par langue.
std::string Engine::notice_text(const std::string& s) const {
    const std::string code = ui_code();
    const Json* cat = ui_catalog(code);
    if (!cat) return s;
    struct Pat { std::string pre, suf, key; };
    static std::mutex pm;
    static std::map<std::string, std::vector<Pat>> pats;
    std::vector<Pat> mine;
    {
        std::lock_guard<std::mutex> l(pm);
        auto& v = pats[code];
        if (v.empty())
            for (const auto& [k, val] : cat->members()) {
                const auto p = k.find("%s");
                if (p == std::string::npos || k.find('%', p + 2) != std::string::npos || k.find('%') < p || !val.is_string() || k.size() < 6) continue;
                v.push_back({k.substr(0, p), k.substr(p + 2), k});
            }
        mine = v;
    }
    auto T = [cat](const std::string& k) { return (*cat)[k].is_string() && !(*cat)[k].as_string().empty() ? (*cat)[k].as_string() : k; };
    auto one = [&](const std::string& seg) -> std::string {
        if ((*cat)[seg].is_string()) return T(seg);
        const Pat* best = nullptr;
        for (const auto& p : mine)
            if (seg.size() > p.pre.size() + p.suf.size() && seg.compare(0, p.pre.size(), p.pre) == 0 && seg.compare(seg.size() - p.suf.size(), p.suf.size(), p.suf) == 0
                && (!best || p.pre.size() + p.suf.size() > best->pre.size() + best->suf.size())) best = &p;
        if (!best) return seg;
        std::string t = T(best->key);
        const std::string arg = seg.substr(best->pre.size(), seg.size() - best->pre.size() - best->suf.size());
        if (const auto at = t.find("%s"); at != std::string::npos) t.replace(at, 2, T(arg));
        return t;
    };
    std::vector<std::string> parts;
    for (std::size_t a = 0;;) { const std::size_t b = s.find(" : ", a); parts.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a)); if (b == std::string::npos) break; a = b + 3; }
    std::string out = one(parts[0]);
    const std::string sep = T("%s : %s");
    for (std::size_t i = 1; i < parts.size(); ++i) {
        std::string t = sep;
        const auto p1 = t.find("%s"); t.replace(p1, 2, out);
        const auto p2 = t.find("%s", p1 + out.size()); if (p2 != std::string::npos) t.replace(p2, 2, one(parts[i]));
        out = t;
    }
    return out;
}

// act : « rules » {silent, quiet, from, to, in_game, grave}, « read » (tout lu), « ack » {id} (une vue), « dismiss » {id}
// (une effacée), « clear » (journal vidé), « test ».
bool Engine::notices_act(const std::string& act, const Json& b, std::string& error) {
    if (act == "test") {
        static Gate test_gate{"notify"};
        const std::string t = ui_text("Notification d'essai"), d = ui_text("PS5 Center › Notifications");
        if (!run_bounded(test_gate, 3000, [t, d] { notify::send(t, d); })) { error = "la console n'a pas répondu à temps : réessayez plus tard"; return false; }
        return true;
    }
    if (!notices().is_object()) { error = "le disque n'a pas répondu"; return false; }
    {
        std::lock_guard<std::mutex> l(notices_s_->mu);
        Json& n = notices_s_->data;
        if (act == "rules") {
            Json r = rules_of(n);
            for (const char* k : {"silent", "quiet", "in_game", "grave"}) if (b.has(k)) {
                if (b[k].as_bool(true) != b[k].as_bool(false)) { error = "réglage invalide"; return false; }
                r.set(k, b[k]);
            }
            for (const char* k : {"from", "to"}) if (b.has(k)) {
                const std::int64_t v = b[k].as_int(-1);
                if (v < 0 || v > 23) { error = "réglage invalide"; return false; }
                r.set(k, v);
            }
            n.set("rules", r);
        } else if (act == "read") {
            Json a = Json::array();
            const Json old = n["items"];
            for (auto x : old.items()) { x.set("read", true); a.push(x); }
            n.set("items", a);
        } else if (act == "ack" || act == "dismiss") {  // 1/12 (propriétaire) : une notification vue, ou effacée, seule
            if (!b["id"].is_number()) { error = "notification manquante"; return false; }
            const std::int64_t id = b["id"].as_int();
            Json a = Json::array();
            bool found = false;
            const Json old = n["items"];
            for (auto x : old.items()) {
                if (x["id"].as_int(-1) == id) {
                    found = true;
                    if (act == "dismiss") continue;
                    x.set("read", true);
                }
                a.push(x);
            }
            if (!found) { error = "notification introuvable : déjà effacée ?"; return false; }
            n.set("items", a);
        } else if (act == "clear") n.set("items", Json::array());
        else { error = "action inconnue"; return false; }
        (void)writer_->put(notices_s_->path, n.dump());
    }
    return true;
}

}  // namespace pbc
